/* SPDX-License-Identifier: GPL-2.0-or-later */
/* The Y register of the open Voyager as its own display would show it (the "DM
 * Style"; doc/native/dm-style.md).  See stack_y.h.
 *
 * Where each model keeps what (found by running its ROM; tests/stack_y.c):
 *
 *   model   Y (RAM)   display format             radix comma     PRGM
 *   10C     0xfc      CPU G, as the 11C          status bit 1   status bit 0
 *   11C     0x00      G, two digits: 0n FIX n, 1n SCI n, 2n ENG n;
 *   15C     0x00      status bit 8 is set in SCI and ENG;  RAM 7, digit 13, bit 3
 *   12C     0x00      G: 4n FIX n (cn: radix comma)   G digit 1 bit 3
 *   16C     0x00      RAM 7: integer Y's high byte in digits 4 and 3.
 *                     RAM 6: digit 13 the base (0 hex, 2 oct, 4 bin, 8 dec), digit 12
 *                      the complement (0 unsigned, 1 one's, 2 two's), digits 11 and
 *                      10 the word size (four times 15 - digit 11, plus the number of
 *                      1-bits of digit 10), and digit 7 bit 3 the radix.
 *                      Base field c is floating mode, with precision in G as on the 12C.
 * X itself is not in RAM in a form to format: while a number is typed its ROM keeps
 * it in an entry register (RAM 4, or 1 on the 10C), and the LCD shows a copy the ROM
 * has already rounded to the format.  So the rules below are the ROMs' own, checked
 * against their X by tests/stack_y.c. */
#include "stack_y.h"
#include "dm_font.h"
#include "platform.h"
#include <ctype.h>
#include <stdlib.h>
#include <string.h>

/* ---- reading the calculator ------------------------------------------ */

static bool cpu(sim_t *sim, const char *name, uint64_t *value) {
  chip_t *chip = sim_find_chip(sim, "Nut", 0);
  int reg = chip ? sim_find_register(sim, chip, (char *)name) : -1;
  return reg >= 0 && sim_read_register(sim, chip, reg, 0, value);
}

static unsigned nibble(uint64_t r, int n) { return (unsigned)(r >> (4 * n)) & 0xf; }

static void read_fixed_or_scientific(uint64_t g, np_y_state *state) {
  state->places = (int)(g & 0xf);
  if (state->places == 0xa) {
    state->notation = NP_Y_SCI;
    state->places = 6;
  }
}

/* "15C", "15C-CE", "16C-plus": the calculator the firmware runs on. */
static np_y_model model_of(const char *name) {
  static const char *const names[NP_Y_MODELS] = {"10c", "11c", "12c", "15c", "16c"};
  if (!name || strcspn(name, "-") != 3)
    return NP_Y_MODEL_UNKNOWN;
  char prefix[] = {name[0], name[1], (char)tolower((unsigned char)name[2]), '\0'};
  for (int m = 0; m < NP_Y_MODELS; m++) {
    if (!strcmp(prefix, names[m]))
      return (np_y_model)m;
  }
  return NP_Y_MODEL_UNKNOWN;
}

bool np_stack_y_idle(np_app *a) {
  uint64_t awake;
  return a && a->sim && cpu(a->sim, "awake", &awake) && !awake;
}

/* Matrix descriptors have a sign nibble of 1 and a letter nibble of A..E. */
static int matrix_index(np_y_register y) {
  int letter = (int)nibble(y.low, 12) - 10;
  return nibble(y.low, 13) == 1 && letter >= 0 && letter < 5 ? letter : -1;
}

