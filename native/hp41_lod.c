/* SPDX-License-Identifier: GPL-3.0-only
 * V41 LOD interchange. Format and register meanings follow V41 R9O's
 * HP41File.cpp; this parser performs validation on an unpublished simulator.
 */
#include "app.h"
#include "path_trust.h"
#include "breakpoint.h"
#include "hp41_dump.h"
#include "hp41_ports.h"
#include "arch.h"
#include "platform.h"
#include "digit_ops.h"
#include "proc_int.h"
#include "proc_nut.h"
#include "mod1_file.h"
#include "hepax.h"
#include <errno.h>
#include <fcntl.h>
#include <stdarg.h>
#include <stdlib.h>
#include <sys/stat.h>
#include <sys/types.h>
#if defined(_WIN32)
#include <io.h>
#include <windows.h>
#else
#include <unistd.h>
#if defined(__ANDROID__)
#include <linux/fs.h>
#include <sys/syscall.h>
#endif
#endif
#include <string.h>
#include <strings.h>
#include <ctype.h>
typedef struct {
  char *arg[20];
  unsigned count;
} line;
typedef struct {
  char *text;
  line *lines;
  size_t count;
  const char *path, *model;
  int hepax_page;
} lod;
static bool number(const char *s, uint64_t max, uint64_t *out) {
  if (!s || !*s)
    return false;
  uint64_t v = 0;
  for (; *s; s++) {
    unsigned c = (unsigned char)*s, d = c >= '0' && c <= '9'   ? c - '0'
                                        : c >= 'a' && c <= 'f' ? c - 'a' + 10
                                        : c >= 'A' && c <= 'F' ? c - 'A' + 10
                                                               : 99;
    if (d >= 16 || d > max || v > (max - d) / 16)
      return false;
    v = v * 16 + d;
  }
  *out = v;
  return true;
}
static const char *base(const char *p) {
  const char *b = p;
  for (; *p; p++)
    if (*p == '/' || *p == '\\')
      b = p + 1;
  return b;
}
static bool path_for(lod *l, sim_t *sim, const char *name,
                     const char *extension, const char *folder,
                     char out[4096]) {
  char decoded[2048];
  size_t j = 0;
  for (size_t i = 0; name[i]; i++) {
    if (j + 1 >= sizeof decoded)
      return false;
    if (!strncmp(name + i, "%20", 3)) {
      decoded[j++] = ' ';
      i += 2;
    } else
      decoded[j++] = name[i];
  }
  decoded[j] = 0;
  /* A .LOD file may come from someone else: a name that is absolute, a
     network share or climbs with ".." is reduced to its file name, so it is
     only looked for beside the .LOD and in the module folders. */
  if (!np_path_plain_relative(decoded)) {
    const char *leaf = np_path_leaf(decoded);
    if (!leaf)
      return false;
    memmove(decoded, leaf, strlen(leaf) + 1);
  }
  char suffix_buf[8];
  const char *roots[] = {l->path, l->path, "", sim_get_ncd_fn(sim),
                         sim_get_ncd_fn(sim), sim_get_ncd_fn(sim)};
  /* Prefer siblings of the LOD. Accept complete filenames as well as
     extensionless V41 names (which may themselves contain dots). */
  for (unsigned variant = 0; variant < 3; variant++) {
    snprintf(suffix_buf, sizeof suffix_buf, "%s", variant ? extension : "");
    if (variant == 2)
      for (char *p = suffix_buf; *p; p++) *p = (char)tolower((unsigned char)*p);
    for (unsigned i = 0; i < 6; i++) {
      int n;
      if (i == 2)
        n = snprintf(out, 4096, "%s%s", decoded, suffix_buf);
      else
        n = snprintf(out, 4096, "%.*s%s%s%s", (int)(base(roots[i]) - roots[i]),
                     roots[i], i == 1 ? folder : i == 3 ? "../modules/"
                                             : i == 4 ? "../../" : i == 5 ? "../../modules/" : "",
                     i >= 3 ? base(decoded) : decoded, suffix_buf);
      if (n <= 0 || n >= 4096) continue;
      FILE *f = fopen(out, "rb");
      if (f) { fclose(f); return true; }
    }
  }
  return false;
}
static chip_t *chip_type(sim_t *sim, chip_type_t type) {
  for (chip_t *c = sim_get_next_chip(sim, NULL); c;
       c = sim_get_next_chip(sim, c))
    if (sim_get_chip_info(sim, c)->type == type)
      return c;
  return NULL;
}
static bool set(sim_t *sim, chip_type_t type, const char *name, int index,
                uint64_t value) {
  chip_t *c = chip_type(sim, type);
  if (!c)
    return false;
  int r = sim_find_register(sim, c, (char *)name);
  if (r < 0)
    return false;
  const reg_info_t *info = sim_get_register_info(sim, c, r);
  return index >= 0 && index < info->array_element_count &&
         (info->element_bits >= 64 || !(value >> info->element_bits)) &&
         sim_write_register(sim, c, r, index, &value);
}
typedef struct {
  const char *lod_name;
  chip_type_t chip;
  const char *reg;
  unsigned index;
  uint64_t max;
} mapping;
#define CPU(name, reg, max) {name, CHIP_NUT_CPU, reg, 0, max}
#define LCD(name, reg, max) {name, CHIP_COCONUT_LCD, reg, 0, max}
#define TIMER(name, reg, index, max) {name, CHIP_PHINEAS, reg, index, max}
#define WORD UINT64_C(0xffffffffffffff)
static const mapping maps[] = {
    CPU(":A_REG", "a", WORD),
    CPU(":B_REG", "b", WORD),
    CPU(":C_REG", "c", WORD),
    CPU(":M_REG", "m", WORD),
    CPU(":N_REG", "n", WORD),
    CPU(":G_REG", "g", 255),
    CPU(":F_REG", "fo", 255),
    CPU(":P_REG", "p", 13),
    CPU(":Q_REG", "q", 13),
    CPU(":PT_REG", "q_sel", 1),
    CPU(":KEY_REG", "key_buf", 255),
    CPU(":CARRY", "carry", 1),
    CPU(":KEYDOWN", "key_down", 1),
    CPU(":PC_REG", "pc", 65535),
    CPU(":perph_selected", "pf_addr", 255),
    CPU(":ram_selected", "ram_addr", 1023),
    {":RET_STK0", CHIP_NUT_CPU, "stack", 0, 65535},
    {":RET_STK1", CHIP_NUT_CPU, "stack", 1, 65535},
    {":RET_STK2", CHIP_NUT_CPU, "stack", 2, 65535},
    {":RET_STK3", CHIP_NUT_CPU, "stack", 3, 65535},
    LCD(":DIS_A_REG", "a", UINT64_C(0xffffffffffff)),
    LCD(":DIS_B_REG", "b", UINT64_C(0xffffffffffff)),
    LCD(":DIS_C_REG", "c", UINT64_C(0xffffffffffff)),
    LCD(":DIS_ANNUN_REG", "ann", 0xfff),
    LCD(":dis_mode", "enable", 1),
    TIMER(":CLOCK_A", "clock", 0, WORD),
    TIMER(":CLOCK_B", "clock", 1, WORD),
    TIMER(":ALARM_A", "alarm", 0, WORD),
    TIMER(":ALARM_B", "alarm", 1, WORD),
    TIMER(":TIMER_SCR_A", "scratch", 0, WORD),
    TIMER(":TIMER_SCR_B", "scratch", 1, WORD),
    TIMER(":INT_TIMER_A", "it_terminal_count", 0, 0xfffff),
    TIMER(":INT_TIMER_B", "interval_timer", 0, 0xfffff),
    TIMER(":ACC_FACTOR", "accuracy_factor", 0, 0x1fff),
    TIMER(":TIMER_STATUS", "status", 0, 0x1fff),
    TIMER(":TIMER_SEL", "timer_sel", 0, 1)};
