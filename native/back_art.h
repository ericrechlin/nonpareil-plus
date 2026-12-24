/* SPDX-License-Identifier: GPL-2.0-or-later */
#ifndef NP_BACK_ART_H
#define NP_BACK_ART_H
/*
 * The Voyager back labels as drawn art: the SVG drawings
 * in third_party/back-labels (Eric Rechlin's 10C, 11C, 15C, 16C) and
 * native/back_labels (the 12C in the same pattern), reduced by
 * tools/back_art.py to filled paths (native/back_art.c, generated). The core
 * paints them (native/back_diagram.c, native/path_raster.c) for every
 * frontend. Coordinates are SVG viewBox units times NP_BACK_ART_UNIT.
 */
#include <stddef.h>
#include <stdint.h>

#define NP_BACK_ART_UNIT 64
enum { NP_BACK_ART_MOVE, NP_BACK_ART_LINE, NP_BACK_ART_CUBIC, NP_BACK_ART_CLOSE };

typedef struct {
  uint8_t colour;     /* index into the label's colours (the drawing's own inks) */
  uint8_t evenodd;    /* fill rule: 1 even-odd, 0 nonzero */
  uint32_t op_end;    /* this shape's commands end here (and start at the previous end) */
  uint32_t xy_end;    /* likewise its coordinates (x,y pairs) */
} np_back_art_shape;

typedef struct {
  const char *model;          /* KML model id */
  double width, height;       /* viewBox */
  double x0, y0, x1, y1;      /* bounds of the ink, viewBox units */
  size_t count;               /* shapes */
  const uint32_t *colours;
  const np_back_art_shape *shapes;
  const uint8_t *ops;
  const int16_t *xy;
} np_back_art;

extern const np_back_art np_back_art_labels[];
extern const size_t np_back_art_label_count;

/* Fill a path (ops/xy as above) in ARGB pixels: device = xy / UNIT * scale +
   (dx, dy). Antialiased (16 sub-scanlines, exact horizontal coverage). False
   on allocation failure. */
#include <stdbool.h>
bool np_path_fill(uint32_t *pixels, int width, int height, const uint8_t *ops, size_t op_count,
                  const int16_t *xy, double scale, double dx, double dy, uint32_t colour, bool evenodd);
#endif