bool np_stack_y_read(sim_t *sim, np_y_state *state, np_y_register *y, int *address) {
  memset(state, 0, sizeof *state);
  state->model = NP_Y_MODEL_UNKNOWN;
  state->base = -1;
  state->complement = -1;
  state->word_size = -1;
  if (!sim || calcdef_get_platform(sim_get_calcdef(sim)) != PLATFORM_VOYAGER)
    return false;
  const char *firmware_model = calcdef_get_model_name(sim_get_calcdef(sim));
  np_y_model model = model_of(firmware_model);
  if (model == NP_Y_MODEL_UNKNOWN)
    return false;
  state->model = model;
  uint64_t g, s, ram6 = 0, ram7 = 0;
  if (!cpu(sim, "g", &g) || !cpu(sim, "s", &s))
    return false;
  if ((model == NP_Y_11C || model == NP_Y_15C || model == NP_Y_16C) &&
      !sim_read_ram(sim, 7, &ram7))
    return false;
  if (model == NP_Y_16C && !sim_read_ram(sim, 6, &ram6))
    return false;
  state->program = (s & 1) != 0;
  state->notation = NP_Y_FIX;
  switch (model) {
    case NP_Y_10C:
    case NP_Y_11C:
    case NP_Y_15C:
      /* G, two digits: 0n FIX n, 1n SCI n, 2n ENG n */
      state->notation = (g >> 4) == 1 ? NP_Y_SCI : (g >> 4) == 2 ? NP_Y_ENG : NP_Y_FIX;
      state->places = (int)(g & 0xf);
      state->comma = model == NP_Y_10C ? (s & 2) != 0 : (nibble(ram7, 13) & 8) != 0;
      break;
    case NP_Y_12C:
      read_fixed_or_scientific(g, state);
      state->comma = (g & 0x80) != 0;
      break;
    case NP_Y_16C: {
      unsigned base = nibble(ram6, 13), complement = nibble(ram6, 12), mask = nibble(ram6, 10);
      static const int bits[16] = {0, 1, 1, 2, 1, 2, 2, 3, 1, 2, 2, 3, 2, 3, 3, 4};
      state->integer = base != 0xc;
      state->leading_zeros = (nibble(ram6, 6) & 8) != 0;
      if (!state->integer)
        read_fixed_or_scientific(g, state);
      state->base = base == 0 ? NP_Y_HEX : base == 2 ? NP_Y_OCT : base == 4 ? NP_Y_BIN : base == 8 ? NP_Y_DEC : -1;
      state->complement = complement <= 2 ? (int)complement : -1;
      state->word_size = 4 * (15 - (int)nibble(ram6, 11)) + bits[mask];
      if (!strcmp(firmware_model, "16C-plus")) {
        uint64_t configured;
        if (!sim_read_ram(sim, 0x10, &configured))
          return false;
        int width = (int)(configured & 0xff);
        if (width > 64 && width <= 128)
          state->word_size = width;
      }
      state->comma = (nibble(ram6, 7) & 8) != 0;
      break;
    }
    case NP_Y_MODEL_UNKNOWN:
    case NP_Y_MODELS:
      return false;
  }
  *address = model == NP_Y_10C ? 0xfc : 0x00;
  *y = (np_y_register){0};
  if (!sim_read_ram(sim, *address, &y->low))
    return false;
  int matrix = model == NP_Y_15C ? matrix_index(*y) : -1;
  if (matrix >= 0) {
    /* Each row/column count occupies a byte. A..C share register 19 hex,
     * D and E occupy the same positions in the next register. */
    uint64_t dimensions;
    if (!sim_read_ram(sim, 0x19 + matrix / 3, &dimensions))
      return false;
    int shift = 40 - 16 * (matrix % 3);
    state->matrix_rows = (dimensions >> (shift + 8)) & 0xff;
    state->matrix_cols = (dimensions >> shift) & 0xff;
  }
  if (state->integer)
    y->low |= ((ram7 >> 12) & UINT64_C(0xff)) << 56;
  if (state->integer && state->word_size > 64) {
    uint64_t upper_bytes;
    if (!sim_read_ram(sim, 0x12, &y->high) || !sim_read_ram(sim, 0x16, &upper_bytes))
      return false;
    y->high |= ((upper_bytes >> 8) & UINT64_C(0xff)) << 56;
  }
  return true;
}

/* ---- formatting -------------------------------------------------------- */

static void put(np_dm_line *line, int cell, unsigned glyph, unsigned mark) {
  if (cell >= 1 && cell <= 10) {
    line->cell[cell].glyph = glyph;
    line->cell[cell].mark = mark;
  }
}

