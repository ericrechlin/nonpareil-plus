/* SPDX-License-Identifier: GPL-2.0-or-later */
/* Every keystroke example on the HP-12C back label
   (native/back_labels/12C Back.svg, transcribed from the label photograph)
   keyed on the emulated HP-12C. The answers are the HP-12C Owner's Handbook's
   where it works the same example (simple interest pp. 37-38: 5.25, 455.25,
   5.18, 455.18; days between dates p. 35: 500, 492; bond price p. 77: 87.62)
   and otherwise computed independently: May 31, 1981 + 120 days is Monday,
   September 28, 1981; a 360-month 13.75% loan of 50 000 pays 582.56, and its
   first 12 payments hold 6 867.43 interest and 123.29 principal (AMORT
   rounds every amount, the payment too, to the displayed decimals: handbook
   p. 61 footnote); the bond at 88.5 yields 8.13 (SIA formula,
   actual/actual, which gives the handbook's 87.62 and 8.15 for its own
   examples); depreciation by the textbook formulas.
   Usage: np-hp12c-back-label-test DIR (DIR holds 12c/12c.kml). */
#include "app.h"
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

static np_app *a;
static int failures;
static void tick(double seconds) {
  while (seconds > 0) { double f = seconds > 0.016 ? 0.016 : seconds; np_tick(a, f); seconds -= f; }
}
static bool blank(void) { const char *t = np_display_text(a); return strspn(t, " ") == strlen(t); }
static void key(int code) {
  sim_key(a->sim, code, true); tick(0.12); sim_key(a->sim, code, false); tick(0.3);
  /* Wait while the 12C computes (it shows "running"; YTM iterates). */
  for (int i = 0; i < 600 && (blank() || strstr(np_display_text(a), "running")); i++) tick(0.1);
  tick(0.3);
  if (getenv("NP_TRACE_KEYS")) fprintf(stderr, "key %d -> [%s]\n", code, np_display_text(a));
}
enum { K_N = 11, K_I, K_PV, K_PMT, K_FV, K_CHS, K_DIV = 10, K_YX = 21, K_1X, K_PT, K_DP, K_PCT, K_EEX,
       K_RDN = 33, K_XY, K_CLX, K_ENTER, K_ON = 41, K_F, K_G, K_DOT = 48, K_PLUS = 40 };
static const int digit[10] = {47, 37, 38, 39, 27, 28, 29, 17, 18, 19};
static void number(const char *s) {
  for (; *s; s++) key(*s == '.' ? K_DOT : digit[*s - '0']);
}
/* The display without spaces or thousands separators. */
static const char *shown(void) {
  static char buf[64];
  size_t n = 0;
  for (const char *t = np_display_text(a); *t && n + 1 < sizeof buf; t++)
    if (*t != ' ' && *t != ',') buf[n++] = *t;
  buf[n] = 0;
  return buf;
}
/* Dates: the digits shown, in order (the date's separators and the weekday
   digit are display punctuation and spacing). */
static void expect_date(const char *step, const char *want_digits, const char *meaning) {
  char digits[32]; size_t n = 0;
  for (const char *t = np_display_text(a); *t && n + 1 < sizeof digits; t++) if (*t >= '0' && *t <= '9') digits[n++] = *t;
  digits[n] = 0;
  bool ok = !strcmp(digits, want_digits);
  printf("%-4s %s: shows [%s] (answer %s)\n", ok ? "ok" : "FAIL", step, np_display_text(a), meaning);
  failures += !ok;
}
static void expect(const char *step, double want, double tolerance) {
  double got = atof(shown());
  bool ok = fabs(got - want) <= tolerance + 1e-9;
  printf("%-4s %s: shows %s (answer %.2f)\n", ok ? "ok" : "FAIL", step, np_display_text(a), want);
  failures += !ok;
}
static void clear_fin(void) { key(K_F); key(K_XY); }

