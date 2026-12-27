/* SPDX-License-Identifier: GPL-2.0-or-later */
/* The "DM Style" Voyager display: based on Eric Rechlin's 84x16 reference
 * (doc/native/dm-style.md). */
#include "dm_display.h"
#include "dm_font.h"
#include "dm_steps.h"
#include "dm_errors.h"
#include "lite_features.h"
#include <stdio.h>
#include <string.h>

/* A cell's first column: the sign cell, then each digit cell and its slot. */
static int cell_x(int k) { return k == 0 ? 0 : 6 + 8 * (k - 1); }

/* The Voyager LCD: segments a-g, the radix dot h, the comma tail i, the annunciator. */
#define SEGMENTS 0x7fu
#define DOT 0x80u
#define TAIL 0x100u
#define ANN (1u << 17)

/* Digits and the HP-16C's hexadecimal letters: plain letters of the font
 * ("draw the d as D, the b as B, and the funny-A-like-character as A"). */
static const struct { unsigned seg, glyph; } number_glyphs[] = {
    {0x3f, NP_DM_0}, {0x06, NP_DM_1}, {0x5b, NP_DM_2}, {0x4f, NP_DM_3}, {0x66, NP_DM_4},
    {0x6d, NP_DM_5}, {0x7d, NP_DM_6}, {0x07, NP_DM_7}, {0x7f, NP_DM_8}, {0x6f, NP_DM_9},
    {0x77, NP_DM_A}, {0x7c, NP_DM_B}, {0x39, NP_DM_C}, {0x5e, NP_DM_D},
    {0x79, NP_DM_E}, {0x71, NP_DM_F}};

/* The letters of the Voyagers' messages: "running", "Pr Error", "Error n". */
static const struct { unsigned seg, glyph; } letter_glyphs[] = {
    {0x73, NP_DM_P}, {0x79, NP_DM_E}, {0x5c, NP_DM_LOWER_O}, {0x50, NP_DM_LOWER_R},
    {0x62, NP_DM_LOWER_U}, {0x54, NP_DM_LOWER_N}, {0x74, NP_DM_LOWER_H}};

/* "running": the firmware draws r, u, n, n, i, n in the upper half of the cells and
   ends with g, whose segments are those of 9 (native/app.c, np_display_text).  The
   word is shown with the capital R of the drawn image. */
static const unsigned char running[] = {0x21, 0x62, 0x23, 0x23, 0x02, 0x23, 0x6f};
static const unsigned char running_glyphs[] = {NP_DM_R, NP_DM_LOWER_U, NP_DM_LOWER_N,
                                               NP_DM_LOWER_N, NP_DM_LOWER_I, NP_DM_LOWER_N,
                                               NP_DM_LOWER_G};
#define RUNNING (sizeof running / sizeof running[0])

static unsigned number_glyph(unsigned seg) {
  for (size_t i = 0; i < sizeof number_glyphs / sizeof number_glyphs[0]; i++)
    if (number_glyphs[i].seg == seg)
      return number_glyphs[i].glyph;
  return NP_DM_BLANK;
}

static void put(np_dm_frame *frame, int x, int y) {
  if (x >= 0 && x < NP_DM_COLS && y >= 0 && y < NP_DM_ROWS)
    np_dm_light(frame, x, y);
}

/* Reproduce the lit LCD segments for characters outside the font. */
static void draw_uncovered_segments(np_dm_frame *frame, int x0, int y0, unsigned segments) {
  static const struct { unsigned char seg, x, y, w, h; } bars[] = {
      {0x01, 1, 0, 3, 1}, {0x02, 4, 1, 1, 2}, {0x04, 4, 4, 1, 2}, {0x08, 1, 6, 3, 1},
      {0x10, 0, 4, 1, 2}, {0x20, 0, 1, 1, 2}, {0x40, 1, 3, 3, 1}};
  for (size_t b = 0; b < sizeof bars / sizeof bars[0]; b++)
    if (segments & bars[b].seg)
      for (int dy = 0; dy < bars[b].h; dy++)
        for (int dx = 0; dx < bars[b].w; dx++)
          put(frame, x0 + bars[b].x + dx, y0 + bars[b].y + dy);
}