static unsigned digit(int d) { return (unsigned)(NP_DM_0 + d); }
static unsigned radix(const np_y_state *st) { return st->comma ? NP_DM_MARK_COMMA : NP_DM_MARK_PERIOD; }
static unsigned separator(const np_y_state *st) { return st->comma ? NP_DM_MARK_PERIOD : NP_DM_MARK_COMMA; }

/* Round to `keep` significant digits (1..10), half away from zero; a carry out of
 * the first digit moves the point (9.99 -> 10.0).  A carry the exponent cannot take
 * (9.7 E99 to one digit) leaves the number as it is and returns false: the ROMs then
 * show all the digits there are cells for, whatever the format asks for. */
bool np_y_round(np_y_real *x, int keep) {
  if (keep >= 10)
    return true;
  np_y_real before = *x;
  if (x->digit[keep] >= 5) {
    int i = keep - 1;
    for (; i >= 0 && x->digit[i] == 9; i--)
      x->digit[i] = 0;
    if (i >= 0)
      x->digit[i]++;
    else {
      x->digit[0] = 1;
      x->exponent++;
      if (x->exponent > 99) {
        *x = before;
        return false;
      }
    }
  }
  memset(x->digit + keep, 0, 10 - keep);
  return true;
}

static bool is_zero(const np_y_real *x) {
  for (int i = 0; i < 10; i++)
    if (x->digit[i])
      return false;
  return true;
}

/* Without exponent, from cell 1 as the Voyagers show it: the integer digits (d0 is
 * at 10^e, so e + 1 of them when e >= 0; a "0" when |x| < 1), a separator after every
 * third one counting from the point, the radix, then `places` digits, as many as the
 * ten cells hold (the digit at 10^-(i+1) is mantissa digit e + i + 1). */
static void fixed(const np_y_state *st, const np_y_real *x, int places, np_dm_line *line) {
  int e = x->exponent, integers = e >= 0 ? e + 1 : 1, cell = 0;
  if (x->negative && !is_zero(x))
    line->cell[0].glyph = NP_DM_MINUS;
  for (int i = 0; i < integers && cell < 10; i++, cell++) {
    unsigned mark = i == integers - 1 ? radix(st)
                   : (integers - 1 - i) % 3 == 0 ? separator(st) : NP_DM_MARK_NONE;
    put(line, cell + 1, digit(e >= 0 ? x->digit[i] : 0), mark);
  }
  for (int i = 0; i < places && cell < 10; i++, cell++)
    put(line, cell + 1, digit(e + i + 1 >= 0 && e + i + 1 < 10 ? x->digit[e + i + 1] : 0), NP_DM_MARK_NONE);
}

/* d0.d1... (one digit, then `places`) from cell 1, as many as the seven cells before
 * the exponent hold (the rest are dropped, not rounded); the exponent at the right:
 * its sign in cell 8 when negative, two digits in cells 9 and 10. */
static void with_exponent(const np_y_state *st, const np_y_real *x, int lead, int places,
                          np_dm_line *line, int exponent) {
  int cell = 0;
  if (x->negative && !is_zero(x))
    line->cell[0].glyph = NP_DM_MINUS;
  for (int i = 0; i < lead + places && cell < 7; i++)
    put(line, cell + 1, digit(x->digit[i]), i == lead - 1 ? radix(st) : NP_DM_MARK_NONE), cell++;
  if (exponent < 0) {
    line->cell[8].glyph = NP_DM_MINUS;
    exponent = -exponent;
  }
  line->cell[9].glyph = digit(exponent / 10 % 10);
  line->cell[10].glyph = digit(exponent % 10);
}

