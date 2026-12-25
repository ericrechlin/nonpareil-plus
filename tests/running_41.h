/* SPDX-License-Identifier: GPL-2.0-or-later */
/* An HP-41 with a program that counts in X and never stops, for the tests of the questions about changes. */
#ifndef RUNNING_41_H
#define RUNNING_41_H
#include "hp41_program.h"
#include "program_loader.h"
#include <stdio.h>

static bool running_41_start(np_app *a) {
  static const uint8_t program[] = {0xc0, 0x00, 0xf4, 0x00, 'C', 'N', 'T', 0x11, 0x40, 0x1d, 0xf3, 'C', 'N', 'T', 0xc0, 0x00, 0x0d};   /* LBL "CNT", 1, +, GTO "CNT" */
  static np_script_report started;
  if (!np_hp41_import_raw_bytes(a, program, sizeof program)) return false;
  np_script_run(a, "model: 41cv\nkeys: 0 ENTER\nxeq: CNT\n", &started);
  if (started.status == NP_PROG_OK) return true;
  fprintf(stderr, "the counting program: %s\n", started.message);
  return false;
}
/* How far it has counted: in X, or in Y while the 1 to be added stands in X. */
static double running_41_count(np_app *a) {
  double most = 0;
  for (unsigned y = 2; y <= 3; y++) {
    uint64_t v = 0;
    if (!sim_read_ram(a->sim, y, &v) || (v >> 8 & 15)) continue;   /* nothing below 1 */
    double n = 0;
    for (int digit = 12; digit >= 3; digit--) n = n * 10 + (double)(v >> 4 * digit & 15);
    for (int e = (int)(v >> 4 & 15) * 10 + (int)(v & 15); e < 9; e++) n /= 10;
    if (n > most) most = n;
  }
  return most;
}
/* The count in a state file, opened in the calculator given, which is closed. */
static double running_41_saved(np_app *fresh, const char *file) {
  const double n = fresh && np_state_restore(fresh, file) ? running_41_count(fresh) : -1;
  if (fresh) np_close(fresh);
  return n;
}
/* Just before the save, in the file, as it came back, and later. */
static bool running_41_goes_on(double before, double saved, double back, double later) {
  printf("the running HP-41CV: %g before, %g in the file, %g as it came back, %g later\n", before, saved, back, later);
  return before >= 20 && before <= saved && saved <= back && back < later;
}
#endif
