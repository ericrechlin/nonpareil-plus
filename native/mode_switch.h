/* SPDX-License-Identifier: GPL-2.0-or-later */
/* The PRGM/RUN switch of a calculator that has one, as the face that is loaded has it: for Set in Stack and
   Registers, Paste and the program loader. The rest toggles PRGM with a key, or has no program memory. */
#ifndef NP_MODE_SWITCH_H
#define NP_MODE_SWITCH_H
#include "app.h"
#include <string.h>

typedef struct {
  int number, prgm, run; /* the switch and its two positions */
} np_mode_switch;

static inline bool np_mode_switch_find(const np_app *a, np_mode_switch *out) {
  static const struct {
    const char *model;
    np_mode_switch at;
  } switches[] = {{"25", {1, 0, 1}}, {"25c", {1, 0, 1}}, {"29c", {1, 0, 1}}, {"33c", {1, 0, 1}}, {"33e", {1, 0, 1}},
                  {"34c", {1, 0, 1}}, {"67", {1, 0, 1}}, {"97", {2, 0, 1}}, {"95c", {2, 0, 1}}, {"55", {1, 1, 2}},
                  {"65", {1, 1, 0}}, {"19c", {1, 0, 1}}};
  if (!a || !a->kml || !a->kml->model)
    return false;
  for (size_t i = 0; i < sizeof switches / sizeof *switches; i++)
    if (!strcmp(a->kml->model, switches[i].model)) {
      *out = switches[i].at;
      /* The HP-19C's one switch is OFF / PRGM / RUN; its stock skin has PRGM / RUN alone. */
      if (!strcmp(a->kml->model, "19c") && a->kml->kswitch[0])
        *out = (np_mode_switch){0, 1, 2};
      return true;
    }
  return false;
}
/* At RUN, or a model without the switch. */
static inline bool np_mode_switch_run(const np_app *a) {
  np_mode_switch at;
  uint8_t position;
  return !np_mode_switch_find(a, &at) ||
         (sim_get_switch(a->sim, (uint8_t)at.number, &position) && position == at.run);
}
#endif
