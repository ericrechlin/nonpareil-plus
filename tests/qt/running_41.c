// SPDX-License-Identifier: GPL-2.0-or-later
// tests/running_41.h for the C++ test of the Linux program.
#include <stdio.h>
#include "../running_41.h"
#include "qt_bridge.h"

bool ui_running_41_start(npq_app *a);
double ui_running_41_count(npq_app *a);
double ui_running_41_saved(const char *kml, const char *file);
bool ui_running_41_goes_on(double before, double saved, double back, double later);
bool ui_running_41_start(npq_app *a) { return running_41_start((np_app *)a); }
double ui_running_41_count(npq_app *a) { return running_41_count((np_app *)a); }
double ui_running_41_saved(const char *kml, const char *file) { return running_41_saved(np_open(kml), file); }
bool ui_running_41_goes_on(double before, double saved, double back, double later) { return running_41_goes_on(before, saved, back, later); }

void ui_startup_key(npq_app *app, int key);
bool ui_startup_stack(npq_app *app, uint64_t stack[4]);
void ui_startup_key(npq_app *app, int key) {
  np_app *a = (np_app *)app;
  sim_key(a->sim, key, true);
  np_tick(a, 0.08);
  sim_key(a->sim, key, false);
  for (int i = 0; i < 5; i++) np_tick(a, 0.1);
}
bool ui_startup_stack(npq_app *app, uint64_t stack[4]) {
  for (int i = 0; i < 4; i++)
    if (!sim_read_ram(((np_app *)app)->sim, i, stack + i)) return false;
  return true;
}
