/* SPDX-License-Identifier: GPL-2.0-or-later */
#include "power_switch.h"
#include "path_trust.h"
#include "app.h"
#include "pick.h"
#include "crc.h"
#include "card_slot.h"
#include "hp41_dump.h"
#include "hp41_ports.h"
#include "mod1_file.h"
#include "helios.h"
#include "hepax.h"
#include "arch.h"
#include "platform.h"
#include "digit_ops.h"
#include "panamatik.h"
#include "proc_woodstock.h"
#include <libxml/parser.h>
#include <libxml/tree.h>
#include <errno.h>
#include <limits.h>
#include <stdlib.h>
#include <string.h>
/* A Nonpareil-Lite page reads a state's XML itself and passes only that on, so its engines have no gunzip(). */
#if !defined(NP_RAW_IMAGES) && !defined(NP_LITE_CORE)
#define STATE_GUNZIP
#include "lodepng.h"
#endif

#define STATE_MAX_BYTES (16 * 1024 * 1024)

static char state_notice[1280];
const char *np_state_notice(void) { return state_notice; }
void np_state_notice_set(const char *text) { snprintf(state_notice, sizeof state_notice, "%s", text ? text : ""); }

static bool is(xmlNode *n, const char *name) {
  return n->type == XML_ELEMENT_NODE && !xmlStrcmp(n->name, BAD_CAST name);
}
static bool num(xmlNode *n, const char *key, unsigned radix, uint64_t *out,
                bool optional) {
  xmlChar *s = xmlGetProp(n, BAD_CAST key);
  if (!s) {
    *out = 0;
    return optional;
  }
  uint64_t v = 0;
  bool ok = *s != 0;
  for (const xmlChar *p = s; *p; p++) {
    unsigned d = *p >= '0' && *p <= '9'   ? *p - '0'
                 : *p >= 'a' && *p <= 'f' ? *p - 'a' + 10
                 : *p >= 'A' && *p <= 'F' ? *p - 'A' + 10
                                          : 99;
    if (d >= radix || v > (UINT64_MAX - d) / radix) {
      ok = false;
      break;
    }
    v = v * radix + d;
  }
  xmlFree(s);
  *out = v;
  return ok;
}
static const char *basename_of(const char *s) {
  const char *base = s;
  for (; *s; s++)
    if (*s == '/' || *s == '\\')
      base = s + 1;
  return base;
}
bool np_register_value_valid(sim_t *sim, chip_t *chip, const char *name,
                      uint64_t data) {
  const chip_info_t *info = sim_get_chip_info(sim, chip);
  /* Match PICK's custom setter, including limits narrower than metadata.
   * Timer setters use the 21-column backing buffer on both printer variants. */
  if (info->type == CHIP_WOODSTOCK_PICK) {
    if ((!strcmp(name, "key_head") || !strcmp(name, "key_tail")) &&
        data >= PICK_KEY_BUFFER_SIZE) return false;
    if (!strcmp(name, "key_count") && data > PICK_KEY_BUFFER_SIZE) return false;
    unsigned columns = calcdef_get_platform(sim_get_calcdef(sim)) == PLATFORM_CLYDE ? 21 : 20;
    if (!strcmp(name, "print_left") && data > columns) return false;
    if (!strcmp(name, "keycode") && data > 255) return false;
    if (!strcmp(name, "print_buffer") && data > 63) return false;
    if (!strcmp(name, "cr_timer") && data > 21u * 50u) return false;
    if (!strcmp(name, "home_timer") && data > 21u * 100u) return false;
  }
  if (info->type == CHIP_HYSTER && !strcmp(name, "position") && data > CRC_MAX_WORD)
    return false;
  if (info->type == CHIP_PANAMATIK) {
    /* The record of Panamatik's board (native/panamatik.c): the limits its
     * register widths do not give. */
    if (!strcmp(name, "image") && data != np_lp_image_id(sim)) return false;
    if (!strcmp(name, "pc") && data >= 0x8000) return false;
    if (!strcmp(name, "type") && !np_lp_type_valid(sim, data)) return false;
    if (!strcmp(name, "keys") && data > 0x3e) return false;
    if (!strcmp(name, "row") && data > 12) return false;
    if (!strcmp(name, "t1cki_hz") && data > 32768) return false;
    if ((!strcmp(name, "rtc_offset") || !strcmp(name, "t1cki_phase")) &&
        ((int64_t)data > 4000000000000000LL || (int64_t)data < -4000000000000000LL)) return false;
    if (!strcmp(name, "balance") && ((int64_t)data > 0x10000 || (int64_t)data < -0x10000)) return false;
  }
  if (info->type == CHIP_WOODSTOCK_CRC && !strcmp(name, "position") && data >= CRC_MAX_WORD)
    return false;
  if (info->type == CHIP_HEPAX && !strcmp(name, "rom_page"))
    return data < 16 && hepax_can_move_rom_to_page(sim, (unsigned)data);
  if (info->type == CHIP_CRICKET_ACT) {
    if (!strcmp(name,"patent_rom") && data != (unsigned)(calcdef_get_arch_variant(sim_get_calcdef(sim)) & 1)) return false;
    if (!strcmp(name, "p") && data >= 12) return false;
    if (!strcmp(name, "sw_base") && data >= 100ULL * 3600 * 100) return false;
    if ((!strcmp(name,"clock_offset_us") || !strcmp(name,"sw_saved_at_us")) &&
        ((int64_t)data < -80000000000000000LL || (int64_t)data > 80000000000000000LL)) return false;
    if (!strcmp(name, "frozen_start_us") && ((int64_t)data < -2208988800000000LL || (int64_t)data > 80000000000000000LL)) return false;
  }
  if (info->type == CHIP_CLASSIC_CTC) {
    if (!strcmp(name, "hp65_length") && data != 102 && data != 103)
      return false;
    if (!strcmp(name, "hp65_busy") && data > 12)
      return false;
    if (!strcmp(name, "ram_addr") && data >= 100 &&
        sim_find_register(sim, chip, "hp65_length") >= 0)
      return false;
  }
  if (info->type == CHIP_NUT_CPU) {
    if ((!strcmp(name, "p") || !strcmp(name, "q")) && data >= 14)
      return false;
    if (!strcmp(name, "kb_state") && data >= 5)
      return false;
    if (!strcmp(name, "inst_state") && data != inst_normal &&
        (data < inst_nut_long_branch || data > inst_nut_selpf))
      return false;
  }
  if (info->type == CHIP_HELIOS && !strcmp(name, "count") &&
      data > HELIOS_PRINTER_BUFFER_SIZE)
    return false;
  if (info->type == CHIP_PHINEAS && !strcmp(name, "update_counter") &&
      (data < 1 || data > 67))
    return false;
  if (info->type == CHIP_WOODSTOCK_ACT) {
    if (!strcmp(name, "p") &&
        data > ((calcdef_get_arch_variant(sim_get_calcdef(sim)) & AV_HP10) ? 14u : 13u))
      return false;
    if (!strcmp(name, "sp") && data >= 2)
      return false;
    if (!strcmp(name, "inst_state") && data > inst_woodstock_selftest)
      return false;
  }
  return true;
}
static bool registers(sim_t *sim, chip_t *chip, xmlNode *parent) {
  for (xmlNode *n = parent->children; n; n = n->next) {
    if (n->type != XML_ELEMENT_NODE)
      continue;
    if (!is(n, "reg"))
      return false;
    xmlChar *name = xmlGetProp(n, BAD_CAST "name");
    int reg = name ? sim_find_register(sim, chip, (char *)name) : -1;
    xmlFree(name);
    if (reg < 0)
      return false;
    const reg_info_t *info = sim_get_register_info(sim, chip, reg);
    uint64_t index, data;
    if (!info || !num(n, "index", 16, &index, true) ||
        !num(n, "data", 16, &data, false) ||
        index >= (uint64_t)info->array_element_count ||
        (info->element_bits < 64 && (data >> info->element_bits)) ||
        !np_register_value_valid(sim, chip, info->name, data) ||
        !sim_write_register(sim, chip, reg, (int)index, &data))
      return false;
  }
  return true;
}
static bool memory(sim_t *sim, xmlNode *parent) {
  plugin_module_t *module=NULL;uint64_t origin=0;unsigned source_bank=0,source_page=0;
  bool exact=xmlHasProp(parent,BAD_CAST "source_page")!=NULL;
  if(exact) {
    uint64_t port;bool ram;
    if(!parent->parent || !is(parent->parent,"module") || !num(parent->parent,"port",10,&port,false) ||
       port<1 || port>4 || !(module=plugin_module_get_by_port(sim,(int)port)) ||
       !num(parent,"source_page",10,&origin,false) || origin>=255 ||
       !sim_module_page_info(sim,module,(unsigned)origin,&source_bank,&source_page,&ram,NULL) || !ram)return false;
  }
  xmlChar *as = xmlGetProp(parent, BAD_CAST "as");
  bool rom = as && !xmlStrcmp(as, BAD_CAST "rom");
  bool ram = as && !xmlStrcmp(as, BAD_CAST "ram");
  xmlFree(as);
  if ((!rom && !ram) || (exact && !rom))
    return false;
  if (rom) {
    uint64_t bank, address, enable;
    if (!num(parent, "bank", 10, &bank, false) ||
        !num(parent, "addr", 16, &address, false) ||
        !num(parent, "write_enable", 10, &enable, false) || enable > 1 ||
        bank >= (uint64_t)sim_get_max_rom_bank(sim) ||
        address >= (uint64_t)sim_get_max_rom_addr(sim) ||
        (exact ? (bank!=source_bank || address!=source_page*4096 ||
                  !sim_module_page_write_enable(sim,module,(unsigned)origin,enable!=0)) :
                 !sim_set_rom_write_enable(sim,(bank_t)bank,(addr_t)address,enable!=0)))
      return false;
  }
  for (xmlNode *n = parent->children; n; n = n->next) {
    if (n->type != XML_ELEMENT_NODE)
      continue;
    uint64_t bank, address, data;
    if (!is(n, "loc") || !num(n, "addr", 16, &address, false) ||
        !num(n, "data", 16, &data, false))
      return false;
    if (rom) {
      rom_word_t word = (rom_word_t)data;
      if (!num(n, "bank", 10, &bank, false) ||
          bank >= (uint64_t)sim_get_max_rom_bank(sim) ||
          address >= (uint64_t)sim_get_max_rom_addr(sim) || data > 0x3ff ||
          (exact ? (bank!=source_bank || address/4096!=source_page ||
                    !sim_module_page_write(sim,module,(unsigned)origin,(unsigned)(address%4096),&word)) :
                   !sim_write_rom(sim,(bank_t)bank,(addr_t)address,&word)))
        return false;
    } else if (address >= (uint64_t)sim_get_max_ram_addr(sim) ||
               data > UINT64_C(0xffffffffffffff))
      return false;
    else if (!sim_write_snapshot_ram(sim, (addr_t)address, &data))
      return false;
  }
  return true;
}
/* Signed decimal attribute (breakpoint bank: -1 wildcard, 0..3).
 * Range-checked so a huge value cannot wrap into a valid bank. */
