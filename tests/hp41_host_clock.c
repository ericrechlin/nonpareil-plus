/* SPDX-License-Identifier: GPL-2.0-or-later
 * An HP-41's clock from the computer. A 41CX at a cold start,
 * and a 41CV when a Time module is plugged in, read the computer's local time
 * and date through the ROM's own TIME and DATE (as shown from the keyboard) within a second; the
 * user's DMY and CLK12/CLK24 settings and a date the user set survive a
 * module change and power off and on; a restored state (an activation)
 * takes the computer's time again, in the user's settings; with
 * the setting off the clock keeps the ROM's own start, restored too.
 *
 *   np-hp41-host-clock-test <41cx.kml> <41cv.kml> <TIME.MOD> <PRINTER.MOD>
 *
 * With GNU ld the test supplies a repeatable local date and advances the
 * host clock by each frame passed to np_tick. The ROM still receives the
 * time only through the application's normal activation path.
 */
#include "app.h"
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/time.h>
#include <time.h>
#include <unistd.h>

static np_app *a;
static int failures;
static void check(int ok, const char *what, const char *detail) {
  printf("%s %s%s%s\n", ok ? "PASS" : "FAIL", what, detail && *detail ? ": " : "", detail ? detail : "");
  if (!ok) failures++;
}
#ifdef NP_TEST_HOST_CLOCK
/* 2024-02-29 13:05:12 UTC. A non-UTC timezone also checks local conversion. */
static int64_t host_us = INT64_C(1709211912000000);
int __wrap_gettimeofday(struct timeval *tv, void *zone) {
  (void)zone;
  tv->tv_sec = host_us / 1000000;
  tv->tv_usec = host_us % 1000000;
  return 0;
}
#endif
static double wall(void) {
  struct timeval tv;
  gettimeofday(&tv, NULL);
  return tv.tv_sec + tv.tv_usec / 1e6;
}
/* Supply the same elapsed time to both clocks, including at Maximum. */
static void run(double seconds) {
#ifdef NP_TEST_HOST_CLOCK
  for (int frames = (int)lround(seconds * 100); frames > 0; --frames) {
    host_us += 10000;
    np_tick(a, 0.01);
  }
#else
  double end = wall() + seconds, last = wall();
  while (wall() < end) {
    usleep(10000);
    double now = wall();
    np_tick(a, now - last);
    last = now;
  }
#endif
}
static void key(int k) { sim_key(a->sim, k, true); run(0.08); sim_key(a->sim, k, false); run(0.12); }
static void text(const char *s) {
  for (; *s; s++) { np_key(a, *s, true); run(0.08); np_key(a, *s, false); run(0.12); }
}
enum { ON = 1, ALPHA = 4, SHIFT = 31, XEQ = 32, BACK = 44 };
/* In ALPHA mode a digit is the shifted key. */
static const int digit_key[10] = {82, 72, 73, 74, 62, 63, 64, 52, 53, 54};
static void xeq(const char *name) {
  key(XEQ); key(ALPHA);
  for (const char *c = name; *c; c++) {
    if (*c >= '0' && *c <= '9') { key(SHIFT); key(digit_key[*c - '0']); }
    else { char one[2] = {*c, 0}; text(one); }
  }
  key(ALPHA); run(0.6);
}
static void digits(const char *s) { text(s); run(0.2); }
static const char *display(void) {
  static char out[64];
  const char *d = np_display_text(a);
  size_t n = 0;
  for (; d && *d && n + 1 < sizeof out; d++)
    if (*d != ' ') out[n++] = *d;
  out[n] = 0;
  return out;
}
static void power_on(void) { run(1); key(BACK); run(0.5); }   /* clear MEMORY LOST */

/* From the keyboard, TIME and DATE show the ROM's own formatting, which follows the Time
   module's settings: TIME "9:45:12PM" (CLK12) or "21:45:12" (CLK24); DATE "12/10/2026:TH"
   (MDY) or "10.12.2026THU" (DMY). */
