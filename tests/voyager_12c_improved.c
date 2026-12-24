/* SPDX-License-Identifier: GPL-2.0-or-later */
/* The 12C improved firmware (ncd/12c/12c-improved.asm): CLx as
   backspace while a number is typed, and the 11C/15C/16C-style number entry
   display.  np-voyager-12c-improved-test CALCULATORS
   The expected displays are the rows of the checklist in "HP-12C CE Multi F2F2 TEST:
   15C-style number entry and CLx backspace (hardware test guide)" (J. Gonzalez
   Divasson, 17 Nov 2026), in its order, in 12C mode with the f 2 display and the
   period setting.  The same keys on the original 12C firmware are checked where
   they differ (the guide's "ECEC / F1F1" column) and where the guide says
   "unchanged" (g CLx, f CLx, program mode, a program's own CLx). */
#include "test_model_face.h"
#include "firmware.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

static int failures, checks;
#define CHECK(cond, ...) do { checks++; if (!(cond)) { fprintf(stderr, "FAIL: " __VA_ARGS__); fputc('\n', stderr); failures++; } } while (0)

static void tick(np_app *a, double s) {
  while (s > 0) { double f = s > 0.016 ? 0.016 : s; np_tick(a, f); s -= f; }
}
static void key(np_app *a, int c) {
  sim_key(a->sim, c, true); tick(a, 0.15);
  sim_key(a->sim, c, false); tick(a, 0.4);
}
static const struct { const char *name; int code; } keys[] = {
  {"0", 47}, {"1", 37}, {"2", 38}, {"3", 39}, {"4", 27}, {"5", 28}, {"6", 29}, {"7", 17}, {"8", 18}, {"9", 19},
  {".", 48}, {"CHS", 16}, {"EEX", 26}, {"ENTER", 36}, {"CLx", 35}, {"STO", 44}, {"RCL", 45},
  {"f", 42}, {"g", 43}, {"+", 40}, {"R/S", 31}, {"SST", 32}, {"RDN", 33}, {"ON", 41},
  {"/", 10}, {"*", 20}, {"-", 30}, {"n", 11}, {"i", 12}, {"PV", 13}, {"PMT", 14}, {"FV", 15}, {"%", 25}, {"yx", 21}};
/* Press the space-separated key names. */
static void press(np_app *a, const char *text) {
  char copy[256];
  snprintf(copy, sizeof copy, "%s", text);
  for (char *t = strtok(copy, " "); t; t = strtok(NULL, " ")) {
    int code = -1;
    for (unsigned i = 0; i < sizeof keys / sizeof keys[0]; i++)
      if (!strcmp(keys[i].name, t)) code = keys[i].code;
    if (code < 0) { fprintf(stderr, "test bug: key %s\n", t); exit(2); }
    key(a, code);
  }
}
/* The display, trimmed, runs of spaces as one (the guide writes "12 03"). */
static const char *shown(np_app *a) {
  static char out[64];
  const char *s = np_display_text(a);
  int n = 0, space = 1;
  for (; *s && n < 60; s++) {
    if (*s == ' ') { if (!space) out[n++] = ' '; space = 1; }
    else { out[n++] = *s; space = 0; }
  }
  while (n && out[n - 1] == ' ') n--;
  out[n] = 0;
  return out;
}
static void expect(np_app *a, const char *keys_, const char *want) {
  press(a, keys_);
  CHECK(!strcmp(shown(a), want), "after [%s]: [%s], expected [%s]", keys_, shown(a), want);
}
/* A fresh start: end any number being typed and clear X. */
static void reset(np_app *a) { press(a, "ENTER CLx"); }
static np_app *start(const char *dir, const char *firmware) {
  char path[4096];
  snprintf(path, sizeof path, "%s/12c" NP_TEST_MODEL_SUFFIX "/12c.kml", dir);
  np_app *a = np_open(path);
  if (!a) { fprintf(stderr, "cannot open %s\n", path); exit(1); }
  if (!np_firmware_select(a, firmware)) { fprintf(stderr, "cannot select %s\n", firmware); exit(1); }
  tick(a, 1.0);
  if (!*shown(a)) key(a, 41);
  tick(a, 0.5);
  key(a, 35);                                /* clear the cold start's Pr Error */
  press(a, "f 2");                           /* the guide's display: f 2 (FIX 2) */
  press(a, "ENTER CLx");
  return a;
}
/* The comma setting, as the ROM reads it at power-on: off, hold ON, then hold . (guide:
   "Comma setting (OFF, hold ., press ON)"; the single-key Voyager scanner needs ON
   to wake first, as in tests/display_value.c). */