/* 0.16: V41 gives module RAM the next free blocks in $MODULE order; this
   build addresses it by port (src/proc.c). load_lod places the modules so the
   addresses agree; when no placement does, RAM lines at missing addresses
   are skipped and counted for the notice. */
static bool ram_tolerant;
static unsigned ram_dropped;
static bool apply(sim_t *sim, line *l) {
  const char *key = l->arg[0];
  uint64_t v;
  nut_reg_t *n = get_chip_data(sim->first_chip);
  for (unsigned i = 0; i < sizeof maps / sizeof *maps; i++)
    if (!strcasecmp(key, maps[i].lod_name)) {
      /* Validate always; apply only when this calculator has the chip.
       * V41 saves timer lines for every CV/CX (its CV has a built-in
       * clock), while native models the Phineas chip on the CX only. */
      if (!(l->count == 2 && number(l->arg[1], maps[i].max, &v)))
        return false;
      if (!chip_type(sim, maps[i].chip))
        return true;
      bool ok = set(sim, maps[i].chip, maps[i].reg, maps[i].index, v);
      if (ok && !strcmp(maps[i].reg, "carry"))
        n->prev_carry = v;
      return ok;
    }
  if (!strcasecmp(key, ":RAM")) {
    uint64_t address, data = 0;
    if (l->count != 9 || !number(l->arg[1], 1023, &address))
      return false;
    for (unsigned i = 2; i < 9; i++) {
      if (!number(l->arg[i], 255, &v))
        return false;
      data = (data << 8) | v;
    }
    if (sim_write_ram(sim, (addr_t)address, &data)) return true;
    if (!ram_tolerant) return false;
    ram_dropped += data != 0;
    return true;
  }
  if (!strcasecmp(key, ":HPIL_REG")) {
    if (l->count != 10)
      return false;
    for (unsigned i = 0; i < 9; i++)
      if (!number(l->arg[i + 1], 255, &v) ||
          !set(sim, CHIP_GRAPENUTS, "register", i, v))
        return false;
    return true;
  }
  if (!strcasecmp(key, ":FI_REG")) {
    if (l->count < 2 || l->count > 4 || !number(l->arg[1], 0x3fff, &v))
      return false;
    for (unsigned i = 0; i < 14; i++)
      n->ext_flag[i] = (v >> i) & 1;
    for (unsigned i = 2; i < l->count; i++) {
      if (!number(l->arg[i], 0x3fff, &v))
        return false;
      if (i == 2) {
        /* Second word is the timer's pending service-request state
           (V41 FI_REG_Timer; HP41Timer.cpp only ever sets bits 0x1000
           and 0x2000 in it). Merge those into the Nut FI lines the
           same way V41 merges them when the timer activates. */
        n->ext_flag[12] |= (v >> 12) & 1;
        n->ext_flag[13] |= (v >> 13) & 1;
      } else if (i == 3 && v && !set(sim, CHIP_BLINKY, "flags", 0, v))
        return false;
    }
    return true;
  }
  if (!strcasecmp(key, ":active_bank")) {
    if (l->count != 2 || strlen(l->arg[1]) != 16)
      return false;
    for (unsigned i = 0; i < 16; i++) {
      unsigned b = l->arg[1][15 - i] - '1';
      if (b >= 4)
        return false;
      n->active_bank[i] = n->prog_mem_page[b][i] ? b : 0;
    }
    return true;
  }
  if (!strcasecmp(key, ":BREAKPT")) {
    uint64_t enabled, address;
    if (l->count != 3 || !number(l->arg[1], 1, &enabled) ||
        !number(l->arg[2], 0x3ffff, &address))
      return false;
    /* Bank-qualified records (V41 stores bank in bits 16-17) install
     * through the shared helper; the record parser has no np_app, so a
     * minimal proxy points it at this simulator. */
    np_app proxy = {0};
    proxy.sim = sim;
    proxy.pressed = NP_NO_KEY;
    return np_breakpoint_lod_import(&proxy, (unsigned)enabled,
                                    (unsigned)address);
  }
  if (l->count != 2)
    return false;
  if (!strcasecmp(key, ":ST_REG") || !strcasecmp(key, ":XST_REG")) {
    unsigned first = !strcasecmp(key, ":ST_REG") ? 0 : 8, bits = first ? 6 : 8;
    if (!number(l->arg[1], first ? 63 : 255, &v))
      return false;
    for (unsigned i = 0; i < bits; i++)
      n->s[first + i] = (v >> i) & 1;
    return true;
  }
  if (!strcasecmp(key, ":sleep_mode")) {
    if (!number(l->arg[1], 2, &v))
      return false;
    n->awake = v == 0;
    return true;
  }
  if (!strcasecmp(key, ":hex_mode")) {
    if (!number(l->arg[1], 1, &v))
      return false;
    n->decimal = !v;
    return true;
  }
  if (!strcasecmp(key, ":perph_in_control"))
    return number(
        l->arg[1], 0,
        &v); // V41 doesn't store the selected smart-peripheral number.
  if (!strcasecmp(key, ":BATTERY"))
    return number(l->arg[1], 1, &v);
  return false;
}
/* Why the last import was rejected, when known (otherwise empty). */
static char lod_error[512];
const char *np_hp41_lod_error(void) { return lod_error; }

/* A $MODULE that cannot be installed is rejected, never relocated: name the
   fixed page that is already occupied, or say no port satisfies it. */
