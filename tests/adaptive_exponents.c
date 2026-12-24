/* SPDX-License-Identifier: GPL-2.0-or-later */
#include "app.h"
#include "face.h"
#include "segment_coverage.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

static void press(np_app *a, int input, bool host) {
  if (host) np_key(a, input, true);
  else sim_key(a->sim, input, true);
  sim_advance(a->sim, 3000);
  if (host) np_key(a, input, false);
  else sim_key(a->sim, input, false);
  sim_advance(a->sim, 100000);
}

static void enter_exponent(np_app *a, const char *model, bool classic) {
  sim_advance(a->sim, 1000000);
  if (!strcmp(model, "70") || !strcmp(model, "80")) {
    for (const char *s = "650000000"; *s; s++) press(a, *s, true);
    press(a, 41, false); /* ENTER or SAVE */
    for (const char *s = "10000000"; *s; s++) press(a, *s, true);
    press(a, 71, false); /* × */
    return;
  }
  if (!strcmp(model, "22") || !strcmp(model, "37e")) {
    /* These financial models switch to scientific notation on large results. */
    for (const char *s = "650000000"; *s; s++) press(a, *s, true);
    press(a, 31, false); /* ENTER */
    for (const char *s = "10000000"; *s; s++) press(a, *s, true);
    press(a, 61, false); /* × */
    return;
  }
  if (!strcmp(model, "19c")) press(a, 24, false); /* clear cold-start Error */
  if (!strcmp(model, "95c")) press(a, 55, false); /* clear cold-start SEE 1 */
  if (!strcmp(model, "25c") || !strcmp(model, "29c") || !strcmp(model, "33c") ||
      !strcmp(model, "34c") || !strcmp(model, "38c"))
    press(a, 34, false); /* clear continuous-memory startup */
  if (classic) press(a, 44, false);
  for (const char *s = "6.5"; *s; s++) press(a, *s, true);
  if (!strncmp(model, "38", 2)) {
    press(a, 25, false); /* g */
    press(a, 32, false); /* shifted EEX */
  } else if (!strcmp(model, "92")) {
    press(a, 41, false);  /* f */
    press(a, -22, false); /* shifted EEX */
  } else if (!strcmp(model, "91") || !strcmp(model, "97")) {
    press(a, -23, false); /* EEX */
  } else if (!strcmp(model, "95c")) {
    press(a, 23, false);
  } else if (classic) {
    press(a, 43, false);
  } else {
    press(a, 'e', true);
  }
  press(a, '1', true);
  press(a, '5', true);
}

/* Compare the whole cell, including antialiased strokes at small sizes. */
static bool rendered_cell(const np_app *a, int cell, unsigned glyph) {
  const kml_t *k = a->kml;
  if (cell >= k->display_digits) return false;
  int w = k->digit_size.width, h = k->digit_size.height;
  int advance = cell * k->digit_pitch;
  if (k->digit_span) {
    int intervals = k->display_digits - 1;
    advance = (cell * k->digit_span + intervals / 2) / intervals;
  }
  int x = k->display_offset.x + k->digit_offset.x + advance;
  int y = k->display_offset.y + k->digit_offset.y;
  if (x < 0 || y < 0 || x + w > a->width || y + h > a->height) return false;
  if (!a->segment_coverage || !k->display_color[0] || !k->display_color[2]) return false;
  color_t ink = *k->display_color[2], glass = *k->display_color[0];
  uint32_t lit = 0xff000000u | ink.r << 16 | ink.g << 8 | ink.b;
  uint32_t unlit = 0xff000000u | glass.r << 16 | glass.g << 8 | glass.b;
  size_t count = (size_t)w * h;
  uint8_t *mask = malloc(count);
  if (!mask) return false;
  bool ok = true;
  unsigned last = glyph & 0x80 ? 0x80 : 0x40;
  for (unsigned bit = 1; bit <= last && ok; bit <<= 1) {
    np_segment_coverage_mask(a->segment_coverage, bit, mask);
    size_t sample = 0;
    while (sample < count && mask[sample] == 0) sample++;
    ok = sample < count;
  }
  np_segment_coverage_mask(a->segment_coverage, glyph, mask);
  for (int row = 0; row < h && ok; row++) {
    for (int col = 0; col < w; col++) {
      size_t p = (size_t)(y + row) * a->width + x + col;
      uint32_t bg = k->display_transparent ? a->base[p] : unlit;
      if (a->pixels[p] != np_segment_coverage_blend(bg, lit, mask[(size_t)row * w + col])) {
        ok = false;
        break;
      }
    }
  }
  free(mask);
  return ok;
}

