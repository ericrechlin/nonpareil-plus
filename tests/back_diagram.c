/* SPDX-License-Identifier: GPL-2.0-or-later
 * The drawn back labels rendered by the core
 * (native/back_diagram.c). Checks the size, background and ink of each
 * render and that the embedded fonts cover every string. It also checks
 * the two HP-41 variants against their shared keyboard layout.
 * 0.16: no back carries a source or credit line. Android drew the
 * 41 labels in Java until it switched to this renderer; the last cross-check
 * of its 320 string literals passed at android-0.14 5f6954db before the Java
 * drawing was removed.
 * Every Voyager label is drawn art (native/back_art.h):
 * no photos remain, each Voyager's render is the art in the label's ink on
 * black with no text at all (0.16: no credit line; the top and
 * bottom margins are bare label), the art's own inks are all dark (so painting
 * them in one label ink loses nothing), and the 12C is gold, the others
 * silver.
 * Writes each render as a PPM into the working directory for review.
 */
#include "back_diagram.h"
#include "back_art.h"
#include "back_label.h"
#include "face_raster.h"
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#define CHECK(x) do { if (!(x)) { fprintf(stderr, "FAIL line %d: %s\n", __LINE__, #x); exit(1); } } while (0)
extern const unsigned char np_back_font_regular[], np_back_font_bold[];
extern const size_t np_back_font_regular_size, np_back_font_bold_size;


/* ---- 0.16: the backs are vector, painted at any size ----------
 * np_back_diagram_render_view paints a label at any scale, or a window of it,
 * from the draw list and the filled paths, so a frontend draws the back at
 * the size it is shown. Measured, for every back:
 *  - sizes: at each scale the label measures lround(design * scale);
 *  - windows: a window is pixel for pixel the same part of the whole render
 *    (a zoomed view renders only what it shows);
 *  - sharpness (the rule, measured as the face-design-rules tests are, with
 *    planted violations): a window painted at scale s matches the same
 *    window painted at 4s and box-filtered down to s (the label as an ideal
 *    s-sized sampling sees it) within VECTOR_ERROR mean levels a channel
 *    (measured: 1.20 at worst, the 16C at 0.15). The planted violations are
 *    what a frontend did before: the design-size bitmap resampled to s,
 *    bilinear when enlarging (soft edges) and nearest when reducing (dropped
 *    strokes). On the same windows each is at least RESAMPLED_FACTOR times
 *    the vector render's error and at least RESAMPLED_MIN levels (measured:
 *    7.4 times at worst, the 16C at 0.3; 1.00 levels at least, the 41C at
 *    0.8), so the measure tells a vector render from a scaled bitmap. */
#define VECTOR_ERROR 1.5
#define RESAMPLED_FACTOR 4.0
#define RESAMPLED_MIN 0.75
static double channel_error(const uint32_t *a, const uint32_t *b, size_t n) {
  double sum = 0;
  for (size_t i = 0; i < n; i++)
    for (int s = 0; s < 24; s += 8) sum += abs((int)(a[i] >> s & 255) - (int)(b[i] >> s & 255));
  return sum / (3.0 * n);
}
/* The 4x window box-filtered to one pixel per 4x4 block. */
static uint32_t *box_down4(const uint32_t *big, int w, int h) {
  uint32_t *out = malloc((size_t)w * h * sizeof *out);
  CHECK(out);
  for (int y = 0; y < h; y++)
    for (int x = 0; x < w; x++) {
      unsigned c[3] = {0, 0, 0};
      for (int j = 0; j < 4; j++)
        for (int i = 0; i < 4; i++) {
          uint32_t p = big[(size_t)(4 * y + j) * (4 * w) + 4 * x + i];
          c[0] += p >> 16 & 255; c[1] += p >> 8 & 255; c[2] += p & 255;
        }
      out[(size_t)y * w + x] = 0xff000000u | (c[0] + 8) / 16 << 16 | (c[1] + 8) / 16 << 8 | (c[2] + 8) / 16;
    }
  return out;
}
/* Planted violation: the design-size bitmap resampled to scale s, for the
   window (x, y, w, h) of the s-scaled label: bilinear enlarging, nearest
   reducing (as a canvas or a StretchBlt without filtering does). */