int main(int argc, char **argv) {
  if (argc != 2) return 2;
  char path[4096];
  snprintf(path, sizeof path, "%s/12c/12c.kml", argv[1]);
  a = np_open(path);
  if (!a) { fprintf(stderr, "cannot open %s\n", path); return 1; }
  tick(1.0);
  if (blank()) { sim_key(a->sim, K_ON, true); tick(0.12); sim_key(a->sim, K_ON, false); tick(1.0); }
  if (strstr(np_display_text(a), "Error")) key(K_CLX);  /* Pr Error after a fresh start */
  key(K_G); key(28);  /* M.DY (the label's * footnote) */
  /* DATE: 5/31/81 + 120 days. */
  number("5.311981"); key(K_ENTER); number("120"); key(K_G); key(K_CHS);
  expect_date("DATE 5.311981 ENTER 120 g DATE", "92819811", "9.28.1981, weekday 1 = Monday");
  key(K_G); key(27);  /* D.MY (the label's dagger footnote) */
  number("31.051981"); key(K_ENTER); number("120"); key(K_G); key(K_CHS);
  expect_date("DATE (D.MY) 31.051981 ENTER 120 g DATE", "280919811", "28.09.1981, weekday 1");
  key(K_G); key(28);
  /* DATE: days between 6/3/83 and 10/15/84. */
  number("6.031983"); key(K_ENTER); number("10.151984"); key(K_G); key(K_EEX);
  expect("g DYS (actual)", 500, 0);
  key(K_XY);
  expect("x<>y (30/360)", 492, 0);
  key(K_G); key(27);
  number("3.061983"); key(K_ENTER); number("15.101984"); key(K_G); key(K_EEX);
  expect("g DYS (D.MY)", 500, 0);
  key(K_G); key(28);
  /* INT */
  clear_fin();
  number("60"); key(K_N); number("7"); key(K_I); number("450"); key(K_CHS); key(K_PV);
  key(K_F); key(K_I);
  expect("f INT (360)", 5.25, 0);
  key(K_PLUS);
  expect("+ PV + INT (360)", 455.25, 0);
  key(K_F); key(K_I); key(K_RDN); key(K_XY);
  expect("R-down x<>y INT (365)", 5.18, 0);
  key(K_F); key(K_I); key(K_RDN); key(K_PLUS);  /* (3A), (3B) and (3C) each follow step 2 */
  expect("R-down + PV + INT (365)", 455.18, 0);
  /* AMORT */
  clear_fin();
  number("30"); key(K_G); key(K_N); number("13.75"); key(K_G); key(K_I); number("50000"); key(K_PV);
  key(K_PMT);
  expect("PMT", -582.56, 0);
  number("0"); key(K_N);
  number("12"); key(K_F); key(K_N);
  expect("12 f AMORT (interest)", -6867.43, 0);
  key(K_XY);
  expect("x<>y (principal)", -123.29, 0);
  /* BOND */
  clear_fin();
  number("8.25"); key(K_I); number("6.75"); key(K_PMT);
  number("4.281982"); key(K_ENTER); number("6.041996"); key(K_F); key(K_YX);
  expect("f PRICE", 87.62, 0);
  clear_fin();
  number("88.5"); key(K_PV); number("6.75"); key(K_PMT);
  number("4.281982"); key(K_ENTER); number("6.041996"); key(K_F); key(K_1X);
  expect("f YTM", 8.13, 0);
  /* DEPR */
  clear_fin();
  number("10000"); key(K_PV); number("500"); key(K_FV); number("5"); key(K_N);
  number("1"); key(K_F); key(K_PT);
  expect("1 f SL", 1900, 0);
  key(K_XY);
  expect("x<>y RDV", 7600, 0);
  number("1"); key(K_F); key(K_DP);
  expect("1 f SOYD", 3166.67, 0);
  key(K_XY);
  expect("x<>y RDV", 6333.33, 0);
  number("125"); key(K_I); number("1"); key(K_F); key(K_PCT);
  expect("125 i 1 f DB", 2500, 0);
  key(K_XY);
  expect("x<>y RDV", 7000, 0);
  np_close(a);
  if (failures) { printf("FAIL: %d examples differ\n", failures); return 1; }
  puts("PASS: every HP-12C back label example gives its answer on the emulated HP-12C");
  return 0;
}