static int read_time(const char *shown, double *seconds, int *twelve) {
  int h, m, sec, used = 0;
  if (sscanf(shown, "%d:%d:%d%n", &h, &m, &sec, &used) != 3) return 0;
  if (h < 0 || h > 23 || m < 0 || m > 59 || sec < 0 || sec > 59) return 0;
  const char *rest = shown + used;
  double frac = 0;
  if (*rest == '.') { frac = atof(rest); while (*rest == '.' || (*rest >= '0' && *rest <= '9')) rest++; }
  *twelve = !strncmp(rest, "AM", 2) || !strncmp(rest, "PM", 2);
  if (*twelve) h = h % 12 + (rest[0] == 'P' ? 12 : 0);
  *seconds = h * 3600 + m * 60 + sec + frac;
  return 1;
}
static void expect_host_clock(const char *label, int dmy, int twelve) {
  char what[160], detail[200];
  xeq("TIME");
  double shown_at = wall();
  char shown[64];
  snprintf(shown, sizeof shown, "%s", display());
  time_t t = (time_t)shown_at;
  struct tm tm = *localtime(&t);
  double host = tm.tm_hour * 3600 + tm.tm_min * 60 + tm.tm_sec + (shown_at - floor(shown_at));
  double seconds = -1e9;
  int shown_twelve = -1;
  int parsed = read_time(shown, &seconds, &shown_twelve);
  double diff = fabs(seconds - host);
  if (diff > 43200) diff = fabs(86400 - diff);
  /* The display shows whole seconds: up to a second behind, plus the keys after TIME ran. */
  snprintf(what, sizeof what, "%s: TIME matches the computer within a second", label);
  snprintf(detail, sizeof detail, "TIME %s, computer %02d:%02d:%05.2f, %.2f s apart", shown, tm.tm_hour, tm.tm_min,
           tm.tm_sec + (shown_at - floor(shown_at)), diff);
  check(parsed && diff <= 1.0 + 0.7, what, detail);
  snprintf(what, sizeof what, "%s: TIME shows the %s-hour clock", label, twelve ? "12" : "24");
  check(parsed && shown_twelve == twelve, what, shown);
  xeq("DATE");
  snprintf(shown, sizeof shown, "%s", display());
  t = (time_t)wall();
  tm = *localtime(&t);
  char want[32];
  if (dmy) snprintf(want, sizeof want, "%02d.%02d.%04d", tm.tm_mday, tm.tm_mon + 1, tm.tm_year + 1900);
  else snprintf(want, sizeof want, "%02d/%02d/%04d", tm.tm_mon + 1, tm.tm_mday, tm.tm_year + 1900);
  snprintf(what, sizeof what, "%s: DATE is the computer's date (%s)", label, dmy ? "DMY" : "MDY");
  snprintf(detail, sizeof detail, "DATE %s, want %s...", shown, want);
  check(!strncmp(shown, want, strlen(want)), what, detail);
}
/* CLOCK's display ticks, its seconds moving with the computer's, at 1x, 4x
   and Maximum. The ROM sleeps between ticks, woken by the clock chip's interval timer. */
/* The time CLOCK shows, waiting up to 0.5 s for one: on a busy machine a sample can land while the
   ROM is rewriting the display. */
