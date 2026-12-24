/* SPDX-License-Identifier: GPL-2.0-or-later */
#ifndef NP_PATH_RASTER_H
#define NP_PATH_RASTER_H
#include "face.h"

/* Fill the alpha channel of a zeroed plane, preserving fractional vertices. */
bool np_path_polygon_alpha(uint32_t *pixels, int width, int height, const np_face_polygon *p,
                           double x0, double y0, double sx, double sy);
#endif
