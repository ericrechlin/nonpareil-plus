/* SPDX-License-Identifier: GPL-2.0-or-later */
#ifndef NP_PAPER_RENDER_H
#define NP_PAPER_RENDER_H
#include "app.h"
/* Navy ink for the optional 1970s-style thermal paper. */
#define NP_PAPER_BLUE_RGB 0x000080u
enum { NP_PAPER_FEED_ROWS = 2, NP_PAPER_INK_ROWS = 8,
       NP_PAPER_SLOT_ROWS = NP_PAPER_FEED_ROWS + NP_PAPER_INK_ROWS };
/* In a printed slot, feed rows precede the eight stored ink bits. */
static inline bool np_paper_slot_ink(uint8_t column, unsigned row) {
  return row >= NP_PAPER_FEED_ROWS && row < NP_PAPER_SLOT_ROWS &&
         (column & (1u << (row - NP_PAPER_FEED_ROWS)));
}
/* How the roll is presented, on every surface and in every export:
   the paper feeds up one whole line before the
   first line prints, so the roll opens with one blank line - the lead - and
   every printed line then keeps its slot of two blank feed rows above its
   eight dot rows, ten dot rows a line. A roll row is counted from the top of
   the lead. The stored tape bytes are the ROM columns, untouched. */
enum { NP_PAPER_LEAD_ROWS = NP_PAPER_SLOT_ROWS };
/* Dot rows in the roll of `lines` printed lines, the lead included. */
static inline int np_paper_tape_rows(unsigned lines) {
  return NP_PAPER_LEAD_ROWS+(int)lines*NP_PAPER_SLOT_ROWS;
}
/* The first roll row of line `line`'s slot. */
static inline int np_paper_line_row(unsigned line) {
  return NP_PAPER_LEAD_ROWS+(int)line*NP_PAPER_SLOT_ROWS;
}
/* The first printed line whose slot can reach an image that shows the roll
   from (possibly fractional) row `first`: the line whose slot holds that
   row, or line 0 while the blank lead itself is at the top. */
static inline int np_paper_first_line(double first) {
  return first<=NP_PAPER_LEAD_ROWS?0:(int)(first/NP_PAPER_SLOT_ROWS)-1;
}
/* Full validation follows image loading, when key/switch sizes are known. */
bool np_paper_region_valid(const kml_t *k, int width, int height, bool controls);
void np_paper_render(np_app *app);
/* A paper_font_raster's result (app.h) from the printer font's coverage over lines first to
   first + lines - 1 (font: 255 full ink, NP_PAPER_WIDTH * samples columns by
   NP_PAPER_SLOT_ROWS * samples rows a line): the ROM dots stay wherever the font draws
   nothing (a line that is not text, a cell without a glyph), as the frontends' own paper
   has them. */
void np_paper_font_compose(const np_app *app, unsigned first, int lines, int samples,
                           const uint8_t *font, uint32_t *pixels);
void np_paper_art_free(np_face_printer *printer);
void np_paper_motion_reset(np_app *app);
void np_paper_line_arrived(np_app *app);
/* Wall time the carriage takes over one line: its ink appears, the paper
   feeds and it returns. The paper advance, held, repeats its click this
   often. */
#define NP_PAPER_CYCLE 0.55
void np_paper_tick(np_app *app, double seconds);
/* The end of the roll as dots, before any scaling: NP_PAPER_WIDTH columns
   by np_paper_dot_rows() rows (the whole paper window), 0xff202020 ink on
   0xfffffff8 paper. The last printed dot row is the bottom row (the top row
   may be partly cut off by the paper window).  np_paper_render maps exactly
   this image onto the skin's paper rectangle with nearest sampling;
   frontends that draw at a different resolution scale it themselves. */
int np_paper_dot_rows(const kml_t *k);
bool np_paper_dots(const np_app *app, uint32_t *out, int rows);

/* The growing paper: the paper on the face starts as the roll's
   blank lead line (10 dot rows) and grows by one line per printed line, its
   bottom edge fixed at the printer slot, until it fills the paper rectangle;
   then the oldest rows - the printed lines, and last the lead - scroll off
   the top.  Clearing resets it to the lead line.  The visible paper is the
   last np_paper_visible_dot_rows() rows of the roll;
   np_paper_visible_top() is the skin row, relative to the paper rectangle,
   where that visible part begins, and np_paper_visible_dots() fills the
   visible rows (top row first).  Frontends draw exactly that part, bottom
   anchored, and leave the rest of the rectangle to the face. */
int np_paper_visible_dot_rows(const np_app *app);
int np_paper_visible_top(const kml_t *k, int visible_rows);
bool np_printed_paper_at(const np_app *app, int x, int y);
bool np_paper_visible_dots(const np_app *app, uint32_t *out, int visible_rows);
#endif