static bool snum(xmlNode *n, const char *key, int *out) {
  xmlChar *s = xmlGetProp(n, BAD_CAST key);
  if (!s)
    return false;
  char *end = NULL;
  errno = 0;
  long v = strtol((char *)s, &end, 10);
  bool ok = !errno && end && *end == '\0' && end != (char *)s &&
            v >= INT_MIN && v <= INT_MAX;
  xmlFree(s);
  if (ok)
    *out = (int)v;
  return ok;
}
/* Breakpoints travel inside the state transaction: applied to the
 * replacement simulator only when the whole restore validates. */
static bool breakpoints(sim_t *sim, xmlNode *parent) {
  uint64_t master;
  if (!num(parent, "enabled", 10, &master, false) || master > 1)
    return false;
  for (xmlNode *n = parent->children; n; n = n->next) {
    if (n->type != XML_ELEMENT_NODE)
      continue;
    uint64_t address, enabled;
    int bank;
    if (!is(n, "bp") || !num(n, "addr", 16, &address, false) ||
        !snum(n, "bank", &bank) || !num(n, "enabled", 10, &enabled, false) ||
        enabled > 1 || address >= (uint64_t)sim_get_max_rom_addr(sim) ||
        (bank != SIM_BP_ANY_BANK && (bank < 0 || bank > 3)))
      return false;
    /* refuse overlong or duplicate lists instead of silently losing
     * entries: a state file that big is corrupt */
    if (sim_breakpoint_count(sim) >= SIM_BP_MAX)
      return false;
    for (int i = 0; i < sim_breakpoint_count(sim); i++) {
      addr_t ea;
      int eb;
      bool ee;
      if (sim_breakpoint_get(sim, i, &ea, &eb, &ee) && ea == address &&
          eb == bank)
        return false;
    }
    sim_set_breakpoint_bank(sim, (addr_t)address, bank);
    if (!enabled)
      for (int i = sim_breakpoint_count(sim) - 1; i >= 0; i--) {
        addr_t a;
        int b;
        bool e;
        if (sim_breakpoint_get(sim, i, &a, &b, &e) && a == address &&
            b == bank) {
          sim_breakpoint_set_enabled(sim, i, false);
          break;
        }
      }
  }
  sim_breakpoints_enable(sim, master != 0);
  return true;
}
static bool contents(sim_t *sim, xmlNode *parent, bool root) {
  for (xmlNode *n = parent->children; n; n = n->next) {
    if (n->type != XML_ELEMENT_NODE)
      continue;
    if (is(n, "chip")) {
      uint64_t address;
      xmlChar *name = xmlGetProp(n, BAD_CAST "name");
      bool ok = name && num(n, "addr", 16, &address, true);
      chip_t *chip = ok ? sim_find_chip(sim, (char *)name, address) : NULL;
      xmlFree(name);
      if (!chip)
        return false;
      for (xmlNode *r = n->children; r; r = r->next) {
        if (r->type != XML_ELEMENT_NODE)
          continue;
        if (!is(r, "registers") || !registers(sim, chip, r))
          return false;
      }
    } else if (is(n, "memory")) {
      if (!memory(sim, n))
        return false;
    } else if (root && is(n, "module")) {
      if(xmlHasProp(n,BAD_CAST "rambox_bank")) {
        uint64_t port,latch;
        if(!num(n,"port",10,&port,false) || port<1 || port>4 ||
           !num(n,"rambox_bank",10,&latch,false) || latch>3 ||
           !plugin_module_set_rambox_bank(plugin_module_get_by_port(sim,(int)port),(unsigned)latch))return false;
      }
      if (!contents(sim, n, false))
        return false;
    } else if (root && is(n, "breakpoints")) {
      if (!breakpoints(sim, n))
        return false;
    } else if (root && (is(n, "card-slot") || is(n, "listing-notes"))) {
      /* Presentation metadata is loaded alongside the replacement simulator. */
    } else if (root && is(n, "ui")) {
      for (xmlNode *s = n->children; s; s = s->next) {
        if (s->type != XML_ELEMENT_NODE)
          continue;
        uint64_t number, position;
        if (!is(s, "switch") || !num(s, "number", 16, &number, false) ||
            !num(s, "position", 16, &position, false) ||
            number >= KML_MAX_SWITCH || position >= KML_MAX_SWITCH_POSITION ||
            !sim_set_switch(sim, (int)number, (int)position))
          return false;
      }
    } else
      return false;
  }
  return true;
}
/* Resolve before installation so the port checks and installation see the
   same image. States the original Nonpareil wrote name a module by title and
   path only, with no digest. */
