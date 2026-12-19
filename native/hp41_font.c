/* SPDX-License-Identifier: GPL-2.0-or-later */
/* The HP-41's display in conventional lettering: hp41_font.h. */
#include "hp41_font.h"
#include "app.h"
#include "calcdef.h"
#include "platform.h"
#include "display.h"
#include "segment_coverage.h"
#include <math.h>
#include <stdlib.h>
#include <string.h>
#ifndef NP_LITE_CORE
#include "hp75_screen_fonts.h"
#endif

/* src/coconut_lcd.h, whose headers cannot be included twice. */
int coconut_lcd_code(struct sim_t *sim, int position);

static int chosen;

const char *np_hp41_font_name(int font) {
#ifndef NP_LITE_CORE
  static const int scalable[] = {NP_HP75_FONT_INCONSOLATA, NP_HP75_FONT_JETBRAINS,
                                 NP_HP75_FONT_CODE};
  if (font >= 1 && font <= 3)
    return np_hp75_screen_font_name(scalable[font - 1]);
#endif
  return font ? NULL : "HP-41";
}

int np_hp41_font_find(const char *name) {
  for (int i = 0; name && np_hp41_font_name(i); i++)
    if (!strcmp(name, np_hp41_font_name(i)))
      return i;
  return -1;
}

int np_hp41_font(void) { return chosen; }

void np_hp41_set_font(np_app *a, int font) {
  if (font < 0 || !np_hp41_font_name(font))
    return;
  chosen = font;
  if (a)
    a->dirty = true;
}

#ifndef NP_LITE_CORE
/* The character of each of the display's codes (ncd/41c, chargen coconut_lcd_0):
 * the capitals and ASCII's punctuation, then the lower case, Greek and the signs. */
static uint32_t character(unsigned code) {
  static const uint16_t high[] = {          /* 0x40 to 0x5f; 0: no character stands for it */
      0x22a2, 'a',    'b',    'c',    'd',    'e',    0x203e, 0x22a4,  /* 40 */
      0,      0,      0,      0,      0x00b5, 0x2260, 0x03a3, 0x2221,  /* 48 */
      0x03c0, 0x03b1, 0x03b2, 0x03b3, 0,      0x03c3, 0x203e, 0x0393,  /* 50 */
      0,      0,      0,      0,      0x00b5, 0x2260, 0x03bb, 0x2221}; /* 58 */
  if (code == 0x1e)
    return 0x2191;                          /* the up arrow */
  if (code < 0x20)
    return code + 0x40;                     /* @, A to Z, [ \ ] _ */
  if (code == 0x2c || code == 0x2e || code == 0x3a)
    return 0;                               /* the geese, and every segment lit */
  if (code < 0x40)
    return code;
  if (code < 0x60)
    return high[code - 0x40];
  if (code == 0x7c)
    return 0x0394;
  if (code == 0x7e)
    return 0x03a3;
  if (code == 0x7f)
    return 0x22a2;
  return code == 0x60 ? 0x22a4 : code;      /* the rest are ASCII's */
}

static int face_of(void) {
  static const int scalable[] = {NP_HP75_FONT_INCONSOLATA, NP_HP75_FONT_JETBRAINS,
                                 NP_HP75_FONT_CODE};
  return scalable[chosen - 1];
}

/* A font's capitals in a tall box: how high they stand, where their baseline is
 * and how wide a cell the font sets, all as fractions of the box's height. */
typedef struct {
  double cap, base, advance;
} proportions;

static const proportions *measured(void) {
  enum { BOX = 128 };
  static proportions of[3];
  proportions *p = &of[chosen - 1];
  if (p->cap > 0)
    return p;
  uint8_t *cover = malloc((size_t)BOX * BOX);
  if (cover && np_hp75_screen_outline((void *)(intptr_t)face_of(), 'H', BOX, BOX, cover)) {
    int top = BOX, bottom = 0, left = BOX, right = 0;
    for (int y = 0; y < BOX; y++)
      for (int x = 0; x < BOX; x++)
        if (cover[y * BOX + x] >= 128) {
          if (y < top) top = y;
          if (y >= bottom) bottom = y + 1;
          if (x < left) left = x;
          if (x >= right) right = x + 1;
        }
    if (bottom > top) {
      p->base = (double)bottom / BOX;
      p->advance = (double)(right - left) / BOX * 1.25;  /* H fills four fifths of it */
      p->cap = (double)(bottom - top) / BOX;
    }
  }
  free(cover);
  return p->cap > 0 ? p : NULL;
}

static void blend(np_app *a, const uint8_t *cover, int x, int y, int w, int h, uint32_t fg) {
  for (int cy = 0; cy < h; cy++)
    for (int cx = 0; cx < w; cx++) {
      int px = x + cx, py = y + cy;
      if (cover[cy * w + cx] && px >= 0 && py >= 0 && px < a->width && py < a->height) {
        uint32_t *at = &a->pixels[py * a->width + px];
        *at = np_segment_coverage_blend(*at, fg, cover[cy * w + cx]);
      }
    }
}

/* The characters the fonts lack, as strokes (x0 y0 x1 y1) in the capitals' box. */
static const struct {
  uint16_t cp;
  uint8_t count;
  float line[4][4];
} strokes[] = {
    {0x2191, 3, {{.5f, 1, .5f, 0}, {.5f, 0, .1f, .34f}, {.5f, 0, .9f, .34f}}},      /* up arrow */
    {0x22a4, 2, {{.12f, .02f, .88f, .02f}, {.5f, .02f, .5f, .5f}}},                 /* the text mark */
    {0x203e, 1, {{.05f, 0, .95f, 0}}},                                              /* overline */
    {0x2221, 4, {{0, 1, 1, 1}, {0, 1, .85f, .1f}, {.52f, .46f, .66f, .7f}, {.66f, .7f, .64f, 1}}},
    {0x03b3, 3, {{.08f, .2f, .5f, .72f}, {.92f, .2f, .5f, .72f}, {.5f, .72f, .5f, 1.15f}}}};

