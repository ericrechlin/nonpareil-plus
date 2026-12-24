/* SPDX-License-Identifier: GPL-2.0-or-later */
/* Icon rasteriser: fit geometry, ICO structure, and the committed executable
   icon (native/nonpareil.ico) matches a fresh render of the HP-35 default
   skin within filter rounding. */
#include "app.h"
#include "icon_raster.h"
#ifdef NP_PNG_ENCODER
#include "lodepng.h"
#endif
#include <assert.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
static unsigned get16(const uint8_t *p) { return p[0] | p[1] << 8; }
static uint32_t get32(const uint8_t *p) { return p[0] | p[1] << 8 | p[2] << 16 | (uint32_t)p[3] << 24; }
static uint8_t *slurp(const char *path, size_t *n) {
  FILE *f = fopen(path, "rb"); if (!f) return NULL;
  fseek(f, 0, SEEK_END); long size = ftell(f); fseek(f, 0, SEEK_SET);
  uint8_t *b = malloc((size_t)size); assert(b && fread(b, 1, (size_t)size, f) == (size_t)size);
  fclose(f); *n = (size_t)size; return b;
}
/* Structural check; returns pixel pointer of image i (bottom-up BGRA). */
static const uint8_t *image(const uint8_t *ico, size_t n, int i, int expected) {
  assert(n >= 6 && get16(ico) == 0 && get16(ico + 2) == 1);
  const uint8_t *e = ico + 6 + 16 * i;
  int s = e[0] ? e[0] : 256;
  assert(s == expected && e[1] == e[0] && get16(e + 4) == 1 && get16(e + 6) == 32);
  uint32_t bytes = get32(e + 8), offset = get32(e + 12);
  assert(offset + bytes <= n);
  const uint8_t *h = ico + offset;
  assert(get32(h) == 40 && (int)get32(h + 4) == s && (int)get32(h + 8) == 2 * s && get16(h + 14) == 32);
  size_t mask_stride = (size_t)((s + 31) / 32) * 4;
  assert(bytes == 40 + (size_t)s * s * 4 + mask_stride * s);
  /* AND mask set exactly where alpha is zero. */
  const uint8_t *px = h + 40, *mask = px + (size_t)s * s * 4;
  for (int y = 0; y < s; y++) for (int x = 0; x < s; x++) {
    bool clear = px[((size_t)y * s + x) * 4 + 3] == 0;
    bool bit = mask[(size_t)y * mask_stride + x / 8] & (0x80 >> (x % 8));
    assert(clear == bit);
  }
  return px;
}
int main(int argc, char **argv) {
  /* Fit geometry on a synthetic tall face: 10x20 red into 16x16. */
  uint32_t face[10 * 20], out[16 * 16];
  for (int i = 0; i < 200; i++) face[i] = 0x00ff0000; /* alpha ignored */
  assert(np_icon_fit(face, 10, 20, 16, out));
  for (int y = 0; y < 16; y++) for (int x = 0; x < 16; x++) {
    uint32_t p = out[y * 16 + x];
    bool inside = x >= 4 && x < 12; /* width 8, centred */
    assert(inside ? p == 0xffff0000 : p == 0);
  }
  assert(!np_icon_fit(face, 0, 20, 16, out) && !np_icon_fit(face, 10, 20, 0, out));
  const int sizes[] = {48, 32, 24, 16};
  size_t n = 0;
  uint8_t *ico = np_icon_file(face, 10, 20, sizes, 4, &n);
  assert(ico);
  for (int i = 0; i < 4; i++) image(ico, n, i, sizes[i]);
  free(ico);
  puts("PASS icon fit: aspect kept, centred, transparent padding; ICO entries 48/32/24/16 with AND mask = alpha 0");
  /* Adaptive layer on the synthetic face: inside the safe circle, centred. */
  {
    uint32_t layer[108 * 108];
    assert(np_icon_adaptive_layer(face, 10, 20, 108, layer));
    assert(!np_icon_adaptive_layer(face, 10, 20, 100, layer) && !np_icon_adaptive_layer(NULL, 10, 20, 108, layer));
    int opaque = 0;
    for (int y = 0; y < 108; y++) for (int x = 0; x < 108; x++) {
      double dx = x + 0.5 - 54, dy = y + 0.5 - 54;
      if (layer[y * 108 + x]) { opaque++; assert(dx * dx + dy * dy <= 33.0 * 33); }
    }
    assert(opaque > 1000);
    puts("PASS adaptive icon layer: face kept inside the 66/108 safe circle");
  }
  if (argc >= 3) { /* <35 default kml> <committed nonpareil.ico> [android res dir] */
    np_app *a = np_open(argv[1]); assert(a && np_render(a) && !strcmp(a->kml->model, "35"));
    size_t fresh_n = 0, committed_n = 0;
    uint8_t *fresh = np_icon_file(a->pixels, a->width, a->height, sizes, 4, &fresh_n);
    uint8_t *committed = slurp(argv[2], &committed_n);
    assert(fresh && committed && fresh_n == committed_n);
    int worst = 0;
    for (int i = 0; i < 4; i++) {
      const uint8_t *p = image(fresh, fresh_n, i, sizes[i]), *q = image(committed, committed_n, i, sizes[i]);
      for (size_t j = 0; j < (size_t)sizes[i] * sizes[i] * 4; j++) {
        int d = abs((int)p[j] - (int)q[j]); if (d > worst) worst = d;
      }
    }
    assert(worst <= 2); /* float filter rounding across compilers */
    printf("PASS native/nonpareil.ico is the HP-35 default skin (max channel difference %d)\n", worst);
    free(fresh); free(committed);
#ifdef NP_PNG_ENCODER
    if (argc == 4) { /* The committed Android launcher layers are the same render. */
      const char *densities[] = {"mdpi", "hdpi", "xhdpi", "xxhdpi", "xxxhdpi"};
      const int layers[] = {108, 162, 216, 324, 432};
      for (int i = 0; i < 5; i++) {
        int s = layers[i];
        uint32_t *argb = malloc((size_t)s * s * 4);
        assert(argb && np_icon_adaptive_layer(a->pixels, a->width, a->height, s, argb));
        char path[4096];
        snprintf(path, sizeof path, "%s/mipmap-%s/ic_launcher_foreground.png", argv[3], densities[i]);
        unsigned char *png = NULL; unsigned w = 0, h = 0;
        assert(!lodepng_decode32_file(&png, &w, &h, path) && w == (unsigned)s && h == (unsigned)s);
        int diff = 0;
        for (size_t j = 0; j < (size_t)s * s; j++) {
          uint32_t p = argb[j];
          int c[4] = {(int)(p >> 16 & 255), (int)(p >> 8 & 255), (int)(p & 255), (int)(p >> 24)};
          for (int k = 0; k < 4; k++) { int d = abs(c[k] - png[4 * j + k]); if (d > diff) diff = d; }
        }
        assert(diff <= 2);
        printf("PASS %s is the HP-35 default skin at %dx%d (max channel difference %d)\n", path, s, s, diff);
        free(png); free(argb);
      }
    }
#endif
    np_close(a);
  }
  return 0;
}
