/* SPDX-License-Identifier: GPL-2.0-or-later
 * HP-41 program listing through the real ROM: imports a RAW program into an
 * emulated 41CV and steps it (PRGM mode, SST), printing the line the ROM
 * shows for every step. Used to derive the byte -> mnemonic table and to check
 * that a compiled RAW program reads back as its mnemonic listing.
 *
 *   np-hp41-listing <41cv.kml> <program.raw> <label> <steps> [module.mod ...]
 *
 * Modules, when given, are plugged in (ports 1, 2 ...) before the program is
 * imported, so their functions are shown by name instead of XROM n,m.
 *
 * program.raw "-" imports nothing: the program is one of a plugged module's own (a ROM program).
 * The program must start with LBL "<label>" (the first step shown is line 01).
 * Output: the display text after each step (line 01 first).
 */
#include "app.h"
#include "arch.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
static np_app *a;
static double rate;
static void run(double s) { sim_advance(a->sim, (uint64_t)(s * rate)); }
static void key(int k) { sim_key(a->sim, k, true); sim_advance(a->sim, 1000); sim_key(a->sim, k, false); sim_advance(a->sim, 5000); }
static void shift_key(int k) { key(31); key(k); }
static void text(const char *s) {
  for (; *s; s++) {
    if (*s == '-' || *s == '*' || *s == '/' || *s == '+') key(31);   /* shifted ALPHA characters */ np_key(a, *s, true); sim_advance(a->sim, 1000); np_key(a, *s, false); sim_advance(a->sim, 5000); }
}
int main(int argc, char **argv) {
  if (argc < 5) { fprintf(stderr, "usage: %s <41cv.kml> <program.raw> <label> <steps> [size=NNN] [module.mod ...]\n", argv[0]); return 2; }
  a = np_open_for_keyboard(argv[1]);
  if (!a) return 3;
  const char *size = NULL;
  for (int i = 5; i < argc; i++)
    if (!strncmp(argv[i], "size=", 5)) size = argv[i] + 5;
    else if (!np_module_load(a, argv[i])) { fprintf(stderr, "module %s not loaded\n", argv[i]); return 3; }
  rate = calcdef_get_clock_frequency(sim_get_calcdef(a->sim)) /
         get_arch_info(calcdef_get_arch(sim_get_calcdef(a->sim)))->word_length;
  if (!np_set_speed(a, 1)) return 3;
  run(1); key(44); run(0.5);                  /* ON, clear MEMORY LOST */
  if (size) { key(32); key(4); text("SIZE"); key(4); run(0.5); text(size); run(1.5); }   /* a long program needs SIZE first */
  if (strcmp(argv[2], "-") && !np_hp41_import_raw(a, argv[2])) { fprintf(stderr, "import failed\n"); return 4; }
  /* RUN mode: GTO "label" (shift RCL), then PRGM; the display is line 01 */
  shift_key(34); key(4); text(argv[3]); key(4); run(0.5);
  key(3); run(0.5);
  int steps = atoi(argv[4]);
  for (int i = 0; i < steps; i++) {
    if (i) { key(35); run(0.3); }                 /* SST */
    const char *shown = np_display_text(a);
    printf("%s\n", shown);
    /* A long ALPHA line scrolls its text across the display after showing the step; a key
       pressed meanwhile only stops the scroll, so let it finish before the next SST. */
    if (strlen(shown) >= 11 && strchr(shown, '?')) run(3.0);
  }
  np_close(a);
  return 0;
}