static void stroke(uint8_t *cover, int w, int h, double x0, double y0, double x1, double y1,
                   double half) {
  double dx = x1 - x0, dy = y1 - y0, length = dx * dx + dy * dy;
  for (int y = 0; y < h; y++)
    for (int x = 0; x < w; x++) {
      double px = x + 0.5 - x0, py = y + 0.5 - y0;
      double t = length > 0 ? fmax(0, fmin(1, (px * dx + py * dy) / length)) : 0;
      double ink = fmax(0, fmin(1, half + 0.5 - hypot(px - t * dx, py - t * dy)));
      if (ink * 255 > cover[y * w + x])
        cover[y * w + x] = (uint8_t)lround(ink * 255);
    }
}

#endif

bool np_hp41_font_applies(const np_app *a) {
  return a && a->sim && calcdef_get_platform(sim_get_calcdef(a->sim)) == PLATFORM_COCONUT;
}

int np_hp41_live_code(const np_app *a, int d) {
#ifndef NP_LITE_CORE
  if (np_hp41_font_applies(a))
    return coconut_lcd_code(a->sim, d);
#else
  (void)a, (void)d;
#endif
  return -1;
}

bool np_hp41_font_cell(np_app *a, const np_segment_coverage *ink, uint32_t segments, int code_held,
                       int x, int y, int pitch, uint32_t fg) {
#ifndef NP_LITE_CORE
  if (!chosen || !ink || pitch <= 0 || !np_hp41_font_applies(a))
    return false;
  const segment_bitmap_t *generator = calcdef_get_char_gen(sim_get_calcdef(a->sim), "coconut_lcd_0");
  const proportions *font = measured();
  int body[4];                       /* an 8's box: where the digits stand */
  if (!generator || !font || !np_segment_coverage_bounds(ink, (uint32_t)generator[0x38], body))
    return false;
  uint32_t lit = segments & ~(uint32_t)SEGMENT_ANN, mark = 0;
  if ((lit & SEGMENTS_COLON) == SEGMENTS_COLON)
    mark = ':', lit &= ~(uint32_t)SEGMENTS_COLON;
  else if ((lit & SEGMENTS_COMMA) == SEGMENTS_COMMA)
    mark = ',', lit &= ~(uint32_t)SEGMENTS_COMMA;
  else if ((lit & SEGMENTS_PERIOD) == SEGMENTS_PERIOD)
    mark = '.', lit &= ~(uint32_t)SEGMENTS_PERIOD;
  unsigned code = 0x20;
  if (code_held >= 0 && code_held < 128 && (uint32_t)generator[code_held] == lit)
    code = (unsigned)code_held;
  else if (lit)
    for (code = 0; code < 128 && (uint32_t)generator[code] != lit; code++)
      ;
  if (code == 128)
    return false;
  /* capitals as tall as the digits, unless that would crowd the next cell */
  double cap = body[3] - body[1], size = cap / font->cap;
  if (size * font->advance > pitch * 0.98)
    size = pitch * 0.98 / font->advance;
  int tall = (int)lround(size), wide = tall;
  double middle = x + (body[0] + body[2]) / 2.0, baseline = y + body[3];
  int left = (int)lround(middle - wide / 2.0), top = (int)lround(baseline - font->base * tall);
  uint8_t *cover = wide > 0 && tall > 0 ? calloc((size_t)wide, (size_t)tall) : NULL;
  if (!cover)
    return false;
  bool have = true;
  int edge = 0;                      /* just past the character's ink, within the box */
  if (lit) {
    uint32_t cp = character(code);
    if (!cp) {                       /* the display's own shape */
      free(cover);
      return false;
    }
    size_t s = 0, count = sizeof strokes / sizeof *strokes;
    while (s < count && strokes[s].cp != cp)
      s++;
    if (s < count) {
      double height = font->cap * tall, width = height * 0.68, up = font->base * tall - height;
      double from = (wide - width) / 2;
      for (int i = 0; i < strokes[s].count; i++)
        stroke(cover, wide, tall, from + strokes[s].line[i][0] * width, up + strokes[s].line[i][1] * height,
               from + strokes[s].line[i][2] * width, up + strokes[s].line[i][3] * height, height * 0.065);
    } else {
      have = np_hp75_screen_outline((void *)(intptr_t)face_of(), cp, wide, tall, cover);
    }
    for (int cy = 0; have && cy < tall; cy++)
      for (int cx = edge; cx < wide; cx++)
        if (cover[cy * wide + cx] >= 128)
          edge = cx + 1;
  }
  if (have && lit)
    blend(a, cover, left, top, wide, tall, fg);
  /* The punctuation shares the cell: it goes right after the character. */
  if (have && mark && np_hp75_screen_outline((void *)(intptr_t)face_of(), mark, wide, tall, cover)) {
    int from = wide;
    for (int cy = 0; cy < tall; cy++)
      for (int cx = 0; cx < from; cx++)
        if (cover[cy * wide + cx] >= 128)
          from = cx;
    double after = lit && edge ? left + edge : middle + 0.3 * cap;
    blend(a, cover, (int)lround(after + 0.07 * cap) - from, top, wide, tall, fg);
  }
  free(cover);
  return have;
#else
  (void)a, (void)ink, (void)segments, (void)code_held, (void)x, (void)y, (void)pitch, (void)fg;
  return false;
#endif
}
