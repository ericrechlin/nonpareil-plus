/* SPDX-License-Identifier: GPL-2.0-or-later */
/*
 * Nut RAM Editor, after NutEmPC's RAM View.
 *
 * Groups come from the calculator's own pointers, checked by diffing RAM
 * before and after DIM, complex mode, SOLVE, integration and program entry:
 *   15C  RAM 015 bytes 6..0: data base, then the end of matrices A..E;
 *        matrix dimensions in 019/01A; the lowest program register in 016;
 *        the SOLVE/integration/imaginary-stack pool below the data base.
 *   12C  the lowest program register in FE bits 8-12 (+E0).
 *   10C  the lowest program register in FB bits 8-12 (+E0).
 *   11C, 16C  the lowest program register in FF's low byte.
 *   HP-41  the HP-41 Memory Editor's layout (np_mem_layout_read).
 * Tags of named registers come from the Stack and Registers report's record
 * of the RAM bits behind each value (np_register_places), so the 16C's
 * integer registers are tagged by word size, across register boundaries.
 *
 * Module RAM is the RAM pages that plugged-in modules
 * bring into the ROM address space, read and written by module and page
 * (sim_module_page_info/_read/_write), so a HEPAX RAM page hidden under the
 * HEPAX ROM is shown too.
 */
#include "nut_ram.h"
#include "arch.h"
#include "memory_edit.h"
#include "platform.h"
#include "user_registers.h"
#include "voyager_matrix.h"
#include <ctype.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

enum { RAM_REGISTERS = 1024, NO_GROUP = -1 };

typedef struct {
  char title[64];
  bool all_rows; /* never collapse empty registers */
} group;

typedef struct {
  np_app *app;
  int platform;
  char model[16];
  uint64_t ram[RAM_REGISTERS];
  bool present[RAM_REGISTERS];
  int group_of[RAM_REGISTERS];
  char tag[RAM_REGISTERS][192];
  group groups[64];
  int group_count;
} layout;

static int platform_of(np_app *app) {
  return app && app->sim ? calcdef_get_platform(sim_get_calcdef(app->sim)) : -1;
}
bool np_nut_ram_supported(np_app *app) {
  int p = platform_of(app);
  return p == PLATFORM_COCONUT || p == PLATFORM_VOYAGER;
}
int np_nut_ram_digits(np_app *app) { return platform_of(app) == PLATFORM_COCONUT ? 3 : 2; }

static int add_group(layout *l, const char *title, bool all_rows) {
  if (l->group_count >= (int)(sizeof l->groups / sizeof l->groups[0]))
    return NO_GROUP;
  group *g = &l->groups[l->group_count];
  snprintf(g->title, sizeof g->title, "%s", title);
  g->all_rows = all_rows;
  return l->group_count++;
}
/* Assign [low, high] to a new group; only installed, unassigned registers. */
static void range(layout *l, unsigned low, unsigned high, const char *title, bool all_rows) {
  if (high >= RAM_REGISTERS)
    high = RAM_REGISTERS - 1;
  if (low > high)
    return;
  int g = NO_GROUP;
  for (unsigned a = low; a <= high; a++)
    if (l->present[a] && l->group_of[a] == NO_GROUP) {
      if (g == NO_GROUP)
        g = add_group(l, title, all_rows);
      l->group_of[a] = g;
    }
}
static void tag(layout *l, unsigned address, const char *text) {
  if (address >= RAM_REGISTERS || !l->present[address] || !*text)
    return;
  char *t = l->tag[address];
  size_t n = strlen(text);
  for (const char *p = t; (p = strstr(p, text)); p++)
    if ((p == t || p[-1] == ' ') && (p[n] == 0 || p[n] == ','))
      return; /* already there */
  char joined[sizeof l->tag[0]];
  /* A numbered register (R2, R.1, R00) leads: "R2, n (Σ)". */
  bool lead = text[0] == 'R' && (text[1] == '.' || (text[1] >= '0' && text[1] <= '9'));
  if (!*t)
    snprintf(joined, sizeof joined, "%s", text);
  else if (lead)
    snprintf(joined, sizeof joined, "%s, %s", text, t);
  else
    snprintf(joined, sizeof joined, "%s, %s", t, text);
  memcpy(t, joined, sizeof joined);
}
static unsigned byte_of(uint64_t v, int i) { return (unsigned)(v >> (8 * i)) & 255; }

