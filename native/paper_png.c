/* SPDX-License-Identifier: GPL-2.0-or-later */
/* Printer paper as PNG.  Only built with NP_PNG_ENCODER (Windows, Web and
   host builds): the LodePNG encoder is compiled out of the Android core,
   which only ever decodes skins. */
#include "paper_render.h"
#include "lodepng.h"
#include <stdlib.h>
#include <string.h>
/* Same image as the PBM export: NP_PAPER_WIDTH dots wide, one blank lead
   line then ten rows per printed line (two feed rows,
   eight dot rows), one bit per dot. */
bool np_paper_png(const np_app *a, bool blue, unsigned char **png, size_t *size) {
  if (!a || !png || !size || !a->paper || !a->paper_lines) return false;
  *png = NULL; *size = 0;
  unsigned lines = a->paper_lines > NP_PAPER_LINES ? NP_PAPER_LINES : a->paper_lines;
  unsigned rows = (unsigned)np_paper_tape_rows(lines), stride = NP_PAPER_WIDTH / 8; /* 168 dots: 21 bytes, no padding */
  unsigned char *raw = malloc((size_t)rows * stride);
  if (!raw) return false;
  memset(raw, 0xff, (size_t)rows * stride);  /* the lead line and the feed rows stay paper */
  for (unsigned l = 0; l < lines; l++)
    for (unsigned y = NP_PAPER_FEED_ROWS; y < NP_PAPER_SLOT_ROWS; y++)
      for (unsigned x = 0; x < NP_PAPER_WIDTH; x++)
        if (np_paper_slot_ink(a->paper[(size_t)l * NP_PAPER_WIDTH + x], y))
          raw[(size_t)(np_paper_line_row(l) + y) * stride + x / 8] &= (unsigned char)~(0x80u >> (x % 8));
  unsigned error;
  if (blue) {
    LodePNGState state;
    lodepng_state_init(&state);
    state.info_raw.colortype = LCT_PALETTE;
    state.info_raw.bitdepth = 1;
    error = lodepng_palette_add(&state.info_raw, (NP_PAPER_BLUE_RGB >> 16) & 255,
                                (NP_PAPER_BLUE_RGB >> 8) & 255, NP_PAPER_BLUE_RGB & 255, 255);
    if (!error) error = lodepng_palette_add(&state.info_raw, 255, 255, 255, 255);
    if (!error) error = lodepng_encode(png, size, raw, NP_PAPER_WIDTH, rows, &state);
    lodepng_state_cleanup(&state);
  } else {
    error = lodepng_encode_memory(png, size, raw, NP_PAPER_WIDTH, rows, LCT_GREY, 1);
  }
  free(raw);
  if (error) { free(*png); *png = NULL; *size = 0; return false; }
  return true;
}
bool np_paper_save_png(np_app *a, const char *path, bool blue) {
  unsigned char *png = NULL; size_t size = 0;
  if (!path || !np_paper_png(a, blue, &png, &size)) return false;
  FILE *f = fopen(path, "wb");
  bool ok = f && fwrite(png, 1, size, f) == size;
  if (f && fclose(f)) ok = false;
  free(png);
  return ok;
}