static bool matches_module(const char *path, const xmlChar *digest, const xmlChar *name) {
  FILE *f = fopen(path, "rb");
  if (!f) return false;
  char hex[65];
  bool ok = mod1_image_digest(f, hex) && (!digest || !strcmp(hex, (const char *)digest));
  if (ok && !digest && name) {
    mod1_file_header_t header;
    rewind(f);
    ok = mod1_read_file_header(f, &header);
    if (ok) {
      char raw[sizeof header.Title + 1] = {0};
      memcpy(raw, header.Title, sizeof header.Title);
      char *title = np_state_module_title(raw);
      ok = title && !strcmp(title, (const char *)name);
      free(title);
    }
  }
  fclose(f);
  return ok;
}
static bool resolve_module(sim_t *sim, xmlNode *node, const char *state_path) {
  xmlChar *path = xmlGetProp(node, BAD_CAST "path");
  xmlChar *digest = xmlGetProp(node, BAD_CAST "sha256");
  xmlChar *name = xmlGetProp(node, BAD_CAST "name");
  /* A state file may come from someone else. Open the stored path as written
     only when the state pins the module's digest and the path is not a
     network share; otherwise look for the file name alone beside the state
     and in the module folders. */
  bool ok = path && digest && !np_path_remote((char *)path) &&
            matches_module((char *)path, digest, name);
  const char *leaf = np_path_leaf((char *)path);
  const char *roots[] = {state_path, sim_get_ncd_fn(sim), sim_get_ncd_fn(sim)};
  for (unsigned i = 0; leaf && !ok && i < 3; i++) {
    const char *base = basename_of(roots[i]);
    char candidate[4096];
    int n = snprintf(candidate, sizeof candidate, "%.*s%s%s", (int)(base - roots[i]), roots[i],
                     i == 2 ? "../../modules/" : i ? "../modules/" : "", leaf);
    if (n > 0 && (size_t)n < sizeof candidate && matches_module(candidate, digest, name))
      ok = xmlSetProp(node, BAD_CAST "path", BAD_CAST candidate) != NULL;
  }
  xmlFree(path);
  xmlFree(digest);
  xmlFree(name);
  return ok;
}
/* States the original Nonpareil wrote can pair peripherals that cannot be
   installed together: it loaded any MOD, letting unsupported hardware such
   as the 82160A HP-IL through beside the 82143A printer. Choose by
   saved port, then remove only the omitted module subtrees from this parsed
   copy. This keeps their chip and module-local memory records out of restore
   while leaving the calculator's own registers and RAM records in place.
   Returns the retained peripheral's port, 0 if there was no conflict, or
   -1 for malformed module records. */
