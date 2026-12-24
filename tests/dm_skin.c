/* SPDX-License-Identifier: GPL-2.0-or-later */
#include "app.h"
#include "firmware.h"
#include "dm_font.h"
#include "skin_switch.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#define CHECK(condition) do { \
  if (!(condition)) { \
    fprintf(stderr, "%s:%d: %s\n", __FILE__, __LINE__, #condition); \
    exit(1); \
  } \
} while (0)

static void press(np_app *app, int key) {
  sim_key(app->sim, key, true);
  sim_advance(app->sim, 4000);
  sim_key(app->sim, key, false);
  sim_advance(app->sim, 70000);
}

static void check_layout(np_app *app) {
  const kml_t *skin = app->kml;
  const np_face_box *matrix = &app->dm_matrix;
  int x = skin->display_offset.x, y = skin->display_offset.y;
  int width = skin->display_size.width, height = skin->display_size.height;
  CHECK(matrix->w > 0 && matrix->h > 0);
  CHECK(matrix->x >= x && matrix->y >= y && matrix->y + np_dm_painted_height(matrix->h) <= y + height);
  CHECK(abs(matrix->w * NP_DM_STACK_ROWS - matrix->h * NP_DM_TEXT_COLS) <= NP_DM_TEXT_COLS / 2);
  for (int i = 0; i < skin->display_digits; i++) {
    const kml_annunciator_t *ann = skin->annunciator[i];
    if (!ann)
      continue;
    CHECK(x + ann->offset.x >= matrix->x + np_dm_painted_width(matrix->w));
    CHECK(ann->offset.y >= 0);
    CHECK(ann->offset.x + ann->size.width <= width);
    CHECK(ann->offset.y + ann->size.height <= height);
    unsigned covered = 0;
    for (int row = ann->offset.y; row < ann->offset.y + ann->size.height; row++)
      for (int col = ann->offset.x; col < ann->offset.x + ann->size.width; col++)
        covered += (app->ann[row * width + col] >> 24) != 0;
    CHECK(covered > 0);
  }
}

static void check_model(const char *root, const char *model, int firmware_count) {
  char standard[1024], variant[1024], error[512];
  snprintf(standard, sizeof standard, "%s/%s-adaptive/%s.kml", root, model, model);
  snprintf(variant, sizeof variant, "%s/%s-dmstyle/%s.kml", root, model, model);
  np_app *app = np_open(standard);
  CHECK(app && !app->kml->dm_style);
  CHECK(np_firmware_count(app) == firmware_count);
  char last_firmware[64];
  if (firmware_count > 1) {
    snprintf(last_firmware, sizeof last_firmware, "%s", np_firmware_name(app, firmware_count - 1));
    CHECK(np_firmware_select(app, last_firmware));
  }
  press(app, 41);  /* ON */
  press(app, 35);  /* clear the initial Pr Error on the 12C */
  press(app, 37);  /* 1 */
  press(app, 36);  /* ENTER */
  press(app, 38);  /* 2 */
  sim_t *sim = app->sim;
  char text[40];
  snprintf(text, sizeof text, "%s", np_display_text(app));
  CHECK(np_select_skin(app, variant, error, sizeof error));
  CHECK(app->sim == sim && app->kml->dm_style && !strcmp(app->kml->label, "DM Style"));
  CHECK(np_firmware_count(app) == firmware_count);
  if (firmware_count > 1)
    CHECK(!strcmp(np_firmware_current(app), last_firmware));

  CHECK(np_has_two_orientations(app));
  CHECK(np_set_render_size(app, 840, 520));
  CHECK(np_render(app));
  CHECK(!strcmp(np_display_text(app), text));
  check_layout(app);
  bool upper = false, lower = false;
  for (int row = 0; row < NP_DM_ROWS / 2; row++) {
    upper |= app->dm_frame.row[row][0] || app->dm_frame.row[row][1];
    lower |= app->dm_frame.row[row + NP_DM_ROWS / 2][0] || app->dm_frame.row[row + NP_DM_ROWS / 2][1];
  }
  CHECK(upper && lower);
  CHECK(np_set_render_size(app, 475, 840));
  CHECK(np_render(app));
  check_layout(app);
  np_set_magnify(app, true);
  np_render(app);
  check_layout(app);
  CHECK(np_select_skin(app, standard, error, sizeof error));
  CHECK(app->sim == sim && !app->kml->dm_style && !app->stack_y);
  CHECK(!strcmp(np_display_text(app), text));
  np_close(app);

  app = np_open(variant);
  CHECK(app && app->kml->dm_style && np_firmware_count(app) == firmware_count);
  if (firmware_count > 1) {
    CHECK(np_firmware_select(app, last_firmware));
    CHECK(!strcmp(np_firmware_current(app), last_firmware));
    CHECK(app->kml->dm_style);
  }
  np_close(app);
}

static bool frame_glyph(const np_dm_frame *frame, int x, int y, unsigned glyph) {
  for (int row = 0; row < 8; row++)
    for (int col = 0; col < 5; col++)
      if (np_dm_dot(frame, x + col, y + row) != (np_dm_glyph[glyph][row] >> col & 1))
        return false;
  return true;
}

