/* SPDX-License-Identifier: GPL-2.0-or-later */
/* The 32-bit build traditionally evaluates outlines with x87. Keep its
 * pixels on existing skins. Dense skins use the same painter compiled
 * with IEEE float/double precision, as on native and WASM. The GCC
 * whole-program pass keeps only these entry points and their callees. */
#define NP_FACE_SSE2_IMPL
#include "np_face_raster.c"

__attribute__((externally_visible))
bool np_paint_items_sse2(const font fonts[NP_FACE_WEIGHTS], const np_face_layout *layout,
                         const int positions[NP_FACE_MAX_SWITCHES], const int *pressed,
                         const canvas *target) {
  return paint_items(fonts, layout, positions, pressed, target);
}

__attribute__((externally_visible))
bool np_ann_ink_canvas_sse2(const font *f, const np_face_layout *layout, int index,
                            int x, int y, int width, int height, uint32_t *ink) {
  return ann_ink_canvas(f, layout, index, x, y, width, height, ink);
}
