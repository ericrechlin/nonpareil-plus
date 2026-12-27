/* SPDX-License-Identifier: GPL-2.0-or-later */
#include "user_registers.h"
#include "power_switch.h"
#include "arch.h"
#include "debug.h"
#include "debug_record.h"
#include "flag_info.h"
#include "dm_font.h"
#include "keymap.h"
#include "lite_features.h"
#include "lp_board.h"
#include "memory_edit.h"
#include "mode_switch.h"
#include "paper_text.h"
#include "panamatik.h"
#include "platform.h"
#include "stack_y.h"
#include "voyager_matrix.h"
#include <stdlib.h>
#include <string.h>

typedef struct {
  np_app *app;
  chip_t *cpu;
  const char *model;
  int platform;
  np_y_state display;
  bool group, floating, stack, program;
  bool at_step; /* stopped, or passing, where the firmware begins a program step */
  int window;
  char kind;
  bool fields;
  char *text;
  size_t used, capacity;
  /* Where the next row's value lives, and every row's
     place when a write looks one up (capture). */
  np_register_place pending;
  np_register_place *places;
  size_t place_count, place_capacity;
  bool capture;
  /* Where the numbered registers are: the first one's RAM address on a
     Voyager or HP-41, and how many there are. */
  unsigned numbered_base, numbered_count;
  /* The names listed for RAM words 0 to 7, which the Panamatik board can
     keep from one calculator to the next. */
  char low[8][16];
} listing;

static void place_add(listing *l, bool ram, unsigned address, const char *cpu,
                      unsigned value_bit, unsigned field_bit, unsigned bits) {
  np_register_place *p = &l->pending;
  if (p->segments >= NP_REGISTER_SEGMENTS)
    return;
  p->segment[p->segments++] = (np_register_segment){ram, address, cpu, value_bit, field_bit, bits};
}
static void place_ram(listing *l, unsigned address) { place_add(l, true, address, NULL, 0, 0, 56); }
static void place_cpu(listing *l, const char *name) { place_add(l, false, 0, name, 0, 0, 56); }

static void row(listing *l, const char *label, const char *value) {
  if (!l->text)
    return;
  if (l->kind == 'R' && l->pending.segments && l->pending.segment[0].ram &&
      l->pending.segment[0].address < 8)
    snprintf(l->low[l->pending.segment[0].address], sizeof l->low[0], "%.15s", label);
  if (l->capture && l->fields) {
    if (l->place_count == l->place_capacity) {
      size_t n = l->place_capacity ? 2 * l->place_capacity : 64;
      np_register_place *p = realloc(l->places, n * sizeof *p);
      if (p) {
        l->places = p;
        l->place_capacity = n;
      }
    }
    if (l->place_count < l->place_capacity) {
      np_register_place *p = &l->places[l->place_count++];
      *p = l->pending;
      p->kind = l->kind;
      snprintf(p->label, sizeof p->label, "%s", label);
      p->display = l->display;
    }
  }
  l->pending = (np_register_place){0};
  if (l->used + 256 > l->capacity) {
    char *p = realloc(l->text, l->capacity * 2);
    if (!p) {
      free(l->text);
      l->text = NULL;
      return;
    }
    l->text = p;
    l->capacity *= 2;
  }
  if (l->fields)
    l->used += snprintf(l->text + l->used, 256, "%c\t%s\t%s\n", l->kind, label, value);
  else if (value) /* a long label still gets a space before its value */
    l->used += snprintf(l->text + l->used, 256, "%-12s%s%s\n", label,
                        strlen(label) >= 12 ? " " : "", value);
  else
    l->used += snprintf(l->text + l->used, 256, "\n%s\n", label);
}
static void section(listing *l, char kind, const char *title) {
  l->kind = kind;
  if (!l->fields)
    row(l, title, NULL);
}
static bool model(listing *l, const char *name) { return !strcmp(l->model, name); }
static uint64_t ram(listing *l, unsigned address) {
  if (np_lp_present(l->app->sim))
    return np_lp_act_ram(l->app->sim, address);
  uint64_t v = 0;
  sim_read_ram(l->app->sim, address, &v);
  return v;
}
static uint64_t cpu(listing *l, const char *name) {
  if (np_lp_present(l->app->sim))
    return np_lp_act_register(l->app->sim, name);
  int r = sim_find_register(l->app->sim, l->cpu, (char *)name);
  uint64_t v = 0;
  if (r >= 0)
    sim_read_register(l->app->sim, l->cpu, r, 0, &v);
  return v;
}
static int digit(uint64_t v, int i) { return (v >> (4 * i)) & 15; }
static void trim(char *s) {
  char *start = s;
  while (*start == ' ')
    start++;
  size_t n = strlen(start);
  while (n && start[n - 1] == ' ')
    n--;
  memmove(s, start, n);
  s[n] = 0;
}

/* The HP-65 exchanges M (status) with C (X) during key scanning. The status word is the small one: a number in the
   other register has its first digit in digit 12, where the status word has none, and a zero X is all zeros. Its digit 0 is the angle mode (RAD 0, DEG 1,
   GRD 2), digit 2 the places of DSP, so with RAD and DSP 0 it is zero as well. Where X is: "m", "c", or NULL when
   both are zero and nothing tells them apart. A running program keeps flags above digit 2 of the status word, and has X in M
   at each step. */
static const char *x_register_65(listing *l) {
  if (l->at_step)
    return "m";
  uint64_t m = cpu(l, "m"), c = cpu(l, "c");
  /* After SST the status word can have a 1 or 2 in digit 12 too. It has nothing else above digit 2, and as a number its
     exponent, which begins with the places, would often be none. */
  const uint64_t rest = UINT64_C(0xfffffffff) << 12;
  bool m_number = digit(m, 12) && digit(m, 2) % 9 == 0, c_number = digit(c, 12) && digit(c, 2) % 9 == 0;
  if (m_number && c_number) {
    m_number = (m & rest) != 0;
    c_number = (c & rest) != 0;
    if (m_number && c_number)
      return "m"; /* never seen: one of them is the status word */
  }
  if (m_number)
    return "m";
  if (c_number)
    return "c";
  if (digit(m, 12) && digit(c, 12))
    return NULL;
  return m ? "c" : c ? "m" : NULL;
}
static uint64_t status_65(listing *l) {
  const char *x = x_register_65(l);
  return x ? cpu(l, *x == 'm' ? "c" : "m") : 0;
}

/* The HP-55 in TIMER: its status word is in M then, else in C, and X is the time shown. */
static bool timer_55(listing *l) {
  uint8_t position;
  return model(l, "55") && !np_lp_present(l->app->sim) && sim_get_switch(l->app->sim, 1, &position) && !position;
}
static void display_mode(listing *l) {
  np_y_state *s = &l->display;
  uint64_t status = cpu(l, "s"), v;
  int mode = 0, places = 2;
  if (l->platform == PLATFORM_VOYAGER) {
    np_y_register y;
    int address;
    np_stack_y_read(l->app->sim, s, &y, &address);
    l->program = s->program;
    s->program = false;
    if (s->places > 9)
      s->places = 9;
    l->window = (ram(l, 6) >> 35) & 15;
    l->group = true;
    return;
  }
  s->model = NP_Y_11C; /* BCD FIX/SCI/ENG formatter */
  l->group = l->platform == PLATFORM_SPICE;
  if (l->platform == PLATFORM_COCONUT) {
    v = ram(l, 14);
    places = digit(v, 4);
    mode = v & 0x8000 ? 0 : v & 0x4000 ? 2 : 1;
    s->comma = !(v & (1u << 27));
    l->group = (v & (1u << 26)) != 0;
  } else if (model(l, "35") || model(l, "35-early")) {
    l->floating = true;
  } else if (model(l, "45") || model(l, "70") || model(l, "65")) {
    v = model(l, "65") ? status_65(l) : cpu(l, "m");
    places = digit(v, 2);
    /* At a program step the HP-65 uses B for other work; its status word tells the same. */
    mode = !model(l, "65") ? digit(v, 1) != 0 : l->at_step ? digit(v, 1) < 2 : (cpu(l, "b") & 0xfff) == 0;
  } else if (model(l, "55")) {
    v = cpu(l, timer_55(l) ? "m" : "c");
    places = digit(v, 7);
    mode = digit(v, 8) & 1;
  } else if (model(l, "25") || model(l, "25c")) {
    v = cpu(l, "m1");
    places = digit(v, 0);
    mode = digit(v, 2) == 2 ? 0 : digit(v, 2) == 1 ? 1 : 2;
  } else if (model(l, "67") || model(l, "97") || model(l, "95c")) {
    v = ram(l, 0x3e);
    places = digit(v, 6);
    mode = digit(v, 5) == 2 ? 0 : digit(v, 5) == 4 ? 2 : 1;
  } else if (model(l, "29c") || model(l, "19c")) {
    v = ram(l, 0x2e);
    places = digit(v, 2);
    mode = digit(v, 13);
  } else if (model(l, "34c")) {
    v = ram(l, 0x1f);
    places = digit(v, 4);
    mode = digit(v, 3);
  } else if (!model(l, "80")) {
    places = cpu(l, "f") & 15;
    if (model(l, "38c") || model(l, "38e") || model(l, "37e"))
      s->model = NP_Y_12C;
    if (model(l, "27"))
      mode = status & 4 ? 0 : cpu(l, "m2") & 0x100 ? 1 : 2;
    else if (model(l, "31e")) /* FIX or SCI only: bit 14 is its GRD */
      mode = status & 1;
    else if (l->at_step && (model(l, "33e") || model(l, "33c")))
      mode = digit(ram(l, 8), 2); /* the status bits follow when the display is made */
    else if (model(l, "32e") || model(l, "33e") || model(l, "33c"))
      mode = !(status & 1) ? 0 : status & (model(l, "32e") ? 2 : 0x4000) ? 2 : 1;
    else if (model(l, "91"))
      mode = !(status & 4) ? 0 : status & 2 ? 2 : 1;
    else if (model(l, "21") || model(l, "22"))
      mode = !!(status & 2);
    else if (places == 10) {
      mode = 1;
      places = 6;
    }
  }
  s->notation = mode == 2 ? NP_Y_ENG : mode == 1 ? NP_Y_SCI : NP_Y_FIX;
  s->places = places > 9 ? 9 : places;
  if (mode == 2 && (model(l, "25") || model(l, "25c") || model(l, "27"))) {
    s->places += 2;
    if (s->places > 9)
      s->places = 9;
  }
}

/* The LED calculators show no angle mode. Where each ROM keeps
 * it (found by setting the three modes with its own keys, checked with sin 90),
 * or NULL for a calculator without one. */