static void toggle_comma(np_app *a) {
  key(a, 41);                                /* off */
  sim_key(a->sim, 41, true); sim_advance(a->sim, 64);
  sim_key(a->sim, 48, true); sim_advance(a->sim, 100000);
  sim_key(a->sim, 48, false); sim_key(a->sim, 41, false); sim_advance(a->sim, 100000);
  tick(a, 1.0);
}

static void every_cell(np_app *a, char radix);
static void entry_display(np_app *a) {
  expect(a, "1", "1");
  expect(a, "2", "12");
  expect(a, "3", "123");
  expect(a, ".", "123.");
  expect(a, "4 5 6", "123.456");
  expect(a, "ENTER", "123.46");
  reset(a);
  expect(a, ". 5", "0.5");
  reset(a);
  expect(a, "1 2 EEX", "12 00");
  expect(a, "3", "12 03");
  expect(a, "CHS", "12 -03");
  reset(a);
  expect(a, "1 2 CHS", "-12");
  reset(a);
  expect(a, "1 2 3 4 5 6 7 8 9 0", "1,234,567,890");
  reset(a);
  expect(a, "4 5 STO", "45");
  expect(a, "1", "45.00");                   /* STO 1 completes: back to FIX 2 */
  expect(a, "4 5 f", "45");
  press(a, "CLx");                           /* ends the f prefix */
  reset(a);
  expect(a, "1 . 5 EEX 2", "1.5 02");        /* a typed point stays while EEX is typed */
  reset(a);
  every_cell(a, '.');
}
/* Every position the point can take: 1 to 10 digits typed, no point (the 12C's own
   ten cells, two registers); then the same in the comma setting, where the grouping
   marks are points and the radix mark is a comma with a tail. */
static void every_cell(np_app *a, char radix) {
  static const char *want[] = {"1", "11", "111", "1,111", "11,111", "111,111", "1,111,111",
                               "11,111,111", "111,111,111", "1,111,111,111"};
  reset(a);
  for (int n = 0; n < 10; n++) {
    char w[32];
    snprintf(w, sizeof w, "%s", want[n]);
    if (radix == ',') for (char *c = w; *c; c++) if (*c == ',') *c = '.';
    expect(a, "1", w);
  }
  expect(a, ".", radix == '.' ? "1,111,111,111." : "1.111.111.111,");
  reset(a);
}
static void comma_setting(np_app *a) {
  toggle_comma(a);
  every_cell(a, ',');
  expect(a, "1 2 3", "123");
  expect(a, ".", "123,");
  expect(a, "4 5", "123,45");
  reset(a);
  expect(a, "1 2 3 4 5", "12.345");
  reset(a);
  toggle_comma(a);
  expect(a, "1 2 3", "123");
  expect(a, ".", "123.");
  reset(a);
}
static void clx_backspace(np_app *a) {
  expect(a, "1 2 3 CLx", "12");
  expect(a, "CLx", "1");
  expect(a, "CLx", "0.00");
  expect(a, "1 . 5 CLx", "1.");
  expect(a, "CLx", "1");
  expect(a, "7", "17");
  reset(a);
  expect(a, "4 5 CHS CLx", "-4");
  expect(a, "CLx", "0.00");
  expect(a, "1 . 5 EEX 2 3", "1.5 23");
  expect(a, "CLx", "1.5 02");
  expect(a, "CLx", "1.5 00");
  expect(a, "CLx", "1.5");
  expect(a, "CLx", "1.");
  reset(a);
  expect(a, "2 EEX 4 CHS", "2 -04");
  expect(a, "CLx", "2 -00");
  expect(a, "CLx", "2 00");
  expect(a, "CLx", "2");
  reset(a);
  expect(a, "5 ENTER 1 2 CLx 3 +", "18.00");
  reset(a);
  expect(a, "7 ENTER 8 + 1 CLx 2 +", "17.00");   /* stack lift off after the last digit is gone */
  reset(a);
  expect(a, "1 2 ENTER CLx", "0.00");
  expect(a, "5 6 STO CLx", "0.00");
  expect(a, "5 6 RCL CLx", "0.00");
  expect(a, "5 6 STO + CLx", "0.00");
  reset(a);
}
/* Programs: the keys typed in program mode, then back to run mode at step 00. */
static void programs(np_app *a) {
  press(a, "f R/S f RDN");                   /* f P/R, f CLEAR PRGM */
  press(a, "1 2 R/S 4 . 5");
  press(a, "f R/S g R/S 0 0");               /* f P/R, g GTO 00 */
  press(a, "R/S");
  tick(a, 3.0);
  CHECK(!strcmp(shown(a), "12.00"), "program stopped mid-number: [%s], expected [12.00]", shown(a));
  expect(a, "3", "3");
  reset(a);
  /* SST from step 00: the digit steps show 1, 12 without a separator, then 12.00 at R/S. */
  press(a, "f RDN");                         /* run mode: f CLEAR PRGM, step 00 */
  press(a, "SST"); CHECK(!strcmp(shown(a), "1"), "SST step 1: [%s]", shown(a));
  press(a, "SST"); CHECK(!strcmp(shown(a), "12"), "SST step 2: [%s]", shown(a));
  press(a, "SST"); tick(a, 2.0); CHECK(!strcmp(shown(a), "12.00"), "SST at the R/S step: [%s]", shown(a));
  reset(a);
  /* A program's own CLx is the normal one; in program mode CLx is stored as step 35. */
  press(a, "f R/S f RDN");
  press(a, "1 2 CLx 3 +");
  CHECK(!strcmp(shown(a), "05- 40"), "program mode shows [%s]", shown(a));
  press(a, "f R/S f RDN");                   /* run mode, step 00: SST through 1 2 CLx 3 + */
  press(a, "SST"); CHECK(!strcmp(shown(a), "1"), "SST 1: [%s]", shown(a));
  press(a, "SST"); CHECK(!strcmp(shown(a), "12"), "SST 2: [%s]", shown(a));
  press(a, "SST"); CHECK(!strcmp(shown(a), "0.00"), "SST at the program's CLx step is the normal CLx: [%s]", shown(a));
  press(a, "5 ENTER R/S");
  tick(a, 3.0);
  CHECK(!strcmp(shown(a), "8.00"), "program 1 2 CLx 3 +, run on 5: [%s], expected [8.00]", shown(a));
  reset(a);
  press(a, "f R/S f RDN");
  press(a, "CLx");
  CHECK(!strcmp(shown(a), "01- 35"), "CLx in program mode: [%s], expected [01- 35]", shown(a));
  press(a, "f R/S");
}
/* The same keys on the original firmware (the guide's ECEC / F1F1 column) and the
   keys the guide says are unchanged. */