/* Bit 6 of a glyph row is the column left of its cell. */
static void draw_glyph(np_dm_frame *frame, int x0, int y0, unsigned glyph) {
  if (glyph >= NP_DM_GLYPHS)
    return;
  for (int r = 0; r < NP_DM_GLYPH_ROWS; r++)
    for (int col = 0; col < 7; col++)
      if (np_dm_glyph[glyph][r] >> col & 1)
        put(frame, x0 + (col == 6 ? -1 : col), y0 + r);
}

static void draw_cell(np_dm_frame *frame, int k, int y0, const np_dm_cell *c) {
  if (c->glyph == NP_DM_SEGMENTS) {
    draw_uncovered_segments(frame, cell_x(k), y0, c->segments);
    return;
  }
  draw_glyph(frame, cell_x(k), y0, c->glyph);
}

/* Every decimal point and comma follows its digit at the same pitch, including the tenth,
 * whose mark takes the column past the fourteen text cells. */
static void draw_mark(np_dm_frame *frame, int k, int y0, unsigned mark) {
  if (mark == NP_DM_MARK_NONE || k == 0)
    return;
  draw_glyph(frame, cell_x(k) + 6, y0, mark == NP_DM_MARK_COMMA ? NP_DM_COMMA : NP_DM_PERIOD);
}

int np_dm_character_glyph(uint32_t codepoint) {
  size_t lo = 0, hi = np_dm_character_count;
  while (lo < hi) {
    size_t mid = lo + (hi - lo) / 2;
    if (np_dm_characters[mid].codepoint < codepoint)
      lo = mid + 1;
    else
      hi = mid;
  }
  return lo < np_dm_character_count && np_dm_characters[lo].codepoint == codepoint
             ? np_dm_characters[lo].glyph : NP_DM_BLANK;
}

/* The next Unicode character of a UTF-8 string, and the rest of the string. */
static uint32_t next_character(const char **text) {
  const unsigned char *p = (const unsigned char *)*text;
  uint32_t c = *p++;
  int extra = c >= 0xf0 ? 3 : c >= 0xe0 ? 2 : c >= 0xc0 ? 1 : 0;
  if (extra) {
    c &= (1u << (6 - extra)) - 1;
    int got = 0;
    while (got < extra && (*p & 0xc0) == 0x80) {
      c = c << 6 | (*p++ & 0x3f);
      got++;
    }
  }
  *text = (const char *)p;
  return c;
}

int np_dm_text_cells(const char *text, int *glyphs, bool *periods, int max, bool separate_marks) {
  int n = 0;
  uint32_t previous = 0;
  while (text && *text) {
    uint32_t c = next_character(&text);
    int glyph = np_dm_character_glyph(c);
    bool kept = n > 0 && n <= max;      /* the cell before is one this call keeps */
    if (c == 0x302 || c == 0x304) {     /* a hat or a bar over the letter before */
      bool hat = c == 0x302;
      if (kept && previous == 'x')
        glyphs[n - 1] = hat ? NP_DM_X_HAT : NP_DM_X_BAR;
      else if (kept && previous == 'y' && hat)
        glyphs[n - 1] = NP_DM_Y_HAT;
      continue;                         /* it takes no cell of its own */
    }
    if (c == 0x2093 && kept && glyphs[n - 1] == NP_DM_X_OVER_Y)
      continue;                         /* the subscript x of the legend "∫ʸₓ" */
    if (c == '.' && kept && !separate_marks) {             /* a period goes after the character before it */
      if (periods)
        periods[n - 1] = true;
      continue;                         /* it takes no cell of its own */
    }
    if (n < max) {
      glyphs[n] = glyph;
      if (periods)
        periods[n] = false;
    }
    n++;
    previous = c;
  }
  return n;
}

