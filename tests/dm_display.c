/* SPDX-License-Identifier: GPL-2.0-or-later */
/* The "DM Style" dot matrix against Eric Rechlin's images
 * (tests/dm-style, read by tools/dm_font.py).  A line is built from the cells of the
 * calculator's own LCD, exactly as the emulated 15C and 16C show these numbers and
 * words; the dots drawn from them are compared with his pixels, every glyph of the font with
 * its cell of his sheets column for column, a period of a text is drawn after the character
 * before it and takes no cell, and no lit pixel of the words on one line is next to a lit
 * pixel of the line below it.
 *   np-dm-display-test tests/dm-style */
#include "dm_display.h"
#include "dm_font.h"
#include <stdarg.h>
#include <stdio.h>
#include <string.h>

#define COLS NP_DM_COLS

static int failures;
static const char *dir;

static void fail(const char *what, const char *fmt, ...) {
  printf("FAIL %s: ", what);
  va_list ap;
  va_start(ap, fmt);
  vprintf(fmt, ap);
  putchar('\n');
  va_end(ap);
  failures++;
}

/* One of his images as bits: ink[row][x], its lines of 8 rows one below the other. */
typedef struct { int rows; unsigned char ink[8 * 8][COLS]; } golden;

static void load(const char *name, golden *g, int rows, int width) {
  char path[512];
  snprintf(path, sizeof path, "%s/%s.txt", dir, name);
  FILE *in = fopen(path, "r");
  memset(g, 0, sizeof *g);
  if (!in) {
    fail(name, "cannot open %s", path);
    return;
  }
  char line[256];
  while (fgets(line, sizeof line, in)) {
    size_t n = strlen(line);
    while (n && (line[n - 1] == '\n' || line[n - 1] == '\r'))
      line[--n] = 0;
    if (n != (size_t)width || g->rows == rows) {
      fail(name, "a golden row is %zu characters (row %d of %d)", n, g->rows, rows);
      fclose(in);
      return;
    }
    for (int x = 0; x < width; x++) {
      if (line[x] != '#' && line[x] != '.') {
        fail(name, "not a 1-bit golden");
        fclose(in);
        return;
      }
      g->ink[g->rows][x] = line[x] == '#';
    }
    g->rows++;
  }
  fclose(in);
  if (g->rows != rows)
    fail(name, "%d rows, expected %d", g->rows, rows);
}

static void show(const np_dm_frame *f) {
  for (int y = 0; y < NP_DM_ROWS; y++, putchar('\n'))
    for (int x = 0; x < COLS; x++)
      putchar(np_dm_dot(f, x, y) ? '#' : '.');
}

static bool his(const golden *g, int line, int x, int y) {
  return x >= 0 && x < COLS && g->ink[line * 8 + y][x];
}
static bool ours(const np_dm_frame *f, int line, int x, int y) {
  return np_dm_dot(f, x, line * 8 + y);
}

/* Golden line `gline` against frame line `fline`, columns [x0, x1): his pixel at
 * (x + shift, y) against ours at (x, y).  The count of differing pixels, the first
 * `list` of them printed. */
static int differences(const golden *g, const np_dm_frame *f, int gline, int fline, int x0,
                       int x1, int shift, int list) {
  int n = 0;
  for (int y = 0; y < 8; y++)
    for (int x = x0; x < x1; x++)
      if (his(g, gline, x + shift, y) != ours(f, fline, x, y)) {
        if (n < list)
          printf("    (%d, %d): %s\n", x, fline * 8 + y,
                 his(g, gline, x + shift, y) ? "his only" : "ours only");
        n++;
      }
  return n;
}

/* Digits and letters as the Voyager LCD shows them (src/display.h: a in bit 0, the
 * radix dot h, the comma tail i). */
static unsigned digit(int d) {
  static const unsigned seg[10] = {0x3f, 0x06, 0x5b, 0x4f, 0x66, 0x6d, 0x7d, 0x07, 0x7f, 0x6f};
  return seg[d];
}
#define MINUS 0x40u
#define PERIOD 0x80u
#define COMMA 0x180u

static np_dm_line line_of(const segment_bitmap_t cells[11], const np_dm_mode *mode) {
  np_dm_line line;
  np_dm_x_line(cells, mode, &line);
  return line;
}

static np_dm_frame draw(const np_dm_line *y, const np_dm_line *x) {
  np_dm_frame f;
  np_dm_draw(y, x, &f);
  return f;
}

/* dotmatrix-voyager.png: "-123,456,789.0" over "9.876543E-21". */
static void numbers(void) {
  const segment_bitmap_t y[11] = {MINUS, digit(1), digit(2), digit(3) | COMMA, digit(4), digit(5),
                                  digit(6) | COMMA, digit(7), digit(8), digit(9) | PERIOD, digit(0)};
  const segment_bitmap_t x[11] = {0, digit(9) | PERIOD, digit(8), digit(7), digit(6), digit(5),
                                  digit(4), digit(3), MINUS, digit(2), digit(1)};
  golden g;
  load("dotmatrix-voyager", &g, 16, 84);
  const np_dm_mode mode = {false, 0, false};
  np_dm_line top = line_of(y, &mode), bottom = line_of(x, &mode);
  np_dm_frame f = draw(&top, &bottom);
  /* His image's two commas differ (tools/dm_font.py): the one after 123 is a pixel right
   * of the one after 456.  The second is taken: the comma the table
   * draws after 123 is a pixel left of his, over digit 3's blank sixth column.  Everything
   * else is his, pixel for pixel. */
  static const int his_first[2][2] = {{29, 6}, {28, 7}}, ours_first[2][2] = {{28, 6}, {27, 7}};
  static const int second[2][2] = {{52, 6}, {51, 7}};
  int n = 0;
  for (int line = 0; line < 2; line++)
    for (int y = 0; y < 8; y++)
      for (int x = 0; x < COLS; x++) {
        bool comma = line == 0 && ((x == 29 && y == 6) || (x == 28 && y == 7) ||
                                   (x == 28 && y == 6) || (x == 27 && y == 7));
        if (!comma && his(&g, line, x, y) != ours(&f, line, x, y)) {
          if (n < 20)
            printf("    (%d, %d): %s\n", x, line * 8 + y, his(&g, line, x, y) ? "his only" : "ours only");
          n++;
        }
      }
  printf("dotmatrix-voyager: %d pixels differ outside his first comma\n", n);
  if (n) {
    fail("dotmatrix-voyager", "%d pixels differ outside his first comma", n);
    show(&f);
  }
  for (int i = 0; i < 2; i++) {
    if (!his(&g, 0, his_first[i][0], his_first[i][1]) || ours(&f, 0, his_first[i][0], his_first[i][1]))
      fail("dotmatrix-voyager", "pixel (%d, %d) should be his comma's alone", his_first[i][0], his_first[i][1]);
    if (his(&g, 0, ours_first[i][0], ours_first[i][1]) || !ours(&f, 0, ours_first[i][0], ours_first[i][1]))
      fail("dotmatrix-voyager", "pixel (%d, %d) should be the table's comma's alone", ours_first[i][0], ours_first[i][1]);
    if (his(&g, 0, second[i][0], second[i][1]) != ours(&f, 0, second[i][0], second[i][1]))
      fail("dotmatrix-voyager", "pixel (%d, %d): his second comma is the table's", second[i][0], second[i][1]);
  }
  /* The comma of the last digit sits as far from it as the commas inside the number: its
   * upper pixel past a blank column, in the column after the text cells. */
  const segment_bitmap_t last[11] = {0, 0, 0, 0, 0, 0, 0, 0, 0, digit(4), digit(2) | COMMA};
  np_dm_line one = line_of(last, &mode);
  np_dm_frame l = draw(&top, &one);
  for (int y = 0; y < 8; y++)
    for (int x = 83; x < COLS; x++)
      if (np_dm_dot(&l, x, 8 + y) != ((x == 84 && y == 6) || (x == 83 && y == 7)))
        fail("last digit's comma", "pixel (%d, %d) is not as after an inner digit", x, 8 + y);
}

