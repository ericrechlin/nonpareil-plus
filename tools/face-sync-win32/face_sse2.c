/* SPDX-License-Identifier: GPL-2.0-or-later */
/* Absolute texture samples must agree at fractional scales. Resolve the
 * artwork with the same precision as the SSE2 painter. The whole-program
 * build keeps only this entry point and the helpers it calls. */
#include "np_face.c"

__attribute__((externally_visible))
bool np_face_resolve_sse2(const np_face *face, int width, int height, np_face_layout *layout) {
  return np_face_resolve(face, width, height, layout);
}