static const char *angle_mode(listing *l) {
  static const char *const names[] = {"DEG", "RAD", "GRD"};
  int code = -1;
  uint8_t position;
  if (model(l, "21") || model(l, "91")) { /* a slide switch */
    bool three = model(l, "91"); /* DEG, GRD, RAD */
    if (sim_get_switch(l->app->sim, three ? 2 : 1, &position))
      code = !three ? position == 1 : position == 2 ? 1 : position == 1 ? 2 : 0;
  } else if (model(l, "25") || model(l, "25c")) {
    code = 2 - digit(cpu(l, "m1"), 13);
  } else if (model(l, "27")) {
    code = digit(cpu(l, "m2"), 12);
  } else if (model(l, "19c") || model(l, "29c")) {
    code = digit(ram(l, 0x2e), 0);
  } else if (model(l, "33c") || model(l, "33e")) {
    code = digit(ram(l, 0x08), 13);
  } else if (model(l, "34c")) {
    code = digit(ram(l, 0x1f), 13);
  } else if (model(l, "95c")) {
    code = digit(ram(l, 0x3e), 3);
  } else if (model(l, "31e") || model(l, "32e")) {
    uint64_t status = cpu(l, "s");
    code = status & 0x1000 ? 1 : status & 0x4000 ? 2 : 0;
  } else if (model(l, "67") || model(l, "97")) {
    uint64_t status = cpu(l, "s");
    code = status & 1 ? 1 : status & 0x4000 ? 2 : 0;
  } else if (model(l, "45")) {
    int d = digit(cpu(l, "m"), 13);
    code = d == 9 ? 0 : d == 0 ? 1 : d == 1 ? 2 : -1;
  } else if (model(l, "55")) {
    /* In PRGM mode C is busy with the program step. */
    if (!(sim_get_switch(l->app->sim, 1, &position) && position == 1)) {
      int d = digit(cpu(l, timer_55(l) ? "m" : "c"), 6);
      code = d == 0 ? 0 : d == 1 ? 1 : d == 9 ? 2 : -1;
    }
  } else if (model(l, "65")) {
    uint64_t v = status_65(l);
    int d = digit(v, 0);
    code = !digit(v, 12) && (v || x_register_65(l)) ? d == 1 ? 0 : d == 0 ? 1 : d == 2 ? 2 : -1 : -1;
  }
  return code >= 0 && code < 3 ? names[code] : NULL;
}

/* The LED machines have room for 8 or 10 mantissa digits beside an
 * exponent. HP-35 suppresses trailing zeros even in scientific notation.
 * The early fixed-point ROMs round very small numbers to zero. The later
 * ROMs switch to a full-width scientific display on FIX under/overflow. */
static bool led_exponent(listing *l, np_y_register *word, char text[160]) {
  if (l->platform == PLATFORM_VOYAGER || l->platform == PLATFORM_SPICE)
    return false;
  np_y_real x;
  np_y_real_from_register(*word, &x);
  int places = l->floating ? 9 : l->display.places;
  int keep = x.exponent + places + 1;
  bool small = x.digit[0] && (keep < 0 || (keep == 0 && x.digit[0] < 5));
  int lead = 1;
  bool hp41 = l->platform == PLATFORM_COCONUT;
  int width = l->platform == PLATFORM_WOODSTOCK || hp41 || model(l, "19c") ? 8 : 10;
  bool full = !model(l, "19c") && !model(l, "29c");
  if (l->display.notation == NP_Y_FIX) {
    if (small && (model(l, "45") || model(l, "65") || model(l, "70") || model(l, "80"))) {
      word->low = 0;
      return false;
    }
    if (!small && x.exponent < 10 && !(l->floating && x.exponent < -2))
      return false;
    if (full)
      places = width - 1;
  }
  if (!hp41 && places >= width)
    places = width - 1;
  np_y_round(&x, places + 1);
  if (places >= width)
    places = width - 1;
  if (l->display.notation == NP_Y_ENG)
    lead = 1 + (x.exponent % 3 + 3) % 3;
  int length = places + 1 > lead ? places + 1 : lead;
  if (l->floating)
    while (length > lead && !x.digit[length - 1])
      length--;
  char *p = text;
  if (x.negative)
    *p++ = '-';
  for (int i = 0; i < length; i++) {
    *p++ = '0' + x.digit[i];
    if (i + 1 == lead)
      *p++ = l->display.comma ? ',' : '.';
  }
  for (int i = length; i < width; i++)
    *p++ = ' ';
  int exponent = x.exponent - lead + 1;
  snprintf(p, (size_t)(text + 160 - p), "%c%02d", exponent < 0 ? '-' : ' ', abs(exponent));
  return true;
}

/* HP-15C matrix m: where it starts, its size, and whether it is in LU form.
 * False when it has no elements. */
static bool matrix_at(listing *l, int m, unsigned *at, unsigned *rows, unsigned *cols, bool *lu) {
  unsigned pool = 0x20, end[6];
  uint64_t v;
  while (pool < 0x100 && !sim_read_ram(l->app->sim, pool, &v))
    pool++;
  np_15c_size(ram(l, 0x19), ram(l, 0x1a), m, rows, cols);
  unsigned n = *rows * *cols;
  if (!n || !np_15c_bounds(ram(l, 0x15), pool, (unsigned)ram(l, 0x16) & 255, end) ||
      end[m] + n > end[m + 1])
    return false;
  *at = end[m];
  *lu = np_15c_lu(*rows, *cols, ram(l, *at + n - 1));
  return true;
}
static void value_text(listing *l, np_y_register reg, char text[160]);
static void value_row(listing *l, const char *label, np_y_register reg) {
  char text[160];
  l->pending.value = true;
  l->pending.integer = l->display.integer;
  value_text(l, reg, text);
  row(l, label, text);
}
static void value_text(listing *l, np_y_register reg, char text[160]) {
  np_y_state s = l->display;
  if (s.integer) {
    np_y_integer_text(&s, reg, l->stack ? l->window : -1, text);
  } else if (l->platform == PLATFORM_COCONUT && reg.low >> 48 == 0x10) {
    np_debug_value(reg.low, true, text);
  } else {
    bool matrix = s.model == NP_Y_15C && digit(reg.low, 13) == 1 && digit(reg.low, 12) >= 10 &&
                  digit(reg.low, 12) <= 14;
    if (matrix) {
      int i = digit(reg.low, 12) - 10;
      uint64_t dims = ram(l, 0x19 + i / 3) >> (40 - 16 * (i % 3));
      s.matrix_rows = (dims >> 8) & 255;
      s.matrix_cols = dims & 255;
    } else if (!s.integer) {
      /* A debugger or an unfinished firmware operation can leave a
         non-numeric field. Never index the numeric formatter with it. */
      if ((digit(reg.low, 13) != 0 && digit(reg.low, 13) != 9) ||
          (digit(reg.low, 2) != 0 && digit(reg.low, 2) != 9)) {
        snprintf(text, 160, "Unavailable");
        return;
      }
      for (int i = 0; i < 13; i++)
        if (digit(reg.low, i) > 9) {
          snprintf(text, 160, "Unavailable");
          return;
        }
    }
    if (!matrix && led_exponent(l, &reg, text))
      return;
    if (l->floating)
      s.places = 9;
    np_dm_line line;
    np_y_line(&s, reg, &line);
    char *p = text;
    for (int i = 0; i < NP_DM_CELLS; i++) {
      np_dm_cell cell = line.cell[i];
      int g = cell.glyph;
      *p++ = g <= NP_DM_9                               ? '0' + g
             : g == NP_DM_MINUS                         ? '-'
             : g >= NP_DM_A && g <= NP_DM_Z             ? 'A' + g - NP_DM_A
             : g >= NP_DM_LOWER_A && g <= NP_DM_LOWER_Z ? 'a' + g - NP_DM_LOWER_A
                                                        : ' ';
      if (cell.mark == NP_DM_MARK_PERIOD && (!s.comma || l->group))
        *p++ = '.';
      if (cell.mark == NP_DM_MARK_COMMA && (s.comma || l->group))
        *p++ = ',';
    }
    *p = 0;
    trim(text);
    unsigned at, rows, cols;
    bool lu = false;
    /* "A     2  2" reads "A--   2  2" for a matrix in LU form. */
    if (matrix && matrix_at(l, digit(reg.low, 12) - 10, &at, &rows, &cols, &lu) && lu &&
        !strncmp(text + 1, "  ", 2))
      memcpy(text + 1, "--", 2);
    if (l->floating && strchr(text, '.') && !strchr(text, ' ')) {
      p = text + strlen(text);
      while (p > text && p[-1] == '0')
        *--p = 0;
    }
    char *magnitude = text + (text[0] == '-');
    if ((l->floating || model(l, "55")) && !strncmp(magnitude, "0.", 2) &&
        strpbrk(magnitude + 2, "123456789"))
      memmove(magnitude, magnitude + 1, strlen(magnitude));
  }
}

static void number(listing *l, const char *label, uint64_t v) {
  value_row(l, label, (np_y_register){.low = v});
}
static void number_at(listing *l, const char *label, unsigned address) {
  place_ram(l, address);
  number(l, label, ram(l, address));
}
static void number_cpu(listing *l, const char *label, const char *name) {
  place_cpu(l, name);
  number(l, label, cpu(l, name));
}
/* A section for each matrix that has a size. */
static void matrices(listing *l) {
  int result = np_15c_result(ram(l, 0x1a));
  for (int m = 0; m < 5; m++) {
    unsigned at, rows, cols;
    bool lu;
    if (!matrix_at(l, m, &at, &rows, &cols, &lu))
      continue;
    char columns[8], form[32] = "", title[96];
    snprintf(columns, sizeof columns, "%u", cols);
    if (lu) /* as the calculator shows its descriptor */
      snprintf(form, sizeof form, ", LU decomposed (%c--)", 'A' + m);
    snprintf(title, sizeof title, "Matrix %c, %u×%u%s%s", 'A' + m, rows, cols, form,
             m == result ? ", RESULT" : "");
    l->kind = 'M';
    row(l, l->fields ? columns : title, l->fields ? title : NULL);
    l->kind = 'E';
    for (unsigned k = 0; k < rows * cols; k++) {
      char label[24];
      snprintf(label, sizeof label, "%c%u,%u", 'a' + m, k / cols + 1, k % cols + 1);
      uint64_t word = ram(l, at + k);
      place_ram(l, at + k);
      number(l, label, lu ? np_15c_lu_element(word) : word);
    }
  }
}

/* The caller names the flag's bit with place_add first (1 bit), or leaves
   it read-only. */
static void flag(listing *l, int id, bool set) {
  char label[24];
  l->pending.flag = true;
  snprintf(label, sizeof label, l->platform == PLATFORM_COCONUT ? "Flag %02d" : "Flag %d", id);
  if (l->fields)
    row(l, label + 5, set ? "1" : "0");
  else
    row(l, label, set ? "Set" : "Clear");
}
static void numbered_label(char label[24], unsigned i, unsigned direct, unsigned dotted) {
  if (i >= direct && i < direct + dotted)
    snprintf(label, 24, "R.%u", i - direct);
  else
    snprintf(label, 24, "R%u", i);
}
/* The number STO and RCL know a named register by, in the
 * calculator's notation, or "" when it is not one of the numbered registers. */
static void register_number(listing *l, unsigned address, char out[8]);
/* The label of a named register, followed by its number when it has one. */
static const char *named(listing *l, const char *name, unsigned address, char label[32]) {
  char number[8];
  register_number(l, address, number);
  if (*number)
    snprintf(label, 32, "%s (%s)", name, number);
  else
    snprintf(label, 32, "%s", name);
  return label;
}
static void financial(listing *l, const int addresses[5]) {
  static const char *const names[] = {"n", "i", "PV", "PMT", "FV"};
  for (int i = 0; i < 5; i++)
  {
    char label[32];
    number_at(l, named(l, names[i], addresses[i], label), addresses[i]);
  }
}

/* Logical sums in their ROM's physical order. Missing sums on early
   calculators have offset -1. Test the allocation before reading an alias. */
