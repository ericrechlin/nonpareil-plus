/* SPDX-License-Identifier: GPL-2.0-or-later */
/* Overlapping keys on the Classic keyboard (HP-35 and HP-65), checked against
   what the ROM does, which did not change with the matrix model
   (classic_matrix_address, src/proc_classic.c).

   The Classic ROM has no rollover: after it reads a key it waits for the
   keyboard to be completely up (35/65 key-wait loops), so a second key that
   goes down while the first is still held is not typed, and a chain of
   overlapping keys types only the first. Two keys landing in the same few
   milliseconds are one read: the matrix answers the leftmost column's key.
   Checks, on both models:
     - taps: 12 ENTER 3 x = 36 (the reference);
     - the same with an overlapped extra key in the middle: 1, then 2 with 8
       going down while 2 is held, ENTER 3 x: still 36 (the 8 is dropped);
     - a chain of overlapping keys types only its first digit;
     - 1 then 2 overlapped types 1; 2 then 1 overlapped types 2;
     - 2 and 1 landing 1 ms apart read as one key, the leftmost column's: 1.
   Non-interactive: simulator key events and np_tick only.
   Usage: np-classic-rollover-test DIR (DIR holds 35/35.kml and 65/65.kml). */
#include "app.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

static np_app *a;
static int failures;
static void tick(double s) { while (s > 0) { double f = s > 0.001 ? 0.001 : s; np_tick(a, f); s -= f; } }
static const char *shown(void) {
  static char b[64]; size_t n = 0;
  for (const char *t = np_display_text(a); *t && n + 1 < sizeof b; t++) if (*t != ' ') b[n++] = *t;
  b[n] = 0; return b;
}
enum { K_ENTER = 41, K_TIMES = 71, K_1 = 72, K_2 = 73, K_3 = 74, K_8 = 53, K_CLX = 44 };
static void down(int k) { sim_key(a->sim, k, true); }
static void up(int k) { sim_key(a->sim, k, false); }
static void tap(int k) { down(k); tick(0.12); up(k); tick(0.35); }
static void clear(void) { tap(K_CLX); tick(0.2); }
/* KEY1 down, KEY2 down GAP seconds later, KEY1 up HOLD seconds after its press,
   KEY2 up HOLD after its own; then settle. */
static void overlap(int k1, int k2, double gap, double hold) {
  down(k1); tick(gap); down(k2); tick(hold - gap); up(k1); tick(gap); up(k2); tick(0.5);
}
static void expect(const char *model, const char *what, const char *want, bool prefix) {
  bool ok = prefix ? !strncmp(shown(), want, strlen(want)) : !strcmp(shown(), want);
  printf("%-4s %s %s -> %s (want %s)\n", ok ? "ok" : "FAIL", model, what, shown(), want);
  failures += !ok;
}

static void run(const char *dir, const char *model) {
  char path[4096];
  snprintf(path, sizeof path, "%s/%s/%s.kml", dir, model, model);
  a = np_open(path);
  if (!a) { printf("FAIL cannot open %s\n", path); failures++; return; }
  tick(1.5);
  tap(K_1); tap(K_2); tap(K_ENTER); tap(K_3); tap(K_TIMES);
  const char *ref36 = !strcmp(model, "65") ? "36.00" : "36.";
  expect(model, "taps 12 ENTER 3 x", ref36, false);

  clear();
  tap(K_1); overlap(K_2, K_8, 0.05, 0.15); tap(K_ENTER); tap(K_3); tap(K_TIMES);
  expect(model, "1, 2 overlapped by 8, ENTER 3 x", ref36, false);

  clear();
  down(K_1); tick(0.1); down(K_2); tick(0.1); up(K_1); tick(0.1); down(K_3); tick(0.1);
  up(K_2); tick(0.1); up(K_3); tick(0.6);
  expect(model, "chain 1,2,3 overlapping", "1.", false);

  clear(); overlap(K_1, K_2, 0.05, 0.15); expect(model, "1 then 2 overlapped", "1.", false);
  clear(); overlap(K_2, K_1, 0.05, 0.15); expect(model, "2 then 1 overlapped", "2.", false);
  clear(); overlap(K_2, K_1, 0.001, 0.15);
  expect(model, "2 and 1 within 1 ms (leftmost column answers)", "1.", false);
  np_close(a);
}

int main(int argc, char **argv) {
  if (argc != 2) return 2;
  run(argv[1], "35");
  run(argv[1], "65");
  printf("%s\n", failures ? "FAILURES" : "All checks passed");
  return failures != 0;
}