static void explain_unplaced(sim_t *sim, const char *path, const char *name) {
  FILE *f = fopen(path, "rb");
  mod1_file_header_t header;
  snprintf(lod_error, sizeof lod_error,
           "Module %s cannot be placed: no free HP-41 port satisfies its page "
           "positions. Nothing was relocated.", name);
  if (!f) return;
  long length = fseek(f, 0, SEEK_END) == 0 ? ftell(f) : -1;
  rewind(f);
  if (length > 0 && mod1_read_file_header(f, &header) &&
      mod1_validate_file_header(&header, (size_t)length))
    for (unsigned i = 0; i < header.NumPages; i++) {
      mod1_file_page_t page;
      if (!(header.FileFormat[3] == '2' ? mod2_read_page(f, &page) : mod1_read_page(f, &page)))
        break;
      if (page.Page > 0x0f || !page.Bank || page.Bank > 4) continue;
      plugin_module_t *owner = NULL;
      if (sim_get_page_info(sim, page.Bank - 1, page.Page, &owner, NULL, NULL)) {
        snprintf(lod_error, sizeof lod_error,
                 "Module %s needs its fixed page %X (bank %d), which is already "
                 "occupied by %s. V41 configurations with explicit pages are "
                 "imported to those pages or rejected; nothing was relocated.",
                 name, page.Page, page.Bank,
                 owner ? plugin_module_get_name(owner) : "the operating system");
        break;
      }
    }
  fclose(f);
}

static bool load_lod(sim_t *sim, void *ref) {
  lod *l = ref;
  bool system = false, has_ram = false;
  sim_reset(sim);
  /* Port plan for V41's count-based RAM layout (see apply). */
  np_port_module planned_info[4];
  int planned_saved[4], planned[4];
  unsigned planned_count = 0, ordinal = 0;
  bool overflow = false;
  for (size_t i = 0; i < l->count; i++) {
    line *t = &l->lines[i];
    char found[4096];
    if (strcasecmp(t->arg[0], "$MODULE") || t->count != 2 || !strncasecmp(base(t->arg[1]), "NUT-", 4)) continue;
    if (planned_count == 4) { overflow = true; break; }
    memset(&planned_info[planned_count], 0, sizeof planned_info[planned_count]);
    if (path_for(l, sim, t->arg[1], ".MOD", "MOD/", found)) np_port_module_read(found, &planned_info[planned_count]);
    planned_count++;
  }
  /* Where first-free placement would put them (fixed pages decide their
     port), so a plan only moves modules when addresses require it. */
  unsigned taken = 0;
  for (unsigned i = 0; i < planned_count; i++) {
    int port = (int)planned_info[i].fixed_port;
    if (!port || taken >> port & 1)
      for (port = 1; port <= 4 && taken >> port & 1; port++) {}
    planned_saved[i] = port <= 4 ? port : 1;
    taken |= 1u << planned_saved[i];
  }
  int moved = overflow ? -1 : np_ports_for_count_layout(planned_info, planned_saved, planned_count,
                                                         sim_hp41_ram_present(sim), planned);
  ram_tolerant = moved < 0;
  ram_dropped = 0;
  for (size_t i = 0; i < l->count; i++) {
    line *t = &l->lines[i];
    const char *key = t->arg[0];
    if (!strcasecmp(key, "$MODULE")) {
      if (t->count != 2)
        return false;
      const char *name = base(t->arg[1]);
      char expected[32];
      snprintf(expected, sizeof expected, "NUT-%s", l->model + 2);
      if (!strncasecmp(name, "NUT-", 4)) {
        char actual[64];
        snprintf(actual, sizeof actual, "%s", name);
        char *dot = strrchr(actual, '.');
        if (dot)
          *dot = 0;
        if (system || strcasecmp(actual, expected))
          return false;
        system = true;
        continue;
      }
      char path[4096];
      if (!path_for(l, sim, t->arg[1], ".MOD", "MOD/", path))
        return false;
      np_app trial = {.sim = sim};
      np_port_module ports[4], candidate;
      if (np_ports_current(&trial, ports) && np_port_module_read(path, &candidate) &&
          np_ports_peripheral_conflict(ports, &candidate, 0, lod_error, sizeof lod_error))
        return false;
      bool installed = false;
      if (moved >= 0 && ordinal < planned_count && !plugin_module_get_by_port(sim, planned[ordinal]))
        installed = sim_install_module(sim, path, planned[ordinal], false) != NULL;
      ordinal++;
      for (int port = 1; port <= 4 && !installed; port++)
        if (!plugin_module_get_by_port(sim, port))
          installed = sim_install_module(sim, path, port, false) != NULL;
      if (!installed) {
        /* Pure extended-RAM modules do not need a ROM port. This also
           permits an automatically generated memory sidecar after all four
           physical ports have already been occupied. */
        FILE *memory = fopen(path, "rb");
        mod1_file_header_t header;
        bool valid = memory && mod1_read_file_header(memory, &header) &&
                     mod1_validate_file_header(&header, MOD1_HEADER_SIZE) &&
                     fgetc(memory) == EOF && !ferror(memory) &&
                     header.NumPages == 0 && header.MemModules == 0 &&
                     header.Hardware == HARDWARE_NONE && header.XMemModules;
        if (memory) fclose(memory);
        int count = np_hp41_xmem_count(sim);
        if (!valid) {
          explain_unplaced(sim, path, t->arg[1]);
          return false;
        }
        if (count < 0 ||
            !np_hp41_ensure_xmem(sim, (unsigned)count + header.XMemModules))
          return false;
      }
    } else if (key[0] == ':') {
      if (!strcasecmp(key, ":RAM"))
        has_ram = true;
    } else if (!strcasecmp(key, "$GET")) {
      if (t->count != 2)
        return false;
    } else if (!strcasecmp(key, "$TCPIP") || !strcasecmp(key, "$UDP")) {
      // Imported files never initiate network connections. Frontends connect
      // explicitly.
      if (t->count < 3 || t->count > 4)
        return false;
    } else if (strcasecmp(key, "$EDITOR") && strcasecmp(key, "$LABELS") &&
               strcasecmp(key, "$RUN") && strcasecmp(key, "$GENLABELS") &&
               strcasecmp(key, "$TYPEMATIC") && strcasecmp(key, "$HOLDTIME"))
      return false;
  }
  if (!system)
    return false;
  int saved_sleep=-1;
  for (size_t i = 0; i < l->count; i++) {
    if (l->lines[i].arg[0][0] == ':' && !apply(sim, &l->lines[i]))
      return false;
    if(!strcasecmp(l->lines[i].arg[0],":sleep_mode")) {
      uint64_t mode;
      if(l->lines[i].count!=2 || !number(l->lines[i].arg[1],2,&mode))return false;
      saved_sleep=(int)mode;
    }
  }
  nut_reg_t *n = get_chip_data(sim->first_chip);
  n->kb_state = n->key_down ? KB_PRESSED : KB_IDLE;
  /* LCD enable is a direct register write above. Restore events synchronize
     its cached CPU flag before any fallback sleep-state interpretation. */
  sim_event(sim, NULL, event_restore_completed, 0, 0, NULL);
  if(l->hepax_page>=0) {
    chip_t *h=sim_find_chip(sim,"HEPAX",0);
    uint64_t page=(unsigned)l->hepax_page;
    if(!h || !sim_write_register(sim,h,sim_find_register(sim,h,"rom_page"),0,&page))return false;
  } else {
    /* V41 promotes saved deep sleep with DisplayOn to light sleep before
       reconfiguring HEPAX (HP41File.cpp LoadConfig). */
    bool deep=(saved_sleep>=0?saved_sleep==2:!n->awake) && !n->display_enable;
    if(!hepax_reconfigure(sim,deep))return false;
  }
  sim_rambox_reconfigure(sim); /* V41 reapplies the saved parity latch after register records. */
  bool initialized = has_ram;
  for (size_t i = 0; i < l->count; i++)
    if (!strcasecmp(l->lines[i].arg[0], "$GET")) {
      if (!initialized) {
        sim_start(sim);
        sim_advance(sim, 100000);
        sim_stop(sim);
        initialized = true;
      }
      char path[4096];
      if (!path_for(l, sim, l->lines[i].arg[1], ".RAW", "RAW/", path))
        return false;
      np_app temporary = {0};
      temporary.sim = sim;
      temporary.pressed = NP_NO_KEY;
      if (!np_hp41_import_raw(&temporary, path))
        return false;
    }
  return true;
}
bool np_hp41_import_lod(np_app *a, const char *path) {
  if (!a || !path ||
      calcdef_get_platform(sim_get_calcdef(a->sim)) != PLATFORM_COCONUT)
    return false;
  FILE *f = fopen(path, "rb");
  if (!f)
    return false;
  if (fseek(f, 0, SEEK_END)) {
    fclose(f);
    return false;
  }
  long size = ftell(f);
  rewind(f);
  if (size <= 0 || size > 1024 * 1024) {
    fclose(f);
    return false;
  }
  lod l = {.hepax_page=-1};
  lod_error[0] = 0;
  l.path = path;
  l.model = a->kml->model;
  l.text = malloc((size_t)size + 1);
  l.lines = calloc(8192, sizeof(line));
  if (!l.text || !l.lines) {
    free(l.text);
    free(l.lines);
    fclose(f);
    return false;
  }
  bool ok = fread(l.text, 1, (size_t)size, f) == (size_t)size;
  fclose(f);
  l.text[size] = 0;
  if (memchr(l.text, 0, (size_t)size))
    ok = false;
  for (char *p = l.text; ok && *p;) {
    char *end = strchr(p, '\n');
    if (end)
      *end++ = 0;
    else
      end = p + strlen(p);
    /* V41 replaces register lines when saving, but preserves standalone
       comments. Attach this extension only to PC_REG so it expires there. */
    char *q=p;while(isspace((unsigned char)*q))q++;
    char *comment = strchr(q, ';');
    const char *marker="; Nonpareil HEPAX ROM page";
    size_t marker_len=strlen(marker);
    if(comment && !strncmp(comment,marker,marker_len)) {
      if(strncasecmp(q,":PC_REG",7) || !isspace((unsigned char)q[7])){ok=false;break;}
      char *value=comment+marker_len;
      if(*value && !isspace((unsigned char)*value)){ok=false;break;}
      while(isspace((unsigned char)*value))value++;
      char *tail=value+strlen(value);
      while(tail>value && isspace((unsigned char)tail[-1]))*--tail=0;
      uint64_t page;
      if(l.hepax_page>=0 || !number(value,15,&page)){ok=false;break;}
      l.hepax_page=(int)page;
    }
    if (comment)
      *comment = 0;
    while (isspace((unsigned char)*p))
      p++;
    if (*p && *p != '*') {
      if (l.count == 8192) {
        ok = false;
        break;
      }
      line *t = &l.lines[l.count++];
      while (*p) {
        if (t->count == 20) {
          ok = false;
          break;
        }
        t->arg[t->count++] = p;
        while (*p && !isspace((unsigned char)*p))
          p++;
        if (*p)
          *p++ = 0;
        while (isspace((unsigned char)*p))
          p++;
      }
    }
    p = end;
  }
  np_state_notice_set("");
  if (ok)
    ok = np_reconfigure(a, load_lod, &l);
  if (ok && ram_tolerant && ram_dropped) {
    char notice[400];
    snprintf(notice, sizeof notice,
             "V41 gives module memory the next free addresses; a real HP-41 gives each port its own (82106A guide "
             "82106-90006, 82180A manual p. 20), and no placement of these modules keeps them. %u nonzero "
             "register%s at addresses this configuration does not have %s not restored.", ram_dropped,
             ram_dropped == 1 ? "" : "s", ram_dropped == 1 ? "was" : "were");
    np_state_notice_set(notice);
  }
  ram_tolerant = false;
  free(l.lines);
  free(l.text);
  return ok;
}