/* The Stack and Registers report's places: named registers by RAM field. */
static void tag_places(layout *l) {
  size_t count = 0;
  np_register_place *p = np_register_places(l->app, &count);
  /* The tree names each RAM register itself: drop the register number the
     Stack and Registers screen adds after a name. */
  for (size_t i = 0; p && i < count; i++) {
    char *number = strstr(p[i].label, " (R");
    if (number)
      *number = 0;
  }
  for (size_t i = 0; p && i < count; i++) {
    int ram_segments = 0;
    for (int s = 0; s < p[i].segments; s++)
      ram_segments += p[i].segment[s].ram;
    for (int s = 0; s < p[i].segments; s++) {
      const np_register_segment *seg = &p[i].segment[s];
      if (!seg->ram || !p[i].label[0])
        continue;
      char text[64];
      unsigned top = (seg->field_bit + seg->bits - 1) / 4, bottom = seg->field_bit / 4;
      char where[32];
      if (top == bottom)
        snprintf(where, sizeof where, "nibble %u", top);
      else
        snprintf(where, sizeof where, "nibbles %u–%u", top, bottom);
      bool whole = seg->field_bit == 0 && seg->bits >= 56 && seg->value_bit == 0;
      if (p[i].flag)
        snprintf(text, sizeof text, "Flags");
      else if (whole)
        snprintf(text, sizeof text, "%s", p[i].label);
      else if (p[i].integer && (ram_segments > 1 || seg->value_bit))
        snprintf(text, sizeof text, "%s bits %u–%u (%s)", p[i].label,
                 seg->value_bit + seg->bits - 1, seg->value_bit, where);
      else if (p[i].integer)
        snprintf(text, sizeof text, "%s (%s)", p[i].label, where);
      else if (ram_segments > 1 || seg->value_bit)
        snprintf(text, sizeof text, "%s (bits %u–%u)", p[i].label, seg->value_bit + seg->bits - 1,
                 seg->value_bit);
      else
        snprintf(text, sizeof text, "%s", p[i].label);
      tag(l, seg->address, text);
    }
  }
  free(p);
}

static void hp41(layout *l) {
  np_mem_layout *m = malloc(sizeof *m);
  if (!m || !np_mem_layout_read(l->app, m)) {
    free(m);
    return;
  }
  static const char *const titles[NP_MEM_BLOCK_COUNT] = {
    "Unknown", "Status (first page)", "IR-Memory", "X-Functions", "Buffers",
    "Free registers", "PRGM", "Data", "X-Memory 1", "X-Memory 2"};
  for (int high = RAM_REGISTERS - 1; high >= 0;) {
    if (!l->present[high]) {
      high--;
      continue;
    }
    int low = high;
    while (low > 0 && l->present[low - 1] && m->kind[low - 1] == m->kind[high])
      low--;
    range(l, (unsigned)low, (unsigned)high, titles[m->kind[high]], m->kind[high] == NP_MEM_BLOCK_STATUS);
    high = low - 1;
  }
  for (unsigned a = 0; a < 16; a++) {
    char t[2] = {"TZYXLMNOPQRabcde"[a], 0};
    tag(l, a, t);
  }
  for (unsigned a = 0; a < RAM_REGISTERS; a++) {
    char t[96];
    if (m->kind[a] == NP_MEM_BLOCK_DATA) {
      snprintf(t, sizeof t, "R%02u", a - m->data);
      tag(l, a, t);
    } else if (m->kind[a] == NP_MEM_BLOCK_BUFFER && a < 512 && m->buffer_length[a]) {
      unsigned id = byte_of(m->ram[a], 6);
      if (id == 0xf0)
        snprintf(t, sizeof t, "Key assignment");
      else
        snprintf(t, sizeof t, "Buffer %02X (%s), %u registers", id, np_mem_buffer_name(id), m->buffer_length[a]);
      tag(l, a, t);
    }
  }
  /* Register c nibbles 13..11: the absolute address of ΣREG. */
  unsigned sigma = (unsigned)(m->ram[0x00d] >> 44) & 0xfff;
  static const char *const sums[6] = {"Σx", "Σx²", "Σy", "Σy²", "Σxy", "n (Σ)"};
  if (m->curtains)
    for (unsigned i = 0; i < 6; i++)
      if (sigma + i < RAM_REGISTERS && m->kind[sigma + i] == NP_MEM_BLOCK_DATA)
        tag(l, sigma + i, sums[i]);
  unsigned file_count = 0;
  if (np_mem_xm_report(l->app, NULL, 0, &file_count) == NP_MEM_OK && file_count) {
    np_mem_xm_file *files = calloc(file_count, sizeof *files);
    if (files && np_mem_xm_report(l->app, files, file_count, &file_count) == NP_MEM_OK) {
      static const char *const types[4] = {"other", "program", "data", "ASCII"};
      for (unsigned f = 0; f < file_count; f++) {
        char t[64];
        snprintf(t, sizeof t, "File %s (%s, %u registers)", files[f].name,
                 types[files[f].type & 3], files[f].length);
        tag(l, files[f].register_address, t);
      }
    }
    free(files);
  }
  free(m);
}

