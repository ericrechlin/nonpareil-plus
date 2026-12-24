/* SPDX-License-Identifier: GPL-2.0-or-later */
#ifndef NP_TEST_DM_KEYS_H
#define NP_TEST_DM_KEYS_H
#include "app.h"

/* Each Voyager press starts at the keyboard. Once a whole slice (longer
   than the Nut's release debounce) executes no instructions the calculator
   is asleep. Keep the original ceiling for long-running operations. */
static void press(np_app *app, int key) {
  sim_key(app->sim, key, true);
  sim_advance(app->sim, 4000);
  sim_key(app->sim, key, false);
  for (unsigned left = 70000; left;) {
    uint64_t before = sim_get_cycle_count(app->sim);
    unsigned slice = left < 512 ? left : 512;
    sim_advance(app->sim, slice);
    if (sim_get_cycle_count(app->sim) == before) break;
    left -= slice;
  }
}
#endif
