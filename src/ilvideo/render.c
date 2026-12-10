/* SPDX-License-Identifier: GPL-2.0-or-later
 * The Large Screen's cells: render.h. After Emu71+'s FACE.C (FaceTermGlyph
 * and its cell loop), GPL-2.0-or-later. The glyphs it draws are data under
 * their own licenses: termfont.h and spleen_extra.h (Spleen, BSD-2-Clause),
 * roman8_glyphs.h and terminus_font.h (Terminus, OFL-1.1); outlines come
 * from the canvas's font callback. */
#include "render.h"
#include <stdlib.h>
#include <string.h>
#include "termfont.h"
#include "monitor_glyphs.h"
#include "roman8_glyphs.h"
#include "terminus_font.h"
#include "spleen_extra.h"
#include "char_unicode.h"

enum { SAMPLES = 4 }; /* samples per pixel axis, as Emu71+'s TERM_SAMPLES */

/* What a cell shows: an outline character (cp, with cp2 drawn over it, as
   x under a macron makes x-bar) when the font is outlines and has it, else
   the bitmap: 16 rows of 8 pixels, or the LCD's 9 rows of dots. */
typedef struct {
  uint32_t cp, cp2;
  const unsigned char *bits;
  int rows;
  unsigned char dots[9];
} look;

static np_ilvideo_font_kind kind_of(const np_ilvideo_canvas *c, const np_ilvideo_line *line)
{
  np_ilvideo_font_kind k = c->font ? c->font->kind : NP_ILVIDEO_SPLEEN;
  if (k == NP_ILVIDEO_LCD && !(line && line->lcd_font))
    k = NP_ILVIDEO_SPLEEN;
  if (k == NP_ILVIDEO_OUTLINE && !c->font->outline)
    k = NP_ILVIDEO_SPLEEN;
  return k;
}

static void bitmap(look *g, const unsigned char *bits)
{
  g->bits = bits;
  g->rows = TERMFONT_HEIGHT;
}

/* the LCD's dots: each a column of the cell's 8 and a ninth of its height,
   the 5 columns centered; the underline is the font's row 8, below the
   descender row 7 */
static void dots(look *g, const uint8_t *f, bool underline)
{
  for (int r = 0; r < 9; r++)
    g->dots[r] = (unsigned char)((f[r] | (r == 8 && underline ? 0x1f : 0)) << 2);
  g->bits = g->dots;
  g->rows = 9;
}

/* the insert cursor's left arrow */
static void arrow(look *g, np_ilvideo_font_kind k, const np_ilvideo_line *line)
{
  if (k == NP_ILVIDEO_LCD)
    dots(g, line->lcd_font[3], false); /* the HP-75's own left arrow */
  else if (k == NP_ILVIDEO_TERMINUS)
    bitmap(g, terminusHp75[3]);
  else
    bitmap(g, byTermExtra[TERMFONT_ARROW]);
  if (k == NP_ILVIDEO_OUTLINE)
    g->cp = 0x2190;
}

/* FaceTermGlyph: a character of the screen (or of the key hints) */
static void screen_look(look *g, np_ilvideo_font_kind k, const np_ilvideo_line *line, int ch)
{
  memset(g, 0, sizeof *g);
  if (ch >= 0 && ch < 32) {
    bitmap(g, monitorGlyphs[ch]); /* ILVideo80's control-code pictures, in every font */
  } else if (ch >= TERMFONT_FIRST && ch < TERMFONT_FIRST + TERMFONT_COUNT) {
    if (k == NP_ILVIDEO_LCD)
      dots(g, line->lcd_font[ch == '~' ? 8 : ch], false); /* the HP-75's ~ is its 8 */
    else
      bitmap(g, k == NP_ILVIDEO_TERMINUS ? terminusGlyphs[ch - 32] : byTermFont[ch - TERMFONT_FIRST]);
    if (k == NP_ILVIDEO_OUTLINE)
      g->cp = (uint32_t)ch;
  } else if (ch >= ROMAN8_FIRST && ch < 256) { /* Roman-8 mode (ESC j) only */
    int i = ch - ROMAN8_FIRST;
    bitmap(g, k == NP_ILVIDEO_SPLEEN && !ROMAN8_SPLEEN_MISSING(ch) ? spleenRoman8[i] : roman8Glyphs[i]);
    if (k == NP_ILVIDEO_OUTLINE)
      g->cp = roman8Unicode[i];
  }
}