static uint32_t *resampled(const uint32_t *design, int dw, int dh, double s, int x, int y, int w, int h) {
  uint32_t *out = malloc((size_t)w * h * sizeof *out);
  CHECK(out);
  for (int j = 0; j < h; j++)
    for (int i = 0; i < w; i++) {
      double u = (x + i + 0.5) / s - 0.5, v = (y + j + 0.5) / s - 0.5;
      if (s < 1) {
        int ui = (int)lround(u), vi = (int)lround(v);
        ui = ui < 0 ? 0 : ui >= dw ? dw - 1 : ui; vi = vi < 0 ? 0 : vi >= dh ? dh - 1 : vi;
        out[(size_t)j * w + i] = design[(size_t)vi * dw + ui];
        continue;
      }
      int u0 = (int)floor(u), v0 = (int)floor(v);
      double fu = u - u0, fv = v - v0;
      double c[3] = {0, 0, 0};
      for (int b = 0; b < 2; b++)
        for (int a = 0; a < 2; a++) {
          int uu = u0 + a, vv = v0 + b;
          uu = uu < 0 ? 0 : uu >= dw ? dw - 1 : uu; vv = vv < 0 ? 0 : vv >= dh ? dh - 1 : vv;
          double wgt = (a ? fu : 1 - fu) * (b ? fv : 1 - fv);
          uint32_t p = design[(size_t)vv * dw + uu];
          c[0] += wgt * (p >> 16 & 255); c[1] += wgt * (p >> 8 & 255); c[2] += wgt * (p & 255);
        }
      out[(size_t)j * w + i] = 0xff000000u | (uint32_t)lround(c[0]) << 16 | (uint32_t)lround(c[1]) << 8 | (uint32_t)lround(c[2]);
    }
  return out;
}
static void vector_sizes(void) {
  static const char *models[] = {"41c", "41cv", "41cx", "10c", "11c", "12c", "15c", "15c-192", "16c", "16c-extended"};
  static const double scales[] = {0.15, 0.3, 0.45, 0.8, 1.5, 2.5};
  double worst_vector = 0, best_planted = 1e9, worst_ratio = 1e9;
  for (unsigned m = 0; m < sizeof models / sizeof models[0]; m++) {
    int dw, dh;
    CHECK(np_back_diagram_size(models[m], &dw, &dh));
    uint32_t *design = np_back_diagram_render(models[m], &(int){0}, &(int){0});
    CHECK(design);
    for (unsigned k = 0; k < sizeof scales / sizeof scales[0]; k++) {
      double s = scales[k];
      int sw = (int)lround(dw * s), sh = (int)lround(dh * s);
      /* Sizes and windows: the whole label at s, and three windows of it. */
      if (sw * sh <= 6000 * 6000) {
        uint32_t *whole = np_back_diagram_render_view(models[m], s, 0, 0, sw, sh);
        CHECK(whole && whole[0] == design[0]);
        const int win[3][4] = {{0, 0, sw / 3 + 1, sh / 4 + 1}, {sw / 3, sh / 3, sw / 3, sh / 3},
                               {sw - sw / 5 - 1, sh - sh / 6 - 1, sw / 5 + 1, sh / 6 + 1}};
        for (int q = 0; q < 3; q++) {
          int x = win[q][0], y = win[q][1], w = win[q][2], h = win[q][3];
          uint32_t *part = np_back_diagram_render_view(models[m], s, x, y, w, h);
          CHECK(part);
          for (int j = 0; j < h; j++) {
            const uint32_t *row = whole + (size_t)(y + j) * sw + x;
            const uint32_t *clip = part + (size_t)j * w;
            if (memcmp(clip, row, (size_t)w * sizeof *clip)) {
              int i = 0;
              while (clip[i] == row[i]) i++;
              fprintf(stderr, "%s @ %.2f, pixel (%d, %d): crop %08x, whole %08x\n",
                      models[m], s, x + i, y + j, clip[i], row[i]);
              CHECK(false);
            }
          }
          free(part);
        }
        free(whole);
      }
      /* Sharpness: three 160x160 windows (the middle and two thirds of the
         label), painted at s against 4s box-filtered, and the planted
         resampled bitmap against the same reference. */
      int W = 160, H = 160;
      if (sw < W || sh < H) { W = sw < 160 ? sw : 160; H = sh < 160 ? sh : 160; }
      const double at[3][2] = {{0.5, 0.5}, {0.33, 0.66}, {0.66, 0.33}};
      double vector = 0, planted = 0;
      for (int q = 0; q < 3; q++) {
        int x = (int)(sw * at[q][0]) - W / 2, y = (int)(sh * at[q][1]) - H / 2;
        if (x < 0) x = 0; if (y < 0) y = 0;
        if (x + W > sw) x = sw - W; if (y + H > sh) y = sh - H;
        uint32_t *view = np_back_diagram_render_view(models[m], s, x, y, W, H);
        uint32_t *big = np_back_diagram_render_view(models[m], 4 * s, 4 * x, 4 * y, 4 * W, 4 * H);
        CHECK(view && big);
        uint32_t *ideal = box_down4(big, W, H), *old = resampled(design, dw, dh, s, x, y, W, H);
        vector += channel_error(view, ideal, (size_t)W * H) / 3;
        planted += channel_error(old, ideal, (size_t)W * H) / 3;
        free(view); free(big); free(ideal); free(old);
      }
      printf("  %-13s scale %.2f (%dx%d): vector %.2f, resampled design bitmap %.2f mean levels\n",
             models[m], s, sw, sh, vector, planted);
      CHECK(vector <= VECTOR_ERROR);
      if (s != 1) CHECK(planted >= RESAMPLED_FACTOR * vector && planted >= RESAMPLED_MIN);
      if (vector > worst_vector) worst_vector = vector;
      if (s != 1 && planted < best_planted) best_planted = planted;
      if (s != 1 && vector > 0 && planted / vector < worst_ratio) worst_ratio = planted / vector;
    }
    free(design);
  }
  /* Out of range: no label is painted. */
  CHECK(!np_back_diagram_render_view("15c", 0, 0, 0, 10, 10) && !np_back_diagram_render_view("15c", 17, 0, 0, 10, 10));
  CHECK(!np_back_diagram_render_view("15c", 1, 0, 0, 0, 10) && !np_back_diagram_render_view("34c", 1, 0, 0, 10, 10));
  printf("PASS vector backs: every back at %zu scales has its scaled size, windows equal the whole render, "
         "and matches the 4x-supersampled label within %.2f levels (rule %.1f); the design bitmap resampled "
         "is at least %.1f times that and %.2f levels off (planted violations, rules %.0f times, %.2f)\n",
         sizeof scales / sizeof scales[0], worst_vector, VECTOR_ERROR, worst_ratio, best_planted,
         RESAMPLED_FACTOR, RESAMPLED_MIN);
}

