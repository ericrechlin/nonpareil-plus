/* SPDX-License-Identifier: GPL-2.0-or-later */
/* The background of a face with and without NP_FACE_BACKGROUND_ALPHA.
 *   face-alpha-test FONT.ttf
 * A calculator face that declares a transparent background is painted opaque
 * by default (the generated faces rely on it); a build that defines the macro
 * keeps the alpha, premultiplied. */
#include "face.h"
#include "face_raster.h"
#include <stdio.h>
#include <stdlib.h>

int main(int argc, char **argv) {
  static const struct { const char *line; uint32_t opaque, alpha; } cases[] = {
      {"", 0xff000000u, 0xff000000u},
      {"background #336699\n", 0xff336699u, 0xff336699u},
      {"background #00000000\n", 0xff000000u, 0x00000000u},
      {"background #ff804080\n", 0xffff8040u, 0x80804020u}};
  static uint32_t px[100 * 100];
  if (argc != 2) return 2;
  /* The face names its font beside itself: copy it into the working folder. */
  FILE *in = fopen(argv[1], "rb"), *out = fopen("font.ttf", "wb");
  if (!in || !out) return 2;
  for (int c; (c = fgetc(in)) != EOF;) fputc(c, out);
  if (fclose(in) || fclose(out)) return 2;
  int failed = 0;
  for (int k = 0; k < 4; k++) {
    char error[400] = "";
    out = fopen("alpha.face", "wb");
    if (!out) return 2;
    fprintf(out, "face 1\nsize 100 100\nfont regular \"font.ttf\"\n%s"
                 "display 0 0 50 20 #000000 #ffffff\ndigits 2 0 0 10 10\nkey 1 60 60 20 20\n",
            cases[k].line);
    if (fclose(out)) return 2;
    np_face *face = np_face_load("alpha.face", error, sizeof error);
    np_face_layout layout;
    if (!face || !np_face_resolve(face, 100, 100, &layout) || !np_face_paint(face, &layout, px)) {
      printf("FAIL background %d: %s\n", k, error);
      return 1;
    }
#ifdef NP_FACE_BACKGROUND_ALPHA
    uint32_t want = cases[k].alpha;
#else
    uint32_t want = cases[k].opaque;
#endif
    if (px[99 * 100 + 99] != want) {
      printf("FAIL background %d: %08x, want %08x\n", k, (unsigned)px[99 * 100 + 99], (unsigned)want);
      failed = 1;
    }
    np_face_layout_free(&layout);
    np_face_free(face);
  }
  if (!failed) printf("PASS declared backgrounds\n");
  return failed;
}