/* The dots of glyphs drawn `pitch` columns apart from (x0, row), each with a period after
 * it where `periods` says so (NULL: none), and no others: the frame. */
static void check_cells(const char *what, const np_dm_frame *f, const int *glyphs, const bool *periods, int n,
                        int x0, int pitch, int row) {
  int bad = 0;
  for (int y = 0; y < NP_DM_ROWS; y++)
    for (int x = 0; x < COLS; x++) {
      bool lit = false;
      for (int i = 0; i < n && !lit; i++) {
        int gx = x0 + pitch * i;
        if (periods && periods[i] && x == gx + NP_DM_PITCH - 1 && (y == row + 5 || y == row + 6))
          lit = true;                  /* a period: in the blank column after its character's cell */
        if (glyphs[i] >= NP_DM_GLYPHS)
          continue;                    /* nothing to draw */
        if (x < gx - 1 || x >= gx + 6 || y < row || y >= row + NP_DM_GLYPH_ROWS)
          continue;
        lit = lit || (np_dm_glyph[glyphs[i]][y - row] >> (x == gx - 1 ? 6 : x - gx) & 1);
      }
      if (lit != np_dm_dot(f, x, y)) {
        if (bad < 10)
          printf("    (%d, %d): %s\n", x, y, lit ? "glyph only" : "frame only");
        bad++;
      }
    }
  if (bad)
    fail(what, "%d pixels differ from the glyphs of its text", bad);
}

/* The dots of glyphs drawn `pitch` columns apart from (x0, row), and no others: the frame. */
static void check_text(const char *what, const np_dm_frame *f, const int *glyphs, int n, int x0,
                       int pitch, int row) {
  check_cells(what, f, glyphs, NULL, n, x0, pitch, row);
}

/* As check_cells for a text: its cells decoded, the periods included. */
static void check_words(const char *what, const np_dm_frame *f, const char *text, int x0, int pitch, int row) {
  int glyphs[NP_DM_COLS / NP_DM_PITCH];
  bool period[NP_DM_COLS / NP_DM_PITCH];
  int n = np_dm_text_cells(text, glyphs, period, NP_DM_COLS / NP_DM_PITCH, false);
  check_cells(what, f, glyphs, period, n > NP_DM_COLS / NP_DM_PITCH ? NP_DM_COLS / NP_DM_PITCH : n, x0, pitch, row);
}

/* A line of the calculator's own words, as the cells of its LCD spell them: its text from
 * the first digit cell in the rows the app gives it: "Running" in the middle rows, where
 * the drawn running.png has it; an error on the lower line, the x line;
 * in the pixel font now.  The Y register is not drawn over
 * "Running"; over an error the app puts the error's condition (tests/dm_errors.c). */
static void check_word(const char *name, const char *text, unsigned row, const segment_bitmap_t cells[11]) {
  const np_dm_mode mode = {false, 0, false};
  np_dm_line y;
  np_dm_clear_line(&y);
  if (row == NP_DM_ROW_MIDDLE)
    y.cell[10].glyph = NP_DM_8;   /* a Y register, which is not drawn over "Running" */
  np_dm_line x = line_of(cells, &mode);
  if (!x.text[0] || strcmp(x.text, text) || x.right || x.row != row)
    fail(name, "not \"%s\" from the first digit cell in row %d", text, row);
  np_dm_frame f = draw(&y, &x);
  int glyphs[NP_DM_COLS / NP_DM_PITCH];
  check_text(name, &f, glyphs, np_dm_text_glyphs(text, glyphs, NP_DM_COLS / NP_DM_PITCH),
             NP_DM_PITCH, NP_DM_PITCH, row);
}

static void words(void) {
  const segment_bitmap_t running[11] = {0, 0, 0, 0, 0x21, 0x62, 0x23, 0x23, 0x02, 0x23, 0x6f};
  const segment_bitmap_t prerror[11] = {0, 0, 0, 0x73, 0x50, 0, 0x79, 0x50, 0x50, 0x5c, 0x50};
  check_word("running", "Running", NP_DM_ROW_MIDDLE, running);   /* the capital R he drew */
  check_word("prerror", "Pr Error", NP_DM_ROW_BOTTOM, prerror);
}

/* "Error n" as the Voyagers' LCDs spell it: the word from cell 2 (10C, 11C) or 3 (15C),
 * the number in a cell at the right, two cells for the HP-15C's 10 and 11; on the lower
 * line, in PRGM mode as well (the annunciator lit). */