/* Shape floor per figure: a Voyager drawing has more than 300 shapes; a
   Classic label is a text table or an instruction card, so its floor is set
   near its real count (the 19C has 72: floor 60). */
static size_t back_art_floor(const char *model) {
  if (strncmp(model, "19c", 3) == 0) return 60;   /* 72 shapes */
  if (strncmp(model, "67", 2) == 0) return 45;    /* 51 shapes */
  if (strncmp(model, "65", 2) == 0) return 150;   /* 184 shapes */
  if (strncmp(model, "35", 2) == 0) return 300;   /* 336 shapes (the card) */
  if (strncmp(model, "45", 2) == 0) return 300;   /* the instruction card */
  if (strncmp(model, "55", 2) == 0) return 120;   /* 147 shapes */
  if (strncmp(model, "70", 2) == 0) return 250;   /* 332 shapes */
  if (strncmp(model, "80", 2) == 0) return 120;   /* 187 shapes (all text and keys) */
  return 300;
}

/* ---- the rear plates' details, as pixel probes ------
 * The 35/65/70/80 labels are drawn art whose generators (tools/make_*_back.py)
 * place everything in their scan's pixels, s of them per viewBox unit. A probe
 * maps its scan rectangle through the art's ink bounds as voyager_paint does
 * and counts the ink (the render's background is LABEL). */
static size_t probe_ink(const char *model, double s, double x0, double y0, double x1, double y1) {
  const np_back_art *a = NULL;
  for (size_t i = 0; i < np_back_art_label_count; i++)
    if (!strcmp(np_back_art_labels[i].model, model)) a = &np_back_art_labels[i];
  CHECK(a);
  int w, h;
  uint32_t *p = np_back_diagram_render(model, &w, &h);
  CHECK(p);
  double k = 2400.0 / (a->x1 - a->x0 + 16.0);
  int xa = (int)lround((x0 * s - a->x0 + 8.0) * k), xb = (int)lround((x1 * s - a->x0 + 8.0) * k);
  int ya = (int)lround((y0 * s - a->y0 + 8.0) * k), yb = (int)lround((y1 * s - a->y0 + 8.0) * k);
  if (xa > xb) { int t = xa; xa = xb; xb = t; }
  if (ya > yb) { int t = ya; ya = yb; yb = t; }
  CHECK(xa >= 0 && ya >= 0 && xb < w && yb < h);
  size_t n = 0;
  for (int y = ya; y <= yb; y++)
    for (int x = xa; x <= xb; x++)
      n += p[(size_t)y * w + x] != 0xff1a1816u;
  free(p);
  return n;
}

static const np_face_draw *legend(const np_face_draw *items, size_t count, const char *label) {
  for (size_t i = 0; i < count; i++)
    if (items[i].kind == NP_FACE_TEXT && !strcmp(items[i].text, label)) return &items[i];
  fprintf(stderr, "Missing HP-41 legend: %s\n", label);
  exit(1);
}

/* The key a 66 px label sits in: the last rounded box drawn before it. */
static const np_face_draw *key_of(const np_face_draw *items, const np_face_draw *label) {
  const np_face_draw *key = NULL;
  for (const np_face_draw *d = items; d < label; d++)
    if (d->kind == NP_FACE_RECT && d->radius > 0)
      key = d;
  CHECK(key && label->kind == NP_FACE_TEXT && label->size == 66);
  return key;
}

/* A stroked key's box straddles its outline by half the stroke; the filled
 * SHIFT does not. The edge a key shares with another is its outline's centre. */
#define EDGE_IN(k) ((k)->width / 2)