static void fixed_with_extra_places(const np_y_state *st, const np_y_real *x, np_dm_line *line) {
  np_y_real rounded = *x;
  if (is_zero(x)) {
    memset(&rounded, 0, sizeof rounded);
  } else if (x->exponent >= -10 && x->exponent < -st->places && x->digit[0] >= 5) {
    /* Try rounding to the preceding decimal position before extending FIX. */
    memset(rounded.digit, 0, sizeof rounded.digit);
    rounded.digit[0] = 1;
    rounded.exponent++;
  } else if (x->exponent < -9 || x->exponent > 9) {
    with_exponent(st, x, 1, 6, line, x->exponent);
    return;
  } else {
    int keep = x->exponent + st->places + 1;
    np_y_round(&rounded, keep > 1 ? keep : 1);
  }
  int places = rounded.exponent < -st->places ? -rounded.exponent : st->places;
  fixed(st, &rounded, places, line);
}

void np_y_real_from_register(np_y_register reg, np_y_real *x) {
  uint64_t y = reg.low;
  x->negative = nibble(y, 13) == 9;
  for (int i = 0; i < 10; i++)
    x->digit[i] = (unsigned char)nibble(y, 12 - i);
  /* three digits, negative as their 10's complement (999 is -1) */
  int field = (int)(100 * nibble(y, 2) + 10 * nibble(y, 1) + nibble(y, 0));
  x->exponent = field >= 900 ? field - 1000 : field;
}

bool np_y_integer(const np_y_state *st, np_y_register y, np_y_register *value, bool *negative) {
  int w = st->word_size;
  if (!st->integer || w < 1 || w > 128)
    return false;
  uint64_t low_mask = UINT64_MAX >> (w < 64 ? 64 - w : 0);
  uint64_t high_mask = w > 64 ? UINT64_MAX >> (128 - w) : 0;
  y.low &= low_mask;
  y.high &= high_mask;
  bool sign = w > 64 ? (y.high >> (w - 65)) & 1 : (y.low >> (w - 1)) & 1;
  *negative = sign && st->base == NP_Y_DEC && st->complement != NP_Y_UNSIGNED;
  if (*negative) {
    y.low = ~y.low;
    y.high = ~y.high;
    if (st->complement == NP_Y_TWOS) {
      y.low++;
      if (!y.low)
        y.high++;
    }
    y.low &= low_mask;
    y.high &= high_mask;
  }
  *value = y;
  return true;
}

void np_y_format_real(const np_y_state *st, const np_y_real *in, np_dm_line *line) {
  np_y_real x = *in;
  int n = st->places, places;
  bool extra_places = st->model == NP_Y_12C || st->model == NP_Y_16C;
  switch (st->notation) {
    case NP_Y_FIX: {
      if (extra_places) {
        fixed_with_extra_places(st, &x, line);
        break;
      }
      /* n digits after the point: the first digit being at 10^e, that is e + n + 1
       * significant digits, rounded (half rounds away from zero).  A number whose
       * integer part needs more than the ten cells is shown as in SCI. */
      int k = x.exponent + n + 1;
      if (k == 0 && x.digit[0] >= 5) {
        /* The first omitted digit rounds up to one unit of the last FIX place. */
        memset(x.digit, 0, sizeof x.digit);
        x.digit[0] = 1;
        x.exponent++;
        k = 1;
      }
      /* The 11C, 15C and 10C also leave fixed notation for a number that would show
       * as zero although it is not (its first digit falls beyond the last place), with
       * n digits as in SCI. */
      bool sci = x.exponent >= 10 || (!is_zero(&x) && k <= 0);
      if (sci) {
        places = np_y_round(&x, n + 1) ? n : 6;
        with_exponent(st, &x, 1, places, line, x.exponent);
        break;
      }
      if (is_zero(&x))
        memset(&x, 0, sizeof x);
      else
        np_y_round(&x, k);
      fixed(st, &x, n, line);
      break;
    }
    case NP_Y_SCI:
      places = extra_places || np_y_round(&x, n + 1) ? n : 6;
      with_exponent(st, &x, 1, places, line, x.exponent);
      break;
    case NP_Y_ENG: {
      /* n + 1 significant digits; the point after one, two or three of them, so that
       * the exponent is a multiple of 3 (182.2 E-93: "200.", "180.", "182.", "182.2"). */
      int places = np_y_round(&x, n + 1) ? n : 6;
      int r = ((x.exponent % 3) + 3) % 3, lead = r + 1;
      if (places + 1 < lead) {      /* fewer digits than integer digits: zeros fill them */
        np_y_real filled = x;
        for (int i = places + 1; i < lead; i++)
          filled.digit[i] = 0;
        with_exponent(st, &filled, lead, 0, line, x.exponent - r);
      } else
        with_exponent(st, &x, lead, places + 1 - lead, line, x.exponent - r);
      break;
    }
  }
}

