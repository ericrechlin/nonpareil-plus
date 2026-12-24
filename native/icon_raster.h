/* SPDX-License-Identifier: GPL-2.0-or-later */
#ifndef NP_ICON_RASTER_H
#define NP_ICON_RASTER_H
/* Calculator icons from a rendered default skin.  Shared by the Win32 shell
   (WM_SETICON at run time) and tools/make_icon.c (the committed exe icon). */
#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>
/* Fit a face (0xAARRGGBB, alpha ignored: the skin is opaque) into a
   size x size square: aspect-preserving Lanczos, centred, the padding fully
   transparent.  out holds size*size straight-alpha 0xAARRGGBB pixels. */
bool np_icon_fit(const uint32_t *face, int width, int height, int size,
                 uint32_t *out);
/* Android adaptive-icon foreground layer: the face fitted (as np_icon_fit)
   inside the layer's safe zone, the centred circle of diameter 66/108 of the
   layer, so no launcher mask shape crops it. out holds layer*layer pixels;
   layer is 108 (mdpi) through 432 (xxxhdpi). */
bool np_icon_adaptive_layer(const uint32_t *face, int width, int height,
                            int layer, uint32_t *out);
/* One icon image as stored in .ico files and accepted by
   CreateIconFromResourceEx: BITMAPINFOHEADER, bottom-up 32-bit BGRA XOR
   bitmap, then the 1-bit AND mask (set where alpha is 0).  Returns the
   byte count, or 0 if capacity is too small (call with NULL to size). */
size_t np_icon_dib(const uint32_t *argb, int size, uint8_t *out,
                   size_t capacity);
/* A complete .ico with one 32-bit image per size, in the given order.
   Returns malloc'd bytes, or NULL. */
uint8_t *np_icon_file(const uint32_t *face, int width, int height,
                      const int *sizes, int count, size_t *length);
#endif