int np_dm_text_glyphs(const char *text, int *glyphs, int max) {
  return np_dm_text_cells(text, glyphs, NULL, max, false);
}

void np_dm_clear_line(np_dm_line *line) {
  memset(line, 0, sizeof *line);
  for (int k = 0; k < NP_DM_CELLS; k++)
    line->cell[k].glyph = NP_DM_BLANK;
}

void np_dm_text_line(np_dm_line *line, const char *text, bool right, unsigned row) {
  np_dm_clear_line(line);
  snprintf(line->text, sizeof line->text, "%s", text ? text : "");
  line->right = right;
  line->row = row;
}

/* Error abbreviations attach periods to their preceding character. A program
 * legend gives punctuation the same six-column advance as every other glyph. */
static void draw_text(np_dm_frame *frame, const np_dm_line *line) {
  int glyphs[NP_DM_COLS / NP_DM_PITCH];
  bool period[NP_DM_COLS / NP_DM_PITCH];
  int n = np_dm_text_cells(line->text, glyphs, period, NP_DM_COLS / NP_DM_PITCH, line->step_name);
  int room = (NP_DM_COLS - (line->right ? 0 : NP_DM_PITCH)) / NP_DM_PITCH;
  if (n > room)
    n = room;
  int x = line->right ? NP_DM_TEXT_COLS - NP_DM_PITCH * n : NP_DM_PITCH;
  for (int i = 0; i < n; i++, x += NP_DM_PITCH) {
    unsigned glyph = (unsigned)glyphs[i];
    int origin = x;
    if (line->step_name && (glyph == NP_DM_PERIOD || glyph == NP_DM_COMMA))
      origin += 2;
    draw_glyph(frame, origin, line->row, glyph);
    if (period[i])
      draw_glyph(frame, x + NP_DM_PITCH - 1, line->row, NP_DM_PERIOD);   /* the blank column after its cell */
  }
}

/* "Error" on the LCD: the cell of its E, and whether "Pr " is spelled before it (two
 * cells earlier, a blank between); -1 when the display has not the word. */
static int error_word(const segment_bitmap_t display[NP_DM_CELLS], bool *pr) {
  static const unsigned error[5] = {0x79, 0x50, 0x50, 0x5c, 0x50};
  for (int d = 0; d + 5 <= NP_DM_CELLS; d++) {
    size_t i = 0;
    while (i < 5 && ((unsigned)display[d + i] & ~ANN) == error[i])
      i++;
    if (i == 5) {
      *pr = d >= 3 && ((unsigned)display[d - 3] & ~ANN) == 0x73 &&
            ((unsigned)display[d - 2] & ~ANN) == 0x50;
      return d;
    }
  }
  return -1;
}


unsigned np_dm_base_marker(segment_bitmap_t cell) {
  switch ((unsigned)cell & SEGMENTS) {
    case 0x74: return NP_DM_LOWER_H;
    case 0x5e: return NP_DM_LOWER_D;
    case 0x5c: return NP_DM_LOWER_O;
    case 0x7c: return NP_DM_LOWER_B;
    default: return NP_DM_BLANK;
  }
}

