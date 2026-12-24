/* SPDX-License-Identifier: GPL-2.0-or-later
 * np-skin-load BASE_KML SKIN_KML [OUT.ppm]: 0.16. The packages
 * ship only the adaptive faces; an old or upstream Nonpareil skin is loaded
 * onto the running calculator as every frontend does it (np_skin_preflight,
 * then np_select_skin, the skin's ROM taken from the running calculator when
 * none is beside the skin's KML). Opens BASE_KML (the model's packaged
 * adaptive face), selects SKIN_KML, presses ON-like startup time, renders,
 * and prints "ok WIDTH HEIGHT TITLE" or "fail <stage>: <reason>"; the render
 * goes to OUT.ppm. tools/external_skins.py drives it over the 0.78 and 0.79
 * releases and the upstream repository's skins.
 */
#include "app.h"
#include "skin_switch.h"
#include <stdio.h>
#include <string.h>

int main(int argc, char **argv) {
  if (argc < 3 || argc > 4) {
    fprintf(stderr, "usage: np-skin-load BASE_KML SKIN_KML [OUT.ppm]\n");
    return 2;
  }
  np_app *a = np_open(argv[1]);
  if (!a) { printf("fail base: %s\n", np_open_error()); return 1; }
  char error[512] = "";
  np_skin_info info;
  if (!np_skin_preflight(argv[2], &info, error, sizeof error)) {
    printf("fail preflight: %s\n", error);
    np_close(a);
    return 1;
  }
  if (!np_select_skin(a, argv[2], error, sizeof error)) {
    printf("fail select: %s\n", error[0] ? error : np_open_error());
    np_close(a);
    return 1;
  }
  np_tick(a, 0.5);
  a->dirty = true;
  if (!np_render(a) && !a->pixels) { printf("fail render\n"); np_close(a); return 1; }
  if (argc == 4) {
    FILE *f = fopen(argv[3], "wb");
    if (f) {
      fprintf(f, "P6 %d %d 255\n", a->width, a->height);
      for (size_t i = 0; i < (size_t)a->width * a->height; i++) {
        unsigned char rgb[3] = {a->pixels[i] >> 16, a->pixels[i] >> 8, a->pixels[i]};
        fwrite(rgb, 1, 3, f);
      }
      fclose(f);
    }
  }
  printf("ok %d %d %s\n", a->width, a->height, a->kml->title ? a->kml->title : "");
  np_close(a);
  return 0;
}