/* The 15C draws SOLVE, ∫ and the imaginary stack from
   the pool below the data registers (owner's handbook pp. 121, 193, 204 and
   appendix C, p. 213). From the pool upward: SOLVE's five, then ∫'s 18 more
   (23 in all); Complex mode (flag 8, CPU status bit 3) holds the five just
   below the data, whatever else is there. Which register holds what was
   found by watching them through SF 8, a SOLVE of x² − 2 and an ∫ of x² from
   2 to 5, alone and in Complex mode. */
static void special_15c(layout *l, unsigned pool, unsigned base) {
  chip_t *chip = sim_get_next_chip(l->app->sim, NULL);
  int r = sim_find_register(l->app->sim, chip, "s");
  uint64_t status = 0;
  if (r >= 0)
    sim_read_register(l->app->sim, chip, r, 0, &status);
  unsigned top = base;
  if ((status & 8) && base >= pool + 5) {
    static const char *const imaginary[5] = {"Im Last X", "Im T", "Im Z", "Im Y", "Im X"};
    top = base - 5;
    for (unsigned i = 0; i < 5; i++)
      tag(l, top + i, imaginary[i]);
    range(l, top, base - 1, "Imaginary stack (Complex mode)", true);
  }
  if (top >= pool + 5) {
    static const char *const solve[5] = {"SOLVE: previous estimate", "SOLVE: latest estimate",
                                         "SOLVE: f(previous estimate)", "SOLVE: f(latest estimate)",
                                         "SOLVE: next estimate (the root when done)"};
    for (unsigned i = 0; i < 5; i++)
      tag(l, pool + i, solve[i]);
    range(l, pool, pool + 4, "SOLVE", true);
  }
  if (top >= pool + 23) {
    unsigned at = pool + 5;
    tag(l, at + 1, "∫: uncertainty (left in Y)");
    tag(l, at + 3, "∫: lower limit");
    tag(l, at + 4, "∫: upper limit");
    tag(l, at + 6, "∫: sample points");
    range(l, at, at + 17, "∫ (with SOLVE's five: 23 registers)", true);
  }
  range(l, pool, base - 1, "Special (SOLVE, ∫, complex)", false);
}

