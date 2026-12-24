/* SPDX-License-Identifier: GPL-2.0-or-later */
/* Second half: the HP-55's TIMER (switch 1 position 0, which
   drives CTC flag f2 high, ncd/55/55.ncd.tmpl). R/S (hw 042 -> ROM 11 word
   042 `rs`, ncd/55/55.asm) toggles it: 11/210 `rs1` starts with `clear
   status` and enters the delay chain del15..del1 (11/005..11/065) and the
   count at `star` (11/251); a second R/S stops it (`stop`, 11/140) into the key
   wait `wat1..wat4` (11/143..11/153). The count is that software loop's word
   count (35.7 words per hundredth at 196 kHz / 56 clocks); the f2 line only
   keeps the ROM in timer mode: `wat3` (11/203) clears s11 and leaves the
   mode when it does not read back 1.
   Non-interactive: switch and key events, np_tick. No window or input device.
   Usage: np-hp55-timer-test DIR (DIR holds 55/55.kml). */
#include "app.h"
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

static np_app *a;
static int failures;
static void tick(double s) { while (s > 0) { double f = s > 0.004 ? 0.004 : s; np_tick(a, f); s -= f; } }
static void tap(int k) { sim_key(a->sim, k, true); tick(0.12); sim_key(a->sim, k, false); tick(0.35); }
enum { K_RS = 84, K_CLX = 44, K_RCL = 34, K_POINT = 83 };
static const int digit_key[10] = {82, 72, 73, 74, 62, 63, 64, 52, 53, 54};
/* TIMER shows "H.MM.SS  CC": a period after the hours and another after the minutes, then a gap
   and the hundredths. The ROM lights both periods itself (B = 6 at those two scan positions); the
   display must carry both as cells of their own. Returns the time in hundredths of a second, or -1
   for anything else. */
static long reading(const char *t) {
  int h, m, s, c, n = 0;
  if (sscanf(t, " %d.%d.%d %d%n", &h, &m, &s, &c, &n) != 4 || t[n]) return -1;
  /* Exactly two periods, and the digits keep their columns. */
  int points = 0;
  for (const char *p = t; *p; p++) points += *p == '.';
  if (points != 2) return -1;
  size_t len = strlen(t);
  if (len < 5 || t[len - 4] != ' ' || t[len - 3] != ' ') return -1;
  return ((h * 60L + m) * 60 + s) * 100 + c;
}
static long hundredths(void) { return reading(np_display_text(a)); }
static long face(void) {
  for (int i = 0; i < 100; i++) { long h = hundredths(); if (h >= 0) return h; tick(0.004); }
  return -1;
}
static void check(bool ok, const char *what, long x, long y) {
  printf("%-4s %s (%ld, %ld)\n", ok ? "ok" : "FAIL", what, x, y); failures += !ok;
}

