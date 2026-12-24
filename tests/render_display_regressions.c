/* SPDX-License-Identifier: GPL-2.0-or-later */
/* ROM-driven display regressions. Run np-render-display-regressions CASE CALCULATORS. */
#include "app.h"
#include "face_raster.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

static void press(np_app *app, int code) {
  sim_key(app->sim, code, true);
  sim_advance(app->sim, 4000);
  sim_key(app->sim, code, false);
  sim_advance(app->sim, 70000);
}

static int row_differences(const np_dm_frame *a, int ay, const np_dm_frame *b, int by) {
  int diff = 0;
  for (int y = 0; y < 8; y++)
    for (int x = 0; x < NP_DM_COLS; x++)
      diff += np_dm_dot(a, x, ay + y) != np_dm_dot(b, x, by + y);
  return diff;
}

/* In RAD mode the G in GRAD is dark. Compare the frame with RAD painted in
   isolation at exactly the same size and coordinates, including antialiasing,
   over the faceplate the frame is drawn on (app->base): the glass is not flat
   lcd_bg everywhere. The landscape 41C (Adaptive, the Voyager glass) has its
   annunciator row on the glass's shaded lower edge, and a box grown to hold its
   ink can reach past the display, where nothing is painted. */
static int rad_only(np_app *app, int width, int height) {
  if (!np_set_render_size(app, width, height))
    return 2;
  np_render(app);
  if ((app->display[2] & SEGMENT_ANN) || !(app->display[3] & SEGMENT_ANN))
    return 2;
  np_face_layout l;
  if (!np_face_resolve(app->face, app->width, app->height, &l))
    return 2;
  int i = 0;
  while (i < l.ann_count && strcmp(l.ann_text[i], "RAD"))
    i++;
  if (i == l.ann_count) {
    np_face_layout_free(&l);
    return 2;
  }
  np_face_box b = l.ann[i];
  l.ann_count = 1;
  l.ann[0] = b;
  l.ann_text[0] = "RAD";
  l.ann_size[0] = l.ann_size[i];
  uint32_t *alpha = calloc((size_t)l.display.w * l.display.h, sizeof *alpha);
  if (!alpha || !np_face_paint_annunciators(app->face, &l, alpha)) {
    free(alpha);
    np_face_layout_free(&l);
    return 2;
  }
  int stray = 0;
  for (int y = b.y < 0 ? 0 : b.y; y < b.y + b.h && y < l.display.h; y++)
    for (int x = b.x < 0 ? 0 : b.x; x < b.x + b.w && x < l.display.w; x++) {
      size_t at = (size_t)(l.display.y + y) * app->width + l.display.x + x;
      unsigned coverage = alpha[y * l.display.w + x] >> 24;
      /* The faceplate and the ink are opaque. Red alone suffices to detect
         stray ink in this monochrome label. */
      unsigned bg = (app->base[at] >> 16) & 255, fg = (l.lcd_fg >> 16) & 255;
      unsigned expected = (fg * coverage + bg * (255 - coverage) + 127) / 255;
      uint32_t pixel = app->pixels[at];
      if (((pixel >> 16) & 255) != expected)
        stray++;
    }
  printf("41C at %dx%d: G off, RAD on, %d pixels differ from RAD drawn alone (expected 0)\n",
         width, height, stray);
  free(alpha);
  np_face_layout_free(&l);
  return stray != 0;
}

static const struct {
  const char *name, *model, *lcd;
  int keys[24];
} cases[] = {
  /* 2 ENTER 3 f DIM A, RCL MATRIX A, ENTER */
  {"matrix", "15c", " A     2  3", {38, 36, 39, 42, 23, 11, 45, 16, 11, 36}},
  /* FIX 0, .6 ENTER and 9.99 E99 ENTER */
  {"fix-near-zero", "15c", " 1.         ", {42, 17, 47, 48, 29, 36}},
  {"fix-overflow", "15c", " 9.990000 99", {42, 17, 47, 19, 48, 19, 19, 26, 19, 19, 36}},
  /* DEC 8 f WSIZE, g SF 3, BIN 1 ENTER */
  {"leading-zero", "16c", " 00000001 b", {24, 18, 42, 44, 43, 27, 39, 26, 37, 36}},
  /* HEX B ENTER f, then hold SHOW BIN */
  {"show-bin", "16c", "     1011 b", {23, 12, 36, 42}},
};

int main(int argc, char **argv) {
  if (argc != 3)
    return 2;
  char path[1024];
  if (!strcmp(argv[1], "rad-only")) {
    snprintf(path, sizeof path, "%s/41c-adaptive/41c.kml", argv[2]);
    np_app *app = np_open(path);
    if (!app) return 2;
    sim_advance(app->sim, 500000);
    const int keys[] = {35, 32, 4, 52, 11, 14, 4}; /* dismiss MEMORY LOST, XEQ ALPHA RAD ALPHA */
    for (size_t i = 0; i < sizeof keys / sizeof *keys; i++)
      press(app, keys[i]);
    const int sizes[][2] = {{234, 442}, {176, 332}, {149, 282}, {200, 123}, {212, 130}};
    int result = 0;
    for (size_t i = 0; i < sizeof sizes / sizeof *sizes; i++)
      result |= rad_only(app, sizes[i][0], sizes[i][1]);
    np_close(app);
    return result;
  }
  for (size_t i = 0; i < sizeof cases / sizeof *cases; i++) {
    if (strcmp(argv[1], cases[i].name))
      continue;
    snprintf(path, sizeof path, "%s/%s-dmstyle/%s.kml", argv[2], cases[i].model, cases[i].model);
    np_app *app = np_open(path);
    if (!app) return 2;
    press(app, 41);
    press(app, 35);
    for (const int *key = cases[i].keys; *key; key++)
      press(app, *key);
    bool preview = !strcmp(argv[1], "show-bin");
    if (preview) {
      np_render(app); /* capture the current HEX setting before the temporary display */
      sim_key(app->sim, 26, true);
      sim_advance(app->sim, 20000);
    }
    np_render(app);
    if (strcmp(np_display_text(app), cases[i].lcd)) {
      fprintf(stderr, "Unexpected ROM display [%s]\n", np_display_text(app));
      np_close(app);
      return 2;
    }
    int diff;
    if (preview) {
      np_dm_frame held = app->dm_frame;
      sim_key(app->sim, 26, false);
      sim_advance(app->sim, 70000);
      press(app, 26); /* switch to BIN permanently for the independent control */
      np_render(app);
      if (strcmp(np_display_text(app), cases[i].lcd)) {
        fprintf(stderr, "Unexpected BIN control [%s]\n", np_display_text(app));
        np_close(app);
        return 2;
      }
      diff = row_differences(&held, NP_DM_ROW_CELLS, &app->dm_frame, NP_DM_ROW_CELLS);
    } else {
      /* ENTER duplicates X into Y. Their two numeric rows should match. */
      diff = row_differences(&app->dm_frame, NP_DM_ROW_TOP, &app->dm_frame, NP_DM_ROW_CELLS);
    }
    printf("%s: LCD [%s], %s differ by %d dots (expected 0)\n", cases[i].name, cases[i].lcd,
           preview ? "SHOW BIN and BIN" : "Y and X after ENTER", diff);
    np_close(app);
    return diff != 0;
  }
  return 2;
}