static void errors(void) {
  check_word("15C Error 0", "Error 0", NP_DM_ROW_BOTTOM,
             (segment_bitmap_t[11]){0, 0, 0x79, 0x50, 0x50, 0x5c, 0x50, 0, 0, digit(0), 0});
  check_word("10C Error 5", "Error 5", NP_DM_ROW_BOTTOM,
             (segment_bitmap_t[11]){0, 0, 0x79, 0x50, 0x50, 0x5c, 0x50, digit(5), 0, 0, 0});
  check_word("15C Error 10", "Error 10", NP_DM_ROW_BOTTOM,
             (segment_bitmap_t[11]){0, 0, 0x79, 0x50, 0x50, 0x5c, 0x50, 0, 0, digit(1), digit(0)});
  const segment_bitmap_t in_prgm[11] = {0, 0, 0x79, 0x50, 0x50, 0x5c, 0x50, 0, 0x7d, 0, 0x20000};
  const np_dm_mode prgm = {false, 0, true};
  np_dm_line x = line_of(in_prgm, &prgm);
  if (strcmp(x.text, "Error 6") || x.row != NP_DM_ROW_BOTTOM)
    fail("error in PRGM mode", "not \"Error 6\" on the lower line");
  /* A hexadecimal number spells no error: E is a digit to the HP-16C. */
  const segment_bitmap_t hex[11] = {0, 0, 0, 0, 0, 0, 0x79, 0x7c, 0x5e, digit(5), 0x74};
  const np_dm_mode mode = {true, NP_DM_LOWER_H, false};
  x = line_of(hex, &mode);
  if (x.text[0])
    fail("hex number", "Ebd5 h taken for a message");
}

/* bases.png: four lines in one 84x32 image.  He wrote each number in digit cells 1-8
 * (right-aligned), left cell 9 blank and named the base in cell 10.  His glyphs here
 * sit one column right of his other three images (tools/dm_font.py moves them).  Our
 * digits are his, one column left, except in the cells listed below (the 0, 8 and 6 of
 * his hex line are another design).  The letters, hex digits and base markers alike, are
 * his pixel font's: each is checked against its glyph. */
static void bases(void) {
  struct {
    const char *name;
    segment_bitmap_t cells[11];
    unsigned base;
    const char *other;          /* "cell digit; ..." where his digit design differs */
  } line[] = {
      {"hex FE0C86", {0, 0, 0, 0x71, 0x79, digit(0), 0x39, digit(8), digit(6), 0, 0x74}, NP_DM_LOWER_H,
       "5 0; 7 8; 8 6"},
      {"binary 00100110", {0, digit(0), digit(0), digit(1), digit(0), digit(0), digit(1), digit(1), digit(0), 0, 0x7c},
       NP_DM_LOWER_B, ""},
      {"octal 1234567", {0, 0, digit(1), digit(2), digit(3), digit(4), digit(5), digit(6), digit(7), 0, 0x5c},
       NP_DM_LOWER_O, ""},
      {"decimal 98765432", {0, digit(9), digit(8), digit(7), digit(6), digit(5), digit(4), digit(3), digit(2), 0, 0x5e},
       NP_DM_LOWER_D, ""}};
  golden g;
  load("bases", &g, 32, 84);
  for (size_t l = 0; l < sizeof line / sizeof line[0]; l++) {
    const np_dm_mode mode = {true, line[l].base, false};
    np_dm_line x = line_of(line[l].cells, &mode);
    np_dm_line y;
    np_dm_clear_line(&y);
    np_dm_frame f = draw(&y, &x);
    bool other[NP_DM_CELLS] = {false};
    char other_name[128] = "";
    const char *p = line[l].other;
    while (*p) {
      int cell, d;
      if (sscanf(p, "%d %d", &cell, &d) != 2 || cell < 1 || cell > 8) {
        fail(line[l].name, "bad list of differing cells");
        break;
      }
      other[cell] = true;
      char one[16];
      snprintf(one, sizeof one, "cell %d (%d) ", cell, d);
      strcat(other_name, one);
      while (*p && *p != ';')
        p++;
      while (*p == ';' || *p == ' ')
        p++;
    }
    int outside = 0;
    for (int k = 0; k <= 10; k++) {
      int x0 = k == 0 ? 0 : 6 + 8 * (k - 1), w = k == 0 || k == 10 ? 6 : 8;
      int n = 0;
      if (x.cell[k].glyph >= NP_DM_A && x.cell[k].glyph < NP_DM_GLYPHS) {   /* a letter of the pixel font */
        for (int r = 0; r < NP_DM_GLYPH_ROWS; r++)
          for (int col = 0; col < 6; col++)
            n += np_dm_dot(&f, x0 + col, 8 + r) != (np_dm_glyph[x.cell[k].glyph][r] >> col & 1);
      } else if (!other[k]) {
        n = differences(&g, &f, (int)l, 1, x0, x0 + w, 1, 6);
      }
      if (n)
        printf("  %s cell %d: %d pixels differ\n", line[l].name, k, n);
      outside += n;
    }
    int total = differences(&g, &f, (int)l, 1, 0, COLS, 0, 0);
    printf("bases line %d, %s: %d pixels differ from his image as drawn, %d outside the cells whose digit he drew differently (%s)\n",
           (int)l + 1, line[l].name, total, outside, *other_name ? other_name : "none");
    if (outside) {
      fail(line[l].name, "%d pixels differ outside the cells listed", outside);
      show(&f);
    }
    if (x.cell[10].glyph != line[l].base)
      fail(line[l].name, "the base marker is not the letter of the font");
  }
}

/* The HP-16C's hexadecimal letters are plain letters of the font:
 * the LCD's A, b and d are drawn A, B and D. */
static void hex_letters(void) {
  const segment_bitmap_t a[11] = {0, 0, 0, 0, 0, 0, 0x77, 0x7c, 0x5e, digit(5), 0x74};
  const np_dm_mode mode = {true, NP_DM_LOWER_H, false};
  np_dm_line x = line_of(a, &mode), y;
  np_dm_clear_line(&y);
  if (x.cell[6].glyph != NP_DM_A || x.cell[7].glyph != NP_DM_B || x.cell[8].glyph != NP_DM_D ||
      x.cell[9].glyph != NP_DM_5 || x.cell[10].glyph != NP_DM_LOWER_H || x.cell[5].glyph != NP_DM_BLANK)
    fail("hex letters", "Abd5 h is not the letters A, B, D, the digit 5 and the marker h");
  np_dm_frame f = draw(&y, &x);
  const int glyphs[] = {NP_DM_A, NP_DM_B, NP_DM_D, NP_DM_5, NP_DM_LOWER_H};
  check_text("hex letters", &f, glyphs, 5, 6 + 8 * 5, 8, NP_DM_ROW_CELLS);
}

/* The characters of the key legends and the error lists, and where a line of text goes:
 * right-aligned it ends at the right edge, else it starts in cell 1; what the font has
 * not got is a blank cell; past the width of the display nothing is drawn. */