static const int count_first[] = {0, 1, 2, 3, 4, 5};
static const int count_last[] = {5, 0, 1, 2, 3, 4};
static void statistics(listing *l, int base, const int order[6], int limit) {
  static const char *const labels[] = {"n (Σ)", "Σx", "Σx²", "Σy", "Σy²", "Σxy"};
  for (int i = 0; i < 6; i++) {
    int addr = base + order[i];
    uint64_t v;
    if (order[i] >= 0 && addr < limit && sim_read_ram(l->app->sim, addr, &v)) {
      char label[32];
      place_ram(l, addr);
      number(l, named(l, labels[i], addr, label), v);
    }
  }
}

/* A line that explains the panel, not a register. */
static void note(listing *l, const char *text) {
  char saved = l->kind;
  if (l->fields) {
    l->kind = 'N';
    row(l, "", text);
    l->kind = saved;
  } else
    row(l, text, NULL);
}
/* The division of memory on the models that turn registers into program steps:
   the registers left, the steps allocated with them, and how many of those are
   free. The 10C, 12C, 34C, 38C and 38E convert seven steps at a time once their
   first ones are full. MEM shows the registers, and the steps still free on the
   11C, 16C and 34C, the allocated ones on the others: their unused steps hold
   GTO 00, as if it had been keyed in, so what is free is not known (-1). */
static void division_note(listing *l, unsigned registers, unsigned steps, int unused) {
  char text[96], spare[24] = "";
  if (unused >= 0)
    snprintf(spare, sizeof spare, ", %d free", unused);
  snprintf(text, sizeof text, "Memory: %u register%s, %u program steps%s", registers, registers == 1 ? "" : "s", steps, spare);
  note(l, text);
}
/* The program's end as the 11C, 16C and 34C keep it: its lowest register, and
   above that the steps used there, 1 to 7. TOP is the first register filled;
   0 is an empty program. */
static int steps_free(unsigned steps, unsigned end, unsigned top) {
  unsigned used = end ? (top - (end & 255)) * 7 + (end >> 8 & 15) : 0;
  return used <= steps ? (int)(steps - used) : -1;
}
/* The HP-41's main memory: data registers from the curtain (SIZE), below them
   the programs, the key assignments and buffers at the bottom, and what is
   free between, which its own display shows as REG nn in PRGM mode. */
static void division_41(listing *l) {
  np_mem_layout *m = malloc(sizeof *m);
  if (m && np_mem_layout_read(l->app, m) && m->curtains && m->buffers) {
    char text[128];
    snprintf(text, sizeof text, "Memory: %u registers, %u for programs and key assignments, %u free", m->main_end - m->data,
             m->data - m->end + m->buffer_end - 0xc0, m->end - m->buffer_end);
    note(l, text);
  }
  free(m);
}
/* The HP-15C's pool, one register each: numbered from R2 on, matrices, SOLVE,
   integration and the imaginary stack, programs, and what is free (MEM's
   second number). R0 and R1 are always there, outside the pool. */
static void division_15c(listing *l) {
  unsigned pool = 0x20, end[6], program = ram(l, 0x16) & 255;
  uint64_t v, bounds = ram(l, 0x15);
  while (pool < 0x100 && !sim_read_ram(l->app->sim, pool, &v))
    pool++;
  if (!np_15c_bounds(bounds, pool, program, end))
    return;
  if (!program)
    program = 0x100;
  unsigned base = bounds >> 48;
  char text[160], matrices[32] = "", special[64] = "";
  if (end[5] > end[0])
    snprintf(matrices, sizeof matrices, ", %u in matrices", end[5] - end[0]);
  if (base > pool)
    snprintf(special, sizeof special, ", %u for SOLVE, ∫ or complex numbers", base - pool);
  snprintf(text, sizeof text, "Memory: %u registers%s%s, %u for program steps, %u free", end[0] - base + 2, matrices, special,
           0x100 - program, program - end[5]);
  note(l, text);
}

/* Every installed HP-41 main-memory module extends the contiguous block.
   SIZE's data curtain (RAM 00D) specifies which part belongs to R00 up. */
static void coconut(listing *l) {
  division_41(l);
  uint64_t f = ram(l, 14);
  section(l, 'F', "Flags");
  for (int i = 0; i < 56; i++) {
    place_add(l, true, 14, NULL, 0, 55 - i, 1);
    flag(l, i, (f >> (55 - i)) & 1);
  }
  uint64_t partition = ram(l, 13);
  unsigned first = (partition >> 12) & 0xfff;
  if (first < 0xc0)
    return;
  section(l, 'R', "User registers");
  l->numbered_base = first;
  unsigned sigma = partition >> 44;
  if (sigma >= first && sigma < 0x200)
    statistics(l, sigma, count_last, 0x200);
  uint64_t v;
  for (unsigned a = first; a < 0x200 && sim_read_ram(l->app->sim, a, &v); a++) {
    char label[24];
    snprintf(label, sizeof label, "R%02u", a - first);
    place_ram(l, a);
    number(l, label, v);
  }
}

/* The 16C packs WSIZE into consecutive nibbles, including registers
   crossing a physical 56-bit word. The first program word ends the pool. */
static unsigned integer_registers(listing *l, unsigned base, unsigned end, int *digits) {
  int width = *digits = l->display.integer ? (l->display.word_size + 3) / 4 : 14;
  return width < 1 || width > 32 || end < base || end > 0xfd ? 0 : (end - base) * 14 / width;
}
static void integer_storage(listing *l, unsigned base, unsigned end) {
  int width;
  unsigned count = integer_registers(l, base, end, &width);
  if (!count)
    return;
  uint64_t pool[256];
  for (unsigned i = base; i < end; i++)
    pool[i] = ram(l, i);
  for (unsigned i = 0; i < count; i++) {
    np_y_register v = {0};
    /* One segment per physical word the register's nibbles fall in. */
    for (int j = 0; j < width;) {
      unsigned offset = i * width + j, in_word = 14 - offset % 14;
      unsigned n = (unsigned)(width - j) < in_word ? (unsigned)(width - j) : in_word;
      place_add(l, true, base + offset / 14, NULL, 4 * j, 4 * (offset % 14), 4 * n);
      j += n;
    }
    for (int j = 0; j < width; j++) {
      unsigned offset = i * width + j;
      uint64_t d = digit(pool[base + offset / 14], offset % 14);
      if (j < 16)
        v.low |= d << (4 * j);
      else
        v.high |= d << (4 * (j - 16));
    }
    char label[24];
    if (i < 16)
      snprintf(label, sizeof label, "R%X", i);
    else if (i < 32)
      snprintf(label, sizeof label, "R.%X", i - 16);
    else
      snprintf(label, sizeof label, "R%u", i);
    value_row(l, label, v);
  }
}

/* The RAM address of numbered register i; base as voyager() finds it. */
static unsigned voyager_address(np_y_model m, unsigned base, unsigned i) {
  if (m == NP_Y_15C)
    return i < 2 ? 0x10 + i : base + i - 2;
  if (m == NP_Y_12C)
    return i == 0 ? 0xe6 : i <= 6 ? 0xdf + i : base + i;
  return base + i;
}

static void voyager(listing *l) {
  np_y_model m = l->display.model;
  uint64_t meta = ram(l, 7);
  unsigned count = 0, base = 0;
  /* The 11C and 16C: the lowest program register. FF has the current line's, which GTO moves alone. */
  unsigned last = ram(l, 0xfe) & 0xfff, stop = last & 255;
  if (m == NP_Y_11C || m == NP_Y_16C) {
    base = m == NP_Y_16C && strstr(calcdef_get_model_name(sim_get_calcdef(l->app->sim)), "extended") ? 0x4d : 0xe0;
    if (stop < base || stop > 0xfd)
      stop = 0xfd;
  }
  if (m == NP_Y_11C) {
    count = stop - base > 20 ? 20 : stop - base;
    unsigned steps = 63 + 7 * (20 - count);
    division_note(l, count, steps, steps_free(steps, last, 0xfc));
  } else if (m == NP_Y_16C) {
    int width;
    unsigned steps = (0xfd - stop) * 7;
    division_note(l, integer_registers(l, base, stop, &width), steps, steps_free(steps, last, 0xfc));
  } else if (m == NP_Y_15C) {
    division_15c(l);
  } else if (m == NP_Y_10C || m == NP_Y_12C) {
    unsigned end = 0xe0 + ((ram(l, m == NP_Y_10C ? 0xfb : 0xfe) >> 8) & 31), most = m == NP_Y_10C ? 10 : 20;
    base = m == NP_Y_10C ? 0xf0 : 0xe9;
    count = end > base ? end - base : 0;
    if (count > most)
      count = most;
    division_note(l, count, (m == NP_Y_10C ? 9 : 8) + 7 * (most - count), -1);
  }
  if (m == NP_Y_11C || m == NP_Y_15C || m == NP_Y_16C) {
    section(l, 'F', "Flags");
    uint64_t f = m == NP_Y_11C ? meta >> 48 : m == NP_Y_16C ? ram(l, 6) >> 24 : ram(l, 0x1a) >> 8;
    int n = m == NP_Y_11C ? 2 : m == NP_Y_16C ? 6 : 10;
    for (int i = 0; i < n; i++) {
      /* 15C flag 8 (Complex mode) is status bit 3. Like flag 9 and the 16C's
         flags 3-5 it is changed with the calculator's own g SF/CF keys
         (flag_info.h), which also allocate the imaginary stack. */
      if (m == NP_Y_15C && i == 8)
        place_add(l, false, 0, "s", 0, 3, 1);
      else
        place_add(l, true, m == NP_Y_11C ? 7 : m == NP_Y_16C ? 6 : 0x1a, NULL, 0,
                  i + (m == NP_Y_11C ? 48 : m == NP_Y_16C ? 24 : 8), 1);
      flag(l, i, m == NP_Y_15C && i == 8 ? !!(cpu(l, "s") & 8) : (f >> i) & 1);
    }
  }
  if (m == NP_Y_15C)
    matrices(l);
  section(l, 'R', "User registers");
  if (m == NP_Y_16C) {
    np_y_register index = {.low = ram(l, 0xfd) | (((ram(l, 0xfe) >> 12) & 255) << 56)};
    place_add(l, true, 0xfd, NULL, 0, 0, 56);
    place_add(l, true, 0xfe, NULL, 56, 12, 8);
    if (l->display.word_size > 64) {
      index.high = ram(l, 0x17) | (((ram(l, 0x16) >> 40) & 255) << 56);
      place_add(l, true, 0x17, NULL, 64, 0, 56);
      place_add(l, true, 0x16, NULL, 120, 40, 8);
    }
    value_row(l, "I", index);
    integer_storage(l, base, stop);
    return;
  }
  if (m == NP_Y_15C) {
    uint64_t bounds = ram(l, 0x15);
    base = bounds >> 48;
    unsigned end = (bounds >> 40) & 255;
    /* The exclusive end wraps to 00 when DIM consumes the last RAM word. */
    if (base && !end)
      end = 0x100;
    count = end >= base ? 2 + end - base : 2;
  }
  l->numbered_base = base;
  l->numbered_count = count;
  if (m == NP_Y_11C || m == NP_Y_15C)
    number_at(l, "I", m == NP_Y_11C ? 0xfd : 0x12);
  if (m == NP_Y_12C) {
    financial(l, (int[]){0xef, 0xee, 0xed, 0xec, 0xeb});
    if (count > 1)
      statistics(l, 0xe0, count_first, 0xe0 + count - 1);
  } else if (m == NP_Y_15C) {
    if (base && count > 2)
      statistics(l, base, count_first, base + count - 2);
  } else {
    statistics(l, base, count_first, base + count);
  }
  for (unsigned i = 0; i < count; i++) {
    char label[24];
    numbered_label(label, i, 10, 10);
    number_at(l, label, voyager_address(m, base, i));
  }
}

