/* SPDX-License-Identifier: GPL-2.0-or-later */
#include "app.h"
#include "arch.h"
#include "breakpoint.h"
#include "debug_record.h"
#include "trace.h"
#include <stdlib.h>
#include <string.h>

#define CHECK(x) do { if (!(x)) { fprintf(stderr, "%s line %d: %s\n", model, __LINE__, #x); exit(1); } } while (0)
static const char *model;
static sim_t *sim;
static np_app *app;
static void put(addr_t pc, rom_word_t word) {
  CHECK(sim_write_rom(sim, 0, pc, &word));
}
static void reg(const char *name, uint64_t value) {
  chip_t *cpu = sim_get_next_chip(sim, NULL);
  CHECK(sim_write_register(sim, cpu, sim_find_register(sim, cpu, (char *)name), 0, &value));
}
static addr_t pc(void) {
  addr_t address;
  CHECK(np_debug_pc(app, &address));
  return address;
}
static void call(addr_t from, addr_t to, bool nut) {
  put(from, ((to & 255) << 2) | 1);
  if (nut) put(from + 1, (to >> 8) << 2);
}
/* Device events can arrive during a multiword fetch. Stop only when the
 * architectural instruction is complete, including its continuation word. */
static void timer_during_fetch(sim_t *s, void *ref) {
  (void)ref;
  sim_debug_event(s, SIM_TIMER_ALARM);
}
int main(int argc, char **argv) {
  if (argc != 2 || !(app = np_open(argv[1]))) return 2;
  model = app->kml->model;
  sim = app->sim;
  arch_t arch = calcdef_get_arch(sim_get_calcdef(sim));
  bool nut = arch == ARCH_NUT, classic = arch == ARCH_CLASSIC, watch = arch == ARCH_CRICKET;
  sim_stop(sim);
  if (nut) reg("awake", 1);
  if (watch) reg("sleeping", 0);
  rom_word_t ret = nut ? 0x3e0 : classic ? 0x030 : watch ? 00520 : 01020;
  /* At a page boundary, the keyboard/A dispatch uses the incremented PC
   * on ACT/Nut/Cricket. Classic uses its separate page latches. */
  put(0xff, classic ? 0xd0 : nut ? 0x1e0 : 00220);
  if (nut) reg("c", 0x123000);
  else if (arch == ARCH_WOODSTOCK) reg("a", 0x230);
  else reg("key_buf", 0x23);
  CHECK(sim_debug_set_pc(sim, 0, 0xff));
  addr_t destination;
  CHECK(sim_debug_live_target(sim, &destination));
  CHECK(destination == (classic ? 0x23 : 0x123));
  CHECK(np_debug_steps(app, 1) == 1 && pc() == destination);
  CHECK(!sim_debug_set_pc(sim, 1, 0x80));

  addr_t continuation = nut ? 0x82 : 0x81;
  call(0x80, 0x90, nut);
  call(0x90, continuation, nut); /* Nested call visits the original continuation early. */
  put(continuation, ret);
  put(nut ? 0x92 : 0x91, ret);
  reg("carry", 0);
  sim_debug_record *r = sim_record_open(sim);
  CHECK(r && sim_debug_set_pc(sim, 0, 0x80));
  CHECK(np_debug_steps(app, 1) == 1 && pc() == 0x90);
  CHECK(r->pending.flow == SIM_FLOW_CALL);
  sim_debug_until_return(sim, 0, continuation);
  sim_advance(sim, nut ? 2 : 1);
  CHECK(pc() == continuation);
  if (classic) {
    CHECK(!sim_running(sim) && strstr(r->stop_reason, "overwritten"));
  } else {
    CHECK(sim_running(sim) && r->nested_calls == 1);
    sim_advance(sim, 6);
    CHECK(!sim_running(sim) && pc() == continuation && strstr(r->stop_reason, "Returned to continuation"));
    CHECK(r->history[(r->next + SIM_HISTORY_SIZE - 1) % SIM_HISTORY_SIZE].flow == SIM_FLOW_RETURN);
  }
  /* A ROM breakpoint during Out wins and cancels the temporary operation. */
  call(0x80, 0x90, nut);
  put(0x90, nut ? 0x040 : 0); /* nonzero on Nut to avoid its implicit RTN */
  put(0x91, ret);
  reg("carry", 0);
  CHECK(sim_debug_set_pc(sim, 0, 0x80) && np_debug_steps(app, 1) == 1);
  sim_set_breakpoint_bank(sim, 0x91, 0);
  sim_debug_until_return(sim, 0, continuation);
  sim_advance(sim, 8);
  CHECK(!sim_running(sim) && pc() == 0x91 && !r->stepping_return);
  CHECK(sim_debug_live_target(sim, &destination) && destination == continuation);
  sim_clear_breakpoint_bank(sim, 0x91, 0);
  sim_debug_until_return(sim, 0, continuation + 1);
  sim_advance(sim, 8);
  CHECK(!sim_running(sim) && pc() == continuation && strstr(r->stop_reason, "different"));
  sim_record_mark(sim, "external edit");
  CHECK(r->transfers[(r->transfer_next + SIM_HISTORY_SIZE - 1) % SIM_HISTORY_SIZE].marker);
  if (nut) {
    put(0x90, 0x360); /* RTN C is not taken with carry clear. */
    reg("carry", 0);
    CHECK(sim_debug_set_pc(sim, 0, 0x90) && !sim_debug_live_target(sim, &destination));
    CHECK(np_debug_steps(app, 1) == 1 && pc() == 0x91 && r->pending.flow == SIM_FLOW_NONE);
    put(0x90, 0); /* GOSUB to zero word performs an observed return on its next fetch. */
    CHECK(sim_debug_set_pc(sim, 0, 0x80) && np_debug_steps(app, 1) == 1);
    CHECK(sim_debug_live_target(sim, &destination) && destination == continuation);
    sim_debug_until_return(sim, 0, continuation);
    sim_advance(sim, 2);
    CHECK(!sim_running(sim) && pc() == continuation && r->pending.flow == SIM_FLOW_RETURN);
    put(0x90, 0x130); /* LDI, then literal */
    put(0x91, 0x321);
    CHECK(sim_debug_set_pc(sim, 0, 0x90));
    r->event_mask = SIM_TIMER_ALARM;
    sim_set_instruction_hook(sim, timer_during_fetch, NULL);
    sim_debug_resume(sim);
    sim_advance(sim, 1);
    CHECK(sim_running(sim) && !sim_debug_live_target(sim, &destination));
    sim_advance(sim, 1);
    CHECK(!sim_running(sim) && pc() == 0x92 && r->event_hits == SIM_TIMER_ALARM);
    sim_set_instruction_hook(sim, NULL, NULL);
  }
  printf("%s indirect targets, observed transfers and return goals passed\n", model);
  np_close(app);
  return 0;
}
