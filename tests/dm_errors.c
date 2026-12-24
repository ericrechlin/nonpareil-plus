/* SPDX-License-Identifier: GPL-2.0-or-later */
/* When a Voyager shows an error, the "DM Style" lower line keeps
 * "Error n" (or "Pr Error") and the upper line shows the name of that error on that model:
 * the text the reference gives it (tests/dm-style/
 * errors-<model>.txt, native/dm_errors.c), verbatim, left aligned from the first digit cell
 * in at most thirteen cells, a period taking no cell, every character drawn.
 *   - every entry of every table, on an LCD that spells the error as the calculators do
 *     (the word from cell 2 or 3, one digit or the HP-15C's two, "Pr" before it), gives
 *     "Error n" on the lower line and its own text on the upper one; each text is in
 *     characters the font has and fits the line, and its upper line is drawn exactly: every
 *     glyph in its cell, every period after the cell of its character, nothing else;
 *   - errors keyed on the emulated calculators, "Pr Error" at the first start and one
 *     error pressed on each model (in PRGM mode too), give the two lines, and the frame
 *     the app renders carries the name above the error and nothing else;
 *   - a number, "Running", a program line and the HP-16C's hexadecimal digits spell no
 *     error; an error the tables have not got clears the upper line.
 *   np-dm-errors-test build/all-calculators */
#include "dm_keys.h"
#include "dm_display.h"
#include "dm_errors.h"
#include "dm_font.h"
#include "firmware.h"
#include "stack_y.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