/* Program displays reuse the LED cells for instruction addresses. These ROMs
   retain the actual X in the indicated CPU register while in program mode. The HP-19C and 29C take it from RAM 02F
   when they are back in RUN: C has only a copy. */
typedef struct {
  const char *model;
  int last, count;
  const char *program_x;
} legacy_map;
enum { NO_LAST = -1, LAST_M2 = -2 };
static const legacy_map legacy[] = {{"35", NO_LAST},
                                    {"35-early", NO_LAST},
                                    {"45", 0, 9},
                                    {"55", 0x20, 20, "m"},
                                    {"65", 0, 9, "m or c"},
                                    {"70", NO_LAST},
                                    {"80", NO_LAST},
                                    {"21", NO_LAST},
                                    {"22", NO_LAST, 10},
                                    {"25", 8, 8, "m2"},
                                    {"25c", 8, 8, "m2"},
                                    {"27", 15, 10},
                                    {"19c", 0x1f, 30, "ram"},
                                    {"29c", 0x1f, 30, "ram"},
                                    {"31e", LAST_M2, 4},
                                    {"32e", 10, 9},
                                    {"33c", LAST_M2, 8, "m1"},
                                    {"33e", LAST_M2, 8, "m1"},
                                    {"34c", 0x20, 20, "m2"},
                                    {"37e", NO_LAST, 7},
                                    {"38c", 0x0a, 20, "m2"},
                                    {"38e", 0x1e, 20, "m2"},
                                    {"67", LAST_M2, 10, "c"},
                                    {"97", LAST_M2, 10, "c"},
                                    {"95c", LAST_M2, 16, "c"},
                                    {"91", LAST_M2, 10},
                                    {"92", 15, 20}};
/* Models whose one storage register is a CPU register, not RAM: what STO and
 * RCL work on (HP-35, HP-80) or the HP-21's memory. */
static const struct {
  const char *model, *cpu;
} memory_cpu[] = {{"35", "m"}, {"35-early", "m"}, {"21", "m1"}, {"80", "m"}};
static const char *memory_register(listing *l) {
  for (size_t i = 0; i < sizeof memory_cpu / sizeof memory_cpu[0]; i++)
    if (model(l, memory_cpu[i].model))
      return memory_cpu[i].cpu;
  return NULL;
}
/* The CPU register the next operation of an LED calculator in RUN mode takes X from (found by writing to each and
   pressing +, on every model): in the HP-65 the one of C and M that is not its status word. NULL while a number
   is typed into the HP-55, which then takes it from the display, and when the HP-65's words do not tell. */
static const char *x_register(listing *l) {
  static const char *const m2[] = {"25", "25c", "32e", "34c", "38c", "38e", "92"}, *const m1[] = {"33c", "33e", "91"};
  for (size_t i = 0; i < sizeof m2 / sizeof *m2; i++)
    if (model(l, m2[i]))
      return "m2";
  for (size_t i = 0; i < sizeof m1 / sizeof *m1; i++)
    if (model(l, m1[i]))
      return "m1";
  if (model(l, "65"))
    return x_register_65(l);
  if (model(l, "55"))
    return cpu(l, "s") & 0x200 ? NULL : "m";
  return "c";
}
/* The HP-65's X, wherever it is; a zero that cannot be told from the status word is not for Set. */
static void x_65(listing *l) {
  const char *name = x_register_65(l);
  if (name)
    number_cpu(l, "X", name);
  else
    number(l, "X", 0);
}
/* The number a Classic has in its display registers, also while the display is dark: A has its sign, ten digits and the
   exponent, and a 2 in B is at the last digit before the point, at A's sign when the point comes first. */
static uint64_t classic_shown(listing *l) {
  uint64_t a = cpu(l, "a"), b = cpu(l, "b"), x = a & (UINT64_C(15) << 52);
  int before = 0, zeros = 0;
  while (before < 10 && digit(b, 13 - before) != 2)
    before++;
  uint64_t digits = (a >> 12) & UINT64_C(0xffffffffff);
  while (digits && !(digits >> 36)) {
    digits <<= 4;
    zeros++;
  }
  if (!digits)
    return 0;
  int exponent = 10 * digit(a, 1) + digit(a, 0);
  exponent = (digit(a, 2) == 9 ? -exponent : exponent) + before - 1 - zeros;
  exponent = exponent > 99 ? 99 : exponent < -99 ? -99 : exponent;
  unsigned e = (unsigned)(exponent < 0 ? 1000 + exponent : exponent);
  return x | digits << 12 | (uint64_t)(e / 100) << 8 | (uint64_t)(e / 10 % 10) << 4 | e % 10;
}
/* X of a calculator that is switched off. */
static void off_x(listing *l) {
  if (model(l, "65")) {
    x_65(l);
    return;
  }
  const char *name = x_register(l);
  if (name)
    number_cpu(l, "X", name);
  else /* a number still being typed into the HP-55 is only in the display */
    number(l, "X", classic_shown(l));
}
/* X where an LED calculator begins a program step. The firmware uses the display registers for its own work there, so
   the display is dark or shows a pattern that only looks like a number. */
static void step_x(listing *l) {
  static const char *const b[] = {"19c", "29c", "67", "97", "95c"};
  const char *name = x_register(l);
  for (size_t i = 0; i < sizeof b / sizeof *b; i++)
    if (model(l, b[i]))
      name = "b";
  if (name)
    number_cpu(l, "X", name);
  else
    number(l, "X", classic_shown(l));
}
/* Whether an LED display that is lit shows X, whose register has word: the number in the calculator's format, or as it
   is being typed. PSE shows it while the register is busy: then the text is a number just as the calculator writes it. */
static bool shows_x(listing *l, uint64_t word, const char *screen) {
  char text[160], spaced[72];
  /* The LED displays have a point in every number. */
  if (!strchr(screen, '.'))
    return false;
  value_text(l, (np_y_register){.low = word}, text);
  if (!strcmp(text, screen))
    return true;
  uint64_t typed = 0;
  if (strpbrk(screen, "0123456789")) {
    /* "1.234567891-03" has no room for a space. */
    const char *minus = strchr(screen + 1, '-');
    int mantissa = minus ? (int)(minus - screen) : (int)strlen(screen);
    snprintf(spaced, sizeof spaced, "%.*s%s%s", mantissa, screen, minus ? " " : "", minus ? minus : "");
    if (!np_register_parse_real(spaced, l->display.comma, &typed, text, sizeof text))
      return false;
  }
  const uint64_t mantissa = UINT64_C(0xffffffffff) << 12;
  if (typed == word || (!(typed & mantissa) && !(word & mantissa)))
    return true;
  value_text(l, (np_y_register){.low = typed}, text);
  return !strcmp(text, screen);
}
static bool program_mode(listing *l) {
  np_mode_switch at;
  uint8_t position;
  if (!np_mode_switch_find(l->app, &at))
    return (cpu(l, "s") & 0x800) != 0;
  if (np_lp_present(l->app->sim))
    return np_lp_program_mode(l->app->sim);
  return sim_get_switch(l->app->sim, (uint8_t)at.number, &position) && position == at.prgm;
}
static void legacy_x(listing *l, const legacy_map *map, const char *screen) {
  if (l->at_step) {
    step_x(l);
    return;
  }
  bool numeric = strspn(screen, "0123456789 -.,") == strlen(screen);
  /* The time is in no register as a number. */
  if (timer_55(l)) {
    row(l, "X", numeric && !np_power_is_off(l->app->sim) ? screen : "Unavailable");
    return;
  }
  bool program = map && map->program_x && program_mode(l);
  /* Digits lit by chance while a program runs can have the shape of a letter. The HP-95C spells Error as 5EE 5. */
  bool message = !numeric && (np_lp_present(l->app->sim) || strstr(screen, "Err") || strstr(screen, "Crd") ||
                              strstr(screen, "5EE"));
  if (map && map->program_x && (program || message)) {
    if (model(l, "65"))
      x_65(l);
    else if (!strcmp(map->program_x, "ram") && program)
      number_at(l, "X", 0x2f);
    else if (!strcmp(map->program_x, "ram"))
      number_cpu(l, "X", "c");
    else
      number_cpu(l, "X", map->program_x);
    return;
  }
  /* The dark display of a calculator that is off says nothing about X. */
  if (np_power_is_off(l->app->sim)) {
    off_x(l);
    return;
  }
  const char *name = x_register(l);
  uint64_t word = name ? cpu(l, name) : classic_shown(l);
  /* After Set the display shows the old X until the next key. */
  const np_app *a = l->app;
  if (numeric && name && a->set_x.valid && a->set_x.word == word &&
      !strcmp(a->set_x.screen, np_display_text(l->app))) {
    number_cpu(l, "X", name);
    return;
  }
  /* An error blinks a Classic's display, and C counts the time. */
  if (!np_lp_present(l->app->sim) && calcdef_get_arch(sim_get_calcdef(l->app->sim)) == ARCH_CLASSIC &&
      (cpu(l, "s") & 0x20)) {
    number(l, "X", classic_shown(l));
    return;
  }
  /* The other firmware of a Panamatik board keeps X elsewhere. */
  if (numeric && (np_lp_present(l->app->sim) ? *screen != 0 : shows_x(l, word, screen))) {
    if (name) {
      place_cpu(l, name);
      l->pending.value = true;
    }
    row(l, "X", screen);
  } else {
    /* Between two steps, or inside a function, the firmware also calculates with the register that holds X at rest. */
    row(l, "X", "Unavailable");
  }
}
static const struct {
  const char *model;
  int base;
  const int *order;
} sums[] = {
  {"55", 0, count_first}, {"67", 0x34, count_last}, {"97", 0x34, count_last},
  {"95c", 0x33, count_first}, {"19c", 10, count_first}, {"29c", 10, count_first},
  {"27", 4, count_first}, {"32e", 0, count_first}, {"33c", 2, count_first},
  {"33e", 2, count_first}, {"34c", 0, count_first}, {"37e", 10, count_first},
  {"38e", 10, count_first}, {"38c", 0, count_first}, {"91", 10, count_first},
  {"92", 0x20, count_first},
  {"45", 5, (const int[]){0, 2, 1, 3, -1, -1}},
  {"25", 3, (const int[]){0, 4, 3, 1, -1, 2}},
  {"25c", 3, (const int[]){0, 4, 3, 1, -1, 2}},
  {"22", 5, (const int[]){2, 4, 3, 1, -1, 0}}
};
/* The RAM address of numbered register i of the list, and its label. */
static unsigned legacy_address(listing *l, unsigned i) {
  if (model(l, "65"))
    return (i + 1) * 10;
  if (model(l, "45")) /* R1 to R9: STO 0 does nothing */
    return i + 1;
  if (model(l, "32e")) /* R0 to R8, after the sums' R.0 to R.5 and Last X */
    return i + 11;
  if (model(l, "55"))
    return i < 10 ? 16 + i : i - 10;
  if (model(l, "34c"))
    return i >= 15 ? i + 1 : i; /* I occupies 00F */
  if (model(l, "92")) /* R0-R9 at 00-09, then R.0-R.9 at 10-19 */
    return i < 10 ? i : i + 6;
  if (model(l, "38e") || model(l, "37e"))
    return i + 9;
  if (model(l, "38c"))
    return i == 0 ? 6 : i <= 6 ? i - 1 : i + 9;
  if (model(l, "95c") && i >= 10)
    return 0x33 + i - 10;
  return i;
}
static void legacy_label(listing *l, unsigned i, char label[24]) {
  if (model(l, "65") || model(l, "45"))
    snprintf(label, 24, "R%u", i + 1);
  else
    numbered_label(label, i, 10, model(l, "19c") || model(l, "29c") ? 6 : 10);
}
/* Named sums in registers the numbered list does not show: the address is the
 * register's place in R0-R9 and then R.0 on. The HP-32E's sums are R.0 to R.5;
 * the HP-92's are its own RΣ0 to RΣ5, at RAM 0x20. */