typedef struct {
  char *text;
  size_t length, capacity;
  bool ok;
} output;
static void append(output *out, const char *format, ...) {
  if (!out->ok)
    return;
  va_list args;
  va_start(args, format);
  int size = vsnprintf(NULL, 0, format, args);
  va_end(args);
  if (size < 0 || out->length + (size_t)size + 1 > 1024 * 1024) {
    out->ok = false;
    return;
  }
  size_t need = out->length + (size_t)size + 1;
  if (need > out->capacity) {
    size_t capacity = need * 2;
    char *p = realloc(out->text, capacity);
    if (!p) {
      out->ok = false;
      return;
    }
    out->text = p;
    out->capacity = capacity;
  }
  va_start(args, format);
  vsnprintf(out->text + out->length, out->capacity - out->length, format, args);
  va_end(args);
  out->length += (size_t)size;
}
static bool get(sim_t *sim, chip_type_t type, const char *name, int index,
                uint64_t *out) {
  chip_t *c = chip_type(sim, type);
  if (!c)
    return false;
  int r = sim_find_register(sim, c, (char *)name);
  return r >= 0 && sim_read_register(sim, c, r, index, out);
}

/* ---- Module export: direct references and QROM sidecars ---- */

/* An installed page belonging to one plugin module. */
typedef struct {
  unsigned bank, page;
  bool ram, write_enable;
  int origin; /* zero-based page index in the module's MOD file */
} installed_page;

/* FNV-1a 64 over the module identity and current page content; makes
   sidecar filenames content-addressed and therefore immutable. */
static uint64_t content_hash(uint64_t h, const void *data, size_t length) {
  const unsigned char *p = data;
  for (size_t i = 0; i < length; i++) {
    h ^= p[i];
    h *= UINT64_C(0x100000001b3);
  }
  return h;
}

static bool module_installed_pages(sim_t *sim, plugin_module_t *module,
                                    installed_page pages[80],
                                    unsigned *count) {
  *count = 0;
  for(unsigned origin=0;origin<255;origin++) {
    unsigned bank,page;bool ram,write_enable;
    if(!sim_module_page_info(sim,module,origin,&bank,&page,&ram,&write_enable))continue;
    if(*count==80)return false;
    pages[(*count)++]=(installed_page){bank,page,ram,write_enable,(int)origin};
  }
  return true;
}

/* True when the module file's own metadata already describes the
   installed placement exactly: every page fixed-address, read-only, and
   present at (Bank-1, Page). Such modules are referenced directly and
   need no sidecar. */