static void text(void) {
  const int x = NP_DM_LOWER_X, y = NP_DM_LOWER_Y, r = NP_DM_LOWER_R;
  const struct { const char *text; int glyphs[6]; int n; } t[] = {
      {"x̄", {NP_DM_X_BAR}, 1}, {"x̂", {NP_DM_X_HAT}, 1}, {"ŷ", {NP_DM_Y_HAT}, 1},
      {"y\u0302", {NP_DM_Y_HAT}, 1}, {"x", {x}, 1}, {"y", {y}, 1},
      {"x↕y", {x, NP_DM_EXCHANGE, y}, 3}, {"12×", {NP_DM_1, NP_DM_2, NP_DM_MULTIPLY}, 3},
      {"12÷", {NP_DM_1, NP_DM_2, NP_DM_DIVIDE}, 3}, {"CF₀", {NP_DM_C, NP_DM_F, NP_DM_SUB_0}, 3},
      {"Nⱼ", {NP_DM_N, NP_DM_SUB_J}, 2}, {"CFⱼ", {NP_DM_C, NP_DM_F, NP_DM_SUB_J}, 3},
      {"∫ʸₓ", {NP_DM_INTEGRAL, NP_DM_X_OVER_Y}, 2},
      {"HYP⁻¹", {NP_DM_H, NP_DM_Y, NP_DM_P, NP_DM_SUPER_MINUS, NP_DM_SUPER_1}, 5},
      {"10ˣ", {NP_DM_1, NP_DM_0, NP_DM_SUPER_X}, 3}, {"x²", {x, NP_DM_SUPER_2}, 2},
      {"√x", {NP_DM_SQRT, x}, 2}, {"→DEG", {NP_DM_RIGHT, NP_DM_D, NP_DM_E, NP_DM_G}, 4},
      {"←", {NP_DM_LEFT}, 1}, {"1'S", {NP_DM_1, NP_DM_PRIME, NP_DM_S}, 3},
      {"#B", {NP_DM_HASH, NP_DM_B}, 2}, {"x≤y", {x, NP_DM_LESS_EQUAL, y}, 3},
      {"x≥y", {x, NP_DM_GREATER_EQUAL, y}, 3}, {"x≠y", {x, NP_DM_NOT_EQUAL, y}, 3},
      {"x>y", {x, NP_DM_GREATER, y}, 3}, {"x<0", {x, NP_DM_LESS, NP_DM_0}, 3},
      {"x=0", {x, NP_DM_EQUAL, NP_DM_0}, 3}, {"R↓", {NP_DM_R, NP_DM_DOWN}, 2},
      {"R↑", {NP_DM_R, NP_DM_UP}, 2},
      {"ENTER↑", {NP_DM_E, NP_DM_N, NP_DM_T, NP_DM_E, NP_DM_R, NP_DM_UP}, 6},
      {"Δ%", {NP_DM_DELTA, NP_DM_PERCENT}, 2}, {"Σ+", {NP_DM_SIGMA, NP_DM_PLUS}, 2},
      {"%T", {NP_DM_PERCENT, NP_DM_T}, 2}, {"L.R.", {NP_DM_L, NP_DM_R}, 2},
      {"x̂,r", {NP_DM_X_HAT, NP_DM_COMMA, r}, 3}, {"a b", {NP_DM_LOWER_A, NP_DM_BLANK, NP_DM_LOWER_B}, 3},
      {"a~b", {NP_DM_LOWER_A, NP_DM_BLANK, NP_DM_LOWER_B}, 3}};
  for (size_t i = 0; i < sizeof t / sizeof t[0]; i++) {
    int got[16];
    int n = np_dm_text_glyphs(t[i].text, got, 16);
    if (n != t[i].n || memcmp(got, t[i].glyphs, (size_t)n * sizeof *got))
      fail("text", "\"%s\" is not the glyphs expected (%d characters)", t[i].text, n);
  }
  np_dm_line blank, line;
  np_dm_clear_line(&blank);
  np_dm_text_line(&line, "Program Top", true, NP_DM_ROW_TOP);
  np_dm_frame f = draw(&blank, &line);
  int glyphs[NP_DM_COLS / NP_DM_PITCH];
  check_text("Program Top", &f, glyphs, np_dm_text_glyphs("Program Top", glyphs, NP_DM_COLS / NP_DM_PITCH),
             NP_DM_TEXT_COLS - NP_DM_PITCH * 11, NP_DM_PITCH, NP_DM_ROW_TOP);
  np_dm_text_line(&line, "Error 0", false, NP_DM_ROW_BOTTOM);
  f = draw(&blank, &line);
  check_text("Error 0", &f, glyphs, np_dm_text_glyphs("Error 0", glyphs, NP_DM_COLS / NP_DM_PITCH),
             NP_DM_PITCH, NP_DM_PITCH, NP_DM_ROW_BOTTOM);
  /* The name of a step above its line: the text above, the cells below, in one frame. */
  const segment_bitmap_t step[11] = {0, digit(0), digit(0), digit(1), MINUS, 0, 0x66, 0x5b, 0, 0x21, 0x06};
  const np_dm_mode prgm = {false, 0, true};
  np_dm_line lower = line_of(step, &prgm);
  if (lower.text[0])
    fail("step", "a program line is not its cells");
  np_dm_text_line(&line, "LBL A", true, NP_DM_ROW_TOP);
  int both[NP_DM_COLS / NP_DM_PITCH];
  f = draw(&line, &blank);
  check_text("LBL A", &f, both, np_dm_text_glyphs("LBL A", both, NP_DM_COLS / NP_DM_PITCH),
             NP_DM_TEXT_COLS - NP_DM_PITCH * 5, NP_DM_PITCH, NP_DM_ROW_TOP);
  f = draw(&blank, &lower);
  if (!np_dm_dot(&f, 7, NP_DM_ROW_CELLS) || !np_dm_dot(&f, 31, NP_DM_ROW_CELLS + 3) ||
      np_dm_dot(&f, 29, NP_DM_ROW_CELLS + 3))
    fail("step", "the step's cells are not drawn alone");
  np_dm_frame top = f;             /* the lower line alone */
  f = draw(&line, &lower);
  for (int y = NP_DM_ROW_CELLS; y < NP_DM_ROWS; y++)
    for (int x = 0; x < COLS; x++)
      if (np_dm_dot(&f, x, y) != np_dm_dot(&top, x, y - 1))
        fail("step", "the name changes the line below it");
  /* Wider than its room: a line from cell 1 shows its first thirteen characters, one that
   * ends at the right edge its first fourteen. */
  np_dm_text_line(&line, "ABCDEFGHIJKLMNOPQRSTUVWXYZ0123", false, NP_DM_ROW_TOP);
  f = draw(&blank, &line);
  int from_cell[13];
  for (int i = 0; i < 13; i++)
    from_cell[i] = NP_DM_A + i;
  check_text("thirteen from cell 1", &f, from_cell, 13, NP_DM_PITCH, NP_DM_PITCH, NP_DM_ROW_TOP);
  np_dm_text_line(&line, "ABCDEFGHIJKLMNOPQRSTUVWXYZ0123", true, NP_DM_ROW_TOP);
  f = draw(&blank, &line);
  int fourteen[14];
  for (int i = 0; i < 14; i++)
    fourteen[i] = NP_DM_A + i;
  check_text("fourteen to the edge", &f, fourteen, 14, 0, NP_DM_PITCH, NP_DM_ROW_TOP);
}

