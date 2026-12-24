/* SPDX-License-Identifier: GPL-2.0-or-later */
#include "app.h"
#include "card_library.h"
#include "card_slot.h"
#include "card_vector.h"
#include "magcard.h"
#include <emscripten/emscripten.h>
#include <stdlib.h>
#include <string.h>

np_app *lite_card_app(void);
char *lite_card_message(size_t *capacity);

EMSCRIPTEN_KEEPALIVE
int lite_card_action(const char *manifest, unsigned index, int show) {
  np_card_library *library = np_card_library_open(manifest);
  size_t capacity;
  char *message = lite_card_message(&capacity);
  bool ok = show ? np_card_show(lite_card_app(), library, index, message, capacity)
                 : np_card_load_report(lite_card_app(), library, index, message, capacity);
  np_card_library_close(library);
  return ok;
}

EMSCRIPTEN_KEEPALIVE
const char *lite_card_field(unsigned field) {
  return np_card_slot_field(lite_card_app(), field);
}

EMSCRIPTEN_KEEPALIVE
int lite_card_current(void) {
  np_app *app = lite_card_app();
  const np_card_slot *slot = np_card_band(app);
  return slot ? (slot == &app->shown ? 2 : 1) : 0;
}

EMSCRIPTEN_KEEPALIVE
unsigned lite_card_revision(void) {
  return lite_card_app()->card_revision;
}

EMSCRIPTEN_KEEPALIVE
int lite_card_label(int check, const char *title, const char *a, const char *b, const char *c,
                    const char *d, const char *e) {
  const char *labels[] = {a, b, c, d, e};
  np_app *app = lite_card_app();
  if (!check) return np_card_label(app, title, labels);
  if (!np_card_valid_text(title, sizeof app->slot.title, false)) return false;
  bool hp65 = !strcmp(app->kml->model, "65");
  for (int i = 0; i < 5; i++) if (!np_card_valid_label(labels[i], hp65)) return false;
  return true;
}

EMSCRIPTEN_KEEPALIVE
int lite_card_save_shown(const char *path) {
  np_app *app = lite_card_app();
  if (!*app->shown.id || !*path) return false;

  /* Export the shown program with its current lettering into a card file.
     The live reader can contain a different program and stays untouched. */
  np_app copy = {.kml = app->kml, .slot = app->shown};
  crc_card_side_t media;
  char text[4096];
  if (!strcmp(app->kml->model, "65")) {
    FILE *file = fopen(path, "rb");
    if (!file) return false;
    size_t length = fread(text, 1, sizeof text - 1, file);
    bool ok = !ferror(file) && feof(file);
    fclose(file);
    if (!ok) return false;
    text[length] = 0;
    char *label = strstr(text, "\nCARD NP-LABEL");
    if (label) label[1] = 0;
    copy.card = text;
  } else {
    if (!np_magcard_read(path, true, &media)) return false;
    copy.card = &media;
  }
  return np_card_save(&copy, "/saved-card");
}

static uint32_t *pixels;
static np_card_rect band;

static bool allocate_pixels(int width, int height) {
  free(pixels);
  pixels = NULL;
  if (width < 1 || height < 1 || width > 4096 || height > 4096) return false;
  pixels = malloc((size_t)width * height * sizeof *pixels);
  return pixels != NULL;
}

static bool load_art(const char *path, bool current, np_card_vector *art) {
  np_app *app = lite_card_app();
  const np_card_slot *slot = current ? np_card_band(app) : NULL;
  bool original = *path && (!slot || !slot->labelled) && np_card_vector_load_sidecar(path, art);
  if (slot) {
    np_card_vector_slot(app, art, original);
    return true;
  }
  return original;
}

EMSCRIPTEN_KEEPALIVE
const uint32_t *lite_card_preview(const char *path, int current, int width, int height) {
  np_card_vector art = {0};
  if (!load_art(path, current, &art)) return NULL;
  bool ok = allocate_pixels(width, height) && np_card_vector_paint(&art, pixels, width, height, 0);
  np_card_vector_free(&art);
  return ok ? pixels : NULL;
}

EMSCRIPTEN_KEEPALIVE
const uint32_t *lite_card_band(const char *path) {
  np_app *app = lite_card_app();
  if (!np_card_band(app)) return NULL;
  np_card_rect keys[5] = {0};
  for (int i = 0; i < app->kml->button_count; i++) {
    const kml_button_t *key = app->kml->button[i];
    if (key && key->user_keycode >= 11 && key->user_keycode <= 15) {
      keys[key->user_keycode - 11] = (np_card_rect){key->offset.x, key->offset.y,
                                                  key->size.width, key->size.height};
    }
  }
  for (int i = 0; i < 5; i++) if (!keys[i].w) return NULL;
  np_card_geometry geometry;
  if (!np_card_geometry_make_skin(app, keys, &geometry)) return NULL;
  band = geometry.band;
  np_card_vector art = {0};
  if (!load_art(path, true, &art)) return NULL;
  np_card_clip clip = geometry.clip;
  for (int i = 0; i < clip.count; i++) {
    clip.point[i].x -= band.x;
    clip.point[i].y -= band.y;
  }
  double key_a = keys[0].x + keys[0].w * .5 - band.x;
  double key_e = keys[4].x + keys[4].w * .5 - band.x;
  bool handheld = strcmp(app->kml->model, "97") != 0;
  if (!clip.count && !handheld) {
    clip = (np_card_clip){.count = 4, .point = {{0, 0}, {band.w, 0},
                                             {band.w, band.h}, {0, band.h}}};
  }
  bool ok = allocate_pixels(band.w, band.h) &&
    np_card_vector_inserted_in_holder(&art, pixels, band.w, band.h, handheld, key_a, key_e,
                                      clip.count ? &clip : NULL);
  np_card_vector_free(&art);
  return ok ? pixels : NULL;
}

EMSCRIPTEN_KEEPALIVE
const np_card_rect *lite_card_band_rect(void) { return &band; }