static int adapt_peripherals(xmlNode *root,
                             char *notice, size_t size) {
  xmlNode *nodes[4] = {0};
  for (xmlNode *n = root->children; n; n = n->next) {
    uint64_t port;
    if (!is(n, "module")) continue;
    if (!num(n, "port", 10, &port, false) || port < 1 || port > 4 ||
        nodes[port - 1] || !xmlHasProp(n, BAD_CAST "path")) return -1;
    nodes[port - 1] = n;
  }

  np_port_module retained[4] = {0};
  int kept_port = 0;
  for (int i = 0; i < 4; i++) {
    if (!nodes[i]) continue;
    xmlChar *path = xmlGetProp(nodes[i], BAD_CAST "path");
    np_port_module candidate;
    bool found = path && np_port_module_read((char *)path, &candidate);
    xmlFree(path);
    if (!found) continue;
    int conflict = np_ports_peripheral_conflict(retained, &candidate, 0, NULL, 0);
    if (!conflict) {
      retained[i] = candidate;
      continue;
    }
    char kept[80], omitted[80];
    np_port_module_label(&retained[conflict - 1], kept, sizeof kept);
    np_port_module_label(&candidate, omitted, sizeof omitted);
    size_t used = strlen(notice);
    if (!used) {
      snprintf(notice, size, "Kept the %s in port %d, the lowest-numbered conflicting port.", kept, conflict);
      used = strlen(notice);
    }
    snprintf(notice + used, size - used, " Left out the %s from port %d because these peripherals cannot be installed together.",
             omitted, i + 1);
    kept_port = conflict;
    xmlUnlinkNode(nodes[i]);
    xmlFreeNode(nodes[i]);
  }
  return kept_port;
}