/* The digits of a value in a base, least significant first. */
static int digits_of(np_y_register value, unsigned base, char out[128]) {
  uint32_t words[] = {value.high >> 32, value.high, value.low >> 32, value.low};
  int n = 0;
  bool more;
  do {
    uint64_t remainder = 0;
    more = false;
    for (size_t i = 0; i < sizeof words / sizeof words[0]; i++) {
      uint64_t dividend = (remainder << 32) | words[i];
      words[i] = (uint32_t)(dividend / base);
      remainder = dividend % base;
      more |= words[i] != 0;
    }
    out[n++] = (char)(remainder < 10 ? '0' + remainder : 'A' + remainder - 10);
  } while (more);
  return n;
}

/* Plain text for a user register, or one LCD window of the same word.
 * Window zero is the low eight digits. Dots on the digit and base positions
 * indicate more digits to the left and an earlier window respectively. */
void np_y_integer_text(const np_y_state *st, np_y_register word, int window, char out[160]) {
  static const unsigned bases[] = {16,10,8,2};
  static const char markers[] = "hdob";
  np_y_register magnitude;
  bool negative;
  if (st->base<0 || st->base>NP_Y_BIN || !np_y_integer(st,word,&magnitude,&negative)) {
    strcpy(out,"Unavailable"); return;
  }
  char digits[128];
  int n=digits_of(magnitude,bases[st->base],digits);
  if (st->leading_zeros && st->base!=NP_Y_DEC) {
    int bits=st->base==NP_Y_HEX?4:st->base==NP_Y_OCT?3:1;
    int minimum=(st->word_size+bits-1)/bits;
    while (n<minimum) digits[n++]='0';
  }
  int start=window<0?0:window*8;
  int end=window<0 || start+8>n?n:start+8;
  char *p=out;
  if (negative) *p++='-';
  if (end<=start) {
    *p++=markers[st->base]; *p++='.'; *p=0; return;
  }
  for (int i=end; i>start; i--) {
    char d=digits[i-1];
    *p++=d=='B'?'b':d=='D'?'d':d;
  }
  *p++=end<n?'.':' ';
  *p++=markers[st->base];
  if (window>0) *p++='.';
  *p=0;
}

/* The letters of a hexadecimal number: plain letters of the font, as the HP-16C's
 * b and d and A too. */
static unsigned letter(char c) {
  switch (c) {
    case 'A': return NP_DM_A;
    case 'B': return NP_DM_B;
    case 'C': return NP_DM_C;
    case 'D': return NP_DM_D;
    case 'E': return NP_DM_E;
    case 'F': return NP_DM_F;
    default: return digit(c - '0');
  }
}

/* The base marker of an integer, as in the bases.png: h, b, o, d. */
static unsigned integer_base_glyph(int base) {
  switch (base) {
    case NP_Y_HEX: return NP_DM_LOWER_H;
    case NP_Y_DEC: return NP_DM_LOWER_D;
    case NP_Y_OCT: return NP_DM_LOWER_O;
    case NP_Y_BIN: return NP_DM_LOWER_B;
    default: return NP_DM_BLANK;
  }
}