static void hp41_labels(void) {
  const char *models[] = {"41c", "41cv", "41cx"};
  uint32_t *c_pixels = NULL;
  for (size_t m = 0; m < sizeof models / sizeof models[0]; m++) {
    const bool cx = m == 2;
    int w, h;
    size_t count;
    uint32_t bg;
    np_face_draw *items = np_back_diagram_items(models[m], &count, &w, &h, &bg);
    CHECK(items);
    const np_face_draw *space = legend(items, count, "space");
    const np_face_draw *last = legend(items, count, cx ? "+REC↓" : "R/S");
    const np_face_draw *alpha = legend(items, count, "ALPHA");
    const np_face_draw *left = legend(items, count, cx ? "EXIT" : "ON");
    const np_face_draw *a = legend(items, count, "A");
    const np_face_draw *lower_a = legend(items, count, "a");
    uint32_t orange = lower_a->fill, white = last->fill;
    CHECK(space->size == 66 && last->size == 66 && left->size == 63);
    CHECK(white == 0xfff0f0ebu && orange != white);
    CHECK((orange >> 16 & 255) > (orange >> 8 & 255) && (orange >> 8 & 255) > (orange & 255));
    CHECK(alpha->x > 0.8 * w && alpha->y < left->y);
    CHECK(legend(items, count, cx ? "←12" : "APPEND")->bold);
    if (cx) CHECK(legend(items, count, "⊢")->fill == orange);
    if (!cx) {
      const char *commands[] = {"APPEND", "ASTO", "ARCL", "BST", "SST", "CLA", "←", "AVIEW", "R/S"};
      for (size_t i = 0; i < sizeof commands / sizeof commands[0]; i++)
        CHECK(legend(items, count, commands[i])->fill == white);
    }
    size_t rounded = 0, shift_keys = 0;
    int shift_x = 0, shift_y = 0;
    const np_face_draw *gold = NULL;
    double frame_top = -1, frame_bottom = -1;
    for (size_t i = 0; i < count; i++) {
      const np_face_draw *d = &items[i];
      if (d->kind == NP_FACE_TEXT) {
        CHECK(d->bold || d == alpha);
        CHECK(!strstr(d->text, "hp 41") && !strstr(d->text, "Source") && !strstr(d->text, "Recreated") &&
              !strstr(d->text, "keesvandersanden") && !strstr(d->text, "00041") &&
              strcmp(d->text, "Δ") && strcmp(d->text, "SHIFT"));
        if (d->y == 285 || (d->y >= 470 && d->y <= 2003 && (int)(d->y - 470) % 219 == 0))
          CHECK(d->size == (d->fill == orange ? 54 : 36));
      } else if (d->kind == NP_FACE_RECT && d->radius > 0) {
        CHECK(d->stroke == (cx ? white : orange) || d->fill == orange);
        if (d->fill == orange) {
          shift_keys++;
          CHECK(d->w == 172 && d->h == 94);       /* The size of the keys beside it */
          gold = d;
          shift_x = (int)d->x;
          shift_y = (int)d->y;
        }
        rounded++;
      } else if (d->kind == NP_FACE_RECT && d->h > h / 2) {
        frame_top = d->y;
        frame_bottom = d->y + d->h;
      }
    }
    CHECK(rounded == 35 && shift_keys == 1);
    /* SHIFT is the size of the keys beside it, in the first
     * column. ENTER (N) runs from SHIFT's left edge, which is also the left
     * edge of Q below it and of every four-key row, to K's right edge. */
    const np_face_draw *a_key = key_of(items, a);
    const np_face_draw *k = key_of(items, legend(items, count, "K"));
    const np_face_draw *l = key_of(items, legend(items, count, "L"));
    const np_face_draw *enter = key_of(items, legend(items, count, "N"));
    const np_face_draw *q = key_of(items, legend(items, count, "Q"));
    CHECK(gold && gold->width == 0 && gold->w == k->w - k->width && gold->w == l->w - l->width &&
          gold->h == k->h - k->width && gold->y == k->y + EDGE_IN(k));
    CHECK(gold->x == a_key->x + EDGE_IN(a_key));
    CHECK(enter->y == k->y + 219 && q->y == enter->y + 219);
    CHECK(enter->x + EDGE_IN(enter) == gold->x && enter->x + EDGE_IN(enter) == q->x + EDGE_IN(q) &&
          enter->w > k->w);
    CHECK(enter->x + enter->w - EDGE_IN(enter) == k->x + k->w - EDGE_IN(k));
    /* O, P and ← stay in the third, fourth and fifth columns, under L, M and
     * SST (the CX: REC↓), a key's gap after ENTER. */
    const np_face_draw *o_key = key_of(items, legend(items, count, "O"));
    const np_face_draw *p_key = key_of(items, legend(items, count, "P"));
    const np_face_draw *back = key_of(items, legend(items, count, "←"));
    const np_face_draw *fifth = key_of(items, legend(items, count, cx ? "REC↓" : "SST"));
    CHECK(o_key->y == enter->y && p_key->y == enter->y && back->y == enter->y);
    CHECK(o_key->x == l->x && p_key->x == key_of(items, legend(items, count, "M"))->x &&
          back->x + back->w / 2 == fifth->x + fifth->w / 2);
    CHECK(o_key->x + EDGE_IN(o_key) - (enter->x + enter->w - EDGE_IN(enter)) ==
          l->x + EDGE_IN(l) - (k->x + k->w - EDGE_IN(k)));
    for (const char *label = "UY:"; *label; label++) {
      char one[2] = {*label, 0};
      const np_face_draw *first_key = key_of(items, legend(items, count, one));
      CHECK(first_key->x + EDGE_IN(first_key) == q->x + EDGE_IN(q));
    }
    CHECK(frame_top > 0 && frame_bottom < h);
    size_t pairs = 0, screens = 0;
    for (size_t i = 0; i < count; i++) {
      const np_face_draw *d = &items[i];
      if (d->kind != NP_FACE_RECT || !d->stroke || d->radius) continue;
      if (d->y == frame_top && d->h < h / 2) {
        CHECK(alpha->y > d->y + d->h - 25 && alpha->y < d->y + d->h);
        screens++;
      }
      if (d->y > alpha->y && d->y < left->y && d->y + d->h > left->y && d->w > w / 3)
        pairs++;
    }
    CHECK(screens == 1 && pairs == 2 && a->y > left->y);
    int last_baseline = (int)last->y;
    const np_face_draw *one = legend(items, count, "1");
    int one_x = (int)one->x, one_y = (int)one->y;
    const np_face_draw *o = legend(items, count, "O");
    int ox = (int)o->x, angle_y = (int)o->y - 88;
    free(items);

    uint32_t *pixels = np_back_diagram_render(models[m], &w, &h);
    CHECK(pixels && w == 1200 && h == 2200);
    if (m == 0) {
      /* The Heros 1 retains the natural widths of its upright stroke
         and flag. */
      int left_ink = one_x + 30, right_ink = one_x - 30, foot = 0;
      for (int y = one_y - 50; y < one_y; y++) {
        for (int x = one_x - 30; x < one_x + 30; x++) {
          if (pixels[(size_t)y * w + x] == bg) continue;
          if (x < left_ink) left_ink = x;
          if (x > right_ink) right_ink = x;
          if (y == one_y - 4) foot++;
        }
      }
      CHECK(right_ink - left_ink + 1 >= 16 && right_ink - left_ink + 1 <= 19);
      CHECK(foot >= 8 && foot <= 10);
    }
    for (int y = shift_y + 21; y < shift_y + 94 - 21; y++)
      for (int x = shift_x + 21; x < shift_x + 172 - 21; x++)
        CHECK(pixels[(size_t)y * w + x] == orange);
    /* Sample the measured angle's lower arm, the opening in its middle,
       and the arc where it meets the lower arm. */
    CHECK(pixels[(size_t)(angle_y - 3) * w + ox + 15] == orange);
    CHECK(pixels[(size_t)(angle_y - 10) * w + ox - 3] == bg);
    CHECK(pixels[(size_t)(angle_y - 10) * w + ox + 6] == orange);
    CHECK(pixels[(size_t)(angle_y - 10) * w + ox + 15] == bg);
    /* The bottom of the keyboard has no source line. Check the frame's
       interior and the margin below it, leaving room for its outline. */
    for (int y = last_baseline + 50; y < h; y++)
      for (int x = 100; x < w - 100; x++)
        if (y < frame_bottom - 15 || y > frame_bottom) CHECK(pixels[(size_t)y * w + x] == bg);
    /* Check a tight crop crossing the angle at the renderer limits and at
       Android's 8x zoom ceiling. A one-pixel inset shifts the clip origin
       without shifting the sampling grid. */
    const double scales[] = {1.0 / 64, 1, 8, 16};
    for (size_t i = 0; i < sizeof scales / sizeof scales[0]; i++) {
      double s = scales[i];
      int x = (int)floor(ox * s) - 25, y = (int)floor(angle_y * s) - 25;
      uint32_t *view = np_back_diagram_render_view(models[m], s, x, y, 50, 50);
      uint32_t *inset = np_back_diagram_render_view(models[m], s, x + 1, y + 1, 48, 48);
      CHECK(view && inset);
      for (int row = 0; row < 48; row++)
        CHECK(!memcmp(inset + row * 48, view + (row + 1) * 50 + 1, 48 * sizeof *inset));
      size_t angle_ink = 0;
      for (int row = 0; row < 25; row++)
        for (int col = 0; col < 50; col++)
          angle_ink += view[row * 50 + col] != bg;
      CHECK(angle_ink);
      free(inset);
      free(view);
    }
    if (m == 0) c_pixels = pixels;
    if (m == 1) CHECK(!memcmp(c_pixels, pixels, (size_t)w * h * sizeof *pixels));
    if (m > 0) free(pixels);
  }
  free(c_pixels);
}

