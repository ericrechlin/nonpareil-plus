/* SPDX-License-Identifier: GPL-2.0-or-later */
/* View > Magnify Display: host checks on the prepared
 * skins (the adaptive defaults and the bitmap variants alike).
 *
 *   np-display-magnify-test <calculator.kml>
 *
 * Every skin opens, lights all segments and annunciators, and magnifies:
 * the lit digits never get shorter and the row of them never
 * narrower, and they grow; their ink stays inside the glass and clear of
 * the annunciators it was clear of; the glyphs of adjacent digits stay
 * apart; the annunciator boxes keep their place and their ink; a 2x
 * re-resolve keeps the invariants; the other orientation keeps its own
 * choice; turning the magnification off restores the declared geometry and
 * the exact pixels; a state round trip changes nothing. The measured growth
 * prints as a MEASURE line for the item's report.
 */
#include "app.h"
#include "face.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#ifdef _WIN32
#include <windows.h>
#else
#include <unistd.h>
#endif

static int failures;
#define CHECK(c, ...)                                                          \
  do {                                                                         \
    if (!(c)) {                                                                \
      fprintf(stderr, "FAIL %d: %s: ", __LINE__, #c);                          \
      fprintf(stderr, __VA_ARGS__);                                            \
      fputc('\n', stderr);                                                     \
      failures++;                                                              \
    }                                                                          \
  } while (0)

/* The lit pattern: every segment bit the model knows, plus the annunciator
 * flag, on every digit the display renders. */
static void light_everything(np_app *a) {
  for (int d = 0; d < 15; d++)
    a->display[d] = 0x1ffffu | SEGMENT_ANN;
  a->dirty = true;
}

/* Copy of the pixels inside the display glass. */
static uint32_t *glass(np_app *a, size_t *n) {
  kml_t *k = a->kml;
  *n = (size_t)k->display_size.width * k->display_size.height;
  uint32_t *out = malloc(*n * 4);
  if (!out)
    return NULL;
  for (int y = 0; y < k->display_size.height; y++)
    memcpy(out + (size_t)y * k->display_size.width,
           a->pixels + ((size_t)k->display_offset.y + y) * a->width +
               k->display_offset.x,
           (size_t)k->display_size.width * 4);
  return out;
}

static long ink_count(const uint32_t *reference, const uint32_t *lit, size_t n) {
  long ink = 0;
  for (size_t i = 0; i < n; i++)
    ink += reference[i] != lit[i];
  return ink;
}

/* The bounds of the lit digits' ink (every digit lit, no annunciator) over
 * the whole raster, by difference with the dark display. Leaves the display
 * lit everywhere. */
typedef struct { int x0, y0, x1, y1; } inkbox;
static bool row_box(np_app *a, inkbox *r) {
  size_t n = (size_t)a->width * a->height;
  r->x0 = r->y0 = 1 << 30;
  r->x1 = r->y1 = -1;
  memset(a->display, 0, sizeof a->display);
  a->dirty = true;
  uint32_t *off = np_render(a) ? malloc(n * 4) : NULL;
  if (off) {
    memcpy(off, a->pixels, n * 4);
    for (int d = 0; d < 15; d++)
      a->display[d] = 0x1ffffu;
    a->dirty = true;
    if (np_render(a))
      for (int y = 0; y < a->height; y++)
        for (int x = 0; x < a->width; x++)
          if (a->pixels[(size_t)y * a->width + x] != off[(size_t)y * a->width + x]) {
            if (x < r->x0) r->x0 = x;
            if (x > r->x1) r->x1 = x;
            if (y < r->y0) r->y0 = y;
            if (y > r->y1) r->y1 = y;
          }
  }
  free(off);
  light_everything(a);
  np_render(a);
  return r->x1 >= 0;
}

/* Compare the two live ink layers. The Voyager's padded label boxes
 * can extend above the visible ink when the glass is reshaped. */
static void check_voyager_annunciator_ink(np_app *a, const inkbox *digits) {
  memset(a->display, 0, sizeof a->display);
  a->dirty = true;
  CHECK(np_render(a), "unlit Voyager glass");
  size_t count, lit_count;
  uint32_t *off = glass(a, &count);
  for (int d = 2; d < a->kml->display_digits; d++)
    a->display[d] = SEGMENT_ANN;
  a->dirty = true;
  CHECK(np_render(a), "Voyager with annunciators only");
  uint32_t *lit = glass(a, &lit_count);
  kml_t *k = a->kml;
  size_t above = (size_t)(digits->y1 - k->display_offset.y + 1) * k->display_size.width;
  CHECK(off && lit && count == lit_count && above < count &&
            !ink_count(off, lit, above) && ink_count(off + above, lit + above, count - above),
        "Voyager annunciator ink must stay below the magnified digit row");
  free(lit);
  free(off);
}

static bool meets(const inkbox *r, int x0, int y0, int x1, int y1) {
  return r->x0 <= x1 && x0 <= r->x1 && r->y0 <= y1 && y0 <= r->y1;
}

/* Invariants of the shown digits: their ink inside the glass. Magnified,
 * compared with the plain digits at the same size: never shorter, the row
 * never narrower, grown in one dimension at least, and clear of every
 * annunciator the plain digits are clear of. */
static inkbox check_band(np_app *a, int line) {
  kml_t *k = a->kml;
  inkbox g;
  if (!row_box(a, &g)) {
    CHECK(0, "line %d: the lit digits draw no ink", line);
    return g;
  }
  CHECK(g.x0 >= k->display_offset.x && g.y0 >= k->display_offset.y &&
            g.x1 < k->display_offset.x + k->display_size.width &&
            g.y1 < k->display_offset.y + k->display_size.height,
        "line %d: ink %d,%d..%d,%d outside glass %d,%d %dx%d", line, g.x0, g.y0,
        g.x1, g.y1, k->display_offset.x, k->display_offset.y, k->display_size.width,
        k->display_size.height);
  if (!np_magnify(a) || k->dm_style)
    return g;
  np_set_magnify(a, false);
  inkbox p;
  bool plain = row_box(a, &p);
  int px = k->display_offset.x, py = k->display_offset.y;
  bool clear[KML_MAX_ANNUNCIATOR];
  for (int i = 0; i < KML_MAX_ANNUNCIATOR; i++) {
    kml_annunciator_t *an = k->annunciator[i];
    clear[i] = an && !meets(&p, px + an->offset.x, py + an->offset.y,
                            px + an->offset.x + an->size.width - 1,
                            py + an->offset.y + an->size.height - 1);
  }
  np_set_magnify(a, true);
  light_everything(a);
  np_render(a);
  CHECK(plain, "line %d: the plain digits draw no ink", line);
  if (!plain)
    return g;
  int pw = p.x1 - p.x0 + 1, ph = p.y1 - p.y0 + 1, gw = g.x1 - g.x0 + 1, gh = g.y1 - g.y0 + 1;
  CHECK(gh >= ph, "line %d: magnified digits shorter: %d -> %d", line, ph, gh);
  /* The HP-10 has its own magnified row: its design cells, which span the
   * width of its compact row (check_hp10_digits). */
  CHECK(gw + 2 >= pw || !strcmp(k->model, "10"),
        "line %d: magnified row narrower: %d -> %d", line, pw, gw);
  CHECK(gh > ph || gw > pw, "line %d: no growth at all: %dx%d", line, pw, ph);
  if (np_is_adaptive(a) && k->sign_segment) {
    check_voyager_annunciator_ink(a, &g);
    return g;
  }
  for (int i = 0; i < KML_MAX_ANNUNCIATOR; i++) {
    kml_annunciator_t *an = k->annunciator[i];
    if (clear[i])
      CHECK(!meets(&g, k->display_offset.x + an->offset.x, k->display_offset.y + an->offset.y,
                   k->display_offset.x + an->offset.x + an->size.width - 1,
                   k->display_offset.y + an->offset.y + an->size.height - 1),
            "line %d: magnified digits %d,%d..%d,%d overlap annunciator %d", line,
            g.x0, g.y0, g.x1, g.y1, i);
  }
  return g;
}

/* Adjacent lit glyphs stay separated. Digit 0 is rendered alone (the
 * digits to its right are dark), so its cell strip holds only its own
 * ink; the pitch must clear that ink's width with a pixel to spare, or
 * the packed digits would run into each other. Restores the full display. */
/* Ink x-extent of the lone digit 0 in the CURRENT (declared or magnified)
 * geometry. Global minimum and maximum across every row: first/last hit in
 * raster order (lo on the first lit pixel, hi overwritten per hit) can miss
 * ink further left on a later row or further right on an earlier one, and
 * understate the span a pitch must clear. */
static bool ink_span(np_app *a, const uint32_t *unlit, int *lo, int *hi, int *height) {
  kml_t *k = a->kml;
  memset(a->display, 0, sizeof a->display);
  a->display[0] = 0x1ffffu;                   /* digit 0 only, no annunciator */
  a->dirty = true;
  if (!np_render(a)) {
    CHECK(0, "lone digit render");
    return false;
  }
  *lo = -1;
  *hi = -1;
  int top = k->digit_size.height, bottom = -1;
  int x0 = k->display_offset.x + k->digit_offset.x;
  for (int y = 0; y < k->digit_size.height; y++)
    for (int x = 0; x < k->digit_size.width; x++) {
      int px = x0 + x, py = k->display_offset.y + k->digit_offset.y + y;
      /* A magnified bitmap cell may reach past the glass; its ink may not
       * (check_band), so only the glass is compared. */
      if (px < k->display_offset.x || py < k->display_offset.y ||
          px >= k->display_offset.x + k->display_size.width ||
          py >= k->display_offset.y + k->display_size.height)
        continue;
      uint32_t p = a->pixels[(size_t)py * a->width + px];
      uint32_t q = unlit[(size_t)(py - k->display_offset.y) * k->display_size.width +
                         px - k->display_offset.x];
      if (p != q) {
        if (*lo < 0 || x < *lo) *lo = x;
        if (x > *hi) *hi = x;
        if (y < top) top = y;
        if (y > bottom) bottom = y;
      }
    }
  if (height) *height = bottom >= 0 ? bottom - top + 1 : 0;
  light_everything(a);
  CHECK(np_render(a), "lit render restored");
  return true;
}

/* Adjacent glyph ink never touches at the magnified pitch: a clear pixel
 * between copies wherever the declared art has any gap at all. Bitmap art
 * whose glyphs already abut at the declared pitch (the HP-41 skins'
 * segment images fill their cells edge to edge) cannot gain a gap by
 * magnifying; there the unzoomed gap, measured the same way, is the
 * reference and the message reports it. */
static void check_separation(np_app *a, const uint32_t *unlit, int unzoomed_gap) {
  kml_t *k = a->kml;
  int pitch = k->digit_pitch > 0 ? k->digit_pitch : k->digit_size.width;
  int lo, hi;
  if (!ink_span(a, unlit, &lo, &hi, NULL))
    return;
  CHECK(lo >= 0, "the lone digit draws no ink");
  int need = unzoomed_gap >= 1 ? 1 : 0;
  CHECK(pitch - (hi - lo + 1) >= need,
        "glyph %d..%d (%d wide) gap %d at pitch %d (unzoomed gap %d)", lo, hi,
        hi - lo + 1, pitch - (hi - lo + 1), pitch, unzoomed_gap);
}

/* The gap between adjacent glyph inks at the declared geometry, measured
 * with the same true min/max span. */
static int declared_gap(np_app *a, const uint32_t *unlit) {
  kml_t *k = a->kml;
  int pitch = k->digit_pitch > 0 ? k->digit_pitch : k->digit_size.width;
  int lo, hi;
  if (!ink_span(a, unlit, &lo, &hi, NULL) || lo < 0)
    return 2;                                 /* no ink: assume the old bar */
  return pitch - (hi - lo + 1);
}
/* Ink inside an annunciator's box (adaptive faces paint text; a bitmap
 * skin's image). */
static long ann_ink(np_app *a, const uint32_t *unlit, int i) {
  kml_t *k = a->kml;
  if (!k->annunciator[i])
    return -1;
  long ink = 0;
  for (int y = 0; y < k->annunciator[i]->size.height; y++)
    for (int x = 0; x < k->annunciator[i]->size.width; x++) {
      int px = k->display_offset.x + k->annunciator[i]->offset.x + x;
      int py = k->display_offset.y + k->annunciator[i]->offset.y + y;
      if (px < 0 || py < 0 || px >= a->width || py >= a->height)
        continue;
      uint32_t p = a->pixels[(size_t)py * a->width + px];
      uint32_t q = unlit[(size_t)(py - k->display_offset.y) * k->display_size.width +
                         px - k->display_offset.x];
      ink += p != q;
    }
  return ink;
}

static long check_dm_layout(np_app *a) {
  const kml_t *k = a->kml;
  np_face_box matrix = a->dm_matrix;
  matrix.w = np_dm_painted_width(matrix.w);
  matrix.h = np_dm_painted_height(matrix.h);
  int left = k->display_offset.x, top = k->display_offset.y;
  int width = k->display_size.width, height = k->display_size.height;
  CHECK(matrix.w > 0 && matrix.h > 0 &&
        matrix.x >= left && matrix.y >= top &&
        matrix.x + matrix.w <= left + width && matrix.y + matrix.h <= top + height,
        "dot matrix outside display glass");
  uint32_t bg = a->pixels[top * a->width + left];
  long coverage = 0;
  for (int y = matrix.y; y < matrix.y + matrix.h; y++)
    for (int x = matrix.x; x < matrix.x + matrix.w; x++)
      coverage += abs((int)(a->pixels[y * a->width + x] & 255) - (int)(bg & 255));
  for (int i = 0; i < KML_MAX_ANNUNCIATOR; i++) {
    const kml_annunciator_t *ann = k->annunciator[i];
    if (!ann)
      continue;
    CHECK(left + ann->offset.x >= matrix.x + matrix.w && ann->offset.y >= 0 &&
          ann->offset.x + ann->size.width <= width && ann->offset.y + ann->size.height <= height,
          "annunciator %d outside the right side of the glass", i);
    long ink = 0;
    for (int y = top + ann->offset.y; y < top + ann->offset.y + ann->size.height; y++)
      for (int x = left + ann->offset.x; x < left + ann->offset.x + ann->size.width; x++)
        ink += a->pixels[y * a->width + x] != bg;
    CHECK(ink > 0, "annunciator %d has no ink", i);
  }
  CHECK(coverage > 0, "no dot-matrix ink");
  return coverage;
}

static void check_dm_magnification(np_app *a) {
  for (int cell = 0; cell < NP_DM_CELLS; cell++)
    a->display[cell] = 0x7fu | SEGMENT_ANN;
  a->dirty = true;
  CHECK(np_render(a), "render regular dot matrix");
  size_t before_count, after_count;
  uint32_t *before = glass(a, &before_count);
  np_face_box regular = a->dm_matrix;
  long regular_ink = check_dm_layout(a);
  np_set_magnify(a, true);
  CHECK(np_magnify(a) && np_render(a), "render magnified dot matrix");
  np_face_box large = a->dm_matrix;
  CHECK(large.w > regular.w && large.h >= regular.h, "the magnified dot matrix did not grow");
  CHECK(check_dm_layout(a) > regular_ink, "dot-matrix ink did not grow");
  np_set_magnify(a, false);
  CHECK(!np_magnify(a) && np_render(a), "re-render regular dot matrix");
  uint32_t *after = glass(a, &after_count);
  CHECK(before && after && before_count == after_count &&
        !memcmp(before, after, before_count * sizeof *before), "dot-matrix pixels changed on round trip");
  free(before);
  free(after);
}

static void check_hp10_digits(const kml_t *k, int normal_width, int normal_height,
                              int normal_span, int normal_x, int normal_y) {
  int w = k->digit_size.width, h = k->digit_size.height;
  CHECK(normal_width == (w + 1) / 2 && normal_height == (h + 1) / 2,
        "HP-10 should use half-size normal cells: %dx%d -> %dx%d",
        normal_width, normal_height, w, h);
  CHECK(normal_x == k->digit_offset.x && normal_span + normal_width == k->display_digits * w,
        "HP-10 normal and magnified cells should span the same width");
  CHECK(normal_y == k->digit_offset.y + (h - normal_height) / 2 && k->digit_span == 0,
        "HP-10 magnification should restore the original centered row");
}

int main(int argc, char **argv) {
  if (argc < 2) {
    fprintf(stderr, "usage: %s <calculator.kml>\n", argv[0]);
    return 2;
  }
  np_app *a = np_open(argv[1]);
  np_hp75_blink_hold(0);  /* the HP-75's cursor blinks with the clock: frames are compared */
  CHECK(a, "open: %s", np_open_error());
  if (failures)
    return 1;
  if (np_is_hp75(a)) {
    /* The HP-75C's LCD line already fills its glass (hp75_paint, in the face's
       matrix box), so Magnify Display, greyed out for it, would change nothing. */
    sim_advance(a->sim, 300000);
    CHECK(np_render(a), "render");
    size_t count = (size_t)a->width * (size_t)a->height;
    uint32_t *plain = malloc(count * 4);
    CHECK(plain, "malloc");
    if (plain) {
      memcpy(plain, a->pixels, count * 4);
      np_set_magnify(a, true);
      a->dirty = true;
      CHECK(np_render(a), "magnified render");
      CHECK((size_t)a->width * (size_t)a->height == count && !memcmp(plain, a->pixels, count * 4),
            "magnifying the HP-75C's LCD changed its pixels");
      free(plain);
    }
    np_close(a);
    printf("75c: Magnify Display changes nothing\n");
    return failures ? 1 : 0;
  }
  if (a->dm41) {
    /* The HP-41's tall screen: its four lines leave no room, so Magnify Display
     * changes nothing, at any size. */
    int width = a->width, height = a->height;
    const int sizes[3][2] = {{width, height}, {2 * width, 2 * height}, {height, width}};
    for (int i = 0; i < 3; i++) {
      CHECK(np_set_render_size(a, sizes[i][0], sizes[i][1]), "resolve");
      for (int d = 0; d < a->kml->display_digits && d < 15; d++)
        a->display[d] = 0x3fffu | SEGMENT_ANN;
      a->dirty = true;
      CHECK(np_render(a), "render the tall screen");
      size_t size = (size_t)a->width * a->height * sizeof *a->pixels;
      uint32_t *plain = malloc(size);
      memcpy(plain, a->pixels, size);
      np_set_magnify(a, true);
      CHECK(np_magnify(a) && np_render(a) && !memcmp(plain, a->pixels, size),
            "magnifying the tall screen changed its pixels");
      np_set_magnify(a, false);
      free(plain);
    }
    np_close(a);
    return failures != 0;
  }
  if (a->kml->dm_style) {
    check_dm_magnification(a);
    int width = a->width, height = a->height;
    CHECK(np_set_render_size(a, 2 * width, 2 * height), "2x dot-matrix resolve");
    check_dm_magnification(a);
    CHECK(np_set_render_size(a, height, width), "rotated dot-matrix resolve");
    check_dm_magnification(a);
    np_close(a);
    return failures != 0;
  }
  kml_t *k = a->kml;

  /* The unlit glass (no segments, no annunciators) is the ink reference. */
  memset(a->display, 0, sizeof a->display);
  a->dirty = true;
  CHECK(np_render(a), "unlit render");
  size_t glass_n;
  uint32_t *unlit = glass(a, &glass_n);
  CHECK(unlit, "glass copy");
  if (failures)
    return 1;

  /* Baseline geometry and annunciator boxes. */
  int w0 = k->digit_size.width, h0 = k->digit_size.height;
  int pitch0 = k->digit_pitch > 0 ? k->digit_pitch : w0;
  int dx0 = k->digit_offset.x, dy0 = k->digit_offset.y;
  int span0 = k->digit_span;
  bool hp10 = !strcmp(k->model, "10");
  int gx0 = k->display_offset.x, gy0 = k->display_offset.y;
  int gw0 = k->display_size.width, gh0 = k->display_size.height;
  typedef struct { int x, y, w, h; } box;
  static box none;
  box ann0[KML_MAX_ANNUNCIATOR];
  for (int i = 0; i < KML_MAX_ANNUNCIATOR; i++) {
    ann0[i] = none;
    if (k->annunciator[i]) {
      ann0[i].x = k->annunciator[i]->offset.x;
      ann0[i].y = k->annunciator[i]->offset.y;
      ann0[i].w = k->annunciator[i]->size.width;
      ann0[i].h = k->annunciator[i]->size.height;
    }
  }

  light_everything(a);
  CHECK(np_render(a), "lit render");
  size_t n0;
  uint32_t *lit0 = glass(a, &n0);
  CHECK(lit0, "lit glass");
  long ink0 = ink_count(unlit, lit0, glass_n);
  CHECK(ink0 > 0, "lit digits draw ink");
  inkbox plain0 = check_band(a, __LINE__);

  /* Magnify. */
  int lo0, hi0, ink_h0;
  bool measured = ink_span(a, unlit, &lo0, &hi0, &ink_h0);
  int ink_w0 = measured && lo0 >= 0 ? hi0 - lo0 + 1 : 0;
  int gap0 = ink_w0 ? pitch0 - ink_w0 : 2;
  np_set_magnify(a, true);
  CHECK(np_magnify(a), "np_magnify reports on");
  int w1 = k->digit_size.width, h1 = k->digit_size.height;
  int pitch1 = k->digit_pitch > 0 ? k->digit_pitch : w1;
  if (hp10) {
    CHECK(w1 == 17 && h1 == 30, "HP-10 original design cells were 17x30");
    check_hp10_digits(k, w0, h0, span0, dx0, dy0);
  }
  if (k->display_size.width != gw0) {
    CHECK(np_is_adaptive(a) && k->display_offset.x <= gx0 &&
          k->display_offset.x + k->display_size.width >= gx0 + gw0,
          "the alternate glass does not contain the original band");
  }
  memset(a->display, 0, sizeof a->display);
  a->dirty = true;
  CHECK(np_render(a), "magnified unlit render");
  size_t unlit_n1;
  uint32_t *unlit1 = glass(a, &unlit_n1);
  CHECK(unlit1, "magnified unlit glass");
  if (!unlit1) return 1;
  inkbox grown1 = check_band(a, __LINE__);
  if (k->display_size.width != gw0) {
    int lo1, hi1, ink_h1;
    bool lit = ink_span(a, unlit1, &lo1, &hi1, &ink_h1);
    int ink_w1 = lit && lo1 >= 0 ? hi1 - lo1 + 1 : 0;
    /* 20% taller at least, and wider unless the row of
     * digits already spans the glass (it is never narrower, check_band). */
    bool spans = 10 * (grown1.x1 - grown1.x0 + 1) >= 9 * (k->display_size.width - 2);
    CHECK(ink_w0 && ink_w1 && (ink_w1 > ink_w0 || spans) && 5 * ink_h1 >= 6 * ink_h0,
          "wider magnified glass misses visible ink growth at design size: %dx%d -> %dx%d",
          ink_w0, ink_h0, ink_w1, ink_h1);
  }
  light_everything(a);
  CHECK(np_render(a), "magnified render");
  printf("MEASURE %s %dx%d -> %dx%d (+%.1f%%,+%.1f%%) pitch %d -> %d%s\n",
         strrchr(argv[1], '/') ? strrchr(argv[1], '/') + 1 : argv[1],
         w0, h0, w1, h1, (w1 - w0) * 100.0 / w0, (h1 - h0) * 100.0 / h0,
         pitch0, pitch1, np_is_adaptive(a) ? " adaptive" : " bitmap");
  CHECK((double)w1 / w0 < 4.0 && (double)h1 / h0 < 4.0,
        "implausible growth %dx%d -> %dx%d", w0, h0, w1, h1);
  printf("MEASURE %s ink %dx%d -> %dx%d (+%.1f%%,+%.1f%%)\n",
         strrchr(argv[1], '/') ? strrchr(argv[1], '/') + 1 : argv[1],
         plain0.x1 - plain0.x0 + 1, plain0.y1 - plain0.y0 + 1,
         grown1.x1 - grown1.x0 + 1, grown1.y1 - grown1.y0 + 1,
         (grown1.x1 - grown1.x0 - (plain0.x1 - plain0.x0)) * 100.0 / (plain0.x1 - plain0.x0 + 1),
         (grown1.y1 - grown1.y0 - (plain0.y1 - plain0.y0)) * 100.0 / (plain0.y1 - plain0.y0 + 1));
  check_separation(a, unlit1, gap0);
  for (int i = 0; i < KML_MAX_ANNUNCIATOR; i++)
    if (k->annunciator[i])
      CHECK(k->annunciator[i]->offset.x == ann0[i].x &&
                k->annunciator[i]->offset.y == ann0[i].y &&
                k->annunciator[i]->size.width == ann0[i].w &&
                k->annunciator[i]->size.height == ann0[i].h,
            "annunciator %d moved", i);
  size_t n1;
  uint32_t *lit1 = glass(a, &n1);
  CHECK(lit1, "magnified glass");
  CHECK(n1 == unlit_n1, "glass changed between unlit and lit magnified frames");
  long ink1 = ink_count(unlit1, lit1, n1);
  CHECK(ink1 > ink0, "ink did not grow: %ld -> %ld", ink0, ink1);
  for (int i = 0; i < KML_MAX_ANNUNCIATOR; i++) {
    long ink = ann_ink(a, unlit1, i);
    if (ink >= 0 && np_is_adaptive(a))
      CHECK(ink > 0, "annunciator %d lost its ink", i);
  }

  /* A state round trip changes nothing geometric. */
#ifdef _WIN32
  char folder[MAX_PATH], snapshot[MAX_PATH];
  DWORD length = GetTempPathA(sizeof folder, folder);
  bool temporary = length && length < sizeof folder &&
      GetTempFileNameA(folder, "npm", 0, snapshot);
#else
  char snapshot[] = "/tmp/np-display-magnify-XXXXXX";
  int fd = mkstemp(snapshot);
  bool temporary = fd >= 0;
  if (temporary) close(fd);
#endif
  CHECK(temporary, "create unique state file");
  if (temporary) {
    bool saved = np_state_save(a, snapshot);
    CHECK(saved, "state save");
    if (saved) CHECK(np_state_restore(a, snapshot), "state restore");
    remove(snapshot);
  }
  CHECK(k->digit_size.width == w1 && k->digit_size.height == h1 &&
            k->digit_pitch == pitch1,
        "state restore moved the digits");
  light_everything(a);
  CHECK(np_render(a), "render after restore");
  size_t n2;
  uint32_t *lit2 = glass(a, &n2);
  CHECK(lit2, "restored glass");
  CHECK(lit2 && n2 == n1 && memcmp(lit1, lit2, n1 * 4) == 0, "state restore changed pixels");
  free(lit2);

  /* Adaptive faces: a 2x re-resolve keeps the magnified invariants; a skin
   * with a second orientation does the same on its rotated face; the
   * design size returns afterwards. */
  if (np_is_adaptive(a)) {
    CHECK(np_set_render_size(a, a->width * 2, a->height * 2), "2x resolve");
    inkbox grown2 = check_band(a, __LINE__);
    light_everything(a);
    CHECK(np_render(a), "2x render");
    int w2 = k->digit_size.width, h2 = k->digit_size.height;
    CHECK(grown2.y1 - grown2.y0 > grown1.y1 - grown1.y0,
          "2x digits did not grow: %dx%d", w2, h2);
    if (hp10) {
      CHECK(w2 == 34 && h2 == 60, "HP-10 2x original cells were 34x60");
      np_set_magnify(a, false);
      int w = k->digit_size.width, h = k->digit_size.height, span = k->digit_span;
      int x = k->digit_offset.x, y = k->digit_offset.y;
      np_set_magnify(a, true);
      check_hp10_digits(k, w, h, span, x, y);
    }
    CHECK(np_set_render_size(a, a->width / 2, a->height / 2),
          "back to the design size");
    if (np_has_two_orientations(a)) {
      /* A tall canvas picks the portrait face, a wide one the landscape
       * face (np_face_pick): exercise whichever this design size is not.
       * It shows with its own orientation's choice (off), and
       * the first orientation's returns with it. */
      char first = np_shown_orientation(a);
      int W = a->height, H = a->width;             /* the canvas, rotated */
      CHECK(np_set_render_size(a, W, H), "rotated resolve");
      char other = np_shown_orientation(a);
      CHECK(other && other != first, "the rotated canvas shows the other face");
      CHECK(!np_magnify(a) && !np_magnify_orientation(a, other) &&
                np_magnify_orientation(a, first),
            "each orientation keeps its own Magnify Display choice");
      inkbox p3 = check_band(a, __LINE__);
      int w3p = k->digit_size.width, h3p = k->digit_size.height;
      int plain_span = k->digit_span;
      int plain_x = k->digit_offset.x, plain_y = k->digit_offset.y;
      np_face_layout plain;
      CHECK(np_face_resolve(a->face, a->width, a->height, &plain),
            "resolve nominal rotated geometry");
      bool expanded = plain.magnified_glass.h > plain.display.h;
      np_set_magnify(a, true);
      CHECK(np_magnify(a) && np_magnify_orientation(a, other) && np_magnify_orientation(a, first),
            "the rotated face's own choice");
      inkbox b3 = check_band(a, __LINE__);
      if (expanded) {
        CHECK(k->display_size.height == plain.magnified_glass.h &&
                  k->display_size.width == plain.display.w,
              "magnification fills the taller glass");
        memset(a->display, 0, sizeof a->display);
        a->dirty = true;
        CHECK(np_render(a), "rotated unlit render");
        size_t rotated_n;
        uint32_t *rotated_unlit = glass(a, &rotated_n);
        CHECK(rotated_unlit, "rotated unlit glass");
        if (rotated_unlit)
          check_separation(a, rotated_unlit,
                           declared_gap(a, rotated_unlit));
        free(rotated_unlit);
      }
      int w3b = k->digit_size.width, h3b = k->digit_size.height, p3b = k->digit_pitch;
      if (expanded)   /* 20% taller, and 20% wider unless the row spans the glass */
        CHECK((5 * (b3.x1 - b3.x0) >= 6 * (p3.x1 - p3.x0) ||
               10 * (b3.x1 - b3.x0 + 1) >= 9 * (k->display_size.width - 2)) &&
                  5 * (b3.y1 - b3.y0) >= 6 * (p3.y1 - p3.y0),
              "landscape magnification misses 20%% growth: %dx%d -> %dx%d in a glass %d wide",
              p3.x1 - p3.x0 + 1, p3.y1 - p3.y0 + 1, b3.x1 - b3.x0 + 1, b3.y1 - b3.y0 + 1,
              k->display_size.width);
      np_face_layout_free(&plain);
      printf("MEASURE %s rotated ink %dx%d -> %dx%d (+%.1f%%,+%.1f%%) cell %dx%d -> %dx%d pitch %d adaptive\n",
             strrchr(argv[1], '/') ? strrchr(argv[1], '/') + 1 : argv[1],
             p3.x1 - p3.x0 + 1, p3.y1 - p3.y0 + 1, b3.x1 - b3.x0 + 1, b3.y1 - b3.y0 + 1,
             (b3.x1 - b3.x0 - (p3.x1 - p3.x0)) * 100.0 / (p3.x1 - p3.x0 + 1),
             (b3.y1 - b3.y0 - (p3.y1 - p3.y0)) * 100.0 / (p3.y1 - p3.y0 + 1),
             w3p, h3p, w3b, h3b, p3b);
      if (hp10)
        check_hp10_digits(k, w3p, h3p, plain_span, plain_x, plain_y);
      np_set_magnify(a, false);
      CHECK(k->digit_size.width == w3p && k->digit_size.height == h3p,
            "the rotated face's plain digits return");
      CHECK(np_set_render_size(a, H, W),      /* H and W were swapped */
            "back to the design orientation");
      CHECK(np_magnify(a) && k->digit_size.width == w1 && k->digit_size.height == h1,
            "the design orientation shows magnified again");
    }
  }

  /* Off: the declared geometry and the exact pixels return. */
  np_set_magnify(a, false);
  CHECK(!np_magnify(a), "np_magnify reports off");
  CHECK(k->digit_offset.x == dx0 && k->digit_offset.y == dy0 &&
            k->digit_size.width == w0 && k->digit_size.height == h0 &&
            k->digit_pitch == pitch0 && k->digit_span == span0,
        "declared geometry did not return: %d,%d %dx%d pitch %d (was %d,%d)",
        k->digit_offset.x, k->digit_offset.y, k->digit_size.width,
        k->digit_size.height, k->digit_pitch, dx0, dy0);
  light_everything(a);
  CHECK(np_render(a), "unmagnified render");
  size_t n3;
  uint32_t *lit3 = glass(a, &n3);
  CHECK(k->display_offset.x == gx0 && k->display_offset.y == gy0 &&
        k->display_size.width == gw0 && k->display_size.height == gh0,
        "nominal glass geometry did not return");
  CHECK(lit3 && n3 == glass_n && memcmp(lit0, lit3, glass_n * 4) == 0,
        "pixels differ after round trip");
  free(lit3);
  free(lit1);
  free(unlit1);
  free(lit0);
  free(unlit);
  if (np_is_adaptive(a) && k->sign_segment && !k->dm_style && !strcmp(k->model, "15c")) {
    CHECK(np_set_render_size(a, 570, 350), "small Voyager window");
    np_set_magnify(a, true);
    inkbox digits;
    bool visible = row_box(a, &digits);
    CHECK(visible, "small magnified Voyager digit ink");
    if (visible)
      check_voyager_annunciator_ink(a, &digits);
  }
  np_close(a);
  if (failures)
    return 1;
  puts("PASS: magnified digits grow inside the glass, annunciators intact, "
       "round trip exact");
  return 0;
}