static bool placement_matches_file(FILE *f, const mod1_file_header_t *header,
                                    const installed_page *installed,
                                    unsigned count) {
  if (count != header->NumPages || count > 80)
    return false;
  long position = ftell(f);
  if (position < 0)
    return false;
  for (unsigned i = 0; i < count; i++) {
    mod1_file_page_t page;
    bool read = header->FileFormat[3] == '2' ? mod2_read_page(f, &page)
                                             : mod1_read_page(f, &page);
    /* Always restore the position so callers re-reading from here (the
     * sidecar writer) see the pages from the start. */
    if (!read || page.Page > 0x0f || page.RAM || page.PageGroup ||
        page.Bank != installed[i].bank + 1 || page.Page != installed[i].page) {
      if (fseek(f, position, SEEK_SET) != 0)
        return false;
      return false;
    }
  }
  return fseek(f, position, SEEK_SET) == 0;
}

typedef struct {
  char path[4200];
  char name[256];
} sidecar_result;

/* Maximum module stem for published names: stem + '-' + 16 hash hex
 * digits + ".mod" must fit sidecar_result.name without truncation. */
#define NP_LOD_MAX_STEM 180

/* Directory prefix of the LOD path (both separators, for Windows).
 * Returns false when the path is too long. A path without any separator
 * targets the current directory explicitly; a separator directly after
 * a drive letter or at the start of the path is kept as part of the
 * directory so root-targeted exports do not fall back to the working
 * directory. */
static bool split_directory(const char *lod_path, char directory[4096],
                            const char **separator) {
  size_t length = strlen(lod_path);
  if (length == 0 || length >= 4096)
    return false;
  memcpy(directory, lod_path, length + 1);
  char *slash = strrchr(directory, '/');
  char *backslash = strrchr(directory, '\\');
  if (backslash && (!slash || backslash > slash))
    slash = backslash;
  if (!slash) {
    directory[0] = '.';
    directory[1] = 0;
    *separator = "/";
    return true;
  }
  bool anchored = slash == directory ||
                  (slash == directory + 2 && directory[1] == ':' &&
                   isalpha((unsigned char)directory[0]));
  if (anchored) {
    slash[1] = 0; /* keep the root slash (or drive root) in the directory */
    *separator = "";
  } else {
    char cut = *slash;
    *slash = 0;
    *separator = cut == '\\' ? "\\" : "/";
  }
  return true;
}

/* True when the file at path is exactly these bytes (and nothing more). */
static bool destination_matches(const char *path, const uint8_t *bytes,
                                size_t length) {
  FILE *check = fopen(path, "rb");
  if (!check)
    return false;
  bool same = false;
  uint8_t existing[8192];
  size_t at = 0;
  while (at < length) {
    size_t want = length - at;
    if (want > sizeof existing)
      want = sizeof existing;
    if (fread(existing, 1, want, check) != want ||
        memcmp(existing, bytes + at, want))
      break;
    at += want;
  }
  if (at == length && fgetc(check) == EOF && !ferror(check))
    same = true;
  fclose(check);
  return same;
}

/* Publish bytes beside the LOD under an exclusive unique temp name, then
 * rename into place. A file that already exists at the destination is
 * reused only when byte-identical; any difference (hash collision or a
 * user file) fails the export instead of overwriting. Every newly created
 * file is registered for rollback. */
static bool publish_module_file(const char *directory, const char *separator,
                                const char *filename, const uint8_t *bytes,
                                size_t length, char **created,
                                unsigned *created_count) {
  char path[4200];
  if (snprintf(path, sizeof path, "%s%s%s", directory, separator, filename) >=
      (int)sizeof path)
    return false; /* path too long: reject rather than truncate */
  if (destination_matches(path, bytes, length))
    return true; /* byte-identical file already published: reuse it */
  int fd = -1;
  char temp[4250];
  for (unsigned attempt = 0; attempt < 64; attempt++) {
    if (snprintf(temp, sizeof temp, "%s%s%s.%u.tmp", directory, separator,
                 filename, attempt) >= (int)sizeof temp)
      return false; /* temp name too long: reject rather than truncate */
#if defined(_WIN32)
    fd = _open(temp, _O_WRONLY | _O_CREAT | _O_EXCL | _O_BINARY, _S_IWRITE);
#else
    fd = open(temp, O_WRONLY | O_CREAT | O_EXCL, 0644);
#endif
    if (fd >= 0)
      break;
  }
  if (fd < 0)
    return false;
  FILE *out = fdopen(fd, "wb");
  bool ok = false;
  if (out) {
    ok = fwrite(bytes, 1, length, out) == length && fflush(out) == 0;
#if defined(_WIN32)
    ok = _commit(_fileno(out)) == 0 && ok;
#else
    ok = fsync(fileno(out)) == 0 && ok;
#endif
    ok = fclose(out) == 0 && ok; /* close always runs; result counts */
  } else {
#if defined(_WIN32)
    _close(fd);
#else
    close(fd);
#endif
  }
  if (!ok) {
    remove(temp);
    return false;
  }
  /* Publish without clobbering: a hard link fails with EEXIST if the
   * destination appeared after the initial byte-compare check, which is
   * exactly the collision we refuse; only then re-compare and reuse. */
#if defined(_WIN32)
  if (!MoveFileExA(temp, path, MOVEFILE_WRITE_THROUGH)) {
    DWORD error = GetLastError();
    remove(temp);
    if (error != ERROR_FILE_EXISTS && error != ERROR_ALREADY_EXISTS)
      return false;
    return destination_matches(path, bytes, length);
  }
#else
#if defined(__ANDROID__)
  /* Android SELinux denies hard links even inside the application's own
     writable directory. Atomic no-replace rename preserves the same
     publication/collision guarantees without requiring link permission. Use
     the syscall rather than the API-30 libc wrapper (our minimum is 23).
     Unsupported kernels/filesystems fail safely; never fall back to an
     overwriting rename. */
  int published = (int)syscall(SYS_renameat2, AT_FDCWD, temp, AT_FDCWD, path,
                               RENAME_NOREPLACE);
#elif defined(__EMSCRIPTEN__)
  /* MEMFS has no hard links. The browser bridge runs synchronously on one
     thread; exclusive creation still prevents clobbering an existing file.
     No consumer can observe a partial write during this bridge call. */
  int published = -1;
  int target = open(path, O_WRONLY | O_CREAT | O_EXCL, 0644);
  if (target >= 0) {
    size_t offset = 0;
    while (offset < length) {
      ssize_t n = write(target, bytes + offset, length - offset);
      if (n <= 0) break;
      offset += (size_t)n;
    }
    bool complete = close(target) == 0 && offset == length;
    if (complete) published = 0;
    else { remove(path); errno = EIO; }
  }
#else
  int published = link(temp, path);
#endif
  if (published != 0) {
    int error = errno;
    remove(temp);
    if (error != EEXIST)
      return false;
    return destination_matches(path, bytes, length);
  }
#if !defined(__ANDROID__)
  remove(temp);
#endif
#endif
  char *saved_path = *created_count < 16 ? strdup(path) : NULL;
  if (!saved_path) {
    remove(path); /* publication cannot succeed without rollback tracking */
    return false;
  }
  created[(*created_count)++] = saved_path;
  return true;
}