/* The Collector's Editions' labels are the 15C's and 16C's reversed: the same
   art in black on brushed silver. */
static int luma(uint32_t c) { return (int)(((c >> 16 & 255) + (c >> 8 & 255) + (c & 255)) / 3); }
static void collector_labels(void) {
  CHECK(!strcmp(np_back_diagram_id("15c", "HP 15c CE"), "15c-ce"));
  CHECK(!strcmp(np_back_diagram_id("16c", "HP 16c CE"), "16c-ce"));
  CHECK(!strcmp(np_back_diagram_id("15c", "15C Programmable Scientific Calculator"), "15c"));
  CHECK(!strcmp(np_back_diagram_id("12c", "HP 15c CE"), "12c") && !strcmp(np_back_diagram_id("16c", NULL), "16c"));
  for (const char *m[] = {"15c", "16c", NULL}, **p = m; *p; p++) {
    char ce[16];
    snprintf(ce, sizeof ce, "%s-ce", *p);
    CHECK(np_back_diagram_available(ce) && np_back_diagram_reflowable(ce));
    for (int portrait = 0; portrait < 2; portrait++) {
      int w, h, cw, ch;
      uint32_t *plain = np_back_diagram_render(np_back_diagram_orient(*p, portrait), &w, &h);
      uint32_t *metal = np_back_diagram_render(np_back_diagram_orient(ce, portrait), &cw, &ch);
      CHECK(plain && metal && w == cw && h == ch);
      size_t inked = 0, black = 0, ground = 0, light = 0;
      int darkest = 255, lightest = 0;
      for (size_t i = 0; i < (size_t)w * h; i++) {
        if (plain[i] == 0xffe8e8e4u) { inked++; black += metal[i] == 0xff121212u; }
        if (plain[i] == 0xff1a1816u) {
          ground++;
          int v = luma(metal[i]);
          light += v > 180;
          if (v < darkest) darkest = v;
          if (v > lightest) lightest = v;
        }
      }
      printf("%s portrait=%d: %zu of %zu ink pixels black\n", ce, portrait, black, inked);
      CHECK(inked > 1000 && black * 1000 >= inked * 999);   /* the writing, black */
      CHECK(ground > inked && light == ground);     /* the ground, all silver */
      CHECK(lightest - darkest > 20);               /* brushed and shaded, not flat */
      /* A window is the same part of the whole render, metal and all. */
      uint32_t *part = np_back_diagram_render_view(np_back_diagram_orient(ce, portrait), 1.0, w / 3, h / 4, 500, 300);
      CHECK(part);
      for (int y = 0; y < 300; y++)
        CHECK(!memcmp(part + (size_t)y * 500, metal + (size_t)(h / 4 + y) * w + w / 3, 500 * sizeof *part));
      free(part); free(plain); free(metal);
    }
  }
  printf("PASS Collector's Edition back labels: black on brushed silver, both layouts\n");
}
int main(void) {
  np_raster_font fonts[2] = {{np_back_font_regular, np_back_font_regular_size}, {np_back_font_bold, np_back_font_bold_size}};
  static const struct { const char *model; int w, h; uint32_t bg; } expect[] = {
    {"41c", 1200, 2200, 0xff121212u}, {"41cv", 1200, 2200, 0xff121212u}, {"41cx", 1200, 2200, 0xff121212u},
    {"10c", 2400, 0, 0xff1a1816u}, {"11c", 2400, 0, 0xff1a1816u}, {"12c", 2400, 0, 0xff1a1816u},
    {"15c", 2400, 0, 0xff1a1816u}, {"15c-192", 2400, 0, 0xff1a1816u},
    {"16c", 2400, 0, 0xff1a1816u}, {"16c-extended", 2400, 0, 0xff1a1816u}};
  for (unsigned m = 0; m < sizeof expect / sizeof expect[0]; m++) {
    CHECK(np_back_diagram_available(expect[m].model) && !np_back_photo(expect[m].model));
    size_t count; int w, h; uint32_t bg;
    np_face_draw *items = np_back_diagram_items(expect[m].model, &count, &w, &h, &bg);
    bool art = strncmp(expect[m].model, "41", 2) != 0;
    CHECK(items && (art ? count == 0 : count >= 40u) && w == expect[m].w && bg == expect[m].bg);
    CHECK(art ? h > 800 && h < 2400 : h == expect[m].h);
    for (size_t i = 0; i < count; i++)
      if (items[i].kind == NP_FACE_TEXT) CHECK(np_raster_covers(&fonts[items[i].bold ? 1 : 0], items[i].text));
    free(items);
    uint32_t *pixels = np_back_diagram_render(expect[m].model, &w, &h);
    CHECK(pixels && w == expect[m].w && (art || h == expect[m].h));
    CHECK(pixels[0] == bg && pixels[(size_t)w * h - 1] == bg);
    size_t ink = 0;
    for (size_t i = 0; i < (size_t)w * h; i++) ink += pixels[i] != bg;
    CHECK(ink > (size_t)w * h / 100 && ink < (size_t)w * h / 2);
    if (art) { /* no credit line: the top and bottom 40 rows are bare label */
      for (int y = 0; y < 40; y++)
        for (int x = 0; x < w; x++)
          CHECK(pixels[(size_t)y * w + x] == bg && pixels[(size_t)(h - 1 - y) * w + x] == bg);
    }
    char name[64]; snprintf(name, sizeof name, "back-%s.ppm", expect[m].model);
    FILE *f = fopen(name, "wb"); CHECK(f);
    fprintf(f, "P6 %d %d 255\n", w, h);
    for (size_t i = 0; i < (size_t)w * h; i++) { unsigned char rgb[3] = {pixels[i] >> 16, pixels[i] >> 8, pixels[i]}; fwrite(rgb, 1, 3, f); }
    fclose(f);
    printf("%-13s %4dx%-4d %zu draw items, %.1f%% ink\n", expect[m].model, w, h, count, 100.0 * ink / ((size_t)w * h));
    free(pixels);
  }
  hp41_labels();
  for (const char *none[] = {"34c", NULL}, **p = none; *p; p++)
    CHECK(!np_back_diagram_available(*p) && !np_back_diagram_render(*p, &(int){0}, &(int){0}));
  /* The HP-35 and the red-dot HP-35 have their instruction card (and its portrait). */
  for (const char *card[] = {"35", "35-early", "35-portrait", "35-early-portrait", "45", "45-portrait", "55", "55-portrait", "70", "70-portrait", "80", "80-portrait", NULL}, **p = card; *p; p++) {
    int cw_, ch_;
    uint32_t *pix = np_back_diagram_render(*p, &cw_, &ch_);
    CHECK(np_back_diagram_available(*p) && pix && cw_ > 0 && ch_ > 0);
    free(pix);
  }
  /* The 35's EXAMPLE expression sits in a merged cell
     (columns 4-12, x 319-983 in the scan): no rule crosses it at y 1157, the
     verticals between columns 9-12 are absent inside it, and the rule still
     spans the first 3 and last 5 columns outside it. */
  {
    double s = 150.0 / 1396.0;
    CHECK(probe_ink("35", s, 565, 1156, 620, 1157) == 0);      /* was the rule through the expression */
    CHECK(probe_ink("35", s, 759, 1162, 761, 1183) == 0);      /* was the columns 9/10 divider */
    CHECK(probe_ink("35", s, 834, 1162, 836, 1183) == 0);      /* was the 10/11 divider */
    CHECK(probe_ink("35", s, 907, 1162, 909, 1183) == 0);      /* was the 11/12 divider */
    CHECK(probe_ink("35", s, 60, 1156, 300, 1158) > 600);      /* the rule through the first 3 columns */
    CHECK(probe_ink("35", s, 990, 1156, 1340, 1158) > 900);    /* and the last 5 */
  }
  /* The 65's W/PRGM-RUN switch shows its slider pushed
     over to RUN, flush against the slot's right end. */
  {
    double s = 145.5 / 1455.0;
    CHECK(probe_ink("65", s, 1033, 123, 1051, 125) == 0);      /* was the slider 2/3 over */
    CHECK(probe_ink("65", s, 1110, 123, 1124, 125) > 6);       /* the gap beside RUN, now the slider */
  }
  /* The 70's stack letters sit clear of the grid, the
     arithmetic example carries its rule below the expression and none above
     it, and the keycap lettering is centred in its boxes. */
  {
    double s = 150.0 / 1784.0;
    CHECK(probe_ink("70", s, 180, 268, 215, 270) == 0);        /* T was crossing the box top */
    CHECK(probe_ink("70", s, 233, 307, 253, 310) == 0);        /* z was at its row's rule */
    CHECK(probe_ink("70", s, 500, 187, 610, 193) == 0);        /* ENTER↑ rode the keycap's top */
    CHECK(probe_ink("70", s, 500, 197, 610, 213) > 50);        /* and still covers the keycap */
    CHECK(probe_ink("70", s, 1440, 190, 1475, 194) == 0);      /* the × key likewise */
    CHECK(probe_ink("70", s, 640, 486, 1090, 488) < 450);      /* no rule above the formula */
    CHECK(probe_ink("70", s, 280, 486, 580, 488) > 800);       /* the top rule runs to the cell */
    CHECK(probe_ink("70", s, 670, 525, 732, 525) >= 58);       /* the rule below seals the row */
  }
  /* The 80's AC and DC switches depict ON with the
     slider to the right; the OFF switch keeps its slider at the left. */
  {
    double s = 150.0 / 1284.0;
    CHECK(probe_ink("80", s, 576, 121, 590, 123) > 10);        /* OFF: the slider still left */
    CHECK(probe_ink("80", s, 1063, 121, 1072, 123) == 0);      /* AC ON: was drawn left */
    CHECK(probe_ink("80", s, 1104, 121, 1112, 123) > 6);       /* now at the right */
    CHECK(probe_ink("80", s, 440, 157, 452, 159) == 0);        /* DC ON: was drawn left */
    CHECK(probe_ink("80", s, 484, 157, 492, 159) > 6);         /* now at the right */
  }
  printf("PASS rear-plate probes: the 35's EXAMPLE cell clear, the 65's slider at RUN, the 70's stack, keycaps and example rules, the 80's ON sliders right\n");
  /* The art: every Voyager label present, its own inks dark, its ink bounds
     inside its viewBox; the 12C painted gold and the others silver. */
  for (size_t i = 0; i < np_back_art_label_count; i++) {
    const np_back_art *art = &np_back_art_labels[i];
    for (size_t s = 0; s < art->count; s++) {
      uint32_t c = art->colours[art->shapes[s].colour];
      CHECK(((c >> 16 & 255) + (c >> 8 & 255) + (c & 255)) / 3 < 64 || (c & 0xffffffu) == 0xd4af37u /* gold keys */ || (c & 0xffffffu) == 0x3aa6d9u /* the 65's blue g keys */);
    }
    CHECK(art->x0 >= 0 && art->y0 >= 0 && art->x1 <= art->width && art->y1 <= art->height && art->count > back_art_floor(art->model));
  }
  CHECK(np_back_art_label_count == 28);       /* fourteen labels (five Voyager, the 19C, the 67, the 65, the 35 pair, the 45, the 55, the 70 and the 80), each with its portrait */
  {
    int w, h;
    uint32_t *gold = np_back_diagram_render("12c", &w, &h), *silver = np_back_diagram_render("15c", &(int){0}, &(int){0});
    CHECK(gold && silver);
    size_t golden = 0, silvery = 0;
    for (size_t i = 0; i < (size_t)w * h; i++) golden += gold[i] == 0xffdec48cu;
    for (size_t i = 0; i < (size_t)2400 * 1000; i++) silvery += silver[i] == 0xffe8e8e4u;
    CHECK(golden > 10000 && silvery > 10000);
    free(gold); free(silver);
  }
  /* A portrait window shows a Voyager's label rearranged -
     its regions stacked, taller than wide, the same ink moved whole (the
     portrait render's ink is the landscape's within rasterisation noise);
     other models keep their label either way. */
  for (const char *m[] = {"10c", "11c", "12c", "15c", "16c", NULL}, **p = m; *p; p++) {
    char id[32]; snprintf(id, sizeof id, "%s-portrait", *p);
    CHECK(!strcmp(np_back_diagram_orient(*p, true), id) && !strcmp(np_back_diagram_orient(*p, false), *p));
    /* Such a label reflows (a window may take any shape); the HP-41s' is fixed. */
    CHECK(np_back_diagram_reflowable(*p));
    CHECK(!strcmp(np_back_diagram_orient("41cv", true), "41cv"));
    int w = 0, h = 0, lw = 0, lh = 0;
    CHECK(np_back_diagram_size(id, &w, &h) && w == 2400 && h > w);
    uint32_t *p_pixels = np_back_diagram_render(id, &w, &h);
    uint32_t *l_pixels = np_back_diagram_render(*p, &lw, &lh);
    CHECK(p_pixels && l_pixels);
    size_t p_ink = 0, l_ink = 0;
    for (size_t i = 0; i < (size_t)w * h; i++) p_ink += p_pixels[i] != 0xff1a1816u;
    for (size_t i = 0; i < (size_t)lw * lh; i++) l_ink += l_pixels[i] != 0xff1a1816u;
    if (!strcmp(*p, "12c")) {
      /* The narrow statistics table begins beside the top of the main table
       * in landscape and below it, centered, in portrait. */
      CHECK(lw > lh);
      int upper_right = 0, lower_right = 0;
      for (int x = lw * 94 / 100; x < lw * 98 / 100; x++) {
        upper_right += l_pixels[(size_t)(lh / 10) * lw + x] != l_pixels[0];
        lower_right += l_pixels[(size_t)(lh * 3 / 4) * lw + x] != l_pixels[0];
      }
      CHECK(upper_right > 0 && lower_right == 0);
      CHECK(p_pixels[(size_t)(h * 4 / 5) * w + w / 2] != p_pixels[0]);
      CHECK(p_pixels[(size_t)(h * 4 / 5) * w + w / 4] == p_pixels[0]);
    }
    CHECK(p_ink > l_ink / 2 && p_ink > 1000);          /* its own ink, not a blank */
    free(p_pixels); free(l_pixels);
  }
  /* The Classics' labels reflow too (their portrait twins); the HP-41s' and a
     model without a label do not. */
  for (const char *m[] = {"65", "35", "35-early", "45", "55", "70", "80", "19c", "67", NULL}, **p = m; *p; p++)
    CHECK(np_back_diagram_reflowable(*p));
  CHECK(!np_back_diagram_reflowable("41c") && !np_back_diagram_reflowable("41cv") && !np_back_diagram_reflowable("41cx"));
  CHECK(!np_back_diagram_reflowable(NULL) && !np_back_diagram_reflowable("25c"));
  /* No back photographs remain. */
  for (const char *m[] = {"10c", "11c", "12c", "15c", "15c-192", "16c", "16c-extended", "41cx", NULL}, **p = m; *p; p++)
    CHECK(!np_back_photo(*p));
  printf("PASS drawn back labels: two HP-41 legend sets with blank orange shift keys and larger orange legends; seven Voyagers as drawn art; fonts cover every string\n");
  vector_sizes();
  collector_labels();
  return 0;
}
