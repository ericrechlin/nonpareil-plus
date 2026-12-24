/* SPDX-License-Identifier: GPL-2.0-or-later */
#include "icon_raster.h"
#include "resample.h"
#include <math.h>
#include <stdlib.h>
#include <string.h>

static void put16(uint8_t *p, unsigned v) { p[0] = (uint8_t)v; p[1] = (uint8_t)(v >> 8); }
static void put32(uint8_t *p, uint32_t v) {
  for (int i = 0; i < 4; i++) p[i] = (uint8_t)(v >> (8 * i));
}

bool np_icon_fit(const uint32_t *face, int width, int height, int size,
                 uint32_t *out) {
  if (!face || !out || width <= 0 || height <= 0 || size <= 0 || size > 256)
    return false;
  int dw = width >= height ? size : (int)lround((double)size * width / height);
  int dh = height >= width ? size : (int)lround((double)size * height / width);
  if (dw < 1) dw = 1;
  if (dh < 1) dh = 1;
  size_t n = (size_t)width * height;
  uint32_t *opaque = malloc(n * sizeof *opaque);
  if (!opaque) return false;
  for (size_t i = 0; i < n; i++) opaque[i] = face[i] | 0xff000000u;
  np_resample_cache cache = {0};
  np_resample_options options = {false, false, 0, 0};
  const uint32_t *scaled =
      np_resample_get(&cache, opaque, width, height, 1, dw, dh, options);
  free(opaque);
  if (!scaled) { np_resample_free(&cache); return false; }
  memset(out, 0, (size_t)size * size * sizeof *out);
  int left = (size - dw) / 2, top = (size - dh) / 2;
  for (int y = 0; y < dh; y++)
    memcpy(out + (size_t)(top + y) * size + left, scaled + (size_t)y * dw,
           (size_t)dw * sizeof *out);
  np_resample_free(&cache);
  return true;
}

bool np_icon_adaptive_layer(const uint32_t *face, int width, int height,
                            int layer, uint32_t *out) {
  if (!face || !out || width <= 0 || height <= 0 || layer < 108 || layer > 432)
    return false;
  /* The fitted rectangle's half-diagonal stays within the safe radius; one
     pixel of margin absorbs rounding of the fitted size and centring. */
  double radius = layer * 33.0 / 108.0, aspect = (double)width / height;
  double longest = 2 * (radius - 1) / sqrt(1 + (aspect < 1 ? aspect * aspect : 1 / (aspect * aspect)));
  int box = (int)floor(longest);
  if (box < 1 || box > 256) return false;
  uint32_t *fitted = malloc((size_t)box * box * sizeof *fitted);
  if (!fitted) return false;
  bool ok = np_icon_fit(face, width, height, box, fitted);
  if (ok) {
    memset(out, 0, (size_t)layer * layer * sizeof *out);
    int offset = (layer - box) / 2;
    for (int y = 0; y < box; y++)
      memcpy(out + (size_t)(offset + y) * layer + offset, fitted + (size_t)y * box,
             (size_t)box * sizeof *out);
  }
  free(fitted);
  return ok;
}

size_t np_icon_dib(const uint32_t *argb, int size, uint8_t *out,
                   size_t capacity) {
  if (!argb || size <= 0 || size > 256) return 0;
  size_t mask_stride = (size_t)((size + 31) / 32) * 4;
  size_t pixels = (size_t)size * size * 4, mask = mask_stride * size;
  size_t total = 40 + pixels + mask;
  if (!out) return total;
  if (capacity < total) return 0;
  memset(out, 0, total);
  put32(out, 40);
  put32(out + 4, (uint32_t)size);
  put32(out + 8, (uint32_t)size * 2); /* XOR and AND bitmaps stacked */
  put16(out + 12, 1);
  put16(out + 14, 32);
  put32(out + 20, (uint32_t)(pixels + mask));
  uint8_t *xor_bits = out + 40, *and_bits = out + 40 + pixels;
  for (int y = 0; y < size; y++) {
    const uint32_t *row = argb + (size_t)(size - 1 - y) * size; /* bottom-up */
    for (int x = 0; x < size; x++) {
      uint32_t p = row[x];
      uint8_t *d = xor_bits + ((size_t)y * size + x) * 4;
      d[0] = (uint8_t)p; d[1] = (uint8_t)(p >> 8); d[2] = (uint8_t)(p >> 16);
      d[3] = (uint8_t)(p >> 24);
      if (!(p >> 24)) and_bits[(size_t)y * mask_stride + x / 8] |= (uint8_t)(0x80u >> (x % 8));
    }
  }
  return total;
}

uint8_t *np_icon_file(const uint32_t *face, int width, int height,
                      const int *sizes, int count, size_t *length) {
  if (!sizes || count <= 0 || count > 16 || !length) return NULL;
  size_t total = 6 + 16 * (size_t)count;
  for (int i = 0; i < count; i++) {
    if (sizes[i] <= 0 || sizes[i] > 256) return NULL;
    total += np_icon_dib(face, sizes[i], NULL, 0);
  }
  uint8_t *file = calloc(1, total);
  uint32_t *argb = malloc(256 * 256 * sizeof *argb);
  if (!file || !argb) { free(file); free(argb); return NULL; }
  put16(file + 2, 1); /* type: icon */
  put16(file + 4, (unsigned)count);
  size_t offset = 6 + 16 * (size_t)count;
  for (int i = 0; i < count; i++) {
    int s = sizes[i];
    if (!np_icon_fit(face, width, height, s, argb)) { free(file); free(argb); return NULL; }
    size_t bytes = np_icon_dib(argb, s, file + offset, total - offset);
    uint8_t *e = file + 6 + 16 * (size_t)i;
    e[0] = (uint8_t)(s == 256 ? 0 : s);
    e[1] = (uint8_t)(s == 256 ? 0 : s);
    put16(e + 4, 1);
    put16(e + 6, 32);
    put32(e + 8, (uint32_t)bytes);
    put32(e + 12, (uint32_t)offset);
    offset += bytes;
  }
  free(argb);
  *length = total;
  return file;
}