void np_dm_x_line(const segment_bitmap_t display[NP_DM_CELLS], const np_dm_mode *mode,
                  np_dm_line *line) {
  np_dm_clear_line(line);
  int word = -1;                /* the first cell of "running" */
  for (int d = 0; word < 0 && d + (int)RUNNING <= NP_DM_CELLS; d++) {
    size_t i = 0;
    while (i < RUNNING && ((unsigned)display[d + i] & ~ANN) == running[i])
      i++;
    if (i == RUNNING)
      word = d;
  }
  if (word >= 0 && !mode->program) {
    /* The word as drawn in running.png: a capital R, from the first digit cell. */
    np_dm_text_line(line, "Running", false, NP_DM_ROW_MIDDLE);
    return;
  }
  int error = np_dm_error_number(display);
  if (error != NP_DM_NO_ERROR) {
    /* The error stays on the lower line, the x line; its condition
     * goes on the upper one (np_dm_error_line). */
    char text[24];
    if (error == NP_DM_PR_ERROR)
      snprintf(text, sizeof text, "Pr Error");
    else if (error == NP_DM_ERROR_NO_NUMBER)
      snprintf(text, sizeof text, "Error");
    else
      snprintf(text, sizeof text, "Error %d", error);
    np_dm_text_line(line, text, false, NP_DM_ROW_BOTTOM);
    return;
  }
  for (int k = 0; k < NP_DM_CELLS; k++) {
    unsigned bits = (unsigned)display[k] & ~ANN, seg = bits & SEGMENTS;
    np_dm_cell *c = &line->cell[k];
    c->segments = seg;
    c->mark = (bits & (DOT | TAIL)) == (DOT | TAIL) ? NP_DM_MARK_COMMA
             : bits & DOT                        ? NP_DM_MARK_PERIOD
                                                  : NP_DM_MARK_NONE;
    unsigned marker = k == 10 && mode->integer && !mode->program ? np_dm_base_marker(display[k]) : NP_DM_BLANK;
    if (marker != NP_DM_BLANK) {
      c->glyph = marker;
    } else if (seg == 0x40) {
      c->glyph = NP_DM_MINUS;   /* the sign, the exponent's sign, a program line's dash */
    } else if (seg == 0x62 && mode->program) {
      c->glyph = NP_DM_LOWER_U; /* a step keyed in USER mode shows u for the dash (HP-15C) */
    } else if (seg) {
      c->glyph = number_glyph(seg);
      if (c->glyph == NP_DM_BLANK) {
        /* a letter: a message, unless it is the u that marks a program step keyed in
         * USER mode, which sits among digits (HP-15C Owner's Handbook, section 11) */
        c->glyph = NP_DM_SEGMENTS;
        for (size_t i = 0; i < sizeof letter_glyphs / sizeof letter_glyphs[0]; i++)
          if (letter_glyphs[i].seg == seg)
            c->glyph = letter_glyphs[i].glyph;
      }
    }
  }
}

bool np_dm_step_codes(const segment_bitmap_t display[NP_DM_CELLS], char *codes, size_t size) {
  if (!size)
    return false;
  codes[0] = 0;
  /* The line number, then its dash: three digits and the dash in cell 4 (11C, 15C, 16C),
   * two and cell 3 (10C, 12C).  A number never has a lone dash in cell 3 or 4.  The dash
   * of a step keyed in USER mode is a u (HP-15C). */
  int dash = -1;
  for (int k = 1; k <= 4 && dash < 0; k++) {
    unsigned bits = (unsigned)display[k] & ~ANN, seg = bits & SEGMENTS;
    if (seg == 0x40 || seg == 0x62) {
      if (bits & (DOT | TAIL))
        return false;
      dash = k;
    } else if (bits & (DOT | TAIL) || !(number_glyph(seg) >= NP_DM_0 && number_glyph(seg) <= NP_DM_9)) {
      return false;
    }
  }
  if (dash < 3)
    return false;
  size_t used = 0;
  bool token = false;            /* a token is being written */
  for (int k = dash + 1; k <= 10; k++) {
    unsigned bits = (unsigned)display[k] & ~ANN, seg = bits & SEGMENTS;
    bool tail = bits & TAIL, dot = bits & DOT;
    if (seg == 0 && dot && !tail) {   /* the decimal point key: a token ".n" of its own */
      if (token)
        codes[used++] = ' ';
      codes[used++] = '.';
      token = true;
      continue;
    }
    if (seg == 0 || (tail && !dot)) {   /* a blank cell: tokens are separated */
      if (token) {
        codes[used++] = ' ';
        token = false;
      }
      continue;
    }
    unsigned glyph = number_glyph(seg);
    char c = glyph >= NP_DM_0 && glyph <= NP_DM_9 ? (char)('0' + glyph - NP_DM_0)
             : glyph >= NP_DM_A && glyph <= NP_DM_F ? (char)('A' + glyph - NP_DM_A) : 0;
    if (!c)
      return false;                   /* a letter of a message is no keycode */
    if (used + 3 > size)
      return false;
    codes[used++] = c;
    token = true;
    if (dot && tail) {                /* the comma the display puts between keycodes */
      codes[used++] = ' ';
      token = false;
    }
  }
  if (used && codes[used - 1] == ' ')
    used--;
  codes[used] = 0;
  return true;
}