static const struct {
  const char *model;
  unsigned direct, dotted;
} unlisted[] = {{"22", 10, 0}, {"27", 10, 0}, {"32e", 0, 6}, {"45", 10, 0}, {"91", 10, 6}};
static void register_number(listing *l, unsigned address, char out[8]) {
  char label[24] = "";
  out[0] = 0;
  if (l->platform == PLATFORM_COCONUT) {
    if (address >= l->numbered_base)
      snprintf(label, sizeof label, "R%02u", address - l->numbered_base);
  } else if (l->platform == PLATFORM_VOYAGER) {
    for (unsigned i = 0; i < l->numbered_count && !label[0]; i++)
      if (voyager_address(l->display.model, l->numbered_base, i) == address)
        numbered_label(label, i, 10, 10);
  } else {
    for (unsigned i = 0; i < l->numbered_count && !label[0]; i++)
      if (legacy_address(l, i) == address)
        legacy_label(l, i, label);
    /* The HP-67/97 secondary registers, RS0-RS9 in their handbooks. */
    if ((model(l, "67") || model(l, "97")) && address >= 0x30 && address < 0x3a)
      snprintf(label, sizeof label, "RS%u", address - 0x30);
    for (size_t k = 0; k < sizeof unlisted / sizeof unlisted[0]; k++)
      if (model(l, unlisted[k].model) && address < unlisted[k].direct + unlisted[k].dotted)
        numbered_label(label, address, unlisted[k].direct, unlisted[k].dotted);
    if (model(l, "92") && address >= 0x20 && address < 0x26)
      snprintf(label, sizeof label, "RΣ%u", address - 0x20);
  }
  snprintf(out, 8, "%.7s", label);
}
/* The numbered registers that are not program steps now. */
static unsigned legacy_count(listing *l, const legacy_map *map) {
  unsigned count = (unsigned)map->count;
  if (model(l, "34c")) {
    /* RAM 1F: the lowest register of the program, above the storage registers */
    unsigned program = ram(l, 0x1f) & 0xfff;
    while (program && count && legacy_address(l, count - 1) >= (program & 255))
      count--;
    unsigned steps = 70 + 7 * (20 - count);
    if (!np_lp_present(l->app->sim))
      /* I, at 0F, lies between R.5 and R.4 and is never a program step */
      division_note(l, count, steps, steps_free(steps, program, (program & 255) < 0x0f ? 0x1d : 0x1e));
  } else if ((model(l, "38e") || model(l, "38c")) && !np_lp_present(l->app->sim)) {
    /* One digit, as MEM reads it: 13 with R0 to R.9, 0 with R0 to R6 */
    unsigned left = (unsigned)digit(ram(l, model(l, "38e") ? 0x08 : 0x1e), 2);
    count = left > 13 ? 20 : 7 + left;
    division_note(l, count, 8 + 7 * (20 - count), -1);
  }
  return count;
}
static void legacy_registers(listing *l, const legacy_map *map) {
  bool top = model(l, "67") || model(l, "97");
  unsigned count = legacy_count(l, map);
  if (top || model(l, "65") || model(l, "34c")) {
    section(l, 'F', "Flags");
    if (model(l, "65")) {
      uint64_t f = cpu(l, "hp65_flags");
      place_add(l, false, 0, "hp65_flags", 0, 4, 1);
      flag(l, 1, f & 16);
      place_add(l, false, 0, "hp65_flags", 0, 6, 1);
      flag(l, 2, f & 64);
    } else {
      uint64_t f = ram(l, top ? 0x3e : 0x1f);
      for (int i = 0; i < 4; i++) {
        place_add(l, true, top ? 0x3e : 0x1f, NULL, 0, 4 * (top ? 3 - i : 5 + i), 1);
        flag(l, i, digit(f, top ? 3 - i : 5 + i) & 1);
      }
    }
  }
  /* The HP-35 and other stack-only models have no register list. */
  size_t index = 0, n = sizeof sums / sizeof sums[0];
  while (index < n && !model(l, sums[index].model))
    index++;
  if (!map->count && index == n && !model(l, "70") && !memory_register(l))
    return;
  section(l, 'R', "User registers");
  l->numbered_count = count;
  if (model(l, "37e") || model(l, "38e"))
    financial(l, (int[]){0, 1, 2, 3, 4});
  else if (model(l, "38c"))
    financial(l, (int[]){15, 14, 13, 12, 11});
  else if (model(l, "22") || model(l, "27"))
    financial(l, (int[]){10, 11, 13, 12, 14});
  else if (model(l, "70"))
    financial(l, (int[]){2, 3, 5, 4, 6});
  else if (model(l, "92"))
    financial(l, (int[]){0x33, 0x31, 0x32, 0x34, 0x30});
  /* The HP-70's memory M (STO, M and M+ work on it) and its constant K, which
     holds 12 until it is stored over (K recalls it). */
  if (model(l, "70")) {
    number_at(l, "M", 0);
    number_at(l, "K", 1);
  }
  if (memory_register(l))
    number_cpu(l, "M", memory_register(l));
  if (top) {
    for (int i = 0; i < 5; i++) {
      char label[] = {'A' + i, 0};
      number_at(l, label, 10 + i);
    }
  }
  if (top || model(l, "34c") || model(l, "95c"))
    number_at(l, "I", 15);
  if (index < n) {
    /* RAM 1F, as above; 700 is a program that has every register, down to 00 */
    unsigned program = model(l, "34c") ? ram(l, 0x1f) & 0xfff : 0;
    statistics(l, sums[index].base, sums[index].order, program ? program & 255 : 256);
  }
  for (unsigned i = 0; i < count; i++) {
    unsigned address = legacy_address(l, i);
    char label[24];
    legacy_label(l, i, label);
    number_at(l, label, address);
  }
  if (top) {
    for (int i = 0; i < 10; i++) {
      char label[24];
      snprintf(label, sizeof label, "RS%d", i);
      number_at(l, label, 0x30 + i);
    }
  }
}

static bool np_x_idle(listing *l) {
  return l->platform == PLATFORM_COCONUT || l->platform == PLATFORM_VOYAGER ? !cpu(l, "awake") : true;
}
static char *finish(listing *l, listing *capture) {
  if (capture)
    *capture = *l;
  return l->text;
}
/* The HP-01's memory register as a decimal: digits 3 to 10 of the word are the
 * mantissa, 0 to 2 the exponent (999 is -1), digit 11 the sign (9 is minus). */
static void hp01_memory(uint64_t m, char out[40]) {
  char digits[9];
  for (int i = 0; i < 8; i++)
    digits[i] = (char)('0' + digit(m, 10 - i));
  digits[8] = 0;
  int exponent = digit(m, 2) * 100 + digit(m, 1) * 10 + digit(m, 0);
  if (exponent >= 500)
    exponent -= 1000;
  bool bad = false;
  for (int i = 0; i < 8; i++)
    bad |= digit(m, 3 + i) > 9;
  if (bad || (digit(m, 11) != 0 && digit(m, 11) != 9)) {
    snprintf(out, 40, "Unavailable");
    return;
  }
  char *p = out;
  if (digit(m, 11) == 9)
    *p++ = '-';
  if (exponent >= 8 || exponent < -8) {
    p += snprintf(p, 24, "%c.%sE%d", digits[0], digits + 1, exponent);
    return;
  }
  char body[40];
  size_t n = 0;
  if (exponent >= 0) {
    for (int i = 0; i <= exponent; i++)
      body[n++] = i < 8 ? digits[i] : '0';
    int last = 7;
    while (last > exponent && digits[last] == '0')
      last--;
    if (last > exponent) {
      body[n++] = '.';
      for (int i = exponent + 1; i <= last; i++)
        body[n++] = digits[i];
    }
  } else {
    body[n++] = '0';
    body[n++] = '.';
    for (int i = 0; i < -exponent - 1; i++)
      body[n++] = '0';
    int last = 7;
    while (last > 0 && digits[last] == '0')
      last--;
    for (int i = 0; i <= last; i++)
      body[n++] = digits[i];
  }
  body[n] = 0;
  snprintf(p, 24, "%.23s", body);
}

/* Cricket stores packed decimal HHMMSS in the low six digits of CL and AL.
   SW has two more digits for hundredths. These registers keep ticking even
   when the display is off. As with M, only the watch keys can change them. */
static void hp01_registers(listing *l) {
  char text[40];
  section(l, 'R', "Registers");
  hp01_memory(cpu(l, "m"), text);
  row(l, "M", text);
  unsigned sw = (unsigned)cpu(l, "sw");
  snprintf(text, sizeof text, "%02x:%02x:%02x.%02x",
           sw >> 24, sw >> 16 & 255, sw >> 8 & 255, sw & 255);
  row(l, "Stopwatch", text);
  unsigned al = (unsigned)cpu(l, "al");
  snprintf(text, sizeof text, "%02x:%02x:%02x (%s)",
           al >> 16 & 255, al >> 8 & 255, al & 255, cpu(l, "alarm_active") ? "on" : "off");
  row(l, "Alarm", text);
  unsigned cl = (unsigned)cpu(l, "cl");
  snprintf(text, sizeof text, "%02x:%02x:%02x", cl >> 16 & 255, cl >> 8 & 255, cl & 255);
  row(l, "Clock", text);
}

/* What the Panamatik board adds to the calculator in use (Woodstock and Spice LP
 * manuals). With the "Data interchange" ("Keep registers") flag on, RAM words 0
 * to 7 stay when the board switches calculators: name what this one keeps there.
 * The user's constants, 20 to 99 in the board's flash, can be recalled (f RCL .)
 * only by the HP-25, 25C and 29C programs (every face and menu entry tried).
 * Nothing is listed when neither applies. Shown only: the constants change with
 * the firmware's own keys. */
