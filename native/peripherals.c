/* SPDX-License-Identifier: GPL-2.0-or-later */
#include "paper_render.h"
#include "arch.h"
#include "digit_ops.h"
#include "proc_woodstock.h"
#include "hp65_card.h"
#include "hp41_ports.h"
#include "magcard.h"
#include "card_slot.h"
#include "printer.h"
#include "platform.h"
#include <libxml/parser.h>
#include <libxml/tree.h>
#include "atomic_file.h"
#include <stdlib.h>
#include <string.h>
#include <errno.h>

static void printed(sim_t *sim, chip_t *chip, void *ref, void *data) {
  np_app *a = ref;
  printer_line_data_t *line = data;
  if (line && line->col_count >= 0 && line->col_count <= NP_PAPER_WIDTH) {
    if (a->paper_lines == NP_PAPER_LINES) {
      memmove(a->paper, a->paper + NP_PAPER_WIDTH,
              (NP_PAPER_LINES - 1) * NP_PAPER_WIDTH);
      a->paper_lines--;
    }
    uint8_t *dest = a->paper + a->paper_lines++ * NP_PAPER_WIDTH;
    memset(dest, 0, NP_PAPER_WIDTH);
    memcpy(dest, line->columns, line->col_count);
    a->paper_revision++;
    np_paper_line_arrived(a);
  }
  free(line);
}
static void card_returned(sim_t *sim, chip_t *chip, void *ref, void *data) {
  np_app *a = ref;
  a->card_busy = false;
  a->card_completed++;
  /* Tracks 3 and 4 hold a program, 1 and 2 data. The ROM reads a blank as track 4.
     A card written to, or refused as protected, brought nothing. */
  const crc_card_side_t *side = a->card;
  unsigned type = side ? side->word[0] >> 24 : 0;
  if (side && !side->dirty && !side->write_blocked && (type == 0 || type == 3 || type == 4))
    a->programs_read++;
  /* Retain the returned side for explicit Save Card. Never overwrite input. */
}
void np_peripherals_bind(np_app *a) {
  if (!a->paper)
    a->paper = calloc(NP_PAPER_LINES, NP_PAPER_WIDTH);
  for (chip_t *c = sim_get_next_chip(a->sim, NULL); c;
       c = sim_get_next_chip(a->sim, c)) {
    chip_type_t type = sim_get_chip_info(a->sim, c)->type;
    if(type==CHIP_BLINKY || type==CHIP_PANAMATIK)a->infrared_chip=c;
    if(type==CHIP_GRAPENUTS||type==CHIP_CAPRICORN_CPU)a->hpil_chip=c; /* the HP-75's 1LB3 is in its CPU chip */
    if (type == CHIP_CAPRICORN_CPU) {
      /* the HP-75's HP-IL printer (Emu75's LPRTER1) prints on the paper */
      if (a->paper)
        sim_set_chip_callback(c, printed, a);
      np_hp75_hpil_apply(a);  /* the printer makes it the printer chip */
    }
    if (type == CHIP_WOODSTOCK_CRC) {
      sim_set_chip_callback(c, card_returned, a);
      a->card_chip = c;
    } else if (type == CHIP_PANAMATIK || type == CHIP_WOODSTOCK_PICK || type == CHIP_HELIOS ||
               (type == CHIP_WOODSTOCK_ACT &&
                (calcdef_get_arch_variant(sim_get_calcdef(a->sim)) & AV_HP10))) {
      if (a->paper) {
        sim_set_chip_callback(c, printed, a);
      }
      a->printer_chip = c;
    }
  }
}
int np_printer_mode(np_app *a, int change) {
  if (!a || !a->sim || !a->printer_chip || change < -1 || change > 2 ||
      sim_get_chip_info(a->sim,a->printer_chip)->type != CHIP_HELIOS) return -1;
  if (change >= 0)
    sim_event(a->sim,a->printer_chip,event_printer_set_mode,change,0,NULL);
  int reg=sim_find_register(a->sim,a->printer_chip,"status");
  uint64_t status;
  if (reg < 0 || !sim_read_register(a->sim,a->printer_chip,reg,0,&status)) return -1;
  return status & 0x8000 ? PRINTER_MODE_TRACE :
         status & 0x4000 ? PRINTER_MODE_NORM : PRINTER_MODE_MAN;
}
void np_paper_clear(np_app *a) {
  a->paper_lines = 0;
  a->paper_revision++;
  np_paper_motion_reset(a);
  if (a->printer.back)
    a->paper_dirty = true;
  else
    a->dirty = true;
}
/* The printed roll, kept per calculator model between sessions (Android
 * kept it so from the start): the retained lines, each NP_PAPER_WIDTH packed dot columns.
 * Saving an empty roll removes the file. Loading a missing file leaves the roll as it is; a
 * file that is not whole lines, or holds more than NP_PAPER_LINES, is refused and changes
 * nothing. */
