/* SPDX-License-Identifier: GPL-2.0-or-later */
#ifndef NP_DM_DISPLAY_H
#define NP_DM_DISPLAY_H
/* The "DM Style" Voyager display: based on Eric Rechlin's 84x16 reference
 * (doc/native/dm-style.md).  Each 8-px line
 * is a sign cell (6 px), ten 6x8 digit cells and a 2-px punctuation slot after every
 * digit but the last.  The lower line is the calculator's own display, cell for cell:
 * the segments of its LCD in the glyphs of native/dm_font.h, which tools/dm_font.py
 * reads from the images.  A line of words is text in the font, a character every
 * 6 px.  The upper line is the Y register (native/stack_y.h), or the text that
 * explains the lower line: the name of a program step, the condition of an error. */
#include <stdbool.h>
#include <stdint.h>
#include "core.h"              /* segment_bitmap_t */

#define NP_DM_TEXT_COLS 84      /* fourteen text cells, at their original positions */
#define NP_DM_COLS (NP_DM_TEXT_COLS + 1)  /* the trailing radix mark of a full number */
#define NP_DM_STACK_ROWS 16     /* two original eight-row numeric lines */
#define NP_DM_ROWS (NP_DM_STACK_ROWS + 1)
#define NP_DM_CELLS 11          /* the sign cell and the ten digit cells of a Voyager LCD */
#define NP_DM_PITCH 6           /* the width of a character cell of a line of text */
#define NP_DM_TEXT 128          /* the UTF-8 text a line holds */
enum { NP_DM_BLANK = 256,       /* nothing */
       NP_DM_SEGMENTS };        /* a segment pattern the font has not got: drawn as its seven segments */
enum { NP_DM_MARK_NONE, NP_DM_MARK_PERIOD, NP_DM_MARK_COMMA };
/* The rows a line starts on.  the sheets fix the lines of the calculator's cells: the
 * upper one's glyphs in rows 0-6 and its comma's tail in row 7, the lower one in rows
 * 8-14; in his font a descender takes the eighth row of its cell, so the upper line's
 * descenders hang in row 7.  A word on the lower line sits one row lower, in rows 9-15,
 * so that a blank row separates it from them. */
enum { NP_DM_ROW_TOP = 0,
       NP_DM_ROW_MIDDLE = 4,     /* "Running" across the middle rows, as drawn */
       NP_DM_ROW_CELLS = 8,      /* the calculator's cells: the lower line */
       NP_DM_ROW_BOTTOM = 9 };   /* lower line beneath a word, after the separator */

typedef struct {
  unsigned glyph;               /* an NP_DM_ glyph, NP_DM_BLANK or NP_DM_SEGMENTS */
  unsigned segments;            /* NP_DM_SEGMENTS: the cell's segments, a in bit 0 */
  unsigned mark;                /* NP_DM_MARK_ */
} np_dm_cell;

typedef struct {
  np_dm_cell cell[NP_DM_CELLS]; /* the sign cell, then digit cells 1-10 */
  char text[NP_DM_TEXT];        /* words instead of the cells: UTF-8, empty for a number or a blank line */
  bool step_name;               /* program punctuation occupies centered cells */
  bool right;                   /* the text ends at the right edge of the display; else it starts in cell 1 */
  unsigned row;                 /* NP_DM_ROW_: the display row the text's first row is on */
} np_dm_line;

/* What the calculator is set to, as far as the dot matrix shows it. */
typedef enum { NP_DM_MODEL_NONE = 0, NP_DM_10C, NP_DM_11C, NP_DM_12C, NP_DM_15C, NP_DM_16C } np_dm_model;
typedef struct {
  bool integer;                 /* an HP-16C integer mode: the number takes digit cells 1-8, the base marker cell 10 */
  unsigned base;                /* then NP_DM_LOWER_H, NP_DM_LOWER_B, NP_DM_LOWER_O or NP_DM_LOWER_D */
  bool program;                 /* PRGM mode */
  np_dm_model model;            /* for the names of its program steps and its error conditions */
} np_dm_mode;

typedef struct { uint64_t row[NP_DM_ROWS][2]; } np_dm_frame;   /* bit x of row[y][x / 64]: dot (x, y) is lit */

enum { NP_DM_NO_ERROR = -2,          /* the display shows no error */
       NP_DM_PR_ERROR = -1,          /* "Pr Error" */
       NP_DM_ERROR_NO_NUMBER = -3 }; /* "Error" without a number after it */