static bool capture(const np_app *a, const char *prefix, char orientation) {
  char path[4096];
  int length = snprintf(path, sizeof path, "%s-%c.ppm", prefix, orientation);
  if (length < 0 || length >= sizeof path) return false;
  FILE *out = fopen(path, "wb");
  if (!out) return false;
  kml_offset_t origin = a->kml->display_offset;
  kml_size_t size = a->kml->display_size;
  fprintf(out, "P6\n%d %d\n255\n", size.width, size.height);
  for (int y = origin.y; y < origin.y + size.height; y++)
    for (int x = origin.x; x < origin.x + size.width; x++) {
      uint32_t p = a->pixels[(size_t)y * a->width + x];
      unsigned char rgb[] = {p >> 16, p >> 8, p};
      fwrite(rgb, 1, sizeof rgb, out);
    }
  bool ok = !ferror(out);
  return fclose(out) == 0 && ok;
}

int main(int argc, char **argv) {
  if (argc != 4 && argc != 5) return 2;
  const char *model = argv[3];
  np_app *a = np_open_rom(argv[1], argv[2]);
  if (!a) {
    fprintf(stderr, "%s: %s\n", argv[1], np_open_error());
    return 1;
  }
  bool hp45_family = !strcmp(model, "35") || !strcmp(model, "45") || !strcmp(model, "55") ||
                     !strcmp(model, "70") || !strcmp(model, "80");
  bool classic = hp45_family || !strcmp(model, "65") || !strcmp(model, "67");
  bool topcat = !strcmp(model, "91") || !strcmp(model, "92") ||
                !strcmp(model, "95c") || !strcmp(model, "97");
  bool hp10 = !strcmp(model, "10");
  if (hp10) {
    sim_advance(a->sim, 1000000);
    for (const char *s = "6.5"; *s; s++) press(a, *s, true);
  } else {
    enter_exponent(a, model, classic);
  }
  int tens = classic || topcat ? 13 : !strcmp(model, "19c") ? 12 :
             strlen(model) == 3 && model[0] == '3' ? 9 : 10;
  /* Each Topcat has a single face that is slightly wider than it is tall. */
  bool ok = np_standard_orientation(a) == (topcat ? 'L' : 'P') &&
            np_has_two_orientations(a) == !topcat;
  for (const char *o = topcat ? "L" : "PL"; *o; o++) {
    np_set_orientation_lock(a, *o);
    np_show_locked_face(a);
    np_render(a);
    const char *display = np_display_text(a);
    bool digits = strstr(display, "6.5") != NULL;
    if (hp10) {
      /* The HP-10 has a dedicated decimal cell and no exponent mode. */
      digits = digits && a->kml->display_digits == 12 &&
               rendered_cell(a, 9, 0x7d) && rendered_cell(a, 10, 0x80) &&
               rendered_cell(a, 11, 0x6d);
      printf("%s HP-10 %c: [%s], fixed-point digits and decimal at cells 10-12\n",
             digits ? "PASS" : "FAIL", *o, display);
    } else {
      digits = digits && rendered_cell(a, tens, 0x06) && rendered_cell(a, tens + 1, 0x6d);
      printf("%s HP-%s %c: [%s], exponent at cells %d-%d (%d drawn)\n",
             digits ? "PASS" : "FAIL", model, *o, display,
             tens + 1, tens + 2, a->kml->display_digits);
    }
    if (argc == 5) ok = capture(a, argv[4], *o) && ok;
    ok = digits && ok;
    if (hp45_family || topcat) {
      int width = *o == 'P' ? 737 : 1100, height = *o == 'P' ? 819 : 550;
      bool stretched = np_set_render_size(a, width, height) && np_render(a) &&
                       rendered_cell(a, tens, 0x06) && rendered_cell(a, tens + 1, 0x6d);
      printf("%s HP-%s %c %dx%d: both exponent cells after resizing\n",
             stretched ? "PASS" : "FAIL", model, *o, width, height);
      ok = stretched && ok;
    }
  }
  np_close(a);
  return ok ? 0 : 1;
}