bool np_paper_file(np_app *a, const char *path, bool save) {
  if (!a || !path || !*path)
    return false;
  if (save && !a->paper_lines)
    return remove(path) == 0 || errno == ENOENT;
  if (save) {
    atomic_file file;
    if (!np_atomic_begin(&file, path))
      return false;
    size_t lines = fwrite(a->paper, NP_PAPER_WIDTH, a->paper_lines, file.stream);
    return np_atomic_finish(&file, path, lines == a->paper_lines);
  }
  FILE *file = fopen(path, "rb");
  if (!file)
    return errno == ENOENT;
  const size_t limit = (size_t)NP_PAPER_WIDTH * NP_PAPER_LINES;
  uint8_t *data = a->paper ? malloc(limit + 1) : NULL;
  size_t size = data ? fread(data, 1, limit + 1, file) : 0;
  bool ok = data && !ferror(file) && size <= limit && size % NP_PAPER_WIDTH == 0;
  fclose(file);
  if (ok) {
    memcpy(a->paper, data, size);
    a->paper_lines = (unsigned)(size / NP_PAPER_WIDTH);
    a->paper_revision++;
    np_paper_motion_reset(a);
    if (a->printer.back)
      a->paper_dirty = true;
    a->dirty = true;
  }
  free(data);
  return ok;
}
bool np_paper_save(np_app *a, const char *path) {
  if (!a->paper_lines)
    return false;
  atomic_file file;
  if (!np_atomic_begin(&file, path))
    return false;
  FILE *f = file.stream;
  fprintf(f, "P1\n%d %d\n", NP_PAPER_WIDTH, np_paper_tape_rows(a->paper_lines));
  /* The roll as the on-screen tape shows it: one blank
     line, then each line's slot of two feed rows above its ink,
     as the PNG export renders it too. */
  for (int y = 0; y < NP_PAPER_LEAD_ROWS; y++) {
    for (int x = 0; x < NP_PAPER_WIDTH; x++)
      fprintf(f, "0 ");
    fputc('\n', f);
  }
  for (unsigned l = 0; l < a->paper_lines; l++)
    for (int y = 0; y < NP_PAPER_SLOT_ROWS; y++) {
      for (int x = 0; x < NP_PAPER_WIDTH; x++)
        fprintf(f, "%d ",
                np_paper_slot_ink(a->paper[l * NP_PAPER_WIDTH + x], y));
      fputc('\n', f);
    }
  return np_atomic_finish(&file, path, !ferror(f));
}
static bool prop(xmlNode *n, const char *key, const char *value) {
  xmlChar *v = xmlGetProp(n, (const xmlChar *)key);
  bool ok = v && !strcmp((char *)v, value);
  xmlFree(v);
  return ok;
}
static bool read_magcard(const char *path, bool protect, crc_card_side_t *side, np_card_slot *slot) {
  if (!path || !side) return false;
  *side = (crc_card_side_t){0};
  FILE *f = fopen(path, "rb");
  if (!f) {
    return false;
  }
  fseek(f, 0, SEEK_END);
  long size = ftell(f);
  fclose(f);
  if (size <= 0 || size > 65536) {
    return false;
  }
  xmlDoc *doc = xmlReadFile(path, NULL, XML_PARSE_NONET | XML_PARSE_NOBLANKS);
  xmlNode *root = doc ? xmlDocGetRootElement(doc) : NULL;
  /* Like the state reader: the DOCTYPE that cards written by the original
     Nonpareil carry is fine, but no internal declarations, which can define
     entities that expand far beyond the 64 KiB file limit. */
  bool ok = root && (!doc->intSubset || !doc->intSubset->children) &&
            !doc->extSubset &&
            !xmlStrcmp(root->name, (xmlChar *)"magcard") &&
            prop(root, "version", "1.0") && prop(root, "word-size", "28") &&
            prop(root, "word-count", "34");
  if (ok)
    side->write_protect = protect || prop(root, "write-protect", "1");
  unsigned i = 0;
  if (ok)
    for (xmlNode *n = root->children; n; n = n->next) {
      if (n->type != XML_ELEMENT_NODE)
        continue;
      if (!xmlStrcmp(n->name, BAD_CAST "card-slot")) {
        np_card_slot saved;
        if (!np_card_slot_read(n, &saved)) { ok = false; break; }
        if (slot) *slot = saved;
        continue;
      }
      if (xmlStrcmp(n->name, (xmlChar *)"word") || i >= CRC_MAX_WORD) {
        ok = false;
        break;
      }
      xmlChar *t = xmlNodeGetContent(n);
      char *end = NULL;
      errno = 0;
      unsigned long v = t ? strtoul((char *)t, &end, 16) : 0;
      if (!t || end == (char *)t || *end || errno || v > 0xfffffffUL)
        ok = false;
      xmlFree(t);
      if (!ok)
        break;
      side->word[i++] = (uint32_t)v;
    }
  if (i != CRC_MAX_WORD)
    ok = false;
  xmlFreeDoc(doc);
  return ok;
}
bool np_magcard_read(const char *path, bool protect, crc_card_side_t *side) {
  return read_magcard(path,protect,side,NULL);
}