static void voyager_15c(layout *l) {
  unsigned pool = 0x20;
  while (pool < 0x100 && !l->present[pool])
    pool++;
  unsigned base = byte_of(l->ram[0x15], 6), program = byte_of(l->ram[0x16], 0);
  unsigned end[6]; /* end of data, A, B, C, D, E (exclusive) */
  if (np_15c_bounds(l->ram[0x15], pool, program, end)) {
    if (program)
      range(l, program, 0xff, "PRGM", false);
    range(l, end[5], (program ? program : 0x100) - 1, "Free (uncommitted)", false);
    for (int m = 4; m >= 0; m--) {
      unsigned rows, cols;
      np_15c_size(l->ram[0x19], l->ram[0x1a], m, &rows, &cols);
      char title[64];
      snprintf(title, sizeof title, "Matrix %c (%u×%u)", 'A' + m, rows, cols);
      range(l, end[m], end[m + 1] - 1, title, false);
      for (unsigned k = 0; cols && k < rows * cols && end[m] + k < end[m + 1]; k++) {
        char t[16];
        snprintf(t, sizeof t, "%c%u,%u", 'a' + m, k / cols + 1, k % cols + 1);
        tag(l, end[m] + k, t);
      }
    }
    range(l, base, end[0] - 1, "Data", false);
    special_15c(l, pool, base);
  }
  /* The bookkeeping registers, each found by a RAM diff
     (DIM, program entry, GTO CHS nnn, SF 8). */
  tag(l, 0x14, "Program line count (BCD, low digits)");
  tag(l, 0x15, "Pointers: data start; ends of data and matrices A–E");
  tag(l, 0x16, "Program end: lowest program register, lines in it");
  tag(l, 0x17, "Current program line: register, byte");
  tag(l, 0x19, "Matrix A, B, C dimensions");
  tag(l, 0x1a, "Matrix D, E dimensions");
  range(l, 0x13, 0x1f, "Scratch", false);
  range(l, 0x10, 0x12, "Data/Index", true);
}

static void voyager(layout *l) {
  const char *m = l->model;
  if (!strncmp(m, "15c", 3))
    voyager_15c(l);
  else if (!strncmp(m, "12c", 3)) {
    unsigned end = 0xe0 + ((byte_of(l->ram[0xfe], 1)) & 31);
    range(l, 0xff, 0xff, "Scratch", false);
    range(l, end, 0xfe, "PRGM", false);
    range(l, 0xe0, end - 1, "Data", false);
    tag(l, 0xe7, "Nj");
  } else if (!strncmp(m, "10c", 3)) {
    unsigned end = 0xe0 + ((byte_of(l->ram[0xfb], 1)) & 31);
    if (end < 0xf0 || end > 0xfc)
      end = 0xfc;
    range(l, 0xfc, 0xff, "Stack", true);
    range(l, end, 0xfb, "PRGM", false);
    range(l, 0xf0, (end < 0xfa ? end : 0xfa) - 1, "Data", false);
  } else if (!strncmp(m, "11c", 3) || !strncmp(m, "16c", 3)) {
    bool hp16 = m[1] == '6';
    unsigned base = hp16 && strstr(calcdef_get_model_name(sim_get_calcdef(l->app->sim)), "extended") ? 0x4d : 0xe0;
    /* FE marks the program's end and FF follows the current line (GTO .nnn
       moves only FF), so the program's extent comes from FE. */
    unsigned stop = byte_of(l->ram[0xfe], 0);
    if (stop < base || stop > 0xfd)
      stop = 0xfd;
    tag(l, 0xfe, "Program end: lowest program register, lines in it");
    tag(l, 0xff, "Current program line: register, byte");
    range(l, 0xfe, 0xff, "Scratch", false);
    range(l, 0xfd, 0xfd, "Index", true);
    range(l, stop, 0xfc, "PRGM", false);
    unsigned data_end = hp16 ? stop : (stop - base > 20 ? base + 20 : stop);
    range(l, data_end, stop - 1, "Free", false);
    range(l, base, data_end - 1, "Data", false);
  }
  range(l, 0x03, 0x0f, "Display/Scratch", false);
  range(l, 0x00, 0x02, "Stack", true);
}