/* a character of the calculator's own line (its LCD's character set) */
static void line_look(look *g, np_ilvideo_font_kind k, const np_ilvideo_line *line, int ch,
                      bool underline)
{
  if (!line->lcd_font) {
    screen_look(g, k, line, ch & 127);
    return;
  }
  memset(g, 0, sizeof *g);
  ch &= 127;
  if (ch >= 32 && ch < 126 && k != NP_ILVIDEO_LCD) {
    screen_look(g, k, line, ch);
    return;
  }
  /* the LCD's own characters 0-31 in the font when it has them (x-bar is x
     under a macron); otherwise, and for its 126 and 127, the LCD's dots */
  if (ch < 32 && k != NP_ILVIDEO_LCD) {
    uint32_t bit = 1u << ch;
    if (k == NP_ILVIDEO_SPLEEN && (SPLEEN_HP75_HAVE & bit))
      bitmap(g, spleenHp75[ch]);
    else if (TERMINUS_HP75_HAVE & bit)
      bitmap(g, terminusHp75[ch]);
    if (k == NP_ILVIDEO_OUTLINE) {
      g->cp = ch == 2 ? 'x' : hp75Unicode[ch];
      g->cp2 = ch == 2 ? 0xAF : 0;
    }
    if (g->bits)
      return;
  }
  dots(g, line->lcd_font[ch], underline);
}

static uint32_t mix(uint32_t a, uint32_t b, int num, int den)
{
  uint32_t out = 0xff000000u;
  for (int sh = 0; sh < 24; sh += 8) {
    int ca = (a >> sh) & 255, cb = (b >> sh) & 255;
    out |= (uint32_t)((ca * (den - num) + cb * num + den / 2) / den) << sh;
  }
  return out;
}

/* one cell, the glyph's coverage of each pixel blending paper and ink: g has
   gh rows of 8 dots (the terminal font's 16, or the LCD's 9) */
static void cell_rows(const np_ilvideo_canvas *c, int x0, int y0, int x1, int y1,
                      const unsigned char *g, int gh, uint32_t paper, uint32_t ink, bool underline)
{
  int cw = x1 - x0, ch = y1 - y0;
  if (cw <= 0 || ch <= 0)
    return;
  for (int y = y0; y < y1; y++) {
    if (y < 0 || y >= c->height)
      continue;
    uint32_t *row = c->pixels + (size_t)y * c->stride;
    for (int x = x0; x < x1; x++) {
      if (x < 0 || x >= c->width)
        continue;
      int cover = 0;
      if (g || underline)
        for (int b = 0; b < SAMPLES; b++) {
          int sy = (int)(((long long)(2 * ((y - y0) * SAMPLES + b) + 1) * gh) /
                         (2LL * ch * SAMPLES));
          if (sy >= gh)
            sy = gh - 1;
          unsigned char bits = g ? g[sy] : 0;
          if (underline && sy == gh - 2)
            bits = 0xff;
          for (int a = 0; a < SAMPLES; a++) {
            int sx = (int)(((long long)(2 * ((x - x0) * SAMPLES + a) + 1) * TERMFONT_WIDTH) /
                           (2LL * cw * SAMPLES));
            if (sx >= TERMFONT_WIDTH)
              sx = TERMFONT_WIDTH - 1;
            cover += (bits >> (7 - sx)) & 1;
          }
        }
      row[x] = cover ? mix(paper, ink, cover, SAMPLES * SAMPLES) : paper;
    }
  }
}

/* a cell from an outline's coverage; the underline is the bitmap's row 14
   of 16 */
static void cell_cover(const np_ilvideo_canvas *c, int x0, int y0, int x1, int y1,
                       const uint8_t *cover, uint32_t paper, uint32_t ink, bool underline)
{
  int cw = x1 - x0, ch = y1 - y0, thick = ch / 16 > 1 ? ch / 16 : 1, under = ch * 14 / 16;
  for (int y = y0; y < y1; y++) {
    if (y < 0 || y >= c->height)
      continue;
    uint32_t *row = c->pixels + (size_t)y * c->stride;
    const uint8_t *in = cover + (size_t)(y - y0) * (size_t)cw;
    bool line = underline && y - y0 >= under && y - y0 < under + thick;
    for (int x = x0; x < x1; x++) {
      if (x < 0 || x >= c->width)
        continue;
      int a = line ? 255 : in[x - x0];
      row[x] = a ? mix(paper, ink, a, 255) : paper;
    }
  }
}

/* the cell buffers for outlines, two for a character drawn over another */
typedef struct {
  uint8_t *a, *b;
} covers;