/* The HP-67 and HP-97 ROMs read a zero header as track 4. A recording
   of an empty program has a track 3 header instead. The next nibble
   tells the reader to clear the second track too (6797cr.asm). */
static const char *woodstock_blank_warning(np_app *a, const char *path) {
  uint8_t position;
  int sw = !strcmp(a->kml->model, "97") ? 2 : 1;
  if (a->card_busy || !crc_can_insert(a->card_chip) ||
      !sim_get_switch(a->sim, sw, &position) || position != 1) return NULL;
  crc_card_side_t side = {0};
  if (path && !np_magcard_read(path, false, &side)) return NULL;
  unsigned type = side.word[0] >> 24;
  if (type == 1 || type == 2) return NULL;  /* data, not a program */
  for (int i = 1; i < CRC_MAX_WORD - 1; i++)
    if (side.word[i]) return NULL;
  /* Steps 1-112 are in registers 2f..20, 113-224 in 1f..10.
     R/S, the filler for unused steps, is byte zero on both machines. */
  int first = type == 3 && !(side.word[0] & 0x0f00000) ? 0x20 : 0x10;
  int last = type == 3 ? 0x2f : 0x1f;
  for (int address = first; address <= last; address++) {
    uint64_t word;
    if (sim_read_ram(a->sim, address, &word) && word)
      return "In RUN, this blank card erases stored program steps. To record the program on "
             "the card, cancel and switch to W/PRGM first.\n\nErase the steps?";
  }
  return NULL;
}

const char *np_card_erase_warning(np_app *a, const char *path) {
  if (!a || !a->sim || !a->kml) return NULL;
  if (a->card_chip) return woodstock_blank_warning(a, path);
  if (!strcmp(a->kml->model, "65") && np_hp65_blank_erases(a, path))
    return "In RUN, a blank card erases the program. To record the program on the card, "
           "cancel and switch to W/PRGM first.\n\nErase the program?";
  return NULL;
}

bool np_card_insert(np_app *a, const char *path, bool blank, bool protect) {
  if (!a || !a->kml) return false;
  np_card_slot slot = {.side = 1};
  if (!strcmp(a->kml->model, "65")) {
    if (path && !blank && !np_hp65_card_lettering(path, &slot)) return false;
    unsigned bit = 1u << (slot.side - 1);
    if (protect) slot.clipped |= bit;
    uint8_t position;
    bool writes = sim_get_switch(a->sim, 1, &position) && position == 1;   /* W/PRGM records on the card */
    if (!np_hp65_card_insert(a, path, blank, (slot.clipped & bit) != 0)) return false;
    if (!writes) a->programs_read++;
    a->card_revision++;
    a->slot = slot;
    a->shown = (np_card_slot){0};   /* np_card_load_report restores it for the same program */
    return true;
  }
  if (!a->card_chip || a->card_busy || !crc_can_insert(a->card_chip))
    return false;
  crc_card_side_t *side = calloc(1, sizeof(*side));
  if (!side)
    return false;
  side->write_protect = protect;
  if (!blank) {
    if (!read_magcard(path, protect, side, &slot)) {
      free(side);
      return false;
    }
  }
  free(a->card);
  unsigned type = side->word[0] >> 24;
  if (!slot.labelled && !*slot.id && (type == 2 || type == 4)) slot.side = 2;
  unsigned bit = 1u << (slot.side - 1);
  slot.clipped = (slot.clipped & ~bit) | (side->write_protect ? bit : 0);
  a->slot = slot;
  a->shown = (np_card_slot){0};     /* as above */
  a->card_revision++;
  a->card = side;
  a->card_busy = true;
  sim_event(a->sim, a->card_chip, event_crc_card_inserted, 0, 0, side);
  np_set_changed(a, true);
  return true;
}
bool np_card_writable(const np_app *a) {
  return a && a->card && a->slot.side && !(a->slot.clipped & (1u << (a->slot.side-1)));
}