/* The error on the LCD: the number after "Error": the first digit
 * after the word, blank cells skipped, and a second right after it (the HP-15C has 10 and
 * 11); else an NP_DM_ value. */
int np_dm_error_number(const segment_bitmap_t display[NP_DM_CELLS]);
/* The upper line over an error on the lower one: the text the reference gives for that
 * error on that model (native/dm_errors.h), left aligned from the first digit cell, at most
 * thirteen cells; a blank line when the tables have not got it.  False, and `y` unchanged,
 * when the display shows no error. */
bool np_dm_error_line(const segment_bitmap_t display[NP_DM_CELLS], np_dm_model model, np_dm_line *y);

static inline bool np_dm_dot(const np_dm_frame *frame, int x, int y) {
  return (unsigned)x < NP_DM_COLS && (unsigned)y < NP_DM_ROWS &&
         (frame->row[y][x >> 6] >> (x & 63) & 1);
}
static inline void np_dm_light(np_dm_frame *frame, int x, int y) {
  frame->row[y][x >> 6] |= (uint64_t)1 << (x & 63);
}

/* The character cells of the UTF-8 text: their count; the glyph of each of the first `max`
 * goes to glyphs, and whether a period follows it to periods (which may be NULL).  A
 * character the font has not got is NP_DM_BLANK.  A period takes no cell: it belongs to
 * the cell of the character before it and is drawn after it, between the cells; a period
 * with no character before it takes a cell. With separate_marks, each mark takes a cell. */
int np_dm_text_cells(const char *text, int *glyphs, bool *periods, int max, bool separate_marks);
/* The cells of the text, without the periods. */
int np_dm_text_glyphs(const char *text, int *glyphs, int max);
/* The glyph of one Unicode character, NP_DM_BLANK when the font has not got it. */
int np_dm_character_glyph(uint32_t codepoint);

/* A line with nothing in it. */
void np_dm_clear_line(np_dm_line *line);
/* A line of text: at most the first NP_DM_TEXT - 1 bytes.  Drawn from the first digit
 * cell (thirteen cells) or, right aligned, to the right edge (fourteen). */
void np_dm_text_line(np_dm_line *line, const char *text, bool right, unsigned row);
/* The glyph for the HP-16C integer suffix cell, or NP_DM_BLANK. */
unsigned np_dm_base_marker(segment_bitmap_t cell);
/* The calculator's own display (its 11 cells) as a line. */
void np_dm_x_line(const segment_bitmap_t display[NP_DM_CELLS], const np_dm_mode *mode,
                  np_dm_line *line);
/* The keycodes of the program line on the LCD as its display shows them after the line
 * number and its dash: a token a key (a digit, a letter of the HP-16C, two digits, or
 * ".n"), tokens separated by one space; "" for line 000.  False if the display is not
 * a program line. */
bool np_dm_step_codes(const segment_bitmap_t display[NP_DM_CELLS], char *codes, size_t size);
/* The name of the step with these keycodes on a model (native/dm_steps.h), "Program Top"
 * for a line without keycodes, NULL if the tables have not the keycodes. */
const char *np_dm_step_name(np_dm_model model, const char *codes);
/* The upper line above a program line on the lower one: the step's
 * name, right aligned; "Program Top" over line 000, nothing over the blank line after the
 * last step.  Read from the LCD alone, so it holds in RUN mode too, while a held R/S shows
 * the lines it runs.  False, and `y` unchanged, when the display is no program line. */
bool np_dm_step_line(const segment_bitmap_t display[NP_DM_CELLS], np_dm_model model,
                     np_dm_line *y);
/* Y above X. Numeric rows retain their original spacing. A word above the
 * keycodes has all eight rows, followed by a blank row and eight keycode rows.
 * "Running" occupies the middle of the display on its own. */
void np_dm_draw(const np_dm_line *y, const np_dm_line *x, np_dm_frame *frame);
/* Pixel extents including the extra column and row, at the original dot pitch. */
static inline int np_dm_painted_width(int w) { return w + (w + NP_DM_TEXT_COLS - 1) / NP_DM_TEXT_COLS; }
static inline int np_dm_painted_height(int h) { return h + (h + NP_DM_STACK_ROWS - 1) / NP_DM_STACK_ROWS; }

/* Paint at (x, y), with w and h the pixel size of the original 84x16 grid. A dot's share of
 * a pixel is its coverage, in whole arithmetic, so every platform draws the same pixels. */
void np_dm_paint(const np_dm_frame *frame, uint32_t *pixels, int width, int height,
                 int x, int y, int w, int h, uint32_t bg, uint32_t fg);
#endif