/* Read a file fully into a bounded buffer. */
static bool read_file_bounded(const char *path, uint8_t **bytes,
                              size_t *length, size_t limit) {
  FILE *f = fopen(path, "rb");
  if (!f)
    return false;
  if (fseek(f, 0, SEEK_END) != 0) {
    fclose(f);
    return false;
  }
  long size = ftell(f);
  rewind(f);
  if (size <= 0 || (size_t)size > limit) {
    fclose(f);
    return false;
  }
  uint8_t *buffer = malloc((size_t)size);
  if (!buffer) {
    fclose(f);
    return false;
  }
  bool ok = fread(buffer, 1, (size_t)size, f) == (size_t)size;
  fclose(f);
  if (!ok) {
    free(buffer);
    return false;
  }
  *bytes = buffer;
  *length = (size_t)size;
  return true;
}

/* MOD2 sidecar with the module's current installed state: fixed pages at
 * the installed addresses, current ROM/RAM words, per-page metadata from
 * the paired originals, header identity preserved. The content-addressed
 * name makes published files immutable. */
static bool write_sidecar(sim_t *sim, plugin_module_t *module, FILE *f,
                          const mod1_file_header_t *header,
                          const installed_page *installed, unsigned count,
                          const char *lod_path, const char *module_file,
                          sidecar_result *result, char **created,
                          unsigned *created_count) {
  if (count == 0 || count > 80 || header->NumPages != count)
    return false;
  /* Validate the published-name stem before any allocation so the
   * overlong-name rejection cannot leak the serialization buffer. */
  const char *stem_dot = strrchr(module_file, '.');
  size_t stem_check = stem_dot ? (size_t)(stem_dot - module_file)
                               : strlen(module_file);
  if (stem_check == 0 || stem_check > NP_LOD_MAX_STEM)
    return false; /* module stem too long (or empty) for a bounded name */
  long position = ftell(f);
  if (position < 0)
    return false;
  mod1_file_page_t *file_pages = calloc(count, sizeof *file_pages);
  uint8_t *bytes = NULL;
  bool ok = false;
  if (!file_pages)
    return false;
  for (unsigned i = 0; i < header->NumPages; i++) {
    if (header->FileFormat[3] == '2'
            ? !mod2_read_page(f, &file_pages[i])
            : !mod1_read_page(f, &file_pages[i]))
      goto done;
    if (!mod1_validate_page(&file_pages[i])) goto done;
  }
  if (fseek(f, position, SEEK_SET) != 0)
    goto done;
  /* Exact page pairing comes from the core: the loader stored each
   * page's original MOD file index on the Nut page itself, so HEPAX
   * repaging and overlays cannot misassign metadata. Reject rather than
   * guess when any installed page lacks a usable origin. */
  const mod1_file_page_t *paired[80];
  bool origin_seen[255] = {false};
  for (unsigned i = 0; i < count; i++) {
    if (installed[i].origin < 0 ||
        (unsigned)installed[i].origin >= header->NumPages ||
        origin_seen[installed[i].origin])
      goto done;
    origin_seen[installed[i].origin] = true;
    paired[i] = &file_pages[installed[i].origin];
  }
  for (unsigned j = 0; j < header->NumPages; j++)
    if (!origin_seen[j])
      goto done;
  size_t capacity = 729 + (size_t)count * 8260;
  bytes = malloc(capacity);
  if (!bytes)
    goto done;
  size_t length = 0;
  ok = true;
  mod1_file_header_t copy = *header;
  if(copy.Hardware==HARDWARE_WWRAMBOX)copy.HeaderCustom[0]=(uint8_t)plugin_module_get_rambox_bank(module);
  memcpy(copy.FileFormat, "MOD2", 5);
  copy.Original = 0;
  copy.AppAutoUpdate = 0;
  copy.NumPages = (uint8_t)count;
#define PUT(data, size)                                                        \
  do {                                                                         \
    if (length + (size_t)(size) > capacity) {                                  \
      ok = false;                                                              \
      break;                                                                   \
    }                                                                          \
    memcpy(bytes + length, data, (size_t)(size));                              \
    length += (size_t)(size);                                                  \
  } while (0)
  PUT(copy.FileFormat, 5);
  PUT(copy.Title, 50);
  PUT(copy.Version, 10);
  PUT(copy.PartNumber, 20);
  PUT(copy.Author, 50);
  PUT(copy.Copyright, 100);
  PUT(copy.License, 200);
  PUT(copy.Comments, 255);
  PUT(&copy.Category, 1);
  PUT(&copy.Hardware, 1);
  PUT(&copy.MemModules, 1);
  PUT(&copy.XMemModules, 1);
  PUT(&copy.Original, 1);
  PUT(&copy.AppAutoUpdate, 1);
  PUT(&copy.NumPages, 1);
  PUT(copy.HeaderCustom, 32);
  size_t stem_length = stem_check;
  char base_name[NP_LOD_MAX_STEM + 1];
  memcpy(base_name, module_file, stem_length);
  base_name[stem_length] = 0;
  for (char *p = base_name; *p; p++)
    if ((unsigned char)*p <= ' ' || *p == '/' || *p == '\\' || *p == ';' || *p == '%')
      *p = '_';
  for (unsigned i = 0; ok && i < count; i++) {
    /* Hidden bank 4 is the HEPAX/RAM overlay of the bank 0 page; emit it
     * as a bank 1 RAM page so both V41's HEPAX pairing and the native
     * overlay logic reproduce it. */
    unsigned bank = installed[i].bank == 4 ? 0 : installed[i].bank;
    char name[20], id[9];
    memcpy(name, paired[i]->Name, sizeof name);
    memcpy(id, paired[i]->ID, sizeof id);
    name[sizeof name - 1] = 0;
    id[sizeof id - 1] = 0;
    PUT(name, 20);
    PUT(id, 9);
    /* V41 pairs the first RAM record after HEPAX ROM at the ROM's
       address. Export ROM at its physical home, never at its transient
       ROMBLK location, so that pairing cannot move RAM to the wrong page. */
    unsigned physical_page=installed[i].page;
    if(header->Hardware==HARDWARE_HEPAX && !installed[i].ram) {
      int home=hepax_home_page(sim);
      if(home<0){ok=false;break;}
      physical_page=(unsigned)home;
    }
    uint8_t metadata[7] = {(uint8_t)physical_page, 0,
                           (uint8_t)(bank + 1), paired[i]->BankGroup,
                           installed[i].ram,
                           installed[i].ram && !installed[i].write_enable,
                           paired[i]->FAT};
    PUT(metadata, 7);
    for (addr_t offset = 0; ok && offset < 4096; offset++) {
      rom_word_t word = 0;
      if (!sim_module_page_read(sim,module,(unsigned)installed[i].origin,offset,&word)) {
        ok = false;
        break;
      }
      uint8_t word_bytes[2] = {(uint8_t)(word >> 8), (uint8_t)word};
      PUT(word_bytes, 2);
    }
    PUT(paired[i]->PageCustom, 32);
  }
#undef PUT
  /* Structural assertions: header must be exactly the MOD header size and
   * each page exactly the MOD2 page size. Guards against future field
   * loss in the serialization above (a previous edit dropped 34 header
   * bytes and only the re-import caught it). */
  if (ok && length != MOD1_HEADER_SIZE + (size_t)count * 8260)
    ok = false;
  if (ok) {
    uint64_t hash = content_hash(UINT64_C(0xcbf29ce484222325), bytes, length);
    char directory[4096];
    const char *separator;
    if (!split_directory(lod_path, directory, &separator))
      ok = false;
    if (ok && snprintf(result->name, sizeof result->name, "%s-%016llX.mod",
                       base_name, (unsigned long long)hash) >=
                  (int)sizeof result->name)
      ok = false; /* cannot happen with the stem bound; kept as a guard */
    if (ok && snprintf(result->path, sizeof result->path, "%s%s%s", directory,
                       separator, result->name) >= (int)sizeof result->path)
      ok = false;
    if (ok)
      ok = publish_module_file(directory, separator, result->name, bytes,
                               length, created, created_count);
  }
done:
  free(bytes);
  free(file_pages);
  return ok;
}