/* The number of the program line on the LCD: the digits before its dash, which
 * np_dm_step_codes has checked. */
static int line_number(const segment_bitmap_t display[NP_DM_CELLS]) {
  int number = 0;
  for (int k = 1; k <= 4; k++) {
    unsigned seg = (unsigned)display[k] & SEGMENTS;
    if (seg == 0x40 || seg == 0x62)
      break;
    number = number * 10 + (int)number_glyph(seg) - NP_DM_0;
  }
  return number;
}

const char *np_dm_step_name(np_dm_model model, const char *codes) {
  if (!*codes)
    return "Program Top";             /* line 000 */
  if (!NP_HAS_VOYAGER || model <= NP_DM_MODEL_NONE || model > NP_DM_16C)
    return NULL;
  const np_dm_step_table *table = &np_dm_steps[model - 1];
  size_t lo = 0, hi = table->count;
  while (lo < hi) {                  /* binary search: the table is sorted by strcmp */
    size_t mid = lo + (hi - lo) / 2;
    int order = strcmp(codes, table->step[mid].codes);
    if (order < 0)
      hi = mid;
    else if (order > 0)
      lo = mid + 1;
    else
      return table->step[mid].name;
  }
  return NULL;
}

bool np_dm_step_line(const segment_bitmap_t display[NP_DM_CELLS], np_dm_model model,
                     np_dm_line *y) {
  char codes[NP_DM_TEXT];
  if (!np_dm_step_codes(display, codes, sizeof codes))
    return false;
  const char *name = np_dm_step_name(model, codes);
  if (!name)
    return false;
  if (*codes || line_number(display) == 0) {
    np_dm_text_line(y, name, true, NP_DM_ROW_TOP);   /* a step, or line 000 */
    y->step_name = true;
  } else
    np_dm_clear_line(y);           /* the blank line after the last step has no name */
  return true;
}

int np_dm_error_number(const segment_bitmap_t display[NP_DM_CELLS]) {
  bool pr = false;
  int word = error_word(display, &pr);
  if (word < 0)
    return NP_DM_NO_ERROR;
  /* The error's number: the first digit after the word, blank cells skipped (the HP-15C
   * leaves one between), and a second digit right after it (the HP-15C's 10 and 11). */
  int number = 0, digits = 0;
  int k = word + 5;
  while (k < NP_DM_CELLS && !((unsigned)display[k] & SEGMENTS))
    k++;
  for (; k < NP_DM_CELLS; k++) {
    unsigned glyph = number_glyph((unsigned)display[k] & SEGMENTS);
    if (glyph < NP_DM_0 || glyph > NP_DM_9)
      break;
    number = number * 10 + (int)glyph - NP_DM_0;
    digits++;
  }
  return digits ? number : pr ? NP_DM_PR_ERROR : NP_DM_ERROR_NO_NUMBER;
}

bool np_dm_error_line(const segment_bitmap_t display[NP_DM_CELLS], np_dm_model model, np_dm_line *y) {
  int number = np_dm_error_number(display);
  if (number == NP_DM_NO_ERROR)
    return false;
  const char *text = np_dm_error_text(model, number);
  if (text)
    np_dm_text_line(y, text, false, NP_DM_ROW_TOP);
  else
    np_dm_clear_line(y);           /* the tables have no condition for it: no Y register either */
  return true;
}

