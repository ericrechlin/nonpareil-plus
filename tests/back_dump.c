/* SPDX-License-Identifier: GPL-2.0-or-later */ /* np-back-dump MODEL W H OUT.bgra (0.16; tools/compare_win32_back.py): the back label as np_back_diagram_render_view
   paints it for a W x H client, letterboxed as native/win32.c paint_back does
   in the Back Label window
   (scale = the smaller of W/dw, H/dh; image w = lround(dw*scale)); writes the
   label image only (w x h, 0xAARRGGBB little endian) and prints w h. */
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include "back_diagram.h"
int main(int argc, char **argv) {
  if (argc != 5) return 2;
  int W = atoi(argv[2]), H = atoi(argv[3]), dw = 0, dh = 0;
  if (!np_back_diagram_size(argv[1], &dw, &dh)) return 3;
  double s = (double)W / dw; if ((double)H / dh < s) s = (double)H / dh;
  int w = (int)lround(dw * s), h = (int)lround(dh * s);
  uint32_t *p = np_back_diagram_render_view(argv[1], s, 0, 0, w, h);
  if (!p) return 4;
  FILE *f = fopen(argv[4], "wb"); fwrite(p, 4, (size_t)w * h, f); fclose(f);
  printf("%d %d\n", w, h); free(p); return 0;
}
