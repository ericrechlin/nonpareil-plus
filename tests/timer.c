/* SPDX-License-Identifier: GPL-2.0-or-later */
#include "app.h"
#include "debug_record.h"
#include <string.h>
#define CHECK(x)                                                               \
  do {                                                                         \
    if (!(x)) {                                                                \
      fprintf(stderr, "timer line %d: %s\n", __LINE__, #x);                    \
      np_close(a);                                                             \
      return 1;                                                                \
    }                                                                          \
  } while (0)
static chip_t *timer(np_app *a) {
  for (chip_t *c = sim_get_next_chip(a->sim, NULL); c;
       c = sim_get_next_chip(a->sim, c))
    if (sim_get_chip_info(a->sim, c)->type == CHIP_PHINEAS)
      return c;
  return NULL;
}
static bool put(np_app *a, const char *name, unsigned index, uint64_t v) {
  chip_t *c = timer(a);
  int r = c ? sim_find_register(a->sim, c, (char *)name) : -1;
  return r >= 0 && sim_write_register(a->sim, c, r, index, &v);
}
static uint64_t get(np_app *a, const char *name, unsigned index) {
  uint64_t v = UINT64_MAX;
  chip_t *c = timer(a);
  int r = c ? sim_find_register(a->sim, c, (char *)name) : -1;
  if (r >= 0)
    sim_read_register(a->sim, c, r, index, &v);
  return v;
}
static void cycles(np_app *a, unsigned n) {
  while (n--)
    sim_event(a->sim, timer(a), event_cycle, 0, 0, NULL);
}
int main(int argc, char **argv) {
  if (argc != 2)
    return 2;
  np_app *a = np_open(argv[1]);
  CHECK(a);
  CHECK(timer(a));
  CHECK(put(a, "clock", 0, 0x99999999999999ULL));
  CHECK(put(a, "clock", 1, 9));
  CHECK(put(a, "alarm", 0, 0));
  CHECK(put(a, "status", 0, 0x1c0));
  CHECK(put(a, "update_counter", 0, 67));
  sim_debug_record *r = sim_record_open(a->sim);
  CHECK(r);
  r->event_mask = SIM_TIMER_ALARM;
  sim_debug_resume(a->sim);
  cycles(a, 66);
  CHECK(sim_running(a->sim));
  CHECK(get(a, "clock", 0) == 0x99999999999999ULL);
  cycles(a, 1);
  CHECK(!sim_running(a->sim) && r->event_hits == SIM_TIMER_ALARM);
  sim_debug_resume(a->sim);
  r->event_mask = SIM_TIMER_INTERVAL;
  CHECK(get(a, "clock", 0) == 0);
  CHECK(get(a, "clock", 1) == 0x10);
  CHECK((get(a, "status", 0) & 3) == 3);
  CHECK(put(a, "status", 0, 0x400));
  CHECK(put(a, "interval_timer", 0, 0));
  CHECK(put(a, "it_terminal_count", 0, 3));
  cycles(a, 134);
  CHECK(get(a, "interval_timer", 0) == 2);
  cycles(a, 67);
  CHECK(!sim_running(a->sim) && r->event_hits == SIM_TIMER_INTERVAL);
  r->event_mask = 0;
  sim_debug_resume(a->sim);
  CHECK(get(a, "interval_timer", 0) == 0);
  CHECK(get(a, "status", 0) & 0x10);
  CHECK(put(a, "status", 0, 0x40));
  CHECK(put(a, "clock", 0, 0x1234));
  CHECK(put(a, "update_counter", 0, 67));
  cycles(a, 17);
  CHECK(get(a, "update_counter", 0) == 50);
  sim_event(a->sim, timer(a), event_sleep, 0, 0, NULL);
  sim_event(a->sim, timer(a), event_wake, 0, 0, NULL);
  CHECK(get(a, "clock", 0) == 0x1234);
  CHECK(get(a, "update_counter", 0) == 50);
  CHECK(np_state_save(a, "timer.nst"));
  CHECK(np_state_restore(a, "timer.nst"));
  CHECK(get(a, "clock", 0) == 0x1234);
  CHECK(get(a, "update_counter", 0) == 50);
  cycles(a, 49);
  CHECK(get(a, "clock", 0) == 0x1234);
  cycles(a, 1);
  CHECK(get(a, "clock", 0) == 0x1235);
  CHECK(put(a, "update_counter", 0, 0));
  CHECK(np_state_save(a, "invalid-timer.nst"));
  sim_t *previous = a->sim;
  CHECK(!np_state_restore(a, "invalid-timer.nst"));
  CHECK(a->sim == previous);
  CHECK(np_state_restore(a, "timer.nst"));
  CHECK(get(a, "update_counter", 0) == 50);
  remove("invalid-timer.nst");
  remove("timer.nst");
  np_close(a);
  return 0;
}