/* Direct-reference modules (fixed placement, read-only): make sure the
 * module file itself exists beside the LOD. When the source already is
 * the destination the publish step sees identical bytes and reuses it;
 * otherwise the file is copied with a collision-safe content-hashed name
 * when the plain basename is taken by different bytes. */
static bool reference_original(const char *lod_path, const char *module_path,
                               sidecar_result *result, char **created,
                               unsigned *created_count) {
  uint8_t *bytes = NULL;
  size_t length = 0;
  if (!read_file_bounded(module_path, &bytes, &length, 32u * 1024 * 1024))
    return false;
  char directory[4096];
  const char *separator;
  if (!split_directory(lod_path, directory, &separator)) {
    free(bytes);
    return false;
  }
  const char *source_name = base(module_path);
  char filename[256];
  const char *source_ext = strrchr(source_name, '.');
  size_t source_stem = source_ext ? (size_t)(source_ext - source_name) : strlen(source_name);
  if (!source_stem || source_stem > NP_LOD_MAX_STEM) { free(bytes); return false; }
  snprintf(filename, sizeof filename, "%.*s.mod", (int)source_stem, source_name);
  for (char *p = filename; *p; p++)
    if ((unsigned char)*p < ' ' || *p == ';' || *p == '%') *p = '_';
  const char *extension = strrchr(filename, '.');
  size_t stem_length = extension ? (size_t)(extension - filename)
                                 : strlen(filename);
  if (stem_length == 0 || stem_length > NP_LOD_MAX_STEM ||
      strlen(filename) >= sizeof result->name) {
    free(bytes);
    return false; /* filename unusable for a bounded published name */
  }
  /* Reuses a byte-identical file already beside the LOD; a different
   * file under the same name gets a content-hashed name drawn from the
   * same bounded stem budget the sidecars use. */
  bool ok = publish_module_file(directory, separator, filename, bytes, length,
                                created, created_count);
  if (ok) {
    snprintf(result->name, sizeof result->name, "%s", filename);
  } else {
    uint64_t hash = content_hash(UINT64_C(0xcbf29ce484222325), bytes, length);
    char hashed[NP_LOD_MAX_STEM + 1 + 16 + 4 + 1];
    snprintf(hashed, sizeof hashed, "%.*s-%016llX.mod", (int)stem_length,
             filename, (unsigned long long)hash);
    ok = publish_module_file(directory, separator, hashed, bytes, length,
                             created, created_count);
    if (ok)
      snprintf(result->name, sizeof result->name, "%s", hashed);
  }
  if (ok && snprintf(result->path, sizeof result->path, "%s%s%s", directory,
                     separator, result->name) >= (int)sizeof result->path)
    ok = false;
  free(bytes);
  return ok;
}

/* V41 LoadMODHelper always appends .MOD, even if a token already has
 * an extension. Keep filenames on disk complete but omit .mod in LOD. */
static void append_module_name(output *out, const char *filename) {
  size_t length = strlen(filename);
  if (length < 4 || strcasecmp(filename + length - 4, ".mod")) {
    out->ok = false; return;
  }
  append(out, "$MODULE ");
  for (size_t i = 0; i < length - 4; i++) {
    unsigned char ch = (unsigned char)filename[i];
    if (ch == ' ') append(out, "%%20");
    else if (ch <= ' ' || ch == ';' || ch == '%') { out->ok = false; break; }
    else append(out, "%c", ch);
  }
  append(out, "\n");
}

/* Add RAM allocated by a DM41 import but not owned by a MOD file. */
static bool export_extra_xmem(const char *path, unsigned count, output *out,
                               char **created, unsigned *created_count) {
  mod1_file_header_t header = {0};
  _Static_assert(sizeof header == MOD1_HEADER_SIZE, "MOD header byte layout");
  memcpy(header.FileFormat, "MOD2", 5);
  strcpy(header.Title, "Nonpareil extended memory");
  header.XMemModules = (uint8_t)count;
  uint64_t hash = content_hash(UINT64_C(0xcbf29ce484222325),
                               (const uint8_t *)&header, sizeof header);
  char directory[4096], name[80]; const char *separator;
  if (!split_directory(path, directory, &separator)) return false;
  snprintf(name, sizeof name, "nonpareil-xmem-%u-%016llX.mod", count,
           (unsigned long long)hash);
  if (!publish_module_file(directory, separator, name,
                           (const uint8_t *)&header, sizeof header,
                           created, created_count)) return false;
  append_module_name(out, name);
  return out->ok;
}

/* Finish the in-flight Nut instruction, never start the next one. Unlike
 * sim_single_inst, this is bounded even for corrupt/asleep partial state. */
static bool finish_partial_instruction(sim_t *sim, nut_reg_t *n) {
  bool running = sim_running(sim);
  sim_stop(sim);
  for (unsigned i = 0; i < 4096 && n->inst_state != inst_normal && n->awake; i++)
    sim_single_cycle(sim);
  if (running) sim_start(sim);
  return n->inst_state == inst_normal;
}