static bool load(np_app *app, layout *l) {
  memset(l, 0, sizeof *l);
  if (!np_nut_ram_supported(app) || !app->kml || !app->kml->model)
    return false;
  l->app = app;
  l->platform = platform_of(app);
  snprintf(l->model, sizeof l->model, "%s", app->kml->model);
  for (unsigned a = 0; a < RAM_REGISTERS; a++) {
    l->group_of[a] = NO_GROUP;
    l->present[a] = sim_read_ram(app->sim, a, &l->ram[a]);
  }
  if (l->platform == PLATFORM_COCONUT)
    hp41(l);
  else
    voyager(l);
  tag_places(l);
  /* Whatever no rule claims stays visible. */
  for (int high = RAM_REGISTERS - 1; high >= 0; high--)
    if (l->present[high] && l->group_of[high] == NO_GROUP) {
      int low = high;
      while (low > 0 && l->present[low - 1] && l->group_of[low - 1] == NO_GROUP)
        low--;
      range(l, (unsigned)low, (unsigned)high, "Scratch", false);
      high = low;
    }
  return true;
}

void np_nut_ram_bytes(uint64_t value, char *out) {
  for (int i = 6; i >= 0; i--)
    sprintf(out + 3 * (6 - i), i ? "%02X " : "%02X", byte_of(value, i));
}

typedef struct {
  np_nut_ram_node *node;
  size_t count, capacity;
} nodes;
static np_nut_ram_node *push(nodes *n, int depth, char kind) {
  if (n->count == n->capacity) {
    size_t c = n->capacity ? 2 * n->capacity : 256;
    np_nut_ram_node *p = realloc(n->node, c * sizeof *p);
    if (!p)
      return NULL;
    n->node = p;
    n->capacity = c;
  }
  np_nut_ram_node *x = &n->node[n->count++];
  memset(x, 0, sizeof *x);
  x->depth = depth;
  x->kind = kind;
  return x;
}
static bool named(const char *t) {
  if (!*t)
    return false;
  if (t[0] == 'R' && (t[1] == '.' || (t[1] >= '0' && t[1] <= '9')))
    return false;
  return !(t[0] >= 'a' && t[0] <= 'e' && t[1] >= '0' && t[1] <= '9');
}
static bool add_register(nodes *n, layout *l, int depth, unsigned a) {
  np_nut_ram_node *x = push(n, depth, NP_NUT_RAM_REGISTER);
  if (!x)
    return false;
  x->address = a;
  x->value = l->ram[a];
  snprintf(x->label, sizeof x->label, "%s", l->tag[a]);
  return true;
}

/* Module RAM pages, highest page first. Their numbers are what word rows
   and np_nut_ram_set_words call a block. */
enum { MODULE_PAGE = 4096, MAX_BLOCKS = 64, HIDDEN_BANK = 4 /* proc_nut.h */ };
typedef struct {
  plugin_module_t *module;
  unsigned origin, bank, page;
  bool enable;
} block;
static int block_order(const void *x, const void *y) {
  const block *a = x, *b = y;
  if (a->page != b->page)
    return a->page < b->page ? 1 : -1;
  return a->bank < b->bank ? -1 : a->bank > b->bank;
}
static int blocks(np_app *app, block *out) {
  int n = 0;
  if (platform_of(app) != PLATFORM_COCONUT || sim_get_rom_page_size(app->sim) != MODULE_PAGE)
    return 0;
  for (plugin_module_t *m = sim_get_next_module(app->sim, NULL); m; m = sim_get_next_module(app->sim, m))
    for (unsigned origin = 0; origin < 255 && n < MAX_BLOCKS; origin++) {
      unsigned bank, page;
      bool ram, enable;
      if (sim_module_page_info(app->sim, m, origin, &bank, &page, &ram, &enable) && ram)
        out[n++] = (block){m, origin, bank, page, enable};
    }
  qsort(out, (size_t)n, sizeof *out, block_order);
  return n;
}
static bool read_row(np_app *app, const block *b, unsigned offset, uint16_t *words) {
  for (int i = 0; i < NP_NUT_RAM_ROW_WORDS; i++) {
    rom_word_t w = 0;
    if (!sim_module_page_read(app->sim, b->module, b->origin, offset + (unsigned)i, &w))
      return false;
    words[i] = (uint16_t)w;
  }
  return true;
}
static bool zero_row(const uint16_t *w) {
  for (int i = 0; i < NP_NUT_RAM_ROW_WORDS; i++)
    if (w[i])
      return false;
  return true;
}