static int clock_time(char *shown, size_t size, double *seconds, int *twelve) {
  for (int i = 0; i <= 10; i++, run(0.05)) {
    snprintf(shown, size, "%s", display());
    if (read_time(shown, seconds, twelve)) return 1;
  }
  return 0;
}
static void clock_ticks(const char *label) {
  static const double ratios[] = {1, 4, 0};
  static const char *const names[] = {"1x", "4x", "Maximum"};
  xeq("CLOCK");
  run(1.2);
  for (int i = 0; i < 3; i++) {
    np_set_speed(a, ratios[i]);
    run(0.3);
    char first[64], second[64], what[160], detail[200];
    double s0 = -1, s1 = -1;
    int t0 = -1, t1 = -1;
    int parsed = clock_time(first, sizeof first, &s0, &t0);
    double begun = wall();
    run(2.2);
    parsed = clock_time(second, sizeof second, &s1, &t1) && parsed;
    double waited = wall() - begun, moved = s1 - s0;
    if (moved < 0) moved += 86400;
    snprintf(what, sizeof what, "%s: CLOCK ticks at %s", label, names[i]);
    snprintf(detail, sizeof detail, "%s, then %s %.1f s later", first, second, waited);
    check(parsed && moved >= waited - 1.5 && moved <= waited + 1.5, what, detail);   /* whole seconds shown */
  }
  np_set_speed(a, 1);
  key(BACK); run(0.5);   /* leave CLOCK */
}

#ifdef NP_TEST_HOST_CLOCK
static void fast_clock_start(void) {
  /* With a 20 ms host frame, a bulk advance can repeatedly skip one
     parity of centiseconds. The ROM must leave its start-up polling
     loop at both phases, then show the next whole second. */
  for (int phase = 0; phase < 2; phase++) {
    key(XEQ);
    key(ALPHA);
    text("CLOCK");
    host_us = host_us / 1000000 * 1000000 + 410000 + 10000 * phase;
    if (!np_hp41_clock_from_host(a)) {
      check(0, "set clock start phase", NULL);
      return;
    }
    np_set_speed(a, 8);
    sim_key(a->sim, ALPHA, true);
    run(0.08);
    sim_key(a->sim, ALPHA, false);
    double first = -1, current;
    int twelve;
    bool ticked = false;
    for (int i = 0; i < 65 && !ticked; i++) {
      host_us += 20000;
      np_tick(a, 0.02);
      if (!read_time(display(), &current, &twelve)) continue;
      if (first < 0) first = current;
      ticked = current != first;
    }
    check(ticked, phase ? "CLOCK starts at 8x, even phase" : "CLOCK starts at 8x, odd phase",
          display());
    np_set_speed(a, 1);
    key(BACK);
  }
}
#endif
static int date_is(const char *want) {
  xeq("DATE");
  return !strncmp(display(), want, strlen(want));
}

static np_app *open_calculator(const char *kml) {
  np_app *app = np_open_for_keyboard(kml);
  if (!app || !np_set_speed(app, 1)) { fprintf(stderr, "cannot open %s\n", kml); exit(3); }
  return app;
}