static void least_significant_integer_window(const np_y_state *st, np_y_register y, np_dm_line *line) {
  np_y_register value;
  bool negative;
  if (st->base < 0 || st->complement < 0 || !np_y_integer(st, y, &value, &negative))
    return;
  char text[128];
  int n = digits_of(value, st->base == NP_Y_HEX ? 16 : st->base == NP_Y_DEC ? 10 : st->base == NP_Y_OCT ? 8 : 2, text);
  if (st->leading_zeros && st->base != NP_Y_DEC) {
    int bits_per_digit = st->base == NP_Y_HEX ? 4 : st->base == NP_Y_OCT ? 3 : 1;
    int width = (st->word_size + bits_per_digit - 1) / bits_per_digit;
    while (n < width && n < 8)
      text[n++] = '0';
  }
  if (negative)
    line->cell[0].glyph = NP_DM_MINUS;
  /* Use the least-significant eight digits. The Y-line base legend has no window indicator. */
  for (int i = 0; i < n && i < 8; i++) {
    int cell = 8 - i;
    put(line, cell, letter(text[i]), NP_DM_MARK_NONE);
  }
  put(line, 10, integer_base_glyph(st->base), NP_DM_MARK_NONE);
}

void np_y_line(const np_y_state *st, np_y_register y, np_dm_line *line) {
  np_dm_clear_line(line);
  if (st->model == NP_Y_MODEL_UNKNOWN || st->program)
    return;
  if (st->model == NP_Y_16C && st->integer) {
    least_significant_integer_window(st, y, line);
    return;
  }
  int matrix = st->model == NP_Y_15C ? matrix_index(y) : -1;
  if (matrix >= 0) {
    put(line, 1, letter((char)('A' + matrix)), NP_DM_MARK_NONE);
    for (int dim = 0; dim < 2; dim++) {
      unsigned size = dim == 0 ? st->matrix_rows : st->matrix_cols;
      int cell = dim == 0 ? 7 : 10;
      do {
        put(line, cell--, digit(size % 10), NP_DM_MARK_NONE);
        size /= 10;
      } while (size);
    }
    return;
  }
  np_y_real x;
  np_y_real_from_register(y, &x);
  np_y_format_real(st, &x, line);
}

/* ---- the hook ---------------------------------------------------------- */

struct np_stack_y {
  bool read;                    /* a sleeping calculator has been read */
  np_y_state state;
  np_y_register value;
  uint64_t sampled_cycle;
};

np_stack_y *np_stack_y_new(void) { return calloc(1, sizeof(np_stack_y)); }
void np_stack_y_free(np_stack_y *y) { free(y); }
void np_stack_y_reset(np_stack_y *y) {
  if (y)
    memset(y, 0, sizeof *y);
}

bool np_stack_y_needs_refresh(np_app *a) {
  np_stack_y *y = a->stack_y;
  return y && a->sim && (!y->read || y->sampled_cycle != sim_get_cycle_count(a->sim)) &&
         np_stack_y_idle(a);
}

bool np_stack_y_line(np_app *a, np_stack_y *y, np_dm_line *line, np_dm_mode *mode) {
  np_dm_clear_line(line);
  memset(mode, 0, sizeof *mode);
  if (!a || !y || !a->sim)
    return false;
  uint64_t cycle = sim_get_cycle_count(a->sim);
  /* Retain the last idle value during execution. Avoid rereading an idle CPU
   * when the display is painted repeatedly between instructions. */
  if (np_stack_y_needs_refresh(a)) {
    y->sampled_cycle = cycle;
    int address;
    y->read = np_stack_y_read(a->sim, &y->state, &y->value, &address);
  }
  if (!y->read)
    return false;
  np_y_state state = y->state;
  _Static_assert(NP_DM_16C - NP_DM_10C == NP_Y_16C - NP_Y_10C, "the model enumerations agree");
  mode->model = (np_dm_model)(state.model + 1);   /* NP_Y_10C is 1 */
  mode->integer = state.model == NP_Y_16C && state.integer && state.base >= 0;
  mode->program = state.program;
  if (mode->integer && !mode->program) {
    /* The ROM can publish X in a new base while it is still awake, for
     * both a base selection and SHOW. The sampled integer is independent
     * of its radix. Format it in the same base as X for this frame. */
    unsigned marker = np_dm_base_marker(a->display[10]);
    for (int base = NP_Y_HEX; base <= NP_Y_BIN; base++)
      if (integer_base_glyph(base) == marker) {
        state.base = base;
        break;
      }
  }
  mode->base = mode->integer ? integer_base_glyph(state.base) : NP_DM_BLANK;
  np_y_line(&state, y->value, line);
  return true;
}