void np_dm_draw(const np_dm_line *y, const np_dm_line *x, np_dm_frame *frame) {
  memset(frame, 0, sizeof *frame);
  if (x && x->text[0] && x->row == NP_DM_ROW_MIDDLE) {   /* "Running" across the middle rows, as drawn his: no Y */
    draw_text(frame, x);
    return;
  }
  /* Row 8 separates a full-height upper word from the keycodes below.
   * Numeric stacks keep the origins of the original two-line drawing. */
  int lower_row = y && y->text[0] ? NP_DM_ROW_BOTTOM : NP_DM_ROW_CELLS;
  for (int pass = 0; pass < 2; pass++) {
    const np_dm_line *line = pass ? x : y;
    if (!line)
      continue;
    if (line->text[0])
      draw_text(frame, line);
    for (int k = 0; k < NP_DM_CELLS; k++) {
      draw_cell(frame, k, pass ? lower_row : NP_DM_ROW_TOP, &line->cell[k]);
      draw_mark(frame, k, pass ? lower_row : NP_DM_ROW_TOP, line->cell[k].mark);
    }
  }
}

void np_dm_paint(const np_dm_frame *frame, uint32_t *pixels, int width, int height,
                 int x, int y, int w, int h, uint32_t bg, uint32_t fg) {
  if (!pixels || w < 1 || h < 1 || width < 1 || height < 1)
    return;
  /* Keep the original rational pixel coverage of every dot. Extend the
   * raster to the right and below at that same pitch. */
  const long long whole = NP_DM_TEXT_COLS * NP_DM_STACK_ROWS;
  int x1 = x + np_dm_painted_width(w), y1 = y + np_dm_painted_height(h);
  if (x1 > width) x1 = width;
  if (y1 > height) y1 = height;
  for (int py = y > 0 ? y : 0; py < y1; py++) {
    long long top = (long long)(py - y) * NP_DM_STACK_ROWS;
    long long bottom = (long long)(py + 1 - y) * NP_DM_STACK_ROWS;
    int cy0 = (int)(top / h), cy1 = (int)((bottom - 1) / h);
    for (int px = x > 0 ? x : 0; px < x1; px++) {
      long long left = (long long)(px - x) * NP_DM_TEXT_COLS;
      long long right = (long long)(px + 1 - x) * NP_DM_TEXT_COLS;
      int cx0 = (int)(left / w), cx1 = (int)((right - 1) / w);
      long long area = 0;
      for (int cy = cy0; cy <= cy1; cy++) {
        if (cy < 0 || cy >= NP_DM_ROWS || !(frame->row[cy][0] | frame->row[cy][1]))
          continue;
        long long dy = bottom < (long long)(cy + 1) * h ? bottom : (long long)(cy + 1) * h;
        dy -= top > (long long)cy * h ? top : (long long)cy * h;
        if (dy <= 0)
          continue;
        for (int cx = cx0; cx <= cx1; cx++) {
          if (cx < 0 || cx >= NP_DM_COLS || !(frame->row[cy][cx >> 6] >> (cx & 63) & 1))
            continue;
          long long dx = right < (long long)(cx + 1) * w ? right : (long long)(cx + 1) * w;
          dx -= left > (long long)cx * w ? left : (long long)cx * w;
          if (dx > 0)
            area += dx * dy;
        }
      }
      uint32_t *p = &pixels[(size_t)py * width + px];
      if (area >= whole) {
        *p = fg;
      } else if (area > 0) {
        uint32_t out = 0xff000000u;
        for (int sh = 0; sh <= 16; sh += 8)
          out |= (uint32_t)((((fg >> sh & 255) * area + (bg >> sh & 255) * (whole - area) +
                              whole / 2) / whole) << sh);
        *p = out;
      }
    }
  }
}
