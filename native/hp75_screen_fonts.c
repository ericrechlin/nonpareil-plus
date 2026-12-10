/* SPDX-License-Identifier: GPL-2.0-or-later */
/* The HP-75C Large Screen's fonts: hp75_screen_fonts.h. */
#include "hp75_screen_fonts.h"
#include <math.h>
#include <stdatomic.h>
#include <stddef.h>
#include <stdlib.h>
#include <string.h>

#include "strict_assert.h"
#define STBTT_STATIC
#define STB_TRUETYPE_IMPLEMENTATION
#include "../third_party/stb/stb_truetype.h"

extern const unsigned char np_hp75_font_inconsolata[], np_hp75_font_jetbrains[], np_hp75_font_code[];

static const char *const names[NP_HP75_FONT_COUNT] = {
  "Spleen 8x16", "Terminal 8x16", "Inconsolata", "JetBrains Mono",
  "Nonpareil Terminal Code", "HP-75 LCD"};

const char *np_hp75_screen_font_name(int font) {
  return font >= 0 && font < NP_HP75_FONT_COUNT ? names[font] : NULL;
}
int np_hp75_screen_font_find(const char *name) {
  for (int i = 0; name && i < NP_HP75_FONT_COUNT; i++)
    if (!strcmp(name, names[i]))
      return i;
  return -1;
}
bool np_hp75_screen_font_scalable(int font) {
  return font == NP_HP75_FONT_INCONSOLATA || font == NP_HP75_FONT_JETBRAINS ||
         font == NP_HP75_FONT_CODE;
}

/* the three scalable fonts, opened on first use */
enum { OUTLINES = 3 };
static struct {
  stbtt_fontinfo info;
  float units_wide, ascent, descent; /* font units: the advance, the line */
  bool ok;
} faces[OUTLINES];
static bool opened;

/* the cells drawn so far, by font, character and size; emptied when full */
enum { CACHE = 1024 };
static struct {
  uint32_t cp;
  int16_t font, w, h; /* font -1: empty */
  uint8_t *cover;     /* NULL: no font has cp */
} cache[CACHE];
static int cached;
static atomic_flag busy = ATOMIC_FLAG_INIT;

static void open_faces(void) {
  const unsigned char *data[OUTLINES] = {np_hp75_font_inconsolata, np_hp75_font_jetbrains,
                                         np_hp75_font_code};
  for (int i = 0; i < OUTLINES; i++) {
    stbtt_fontinfo *f = &faces[i].info;
    if (!stbtt_InitFont(f, data[i], stbtt_GetFontOffsetForIndex(data[i], 0)))
      continue;
    int adv, lsb, asc, desc, gap;
    stbtt_GetCodepointHMetrics(f, 'M', &adv, &lsb);
    stbtt_GetFontVMetrics(f, &asc, &desc, &gap);
    faces[i].units_wide = (float)adv;
    faces[i].ascent = (float)asc;
    faces[i].descent = (float)desc;
    faces[i].ok = adv > 0 && asc > desc;
  }
  for (int i = 0; i < CACHE; i++)
    cache[i].font = -1;
  opened = true;
}

/* one face's cell: the glyph centered across the cell's width and its line
   (ascent to descent) centered in the cell's height, one scale for both */
static bool draw(int face, uint32_t cp, int w, int h, uint8_t *cover) {
  const stbtt_fontinfo *f = &faces[face].info;
  if (!faces[face].ok || !stbtt_FindGlyphIndex(f, (int)cp))
    return false;
  float line = faces[face].ascent - faces[face].descent;
  float sx = (float)w / faces[face].units_wide, sy = (float)h / line;
  float scale = sx < sy ? sx : sy;
  float left = ((float)w - faces[face].units_wide * scale) / 2;
  float base = ((float)h - line * scale) / 2 + faces[face].ascent * scale;
  float fx = floorf(left), fy = floorf(base);
  int x0, y0, x1, y1;
  stbtt_GetCodepointBitmapBoxSubpixel(f, (int)cp, scale, scale, left - fx, base - fy, &x0, &y0,
                                      &x1, &y1);
  memset(cover, 0, (size_t)w * (size_t)h);
  int bw = x1 - x0, bh = y1 - y0;
  if (bw <= 0 || bh <= 0)
    return true; /* a blank glyph, such as the space */
  uint8_t *bits = calloc((size_t)bw * (size_t)bh, 1);
  if (!bits)
    return true;
  stbtt_MakeCodepointBitmapSubpixel(f, bits, bw, bh, bw, scale, scale, left - fx, base - fy,
                                    (int)cp);
  int ox = (int)fx + x0, oy = (int)fy + y0;
  for (int y = 0; y < bh; y++) {
    int cy = oy + y;
    if (cy < 0 || cy >= h)
      continue;
    for (int x = 0; x < bw; x++) {
      int cx = ox + x;
      if (cx >= 0 && cx < w)
        cover[(size_t)cy * (size_t)w + (size_t)cx] = bits[(size_t)y * (size_t)bw + (size_t)x];
    }
  }
  free(bits);
  return true;
}

bool np_hp75_screen_outline(void *ctx, uint32_t cp, int w, int h, uint8_t *cover) {
  int font = (int)(intptr_t)ctx;
  if (!np_hp75_screen_font_scalable(font) || w <= 0 || h <= 0 || w > 4096 || h > 4096)
    return false;
  int first = font - NP_HP75_FONT_INCONSOLATA;
  while (atomic_flag_test_and_set_explicit(&busy, memory_order_acquire))
    ;
  if (!opened)
    open_faces();
  size_t n = (size_t)w * (size_t)h;
  unsigned slot = (cp * 2654435761u ^ (unsigned)font * 40503u ^ (unsigned)w * 977u ^
                   (unsigned)h * 7919u) % CACHE;
  for (int probe = 0; probe < CACHE; probe++, slot = (slot + 1) % CACHE) {
    if (cache[slot].font < 0)
      break;
    if (cache[slot].font == font && cache[slot].cp == cp && cache[slot].w == w &&
        cache[slot].h == h) {
      bool have = cache[slot].cover != NULL;
      if (have)
        memcpy(cover, cache[slot].cover, n);
      atomic_flag_clear_explicit(&busy, memory_order_release);
      return have;
    }
  }
  /* the chosen face, then JetBrains Mono, Nonpareil Terminal Code and
     Inconsolata: JetBrains Mono lacks only the lira sign, and Cascadia Code
     has every character the screen shows */
  static const int order[OUTLINES] = {1, 2, 0};
  bool have = draw(first, cp, w, h, cover);
  for (int i = 0; !have && i < OUTLINES; i++)
    if (order[i] != first)
      have = draw(order[i], cp, w, h, cover);
  if (cached >= CACHE * 3 / 4) {
    for (int i = 0; i < CACHE; i++) {
      free(cache[i].cover);
      cache[i].cover = NULL;
      cache[i].font = -1;
    }
    cached = 0;
    slot = (cp * 2654435761u ^ (unsigned)font * 40503u ^ (unsigned)w * 977u ^
            (unsigned)h * 7919u) % CACHE;
  }
  while (cache[slot].font >= 0)
    slot = (slot + 1) % CACHE;
  uint8_t *copy = have ? malloc(n) : NULL;
  if (copy)
    memcpy(copy, cover, n);
  if (!have || copy) {
    cache[slot].cp = cp;
    cache[slot].font = (int16_t)font;
    cache[slot].w = (int16_t)w;
    cache[slot].h = (int16_t)h;
    cache[slot].cover = copy;
    cached++;
  }
  atomic_flag_clear_explicit(&busy, memory_order_release);
  return have;
}
