/* SPDX-License-Identifier: GPL-2.0-or-later */
#ifndef NP_SEGMENT_COVERAGE_H
#define NP_SEGMENT_COVERAGE_H
#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>
/* Exact named-color classification precedes area filtering. Colors are RGB;
   source pixels are ARGB. Equal colors are one group with an ORed bit mask. */
typedef struct np_segment_coverage np_segment_coverage;
np_segment_coverage *np_segment_coverage_create(
    const uint32_t *source,int source_width,int source_height,
    int crop_x,int crop_y,int crop_width,int crop_height,
    int width,int height,const uint32_t *colors,const uint32_t *bits,size_t count);
/* Alpha-only cells stacked vertically from the top of the atlas. */
np_segment_coverage *np_segment_coverage_create_alpha(
    const uint32_t *source, int source_width, int source_height,
    int cell_width, int cell_height, int width, int height,
    const uint32_t *bits, size_t count);
/* Coverage of drawn bars (Nonpareil 0.78/0.79 "segment 'a' line|rect"):
   rect[4*i..] is x,y,w,h of segment bits[i] on a design_w x design_h grid,
   area-filtered onto a width x height cell. Each segment is its own plane,
   so bars that overlap at a corner keep every pixel. Bars that reach past the
   cell, such as a comma's tail, are drawn there; the mask and bounds keep to
   the cell. */
np_segment_coverage *np_segment_coverage_create_rects(
    const int *rect,const uint32_t *bits,size_t count,
    int design_width,int design_height,int width,int height);
void np_segment_coverage_free(np_segment_coverage *cache);
size_t np_segment_coverage_bytes(const np_segment_coverage *cache);
/* Caller-owned width*height output. No allocation and no simulator changes. */
void np_segment_coverage_mask(const np_segment_coverage *cache,uint32_t active,uint8_t *out);
/* The cell, and within it the box box[0..3] (left, top, right, bottom; right and
 * bottom outside) that the segments of `active` cover by half or more; false when
 * they cover nothing. */
void np_segment_coverage_size(const np_segment_coverage *cache, int *width, int *height);
bool np_segment_coverage_bounds(const np_segment_coverage *cache, uint32_t active, int box[4]);
/* Blend active coverage into an ARGB destination, clipping at its edges.
   Preserves pixels with zero coverage and any earlier painted layer. No scratch
   buffer or allocation; at most17 local plane pointers. */
void np_segment_coverage_draw(const np_segment_coverage *cache,uint32_t active,
                             uint32_t *pixels,int width,int height,int64_t x,int64_t y,
                             uint32_t foreground);
uint32_t np_segment_coverage_blend(uint32_t background,uint32_t foreground,uint8_t coverage);
#endif