/* Feed the retained user card through the writer again, keeping its lettering. */
bool np_card_record(np_app *a) {
  if (!np_card_writable(a) || a->card_busy) return false;
  bool hp65 = !strcmp(a->kml->model,"65");
  uint8_t position;
  int sw = !strcmp(a->kml->model,"97") ? 2 : 1;
  if (!sim_get_switch(a->sim,sw,&position) || position != (hp65 ? 1 : 0)) return false;
  if (hp65) return np_hp65_card_insert(a,NULL,true,false);
  if (!a->card_chip || !crc_can_insert(a->card_chip)) return false;
  a->card_busy=true;
  sim_event(a->sim,a->card_chip,event_crc_card_inserted,0,0,a->card);
  np_set_changed(a, true);
  return true;
}

static bool write_magcard(const char *, const crc_card_side_t *, xmlBufferPtr);
bool np_card_save(np_app *a, const char *path) {
  if (a && a->kml && !strcmp(a->kml->model, "65"))
    return np_hp65_card_save(a, path);
  if (!a->card || a->card_busy)
    return false;
  bool marked = a->slot.labelled || *a->slot.id || a->slot.clipped != 0;
  xmlBufferPtr label = marked ? np_card_slot_xml(a,false) : NULL;
  if (marked && !label) return false;
  bool ok = write_magcard(path, a->card, label);
  xmlBufferFree(label);
  return ok;
}
bool np_magcard_write(const char *path, const crc_card_side_t *side) {
  return write_magcard(path,side,NULL);
}
static bool write_magcard(const char *path, const crc_card_side_t *side, xmlBufferPtr label) {
  atomic_file file;
  if (!np_atomic_begin(&file, path))
    return false;
  FILE *f = file.stream;
  fprintf(f,
          "<?xml version=\"1.0\"?>\n<magcard version=\"1.0\" word-size=\"28\" "
          "word-count=\"34\" write-protect=\"%d\">\n",
          side->write_protect);
  for (int i = 0; i < CRC_MAX_WORD; i++)
    fprintf(f, "  <word>%07x</word>\n", side->word[i]);
  if (label) fprintf(f, "  %s\n", xmlBufferContent(label));
  fputs("</magcard>\n", f);
  return np_atomic_finish(&file, path, true);
}
bool np_module_load_checked(np_app *a, const char *path, char *why, size_t size) {
  np_port_module ports[4], candidate;
  if (why && size) why[0] = 0;
  if (!np_ports_current(a, ports) || !np_port_module_read(path, &candidate) ||
      np_ports_peripheral_conflict(ports, &candidate, 0, why, size))
    return false;
  np_release(a);
  bool running = sim_running(a->sim);
  sim_stop(a->sim);
  plugin_module_t *m = NULL;
  for (int port = 1; port <= 4 && !m; port++) {
    bool used = false;
    for (plugin_module_t *existing = sim_get_next_module(a->sim, NULL); existing;
         existing = sim_get_next_module(a->sim, existing))
      used |= plugin_module_get_port(existing) == port;
    if (!used)
      m = sim_install_module(a->sim, (char *)path, port, false);
  }
  if (m)
    np_peripherals_bind(a);
  if (running)
    sim_start(a->sim);
  return m != NULL;
}

bool np_module_load(np_app *a, const char *path) {
  return np_module_load_checked(a, path, NULL, 0);
}
