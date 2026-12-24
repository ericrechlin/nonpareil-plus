/* SPDX-License-Identifier: GPL-2.0-or-later */
/* The HP-45's hidden stopwatch, on both firmwares.

   The chord CHS+7+8 (or 5+4, or 1+2) is not an OR of three key addresses.
   The Classic keyboard is a bare switch matrix: the three closed contacts
   make a sneak path, and the scan returns address 0o074 (ROM 3 `clok`,
   ncd/45/45.asm), which no key owns. src/proc_classic.c models that
   (classic_matrix_address). The ROM then needs status bit 9 set (7/076:
   `if s9 # 1 then go to ent1`): RCL sets it (3/146) and ENTER's clear status
   (3/247) clears it. So the full user sequence is RCL, the chord, release,
   CHS to start, CHS to stop; a chord from idle is just ENTER.

   Everything here is non-interactive: keys go down as simulator events, a
   few emulated milliseconds apart, and time is np_tick. No window, mouse,
   keyboard or focus is touched.
   Usage: np-hp45-stopwatch-test DIR (DIR holds 45/45.kml and 45-early.ncd). */
#include "app.h"
#include "firmware.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

static np_app *a;
static chip_t *cpu;
static int pc_reg, rom_reg;
static int failures;
static int hits[8 * 256];

static void tick(double seconds) {
  while (seconds > 0) { double f = seconds > 0.004 ? 0.004 : seconds; np_tick(a, f); seconds -= f; }
}
static void down(int key) { sim_key(a->sim, key, true); }
static void up(int key) { sim_key(a->sim, key, false); }
static void tap(int key) { down(key); tick(0.12); up(key); tick(0.35); }

/* The 45's KML keycodes. */
enum { K_RCL = 34, K_ENTER = 41, K_CHS = 42, K_CLX = 44, K_7 = 52, K_8 = 53,
       K_4 = 62, K_5 = 63, K_1 = 72, K_2 = 73, K_TIMES = 71 };
static const int digit[10] = { 82, 72, 73, 74, 62, 63, 64, 52, 53, 54 };

static void hook(sim_t *sim, void *ref) {
  (void) sim; (void) ref;
  uint64_t r = 0, p = 0;
  sim_read_register(a->sim, cpu, rom_reg, 0, &r);
  sim_read_register(a->sim, cpu, pc_reg, 0, &p);
  hits[(r & 7) * 256 + (p & 255)]++;
}
static void clear_hits(void) { memset(hits, 0, sizeof hits); }
#define HIT(rom, word) hits[(rom) * 256 + (word)]

static const char *text(void) { return np_display_text(a); }
static const char *shown(void) {
  static char buf[64];
  size_t n = 0;
  for (const char *t = text(); *t && n + 1 < sizeof buf; t++)
    if (*t != ' ') buf[n++] = *t;
  buf[n] = 0;
  return buf;
}
/* The clock reads " 00.0  SS    CC": seconds at columns 7-8, hundredths at 13-14.
   Returns hundredths of a second shown, or -1 when the display is not a clock. */
static int hundredths(void) {
  const char *t = text();
  if (strlen(t) < 15 || t[7] < '0' || t[7] > '9' || t[8] < '0' || t[8] > '9' ||
      t[13] < '0' || t[13] > '9' || t[14] < '0' || t[14] > '9')
    return -1;
  return ((t[7] - '0') * 10 + (t[8] - '0')) * 100 + (t[13] - '0') * 10 + (t[14] - '0');
}

/* The stopped clock flashes (display toggle, 7/252); sample until a face shows. */
static int face(void) {
  for (int i = 0; i < 100; i++) {
    int h = hundredths();
    if (h >= 0) return h;
    tick(0.004);
  }
  return -1;
}

static void check(bool ok, const char *fmt, ...) __attribute__((format(printf, 2, 3)));
#include <stdarg.h>
static void check(bool ok, const char *fmt, ...) {
  va_list ap; va_start(ap, fmt);
  printf("%-4s ", ok ? "ok" : "FAIL");
  vprintf(fmt, ap); va_end(ap); printf("\n");
  failures += !ok;
}

/* Presses CHS, then the pair, each a few ms after the last, and holds them. */
static void chord(int b, int c) {
  down(K_CHS); tick(0.003); down(b); tick(0.003); down(c);
}
static void release_chord(int b, int c) { up(c); up(b); up(K_CHS); tick(0.5); }

