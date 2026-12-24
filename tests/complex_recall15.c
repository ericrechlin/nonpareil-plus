/* SPDX-License-Identifier: GPL-2.0-or-later */
/* HP-15C complex mode: RCL after a lift-disabling key (ENTER) must put zero in
   the imaginary X-register (HP-15C Owner's Handbook, sec. 11, "Stack Lift in
   Complex Mode": every nonneutral function except <- and CLx causes the
   imaginary X-register to be cleared when the next number is keyed in or
   recalled).  The ROM decides this; a failure here is a CPU/state bug. */
#include "app.h"
#include "firmware_open.h"
#include <string.h>
#include <ctype.h>
static int fails;
static void press(np_app *a, int k) {
  sim_key(a->sim, k, true);
  sim_advance(a->sim, 5000);
  sim_key(a->sim, k, false);
  sim_advance(a->sim, 10000);
}
/* key codes: f=42 g=43 STO=44 RCL=45 ENTER=36 f-I=25 f-ReIm=30 CHS=16 digits 0=47 1..9=37..39,27..29,17..19 */
static const int D[10] = {47, 37, 38, 39, 27, 28, 29, 17, 18, 19};
static void num(np_app *a, int d) { press(a, D[d]); }
static void f(np_app *a, int k) { press(a, 42); press(a, k); }
static void g(np_app *a, int k) { press(a, 43); press(a, k); }
static double xval(np_app *a) {
  const char *t = np_display_text(a); /* e.g. "  3.0000" */
  return atof(t);
}
static void setup(np_app *a) {
  press(a, 41); press(a, 35); /* ON then clear-ish */
  g(a, 27); num(a, 8);        /* g SF 8: Complex mode */
  num(a, 7); press(a, 44); num(a, 1); /* 7 STO 1 */
  num(a, 2); press(a, 36); num(a, 3); f(a, 25); /* 2 ENTER 3 f I: X = 2+3i */
}
static void check(const char *name, double got, double want) {
  printf("%-44s real-after-Re<>Im = %g (want %g) %s\n", name, got, want, got == want ? "ok" : "FAIL");
  if (got != want) fails++;
}
static np_app *fresh(const char *kml) {
  np_app *a = np_test_open(kml);
  if (a) sim_advance(a->sim, 20000);
  return a;
}
#define CASE(name, want, body)                                                 \
  do {                                                                         \
    np_app *a = fresh(argv[1]);                                                \
    if (!a) return 2;                                                          \
    setup(a);                                                                  \
    body;                                                                      \
    f(a, 30);                                                                  \
    check(name, xval(a), want);                                                \
    np_close(a);                                                               \
  } while (0)
int main(int argc, char **argv) {
  if (argc != 2) return 2;
  CASE("RCL 1", 0, (press(a, 45), num(a, 1)));
  CASE("ENTER RCL 1", 0, (press(a, 36), press(a, 45), num(a, 1)));
  CASE("ENTER ENTER RCL 1", 0, (press(a, 36), press(a, 36), press(a, 45), num(a, 1)));
  CASE("ENTER 5", 0, (press(a, 36), num(a, 5)));
  CASE("ENTER ENTER 5", 0, (press(a, 36), press(a, 36), num(a, 5)));
  CASE("5", 0, num(a, 5));
  CASE("CLx RCL 1 (exempt: imag kept)", 3, (g(a, 35), press(a, 45), num(a, 1)));
  CASE("CLx 5 (exempt: imag kept)", 3, (g(a, 35), num(a, 5)));
  return fails ? 1 : 0;
}
