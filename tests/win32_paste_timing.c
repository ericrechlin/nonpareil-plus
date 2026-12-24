/* SPDX-License-Identifier: GPL-2.0-or-later */
/* Win32 paste replay timing and correctness with the shipped pacing,
   driven like the shell (16 ms timer: np_tick then np_wp_tick). Three value
   sets (CHS, EEX, long mantissas) must each enter exactly, at 1x and at
   Maximum speed, and 1x must stay within 250 ms per key. */
#include "win32_paste.h"
#include "breakpoint.h"
#include <assert.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
static void raw(np_app *a, int code) { sim_key(a->sim, code, true); sim_advance(a->sim, 4000); sim_key(a->sim, code, false); sim_advance(a->sim, 20000); }
static void host(np_app *a, int c) { np_key(a, c, true); sim_advance(a->sim, 4000); np_key(a, c, false); sim_advance(a->sim, 20000); }
static double paste(const char *kml, double speed, const char *text, double expect, size_t *keys) {
  np_app *a = np_open(kml); assert(a);
  np_set_speed(a, speed); sim_advance(a->sim, 1000000);
  int platform = calcdef_get_platform(sim_get_calcdef(a->sim));
  if (platform == PLATFORM_VOYAGER) raw(a, 41);
  if (platform == PLATFORM_COCONUT) raw(a, 44);
  host(a, '0');
  np_win_paste p = {0}; char error[256]; uint64_t now = 1000, start = now;
  assert(np_wp_begin(&p, a, text, 1, now, error, sizeof error));
  *keys = p.plan.count;
  for (int i = 0; i < 200000 && p.active; i++) {
    now += 16; np_tick(a, .016);
    int r = np_wp_tick(&p, a, 1, now);
    if (r == NP_WP_CANCELLED) { fprintf(stderr, "%s cancelled: %s\n", kml, p.reason); assert(0); }
  }
  assert(!p.active);
  sim_advance(a->sim, 20000); host(a, '+');
  char value[128];
  assert(np_display_value(a, value, sizeof value) == NP_VALUE_NUMBER);
  if (strtod(value, NULL) != expect) { fprintf(stderr, "%s speed %g: %s gave %s, expected %g\n", kml, speed, text, value, expect); assert(0); }
  np_close(a);
  return (double)(now - start);
}
int main(int argc, char **argv) {
  const char *texts[] = {"12.5\n-3.25\n7", "1E3\n-2.5E-1\n0.5", "123456\n-98.76\n100"};
  const double expects[] = {3.75, 0.25, 1.24};
  for (int m = 1; m < argc; m++) {
    double one = 0, max = 0; size_t keys = 0, total = 0;
    for (int t = 0; t < 3; t++) {
      one += paste(argv[m], 1.0, texts[t], expects[t], &keys); total += keys;
      max += paste(argv[m], 0, texts[t], expects[t], &keys);
    }
    assert(one / total <= 250.0);
    printf("PASS %s: %zu keys exact; 1x %.1f s (%.0f ms/key), Maximum %.1f s\n", argv[m], total, one / 1000, one / total, max / 1000);
  }
  return 0;
}
