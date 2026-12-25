/* SPDX-License-Identifier: GPL-2.0-or-later */
/* Paste types every key: all digits, each of them twice, the point, the sign and the exponent, started at many moments of
   the calculator's own loop. What stands on the display then is what the same keys give when they are pressed slowly. A
   display that differs from the pasted number is reported. Usage: the KML files of any models but the HP-10 and the HP-75C;
   --pace first: no test, a table of the digits lost at other paces. */
#include "win32_paste.h"
#include <stdlib.h>

static const char *const texts[] = {"1234567890", "9876543210", "1122334455", "6677889900", "3.05", "-0.5", "1.5E1", "-2.2E-22", "4.4E90",
                                    "3E33", "8.7E78", "6.5E-56", "-1.234567E11", "12345678", "11223344", "55667788", "99001.1", "1.234567891E12",
                                    "-9.876543219E-45", "123456.7891E5", "1111111111E9", "0.0123456789", "-0.00123456789", "0.5000000005",
                                    "1.2345678", "1234567.8", "0.1234567"};
enum { TEXTS = sizeof texts / sizeof *texts, HOLD = 100 };

static unsigned digits(const char *text) {   /* without the zero before the point, which the HP-01 does not count */
  unsigned n = 0;
  for (; *text; text++) n += *text >= '0' && *text <= '9' && (n || strncmp(text, "0.", 2));
  return n;
}
static void run(np_app *a, unsigned frames) {
  while (frames--) np_tick(a, 0.02);
}
static void clear(np_app *a) {
  if (!strcmp(a->kml->model, "01")) {
    sim_key(a->sim, 57, true);
    run(a, 7);
    sim_key(a->sim, 57, false);
    run(a, 25);
    return;
  }
  for (int i = 0; i < 2; i++) {
    np_key(a, i ? '\b' : '\r', true);   /* ENTER, then CLx takes the whole number everywhere */
    run(a, 7);
    np_key(a, i ? '\b' : '\r', false);
    run(a, 25);
  }
}
/* False: this calculator cannot take the text. */
static bool paste(np_app *a, const char *text, uint64_t hold, uint64_t gap, bool compare, char *shown, size_t size, char *reason) {
  static np_win_paste p;
  char error[192];
  if (!np_wp_begin(&p, a, text, 0, 0, error, sizeof error)) return false;
  if (hold) p.hold_cycles = hold;
  if (gap) p.gap_cycles = gap;
  if (!compare) memset(p.plan.ends, 0, sizeof p.plan.ends);
  int result = NP_WP_ACTIVE;
  for (unsigned ms = 0; result == NP_WP_ACTIVE && ms < 60000; ms += 4) {
    np_tick(a, 0.004);
    result = np_wp_tick(&p, a, 0, ms);
  }
  snprintf(reason, 192, "%s", result == NP_WP_ACTIVE ? "does not end" : p.reason);
  run(a, 25);
  snprintf(shown, size, "%s", np_display_text(a));
  return true;
}
static np_app *opened(const char *path) {
  np_app *a = np_open(path);
  if (!a) {
    fprintf(stderr, "FAIL %s: %s\n", path, np_open_error());
    exit(1);
  }
  run(a, 80);
  if (calcdef_get_platform(sim_get_calcdef(a->sim)) == PLATFORM_VOYAGER && !np_display_text(a)[strspn(np_display_text(a), " ")]) {
    sim_key(a->sim, 41, true); /* ON */
    run(a, 7);
    sim_key(a->sim, 41, false);
    run(a, 25);
  }
  clear(a);
  if (!strcmp(a->kml->model, "16c"))
    for (int i = 0; i < 3; i++) { /* f FLOAT 4 */
      static const int keys[] = {42, 45, 72};
      if (i < 2) sim_key(a->sim, keys[i], true);
      else np_key(a, '4', true);
      run(a, 7);
      if (i < 2) sim_key(a->sim, keys[i], false);
      else np_key(a, '4', false);
      run(a, 25);
    }
  return a;
}

int main(int argc, char **argv) {
  int failures = 0;
  const bool pace = argc > 2 && !strcmp(argv[1], "--pace");
  setvbuf(stdout, NULL, _IONBF, 0);
  for (int n = pace ? 2 : 1; n < argc; n++) {
    np_app *a = opened(argv[n]);
    char want[TEXTS][80] = {{0}}, shown[80], reason[192];
    int usable = 0;
    for (int t = 0; t < TEXTS; t++) {
      if (paste(a, texts[t], 2000, 2000, false, want[t], sizeof want[t], reason)) usable++;
      else want[t][0] = 0;
      clear(a);
    }
    if (pace) {
      /* The firmware works on a key while it is still held: with the short hold the gap has to do it alone. */
      static const unsigned gaps[] = {50, 75, 100, 125, 150, 200, 250, 300, 400, 500, 700};
      printf("%-5s hold %d, gap:", a->kml->model, HOLD);
      for (unsigned i = 0; i < sizeof gaps / sizeof *gaps; i++) {
        int bad = 0, all = 0;
        for (int t = 0; t < TEXTS; t++)
          for (int phase = 0; want[t][0] && phase < 12; phase++) {
            np_tick(a, 0.0013 * (phase * 7 + t));
            paste(a, texts[t], HOLD, gaps[i], false, shown, sizeof shown, reason);
            all++;
            bad += strcmp(shown, want[t]) != 0;
            clear(a);
          }
        printf(" %u=%d/%d", gaps[i], bad, all);
      }
      printf("\n");
      np_close(a);
      continue;
    }
    int bad = usable < 5;
    if (bad) fprintf(stderr, "FAIL HP-%s takes only %d of the numbers\n", a->kml->model, usable);
    for (int t = 0; t < TEXTS; t++)
      for (int phase = 0; want[t][0] && phase < 8; phase++) {
        np_tick(a, 0.0013 * (phase * 7 + t));
        paste(a, texts[t], 0, 0, true, shown, sizeof shown, reason);
        /* The HP-01 takes seven digits of eight, and Paste says so. */
        const bool taken = strcmp(a->kml->model, "01") || digits(texts[t]) < 8;
        if (strcmp(shown, want[t]) || (*reason != 0) == taken) {
          bad++;
          fprintf(stderr, "FAIL HP-%s Paste %s: [%s], slowly [%s] %s\n", a->kml->model, texts[t], shown, want[t], reason);
        }
        clear(a);
      }
    /* A key that is lost: the number typed is not the one that was meant. */
    static np_win_paste p;
    char error[192];
    int result = NP_WP_ACTIVE;
    if (np_wp_begin(&p, a, "123", 0, 0, error, sizeof error)) {
      strcpy(p.plan.typed, "1223");
      for (unsigned ms = 0; result == NP_WP_ACTIVE && ms < 60000; ms += 20) {
        np_tick(a, 0.02);
        result = np_wp_tick(&p, a, 0, ms);
      }
    }
    if (result != NP_WP_CANCELLED || !strstr(p.reason, "1223")) {
      bad++;
      fprintf(stderr, "FAIL HP-%s a lost key is not reported: %d %s\n", a->kml->model, result, p.reason);
    }
    printf("%s HP-%s: %d numbers\n", bad ? "FAIL" : "PASS", a->kml->model, usable);
    failures += bad;
    np_close(a);
  }
  return failures ? 1 : 0;
}