static void panamatik_shared(listing *l) {
  sim_t *sim = l->app->sim;
  struct lp_board *board = np_lp_board(sim);
  const uint8_t *flash = np_lp_flash(sim);
  if (!board || !flash)
    return;
  char kept[256] = "";
  if (board->pic.mem[LP_USER_FLAGS + 2] & 2) {
    size_t used = 0;
    for (unsigned a = 0; a < 8 && used < sizeof kept - 24; a++) {
      unsigned first, next, end = a;
      if (!l->low[a][0])
        continue;
      /* R0, R1, R2 reads R0-R2 */
      while (sscanf(l->low[a], "R%u", &first) == 1 && end < 7 &&
             sscanf(l->low[end + 1], "R%u", &next) == 1 && next == first + (end + 1 - a))
        end++;
      used += snprintf(kept + used, sizeof kept - used, "%s%s%s%s", used ? ", " : "", l->low[a],
                       end > a ? "-" : "", end > a ? l->low[end] : "");
      a = end;
    }
  }
  const bool constants = model(l, "25") || model(l, "25c") || model(l, "29c");
  bool titled = false;
#define TITLE() \
  do { \
    if (!titled && !l->fields) \
      row(l, "Shared by all calculators", NULL); \
    titled = true; \
  } while (0)
  l->kind = 'R';
  if (*kept) {
    TITLE();
    row(l, "Shared", kept); /* a short label: Windows' list has a tab stop after it */
  }
  for (unsigned n = 20; constants && n < 100; n++) {
    const uint8_t *c = flash + 6 * 0x10000 + 0xFC00 + n * 8;
    uint64_t word = 0;
    bool erased = true, empty = true;
    for (int i = 6; i >= 0; i--) {
      word = word << 8 | c[i];
      erased &= c[i] == 0xFF;
      empty &= c[i] == 0;
    }
    if (erased || empty)
      continue;
    char label[16];
    snprintf(label, sizeof label, "Const %u", n);
    TITLE();
    number(l, label, word);
  }
#undef TITLE
}

static char *report(np_app *app, bool fields, listing *capture) {
  listing l = {.app = app, .capacity = 1024, .fields = fields, .kind = 'S', .capture = capture != NULL};
  if (!app || !app->sim || !app->kml || !app->kml->model)
    return NULL;
  l.text = calloc(1, l.capacity);
  l.model = np_active_model(app);
  l.cpu = sim_get_next_chip(app->sim, NULL);
  l.platform = calcdef_get_platform(sim_get_calcdef(app->sim));
  int lp_type = np_lp_running(app->sim);
  if (lp_type >= 5 && lp_type <= 10)
    l.platform = PLATFORM_SPICE;
  char screen[64];
  snprintf(screen, sizeof screen, "%s", np_display_text(app));
  trim(screen);
  if (l.platform == PLATFORM_KISS && model(&l, "10")) {
    /* The HP-10 (Owner's Handbook pp. 27-31): the display, the memory M, the
       accumulator that +, - and the totals work on, and the automatic decimal
       mode, which has no annunciator. The firmware keeps M in RAM register 0,
       the accumulator in the CPU's M1 register and the mode in the top digit
       of RAM register 2. */
    row(&l, "Display", screen);
    number_at(&l, "M", 0);
    number_cpu(&l, "Accumulator", "m1");
    row(&l, "Auto decimal", ((ram(&l, 2) >> 52) & 15) ? "ON" : "OFF");
    return finish(&l, capture);
  }
  if (NP_ONLY_HP01 || l.platform == PLATFORM_CRICKET || l.platform == PLATFORM_KISS) {
    row(&l, "Display", screen);
    if (fields) {
      l.kind = 'N';
      row(&l, "", "This calculator has no RPN stack.");
    } else
      row(&l, "This calculator has no RPN stack.", NULL);
    /* Android reads everything after the first R as a register. */
    if (NP_HAS_HP01 && model(&l, "01"))
      hp01_registers(&l);
    return finish(&l, capture);
  }
  l.at_step = sim_program_at_step(app->sim);
  display_mode(&l);
  l.stack = true;
  const char *const names[] = {"Y", "Z", "T", "Last X"};
  if (l.platform == PLATFORM_VOYAGER || l.platform == PLATFORM_COCONUT) {
    np_y_model m = l.display.model;
    bool hp41 = l.platform == PLATFORM_COCONUT;
    uint64_t upper = hp41 ? 0 : ram(&l, 7);
    /* While a number is typed, X is the LCD as it is, with the cursor. Everything else comes from the X register:
       the LCD of a running program is dark, or says "running", or still has what VIEW or PSE put there, and at rest
       it can show a message, a program line or a part of X. */
    bool typing = hp41 ? (ram(&l, 14) & 0x400) != 0 : (cpu(&l, "s") & 0x80) != 0;
    bool number_shown =
        hp41 ? strpbrk(screen, "0123456789") &&
                   strspn(screen, "0123456789-., _") == strlen(screen) && !(ram(&l, 14) & 0x88)
             : *screen && !l.program && strspn(screen, "0123456789-., AbCdEFhdob") == strlen(screen);
    bool stored_x = !typing || !np_x_idle(&l) || !number_shown;
    const int levels[] = {2, 1, 0, -1, 3}; /* T, Z, Y, X, Last X */
    for (int level = 0; level < 5; level++) {
      int i = levels[level];
      int a = hp41 ? (i == 3 ? 4 : 2 - i) : m == NP_Y_10C ? 0xfc + i : i;
      if (!hp41 && i == 3)
        a = m == NP_Y_10C ? 0xff : m == NP_Y_12C ? 0xea : m == NP_Y_15C ? 0x13 : 3;
      np_y_register word = {.low = !hp41 && i < 0 ? cpu(&l, "n") : ram(&l, a)};
      if (i < 0 && !stored_x) {
        /* A display that shows exactly the stored X is X, and Set can change it. */
        char text[160];
        np_y_register shown = word;
        if (l.display.integer) {
          shown.low |= ((upper >> 4) & 255) << 56;
          if (l.display.word_size > 64)
            shown.high = ram(&l, 0x11) | ((ram(&l, 0x16) & 255) << 56);
        }
        value_text(&l, shown, text);
        if (strcmp(text, screen)) {
          row(&l, "X", screen);
          continue;
        }
      }
      if (!hp41 && i < 0)
        place_cpu(&l, "n");
      else
        place_ram(&l, a);
      if (l.display.integer) {
        word.low |= ((upper >> (12 + 8 * i)) & 255) << 56;
        place_add(&l, true, 7, NULL, 56, 12 + 8 * i, 8);
        if (l.display.word_size > 64) {
          word.high = ram(&l, 0x12 + i) | (((ram(&l, 0x16) >> (8 + 8 * i)) & 255) << 56);
          place_add(&l, true, 0x12 + i, NULL, 64, 0, 56);
          place_add(&l, true, 0x16, NULL, 120, 8 + 8 * i, 8);
        }
      }
      value_row(&l, i < 0 ? "X" : names[i], word);
    }
    l.stack = false;
    if (!hp41 && m == NP_Y_15C && (cpu(&l, "s") & 8) && (ram(&l, 0x15) >> 48) >= 5) {
      /* Complex mode (flag 8) takes five registers off the bottom of the numbered
         ones for the imaginary parts: LAST X, then T, Z, Y and X, so the base the
         numbered registers start at has moved up by five. */
      unsigned first = (unsigned)(ram(&l, 0x15) >> 48) - 5;
      static const char *const imaginary[] = {"Im Last X", "Im T", "Im Z", "Im Y", "Im X"};
      static const int order[] = {1, 2, 3, 4, 0}; /* T, Z, Y, X, then LAST X, as above */
      for (int k = 0; k < 5; k++)
        number_at(&l, imaginary[order[k]], first + (unsigned)order[k]);
    }
    if (hp41) {
      char bytes[NP_MEM_ALPHA_CAPACITY + 1], alpha[4 * NP_MEM_ALPHA_CAPACITY + 1] = "";
      if (np_mem_alpha_read(app, bytes) == NP_MEM_OK) {
        char *out = alpha;
        for (const unsigned char *p = (const unsigned char *)bytes; *p; p++) {
          const char *glyph = np_hp41_alpha_glyph(*p);
          size_t length = strlen(glyph);
          memcpy(out, glyph, length);
          out += length;
        }
        *out = 0;
      }
      row(&l, "Alpha", alpha);
      coconut(&l);
    } else
      voyager(&l);
  } else {
    const bool classic = calcdef_get_arch(sim_get_calcdef(app->sim)) == ARCH_CLASSIC;
    const char *const regs[] = {classic ? "d" : "y", classic ? "e" : "z", classic ? "f" : "t"};
    const legacy_map *map = NULL;
    for (size_t i = 0; i < sizeof legacy / sizeof legacy[0]; i++) {
      if (model(&l, legacy[i].model)) {
        map = &legacy[i];
        break;
      }
    }
    for (int i = 2; i >= 0; i--)
      number_cpu(&l, names[i], regs[i]);
    legacy_x(&l, map, screen);
    if (np_lp_hp55_without_ram(app->sim))
      map = NULL;
    if (!map || map->last == NO_LAST)
      row(&l, "Last X", "Unavailable on this model");
    else if (map->last == LAST_M2)
      number_cpu(&l, "Last X", "m2");
    else
      number_at(&l, "Last X", map->last);
    const char *angle = angle_mode(&l);
    if (angle)
      row(&l, "Angle", angle);
    if (map)
      legacy_registers(&l, map);
  }
  if (np_lp_present(app->sim) && lp_type >= 0)
    panamatik_shared(&l);
  return finish(&l, capture);
}

char *np_user_registers(np_app *app) { return report(app, false, NULL); }

char *np_register_fields(np_app *app) { return report(app, true, NULL); }


/* ---- Writing ----------------------------------------- */

/* An unsigned 128-bit value as two 64-bit halves: the HP-16C's words (up to
   64 bits, 128 for the 16C+) on every target, i686 and 32-bit ARM included,
   which have no unsigned __int128. */
typedef struct {
  uint64_t low, high;
} wide;

static wide wide_ones(unsigned bits) { /* the low `bits` bits set, 0..128 */
  wide v = {0, 0};
  if (bits >= 128)
    v.low = v.high = UINT64_MAX;
  else if (bits >= 64)
    v.low = UINT64_MAX, v.high = bits == 64 ? 0 : (UINT64_C(1) << (bits - 64)) - 1;
  else
    v.low = bits ? (UINT64_C(1) << bits) - 1 : 0;
  return v;
}
static wide wide_bit(unsigned bit) { /* 2^bit, bit < 128 */
  wide v = {0, 0};
  if (bit >= 64)
    v.high = UINT64_C(1) << (bit - 64);
  else
    v.low = UINT64_C(1) << bit;
  return v;
}
static bool wide_above(wide a, wide b) { return a.high != b.high ? a.high > b.high : a.low > b.low; }
static wide wide_and(wide a, wide b) { return (wide){a.low & b.low, a.high & b.high}; }
static wide wide_not(wide a) { return (wide){~a.low, ~a.high}; }
static wide wide_add_small(wide a, uint64_t d) { /* modulo 2^128 */
  wide v = {a.low + d, a.high};
  v.high += v.low < d;
  return v;
}
static wide wide_minus_one(wide a) { return (wide){a.low - 1, a.high - (a.low == 0)}; }
/* a * m + d for m, d < 2^31; false if the result needs more than 128 bits. */
static bool wide_mul_add(wide *a, uint32_t m, uint32_t d) {
  uint64_t limb[4] = {a->low & 0xffffffff, a->low >> 32, a->high & 0xffffffff, a->high >> 32};
  uint64_t carry = d;
  for (int i = 0; i < 4; i++) {
    uint64_t t = limb[i] * m + carry; /* < 2^32 * 2^31 + 2^32: fits */
    limb[i] = t & 0xffffffff;
    carry = t >> 32;
  }
  a->low = limb[1] << 32 | limb[0];
  a->high = limb[3] << 32 | limb[2];
  return carry == 0;
}
/* The 64 bits of a starting at bit `shift` (bits past 127 are 0). */
static uint64_t wide_bits_from(wide a, unsigned shift) {
  if (shift >= 128)
    return 0;
  if (shift >= 64)
    return a.high >> (shift - 64);
  return shift ? a.low >> shift | a.high << (64 - shift) : a.low;
}

