/* SPDX-License-Identifier: GPL-2.0-or-later */
/* Write a 48/32/24/16 .ico from a model's DEFAULT prepared skin, rendered
   by the emulator core exactly as the Win32 shell renders it at load.
   native/nonpareil.ico (the web favicon) is the HP-35:
     np-make-icon build/all-calculators/35/35.kml native/nonpareil.ico
   With --android, write calculator-specific layers to a separate folder.
   Generate the application icons with tools/app_icons.py instead.
   <res>/mipmap-<density>/ic_launcher_foreground.png (108 to 432 px):
     np-make-icon --android build/all-calculators/35/35.kml build/res */
#include "app.h"
#include "icon_raster.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#ifdef NP_PNG_ENCODER
#include "lodepng.h"
/* Densities and layer sizes of the adaptive icon (108 dp at mdpi). */
static const char *const densities[] = {"mdpi", "hdpi", "xhdpi", "xxhdpi", "xxxhdpi"};
static const int layers[] = {108, 162, 216, 324, 432};
static int android_layers(const np_app *a, const char *res) {
  for (int i = 0; i < 5; i++) {
    int n = layers[i];
    uint32_t *argb = malloc((size_t)n * n * sizeof *argb);
    unsigned char *rgba = malloc((size_t)n * n * 4);
    if (!argb || !rgba || !np_icon_adaptive_layer(a->pixels, a->width, a->height, n, argb)) {
      fprintf(stderr, "cannot fit the %s layer\n", densities[i]); return 1;
    }
    for (size_t j = 0; j < (size_t)n * n; j++) {
      rgba[4 * j] = (unsigned char)(argb[j] >> 16); rgba[4 * j + 1] = (unsigned char)(argb[j] >> 8);
      rgba[4 * j + 2] = (unsigned char)argb[j]; rgba[4 * j + 3] = (unsigned char)(argb[j] >> 24);
    }
    char path[4096];
    snprintf(path, sizeof path, "%s/mipmap-%s/ic_launcher_foreground.png", res, densities[i]);
    if (lodepng_encode32_file(path, rgba, (unsigned)n, (unsigned)n)) { fprintf(stderr, "cannot write %s\n", path); return 1; }
    printf("%s: model %s, %dx%d face, %dx%d adaptive foreground\n", path, a->kml->model, a->width, a->height, n, n);
    free(argb); free(rgba);
  }
  return 0;
}
#endif
int main(int argc, char **argv) {
  bool android = argc == 4 && !strcmp(argv[1], "--android");
  if (android) { argv++; argc--; }
  if (argc != 3) { fprintf(stderr, "usage: np-make-icon [--android] <model>/<model>.kml out.ico|res-dir\n"); return 2; }
  /* Default skins only: the directory name equals the KML's model id. */
  np_app *a = np_open(argv[1]);
  if (!a || !np_render(a)) { fprintf(stderr, "cannot open/render %s\n", argv[1]); return 1; }
  char expected[256];
  snprintf(expected, sizeof expected, "%s/%s.kml", a->kml->model, a->kml->model);
  size_t n = strlen(argv[1]), m = strlen(expected);
  if (n < m || strcmp(argv[1] + n - m, expected) || (n > m && argv[1][n - m - 1] != '/')) {
    fprintf(stderr, "%s is not the default skin of model %s\n", argv[1], a->kml->model); return 1;
  }
  if (android) {
#ifdef NP_PNG_ENCODER
    int status = android_layers(a, argv[2]);
    np_close(a);
    return status;
#else
    fprintf(stderr, "--android needs a build with NP_PNG_ENCODER\n"); return 1;
#endif
  }
  const int sizes[] = {48, 32, 24, 16};
  size_t length = 0;
  uint8_t *ico = np_icon_file(a->pixels, a->width, a->height, sizes, 4, &length);
  FILE *f = ico ? fopen(argv[2], "wb") : NULL;
  if (!f || fwrite(ico, 1, length, f) != length || fclose(f)) { fprintf(stderr, "cannot write %s\n", argv[2]); return 1; }
  printf("%s: model %s, %dx%d face, %zu-byte icon (48/32/24/16)\n", argv[2], a->kml->model, a->width, a->height, length);
  free(ico); np_close(a);
  return 0;
}