/* X and Y contain different numbers. Every published numeric X frame must
 * have the complete Y row for its base, even while the ROM is still awake. */
static void check_base_changes(const char *root) {
  char path[1024];
  snprintf(path, sizeof path, "%s/16c-dmstyle/16c.kml", root);
  np_app *app = np_open(path);
  CHECK(app && np_set_speed(app, 1));
  const int setup[] = {41, 35, 24, 37, 38, 39, 36, 38};  /* DEC, 123 ENTER 2 */
  for (size_t i = 0; i < sizeof setup / sizeof setup[0]; i++)
    press(app, setup[i]);
  enum { BASES = 4 };
  static const struct { int key, marker, last; } base[BASES] = {
    {23, NP_DM_LOWER_H, NP_DM_B}, {24, NP_DM_LOWER_D, NP_DM_3},
    {25, NP_DM_LOWER_O, NP_DM_3}, {26, NP_DM_LOWER_B, NP_DM_1}
  };
  np_dm_frame settled[BASES];
  for (int i = 0; i < BASES; i++) {
    press(app, base[i].key);
    np_render(app);
    settled[i] = app->dm_frame;
    CHECK(frame_glyph(&settled[i], 78, 0, base[i].marker));
    CHECK(frame_glyph(&settled[i], 62, 0, base[i].last));
    CHECK(frame_glyph(&settled[i], 78, 8, base[i].marker));
  }
  int frames = 0;
  for (int from = 0; from < BASES; from++)
    for (int to = 0; to < BASES; to++) {
      if (from == to)
        continue;
      press(app, base[from].key);
      np_render(app);
      for (int down = 1; down >= 0; down--) {
        sim_key(app->sim, base[to].key, down);
        /* At this resolution each tick advances at most one ROM cycle. */
        for (int tick = 0; tick < 3200; tick++) {
          np_tick(app, 0.000125);
          if (app->dirty && np_render(app)) {
            frames++;
            for (int i = 0; i < BASES; i++) {
              if (!frame_glyph(&app->dm_frame, 78, 8, base[i].marker))
                continue;
              if (memcmp(app->dm_frame.row, settled[i].row, 8 * sizeof settled[i].row[0])) {
                fprintf(stderr, "base key %d -> %d, X in %d, stale Y (down %d, tick %d)\n",
                        base[from].key, base[to].key, base[i].key, down, tick);
                exit(1);
              }
            }
          }
        }
      }
      CHECK(!memcmp(&app->dm_frame, &settled[to], sizeof app->dm_frame));
    }
  printf("HP-16C integer bases: all %d rendered frames across 12 changes checked\n", frames);
  np_close(app);
}

/* Hold the decimal point while turning on: it swaps the radix mark and the digit separator. */
static void swap_radix_mark(np_app *app) {
  press(app, 41);  /* OFF */
  sim_key(app->sim, 48, true);
  sim_advance(app->sim, 20000);
  sim_key(app->sim, 41, true);
  sim_advance(app->sim, 40000);
  sim_key(app->sim, 41, false);
  sim_advance(app->sim, 40000);
  sim_key(app->sim, 48, false);
  sim_advance(app->sim, 70000);
}

/* The mark after the tenth digit, on both stack lines: one blank column after the digit,
 * as inside the number; a comma's lower pixel is one column left of its upper one. */
static void check_mark_dots(np_app *app, bool comma) {
  np_render(app);
  CHECK(app->display[10] & 0x80);
  CHECK(!(app->display[10] & 0x100) == !comma);
  for (int row = 0; row <= 8; row += 8)
    for (int dy = 0; dy < 8; dy++) {
      CHECK(np_dm_dot(&app->dm_frame, 83, row + dy) == (comma && dy == 7));
      CHECK(np_dm_dot(&app->dm_frame, 84, row + dy) == (dy == 6 || (!comma && dy == 5)));
    }
}

/* A ten-digit integer occupies the original ten cells. Its decimal point or comma
 * needs the next column on both stack lines. */
static void check_last_period(const char *root, const char *model) {
  char path[1024];
  snprintf(path, sizeof path, "%s/%s-dmstyle/%s.kml", root, model, model);
  np_app *app = np_open(path);
  CHECK(app);
  press(app, 41);
  press(app, 35);
  if (!strcmp(model, "16c")) {
    press(app, 42); press(app, 45); press(app, 47);  /* f FLOAT 0 */
  }
  for (int i = 0; i < 10; i++)
    press(app, 38);
  press(app, 36);
  check_mark_dots(app, false);
  swap_radix_mark(app);
  check_mark_dots(app, true);
  np_close(app);
}

int main(int argc, char **argv) {
  CHECK(argc == 2);
  const char *models[] = {"10c", "11c", "12c", "15c", "16c"};
  for (size_t i = 0; i < sizeof models / sizeof models[0]; i++)
    check_last_period(argv[1], models[i]);
  check_base_changes(argv[1]);
  check_model(argv[1], "10c", 0);
  check_model(argv[1], "11c", 0);
  check_model(argv[1], "12c", 2);
  check_model(argv[1], "15c", 3);
  check_model(argv[1], "16c", 3);
  puts("DM Style faces and firmware: PASS");
  return 0;
}