/* The original Nonpareil wrote its state files compressed (gzip, RFC 1952).
   Replaces the file's bytes with the document inside; the size limit of a
   state file holds for it too, and its checksum and length must match. */
static bool gunzip(char **bytes, long *size) {
#ifndef STATE_GUNZIP
  (void)bytes; (void)size;
  return false;
#else
  const unsigned char *in = (const unsigned char *)*bytes;
  size_t n = (size_t)*size, at = 10;
  if (n < 18 || in[2] != 8 || (in[3] & 0xe0)) return false;
  if (in[3] & 4) at += 2 + (in[10] | (size_t)in[11] << 8);       /* extra field */
  for (unsigned field = 8; field <= 16; field <<= 1)              /* name, comment */
    if (in[3] & field) {
      while (at < n && in[at]) at++;
      at++;
    }
  if (in[3] & 2) at += 2;                                         /* header checksum */
  if (at > n - 8) return false;
  const unsigned char *tail = in + n - 8;
  uint32_t crc = tail[0] | (uint32_t)tail[1] << 8 | (uint32_t)tail[2] << 16 | (uint32_t)tail[3] << 24;
  uint32_t length = tail[4] | (uint32_t)tail[5] << 8 | (uint32_t)tail[6] << 16 | (uint32_t)tail[7] << 24;
  unsigned char *out = NULL;
  size_t produced = 0;
  LodePNGDecompressSettings settings = lodepng_default_decompress_settings;
  settings.max_output_size = STATE_MAX_BYTES;
  bool ok = length && length <= STATE_MAX_BYTES &&
            !lodepng_inflate(&out, &produced, in + at, n - 8 - at, &settings) &&
            produced == length && lodepng_crc32(out, produced) == crc;
  if (ok) {
    free(*bytes);
    *bytes = (char *)out;
    *size = (long)produced;
  } else
    free(out);
  return ok;
#endif
}