static void same_or_original(const char *dir) {
  np_app *o = start(dir, "12c"), *n = start(dir, "12c-improved");
  expect(o, "1 2 3", "123.");
  expect(n, "1 2 3", "123");
  expect(o, "CLx", "0.00");                  /* the original: CLx clears X */
  expect(n, "CLx", "12");
  reset(o); reset(n);
  expect(o, "1 2 EEX 3", "12. 03");
  reset(o);
  static const char *unchanged[] = {"1 2 3 g CLx", "1 2 3 f CLx", "1 2 3 g CLx CLx", "1 2 3 ENTER CLx", "5 ENTER 7 + CLx",
    /* the rest of the 12C, finished numbers and financial keys, is the original's */
    "5 ENTER 7 + 3 *", "2 ENTER 1 0 yx", "1 0 n 5 i 1 0 0 0 CHS PV PMT", "7 STO 5 CLx RCL 5",
    "1 2 3 4 ENTER 5 %", "1 . 5 EEX 3 ENTER 2 *", "3 ENTER 4 / f 4"};
  for (unsigned i = 0; i < sizeof unchanged / sizeof unchanged[0]; i++) {
    reset(o); reset(n);
    press(o, unchanged[i]); press(n, unchanged[i]);
    CHECK(!strcmp(shown(o), shown(n)), "[%s]: original [%s], improved [%s]", unchanged[i], shown(o), shown(n));
  }
  np_close(o); np_close(n);
}
int main(int argc, char **argv) {
  if (argc != 2) return 2;
  np_app *a = start(argv[1], "12c-improved");
  CHECK(!strcmp(np_firmware_current(a), "12c-improved"), "runs %s", np_firmware_current(a));
  entry_display(a);
  comma_setting(a);
  clx_backspace(a);
  programs(a);
  np_close(a);
  same_or_original(argv[1]);
  printf("%d checks, %d failures\n", checks, failures);
  return failures ? 1 : 0;
}
