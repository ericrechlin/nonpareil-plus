/* SPDX-License-Identifier: GPL-2.0-or-later */
#ifndef NP_RESAMPLE_H
#define NP_RESAMPLE_H
#include <stdbool.h>
#include <stdint.h>
/* Straight 0xAARRGGBB input/output. Filtering is in premultiplied channel space.
 * Optional RGB key is transparent, regardless of its stored alpha. Flattening
 * composites onto an opaque RGB background after filtering (e.g. Win32 BI_RGB).
 */
typedef struct { bool color_key,flatten; uint32_t key,background; } np_resample_options;
typedef struct { int source,destination,taps; int *indices; float *weights; } np_resample_axis;
bool np_resample_axis_init(np_resample_axis *,int source,int destination);
void np_resample_axis_free(np_resample_axis *);
typedef struct np_resample_impl np_resample_impl;
typedef struct { np_resample_impl *impl; uint64_t builds; } np_resample_cache;
/* Zero-initialize cache. Same source/revision/size/options returns the existing
 * bitmap without filtering. Revision changes diff the retained source copy and
 * update only the affected filter footprint using retained horizontal samples.
 * Caller increments revision after changing pixels.
 * Source storage need not outlive this call. NULL on invalid size/allocation
 * failure; previous cache remains usable. Not thread-safe. */
const uint32_t *np_resample_get(np_resample_cache *,const uint32_t *source,
  int width,int height,uint64_t revision,int out_width,int out_height,
  np_resample_options options);
void np_resample_free(np_resample_cache *);
/* Opaque grayscale dot grid to a visible band of the scaled roll. Both axes
 * use width / columns. Integer pitches replicate dots. Other pitches
 * minify the next integral dot scale with Lanczos-3. first is the absolute
 * output row, so adjacent bands align. */
bool np_resample_paper(const uint32_t *dots,int columns,int rows,
                       uint32_t *pixels,int width,int first,int height);
#endif