/* The document in a state file, unpacked when the file is compressed. NULL when it cannot be read, is empty or too large.
   The caller frees it. */
char *np_state_document(const char *path, long *length) {
  FILE *f = fopen(path, "rb");
  if (!f)
    return NULL;
  long size = fseek(f, 0, SEEK_END) ? 0 : ftell(f);
  rewind(f);
  char *bytes = size > 0 && size <= STATE_MAX_BYTES ? malloc((size_t)size) : NULL;
  bool ok = bytes && fread(bytes, 1, (size_t)size, f) == (size_t)size;
  fclose(f);
  if (ok && size >= 2 && (unsigned char)bytes[0] == 0x1f && (unsigned char)bytes[1] == 0x8b)
    ok = gunzip(&bytes, &size);
  if (!ok) {
    free(bytes);
    return NULL;
  }
  *length = size;
  return bytes;
}

/* Called only on an unpublished replacement simulator. No external entities are
 * loaded. The writer's external DTD declaration is accepted, internal DTDs
 * aren't. */
bool np_state_read_checked(sim_t *sim, const char *path, const char *original,
                           char **overlay_id, char **overlay_text, unsigned *dm41_views, const char *model,
                           np_card_slot *slot, np_card_slot *shown, void **media, xmlNode **notes) {
  long size;
  char *bytes = np_state_document(path, &size);
  if (!bytes)
    return false;
  xmlDoc *doc = xmlReadMemory(bytes, (int)size, path, NULL,
                              XML_PARSE_NONET | XML_PARSE_NOBLANKS |
                                  XML_PARSE_NOERROR | XML_PARSE_NOWARNING);
  free(bytes);
  if (!doc)
    return false;
  xmlNode *root = xmlDocGetRootElement(doc);
  bool ok = root && is(root, "state") &&
       (!doc->intSubset || !doc->intSubset->children) && !doc->extSubset;
  xmlChar *version = root ? xmlGetProp(root, BAD_CAST "version") : NULL;
  xmlChar *ncd = root ? xmlGetProp(root, BAD_CAST "ncd") : NULL;
  ok = ok && version && !xmlStrcmp(version, BAD_CAST "1.0") && ncd &&
       !strcmp(basename_of((char *)ncd), basename_of(sim_get_ncd_fn(sim)));
  xmlFree(version);
  xmlFree(ncd);
  bool base_chip = false, base_memory = false;
  for (xmlNode *n = ok ? root->children : NULL; n; n = n->next) {
    if (is(n, "card-slot") && !(np_card_slot_is_shown(n) ? np_card_shown_restore(n, model, shown)
                                                          : np_card_slot_restore(n, model, slot, media)))
      ok = false;
    base_chip |= is(n, "chip");
    base_memory |= is(n, "memory");
  }
  ok = ok && base_chip && base_memory;
  state_notice[0] = 0;
  for (xmlNode *n = root ? root->children : NULL; ok && n; n = n->next)
    if (is(n, "module")) ok = resolve_module(sim, n, original);
  char peripheral_notice[640] = "";
  if (ok && calcdef_get_platform(sim_get_calcdef(sim)) == PLATFORM_COCONUT)
    ok = adapt_peripherals(root, peripheral_notice, sizeof peripheral_notice) >= 0;
  bool ports[5] = {0};
  hepax_rom_hold_t held={0};
  bool suspended=false;
  for (xmlNode *n = ok ? root->children : NULL; n && ok; n = n->next)
    if (is(n, "module")) {
      uint64_t port;
      xmlChar *module_path = xmlGetProp(n, BAD_CAST "path");
      ok = num(n, "port", 10, &port, false) && port >= 1 && port <= 4 &&
           !ports[port] && module_path;
      if (ok) {
        ports[port] = true;
        plugin_module_t *m=sim_install_module(sim, (char *)module_path, (int)port, false);
        /* Try normal placement first, preserving automatic placements that
           were chosen while HEPAX still occupied home. If a later module
           needs the ROM-only HEPAX's freed address, retry once with its ROM
           heads suspended. Failed module installation rolls back its pages;
           no CPU instruction executes on this unpublished simulator. */
        if(!m && !suspended && sim_find_chip(sim,"HEPAX",0)) {
          suspended=hepax_suspend_rom(sim,&held);
          if(suspended)m=sim_install_module(sim,(char *)module_path,(int)port,false);
        }
        xmlChar *digest = xmlGetProp(n, BAD_CAST "sha256");
        ok = m && (!digest || !strcmp((char *)digest, plugin_module_get_digest(m)));
        xmlFree(digest);
      }
      xmlFree(module_path);
    }
  if(suspended) {
    if(ok)ok=hepax_resume_rom(sim,&held);
    hepax_discard_rom(&held); /* also frees held heads on every failure path */
  }
  if (ok && xmlHasProp(root, BAD_CAST "hp41_xmem")) {
    uint64_t count;
    ok = num(root, "hp41_xmem", 10, &count, false) && count <= 3 &&
         np_hp41_restore_xmem(sim, (unsigned)count);
  }
  if (ok) {
    sim_event(sim, NULL, event_restore_starting, 0, 0, NULL);
    ok = contents(sim, root, true);
    if (ok && np_lp_present(sim)) ok = np_lp_state_valid(sim);
    if (ok && slot->side && strcmp(model,"65")) {
      chip_t *reader=sim_find_chip(sim,"CRC",0);
      int reg=reader ? sim_find_register(sim,reader,"inserted") : -1;
      uint64_t inserted;
      ok=reg>=0 && sim_read_register(sim,reader,reg,0,&inserted) &&
         (inserted!=0)==(*media==NULL);
    }
    /* HP-65 program pointers are part of the storage-controller state.
       Reject inconsistent marker arrays before executing any restored ROM. */
    chip_t *cpu = sim_get_next_chip(sim, NULL);
    int length_reg = cpu ? sim_find_register(sim, cpu, "hp65_length") : -1;
    if (ok && length_reg >= 0) {
      uint64_t length = 0, word = 0;
      unsigned main_markers = 0, sub_markers = 0;
      int program = sim_find_register(sim, cpu, "hp65_program");
      ok = sim_read_register(sim, cpu, length_reg, 0, &length) &&
           (length == 102 || length == 103) && program >= 0;
      for (unsigned i = 0; ok && i < length; i++) {
        ok = sim_read_register(sim, cpu, program, i, &word);
        if (!i) ok = ok && word == 63;
        else {
          main_markers += word == 61;
          sub_markers += word == 57;
        }
      }
      ok = ok && main_markers == 1 && sub_markers == (length == 103);
    }
    for (chip_t *c=sim_get_next_chip(sim,NULL); ok && c; c=sim_get_next_chip(sim,c))
      if (sim_get_chip_info(sim,c)->type==CHIP_WOODSTOCK_PICK)
        ok=pick_state_valid(sim,c);
    if (ok) {
      /* A state from before the model had a power switch recorded it at 0,
         now OFF: the restored power flag decides (power_switch.h). */
      if (!np_lp_present(sim)) np_power_switch_sync(sim); /* the board has no CPU power flag */
      sim_event(sim, NULL, event_restore_completed, 0, 0, NULL);
    }
  }
  if (ok && *peripheral_notice)
    np_state_notice_set(peripheral_notice);
  else if (!ok)
    np_state_notice_set(NULL);
  int platform = calcdef_get_platform(sim_get_calcdef(sim));
  if (ok && (platform == PLATFORM_COCONUT || platform == PLATFORM_KANGAROO)) {
    xmlChar *id = xmlGetProp(root, BAD_CAST "overlay");
    xmlChar *text = xmlGetProp(root, BAD_CAST "overlay_text");
    xmlChar *views = xmlGetProp(root, BAD_CAST "dm41_views");
    *dm41_views = views ? (unsigned)strtoul((const char *)views, NULL, 10) : 0;
    xmlFree(views);
    *overlay_id = id ? strdup((const char *)id) : NULL;
    *overlay_text = text ? strdup((const char *)text) : NULL;
    xmlFree(id);
    xmlFree(text);
  }
  if (ok)
    for (xmlNode *n = root->children; n; n = n->next)
      if (is(n, "listing-notes")) {
        *notes = xmlCopyNode(n, 1);
        break;
      }
  xmlFreeDoc(doc);
  return ok;
}
