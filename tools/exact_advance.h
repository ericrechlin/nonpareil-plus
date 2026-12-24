/* SPDX-License-Identifier: GPL-2.0-or-later
 * Exact fast-forward for the pac card tests (tools/stamp_card.c,
 * tests/pac_outputs.c). They advance the calculator by fixed cycle counts
 * (key settling, "wait" commands, 50M-cycle observation windows), and most of
 * those cycles are spent in the idle key-wait loop after a program stops.
 *
 * The emulated machine is deterministic while no key is pressed. When its
 * complete observable state (every register of every chip, all RAM, the
 * display segments, the printer paper and the card reader) recurs after P
 * cycles, it repeats with period P for as long as no input arrives. Then
 * advancing R cycles from that point ends in the same state as advancing
 * R mod P, so the remaining multiples of P are skipped. A test sees the same
 * display, paper and registers at the same cycle as before: checks are
 * unchanged, only fewer cycles are emulated.
 *
 * A period is accepted only if the display, paper and card state did not change
 * during it. Printer and card activity keep their timers in chip registers or
 * the card-busy flag, so an active peripheral never looks periodic.
 *
 * The state also includes what the woodstock CPU keeps outside its registers:
 * the display scan position, digit position and scan routine, and the display
 * segments being assembled, so even mid-scan display samples taken later are
 * identical. Only the woodstock architecture (HP-67, HP-97) is supported; on
 * any other the advance is plain.
 */
#ifndef NP_EXACT_ADVANCE_H
#define NP_EXACT_ADVANCE_H
#include "app.h"
#include "arch.h"
#include "digit_ops.h"
#include "proc_int.h"
#include "proc_woodstock.h"
#include <stdint.h>
#include <stdlib.h>
#include <string.h>

typedef struct { uint64_t *v; size_t n, cap; } np_snapshot;

static void np_snapshot_push(np_snapshot *s, uint64_t value) {
  if (s->n == s->cap) {
    s->cap = s->cap ? 2 * s->cap : 1024;
    s->v = realloc(s->v, s->cap * sizeof *s->v);
    if (!s->v) abort();
  }
  s->v[s->n++] = value;
}
/* Every register of every chip, all RAM, the display and the peripherals. */
static void np_snapshot_take(np_app *a, np_snapshot *s) {
  s->n = 0;
  for (chip_t *c = sim_get_next_chip(a->sim, NULL); c; c = sim_get_next_chip(a->sim, c)) {
    int count = sim_get_reg_count(a->sim, c);
    for (int r = 0; r < count; r++) {
      const reg_info_t *info = sim_get_register_info(a->sim, c, r);
      for (int i = 0; info && i < info->array_element_count; i++) {
        uint64_t value = 0;
        np_snapshot_push(s, sim_read_register(a->sim, c, r, i, &value) ? value : UINT64_MAX);
      }
    }
  }
  for (addr_t address = 0; address < sim_get_max_ram_addr(a->sim); address++) {
    uint64_t value = 0;
    if (sim_read_ram(a->sim, address, &value)) np_snapshot_push(s, value);
  }
  act_reg_t *act = get_chip_data(sim_get_next_chip(a->sim, NULL));   /* hidden display scan state */
  np_snapshot_push(s, (uint64_t)act->display_scan_position);
  np_snapshot_push(s, (uint64_t)act->display_digit_position);
  np_snapshot_push(s, (uint64_t)(uintptr_t)act->display_scan_fn);
  for (int i = 0; i < MAX_DIGIT_POSITION; i++) np_snapshot_push(s, a->sim->display_segments[i]);
  for (size_t i = 0; i < sizeof a->display / sizeof a->display[0]; i++) np_snapshot_push(s, a->display[i]);
  np_snapshot_push(s, a->paper_lines); np_snapshot_push(s, a->paper_revision);
  np_snapshot_push(s, a->card_busy); np_snapshot_push(s, a->card_completed);
}
static bool np_snapshot_equal(const np_snapshot *x, const np_snapshot *y) {
  return x->n == y->n && !memcmp(x->v, y->v, x->n * sizeof *x->v);
}
/* What a test can observe between two steps. */
static bool np_observable_same(np_app *a, const segment_bitmap_t *display, unsigned lines, unsigned revision) {
  return !memcmp(a->display, display, sizeof a->display) && a->paper_lines == lines &&
         a->paper_revision == revision && !a->card_busy;
}

/* Steps the machine one cycle at a time, at most limit cycles, looking for
   the state it is in now to recur with nothing observable changing on the
   way. Returns the period (0: none found) and the cycles stepped in *used. */
static uint64_t np_loop_period(np_app *a, uint64_t limit, uint64_t *used) {
  static np_snapshot start, now;
  *used = 0;
  chip_t *cpu = sim_get_next_chip(a->sim, NULL);
  if (!limit || a->card_busy || !cpu || sim_get_chip_info(a->sim, cpu)->type != CHIP_WOODSTOCK_ACT) return 0;
  int pc = sim_find_register(a->sim, cpu, "pc");
  uint64_t pc0;
  if (pc < 0 || !sim_read_register(a->sim, cpu, pc, 0, &pc0)) return 0;
  segment_bitmap_t display[sizeof a->display / sizeof a->display[0]];
  memcpy(display, a->display, sizeof display);
  unsigned lines = a->paper_lines, revision = a->paper_revision;
  np_snapshot_take(a, &start);
  while (*used < limit) {
    sim_advance(a->sim, 1);
    ++*used;
    if (!np_observable_same(a, display, lines, revision)) return 0;
    uint64_t value;
    if (sim_read_register(a->sim, cpu, pc, 0, &value) && value == pc0) {
      np_snapshot_take(a, &now);
      if (np_snapshot_equal(&start, &now)) return *used;
    }
  }
  return 0;
}

/* sim_advance(a->sim, cycles), skipping whole periods of a proven idle loop.
   The machine ends in the state the full advance would reach. */
static void np_exact_advance(np_app *a, uint64_t cycles) {
  uint64_t chunk = 4096;
  while (cycles) {
    uint64_t n = cycles < chunk ? cycles : chunk;
    sim_advance(a->sim, (unsigned)n);
    cycles -= n;
    if (cycles <= 1024) continue;
    uint64_t used, period = np_loop_period(a, 4096 < cycles ? 4096 : cycles, &used);
    cycles -= used;
    if (period) cycles %= period;
    else if (chunk < (1u << 20)) chunk *= 2;     /* busy: look less often */
  }
}
#endif