int main(int argc, char **argv) {
  if (argc != 2) return 2;
  char path[4096];
  snprintf(path, sizeof path, "%s/55/55.kml", argv[1]);
  a = np_open(path);
  if (!a) { fprintf(stderr, "cannot open %s\n", path); return 1; }
  tick(1.0);
  /* The handbook's example (pp. 63-64): 43.170992 keyed in RUN shows 43.17.09  92 in TIMER,
     and an invalid time shows 0.00.00  00. */
  tap(K_CLX);
  for (const char *k = "43.170992"; *k; k++) tap(*k == '.' ? K_POINT : digit_key[*k - '0']);
  sim_set_switch(a->sim, 1, 0);
  tick(1.0);
  const char *shown = np_display_text(a);
  while (*shown == ' ') shown++;
  check(!strcmp(shown, "43.17.09  92"), "43.170992 keyed in RUN shows 43.17.09  92 in TIMER", (long)strlen(shown), 0);
  check(face() == ((43L * 60 + 17) * 60 + 9) * 100 + 92, "and reads as that time", face(), 0);
  sim_set_switch(a->sim, 1, 2);
  tick(0.5);
  tap(K_CLX);
  for (const char *k = "99.99"; *k; k++) tap(*k == '.' ? K_POINT : digit_key[*k - '0']);
  sim_set_switch(a->sim, 1, 0);
  tick(1.0);
  shown = np_display_text(a);
  while (*shown == ' ') shown++;
  check(!strcmp(shown, "0.00.00  00"), "an invalid time shows 0.00.00  00", (long)strlen(shown), 0);
  sim_set_switch(a->sim, 1, 2);
  tick(0.5);
  tap(K_CLX);
  sim_set_switch(a->sim, 1, 0);          /* TIMER */
  tick(1.0);
  long h = face();
  check(h == 0, "TIMER shows 0.00.00  00 and waits", h, 0);
  long before = face();
  tick(2.0);
  check(face() == before, "it does not count until R/S", before, face());
  tap(K_RS);
  long h0 = face();
  tick(4.0);
  long h1 = face();
  check(h0 >= 0 && h1 - h0 >= 380 && h1 - h0 <= 420, "R/S starts it: +hundredths in 4 s", h1 - h0, h0);
  tap(K_RS);
  long s0 = face();
  tick(2.0);
  long s1 = face();
  check(s0 >= 0 && s0 == s1, "R/S stops it and the reading holds", s0, s1);
  tap(K_RS);
  tick(2.0);
  check(face() > s1, "R/S again resumes", s1, face());

  /* A long run: clear, start, store the reading in the ten registers by their digit keys while
     it runs (handbook pp. 64-66), stop, and read them back in RUN. */
  tap(K_RS);                              /* stop */
  sim_set_switch(a->sim, 1, 2);           /* RUN */
  tick(0.5);
  sim_set_switch(a->sim, 1, 0);
  tick(0.5);
  tap(K_CLX);
  check(face() == 0, "CLX clears the timer", face(), 0);
  tap(K_RS);
  long stored_at[10];
  long last = 0;
  for (int i = 0; i < 10; i++) {
    tick(1.5);
    tap(digit_key[i]);
    stored_at[i] = face();
    check(stored_at[i] > last, "the timer keeps counting after a digit key stores it", stored_at[i], last);
    last = stored_at[i];
  }
  /* RUN and PRGM with the timer running: it continues, and TIMER shows it ahead. */
  long mark = face();
  sim_set_switch(a->sim, 1, 2);
  tick(2.0);
  sim_set_switch(a->sim, 1, 1);
  tick(2.0);
  sim_set_switch(a->sim, 1, 0);
  tick(0.5);
  long after = face();
  check(after - mark >= 380 && after - mark <= 520, "the timer ran on through RUN and PRGM", after - mark, mark);
  tap(K_RS);                              /* stop */
  long stopped = face();
  tick(1.0);
  check(face() == stopped, "and stops with R/S", stopped, face());
  sim_set_switch(a->sim, 1, 2);
  tick(0.5);
  for (int i = 0; i < 10; i++) {
    tap(K_RCL);
    tap(digit_key[i]);
    tick(0.3);
    /* RUN shows HH.MMSShh in FIX 6 */
    int hh, mm, ss, cc;
    const char *t = np_display_text(a);
    double v = atof(t);
    hh = (int)v; mm = (int)((v - hh) * 100 + 1e-6); ss = (int)(((v - hh) * 100 - mm) * 100 + 1e-4);
    cc = (int)llround((((v - hh) * 100 - mm) * 100 - ss) * 100);
    long got = ((hh * 60L + mm) * 60 + ss) * 100 + cc;
    /* The reading was taken after the key's 0.47 s tap, the register at its press. */
    check(got <= stored_at[i] && stored_at[i] - got <= 80, "RCL n in RUN gives the time stored by digit key n", got, stored_at[i]);
  }
  printf("%s\n", failures ? "FAILURES" : "All checks passed");
  np_close(a);
  return failures != 0;
}
