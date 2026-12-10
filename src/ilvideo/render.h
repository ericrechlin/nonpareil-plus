/* SPDX-License-Identifier: GPL-2.0-or-later
 * Drawing the Large Screen into 0xAARRGGBB pixels: Emu71+'s FACE.C cell
 * painting (the glyph choice, inverse video and the cursors), with a choice
 * of fonts and ILVideo80's monitor glyphs. The calculator's own line is
 * a row of its own under the video interface's rows. */
#ifndef NP_ILVIDEO_RENDER_H
#define NP_ILVIDEO_RENDER_H
#include <stdbool.h>
#include <stdint.h>
#include "terminal.h"

/* The screen's font (doc/native/hp75.md): Spleen's bitmap (termfont.h),
   Terminus's (terminus_font.h), the calculator's own LCD dots (the line's
   lcd_font), or outlines drawn by a callback. A character the font lacks
   falls back, glyph by glyph, to Terminus's bitmap and then to the LCD's. */
typedef enum {
  NP_ILVIDEO_SPLEEN, NP_ILVIDEO_TERMINUS, NP_ILVIDEO_LCD, NP_ILVIDEO_OUTLINE
} np_ilvideo_font_kind;
typedef struct {
  np_ilvideo_font_kind kind;
  /* NP_ILVIDEO_OUTLINE: fill cover (w x h bytes, 0-255) with the Unicode
     character cp drawn in the cell; false if no font has it */
  bool (*outline)(void *ctx, uint32_t cp, int w, int h, uint8_t *cover);
  void *ctx;
} np_ilvideo_font;

typedef struct {
  uint32_t *pixels;
  int stride, width, height;     /* the whole bitmap, for clipping */
  int x, y, w, h;                /* the glass the grid fills */
  int cols, rows;                /* the grid: the screen's rows, then the line */
  uint32_t glass, ink;           /* the monitor */
  uint32_t line_paper, line_ink; /* the calculator's line, in its LCD colors */
  const np_ilvideo_font *font;   /* NULL: Spleen */
} np_ilvideo_canvas;

/* The text of the calculator's own line: up to cols characters; bit 7 of a
   character underlines it. cursor < 0 for none; insert_cursor draws it as the
   insert arrow, otherwise as an underline. */
typedef struct {
  const char *text;
  int length, cursor;
  bool insert_cursor;
  /* the calculator's own dot font for this line, NULL for the screen's:
     an apparent 5 x 9 matrix, rows 0-8, the leftmost dot in bit 4, row 8
     the underline row (the HP-75's, src/hp75/hp75_lcd_font.c) */
  const uint8_t (*lcd_font)[9];
  /* rows of key hints between the screen and the line, in a dimmer ink */
  int hint_rows;
  const char *hints[2];
} np_ilvideo_line;

void np_ilvideo_paint(const np_ilvideo_canvas *c, const Terminal *t,
                      const np_ilvideo_line *line, bool cursor_on);
#endif
