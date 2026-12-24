/* SPDX-License-Identifier: GPL-2.0-or-later */
/* Host card-band geometry: for one real calculator skin and a device-size
 * fraction, prints (one JSON line) the production card-band geometry
 * (np_card_geometry_make, as every frontend uses). Draws nothing and changes
 * no file.
 *
 * Opens the skin like the frontends (np_open); no calculator input is sent.
 *
 * usage: np-card-geometry [--size W H] <skin.kml> <fraction-per-1000>
 *
 * --size lays an adaptive skin out at W x H first (np_set_render_size, as a
 * front end does for its window); the geometry is then that layout's.
 */
#include "app.h"
#include "face.h"
#include "card_presentation.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

static int mul(int x, int n, int d) { return (int)(((long long)x * n * 2 + d) / (d * 2)); }
/* Skin->device transform (canvas origin 0). */
static np_card_rect device(np_card_rect r, int w, int h, int nw, int nh) {
  int x = mul(r.x, w, nw), y = mul(r.y, h, nh);
  return (np_card_rect){x, y, mul(r.x + r.w, w, nw) - x, mul(r.y + r.h, h, nh) - y};
}
static void rect(const char *name, np_card_rect r) {
  printf("\"%s\":[%d,%d,%d,%d]", name, r.x, r.y, r.w, r.h);
}

int main(int argc, char **argv) {
  int size_w = 0, size_h = 0;
  if (argc > 3 && !strcmp(argv[1], "--size")) {
    size_w = atoi(argv[2]), size_h = atoi(argv[3]);
    if (size_w < 100 || size_h < 100 || size_w > 4096 || size_h > 4096) return 2;
    argv += 3, argc -= 3;
  }
  if (argc < 3) return 2;
  /* Same source of key geometry as the Web/Android band adapters: the opened
     skin, whose image keys take their size from the key art. */
  np_app *app = np_open(argv[1]);
  if (!app) { fprintf(stderr, "%s\n", np_open_error()); return 2; }
  if (size_w && (!np_is_adaptive(app) || !np_set_render_size(app, size_w, size_h) ||
                 app->width != size_w || app->height != size_h)) {
    fprintf(stderr, "cannot lay %s out at %dx%d\n", argv[1], size_w, size_h);
    return 2;
  }
  kml_t *kml = app->kml;
  struct { int width, height; } info = {app->width, app->height};
  int fraction = atoi(argv[2]);
  if (fraction < 250 || fraction > 4000) return 2;
  np_card_rect keys[5];
  for (int i = 0; i < 5; i++) {
    kml_button_t *b = NULL;
    for (int j = 0; j < kml->button_count; j++)
      if (kml->button[j] && kml->button[j]->user_keycode == 11 + i) { b = kml->button[j]; break; }
    if (!b) { fprintf(stderr, "no key %d\n", 11 + i); return 2; }
    keys[i] = (np_card_rect){b->offset.x, b->offset.y, b->size.width, b->size.height};
  }
  np_card_geometry g;
  if (!np_card_geometry_make_face(kml->model, info.width, info.height, app->face, keys, &g)) { fprintf(stderr, "no band geometry\n"); return 2; }
  int w = (info.width * fraction + 999) / 1000, h = (info.height * fraction + 999) / 1000;
  np_card_rect cells[5], dkeys[5];
  for (int i = 0; i < 5; i++) {
    cells[i] = device(g.label[i], w, h, info.width, info.height);
    dkeys[i] = device(keys[i], w, h, info.width, info.height);
  }
  printf("{\"model\":\"%s\",\"skin\":[%d,%d],\"device\":[%d,%d],", kml->model, info.width, info.height, w, h);
  rect("band", device(g.band, w, h, info.width, info.height)); putchar(',');
  rect("title", device(g.title, w, h, info.width, info.height));
  printf(",\"cells\":[");
  for (int i = 0; i < 5; i++) printf("%s[%d,%d,%d,%d]", i ? "," : "", cells[i].x, cells[i].y, cells[i].w, cells[i].h);
  printf("],\"keys\":[");
  for (int i = 0; i < 5; i++) printf("%s[%d,%d,%d,%d]", i ? "," : "", dkeys[i].x, dkeys[i].y, dkeys[i].w, dkeys[i].h);
  printf("]}\n");
  np_close(app);
  return 0;
}