static bool fail(char *message, size_t size, const char *text) {
  if (message && size)
    snprintf(message, size, "%s", text);
  return false;
}
static const char *skip_spaces(const char *p) {
  while (*p == ' ' || *p == '\t')
    p++;
  return p;
}

bool np_register_parse_real(const char *text, bool comma, uint64_t *word, char *message,
                            size_t size) {
  if (!text || !word)
    return fail(message, size, "Enter a number.");
  const char *p = skip_spaces(text);
  bool negative = false;
  if (*p == '-' || *p == '+')
    negative = *p++ == '-';
  const char radix = comma ? ',' : '.', group = comma ? '.' : ',';
  char digits[64];
  int count = 0, point = -1, run = -1, first_group = -1;
  bool more = false; /* digits beyond what is kept: never significant */
  for (;; p++) {
    if (*p >= '0' && *p <= '9') {
      if (count < (int)sizeof digits)
        digits[count++] = (char)(*p - '0');
      else if (point >= 0)
        more = true;
      else
        return fail(message, size, "The number is too large.");
      if (run >= 0)
        run++;
    } else if (*p == radix && point < 0) {
      if (run >= 0 && run != 3)
        return fail(message, size, "Digit groups must have three digits.");
      point = count;
    } else if (*p == group && point < 0 && count > 0) {
      if (run >= 0 && run != 3)
        return fail(message, size, "Digit groups must have three digits.");
      if (run < 0)
        first_group = count;
      if (first_group > 3)
        return fail(message, size, "Digit groups must have three digits.");
      run = 0;
    } else
      break;
  }
  (void)more;
  if (run >= 0 && run != 3 && point < 0)
    return fail(message, size, "Digit groups must have three digits.");
  if (!count)
    return fail(message, size, "Enter a number, such as 12.5, -3E-7 or 6.02E23.");
  if (point < 0)
    point = count;
  /* Exponent: E or e, or the display's form after spaces. */
  int exponent = 0;
  const char *q = skip_spaces(p);
  bool marked = *q == 'e' || *q == 'E';
  if (marked)
    q = skip_spaces(q + 1);
  if (marked || (q != p && (*q == '-' || *q == '+' || (*q >= '0' && *q <= '9')))) {
    bool minus = false;
    if (*q == '-' || *q == '+')
      minus = *q++ == '-';
    int n = 0;
    while (*q >= '0' && *q <= '9' && n < 4) {
      exponent = 10 * exponent + (*q++ - '0');
      n++;
    }
    if (!n)
      return fail(message, size, "The exponent needs digits after E.");
    if (minus)
      exponent = -exponent;
    p = q;
  }
  p = skip_spaces(p);
  if (*p)
    return fail(message, size, "This is not a number the calculator can hold.");
  int lead = 0;
  while (lead < count && !digits[lead])
    lead++;
  if (lead == count) {
    *word = 0;
    return true;
  }
  /* d.ddddddddd x 10^e, rounded half up to ten digits. */
  unsigned char mantissa[11] = {0};
  for (int i = 0; i < 11 && lead + i < count; i++)
    mantissa[i] = (unsigned char)digits[lead + i];
  exponent += point - lead - 1;
  if (mantissa[10] >= 5) {
    int i = 9;
    while (i >= 0 && ++mantissa[i] == 10)
      mantissa[i--] = 0;
    if (i < 0) {
      mantissa[0] = 1;
      exponent++;
    }
  }
  if (exponent > 99 || exponent < -99)
    return fail(message, size,
                "Out of range: the calculator holds numbers from 1E-99 to 9.999999999E99.");
  uint64_t w = negative ? UINT64_C(9) << 52 : 0;
  for (int i = 0; i < 10; i++)
    w |= (uint64_t)mantissa[i] << (4 * (12 - i));
  unsigned field = exponent < 0 ? (unsigned)(1000 + exponent) : (unsigned)exponent;
  w |= (uint64_t)(field / 100) << 8 | (uint64_t)(field / 10 % 10) << 4 | field % 10;
  *word = w;
  return true;
}

bool np_register_parse_integer(const np_y_state *st, const char *text, np_y_register *value,
                               char *message, size_t size) {
  static const char *const names[] = {"HEX", "DEC", "OCT", "BIN"};
  static const char letters[] = "hdob";
  static const unsigned radices[] = {16, 10, 8, 2};
  if (!st || !text || !value || !st->integer || st->word_size < 1 || st->word_size > 128 ||
      st->base < NP_Y_HEX || st->base > NP_Y_BIN)
    return fail(message, size, "The calculator is not in an integer mode.");
  char buffer[192], *p = buffer;
  snprintf(buffer, sizeof buffer, "%s", text);
  size_t n = strlen(buffer);
  while (n && (buffer[n - 1] == ' ' || buffer[n - 1] == '\t'))
    buffer[--n] = 0;
  while (*p == ' ' || *p == '\t')
    p++, n--;
  if (n >= 3 && buffer[strlen(buffer) - 2] == ' ') {
    char c = buffer[strlen(buffer) - 1] | 0x20;
    const char *at = strchr(letters, c);
    if (at) {
      if (at - letters != st->base) {
        char why[96];
        snprintf(why, sizeof why, "The calculator is in %s mode, not %s.", names[st->base],
                 names[at - letters]);
        return fail(message, size, why);
      }
      buffer[strlen(buffer) - 2] = 0;
    }
  }
  bool negative = false;
  if (*p == '-' || *p == '+') {
    negative = *p++ == '-';
    if (negative && (st->base != NP_Y_DEC || st->complement == NP_Y_UNSIGNED))
      return fail(message, size,
                  st->base != NP_Y_DEC
                      ? "Enter a negative number in DEC mode, or its bit pattern here."
                      : "The calculator is in unsigned mode: negative numbers are not allowed.");
  }
  unsigned w = (unsigned)st->word_size, radix = radices[st->base];
  wide limit = wide_ones(w);
  wide magnitude = {0, 0};
  int digits = 0;
  bool is_signed = st->base == NP_Y_DEC && st->complement != NP_Y_UNSIGNED;
  for (; *p; p++) {
    if (*p == ' ')
      continue;
    int c = *p | 0x20, d = c >= '0' && c <= '9' ? c - '0' : c >= 'a' && c <= 'f' ? c - 'a' + 10 : 99;
    if (d >= (int)radix) {
      char why[96];
      snprintf(why, sizeof why, "'%c' is not a %s digit.", *p, names[st->base]);
      return fail(message, size, why);
    }
    /* magnitude * radix + d > limit, without overflowing 128 bits */
    if (!wide_mul_add(&magnitude, radix, (uint32_t)d) || wide_above(magnitude, limit))
      goto range;
    digits++;
  }
  if (!digits)
    return fail(message, size, "Enter a number.");
  if (is_signed) {
    wide half = wide_bit(w - 1);
    wide most = negative && st->complement == NP_Y_TWOS ? half : wide_minus_one(half);
    if (wide_above(magnitude, most))
      goto range;
  }
  wide bits = magnitude;
  if (negative)
    bits = wide_and(st->complement == NP_Y_TWOS ? wide_add_small(wide_not(magnitude), 1)
                                                : wide_not(magnitude),
                    limit);
  value->low = bits.low;
  value->high = bits.high;
  return true;
range: {
  char why[128];
  snprintf(why, sizeof why, "Too large for the %u-bit word size%s.", w,
           is_signed ? " in this complement mode" : "");
  return fail(message, size, why);
}
}

static bool place_read(np_app *app, const np_register_segment *s, uint64_t *v) {
  if (s->ram)
    return sim_read_ram(app->sim, s->address, v);
  chip_t *chip = sim_get_next_chip(app->sim, NULL);
  int r = sim_find_register(app->sim, chip, (char *)s->cpu);
  return r >= 0 && sim_read_register(app->sim, chip, r, 0, v);
}
static bool place_write(np_app *app, const np_register_segment *s, uint64_t v) {
  if (s->ram)
    return sim_write_ram(app->sim, s->address, &v);
  chip_t *chip = sim_get_next_chip(app->sim, NULL);
  int r = sim_find_register(app->sim, chip, (char *)s->cpu);
  return r >= 0 && sim_write_register(app->sim, chip, r, 0, &v);
}

/* The places of the current listing; *count records. Owned. */
np_register_place *np_register_places(np_app *app, size_t *count) {
  listing l = {0};
  free(report(app, true, &l));
  *count = l.place_count;
  return l.places;
}

static bool cpu_awake(np_app *app) {
  chip_t *chip = sim_get_next_chip(app->sim, NULL);
  int r = sim_find_register(app->sim, chip, "awake");
  uint64_t v = 0;
  return r >= 0 && sim_read_register(app->sim, chip, r, 0, &v) && v;
}
/* The calculator's key with this primary legend, or -1. */
static int legend_key(np_app *app, const char *legend) {
  const np_keymap_layout *layout = np_keymap_find(app->kml->model);
  for (unsigned i = 0; layout && i < layout->count; i++)
    if (!strcmp(layout->keys[i].legend, legend))
      return layout->keys[i].code;
  return -1;
}
/* Press and release a key, then let the ROM run until it sleeps again. */
static void press(np_app *app, int code) {
  sim_key(app->sim, code, true);
  sim_advance(app->sim, 2000);
  sim_key(app->sim, code, false);
  for (int i = 0; i < 400; i++) {
    sim_advance(app->sim, 100);
    if (!cpu_awake(app))
      break;
  }
}
static uint64_t ram_word(np_app *app, unsigned address) {
  uint64_t v = 0;
  sim_read_ram(app->sim, address, &v);
  return v;
}
static bool hp41_flag(np_app *app, int flag) { return (ram_word(app, 14) >> (55 - flag)) & 1; }

/* The ROM draws X only when it handles a key. An idle Voyager is switched
   off and on again: it shows the new X, as after any power-on (this also
   clears the 15C's flag 9, as pressing ON does). The HP-41 instead leaves
   and re-enters ALPHA mode: switching it off and on would clear flags
   11-25, set flag 26 and leave ALPHA mode (HP-41C Owner's Handbook,
   pp. 210-211), while ALPHA ALPHA keeps every flag and the stack lift and
   redraws the display and annunciators. It is skipped during digit entry
   (flag 45), a partial key sequence (46) and PRGM mode (52), where it
   would end the entry or change the program. */
void np_register_redisplay(np_app *app) {
  int platform = calcdef_get_platform(sim_get_calcdef(app->sim));
  if ((platform != PLATFORM_COCONUT && platform != PLATFORM_VOYAGER) || cpu_awake(app) ||
      !sim_running(app->sim))
    return;
  if (platform == PLATFORM_COCONUT) {
    int alpha = legend_key(app, "ALPHA");
    if (alpha < 0 || hp41_flag(app, 45) || hp41_flag(app, 46) || hp41_flag(app, 52))
      return;
    press(app, alpha);
    press(app, alpha);
    return;
  }
  int on = legend_key(app, "ON");
  if (on < 0)
    return;
  press(app, on);
  press(app, on);
}

/* A Voyager flag whose SF/CF does more than change the
   bit is changed by keying g SF n or g CF n, exactly as from the keyboard.
   SF and CF enable the stack lift (HP-15C Owner's Handbook, p. 211); the
   lift state (status bit 9) is put back, so the stack behaves as before.
   The calculator must be idle and showing X: keys pressed during digit
   entry, in PRGM mode or over a message would mean something else. */
