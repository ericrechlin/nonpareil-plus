/* SPDX-License-Identifier: GPL-2.0-or-later */
#ifndef NP_ASPECT_SIZING_H
#define NP_ASPECT_SIZING_H
/* Interactive resizing that keeps the skin's aspect ratio (WM_SIZING), so
   the calculator fills the client area with no bars.  Pure: shared by the
   Win32 shell and its host test.

   Edge codes are the WMSZ_* values.  The rectangle is the proposed window
   rectangle; frame_w/frame_h are the window-minus-client sizes measured on
   the live window (they include a wrapped menu bar); extra_h is client
   height above the calculator (card strip).  Side edges make the other
   dimension follow; corners follow whichever dimension implies the larger
   scale, and the corner opposite the dragged one stays put.  min_w/min_h
   are the system minimum window size: when a minimum wins, the result is
   the smallest window with the right aspect that satisfies it. */
#include <math.h>
#include <stdio.h>
#include <string.h>
#include <stdbool.h>
enum { NP_SZ_LEFT = 1, NP_SZ_RIGHT, NP_SZ_TOP, NP_SZ_TOPLEFT, NP_SZ_TOPRIGHT,
       NP_SZ_BOTTOM, NP_SZ_BOTTOMLEFT, NP_SZ_BOTTOMRIGHT };
typedef struct { long left, top, right, bottom; } np_sizing_rect;
/* Dragging a bitmap face snaps to 0.5x and to every half step from 1x
   (1x, 1.5x, 2x, 2.5x, ...), within 0.05x of 0.5x and 0.1x of
   the others; the drag tracks normally outside those bands. Adaptive faces
   are not snapped (win32.c passes one_x 0). */
static inline double np_snap_resize_scale(double scale, double one_x) {
  if (one_x <= 0) return scale;
  const double relative = scale / one_x;
  if (relative >= 0.45 && relative <= 0.55) return 0.5 * one_x;
  const double half = round(relative * 2) / 2;
  return half >= 1 && relative >= half - 0.1 && relative <= half + 0.1 ? half * one_x : scale;
}

static inline bool np_aspect_sizing_snap(int edge, np_sizing_rect *r, long frame_w,
                                         long frame_h, long extra_h, long content_w,
                                         long content_h, long min_w, long min_h, double one_x) {
  if (!r || content_w <= 0 || content_h <= 0 || edge < NP_SZ_LEFT ||
      edge > NP_SZ_BOTTOMRIGHT)
    return false;
  double cw = (double)(r->right - r->left - frame_w);
  double ch = (double)(r->bottom - r->top - frame_h - extra_h);
  double sx = cw / content_w, sy = ch / content_h, scale;
  if (edge == NP_SZ_LEFT || edge == NP_SZ_RIGHT) scale = sx;
  else if (edge == NP_SZ_TOP || edge == NP_SZ_BOTTOM) scale = sy;
  else scale = sx > sy ? sx : sy;
  scale = np_snap_resize_scale(scale, one_x);
  /* Never smaller than the system minimum window in either dimension. */
  double min_scale = (double)(min_w - frame_w) / content_w;
  double min_scale_h = (double)(min_h - frame_h - extra_h) / content_h;
  if (min_scale_h > min_scale) min_scale = min_scale_h;
  if (min_scale < 1.0 / content_w) min_scale = 1.0 / content_w;
  if (scale < min_scale) scale = min_scale;
  long width = frame_w + lround(content_w * scale);
  long height = frame_h + extra_h + lround(content_h * scale);
  bool from_left = edge == NP_SZ_LEFT || edge == NP_SZ_TOPLEFT || edge == NP_SZ_BOTTOMLEFT;
  bool from_top = edge == NP_SZ_TOP || edge == NP_SZ_TOPLEFT || edge == NP_SZ_TOPRIGHT;
  if (from_left) r->left = r->right - width; else r->right = r->left + width;
  if (from_top) r->top = r->bottom - height; else r->bottom = r->top + height;
  return true;
}
static inline bool np_aspect_sizing(int edge, np_sizing_rect *r, long frame_w,
                                    long frame_h, long extra_h, long content_w,
                                    long content_h, long min_w, long min_h) {
  return np_aspect_sizing_snap(edge, r, frame_w, frame_h, extra_h,
                               content_w, content_h, min_w, min_h, 0);
}
/* Which drags keep the proportions. A bitmap skin always
   keeps its aspect. An adaptive face stretches freely (that is its point)
   unless View > Keep Proportions is on, and holding Ctrl while dragging an
   edge or corner switches to the other behaviour for that drag. A kept
   adaptive face uses its natural (design) aspect. */
static inline bool np_keep_proportions(bool adaptive, bool keep_setting, bool ctrl) {
  return !adaptive || keep_setting != ctrl;
}
/* 1x is 600 px on the skin's long edge at 100% (96 dpi), scaled by the
   monitor's DPI, so calculators open comparably sized whatever their art
   (was 800, so that 1x fits a 1080p laptop at 150%). The HP-01
   is small and keeps its proportion: 300 px (was 400). dpi below 96 is taken
   as 96; a skin with no size (width or height <= 0) has scale 1. */
static inline double np_one_x_scale(const char *model, long width, long height, int dpi) {
  if (width <= 0 || height <= 0) return 1;
  if (dpi < 96) dpi = 96;
  long target = (model && !strcmp(model, "01") ? 300L : 600L) * dpi / 96;
  return (double)target / (width > height ? width : height);
}
/* ModelZoom registry values are in ten-thousandths of 1x. Zero means
   the window should open at its default size. */
