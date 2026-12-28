/* SPDX-License-Identifier: GPL-2.0-or-later
 * np-skin-bars-test BASE_KML SKIN_KML TEXT MAGNIFY OUT.ppm: put the skin on the calculator, light
 * TEXT with the skin's own characters, and write what every frontend shows.
 * tests/test_skin_bars.py checks the picture. */
#include "app.h"
#include "face.h"
#include "skin_switch.h"
#include <stdio.h>
#include <stdlib.h>

int main(int argc, char **argv) {
  if (argc != 6) return 2;
  char error[512] = "";
  np_app *a = np_open(argv[1]);
  if (!a || !np_select_skin(a, argv[2], error, sizeof error)) {
    fprintf(stderr, "%s\n", a ? error : np_open_error());
    return 1;
  }
  np_set_magnify(a, atoi(argv[4]) != 0);
  const unsigned char *text = (const unsigned char *)argv[3];
  for (int d = 0; d < 15; d++) {
    unsigned c = *text ? *text++ : ' ';
    /* the Woodstocks' tables are by code: 0 to 9 */
    if (!a->kml->character_defined[c] && c >= '0' && c <= '9') c -= '0';
    a->display[d] = a->kml->character_segments[c];
  }
  a->dirty = true;
  if (!np_render(a) && !a->pixels) return 1;
  FILE *f = fopen(argv[5], "wb");
  if (!f) return 1;
  fprintf(f, "P6 %d %d 255\n", a->width, a->height);
  for (size_t i = 0; i < (size_t)a->width * a->height; i++) {
    unsigned char rgb[3] = {a->pixels[i] >> 16, a->pixels[i] >> 8, a->pixels[i]};
    fwrite(rgb, 1, 3, f);
  }
  bool ok = !fclose(f);
  np_close(a);
  return ok ? 0 : 1;
}