static bool voyager_flag_keys(np_app *app, int flag, bool set, char *message, size_t size) {
  size_t count = 0;
  np_register_place *all = np_register_places(app, &count);
  bool showing_x = false;
  for (size_t i = 0; i < count; i++)
    if (all[i].kind == 'S' && !strcmp(all[i].label, "X") && all[i].segments)
      showing_x = true;
  free(all);
  bool blinking = !strcmp(app->kml->model, "15c") && ((ram_word(app, 0x1a) >> 17) & 1);
  bool dark = !*skip_spaces(np_display_text(app)); /* off: X is listed, but the keys do nothing */
  if (cpu_awake(app) || !sim_running(app->sim) || ((!showing_x || dark) && !blinking))
    return fail(message, size,
                "The calculator must be on, idle and showing X: finish entering the number, "
                "leave program mode or clear the message first.");
  char digit[2] = {(char)('0' + flag), 0};
  int g = legend_key(app, "g"), op = legend_key(app, set ? "4" : "5"), n = legend_key(app, digit);
  int s = sim_find_register(app->sim, sim_get_next_chip(app->sim, NULL), "s");
  if (g < 0 || op < 0 || n < 0 || s < 0)
    return fail(message, size, "This calculator's SF and CF keys were not found.");
  chip_t *chip = sim_get_next_chip(app->sim, NULL);
  uint64_t status = 0;
  sim_read_register(app->sim, chip, s, 0, &status);
  press(app, g);
  press(app, op);
  press(app, n);
  uint64_t after = 0;
  sim_read_register(app->sim, chip, s, 0, &after);
  after = (after & ~(UINT64_C(1) << 9)) | (status & (UINT64_C(1) << 9));
  sim_write_register(app->sim, chip, s, 0, &after);
  return true;
}

/* An LED calculator that is off: what is set now is gone when it is switched on, but for the RAM of the models
   with Continuous Memory. The HP-19C and 29C keep the first 16 registers; the 34C and 38C start with X in Last X. */
static bool lost_when_off(np_app *app, const np_register_place *p) {
  static const struct {
    const char *model;
    unsigned end, not;
  } kept[] = {{"25c", 256, 256}, {"33c", 256, 256}, {"34c", 256, 0x20}, {"38c", 256, 0x0a}, {"19c", 16, 256}, {"29c", 16, 256}};
  if (!np_power_is_off(app->sim))
    return false;
  for (size_t i = 0; i < sizeof kept / sizeof *kept; i++)
    if (!strcmp(np_active_model(app), kept[i].model)) {
      for (int k = 0; k < p->segments; k++)
        if (!p->segment[k].ram || p->segment[k].address >= kept[i].end || p->segment[k].address == kept[i].not)
          return true;
      return false;
    }
  return true;
}
char *np_register_writable(np_app *app) {
  size_t count = 0;
  np_register_place *p = np_register_places(app, &count);
  char *mask = malloc(count + 1);
  if (mask) {
    for (size_t i = 0; i < count; i++)
      mask[i] = p[i].segments && !np_lp_present(app->sim) && !lost_when_off(app, &p[i]) ? '1' : '0';
    mask[count] = 0;
  }
  free(p);
  return mask;
}

static bool alpha_word(const char *text, uint64_t *word, char *message, size_t size) {
  const char *p = skip_spaces(text) + 1; /* after the opening quote */
  size_t n = strlen(p);
  while (n && (p[n - 1] == ' ' || p[n - 1] == '\t'))
    n--;
  if (n && p[n - 1] == '"')
    n--;
  if (n > 6)
    return fail(message, size, "An HP-41 register holds at most six ALPHA characters.");
  uint64_t w = UINT64_C(0x10) << 48;
  for (size_t i = 0; i < n; i++) {
    unsigned char c = (unsigned char)p[i];
    if (c < 32 || c > 126)
      return fail(message, size, "Use printable ASCII characters in ALPHA text.");
    w |= (uint64_t)c << (8 * (n - 1 - i));
  }
  *word = w;
  return true;
}

bool np_register_set(np_app *app, char kind, const char *label, const char *text,
                     char *message, size_t size) {
  if (message && size)
    *message = 0;
  if (!app || !app->sim || !label || !text)
    return fail(message, size, "Open a calculator first.");
  size_t count = 0;
  np_register_place *all = np_register_places(app, &count), *p = NULL;
  for (size_t i = 0; i < count && !p; i++)
    if (all[i].kind == kind && !strcmp(all[i].label, label))
      p = &all[i];
  bool ok = false;
  wide bits = {0, 0};
  /* The box holds the value as displayed, which may be rounded: Set
     without a change keeps every digit (and an LU matrix's pivot marks). */
  if (p && (kind == 'E' || ((kind == 'S' || kind == 'R') && p->segments && !np_lp_present(app->sim)))) {
    char *now = np_register_fields(app), line[600];
    snprintf(line, sizeof line, "\n%c\t%s\t%s\n", kind, label, text);
    ok = now && strlen(text) < 500 && strstr(now, line);
    free(now);
    if (ok) {
      free(all);
      return true;
    }
  }
  if (!p) {
    fail(message, size, "The calculator no longer shows this value. Look again and retry.");
  } else if (!p->segments || np_lp_present(app->sim)) {
    char why[96];
    snprintf(why, sizeof why, "%s can't be changed here.", p->label);
    fail(message, size, why);
  } else if (lost_when_off(app, p)) {
    fail(message, size, "The calculator must be on: when it is switched on, it no longer has what is set now.");
  } else if (p->flag) {
    const char *t = skip_spaces(text);
    ok = (*t == '0' || *t == '1') && !*skip_spaces(t + 1);
    if (!ok)
      fail(message, size, "A flag is 1 (set) or 0 (clear).");
    bits.low = *t == '1';
    np_flag_info info;
    int flag = np_flag_number(p->label);
    if (ok && np_flag_describe(app, flag, &info) && info.keys) {
      ok = voyager_flag_keys(app, flag, *t == '1', message, size);
      if (ok) {
        /* The ROM may refuse, as with Error 10 when SF 8 finds no room. */
        uint64_t word = 0;
        ok = place_read(app, &p->segment[0], &word);
        if (ok && (((word >> p->segment[0].field_bit) & 1) != (uint64_t)(*t == '1'))) {
          char why[160];
          snprintf(why, sizeof why, "The calculator did not %s flag %d: it shows \"%s\".",
                   *t == '1' ? "set" : "clear", flag, skip_spaces(np_display_text(app)));
          ok = fail(message, size, why);
        }
      }
      free(all);
      return ok;
    }
  } else if (p->integer) {
    np_y_register v;
    ok = np_register_parse_integer(&p->display, text, &v, message, size);
    bits = (wide){v.low, v.high};
  } else {
    uint64_t w = 0;
    bool hp41 = calcdef_get_platform(sim_get_calcdef(app->sim)) == PLATFORM_COCONUT;
    if (hp41 && *skip_spaces(text) == '"')
      ok = alpha_word(text, &w, message, size);
    else
      ok = np_register_parse_real(text, p->display.comma, &w, message, size);
    bits.low = w;
  }
  /* Read every word first: a failed read writes nothing. */
  uint64_t words[NP_REGISTER_SEGMENTS];
  for (int i = 0; ok && p && i < p->segments; i++)
    if (!place_read(app, &p->segment[i], &words[i]))
      ok = fail(message, size, "The calculator's memory could not be read.");
  for (int i = 0; ok && i < p->segments; i++) {
    const np_register_segment *s = &p->segment[i];
    uint64_t mask = (s->bits >= 64 ? UINT64_MAX : ((UINT64_C(1) << s->bits) - 1)) << s->field_bit;
    uint64_t field = wide_bits_from(bits, s->value_bit) << s->field_bit;
    /* Several segments may share a word (the 16C's stack bytes). */
    for (int j = 0; j < i; j++)
      if (p->segment[j].ram == s->ram && p->segment[j].address == s->address &&
          (s->ram || !strcmp(p->segment[j].cpu, s->cpu)))
        place_read(app, s, &words[i]);
    words[i] = (words[i] & ~mask) | (field & mask);
    if (!place_write(app, s, words[i]))
      ok = fail(message, size, "The calculator's memory could not be written.");
  }
  int platform = calcdef_get_platform(sim_get_calcdef(app->sim));
  if (ok && p->kind == 'S' && !strcmp(p->label, "X") && platform != PLATFORM_COCONUT && platform != PLATFORM_VOYAGER) {
    app->set_x.valid = true;
    app->set_x.word = bits.low;
    snprintf(app->set_x.screen, sizeof app->set_x.screen, "%s", np_display_text(app));
  }
  /* Set X, and flags the HP-41 shows (annunciators, USER mode, number
     format), redraw the display as the calculator's own SF/CF would. */
  if (ok && ((p->kind == 'S' && !strcmp(p->label, "X")) ||
             (p->flag && calcdef_get_platform(sim_get_calcdef(app->sim)) == PLATFORM_COCONUT)))
    np_register_redisplay(app);
  free(all);
  return ok;
}

char *np_register_clipboard(np_app *app) {
  char *fields = np_register_fields(app);
  if (!fields)
    return NULL;
  size_t capacity = strlen(fields) * 2 + 256, used = 0;
  char *out = malloc(capacity);
  if (!out) {
    free(fields);
    return NULL;
  }
  const char *title = app->kml && app->kml->title ? app->kml->title : app->kml->model;
  used += snprintf(out + used, capacity - used, "%s: Stack and Registers\r\n", title);
  char section = 0, set[256] = "";
  int flags = 0;
  for (char *line = fields, *end; *line; line = end + 1) {
    end = strchr(line, '\n');
    if (!end)
      break;
    *end = 0;
    char *label = line + 2, *value = strchr(label, '\t');
    if (value)
      *value++ = 0;
    else
      value = "";
    if (*line == 'M') { /* a matrix: its own heading, then its elements */
      if (section == 'F')
        used += snprintf(out + used, capacity - used, "  Set: %s\r\n", flags ? set : "none");
      section = 'E';
      used += snprintf(out + used, capacity - used, "\r\n%s\r\n", value);
    } else if (*line != section && *line != 'N') {
      if (section == 'F')
        used += snprintf(out + used, capacity - used, "  Set: %s\r\n", flags ? set : "none");
      section = *line;
      used += snprintf(out + used, capacity - used, "\r\n%s\r\n",
                       section == 'S' ? "Stack" : section == 'F' ? "Flags" : "Registers");
    }
    if (*line == 'F') {
      if (*value == '1') {
        size_t at = strlen(set);
        snprintf(set + at, sizeof set - at, "%s%s", flags++ ? " " : "", label);
      }
    } else if (*line == 'M') {
      /* printed above */
    } else if (*line == 'N')
      used += snprintf(out + used, capacity - used, "  %s\r\n", value);
    else {
      /* Pad by characters, not bytes: labels such as Σx are UTF-8. */
      int width = 0;
      for (const char *c = label; *c; c++)
        width += (*c & 0xc0) != 0x80;
      used += snprintf(out + used, capacity - used, "  %s%*s %s\r\n", label,
                       width < 12 ? 12 - width : 0, "", value);
    }
    if (used + 300 > capacity) {
      capacity *= 2;
      char *grown = realloc(out, capacity);
      if (!grown) {
        free(out);
        free(fields);
        return NULL;
      }
      out = grown;
    }
  }
  if (section == 'F')
    used += snprintf(out + used, capacity - used, "  Set: %s\r\n", flags ? set : "none");
  free(fields);
  return out;
}