void np_nut_ram_words_text(const uint16_t *words, char *out) {
  for (int i = 0; i < NP_NUT_RAM_ROW_WORDS; i++)
    sprintf(out + 4 * i, i < NP_NUT_RAM_ROW_WORDS - 1 ? "%03X " : "%03X", words[i] & 0x3ff);
}

static bool add_words(nodes *n, int depth, int number, unsigned address, const uint16_t *words) {
  np_nut_ram_node *x = push(n, depth, NP_NUT_RAM_WORDS);
  if (!x)
    return false;
  x->block = number;
  x->address = address;
  memcpy(x->words, words, sizeof x->words);
  return true;
}

/* One collapsed group per page, then its rows from the top down. */
static bool module_ram(np_app *app, nodes *n) {
  block b[MAX_BLOCKS];
  int count = blocks(app, b);
  enum { ROWS = MODULE_PAGE / NP_NUT_RAM_ROW_WORDS };
  uint16_t (*rows)[NP_NUT_RAM_ROW_WORDS] = count ? malloc(ROWS * sizeof *rows) : NULL;
  bool ok = !count || rows;
  for (int k = 0; ok && k < count; k++) {
    unsigned base = b[k].page * MODULE_PAGE;
    for (unsigned r = 0; ok && r < ROWS; r++)
      ok = read_row(app, &b[k], r * NP_NUT_RAM_ROW_WORDS, rows[r]);
    if (!ok)
      break;
    np_nut_ram_node *g = push(n, 0, NP_NUT_RAM_MODULE);
    ok = g != NULL;
    if (!ok)
      break;
    char *title = np_state_module_title(plugin_module_get_name(b[k].module));
    char where[64];
    if (b[k].bank >= HIDDEN_BANK)
      snprintf(where, sizeof where, "%X (hidden under the HEPAX ROM)", b[k].page);
    else
      snprintf(where, sizeof where, "%X (bank %u)", b[k].page, b[k].bank + 1);
    snprintf(g->label, sizeof g->label, "%s: RAM page %s%s", title && *title ? title : "Module", where,
             b[k].enable ? "" : ", write-protected");
    free(title);
    for (int r = ROWS - 1; ok && r >= 0;) {
      int run = r;
      while (run >= 0 && zero_row(rows[run]))
        run--;
      int empties = r - run;
      if (empties >= 2) {
        np_nut_ram_node *e = push(n, 1, NP_NUT_RAM_EMPTY);
        ok = e != NULL;
        if (ok)
          snprintf(e->label, sizeof e->label, "%d empty rows (%04X–%04X)", empties,
                   base + (unsigned)r * NP_NUT_RAM_ROW_WORDS + NP_NUT_RAM_ROW_WORDS - 1,
                   base + (unsigned)(run + 1) * NP_NUT_RAM_ROW_WORDS);
        for (int q = r; ok && q > run; q--)
          ok = add_words(n, 2, k, base + (unsigned)q * NP_NUT_RAM_ROW_WORDS, rows[q]);
        r = run;
      } else {
        ok = add_words(n, 1, k, base + (unsigned)r * NP_NUT_RAM_ROW_WORDS, rows[r]);
        r--;
      }
    }
  }
  free(rows);
  return ok;
}