/* A period of a text takes no cell (periods "are between
 * characters"): it belongs to the cell of the character before it and is drawn after it,
 * its two pixels in the blank column between the cells, as a digit's decimal point is drawn
 * in the slot after its digit.  So the periods of a text do not count against the cells a
 * line holds, and a period rises with a character that rises above the cells below.  A
 * period with no character before it takes a cell, as any other character. */
static void periods(void) {
  static const struct { const char *text; int glyphs[6]; bool period[6]; int n; } t[] = {
      {"Reg.", {NP_DM_R, NP_DM_LOWER_E, NP_DM_LOWER_G}, {false, false, true}, 3},
      {"L.R.", {NP_DM_L, NP_DM_R}, {true, true}, 2},
      {".5", {NP_DM_PERIOD, NP_DM_5}, {false, false}, 2},
      {"..", {NP_DM_PERIOD}, {true}, 1},
      {"a.b", {NP_DM_LOWER_A, NP_DM_LOWER_B}, {true, false}, 2},
      {"1.5", {NP_DM_1, NP_DM_5}, {true, false}, 2},
      {" a.", {NP_DM_BLANK, NP_DM_LOWER_A}, {false, true}, 2},
      {"GTO .5", {NP_DM_G, NP_DM_T, NP_DM_O, NP_DM_BLANK, NP_DM_5}, {false, false, false, true, false}, 5},
      {"x\u0302.", {NP_DM_X_HAT}, {true}, 1},
      {"a.,", {NP_DM_LOWER_A, NP_DM_COMMA}, {true, false}, 2},
      {"\u2026", {NP_DM_ELLIPSIS}, {false}, 1}};
  int glyphs[NP_DM_COLS / NP_DM_PITCH];
  bool period[NP_DM_COLS / NP_DM_PITCH];
  np_dm_line blank, line;
  np_dm_clear_line(&blank);
  for (size_t i = 0; i < sizeof t / sizeof t[0]; i++) {
    int n = np_dm_text_cells(t[i].text, glyphs, period, NP_DM_COLS / NP_DM_PITCH, false);
    if (n != t[i].n || memcmp(glyphs, t[i].glyphs, (size_t)n * sizeof *glyphs) ||
        memcmp(period, t[i].period, (size_t)n * sizeof *period))
      fail("periods", "\"%s\" is not the cells expected (%d)", t[i].text, n);
    n = np_dm_text_glyphs(t[i].text, glyphs, NP_DM_COLS / NP_DM_PITCH);
    if (n != t[i].n || memcmp(glyphs, t[i].glyphs, (size_t)n * sizeof *glyphs))
      fail("periods", "\"%s\": its cells without the periods are not the glyphs expected", t[i].text);
    for (int right = 0; right < 2; right++) {   /* alone, from the first digit cell and at the right edge */
      np_dm_text_line(&line, t[i].text, right, NP_DM_ROW_TOP);
      np_dm_frame f = draw(&line, &blank);
      check_words(t[i].text, &f, t[i].text, right ? NP_DM_TEXT_COLS - NP_DM_PITCH * n : NP_DM_PITCH, NP_DM_PITCH, NP_DM_ROW_TOP);
    }
  }
  /* Thirteen cells and two periods, the most a line from the first digit cell holds with
   * the periods free: the last period in the last column of the display. */
  int n = np_dm_text_glyphs("Incompat. Matr.", glyphs, NP_DM_COLS / NP_DM_PITCH);
  if (n != 13)
    fail("periods", "\"Incompat. Matr.\" takes %d cells", n);
  np_dm_text_line(&line, "Incompat. Matr.", false, NP_DM_ROW_TOP);
  np_dm_frame f = draw(&line, &blank);
  check_words("Incompat. Matr.", &f, "Incompat. Matr.", NP_DM_PITCH, NP_DM_PITCH, NP_DM_ROW_TOP);
  if (!np_dm_dot(&f, 83, NP_DM_ROW_TOP + 5) || !np_dm_dot(&f, 83, NP_DM_ROW_TOP + 6))
    fail("periods", "the last period of thirteen cells is not in the last column");
  /* An attached period shares the baseline of its full-height letter. */
  const np_dm_mode mode = {false, 0, false};
  segment_bitmap_t five[NP_DM_CELLS] = {0};
  five[1] = digit(5);
  np_dm_line lower = line_of(five, &mode);
  const char *marked[] = {"g.", "ŷ."};
  for (int i = 0; i < 2; i++) {
    np_dm_text_line(&line, marked[i], false, NP_DM_ROW_TOP);
    f = draw(&line, &lower);
    if (np_dm_dot(&f, 11, 4) || !np_dm_dot(&f, 11, 5) || !np_dm_dot(&f, 11, 6))
      fail("periods", "incorrect baseline after %s", marked[i]);
  }
}

/* Lit pixels of the upper half next to a lit pixel of the lower half. */
static int touching(const np_dm_frame *f) {
  int n = 0;
  for (int x = 0; x < COLS; x++)
    if (np_dm_dot(f, x, NP_DM_ROWS / 2 - 1))
      for (int dx = -1; dx <= 1; dx++)
        n += np_dm_dot(f, x + dx, NP_DM_ROWS / 2);
  return n;
}

/* The first and the last lit row of a half of the frame; both -1 when it is blank. */
static void lit_rows(const np_dm_frame *f, int half, int *first, int *last) {
  *first = *last = -1;
  for (int y = half * (NP_DM_ROWS / 2); y < (half ? NP_DM_ROWS : NP_DM_ROW_CELLS); y++)
    for (int x = 0; x < COLS; x++)
      if (np_dm_dot(f, x, y)) {
        if (*first < 0)
          *first = y;
        *last = y;
        break;
      }
}

