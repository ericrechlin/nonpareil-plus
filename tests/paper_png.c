/* SPDX-License-Identifier: GPL-2.0-or-later */
/* PNG paper export equals the PBM export pixel for pixel (decoded back). */
#include "app.h"
#include "lodepng.h"
#include <assert.h>
#include "paper_render.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
static unsigned char *pbm(np_app *a, unsigned *w, unsigned *h) {
  assert(np_paper_save(a, "paper-png-test.pbm"));
  FILE *f = fopen("paper-png-test.pbm", "rb"); assert(f);
  assert(fscanf(f, "P1 %u %u", w, h) == 2);
  unsigned char *bits = malloc((size_t)*w * *h); assert(bits);
  for (size_t i = 0; i < (size_t)*w * *h; i++) { int v; assert(fscanf(f, "%d", &v) == 1); bits[i] = (unsigned char)v; }
  fclose(f); remove("paper-png-test.pbm"); return bits;
}
static void check(np_app *a, const char *label) {
  unsigned w, h; unsigned char *ink = pbm(a, &w, &h);
  unsigned char *png = NULL; size_t size = 0;
  assert(np_paper_png(a, false, &png, &size) && size > 8 && !memcmp(png, "\x89PNG\r\n\x1a\n", 8));
  unsigned char *grey = NULL; unsigned dw, dh;
  assert(!lodepng_decode_memory(&grey, &dw, &dh, png, size, LCT_GREY, 8));
  assert(dw == w && dh == h && w == NP_PAPER_WIDTH);
  /* The roll opens with one blank line, and every slot's two feed rows stay blank. */
  assert(h == (unsigned)np_paper_tape_rows(a->paper_lines));
  for (unsigned y = 0; y < h; y++)
    for (unsigned x = 0; x < w; x++) assert(y % NP_PAPER_SLOT_ROWS >= NP_PAPER_FEED_ROWS || !ink[y * w + x]);
  size_t dots = 0;
  for (size_t i = 0; i < (size_t)w * h; i++) { assert(grey[i] == (ink[i] ? 0 : 255)); dots += ink[i]; }
  assert(dots > 0);
  assert(np_paper_save_png(a, "paper-png-test.png", false));
  FILE *f = fopen("paper-png-test.png", "rb"); assert(f);
  unsigned char *file = malloc(size + 1); assert(fread(file, 1, size + 1, f) == size && !memcmp(file, png, size));
  fclose(f); remove("paper-png-test.png");
  printf("PASS %s: PNG %ux%u (%zu bytes, %zu ink dots) decodes equal to the PBM export; one blank lead line, blank feed rows\n", label, w, h, size, dots);
  free(file); free(grey); free(png);

  assert(np_paper_png(a, true, &png, &size));
  unsigned char *rgb = NULL;
  assert(!lodepng_decode_memory(&rgb, &dw, &dh, png, size, LCT_RGB, 8));
  assert(dw == w && dh == h);
  for (size_t i = 0; i < (size_t)w * h; i++) {
    unsigned pixel = (unsigned)rgb[3*i] << 16 | (unsigned)rgb[3*i+1] << 8 | rgb[3*i+2];
    assert(pixel == (ink[i] ? NP_PAPER_BLUE_RGB : 0xffffffu));
  }
  printf("PASS %s: navy PNG recolors the same %zu ink dots\n", label, dots);
  free(rgb); free(png); free(ink);
}
int main(int argc, char **argv) {
  np_app synthetic = {0};
  unsigned char *none = NULL; size_t n = 0;
  assert(!np_paper_png(&synthetic, false, &none, &n)); /* no paper: refused */
  synthetic.paper = calloc(NP_PAPER_WIDTH * 3, 1); synthetic.paper_lines = 3;
  synthetic.paper[0] = 0x81; synthetic.paper[NP_PAPER_WIDTH + 167] = 0xff; synthetic.paper[2 * NP_PAPER_WIDTH + 7] = 0x55;
  { /* The roll as both exports draw it: the blank lead
       line at rows 0..9, then line L's slot at rows 10L+10..10L+19 - two
       feed rows, then bit (row - 12) of its byte. Exactly, dot by dot. */
    unsigned w, h; unsigned char *ink = pbm(&synthetic, &w, &h);
    assert(w == NP_PAPER_WIDTH && h == (unsigned)np_paper_tape_rows(3));
    for (unsigned y = 0; y < h; y++) for (unsigned x = 0; x < w; x++) {
      unsigned line = y / NP_PAPER_SLOT_ROWS - 1, bit = y % NP_PAPER_SLOT_ROWS;
      int want = line < 3 && bit >= NP_PAPER_FEED_ROWS && (synthetic.paper[line * NP_PAPER_WIDTH + x] >> (bit - NP_PAPER_FEED_ROWS)) & 1;
      assert(ink[y * w + x] == want);
    }
    free(ink); }
  check(&synthetic, "synthetic 3 lines");
  free(synthetic.paper);
  for (int i = 1; i < argc; i++) {
    np_app *a = np_open(argv[i]); assert(a && a->printer_chip);
    sim_advance(a->sim, 100000); np_paper_clear(a);
    sim_set_switch(a->sim, 1, 0);
    const int keys[] = {'0', '2', 13, '3', '+'};
    for (unsigned k = 0; k < sizeof keys / sizeof keys[0]; k++) {
      np_key(a, keys[k], true); sim_advance(a->sim, 1000); np_key(a, keys[k], false); sim_advance(a->sim, 100000);
    }
    sim_key(a->sim, -14, true); sim_advance(a->sim, 1000); sim_key(a->sim, -14, false); sim_advance(a->sim, 400000);
    assert(a->paper_lines > 0);
    check(a, a->kml->model);
    np_close(a);
  }
  return 0;
}