np_nut_ram_node *np_nut_ram_read(np_app *app, size_t *count) {
  *count = 0;
  layout *l = malloc(sizeof *l);
  if (!l || !load(app, l)) {
    free(l);
    return NULL;
  }
  int digits = np_nut_ram_digits(app);
  nodes n = {0};
  bool ok = true;
  for (int high = RAM_REGISTERS - 1; ok && high >= 0;) {
    if (!l->present[high] || l->group_of[high] == NO_GROUP) {
      high--;
      continue;
    }
    int g = l->group_of[high], low = high;
    while (low > 0 && l->present[low - 1] && l->group_of[low - 1] == g)
      low--;
    np_nut_ram_node *x = push(&n, 0, NP_NUT_RAM_GROUP);
    ok = x != NULL;
    if (ok) {
      if (low == high)
        snprintf(x->label, sizeof x->label, "%s (%0*X)", l->groups[g].title, digits, (unsigned)high);
      else
        snprintf(x->label, sizeof x->label, "%s (%0*X–%0*X)", l->groups[g].title, digits,
                 (unsigned)high, digits, (unsigned)low);
    }
    for (int a = high; ok && a >= low;) {
      int run = a;
      /* Zero registers fold into "N empty registers" unless the calculator
         gives them a role (numbered and matrix registers still fold). */
      while (!l->groups[g].all_rows && run >= low && !l->ram[run] && !named(l->tag[run]))
        run--;
      int empties = a - run;
      if (empties >= 2) {
        np_nut_ram_node *e = push(&n, 1, NP_NUT_RAM_EMPTY);
        ok = e != NULL;
        if (ok)
          snprintf(e->label, sizeof e->label, "%d empty registers (%0*X–%0*X)", empties, digits,
                   (unsigned)a, digits, (unsigned)(run + 1));
        for (int r = a; ok && r > run; r--)
          ok = add_register(&n, l, 2, (unsigned)r);
        a = run;
      } else {
        ok = add_register(&n, l, 1, (unsigned)a);
        a--;
      }
    }
    high = low - 1;
  }
  free(l);
  if (ok)
    ok = module_ram(app, &n);
  if (!ok) {
    free(n.node);
    return NULL;
  }
  *count = n.count;
  return n.node;
}

static bool fail(char *message, size_t size, const char *text) {
  if (message && size)
    snprintf(message, size, "%s", text);
  return false;
}

bool np_nut_ram_parse(const char *text, uint64_t *value, char *message, size_t size) {
  uint64_t v = 0;
  int digits = 0;
  for (const char *p = text ? text : ""; *p; p++) {
    char c = *p;
    if (c == ' ' || c == '\t')
      continue;
    int d = c >= '0' && c <= '9' ? c - '0' : c >= 'a' && c <= 'f' ? c - 'a' + 10
          : c >= 'A' && c <= 'F' ? c - 'A' + 10 : -1;
    if (d < 0)
      return fail(message, size, "Use hexadecimal digits 0-9 and A-F only.");
    if (++digits > 14)
      break;
    v = (v << 4) | (uint64_t)d;
  }
  if (digits != 14)
    return fail(message, size, "A register holds exactly 14 hexadecimal digits (7 bytes), "
                               "such as 01 23 45 67 89 AB CD.");
  *value = v;
  return true;
}

bool np_nut_ram_set(np_app *app, unsigned address, const char *text, char *message, size_t size) {
  if (!np_nut_ram_supported(app))
    return fail(message, size, "This calculator has no Nut RAM.");
  uint64_t old, value;
  if (address >= RAM_REGISTERS || !sim_read_ram(app->sim, address, &old))
    return fail(message, size, "That register is not installed.");
  if (!np_nut_ram_parse(text, &value, message, size))
    return false;
  if (!sim_write_ram(app->sim, address, &value))
    return fail(message, size, "The calculator's memory could not be written.");
  /* NutEmPC redraws the HP-41 display after X, ALPHA and flag edits. Do it
     the way Set X does, unless the calculator is in PRGM mode (flag 52). */
  uint64_t flags = 0;
  if (platform_of(app) == PLATFORM_COCONUT && value != old &&
      (address == 3 || (address >= 5 && address <= 8) || address == 0x0e) &&
      sim_read_ram(app->sim, 0x0e, &flags) && !((flags >> (55 - 52)) & 1))
    np_register_redisplay(app);
  return true;
}