static char texts[128][8];   /* one per character of the font, plus the letters with a hat or a bar */

/* Every character of the font as a text, then x with a hat and with a bar and y with a
 * hat, which the decoder draws as glyphs of their own. */
static int font_texts(void) {
  int n = 0;
  for (size_t i = 0; i < np_dm_character_count; i++) {
    uint32_t cp = np_dm_characters[i].codepoint;
    char *s = texts[n];
    if (cp < 0x80)
      *s++ = (char)cp;
    else if (cp < 0x800) {
      *s++ = (char)(0xc0 | cp >> 6);
      *s++ = (char)(0x80 | (cp & 0x3f));
    } else {
      *s++ = (char)(0xe0 | cp >> 12);
      *s++ = (char)(0x80 | (cp >> 6 & 0x3f));
      *s++ = (char)(0x80 | (cp & 0x3f));
    }
    *s = 0;
    n++;
  }
  if (n > 128 - 3)
    fail("texts", "%d characters: more than this test holds", n);
  strcpy(texts[n++], "x̂");
  strcpy(texts[n++], "x̄");
  strcpy(texts[n++], "ŷ");
  int kept = 0;                    /* a hat or a bar alone takes no cell: it only goes over the letter before */
  for (int i = 0; i < n; i++) {
    int glyph[2];
    if (np_dm_text_glyphs(texts[i], glyph, 2) == 1) {
      if (kept != i)
        strcpy(texts[kept], texts[i]);
      kept++;
    }
  }
  return kept;
}

/* Every character of the font on the upper line above every character on the lower line:
 * a blank pixel row between them, and no touching. */
static void text_above_text(int n) {
  np_dm_line y, x;
  np_dm_frame f;
  for (int a = 0; a < n; a++)
    for (int b = 0; b < n; b++) {
      np_dm_text_line(&y, texts[a], false, NP_DM_ROW_TOP);
      np_dm_text_line(&x, texts[b], false, NP_DM_ROW_BOTTOM);
      f = draw(&y, &x);
      int f0, l0, f1, l1;
      lit_rows(&f, 0, &f0, &l0);
      lit_rows(&f, 1, &f1, &l1);
      if (l0 >= 0 && f1 >= 0 && f1 - l0 < 2)
        fail("text above text", "\"%s\" over \"%s\": lit in rows %d and %d, no blank row between", texts[a], texts[b],
             l0, f1);
      if (touching(&f))
        fail("text above text", "\"%s\" over \"%s\": the lines touch", texts[a], texts[b]);
    }
}

/* What a cell of the LCD can hold: the digits, the HP-16C's letters, the minus. */
static const unsigned cells[17] = {0x3f, 0x06, 0x5b, 0x4f, 0x66, 0x6d, 0x7d, 0x07, 0x7f, 0x6f,
                                   0x77, 0x7c, 0x39, 0x5e, 0x79, 0x71, MINUS};

/* Every glyph at every possible column above every numeric cell. Verify
 * the entire composite, including the blank row and the lower comma tail. */
static void text_above_cells(int n) {
  const np_dm_mode mode = {false, 0, false};
  np_dm_line upper;
  for (int a = 0; a < n; a++)
    for (int pos = 0; pos < 14; pos++) {
      char label[NP_DM_TEXT];
      snprintf(label, sizeof label, "%s%*s", texts[a], 13 - pos, "");
      np_dm_text_line(&upper, label, true, NP_DM_ROW_TOP);
      np_dm_frame text = draw(&upper, NULL);
      for (int k = 1; k < NP_DM_CELLS; k++)
        for (int p = 0; p < 17; p++) {
          segment_bitmap_t display[NP_DM_CELLS] = {0};
          display[k] = cells[p] | COMMA;
          np_dm_line lower = line_of(display, &mode);
          np_dm_frame expected = text, number = draw(NULL, &lower);
          memcpy(&expected.row[NP_DM_ROW_BOTTOM], &number.row[NP_DM_ROW_CELLS],
                 8 * sizeof number.row[0]);
          np_dm_frame actual = draw(&upper, &lower);
          if (memcmp(&expected, &actual, sizeof actual))
            fail("text above cells", "%s in cell %d over %02x in cell %d", texts[a], pos, cells[p], k);
        }
    }
}

/* The calculator's own two lines are drawn by hand, so they keep the one contact their comma makes:
 * every cell content with and without a radix mark above every cell content; the upper
 * line's lit pixels in row 7 are next to the lower line's in row 8 exactly when a comma's
 * tail (the sixth column of its digit now, in the last cell too now)
 * meets the top row of the glyph in the cell below, diagonally. */
static void cells_above_cells(void) {
  const np_dm_mode mode = {false, 0, false};
  static const unsigned marks[3] = {0, PERIOD, COMMA};
  np_dm_line upper, lower;
  np_dm_frame f;
  for (int k = 1; k < NP_DM_CELLS; k++)
    for (int p = 0; p < 16; p++)
      for (int m = 0; m < 3; m++) {
        segment_bitmap_t above[NP_DM_CELLS] = {0};
        above[k] = cells[p] | marks[m];
        upper = line_of(above, &mode);
        for (int j = 1; j < NP_DM_CELLS; j++)
          for (int q = 0; q < 16; q++) {
            segment_bitmap_t below[NP_DM_CELLS] = {0};
            below[j] = cells[q];
            lower = line_of(below, &mode);
            f = draw(&upper, &lower);
            int tail = 5;                              /* the comma's tail, a column of its cell */
            unsigned top = np_dm_glyph[lower.cell[j].glyph][0];
            int contact = m == 2 && j == k && ((top >> tail | top >> (tail - 1)) & 1);
            if (contact != (touching(&f) != 0))
              fail("cells above cells", "%02x|%03x in cell %d over %02x in cell %d: %d contacts, %d expected",
                   cells[p], marks[m], k, cells[q], j, touching(&f), contact);
          }
      }
}

static void separation(void) {
  int n = font_texts();
  text_above_text(n);
  text_above_cells(n);
  cells_above_cells();
}