int main(int argc, char **argv) {
  if (argc != 5) {
    fprintf(stderr, "usage: %s <41cx.kml> <41cv.kml> <TIME.MOD> <PRINTER.MOD>\n", argv[0]);
    return 2;
  }
  setvbuf(stdout, NULL, _IOLBF, 0);
  check(np_hp41_host_clock(), "the setting is on by default", NULL);
  char detail[320];   /* a module load's reason (why) fits */

  char why[300];
  int plugged;
  /* 41CX, cold start: the clock is the computer's, in the ROM's default 12-hour MDY form. */
  {
    a = open_calculator(argv[1]);
    power_on();
    expect_host_clock("41CX cold start", 0, 1);
#ifdef NP_TEST_HOST_CLOCK
    fast_clock_start();
#endif

    /* The user's own settings: DMY and the 24-hour clock show the computer's time in that form.
       Then a date of their own (SETDATE takes DD.MMYYYY after DMY; the ROM shows a 1900s year
       in two digits, with the day of the week): the clock is not set again
       when a module goes in or at power off and on. */
    xeq("DMY");
    xeq("CLK24");
    expect_host_clock("41CX after DMY and CLK24", 1, 0);
    digits("24.121999");
    xeq("SETDATE");
    check(date_is("24.12.99FRI"), "41CX: the user's SETDATE takes", display());
    plugged = np_module_load_checked(a, argv[4], why, sizeof why);
    snprintf(detail, sizeof detail, "%s", plugged ? "" : why);
    check(plugged, "41CX: a printer module plugs in", detail);
    power_on();
    check(date_is("24.12.99FRI"), "41CX: a module change keeps the user's date", display());
    key(ON); run(1.5); key(ON); run(1);
    check(date_is("24.12.99FRI"), "41CX: power off and on keeps the user's date", display());
    char state[] = "/tmp/np-hp41-host-clock-XXXXXX";
    int fd = mkstemp(state);
    if (fd < 0) return 5;
    close(fd);
    check(np_state_save(a, state), "41CX: the state saves", NULL);
    np_close(a);
    a = open_calculator(argv[1]);
    check(np_state_restore(a, state), "41CX: the state restores", NULL);
    remove(state);
    run(1);
    /* A restored state is an activation; its clock, the user's 1999 date far
       behind, takes the computer's time and date again, in the user's DMY and CLK24. */
    expect_host_clock("41CX: a restored state", 1, 0);
    np_close(a);
  }
  {
    /* 41CV with the Time module plugged in: its clock starts from the computer's. */
    a = open_calculator(argv[2]);
    power_on();
    plugged = np_module_load_checked(a, argv[3], why, sizeof why);
    snprintf(detail, sizeof detail, "%s", plugged ? "" : why);
    check(plugged, "41CV: the Time module plugs in", detail);
    power_on();
    expect_host_clock("41CV with the Time module plugged in", 0, 1);
    /* The clock keeps real time at any speed (it ran 4x as fast at 4x, and
       all but stopped at Maximum while the calculator idled). */
    check(np_set_speed(a, 4), "41CV: 4x", NULL);
    run(2);
    check(np_set_speed(a, 0), "41CV: Maximum", NULL);
    run(2);
    check(np_set_speed(a, 1), "41CV: 1x again", NULL);
    expect_host_clock("41CV after 4x and Maximum", 0, 1);
    clock_ticks("41CV");
    /* A key let go before its shortest hold gets the cycles left at once; the
       clock went ahead by them (9 s after 80 keys). */
    static const double speeds[] = {1, 0.25, 4}, gaps[] = {0.02, 0.06, 0.16};
    for (int speed = 0; speed < 3; speed++)
      for (int gap = 0; gap < 3; gap++) {
        char label[80];
        np_set_speed(a, speeds[speed]);
        for (int i = 0; i < 80; i++) {
          np_key(a, '1' + i % 2, true); run(0.04);
          np_key(a, '1' + i % 2, false); run(gaps[gap]);
        }
        np_set_speed(a, 1);
        run(1); key(BACK); run(0.5);
        snprintf(label, sizeof label, "41CV after 80 quick keys, speed %g, %g s between", speeds[speed], gaps[gap]);
        expect_host_clock(label, 0, 1);
      }
    np_close(a);

    /* The setting off: a cold start keeps the ROM's own clock (01/01/1900), not the computer's,
       and so does a restored state. */
    np_hp41_set_host_clock(false);
    a = open_calculator(argv[1]);
    power_on();
    xeq("DATE");
    snprintf(detail, sizeof detail, "DATE %s", display());
    check(!strncmp(display(), "01/01/", 6), "setting off: the cold start keeps the ROM's clock", detail);
    char off_state[] = "/tmp/np-hp41-host-clock-XXXXXX";
    int off_fd = mkstemp(off_state);
    if (off_fd < 0) return 5;
    close(off_fd);
    check(np_state_save(a, off_state) && np_state_restore(a, off_state), "setting off: the state saves and restores", NULL);
    remove(off_state);
    run(1);
    xeq("DATE");
    snprintf(detail, sizeof detail, "DATE %s", display());
    check(!strncmp(display(), "01/01/", 6), "setting off: a restored state keeps its own clock", detail);
    np_close(a);
    np_hp41_set_host_clock(true);
  }

  printf("%s HP-41 clock from the computer: %d failures\n", failures ? "FAIL" : "PASS", failures);
  return failures ? 1 : 0;
}
