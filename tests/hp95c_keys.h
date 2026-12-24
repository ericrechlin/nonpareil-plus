/* SPDX-License-Identifier: GPL-2.0-or-later */
#ifndef NP_TEST_HP95C_KEYS_H
#define NP_TEST_HP95C_KEYS_H
#include "../tools/exact_advance.h"
#include "power_switch.h"

/* np_reconfigure creates a new simulator. Use the same switch defaults
   as a cold start, keeping only the already resolved skin between cases. */
static bool reset_95c(sim_t *sim, void *context) {
  const kml_t *skin = context;
  sim_reset(sim);
  for (int i = 0; i < KML_MAX_SWITCH; i++)
    if (skin->kswitch[i])
      sim_set_switch(sim, i, skin->kswitch[i]->default_position);
  np_power_switch_sync(sim);
  return true;
}
static np_app *start_95c(np_app *a, const char *kml) {
  if (a) {
    if (!np_reconfigure(a, reset_95c, a->kml)) {
      fprintf(stderr, "cannot reset %s\n", kml);
      exit(1);
    }
    np_paper_clear(a);
  } else {
    a = np_open(kml);
    if (!a) { fprintf(stderr, "cannot open %s\n", kml); exit(1); }
  }
  return a;
}

/* The 95C uses the same Woodstock ACT as the 97. Keep all key and printer
   timings, skipping only whole periods of a proven idle loop. */
static void key(np_app *a, int k) {
  sim_key(a->sim, k, true);
  sim_advance(a->sim, 3000);
  sim_key(a->sim, k, false);
  np_exact_advance(a, key_settle);
}
static void sw(np_app *a, int n, int p) {
  CHECK(sim_set_switch(a->sim, n, p));
  np_exact_advance(a, 20000);
}
#endif