/* ---- every glyph against its cell in his sheets, column for column -------------------
 * A cell of his pixel font is six columns, the sixth blank between it and the next cell; a
 * digit cell of dotmatrix-voyager.png is the same, and a radix mark has a slot of two.  So
 * the column before a cell is the sixth of the cell before it.  The display gives a glyph
 * seven columns, its six and the one before (bit 6 of a row), and nine rows.  A lit pixel
 * of a blank column is one glyph's, and a sheet cannot say which: his are listed here.
 *   - The superscript minus (pixelfont cell 8.7) has its third pixel in its own sixth
 *     column.
 *   - The ellipsis (8.13) is three dots two columns apart, and the first is in the sixth
 *     column of the cell before it (8.12, the subscript j): all its source pixels are shifted a column right at display time.
 *   - The comma after 456 (dotmatrix-voyager) has its lower pixel in digit 6's sixth
 *     column; it is the comma of the table.
 * Every other glyph is the five columns of its cell, and any other pixel of a blank column
 * in his sheets fails here until it is given its owner.  Checked: each glyph alone in a
 * text, from the first digit cell and at the right edge; the digits, the period and the
 * comma as the cells of the lower line draw them; and that a character draws every glyph of
 * the table. */
typedef struct {
  const golden *sheet;          /* the sheet its cell is in; NULL: none */
  int x, y;                     /* the first column and the row of its cell there */
  int width;                    /* its columns of the cell: six, two for a mark's slot */
  bool sixth, before;           /* it has a pixel in the blank column after its cell, before it */
} glyph_cell;

static bool ink_at(const golden *g, int x, int y) {
  return x >= 0 && x < COLS && y >= 0 && y < g->rows && g->ink[y][x];
}

/* The glyph drawn at (x0, y0) is its cell, column for column, over the seven columns the
 * display gives it and its nine rows; when `alone`, nothing else is lit. */
static void check_cell(const char *what, const glyph_cell *c, const np_dm_frame *f, int x0, int y0,
                       bool alone) {
  int bad = 0, other = 0;
  for (int r = 0; r < NP_DM_GLYPH_ROWS; r++)
    for (int d = -1; d <= 5; d++) {
      bool own = d < 0 ? c->before : d < c->width && (d < 5 || c->sixth);
      bad += np_dm_dot(f, x0 + d, y0 + r) != (r < 8 && own && ink_at(c->sheet, c->x + d, c->y + r));
    }
  for (int y = 0; alone && y < NP_DM_ROWS; y++)
    for (int x = 0; x < COLS; x++)
      other += np_dm_dot(f, x, y) && (x < x0 - 1 || x > x0 + 5 || y < y0 || y >= y0 + NP_DM_GLYPH_ROWS);
  if (bad || other)
    fail(what, "%d pixels differ from its cell in his sheet and %d are lit outside it", bad, other);
}

static void font_cells(void) {
  golden pixel, number;
  load("pixelfont", &pixel, 64, 78);
  load("dotmatrix-voyager", &number, 16, 84);
  static const struct { int glyph, cell; } symbols[] = {
      {NP_DM_MINUS, 63}, {NP_DM_PLUS, 64}, {NP_DM_HASH, 65}, {NP_DM_SLASH, 67}, {NP_DM_SQRT, 68},
      {NP_DM_LEFT, 76}, {NP_DM_RIGHT, 75}, {NP_DM_LESS, 71},
      {NP_DM_GREATER, 72}, {NP_DM_EQUAL, 73}, {NP_DM_NOT_EQUAL, 74}, {NP_DM_GREATER_EQUAL, 70},
      {NP_DM_LESS_EQUAL, 69}, {NP_DM_DOWN, 77}, {NP_DM_UP, 78}, {NP_DM_EXCLAIM, 79},
      {NP_DM_PERCENT, 80}, {NP_DM_LEFT_PAREN, 81}, {NP_DM_RIGHT_PAREN, 82}, {NP_DM_SIGMA, 83},
      {NP_DM_PI, 84}, {NP_DM_DELTA, 85}, {NP_DM_PRIME, 86}, {NP_DM_QUERY, 87}, {NP_DM_DIVIDE, 88},
      {NP_DM_MULTIPLY, 89}, {NP_DM_INTEGRAL, 90}, {NP_DM_X_OVER_Y, 91}, {NP_DM_X_BAR, 92},
      {NP_DM_X_HAT, 93}, {NP_DM_Y_HAT, 94}, {NP_DM_EXCHANGE, 95}, {NP_DM_SUPER_2, 96},
      {NP_DM_SUPER_X, 97}, {NP_DM_SUPER_MINUS, 98}, {NP_DM_SUPER_1, 99}, {NP_DM_WINDOW_LEFT, 100},
      {NP_DM_WINDOW_RIGHT, 101}, {NP_DM_SUB_0, 102}, {NP_DM_SUB_J, 103}, {NP_DM_ELLIPSIS, 104}};
  glyph_cell cell[NP_DM_GLYPHS];
  for (int g = 0; g < NP_DM_GLYPHS; g++)
    cell[g] = (glyph_cell){NULL, 0, 0, 0, false, false};
  for (int i = 0; i < 26; i++) {   /* his letters: A-Z in cells 1-26 of the sheet, a-z in 27-52 */
    cell[NP_DM_A + i] = (glyph_cell){&pixel, i % 13 * 6, i / 13 * 8, 6, false, false};
    cell[NP_DM_LOWER_A + i] = (glyph_cell){&pixel, (26 + i) % 13 * 6, (26 + i) / 13 * 8, 6, false, false};
  }
  for (size_t i = 0; i < sizeof symbols / sizeof symbols[0]; i++)
    cell[symbols[i].glyph] = (glyph_cell){&pixel, (symbols[i].cell - 1) % 13 * 6,
                                          (symbols[i].cell - 1) / 13 * 8, 6, false, false};
  for (int d = 1; d <= 10; d++)   /* his digits: cells 1-10 of the first line */
    cell[d % 10] = (glyph_cell){&number, 6 + 8 * (d - 1), 0, 6, false, false};
  cell[NP_DM_PERIOD] = (glyph_cell){&number, 6 + 8 * 8 + 6, 0, 2, false, false};   /* the slot after 789 */
  cell[NP_DM_COMMA] = (glyph_cell){&number, 6 + 8 * 5 + 6, 0, 2, false, true};    /* the comma after 456 */
  cell[NP_DM_SUPER_MINUS].sixth = true;
  cell[NP_DM_ELLIPSIS].before = true;

  /* Every pixel of a blank column of his pixel font is one glyph's, a listed one: the glyph
   * of its own cell with `sixth`, or of the cell after it with `before`. */
  int at[8 * 13];
  for (int i = 0; i < 8 * 13; i++)
    at[i] = -1;
  for (int g = 0; g < NP_DM_GLYPHS; g++)
    if (cell[g].sheet == &pixel)
      at[cell[g].y / 8 * 13 + cell[g].x / 6] = g;
  for (int i = 0; i < 8 * 13; i++) {
    bool lit = false;
    for (int r = 0; r < 8; r++)
      lit |= ink_at(&pixel, i % 13 * 6 + 5, i / 13 * 8 + r);
    bool listed = at[i] >= 0 && cell[at[i]].sixth;
    bool next = i + 1 < 8 * 13 && at[i + 1] >= 0 && cell[at[i + 1]].before;
    if (lit ? !(listed || next) : listed || next)
      fail("pixel font", "cell %d.%d: %s", i / 13 + 1, i % 13 + 1,
           lit ? "a pixel in its blank column that no glyph is listed for"
               : "no pixel in its blank column for the glyph listed with one");
  }
  /* In his number sheet the one pixel of a blank column is digit 6's, the comma's. */
  if (!cell[NP_DM_COMMA].before || !ink_at(&number, 6 + 8 * 5 + 5, 7))
    fail("dotmatrix-voyager", "digit 6's sixth column does not hold the comma's lower pixel");
  for (int k = 0; k <= 10; k++)
    for (int r = 0; r < 8; r++)
      if (k != 6 && ink_at(&number, (k ? 6 + 8 * (k - 1) : 0) + 5, r))
        fail("dotmatrix-voyager", "cell %d row %d: a pixel in a blank column that no glyph is listed for", k, r);

  /* Each glyph alone in a text. */
  int n = font_texts(), glyphs[2];
  bool seen[NP_DM_GLYPHS] = {false};
  np_dm_line blank, line;
  np_dm_clear_line(&blank);
  for (int a = 0; a < n; a++) {
    np_dm_text_glyphs(texts[a], glyphs, 2);
    int g = glyphs[0];
    if (seen[g])
      continue;                   /* two characters select it: checked once */
    seen[g] = true;
    for (int right = 0; cell[g].sheet && right < 2; right++) {
      char what[40];
      snprintf(what, sizeof what, "\"%s\" %s", texts[a], right ? "at the right edge" : "from cell 1");
      np_dm_text_line(&line, texts[a], right, NP_DM_ROW_TOP);
      np_dm_frame f = draw(&line, &blank);
      int x0 = right ? NP_DM_TEXT_COLS - NP_DM_PITCH : NP_DM_PITCH;
      check_cell(what, &cell[g], &f, x0 + (g == NP_DM_ELLIPSIS), NP_DM_ROW_TOP, true);
    }
  }
  for (int g = 0; g < NP_DM_GLYPHS; g++)
    if (!seen[g])
      fail("font cells", "glyph %d of the table is drawn by no character", g);
  /* The digits, the period and the comma as the cells of the lower line draw them. */
  const np_dm_mode mode = {false, 0, false};
  for (int d = 1; d <= 10; d++) {
    segment_bitmap_t display[NP_DM_CELLS] = {0};
    display[d] = digit(d % 10);
    np_dm_line x = line_of(display, &mode);
    np_dm_frame f = draw(&blank, &x);
    char what[16];
    snprintf(what, sizeof what, "digit %d", d % 10);
    check_cell(what, &cell[d % 10], &f, 6 + 8 * (d - 1), NP_DM_ROW_CELLS, true);
  }
  segment_bitmap_t marked[NP_DM_CELLS] = {0};
  marked[9] = digit(9) | PERIOD;
  np_dm_line x = line_of(marked, &mode);
  np_dm_frame f = draw(&blank, &x);
  check_cell("the period after a digit", &cell[NP_DM_PERIOD], &f, 6 + 8 * 8 + 6, NP_DM_ROW_CELLS, false);
  memset(marked, 0, sizeof marked);
  marked[6] = digit(6) | COMMA;
  x = line_of(marked, &mode);
  f = draw(&blank, &x);
  check_cell("the comma after a digit", &cell[NP_DM_COMMA], &f, 6 + 8 * 5 + 6, NP_DM_ROW_CELLS, false);

}

