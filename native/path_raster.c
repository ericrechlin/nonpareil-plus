/* SPDX-License-Identifier: GPL-2.0-or-later
 * Filled-path rasterizer for the drawn back labels (native/back_art.h).
 * Curves are flattened to edges; each pixel row is sampled on 16
 * sub-scanlines, and on each the spans inside the path (nonzero or even-odd)
 * add their exact horizontal coverage, so a pixel's coverage is the area
 * fraction the path holds, to 1/16 vertically.
 */
#include "back_art.h"
#include "path_raster.h"
#include <math.h>
#include <stdlib.h>
#include <string.h>

#define SUB 16
typedef struct { double x0, y0, x1, y1; int dir; } edge;
typedef struct { edge *e; size_t n, cap; } edges;
typedef struct { double x; int dir; } crossing;

static bool push(edges *E, double x0, double y0, double x1, double y1) {
  if (y0 == y1) return true;  /* horizontal edges never cross a sub-scanline */
  if (E->n == E->cap) {
    size_t cap = E->cap ? E->cap * 2 : 256;
    edge *g = realloc(E->e, cap * sizeof *g);
    if (!g) return false;
    E->e = g; E->cap = cap;
  }
  edge *d = &E->e[E->n++];
  if (y0 < y1) *d = (edge){x0, y0, x1, y1, 1};
  else *d = (edge){x1, y1, x0, y0, -1};
  return true;
}
static int by_x(const void *a, const void *b) {
  double d = ((const crossing *)a)->x - ((const crossing *)b)->x;
  return d < 0 ? -1 : d > 0;
}
/* Add the span [a, b) (pixels) with weight w to the coverage row. */
static void span(float *row, int width, double a, double b, float w) {
  if (a < 0) a = 0;
  if (b > width) b = width;
  if (b <= a) return;
  int ia = (int)a, ib = (int)b;
  if (ia == ib) { row[ia] += w * (float)(b - a); return; }
  row[ia] += w * (float)(ia + 1 - a);
  for (int i = ia + 1; i < ib; i++) row[i] += w;
  if (ib < width) row[ib] += w * (float)(b - ib);
}
static void blend(uint32_t *p, uint32_t c, float cov) {
  if (cov <= 0) return;
  if (cov >= 1) { *p = c; return; }
  uint32_t o = *p, r = 0xff000000u;
  for (int s = 0; s < 24; s += 8) {
    double v = ((o >> s) & 255) * (1 - cov) + ((c >> s) & 255) * cov;
    r |= (uint32_t)lround(v) << s;
  }
  *p = r;
}

static bool rasterize(edges E, uint32_t *pixels, int width, int height,
                      uint32_t colour, bool evenodd, bool alpha) {
  if (!E.n) return true;
  bool ok = true;
  double y0 = E.e[0].y0, y1 = E.e[0].y1, x0 = fmin(E.e[0].x0, E.e[0].x1), x1 = fmax(E.e[0].x0, E.e[0].x1);
  for (size_t i = 1; i < E.n; i++) {
    y0 = fmin(y0, E.e[i].y0); y1 = fmax(y1, E.e[i].y1);
    x0 = fmin(x0, fmin(E.e[i].x0, E.e[i].x1)); x1 = fmax(x1, fmax(E.e[i].x0, E.e[i].x1));
  }
  int top = (int)floor(fmax(y0, 0)), bottom = (int)ceil(fmin(y1, height));
  int left = (int)floor(fmax(x0, 0)), right = (int)ceil(fmin(x1, width));
  float *row = NULL;
  crossing *cross = NULL;
  if (bottom > top && right > left) {
    row = calloc((size_t)(right - left) + 1, sizeof *row);
    cross = malloc(E.n * sizeof *cross);
    ok = row && cross;
  }
  /* A shape wholly beside the buffer (a window of a label) has rows in
     range but no columns: nothing to paint. */
  for (int y = top; ok && row && y < bottom; y++) {
    memset(row, 0, ((size_t)(right - left) + 1) * sizeof *row);
    bool any = false;
    for (int s = 0; s < SUB; s++) {
      double ys = y + (s + 0.5) / SUB;
      size_t n = 0;
      for (size_t i = 0; i < E.n; i++) {
        const edge *e = &E.e[i];
        if (ys < e->y0 || ys >= e->y1) continue;
        cross[n].x = e->x0 + (e->x1 - e->x0) * (ys - e->y0) / (e->y1 - e->y0) - left;
        cross[n++].dir = e->dir;
      }
      if (n < 2) continue;
      qsort(cross, n, sizeof *cross, by_x);
      int wind = 0;
      for (size_t i = 0; i + 1 < n; i++) {
        wind += cross[i].dir;
        bool inside = evenodd ? (wind & 1) : wind != 0;
        if (inside) { span(row, right - left, cross[i].x, cross[i + 1].x, 1.0f / SUB); any = true; }
      }
    }
    if (any)
      for (int x = left; x < right; x++) {
        uint32_t *pixel = &pixels[(size_t)y * width + x];
        float coverage = row[x - left];
        if (alpha)
          *pixel = (uint32_t)lround(fmin(1, coverage) * 255) << 24;
        else
          blend(pixel, colour, coverage);
      }
  }
  free(row); free(cross);
  return ok;
}