static void check_firmware(const char *name) {
  printf("-- firmware %s --\n", name);
  cpu = sim_get_next_chip(a->sim, NULL);
  pc_reg = sim_find_register(a->sim, cpu, (char *)"pc");
  rom_reg = sim_find_register(a->sim, cpu, (char *)"rom");
  tick(1.5);

  tap(digit[1]); tap(digit[2]); tap(K_ENTER); tap(digit[3]); tap(K_TIMES);
  check(!strcmp(shown(), "36.00"), "single keys: 12 ENTER 3 x shows %s (36.00)", shown());

  /* Two of the chord's keys without CHS are only the left key (the matrix
     answers one column), never the stopwatch entry. */
  sim_set_instruction_hook(a->sim, hook, NULL);
  clear_hits();
  tap(K_CLX);
  down(K_7); tick(0.003); down(K_8); tick(0.3);
  up(K_8); up(K_7); tick(0.4);
  sim_set_instruction_hook(a->sim, NULL, NULL);
  check(!HIT(3, 074) && !strcmp(shown(), "7."), "7+8 without CHS types 7 only (shows %s)", shown());

  /* A chord from idle: reaches clok, but s9 = 0, so it is ENTER (7/076). */
  tap(K_CLX);
  sim_set_instruction_hook(a->sim, hook, NULL);
  clear_hits();
  chord(K_7, K_8); tick(0.3); release_chord(K_7, K_8);
  sim_set_instruction_hook(a->sim, NULL, NULL);
  check(HIT(3, 074) && HIT(7, 076) && !HIT(7, 0100) && hundredths() < 0,
        "plain CHS+7+8 reaches 3/074 clok and acts as ENTER, no clock (shows %s)", shown());

  /* The documented chords after RCL (s9 = 1) bring up the clock. */
  struct { int b, c; const char *name; } pair[] = {
    { K_7, K_8, "CHS+7+8" }, { K_4, K_5, "CHS+5+4" }, { K_1, K_2, "CHS+1+2" } };
  for (int i = 0; i < 3; i++) {
    tap(K_CLX);
    tap(K_RCL);
    sim_set_instruction_hook(a->sim, hook, NULL);
    clear_hits();
    chord(pair[i].b, pair[i].c); tick(0.3);
    char during[32]; snprintf(during, sizeof during, "%s", text());
    release_chord(pair[i].b, pair[i].c);
    sim_set_instruction_hook(a->sim, NULL, NULL);
    check(HIT(3, 074) && HIT(7, 0100), "RCL, %s: reaches 3/074 clok and the clock init at 7/100", pair[i].name);
    check(!strcmp(shown(), "00.000000"), "  clock face shown, stopped (%s; was '%s' under the keys)", shown(), during);

    /* CHS starts it; four emulated seconds on, it has counted about 400. */
    tap(K_CHS);
    int h0 = face();
    tick(4.0);
    int h1 = face();
    check(h0 >= 0 && h1 - h0 >= 380 && h1 - h0 <= 420,
          "  CHS starts the count: %d.%02d s -> %d.%02d s after 4 s (+%d hundredths)",
          h0 / 100, h0 % 100, h1 / 100, h1 % 100, h1 - h0);
    /* CHS stops it; the reading holds. */
    tap(K_CHS);
    int s0 = face();
    tick(2.0);
    int s1 = face();
    check(s0 >= 0 && s0 == s1, "  CHS stops it and the reading holds (%d, then %d)", s0, s1);
    /* '.' leaves the clock (7/043 dcpt -> retn); keys type again. */
    tap(83); tick(0.5);
    tap(K_CLX); tap(digit[7]);
    check(!strcmp(shown(), "7."), "  after leaving the clock, 7 types again (shows %s)", shown());
  }
}

int main(int argc, char **argv) {
  if (argc != 2) return 2;
  char path[4096];
  snprintf(path, sizeof path, "%s/45/45.kml", argv[1]);
  a = np_open(path);
  if (!a) { fprintf(stderr, "cannot open %s\n", path); return 1; }

  check_firmware("45");
  if (np_firmware_count(a) < 1 || !np_firmware_select(a, "45-early"))
    check(false, "45-early is not offered in %s/45", argv[1]);
  else
    check_firmware("45-early");

  printf("%s\n", failures ? "FAILURES" : "All checks passed");
  np_close(a);
  return failures != 0;
}