/* Whole arithmetic: at two pixels a dot every dot is a 2x2 block and nothing is
 * half lit; one pixel a dot is the frame itself. */
static void paint(void) {
  const segment_bitmap_t one[11] = {0, 0, 0, 0, 0, 0, 0, 0, 0, 0, digit(1) | PERIOD};
  const np_dm_mode mode = {false, 0, false};
  np_dm_line x = line_of(one, &mode), y;
  np_dm_clear_line(&y);
  np_dm_frame f = draw(&y, &x);
  const uint32_t bg = 0xffa5af91u, fg = 0xff1c1d18u;
  enum { W = 2 * COLS, H = 2 * NP_DM_ROWS };
  static uint32_t pixels[W * H];
  for (size_t i = 0; i < sizeof pixels / sizeof pixels[0]; i++)
    pixels[i] = bg;
  np_dm_paint(&f, pixels, W, H, 0, 0, 2 * NP_DM_TEXT_COLS, 2 * NP_DM_STACK_ROWS, bg, fg);
  long lit = 0;
  for (int py = 0; py < H; py++)
    for (int px = 0; px < W; px++) {
      uint32_t c = pixels[py * W + px];
      if (c == fg) {
        lit++;
        if (!np_dm_dot(&f, px / 2, py / 2))
          fail("paint", "pixel (%d, %d) lit outside its dot", px, py);
      } else if (c != bg)
        fail("paint", "pixel (%d, %d) neither ink nor glass at two pixels a dot", px, py);
    }
  long dots = 0;
  for (int r = 0; r < NP_DM_ROWS; r++)
    dots += __builtin_popcountll(f.row[r][0]) + __builtin_popcountll(f.row[r][1]);
  if (lit != 4 * dots)
    fail("paint", "%ld pixels lit for %ld dots at two pixels a dot", lit, dots);
  np_dm_paint(&f, pixels, COLS, NP_DM_ROWS, 0, 0, NP_DM_TEXT_COLS, NP_DM_STACK_ROWS, bg, fg);
  for (int r = 0; r < NP_DM_ROWS; r++)
    for (int c = 0; c < COLS; c++)
      if (pixels[r * COLS + c] != (np_dm_dot(&f, c, r) ? fg : bg))
        fail("paint", "pixel (%d, %d) wrong at one pixel a dot", c, r);
}

int main(int argc, char **argv) {
  if (argc != 2) {
    fprintf(stderr, "usage: %s tests/dm-style\n", argv[0]);
    return 2;
  }
  dir = argv[1];
  numbers();
  words();
  errors();
  bases();
  hex_letters();
  text();
  separation();
  periods();
  font_cells();
  paint();
  if (failures) {
    printf("%d dm-display failures\n", failures);
    return 1;
  }
  printf("dm-display: PASS\n");
  return 0;
}