static int failures, checked;
#define CHECK(cond, ...)                                                        \
  do {                                                                         \
    if (!(cond)) {                                                             \
      fprintf(stderr, "FAIL %s:%d: %s: ", __FILE__, __LINE__, #cond);          \
      fprintf(stderr, __VA_ARGS__);                                             \
      fputc('\n', stderr);                                                      \
      failures++;                                                              \
    }                                                                          \
  } while (0)

#define WIDTH (NP_DM_COLS / NP_DM_PITCH)
#define E 0x79
#define R 0x50
#define O 0x5c
#define P 0x73
#define PR_ANN (1u << 17)

static const char *root;
static const struct { const char *model; np_dm_model dm; int word; } models[] = {
    {"10c", NP_DM_10C, 2}, {"11c", NP_DM_11C, 2}, {"12c", NP_DM_12C, 2},
    {"15c", NP_DM_15C, 3}, {"16c", NP_DM_16C, 3},
};
_Static_assert(NP_DM_16C - NP_DM_10C == NP_Y_16C - NP_Y_10C, "the model enumerations agree");

static void type(np_app *app, const int *codes) {
  for (size_t i = 0; codes[i]; i++)
    press(app, codes[i]);
}

static int cells_of(const char *text) {
  int glyphs[WIDTH];
  int n = np_dm_text_glyphs(text, glyphs, WIDTH);
  return n > WIDTH ? WIDTH : n;
}

/* The text fits a line from the first digit cell (thirteen cells), and the font has every
 * character of it (a space is a blank cell). */
static void check_text(const char *what, const char *text) {
  char words[NP_DM_TEXT];
  size_t w = 0;
  for (const char *p = text; *p && w < sizeof words - 1; p++)
    if (*p != ' ')
      words[w++] = *p;
  words[w] = 0;
  int glyphs[WIDTH];
  int n = np_dm_text_glyphs(text, glyphs, WIDTH);
  CHECK(n > 0 && n < WIDTH, "%s: \"%s\" is %d characters, a line from the first digit cell holds 1 to %d", what, text,
        n, WIDTH - 1);
  n = np_dm_text_glyphs(words, glyphs, WIDTH);
  for (int i = 0; i < n && i < WIDTH; i++)
    CHECK(glyphs[i] < NP_DM_GLYPHS, "%s: \"%s\" has a character the font has not got", what, text);
}

/* The two lines of an error and the frame they draw: a text on a line lies in its rows,
 * from the first digit cell as far as its characters go; no dot elsewhere; a blank pixel
 * row between the lines, so that no lit pixel of one is next to a lit pixel of the other. */
static void check_frame(const char *what, const np_dm_line *y, const np_dm_line *x, const np_dm_frame *frame) {
  for (int row = 0; row < NP_DM_ROWS; row++) {
    const np_dm_line *text = row < 8 ? y : x;
    int end = NP_DM_PITCH + NP_DM_PITCH * cells_of(text->text);
    for (int col = 0; col < NP_DM_COLS; col++)
      CHECK(!np_dm_dot(frame, col, row) || (col >= NP_DM_PITCH && col < end),
            "%s: a dot outside the text at column %d, row %d", what, col, row);
  }
  for (int col = 0; col < NP_DM_COLS; col++)
    CHECK(!np_dm_dot(frame, col, NP_DM_ROW_CELLS), "%s: row %d is not blank between the two lines (column %d)", what,
          NP_DM_ROW_CELLS, col);
}

/* Every character of a line's text is in the frame, in its cell: the i-th from the first
 * digit cell (a line that starts there) or from the right edge (one that ends there), each
 * dot where native/dm_font.h has it, and every period after the cell of the character
 * before it, with its two pixels.  A line from the first digit cell holds thirteen cells;
 * one more would be cut off at the edge, which this catches. */
static void check_drawn(const char *what, const np_dm_line *line, const np_dm_frame *frame) {
  int glyphs[WIDTH];
  bool period[WIDTH];
  int n = np_dm_text_cells(line->text, glyphs, period, WIDTH, false);
  int drawn = n > WIDTH ? WIDTH : n;
  for (int i = 0; i < drawn; i++) {
    int x0 = line->right ? NP_DM_TEXT_COLS - NP_DM_PITCH * (drawn - i) : NP_DM_PITCH * (i + 1);
    if (glyphs[i] < NP_DM_GLYPHS)
      for (int r = 0; r < NP_DM_GLYPH_ROWS; r++)
        for (int c = 0; c < 7; c++)
          if (np_dm_glyph[glyphs[i]][r] >> c & 1) {
            int x = x0 + (c == 6 ? -1 : c), y = (int)line->row + r;
            CHECK(x >= 0 && x < NP_DM_COLS && y >= 0 && y < NP_DM_ROWS && np_dm_dot(frame, x, y),
                  "%s: \"%s\": its %d. character is cut at (%d, %d)", what, line->text, i + 1, x, y);
          }
    for (int r = 5; period[i] && r <= 6; r++) {
      int x = x0 + NP_DM_PITCH - 1, y = (int)line->row + r;   /* the blank column after its character's cell */
      CHECK(x < NP_DM_COLS && np_dm_dot(frame, x, y), "%s: \"%s\": the period after its %d. character is cut at (%d, %d)",
            what, line->text, i + 1, x, y);
    }
  }
}

/* The upper line of an error is its text and nothing else: every pixel of the rows above
 * the blank one is a pixel of one of its glyphs or of one of its periods. */
static void check_upper_line(const char *what, const np_dm_line *line, const np_dm_frame *frame) {
  int glyphs[WIDTH];
  bool period[WIDTH];
  int n = np_dm_text_cells(line->text, glyphs, period, WIDTH, false);
  int bad = 0;
  for (int y = 0; y < NP_DM_ROW_CELLS; y++)
    for (int x = 0; x < NP_DM_COLS; x++) {
      bool lit = false;
      for (int i = 0; i < n && i < WIDTH && !lit; i++) {
        int gx = NP_DM_PITCH * (i + 1);            /* from the first digit cell */
        if (period[i] && x == gx + NP_DM_PITCH - 1 && (y == (int)line->row + 5 || y == (int)line->row + 6))
          lit = true;
        if (glyphs[i] < NP_DM_GLYPHS && x >= gx - 1 && x < gx + NP_DM_PITCH && y >= (int)line->row &&
            y < (int)line->row + NP_DM_GLYPH_ROWS)
          lit = lit || (np_dm_glyph[glyphs[i]][y - (int)line->row] >> (x == gx - 1 ? 6 : x - gx) & 1);
      }
      bad += lit != np_dm_dot(frame, x, y);
    }
  CHECK(bad == 0, "%s: \"%s\": %d pixels of its upper line differ from its text", what, line->text, bad);
}

/* The LCD of an error as the calculators spell it: "Error" from the model's cell, the
 * number after it with a blank cell before a single digit (as the 10C, the 11C and the
 * 15C leave it), the annunciators lit; for Pr Error, "Pr" two cells before a word that
 * starts at cell 6, and no number. */
static void spell(segment_bitmap_t display[NP_DM_CELLS], int word, int number) {
  static const unsigned error[5] = {E, R, R, O, R};
  static const unsigned digit[10] = {0x3f, 0x06, 0x5b, 0x4f, 0x66, 0x6d, 0x7d, 0x07, 0x7f, 0x6f};
  memset(display, 0, NP_DM_CELLS * sizeof display[0]);
  for (int i = 0; i < 5; i++)
    display[word + i] = error[i];
  if (number < 0) {
    display[word - 3] = P;
    display[word - 2] = R;
  } else {
    char digits[12];
    snprintf(digits, sizeof digits, "%d", number);
    size_t n = strlen(digits);
    for (size_t i = 0; i < n; i++) {
      int cell = word + 5 + (int)i + (n == 1);
      if (cell < NP_DM_CELLS)
        display[cell] = digit[digits[i] - '0'];
    }
  }
  display[10] |= PR_ANN;
}

/* The lines of the error on a display, and their frame. */
static void check_lines(const char *what, np_dm_model model, const segment_bitmap_t *display, int number,
                        const char *text) {
  np_dm_mode mode = {false, 0, false, model};
  np_dm_line x, y;
  np_dm_x_line(display, &mode, &x);
  char shown[24];
  if (number == NP_DM_PR_ERROR)
    strcpy(shown, "Pr Error");
  else if (number == NP_DM_ERROR_NO_NUMBER)
    strcpy(shown, "Error");
  else
    snprintf(shown, sizeof shown, "Error %d", number);
  CHECK(!strcmp(x.text, shown), "%s: the lower line is \"%s\", not \"%s\"", what, x.text, shown);
  CHECK(!x.right && x.row == NP_DM_ROW_BOTTOM, "%s: \"%s\" is not on the lower line from the first digit cell", what,
        x.text);
  np_dm_text_line(&y, "unchanged", false, NP_DM_ROW_TOP);
  CHECK(np_dm_error_line(display, model, &y), "%s: the display is not taken for an error", what);
  CHECK(!strcmp(y.text, text), "%s: the upper line is \"%s\", not \"%s\"", what, y.text, text);
  CHECK(!y.right && y.row == NP_DM_ROW_TOP, "%s: \"%s\" is not on the upper line from the first digit cell", what,
        y.text);
  if (*text)
    check_text(what, text);
  np_dm_frame frame;
  np_dm_draw(&y, &x, &frame);
  check_frame(what, &y, &x, &frame);
  check_drawn(what, &y, &frame);
  check_upper_line(what, &y, &frame);
  check_drawn(what, &x, &frame);
  checked++;
}

static void tables(void) {
  for (size_t m = 0; m < sizeof models / sizeof models[0]; m++) {
    const np_dm_error_table *table = &np_dm_errors[models[m].dm - 1];
    CHECK(table->count >= 8, "%s: %zu errors in the table", models[m].model, table->count);
    for (size_t i = 0; i < table->count; i++) {
      const np_dm_error *error = &table->error[i];
      char what[64];
      snprintf(what, sizeof what, "%s error %d", models[m].model, error->number);
      segment_bitmap_t display[NP_DM_CELLS];
      spell(display, error->number < 0 ? 6 : models[m].word, error->number);
      CHECK(np_dm_error_number(display) == error->number, "%s: the display reads as error %d", what,
            np_dm_error_number(display));
      CHECK(!strcmp(np_dm_error_text(models[m].dm, error->number), error->text),
            "%s: the lookup gives another text", what);
      check_lines(what, models[m].dm, display, error->number, error->text);
    }
    /* "Error" without a number, where another model puts its word. */
    segment_bitmap_t display[NP_DM_CELLS];
    spell(display, 6, 0);
    CHECK(np_dm_error_number(display) == NP_DM_ERROR_NO_NUMBER, "%s: \"Error\" without a number",
          models[m].model);
    check_lines("Error without a number", models[m].dm, display, NP_DM_ERROR_NO_NUMBER, "");
  }
  /* The tables are the models' own: the same error is not worded alike everywhere. */
  CHECK(strcmp(np_dm_error_text(NP_DM_10C, 3), np_dm_error_text(NP_DM_12C, 3)) != 0,
        "Error 3 reads alike on the 10C and the 12C");
  CHECK(np_dm_error_text(NP_DM_16C, 7) == NULL, "the HP-16C handbook has an Error 7");
  CHECK(np_dm_error_text(NP_DM_MODEL_NONE, 0) == NULL && np_dm_error_text(NP_DM_16C, 99) == NULL,
        "an unknown model or error has a text");
  segment_bitmap_t display[NP_DM_CELLS];
  spell(display, 3, 7);
  np_dm_line y;
  np_dm_text_line(&y, "left as it was", false, NP_DM_ROW_TOP);
  CHECK(np_dm_error_line(display, NP_DM_16C, &y), "Error 7 on the 16C is no error");
  CHECK(!y.text[0], "an error without a condition leaves its text on the upper line");
  np_dm_text_line(&y, "left as it was", false, NP_DM_ROW_TOP);
  CHECK(np_dm_error_line(display, NP_DM_MODEL_NONE, &y), "an error with no model is no error");
  CHECK(!y.text[0], "a model without tables leaves its text on the upper line");
}

/* Not errors: a number, Running, a program line, the hexadecimal digits of the HP-16C,
 * a negative exponent. */
static void no_errors(void) {
  const segment_bitmap_t number[NP_DM_CELLS] = {0, 0x0bf, 0x3f, 0x3f, 0x3f, 0x3f, 0, 0, 0, 0, 0};
  const segment_bitmap_t running[NP_DM_CELLS] = {0, 0, 0, 0, 0x21, 0x62, 0x23, 0x23, 0x02, 0x23, 0x6f};
  const segment_bitmap_t step[NP_DM_CELLS] = {0, 0x3f, 0x3f, 0x06, 0x40, 0x66, 0x1ed, 0x66, 0x1bf, 0x06, 0x06 | PR_ANN};
  const segment_bitmap_t hex[NP_DM_CELLS] = {0, 0, 0, 0, 0, 0, 0x79, 0x7c, 0x5e, 0x6f, 0x74};
  const segment_bitmap_t exponent[NP_DM_CELLS] = {0, 0x3f, 0x3f, 0x3f, 0x3f, 0x3f, 0x3f, 0x3f, 0x40, 0x3f, 0x3f};
  const segment_bitmap_t *displays[] = {number, running, step, hex, exponent};
  const char *names[] = {"a number", "Running", "a program line", "a hexadecimal number", "a negative exponent"};
  for (size_t i = 0; i < sizeof displays / sizeof displays[0]; i++) {
    np_dm_line y;
    np_dm_text_line(&y, "the Y register", false, NP_DM_ROW_TOP);
    CHECK(np_dm_error_number(displays[i]) == NP_DM_NO_ERROR, "%s is taken for error %d", names[i],
          np_dm_error_number(displays[i]));
    CHECK(!np_dm_error_line(displays[i], NP_DM_15C, &y), "%s is taken for an error", names[i]);
    CHECK(!strcmp(y.text, "the Y register"), "%s: the upper line was changed", names[i]);
  }
}

/* The error on the LCD of a running app: its lines and its frame. */
static void check_app(const char *what, np_app *app, np_dm_model model, int number, const char *text) {
  np_dm_line y, x;
  np_dm_mode mode;
  CHECK(np_stack_y_line(app, app->stack_y, &y, &mode), "%s: no sample of the calculator", what);
  CHECK(mode.model == model, "%s: the app reads the calculator as model %d", what, (int)mode.model);
  CHECK(np_dm_error_number(app->display) == number, "%s: the LCD shows error %d, not %d", what,
        np_dm_error_number(app->display), number);
  np_dm_x_line(app->display, &mode, &x);
  char shown[24];
  if (number == NP_DM_PR_ERROR)
    strcpy(shown, "Pr Error");
  else
    snprintf(shown, sizeof shown, "Error %d", number);
  CHECK(!strcmp(x.text, shown) && x.row == NP_DM_ROW_BOTTOM, "%s: the lower line is \"%s\" in row %d", what, x.text,
        x.row);
  CHECK(np_dm_error_line(app->display, model, &y) && !strcmp(y.text, text) && !y.right && y.row == NP_DM_ROW_TOP,
        "%s: the upper line is \"%s\", not \"%s\"", what, y.text, text);
  CHECK(np_render(app), "%s: nothing rendered", what);
  np_dm_frame expected;
  np_dm_draw(&y, &x, &expected);
  CHECK(memcmp(&expected, &app->dm_frame, sizeof expected) == 0, "%s: the frame differs from \"%s\" over the error",
        what, text);
  check_frame(what, &y, &x, &app->dm_frame);
  check_drawn(what, &y, &app->dm_frame);
  check_upper_line(what, &y, &app->dm_frame);
  check_drawn(what, &x, &app->dm_frame);
  checked++;
}

/* Errors keyed on the emulated calculators. */
static void emulated(void) {
  /* Keys that give an error on the model: Error 0 everywhere; then one of its own: the
   * statistics of the 10C and the 12C with nothing summed up, the flag beyond its flags on
   * the 11C and the 16C, the element of a matrix that is not on the 15C. */
  static const struct {
    int error0[3], other[4], number, prgm[3];
  } keys[] = {
      {{47, 15, 0}, {42, 47, 0}, 2, {0, 0, 0}},          /* the 10C has no flag or matrix error to press */
      {{47, 15, 0}, {43, 27, 38, 0}, 6, {43, 31, 0}},
      {{47, 10, 0}, {43, 47, 0}, 2, {0, 0, 0}},          /* the 12C: its statistics error is not one of PRGM mode's */
      {{47, 15, 0}, {45, 43, 11, 0}, 3, {0, 0, 0}},      /* the 15C: the element is a step of its own in PRGM mode */
      {{47, 10, 0}, {43, 27, 29, 0}, 1, {43, 31, 0}},
  };
  for (size_t m = 0; m < sizeof models / sizeof models[0]; m++) {
    char path[1024];
    const char *what = models[m].model;
    snprintf(path, sizeof path, "%s/%s-dmstyle/%s.kml", root, what, what);
    np_app *app = np_open(path);
    if (!app) {
      fprintf(stderr, "%s: %s\n", path, np_open_error());
      exit(1);
    }
    press(app, 41);               /* ON: a fresh calculator reports its lost Continuous Memory */
    /* "Pr Error" at the first start. */
    check_app(what, app, models[m].dm, NP_DM_PR_ERROR, np_dm_error_text(models[m].dm, NP_DM_PR_ERROR));
    press(app, 35);               /* any key clears it */
    CHECK(np_dm_error_number(app->display) == NP_DM_NO_ERROR, "%s: Pr Error stays after a key", what);
    type(app, keys[m].error0);
    check_app(what, app, models[m].dm, 0, np_dm_error_text(models[m].dm, 0));
    press(app, 35);
    CHECK(np_dm_error_number(app->display) == NP_DM_NO_ERROR, "%s: Error 0 stays after a key", what);
    type(app, keys[m].other);
    check_app(what, app, models[m].dm, keys[m].number, np_dm_error_text(models[m].dm, keys[m].number));
    press(app, 35);
    if (keys[m].prgm[0]) {        /* the same error while a program is being keyed in */
      type(app, keys[m].prgm);
      np_dm_line y;
      np_dm_mode mode;
      np_stack_y_line(app, app->stack_y, &y, &mode);
      CHECK(mode.program, "%s: not in PRGM mode", what);
      type(app, keys[m].other);
      check_app(what, app, models[m].dm, keys[m].number, np_dm_error_text(models[m].dm, keys[m].number));
    }
    np_close(app);
  }
}

int main(int argc, char **argv) {
  if (argc != 2) {
    fprintf(stderr, "usage: %s build/all-calculators\n", argv[0]);
    return 2;
  }
  root = argv[1];
  tables();
  no_errors();
  emulated();
  if (failures) {
    printf("%d dm-errors failures\n", failures);
    return 1;
  }
  printf("dm-errors: PASS (%d error displays)\n", checked);
  return 0;
}
