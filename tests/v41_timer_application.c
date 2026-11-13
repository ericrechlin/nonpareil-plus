/* SPDX-License-Identifier: GPL-3.0-only */
/* Actual Time ROM application probes; no timer register writes. POSIX host
 * probe. */
#define _POSIX_C_SOURCE 200809L
#include "app.h"
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>
#define CHECK(x)                                                               \
  do {                                                                         \
    if (!(x)) {                                                                \
      fprintf(stderr, "FAIL %d: %s [%s]\n", __LINE__, #x, np_display_text(a)); \
      np_close(a);                                                             \
      exit(1);                                                                 \
    }                                                                          \
  } while (0)
static void key(np_app *a, int k) {
  sim_key(a->sim, k, true);
  sim_advance(a->sim, 1000);
  sim_key(a->sim, k, false);
  sim_advance(a->sim, 5000);
}
static void text(np_app *a, const char *s) {
  for (; *s; s++) {
    np_key(a, *s, true);
    sim_advance(a->sim, 1000);
    np_key(a, *s, false);
    sim_advance(a->sim, 5000);
  }
}
static void alpha(np_app *a, const char *s) {
  key(a, 4);
  text(a, s);
  key(a, 4);
}
static void xeq(np_app *a, const char *s) {
  key(a, 32);
  alpha(a, s);
  sim_advance(a->sim, 10000);
}
static uint64_t timer(np_app *a, const char *name, int index) {
  chip_t *c = sim_find_chip(a->sim, "Phineas clock", 0);
  CHECK(c);
  int r = sim_find_register(a->sim, c, (char *)name);
  uint64_t v;
  CHECK(r >= 0);
  CHECK(sim_read_register(a->sim, c, r, index, &v));
  return v;
}
static uint64_t awake(np_app *a) {
  chip_t *c = sim_get_next_chip(a->sim, NULL);
  int r = sim_find_register(a->sim, c, "awake");
  uint64_t v;
  CHECK(r >= 0);
  CHECK(sim_read_register(a->sim, c, r, 0, &v));
  return v;
}
static uint64_t decimal(uint64_t b) {
  uint64_t n = 0, m = 1;
  for (int i = 0; i < 14; i++, m *= 10) {
    n += (b & 15) * m;
    b >>= 4;
  }
  return n;
}
static double now(void) {
  struct timespec t;
  if (clock_gettime(CLOCK_MONOTONIC, &t))
    abort();
  return t.tv_sec + t.tv_nsec / 1e9;
}
static bool alarm_seen(np_app *a, double duration) {
  bool found = false;
  for (int i = 0; i < (int)(duration * 50); i++) {
    np_tick(a, .02);
    const char *s = np_display_text(a);
    if (strstr(s, "ALARM"))
      found = true;
  }
  return found;
}
int main(int argc, char **argv) {
  if (argc != 4)
    return 2;
  np_app *a = np_open(argv[1]);
  CHECK(a);
  if (strcmp(argv[2], "builtin"))
    CHECK(np_module_load(a, argv[2]));
  sim_advance(a->sim, 200000);
  key(a, 44);
  if (!strcmp(argv[3], "wall")) {
    xeq(a, "STOPSW");
    text(a, "0");
    xeq(a, "SETSW");
    xeq(a, "RUNSW");
    key(a, 1);
    CHECK(!awake(a));
    uint64_t before = decimal(timer(a, "clock", 1));
    double start = now(), previous = start, maxgap = 0;
    puts("READY");
    fflush(stdout);
    do {
      struct timespec nap = {0, 20000000};
      nanosleep(&nap, NULL);
      double current = now(), dt = current - previous;
      if (dt > maxgap)
        maxgap = dt;
      np_tick(a, dt);
      previous = current;
    } while (previous - start < 4.0);
    double host = previous - start,
           clock = (decimal(timer(a, "clock", 1)) - before) / 100.0;
    printf(
        "{\"wall_seconds\":%.6f,\"clock_seconds\":%.6f,\"error_seconds\":%.6f,"
        "\"max_gap_seconds\":%.6f,\"awake\":%llu,\"wallclock_gate\":%s}\n",
        host, clock, clock - host, maxgap, (unsigned long long)awake(a),
        fabs(host - clock) <= .05 ? "true" : "false");
  } else if (!strcmp(argv[3], "message-alarm")) {
    /* HP Time manual p53: SETIME 9, message ALARM, no repeat/current date,
       XYZALM 9.01. Observe from OFF, also across a native snapshot. */
    text(a, "9");
    xeq(a, "SETIME");
    alpha(a, "ALARM");
    text(a, "0");
    key(a, 41);
    key(a, 41);
    text(a, "9.01");
    xeq(a, "XYZALM");
    printf("alarm setup clock=%llu alarm=%llu\n", (unsigned long long)decimal(timer(a,"clock",0)), (unsigned long long)decimal(timer(a,"alarm",0)));
    xeq(a, "CLA");
    key(a, 1);
    CHECK(!awake(a));
    CHECK(!strstr(np_display_text(a), "ALARM"));
    CHECK(np_state_save(a, "timer-message-before.xml"));
    np_app *b = np_open(argv[1]);
    CHECK(b);
    CHECK(np_state_restore(b, "timer-message-before.xml"));
    CHECK(!awake(b));
    bool first = alarm_seen(a, 70), restored = alarm_seen(b, 70);
    printf("message alarm: original=%d restored=%d awake=%llu/%llu\n", first,
           restored, (unsigned long long)awake(a),
           (unsigned long long)awake(b));
    CHECK(first);
    CHECK(restored);
    /* Nut may return to light sleep while the alarm LCD remains visible. */
    np_close(b);
    remove("timer-message-before.xml");
  } else
    return 2;
  np_close(a);
  return 0;
}