static void cell(const np_ilvideo_canvas *c, const covers *cv, int x0, int y0, int x1, int y1,
                 const look *g, uint32_t paper, uint32_t ink, bool underline)
{
  int w = x1 - x0, h = y1 - y0;
  const np_ilvideo_font *f = c->font;
  if (g->cp && cv->a && w > 0 && h > 0 && f && f->kind == NP_ILVIDEO_OUTLINE && f->outline &&
      f->outline(f->ctx, g->cp, w, h, cv->a)) {
    if (g->cp2 && f->outline(f->ctx, g->cp2, w, h, cv->b))
      for (size_t i = 0, n = (size_t)w * (size_t)h; i < n; i++)
        if (cv->b[i] > cv->a[i])
          cv->a[i] = cv->b[i];
    cell_cover(c, x0, y0, x1, y1, cv->a, paper, ink, underline);
    return;
  }
  /* the LCD's dots carry their underline in row 8 */
  cell_rows(c, x0, y0, x1, y1, g->bits, g->bits ? g->rows : TERMFONT_HEIGHT, paper, ink,
            underline && !(g->bits && g->rows == 9));
}

void np_ilvideo_paint(const np_ilvideo_canvas *c, const Terminal *t,
                      const np_ilvideo_line *line, bool cursor_on)
{
  if (!c->pixels || c->cols <= 0 || c->rows <= 0 || c->w <= 0 || c->h <= 0)
    return;
  np_ilvideo_font_kind k = kind_of(c, line);
  covers cv = {NULL, NULL};
  if (k == NP_ILVIDEO_OUTLINE) {
    size_t n = (size_t)(c->w / c->cols + 2) * (size_t)(c->h / c->rows + 2);
    cv.a = malloc(n);
    cv.b = malloc(n);
    if (!cv.a || !cv.b) {
      free(cv.a);
      free(cv.b);
      cv.a = cv.b = NULL;
    }
  }
  int hint_rows = line && line->hint_rows > 0 ? (line->hint_rows > 2 ? 2 : line->hint_rows) : 0;
  int screen_rows = line ? c->rows - 1 - hint_rows : c->rows;
  uint32_t hint_ink = mix(c->glass, c->ink, 2, 3);
  look g;
  for (int cy = 0; cy < c->rows; cy++) {
    int top = c->y + cy * c->h / c->rows, bottom = c->y + (cy + 1) * c->h / c->rows;
    bool own = cy >= c->rows - 1 && line;
    for (int cx = 0; cx < c->cols; cx++) {
      int left = c->x + cx * c->w / c->cols, right = c->x + (cx + 1) * c->w / c->cols;
      if (!own && cy >= screen_rows) {
        const char *h = line->hints[cy - screen_rows];
        int ch = h && cx < (int)strlen(h) ? (unsigned char)h[cx] : ' ';
        screen_look(&g, k, line, ch & 127);
        cell(c, &cv, left, top, right, bottom, &g, c->glass, hint_ink, false);
        continue;
      }
      if (own) {
        int ch = cx < line->length ? (unsigned char)line->text[cx] : ' ';
        bool cursor = cursor_on && cx == line->cursor;
        bool underline = (ch & 128) || (cursor && !line->insert_cursor);
        if (k == NP_ILVIDEO_LCD) {
          /* The cursor flashes in place of the character, as on the LCD: the
             font's 127 (replace) or 126 (insert). */
          if (cursor) {
            ch = line->insert_cursor ? 126 : 127;
            underline = false;
          }
          memset(&g, 0, sizeof g);
          dots(&g, line->lcd_font[ch & 127], underline);
        } else if (cursor && line->insert_cursor) {
          memset(&g, 0, sizeof g);
          arrow(&g, k, line);
        } else
          line_look(&g, k, line, ch, underline);
        cell(c, &cv, left, top, right, bottom, &g, c->line_paper, c->line_ink, underline);
        continue;
      }
      int ch = t && cy < t->rows && cx < t->cols ? TerminalRow(t, cy)[cx] : ' ';
      bool roman8 = t && t->roman8, insert = t && t->insert;
      bool cursor = t && t->cursorOn && cursor_on && cx == t->x && cy == t->y;
      bool reverse = (ch == 127 || (!roman8 && ch >= 128 && ch < 255)) ^ (cursor && !insert);
      screen_look(&g, k, line, roman8 ? ch : ch & 127);
      if (cursor && insert) {
        memset(&g, 0, sizeof g);
        arrow(&g, k, line);
      }
      cell(c, &cv, left, top, right, bottom, &g, reverse ? c->ink : c->glass,
           reverse ? c->glass : c->ink, false);
    }
  }
  free(cv.a);
  free(cv.b);
}