bool np_path_fill(uint32_t *pixels, int width, int height, const uint8_t *ops, size_t op_count,
                  const int16_t *xy, double scale, double dx, double dy, uint32_t colour, bool evenodd) {
  edges E = {0};
  double k = scale / NP_BACK_ART_UNIT, cx = 0, cy = 0, sx = 0, sy = 0;
  bool open = false, ok = true;
  size_t j = 0;
  for (size_t i = 0; i < op_count && ok; i++) {
    switch (ops[i]) {
    case NP_BACK_ART_MOVE:
      if (open && (cx != sx || cy != sy)) ok = push(&E, cx, cy, sx, sy);
      cx = sx = xy[j] * k + dx; cy = sy = xy[j + 1] * k + dy; j += 2; open = true;
      break;
    case NP_BACK_ART_LINE: {
      double x = xy[j] * k + dx, y = xy[j + 1] * k + dy; j += 2;
      ok = push(&E, cx, cy, x, y); cx = x; cy = y;
      break;
    }
    case NP_BACK_ART_CUBIC: {
      double p[8] = {cx, cy};
      for (int q = 0; q < 3; q++) { p[2 + 2 * q] = xy[j] * k + dx; p[3 + 2 * q] = xy[j + 1] * k + dy; j += 2; }
      double len = hypot(p[2] - p[0], p[3] - p[1]) + hypot(p[4] - p[2], p[5] - p[3]) + hypot(p[6] - p[4], p[7] - p[5]);
      int n = (int)ceil(sqrt(len * 4)) + 1;  /* error well under 1/16 pixel */
      if (n > 256) n = 256;
      for (int s = 1; s <= n && ok; s++) {
        double t = (double)s / n, u = 1 - t;
        double x = u * u * u * p[0] + 3 * u * u * t * p[2] + 3 * u * t * t * p[4] + t * t * t * p[6];
        double y = u * u * u * p[1] + 3 * u * u * t * p[3] + 3 * u * t * t * p[5] + t * t * t * p[7];
        ok = push(&E, cx, cy, x, y); cx = x; cy = y;
      }
      break;
    }
    case NP_BACK_ART_CLOSE:
      if (open && (cx != sx || cy != sy)) ok = push(&E, cx, cy, sx, sy);
      cx = sx; cy = sy;
      break;
    default:
      ok = false;
    }
  }
  if (ok && open && (cx != sx || cy != sy)) ok = push(&E, cx, cy, sx, sy);
  if (ok)
    ok = rasterize(E, pixels, width, height, colour, evenodd, false);
  free(E.e);
  return ok;
}

static bool polygon_ring(edges *E, const double *x, const double *y, int count,
                         double x0, double y0, double sx, double sy) {
  for (int i = 0, j = count - 1; i < count; j = i++)
    if (!push(E, (x[j] - x0) * sx, (y[j] - y0) * sy,
                 (x[i] - x0) * sx, (y[i] - y0) * sy))
      return false;
  return true;
}

bool np_path_polygon_alpha(uint32_t *pixels, int width, int height, const np_face_polygon *p,
                           double x0, double y0, double sx, double sy) {
  edges E = {0};
  bool ok = polygon_ring(&E, p->x, p->y, p->count, x0, y0, sx, sy);
  for (int h = 0; ok && h < p->holes; h++)
    ok = polygon_ring(&E, p->hole_x[h], p->hole_y[h], p->hole_count[h], x0, y0, sx, sy);
  if (ok)
    ok = rasterize(E, pixels, width, height, 0, true, true);
  free(E.e);
  return ok;
}
