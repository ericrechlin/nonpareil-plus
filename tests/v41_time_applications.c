/* SPDX-License-Identifier: GPL-3.0-only */
/* V41 parity: published HP 82182A Time Module applications on the real
   41C/CV (+TIME.MOD) and 41CX ROMs, headless. See
   doc/native/v41-time-applications.md for the page-cited oracles.
   usage: np-v41-time-applications-test <kml> <case> <module.mod|builtin> */
#include "app.h"
#include "arch.h"
#include "proc_int.h"
#include "digit_ops.h"
#include "proc_nut.h"
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
static np_app *a;
static const uint64_t STARS = 0x2a2a2aULL;       /* ALPHA "***" in RAM 5 */
static const char *case_name;
#define CHECK(c)                                                               \
  do {                                                                         \
    if (!(c)) {                                                                \
      fprintf(stderr, "FAIL %s line %d: %s; display=[%s]\n", case_name,        \
              __LINE__, #c, np_display_text(a));                               \
      exit(1);                                                                 \
    }                                                                          \
  } while (0)
/* Nut word rate (56-bit word time at the calcdef clock): 1 s of calculator time. */
static double rate;
static void run(double seconds) { sim_advance(a->sim, (uint64_t)(seconds * rate)); }
static void key(int k) { sim_key(a->sim, k, true); sim_advance(a->sim, 1000); sim_key(a->sim, k, false); sim_advance(a->sim, 5000); }
static void shift_key(int k) { key(31); key(k); }
static void text(const char *s) {
  for (; *s; s++) { np_key(a, *s, true); sim_advance(a->sim, 1000); np_key(a, *s, false); sim_advance(a->sim, 5000); }
}
static void alpha(const char *s) { key(4); text(s); key(4); }
static const char *lcd(void) { return np_display_text(a); }
static bool shows(const char *s) { return strstr(lcd(), s) != NULL; }
/* Waits (running the calculator in real time) until the LCD contains s. */
static double wait_for(const char *s, double limit) {
  for (double t = 0; t <= limit; t += 0.05) { if (shows(s)) return t; run(0.05); }
  return -1;
}
static void xeq(const char *name) {
  key(32); alpha(name);
  for (int i = 0; i < 100 && shows("XEQ"); i++) run(0.05);
  fprintf(stderr, "  XEQ %s -> [%s]\n", name, lcd());
}
static void say(const char *what) { fprintf(stderr, "  %-34s [%s]\n", what, lcd()); }
static uint64_t ram(int address) { uint64_t v = 0; CHECK(sim_read_ram(a->sim, address, &v)); return v; }
static bool awake(void) {
  chip_t *cpu = sim_get_next_chip(a->sim, NULL); uint64_t v = 0;
  int r = sim_find_register(a->sim, cpu, "awake"); CHECK(r >= 0 && sim_read_register(a->sim, cpu, r, 0, &v)); return v != 0;
}
/* Calculator on: display enabled (light sleep keeps it on; OFF disables it). */
static bool on(void) { return ((nut_reg_t *)get_chip_data(sim_get_next_chip(a->sim, NULL)))->display_enable; }
static uint64_t bcd_value(uint64_t v) { uint64_t d = 0, m = 1; while (v) { d += (v & 15) * m; m *= 10; v >>= 4; } return d; }
static uint64_t clock_a(void) {
  chip_t *c = sim_find_chip(a->sim, "Phineas clock", 0); uint64_t v = 0;
  CHECK(c);
  int r = sim_find_register(a->sim, c, "clock"); CHECK(r >= 0 && sim_read_register(a->sim, c, r, 0, &v)); return bcd_value(v);
}
/* X register (RAM 3) as a decimal number: sign nibble 13, mantissa digits
   12..3 (d.ddddddddd), exponent sign nibble 2, exponent digits 1..0. */
static double x_value(void) {
  uint64_t x = ram(3);
  int exp = (int)bcd_value(x & 0xff);
  if (((x >> 8) & 15) == 9) exp = -(100 - exp);
  double m = 0;
  for (int i = 12; i >= 3; i--) m = m * 10 + (double)((x >> (4 * i)) & 15);
  double v = m / 1e9 * pow(10, exp);
  return ((x >> 52) & 15) == 9 ? -v : v;
}
static void expect_x(double want, double tol, const char *what) {
  double got = x_value(); fprintf(stderr, "  %-34s X=%.9g want %.9g\n", what, got, want); CHECK(fabs(got - want) <= tol);
}
/* p50: after activation the keyboard is deactivated for about 1 s; the alarm
   is acknowledged with <- once the display flashes. */
static void ack(void) { run(1.5); key(44); }
static void wait_stars(double limit) {
  for (double t = 0; t <= limit && (ram(5) & 0xffffff) != STARS; t += 0.05) run(0.05);
}
static void prgm_on(void) { key(3); }
static void gto_end(void) { shift_key(34); text(".."); }

/* XEQ by name, waiting until the ROM has resolved it (PRGM mode or a prompt). */
static void pxeq(const char *name) {
  key(32); alpha(name);
  for (int i = 0; i < 100 && shows("XEQ"); i++) run(0.05);
  say(name);
}
/* LOOP and TEST programs keyed as on p47. */
static void key_loop_and_test(void) {
  prgm_on(); gto_end();
  shift_key(33); alpha("loop");                 /* LBL "LOOP" */
  shift_key(34); alpha("loop");                 /* GTO "LOOP" */
  gto_end();
  shift_key(33); alpha("test");                 /* LBL "TEST" */
  key(4); shift_key(71); shift_key(71); shift_key(71); key(4); /* "***" */
  pxeq("tone"); text("5"); pxeq("tone"); text("6");
  pxeq("tone"); text("7"); pxeq("tone"); text("4");
  pxeq("aon"); pxeq("pse"); pxeq("aoff");
  shift_key(43);                                /* RTN */
  prgm_on(); say("programs keyed");
}

int main(int argc, char **argv) {
  if (argc != 4) return 2;
  case_name = argv[2];
  a = np_open(argv[1]);
  if (!a) return 3;
  if (strcmp(argv[3], "builtin") && !np_module_load(a, argv[3])) { fprintf(stderr, "module load failed\n"); return 4; }
  rate = calcdef_get_clock_frequency(sim_get_calcdef(a->sim)) /
         get_arch_info(calcdef_get_arch(sim_get_calcdef(a->sim)))->word_length;
  CHECK(np_set_speed(a, 1));
  run(1); key(44); run(0.5);                     /* clear MEMORY LOST */
  shift_key(72); text("6");                      /* p8: examples use FIX 6 */
  fprintf(stderr, "Phineas timer chip %s\n", sim_find_chip(a->sim, "Phineas clock", 0) ? "present" : "absent");
  fprintf(stderr, "%s: start [%s]\n", case_name, lcd());

  if (!strcmp(case_name, "tone")) {              /* pp41-42 */
    text("1"); xeq("setime"); expect_x(1, 0, "SETIME 1");
    key(4); key(44); key(4);                     /* ALPHA <- ALPHA clears ALPHA */
    text("0"); key(41); key(41); text("1.01"); xeq("xyzalm"); expect_x(1.01, 1e-12, "XYZALM 1.01");
    double t = wait_for("1:01AM", 75); say("alarm activates"); CHECK(t > 0);
    run(1.5); say("flashing time and date"); CHECK(shows("1:01AM") && shows("/"));
    key(44); run(0.3); say("<- acknowledges"); expect_x(1.01, 1e-12, "X after acknowledge");
    CHECK(shows("1.010000"));
    /* Acknowledged: deleted. A full day later no alarm activates again. */
    key(1); run(1); CHECK(!on());
    np_tick(a, 86400); for (int i = 0; i < 40; i++) np_tick(a, 0.05);
    CHECK(!on());
  } else if (!strcmp(case_name, "catalog")) {    /* pp42-45 */
    xeq("mdy");
    text("1"); xeq("setime");
    key(4); key(44); key(4);
    text("0"); key(41); text("8.31199"); key(41); text("10"); key(42); xeq("xyzalm"); expect_x(-10, 0, "XYZALM 8/31/1990 10PM");
    key(4); key(44); key(4);
    text(".15"); key(41); text("0"); key(41); text("11"); xeq("xyzalm"); expect_x(11, 0, "XYZALM 11:00 repeat .15");
    key(32); alpha("almcat"); key(84);          /* ALMCAT, then R/S at once */
    run(0.5); say("ALMCAT R/S"); CHECK(shows("11:00AM"));
    np_key(a, 't', true); run(0.2); say("T held"); CHECK(shows("11:00:00.0") && shows("AM")); np_key(a, 't', false); run(0.5);
    np_key(a, 'r', true); run(0.2); say("R held"); CHECK(shows("00:15:00.0")); np_key(a, 'r', false); run(0.5);
    key(31); np_key(a, 'r', true); run(0.2); say("shift R"); np_key(a, 'r', false); run(0.5);
    CHECK(shows("11:15AM"));
    key(35); run(0.5); say("SST"); CHECK(shows("10:00PM") && shows("08/31"));
    shift_key(35); run(0.5); say("shift BST"); CHECK(shows("11:15AM"));
    key(31); np_key(a, 'c', true); run(0.2); np_key(a, 'c', false); run(0.8); say("shift C deletes first");
    CHECK(shows("10:00PM") && shows("08/31"));
    key(31); np_key(a, 'c', true); run(0.2); np_key(a, 'c', false); run(0.3); say("shift C deletes second");
    double x = wait_for("11.000000", 5); say("catalog exits to X");
    if (x < 0 && shows("CAT EMPTY")) { /* not in the 82182A manual: CX ROM */
      fprintf(stderr, "  OBSERVED: this ROM shows CAT EMPTY after the last deletion\n");
      key(44); run(0.5); say("<- exits"); x = shows("11.000000") ? 0 : -1;
      CHECK(getenv("NP_CX_CATALOG") != NULL);
    }
    CHECK(x >= 0);
  } else if (!strcmp(case_name, "pastdue")) {    /* p53 */
    text("9"); xeq("setime");
    alpha("alarm"); text("0"); key(41); key(41); text("9.01"); xeq("xyzalm"); expect_x(9.01, 1e-12, "XYZALM 9.01");
    double t = wait_for("ALARM", 75); say("alarm activates"); CHECK(t > 0);
    /* Do not press any key: after the flashing/tone cycle the display clears. */
    /* The cycle ends when ALARM stops flashing (steady for 3 s). */
    double steady = 0, s = 0;
    for (; s < 120 && steady < 3; s += 0.1) { run(0.1); steady = shows("ALARM") ? steady + 0.1 : 0; }
    say("cycle ended (now past due)"); CHECK(steady >= 3);
    fprintf(stderr, "  alarm cycle lasted about %.1f s\n", s - 3);
    ack(); run(0.3); say("<- clears message"); CHECK(shows("9.010000"));
    key(1); double r = wait_for("ALARM", 10); say("ON (turn off) re-activates"); CHECK(r >= 0 && on());
    ack(); run(1.5); say("acknowledged: deleted, turns off"); CHECK(!on());
    key(1); run(1); say("ON again"); CHECK(on() && !shows("ALARM"));
  } else if (!strcmp(case_name, "interrupting")) { /* pp47-48 */
    key_loop_and_test();
    text("1"); xeq("setime");
    key(4); shift_key(41); shift_key(41); text("test"); key(4);
    text("0"); key(41); key(41); text("1.02"); xeq("xyzalm"); expect_x(1.02, 1e-12, "XYZALM 1.02");
    key(32); alpha("loop"); run(1); say("XEQ LOOP running");
    CHECK(ram(5) != STARS);
    wait_stars(150); say("alarm runs TEST");
    CHECK((ram(5) & 0xffffff) == STARS && ram(6) == 0);
    run(4); say("TEST done, LOOP resumed"); CHECK(awake() && !shows("1.020000"));
    key(84); run(0.5); say("R/S halts LOOP"); CHECK(shows("1.020000")); expect_x(1.02, 1e-12, "X after R/S");
  } else if (!strcmp(case_name, "noninterrupting")) { /* p49 */
    key_loop_and_test();
    text("1"); xeq("setime");
    key(4); shift_key(41); text("test"); key(4);
    text("0"); key(41); key(41); text("1.01"); xeq("xyzalm");
    double t = wait_for("TEST", 75); say("keyboard mode: message alarm"); CHECK(t > 0 && ram(5) != STARS);
    ack(); run(0.3); say("<- acknowledged"); CHECK(shows("1.010000") && ram(5) != STARS);
    text("1"); xeq("setime");
    key(4); shift_key(41); text("test"); key(4);
    text("0"); key(41); key(41); text("1.01"); xeq("xyzalm");
    key(32); alpha("loop"); run(1);
    run(75); say("alarm due while running"); CHECK(ram(5) != STARS);
    key(84); run(0.5); say("R/S halts LOOP"); CHECK(shows("1.010000"));
    key(1); wait_stars(20); say("ON: past-due alarm runs TEST"); CHECK((ram(5) & 0xffffff) == STARS);
    run(4); say("TEST finished, calculator on"); CHECK(shows("1.010000") && on());
  } else if (!strcmp(case_name, "timer")) {      /* p55 */
    text(".0015"); key(42); xeq("setsw"); CHECK(shows("-0.001500"));
    xeq("runsw"); say("RUNSW");
    double t = wait_for("TIMER ALARM", 20); say("timer alarm"); CHECK(t >= 13.5 && t <= 16.5);
    ack(); run(0.3); say("<- clears"); CHECK(shows("-0.001500"));
    xeq("stopsw"); CHECK(shows("-0.001500"));
    /* p55 gives no number here: RCLSW shows the (positive) time at which
       STOPSW halted the stopwatch, which no longer advances. */
    xeq("rclsw"); say("RCLSW after zero crossing"); double first = x_value();
    run(5); xeq("rclsw"); CHECK(first > 0 && first < 0.0100 && x_value() == first);
  } else if (!strcmp(case_name, "setaf")) {      /* pp58-59 */
    static const struct { const char *in; double af; } cases[] = {
      {"0.05", 0.1}, {"0.05", 0.1}, {"12.34", 12.3}, {"12.36", 12.4}, {"99.94", 99.9},
      {"99.95", 0}, {"0", 0}, {"0.1", 0.1}, {"0.15", 0.2}};
    for (unsigned i = 0; i < sizeof cases / sizeof cases[0]; i++) {
      text(cases[i].in); if (i == 1) key(42); xeq("setaf"); xeq("rclaf");
      double want = i == 1 ? -0.1 : cases[i].af;
      char what[64]; snprintf(what, sizeof what, "SETAF %s%s -> RCLAF", i == 1 ? "-" : "", cases[i].in);
      expect_x(want, 1e-9, what);
    }
    text("99.95"); key(42); xeq("setaf"); xeq("rclaf"); expect_x(0, 0, "SETAF -99.95 -> RCLAF");
    /* V41 parity: the factor is stored but not applied to the time base
       (V41 HP41Timer.cpp: "This code does not do any accuracy factor
       corrections"). The 82182A itself would run 10 pulses/s of 10240 fast. */
    text("0.1"); xeq("setaf"); key(1); run(0.5); CHECK(!on());
    uint64_t before = clock_a(); np_tick(a, 1000); uint64_t after = clock_a();
    fprintf(stderr, "  AF 0.1 over 1000 s: clock +%.2f s (hardware would be +%.3f s)\n",
            (after - before) / 100.0, 1000 * (1 + 10.0 / 10240));
    CHECK(llabs((long long)(after - before) - 100000) <= 1);
  } else if (!strcmp(case_name, "correct")) {    /* pp57-59 */
    text("9"); xeq("setime"); uint64_t set = clock_a(); key(1); run(0.5); CHECK(!on());
    np_tick(a, 2 * 86400);                       /* two days, calculator off */
    key(1); run(0.5);
    text("9.0002"); key(32); key(4); text("correct");
    uint64_t at = clock_a();                     /* CORRECT executes on ALPHA release */
    key(4); for (int i = 0; i < 100 && shows("XEQ"); i++) run(0.05);
    say("CORRECT 9.0002");
    uint64_t arg = 9 * 360000 + 2 * 100 + (set / 8640000) * 8640000 + 2 * 8640000;
    double drift = ((double)arg - (double)at) / 100.0, span = ((double)at - (double)set) / 100.0;
    /* p59: ERRspd is the clock error per day, positive for a fast clock. */
    double err = -drift / (span / 86400), af = -1 / (10240.0 / 86400 * err);
    double want = round(af * 10) / 10;
    fprintf(stderr, "  drift %+.2f s over %.0f s: ERRspd %+.4f s/day, AF formula %.4f -> %.1f\n", drift, span, err, af, want);
    CHECK(llabs((long long)(clock_a() - arg)) < 300);
    xeq("rclaf"); expect_x(want, 0.1 + 1e-9, "RCLAF after CORRECT (p59 formula)");
  } else {
    fprintf(stderr, "unknown case\n"); return 2;
  }
  np_close(a);
  printf("%s PASS\n", case_name);
  return 0;
}