char *np_nut_ram_text(np_app *app) {
  size_t count = 0;
  np_nut_ram_node *n = np_nut_ram_read(app, &count);
  if (!n)
    return NULL;
  size_t capacity = count * 256 + 1, used = 0;
  char *out = malloc(capacity);
  if (!out) {
    free(n);
    return NULL;
  }
  out[0] = 0;
  int digits = np_nut_ram_digits(app);
  for (size_t i = 0; i < count; i++) {
    char bytes[40] = "-", address[16] = "-";
    if (n[i].kind == NP_NUT_RAM_REGISTER) {
      np_nut_ram_bytes(n[i].value, bytes);
      snprintf(address, sizeof address, "%0*X", digits, n[i].address);
    } else if (n[i].kind == NP_NUT_RAM_WORDS) {
      np_nut_ram_words_text(n[i].words, bytes);
      snprintf(address, sizeof address, "%d:%04X", n[i].block, n[i].address & 0xffff);
    }
    int w = snprintf(out + used, capacity - used, "%d\t%c\t%s\t%s\t%s\n", n[i].depth, n[i].kind,
                     address, bytes, n[i].label);
    if (w < 0 || (size_t)w >= capacity - used)
      break;
    used += (size_t)w;
  }
  free(n);
  return out;
}

bool np_nut_ram_parse_words(const char *text, uint16_t *words, char *message, size_t size) {
  static const char *const count =
      "A row holds exactly 8 words of 3 hexadecimal digits each, such as 000 3FF 1A2 0C4 000 000 000 000.";
  uint16_t w[NP_NUT_RAM_ROW_WORDS] = {0};
  int n = 0, digits = 0;
  bool spaced = false;
  const char *p = text ? text : "";
  for (; *p; p++)
    if (*p == ' ' || *p == '\t')
      spaced = true;
    else if (!isxdigit((unsigned char)*p))
      return fail(message, size, "Use hexadecimal digits 0-9 and A-F only.");
  /* Spaced: up to three digits a word. Run together: three digits each. */
  for (p = text ? text : ""; *p; p++) {
    if (*p == ' ' || *p == '\t') {
      if (digits)
        n++, digits = 0;
      continue;
    }
    if (n >= NP_NUT_RAM_ROW_WORDS || (spaced && digits == 3))
      return fail(message, size, count);
    int d = isdigit((unsigned char)*p) ? *p - '0' : toupper((unsigned char)*p) - 'A' + 10;
    w[n] = (uint16_t)(w[n] << 4 | d);
    if (++digits == 3 && !spaced)
      n++, digits = 0;
  }
  if (digits)
    n++;
  if (n != NP_NUT_RAM_ROW_WORDS)
    return fail(message, size, count);
  for (int i = 0; i < NP_NUT_RAM_ROW_WORDS; i++)
    if (w[i] > 0x3ff)
      return fail(message, size, "A word is 10 bits: 000 to 3FF.");
  memcpy(words, w, sizeof w);
  return true;
}

static bool find_row(np_app *app, int number, unsigned address, block *out, unsigned *offset) {
  block b[MAX_BLOCKS];
  int count = blocks(app, b);
  if (number < 0 || number >= count || address < b[number].page * MODULE_PAGE ||
      address - b[number].page * MODULE_PAGE > MODULE_PAGE - NP_NUT_RAM_ROW_WORDS)
    return false;
  *out = b[number];
  *offset = address - b[number].page * MODULE_PAGE;
  return true;
}

bool np_nut_ram_row(np_app *app, int number, unsigned address, uint16_t *words) {
  block b;
  unsigned offset;
  return find_row(app, number, address, &b, &offset) && read_row(app, &b, offset, words);
}

bool np_nut_ram_set_words(np_app *app, int number, unsigned address, const char *text, char *message,
                          size_t size) {
  block b;
  unsigned offset;
  uint16_t words[NP_NUT_RAM_ROW_WORDS];
  if (!find_row(app, number, address, &b, &offset))
    return fail(message, size, "That module RAM is no longer plugged in.");
  if (!np_nut_ram_parse_words(text, words, message, size))
    return false;
  for (int i = 0; i < NP_NUT_RAM_ROW_WORDS; i++) {
    rom_word_t w = words[i];
    if (!sim_module_page_write(app->sim, b.module, b.origin, offset + (unsigned)i, &w))
      return fail(message, size, "The module's memory could not be written.");
  }
  return true;
}
