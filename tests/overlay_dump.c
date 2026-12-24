/* SPDX-License-Identifier: GPL-2.0-or-later */ /* np-overlay-dump FACE OVERLAY|- W H OUT.bgra (tools/overlay_render.py): the face painted at W x H
   with a keyboard overlay applied as native/face.c does (np_overlay_apply on the resolved layout), written as
   0xAARRGGBB little endian; "-" paints the plain face. */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "face_raster.h"
#include "overlay.h"
static char *slurp(const char *path, size_t *n) {
  FILE *f = fopen(path, "rb");
  if (!f) return NULL;
  fseek(f, 0, SEEK_END); long len = ftell(f); fseek(f, 0, SEEK_SET);
  char *b = malloc((size_t)len + 1);
  if (!b || fread(b, 1, (size_t)len, f) != (size_t)len) { fclose(f); free(b); return NULL; }
  fclose(f); b[len] = 0; *n = (size_t)len; return b;
}
int main(int argc, char **argv) {
  if (argc != 6) return 2;
  char error[512];
  np_face *face = np_face_load(argv[1], error, sizeof error);
  if (!face) { fprintf(stderr, "%s\n", error); return 3; }
  int w = atoi(argv[3]), h = atoi(argv[4]);
  np_face_layout layout;
  if (!np_face_resolve(face, w, h, &layout)) return 4;
  np_overlay *overlay = NULL;
  if (strcmp(argv[2], "-")) {
    size_t n; char *text = slurp(argv[2], &n);
    if (!text) { fprintf(stderr, "cannot read %s\n", argv[2]); return 5; }
    overlay = np_overlay_parse(text, n, error, sizeof error);
    free(text);
    if (!overlay) { fprintf(stderr, "%s: %s\n", argv[2], error); return 6; }
    if (!np_overlay_fonts_cover(overlay, face, error, sizeof error)) { fprintf(stderr, "%s: %s\n", argv[2], error); return 7; }
    if (!np_overlay_apply(overlay, face, &layout)) { fprintf(stderr, "the face has no faceplate to relabel\n"); return 8; }
  }
  uint32_t *px = malloc((size_t)w * h * 4);
  if (!px || !np_face_paint(face, &layout, px)) return 9;
  FILE *f = fopen(argv[5], "wb"); fwrite(px, 4, (size_t)w * h, f); fclose(f);
  free(px); np_face_layout_free(&layout); np_overlay_free(overlay); np_face_free(face);
  return 0;
}
