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
