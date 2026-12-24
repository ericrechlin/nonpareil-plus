/* SPDX-License-Identifier: GPL-2.0-or-later */
#ifndef NP_BACK_DIAGRAM_H
#define NP_BACK_DIAGRAM_H
/*
 * The core renders the same back labels on each frontend. The HP-41C/CV/CX
 * layouts use embedded TeX Gyre Heros subsets (native/back_fonts.c).
 * The other labels are SVG artwork reduced to filled paths (native/back_art.h).
 * See doc/native/back-labels-sources.txt for the artwork sources.
 */
#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>
#include "face.h"

/* True when model (a KML model id) has a drawn back label. */
bool np_back_diagram_available(const char *model);
/* The label id for a calculator as shown, from its KML model and title: the
   Collector's Edition faces ("HP 15c CE", "HP 16c CE") have labels of their
   own, "15c-ce" and "16c-ce", the 15C's and 16C's art in black on brushed
   silver. Any other calculator's is its model id. */
const char *np_back_diagram_id(const char *model, const char *title);
/* Renders the label into a malloc'd width*height ARGB buffer (opaque), or
   NULL, at its design size. The caller frees it. */
uint32_t *np_back_diagram_render(const char *model, int *width, int *height);
/* The label's design size, the size np_back_diagram_render paints. */
bool np_back_diagram_size(const char *model, int *width, int *height);
/* 0.16: the label is a vector description (draw list, filled
   paths), so a frontend paints it at the size it is shown instead of scaling
   a fixed bitmap, and it stays sharp at any size and zoom. This paints the
   label at scale times its design size (the label then measures
   lround(design * scale) pixels a side) and returns only the width x height
   window of it whose top left is (x, y) in those pixels: a malloc'd opaque
   ARGB buffer, the label's background outside the label. For a whole label
   pass x = y = 0 and the scaled size; a zoomed view passes its visible
   window. A window is pixel for pixel the same part of the whole render.
   NULL for a model without a label, scale outside 1/64..16, a window over
   16384 pixels a side, or no memory. */
uint32_t *np_back_diagram_render_view(const char *model, double scale, int x, int y, int width,
                                      int height);
/* The draw list behind the render (for tests): fills *count, returns a
   malloc'd array whose text pointers are static strings, or NULL. A
   Voyager's list is empty (count 0): its label is all drawn art. A
   Collector's Edition's has one item, the brushed silver behind it. */
np_face_draw *np_back_diagram_items(const char *model, size_t *count, int *width, int *height,
                                    uint32_t *background);
/* In a portrait window (taller than wide) a
   Voyager's back label is its grouped regions rearranged to fill the tall
   screen. Returns the model id whose label to show for that shape (a
   Voyager's with "-portrait" added; every other model unchanged, portrait or
   not). The returned string is one of the model ids passed in, or a static
   one good for the program's life. */
const char *np_back_diagram_orient(const char *model, bool portrait);

/* Whether a model's back label reflows, i.e. has
   another layout for a window of another shape (np_back_diagram_orient: the
   portrait twins of the Voyagers' and Classics' labels), so a window showing
   it may take any shape. Every other label (the HP-41s') is fixed and keeps
   its proportions. */
bool np_back_diagram_reflowable(const char *model);
#endif
