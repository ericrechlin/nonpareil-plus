/* SPDX-License-Identifier: GPL-2.0-or-later */
#ifndef NP_TEST_PROGRAM_MODEL_H
#define NP_TEST_PROGRAM_MODEL_H
#include "app.h"
#include "firmware.h"
#include <stdio.h>
#include <string.h>

/* Program tests drive the ROM without a display surface. Max and Extended
   start on their parent faces. Some models only have an adaptive face. */
static np_app *open_model(const char *calculators, const char *model) {
  char path[4096];
  const char *face = !strcmp(model, "15c-192") ? "15c" : !strcmp(model, "16c-extended") ? "16c" : model;
  snprintf(path, sizeof path, "%s/%s/%s.kml", calculators, face, face);
  np_app *a = np_open_for_keyboard(path);
  if (!a && (!strcmp(face, "95c") || !strcmp(face, "97") || !strcmp(face, "75c"))) {
    snprintf(path, sizeof path, "%s/%s-adaptive/%s.kml", calculators, face, face);
    a = np_open_for_keyboard(path);
  }
  if (!a) return NULL;
  if (face != model && !np_firmware_select(a, model)) {
    np_close(a);
    return NULL;
  }
  sim_advance(a->sim, 300000);
  return a;
}
#endif