enum { NP_ZOOM_UNITS = 10000 };
static inline bool np_zoom_storable(double zoom) {
  return zoom >= .1 && zoom <= 32;
}
static inline unsigned np_zoom_encode(double zoom) {
  return np_zoom_storable(zoom) ? (unsigned)(zoom * NP_ZOOM_UNITS + .5) : 0;
}
static inline double np_zoom_decode(unsigned value) {
  double zoom = (double)value / NP_ZOOM_UNITS;
  return np_zoom_storable(zoom) ? zoom : 0;
}

/* The View menu's sizes, as multiples of 1x: 0.5x, 0.75x and
   1x, then every 0.5x up to the largest the monitor's work area holds, and
   at least to 3x, so that on a small monitor the sizes above what fits are
   there to gray and on a large one (a 4K monitor at 100%) they
   go past 3x. largest is np_zoom_largest's. Fills steps (NP_ZOOM_STEPS_MAX
   at most) in increasing order; returns how many. */
enum { NP_ZOOM_STEPS_MAX = 64 };
#define NP_ZOOM_STEPS_LEAST 3.0
static inline int np_zoom_step_list(double largest, double steps[NP_ZOOM_STEPS_MAX]) {
  int n = 0;
  steps[n++] = 0.5;
  steps[n++] = 0.75;
  double last = largest > NP_ZOOM_STEPS_LEAST ? largest : NP_ZOOM_STEPS_LEAST;
  for (double z = 1; z <= last * 1.0001 && n < NP_ZOOM_STEPS_MAX; z += 0.5)
    steps[n++] = z;
  return n;
}
/* View > Zoom > Zoom In and Zoom Out: the index of the next
   step above or below zoom, from any size (a dragged window lies between
   steps); a step within 0.5% of zoom is the size shown, not the next one.
   -1 when there is none. */
static inline int np_zoom_step_in(const double *steps, int count, double zoom) {
  for (int i = 0; i < count; i++)
    if (steps[i] > zoom * 1.005) return i;
  return -1;
}
static inline int np_zoom_step_out(const double *steps, int count, double zoom) {
  for (int i = count - 1; i >= 0; i--)
    if (steps[i] < zoom / 1.005) return i;
  return -1;
}
/* Where Zoom Out goes when the window is larger than the screen has room for (it was on a larger one):
   past the steps that do not fit either. fits[i]: whether step i fits. */
static inline int np_zoom_step_out_fitting(const double *steps, const bool *fits, int count, double zoom) {
  int step = np_zoom_step_out(steps, count, zoom);
  while (step >= 0 && !fits[step]) step--;
  return step;
}
/* View > Zoom shows the size shown. The index of the step it is
   (within 0.5%, as np_zoom_step_in has it), or -1 for a size between steps (a
   dragged window), which the list shows grayed before step *before (count:
   after the last), with np_zoom_label's text. */
static inline int np_zoom_step_shown(const double *steps, int count, double zoom, int *before) {
  int i = 0;
  while (i < count && steps[i] < zoom / 1.005) i++;
  *before = i;
  return i < count && steps[i] <= zoom * 1.005 ? i : -1;
}
/* A size as View > Zoom names it: "0.83x", to two decimals without trailing
   zeros ("1.5x", "2x"). */
static inline void np_zoom_label(char *out, size_t size, double zoom) {
  long hundredths = lround(zoom * 100);
  if (hundredths % 100 == 0) snprintf(out, size, "%ldx", hundredths / 100);
  else if (hundredths % 10 == 0) snprintf(out, size, "%ld.%ldx", hundredths / 100, hundredths / 10 % 10);
  else snprintf(out, size, "%ld.%02ldx", hundredths / 100, hundredths % 100);
}
/* The window at a zoom: the calculator (one_w x one_h device pixels at 1x)
   plus frame_w/frame_h around it (borders, title and menu bars, card
   strip). It fits when it lies within the monitor's work area. */
static inline bool np_zoom_fits(double zoom, double one_w, double one_h, long frame_w,
                                long frame_h, long work_w, long work_h) {
  return lround(one_w * zoom) + frame_w <= work_w && lround(one_h * zoom) + frame_h <= work_h;
}
/* The largest zoom whose window fits the work area. */
static inline double np_zoom_largest(double one_w, double one_h, long frame_w, long frame_h,
                                     long work_w, long work_h) {
  if (one_w <= 0 || one_h <= 0) return 1;
  double across = (work_w - frame_w - 0.5) / one_w, down = (work_h - frame_h - 0.5) / one_h;
  return across < down ? across : down;
}
/* The size a calculator opens at with nothing remembered, and View >
   Default Size: the largest zoom of at least 1x at which the
   calculator is no taller than half the screen (any zoom, not only the menu
   steps: a 2160-px screen at 100% gives 1080 px, 1.8x). Where 1x is already
   taller than that, 1x; and never larger than fits the work area. */
static inline double np_default_zoom(double one_w, double one_h, long frame_w, long frame_h,
                                     long work_w, long work_h, long screen_h) {
  if (one_w <= 0 || one_h <= 0) return 1;
  double half = 0.5 * screen_h / one_h, zoom = half > 1 ? half : 1;
  double most = np_zoom_largest(one_w, one_h, frame_w, frame_h, work_w, work_h);
  return zoom < most ? zoom : most;
}
#endif