bool np_hp41_export_lod(np_app *a, const char *path) {
  if (!a || !path ||
      calcdef_get_platform(sim_get_calcdef(a->sim)) != PLATFORM_COCONUT)
    return false;
  char directory[4096];
  const char *separator;
  if (!split_directory(path, directory, &separator))
    return false;
  np_release(a);
  sim_t *sim = a->sim;
  nut_reg_t *n = get_chip_data(sim->first_chip);
  if (!hepax_exportable_home(sim) || n->key_down || !finish_partial_instruction(sim, n))
    return false;
  output out = {0};
  out.ok = true;
  append(&out, "; Nonpareil native V41 interchange\n$MODULE NUT-%s\n",
         a->kml->model + 2);
  char *created[16];
  unsigned created_count = 0;
  unsigned sidecar_count = 0;
  int actual_xmem = np_hp41_xmem_count(sim);
  unsigned represented_xmem = !strcmp(calcdef_get_model_name(sim_get_calcdef(sim)), "41cx") ? 1 : 0;
  bool modules_ok = actual_xmem >= 0;
  for (plugin_module_t *m = sim_get_next_module(sim, NULL); m && modules_ok;
       m = sim_get_next_module(sim, m)) {
    FILE *f = fopen(plugin_module_get_path(m), "rb");
    mod1_file_header_t header;
    if (!f || !mod1_read_file_header(f, &header) ||
        !mod1_validate_file_header(&header, 0)) {
      if (f)
        fclose(f);
      modules_ok = false;
      break;
    }
    represented_xmem += header.XMemModules;
    installed_page installed[80];
    unsigned count = 0;
    if (!module_installed_pages(sim, m, installed, &count)) {
      fclose(f);
      modules_ok = false;
      break;
    }
    const char *name = base(plugin_module_get_path(m));
    if (header.Hardware!=HARDWARE_HEPAX && placement_matches_file(f, &header, installed, count)) {
      /* Fixed-address read-only placement (MOD1 or MOD2): the module
       * file is copied beside the LOD unless byte-identical content is
       * already there, then referenced, so the LOD directory is a
       * self-contained bundle. */
      fclose(f);
      sidecar_result result;
      if (sidecar_count == 16 ||
          !reference_original(path, plugin_module_get_path(m), &result,
                              created, &created_count)) {
        modules_ok = false;
        break;
      }
      sidecar_count++;
      append_module_name(&out, result.name);
      if (!out.ok)
        break;
      continue;
    }
    /* Dynamic placement or writable (QROM) pages: publish a MOD2 sidecar
     * with fixed pages at the installed addresses and the current page
     * content, so the configuration round-trips without ambiguity and
     * QROM data is preserved beside the LOD. */
    if (sidecar_count == 16) {
      fclose(f);
      modules_ok = false;
      break;
    }
    sidecar_result result;
    bool written = write_sidecar(sim, m, f, &header, installed, count, path,
                                 name, &result, created, &created_count);
    fclose(f);
    if (!written) {
      modules_ok = false;
      break;
    }
    sidecar_count++;
    append_module_name(&out, result.name);
  }
  if (modules_ok) {
    modules_ok = represented_xmem <= (unsigned)actual_xmem;
    if (modules_ok && represented_xmem < (unsigned)actual_xmem)
      modules_ok = export_extra_xmem(path, (unsigned)actual_xmem - represented_xmem,
                                     &out, created, &created_count);
  }
  if (!modules_ok) {
    for (unsigned i = 0; i < created_count; i++) {
      remove(created[i]);
      free(created[i]);
    }
    free(out.text);
    return false; /* sidecars rolled back; the previous LOD is untouched */
  }
  for (unsigned i = 0; i < sizeof maps / sizeof *maps && out.ok; i++) {
    if (!chip_type(sim, maps[i].chip))
      continue;
    uint64_t value;
    if (!get(sim, maps[i].chip, maps[i].reg, maps[i].index, &value)) {
      out.ok = false;
      break;
    }
    /* LOD stores 0 for A, 1 for B, matching native timer_sel.
       V41 SaveConfig writes !TimerSelA (its Boolean uses 1 for A).
       Do not reproduce V41 R9O's loader inversion bug here. */
    unsigned digits =
        maps[i].max == WORD                       ? 14
        : maps[i].max == UINT64_C(0xffffffffffff) ? 12
        : maps[i].chip == CHIP_PHINEAS && strcmp(maps[i].lod_name, ":TIMER_SEL")
            ? 14
            : 1;
    append(&out, "%s %0*llX", maps[i].lod_name, digits,
           (unsigned long long)value);
    if(n->hepax_chip && !strcmp(maps[i].lod_name,":PC_REG")) {
      uint64_t page;
      if(!get(sim,CHIP_HEPAX,"rom_page",0,&page)){out.ok=false;break;}
      append(&out," ; Nonpareil HEPAX ROM page %llX",(unsigned long long)page);
    }
    append(&out,"\n");
  }
  uint64_t status = 0, fi = 0, ir = 0;
  get(sim, CHIP_NUT_CPU, "s", 0, &status);
  get(sim, CHIP_BLINKY, "flags", 0, &ir);
  for (unsigned i = 0; i < 14; i++)
    fi |= (uint64_t)n->ext_flag[i] << i;
  append(
      &out,
      ":ST_REG %02llX\n:XST_REG %02llX\n:FI_REG %04llX %04llX %04llX\n:BATTERY "
      "0\n:sleep_mode %u\n:hex_mode %u\n:perph_in_control 0\n",
      (unsigned long long)(status & 255), (unsigned long long)(status >> 8),
      (unsigned long long)fi, (unsigned long long)(fi & 0x3000),
      (unsigned long long)ir,
      n->awake            ? 0
      : n->display_enable ? 1
                          : 2,
      !n->decimal);
  append(&out, ":active_bank ");
  for (int i = 15; i >= 0; i--)
    append(&out, "%X", n->active_bank[i] + 1);
  append(&out, "\n");
  for (unsigned address = 0; address < 1024; address++) {
    uint64_t value;
    if (!sim_read_ram(sim, address, &value))
      continue;
    append(&out, ":RAM %03X", address);
    for (int b = 6; b >= 0; b--)
      append(&out, " %02X", (unsigned)((value >> (8 * b)) & 255));
    append(&out, "\n");
  }
  if (n->grapenuts_chip) {
    append(&out, ":HPIL_REG");
    for (unsigned i = 0; i < 9; i++) {
      uint64_t value = 0;
      if (!get(sim, CHIP_GRAPENUTS, "register", i, &value))
        out.ok = false;
      append(&out, " %02llX", (unsigned long long)value);
    }
    append(&out, "\n");
  }
  if (out.ok) {
    /* Breakpoint records use the shared bank-aware formatter; SIZE_MAX
     * means the expansion exceeded V41's 100-entry limit or the buffer,
     * which fails the export rather than narrowing silently. */
    char records[8192];
    size_t used = np_breakpoint_lod_export(a, records, sizeof records);
    if (used == SIZE_MAX) {
      out.ok = false;
    } else {
      for (size_t i = 0; i < used; i++)
        append(&out, "%c", records[i]);
    }
  }
  bool ok = out.ok && np_write_file_atomic(path, out.text, out.length);
  free(out.text);
  if (!ok) {
    /* The LOD was not published: roll back sidecars published this run
     * (byte-identical pre-existing files were never registered). */
    for (unsigned i = 0; i < created_count; i++) {
      remove(created[i]);
      free(created[i]);
    }
  } else {
    for (unsigned i = 0; i < created_count; i++)
      free(created[i]);
  }
  return ok;
}
