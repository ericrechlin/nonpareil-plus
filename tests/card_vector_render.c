/* SPDX-License-Identifier: GPL-2.0-or-later */
/* np-card-vector-render CARDS SIDE WIDTH OUT.png [BACKGROUND]
 * Paint side SIDE of a pacs/card-vector .cards file at WIDTH pixels (height from
 * NP_CARD_VECTOR_ASPECT) with native/card_vector.c and write it as RGB PNG: the
 * card gallery (tools/card_vector.py gallery) and its tests. */
#include "card_vector.h"
#include "lodepng.h"
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
int main(int argc, char **argv) {
  if (argc < 5) { fprintf(stderr, "usage: np-card-vector-render CARDS SIDE WIDTH OUT.png [RRGGBB]\n"); return 2; }
  int w = atoi(argv[3]), h = (int)lround(w / NP_CARD_VECTOR_ASPECT);
  uint32_t bg = 0xff000000u | (argc > 5 ? (uint32_t)strtoul(argv[5], NULL, 16) : 0xffffffu);
  static np_card_vector card;
  if (!np_card_vector_load(argv[1], argv[2], &card)) { fprintf(stderr, "%s: no side %s\n", argv[1], argv[2]); return 1; }
  uint32_t *px = malloc((size_t)w * h * sizeof *px);
  unsigned char *rgb = malloc((size_t)w * h * 3);
  if (!px || !rgb || !np_card_vector_paint(&card, px, w, h, bg)) { fprintf(stderr, "paint failed\n"); return 1; }
  for (size_t i = 0; i < (size_t)w * h; i++) {
    rgb[i * 3] = (px[i] >> 16) & 255; rgb[i * 3 + 1] = (px[i] >> 8) & 255; rgb[i * 3 + 2] = px[i] & 255;
  }
  unsigned err = lodepng_encode24_file(argv[4], rgb, (unsigned)w, (unsigned)h);
  np_card_vector_free(&card); free(px); free(rgb);
  if (err) { fprintf(stderr, "png: lodepng error %u\n", err); return 1; }
  return 0;
}
