/* SPDX-License-Identifier: GPL-2.0-or-later */
#include "app.h"
#include "crc.h"
#include "arch.h"
#include "digit_ops.h"
#include "proc_int.h"
#include "proc_woodstock.h"
#include <stdio.h>
#include <string.h>

static int fail(const char *message) {
  fprintf(stderr, "%s\n", message);
  return 1;
}

int main(int argc, char **argv) {
  if (argc != 3) return 2;
  if (strcmp(argv[2], "protect") && strcmp(argv[2], "power") &&
      strcmp(argv[2], "resume")) return 2;
  bool protect = !strcmp(argv[2], "protect");
  np_app *a = np_open(argv[1]);
  if (!a || !a->card_chip) return fail("Cannot open calculator and card reader");
  sim_advance(a->sim, 100000);
  sim_set_switch(a->sim, !strcmp(a->kml->model, "67") ? 1 : 2, 0);
  sim_advance(a->sim, 10000);
  if (!np_card_insert(a, NULL, true, protect)) {
    /* Refusing protected media before the write also preserves the track. */
    np_close(a);
    return protect ? 0 : fail("Card insertion failed");
  }
  crc_card_side_t *side = a->card;
  if (protect) {
    for (unsigned i = 0; i < 100 && a->card_busy; i++) sim_advance(a->sim, 10000);
    bool ok = !side->dirty && !a->card_busy;
    np_close(a);
    return ok ? 0 : fail("Protected track was changed or reader stayed busy");
  }

  /* Save after the first physical write by the stock ROM, with the
     rest of the track still in the transport. */
  for (unsigned i = 0; i < 100000 && !side->dirty; i++) sim_advance(a->sim, 1);
  if (!side->dirty || !a->card_busy) return fail("Did not reach a partial track");
  if (!strcmp(argv[2], "power")) {
    if (!sim_set_switch(a->sim, 0, 0) || !sim_set_switch(a->sim, 0, 1))
      return fail("Power switch unavailable");
    sim_advance(a->sim, 1000000);
    bool busy = a->card_busy;
    bool can_insert = np_card_insert(a, NULL, true, false);
    printf("After OFF/ON and 1000000 cycles: busy=%d, new card accepted=%d\n",
           busy, can_insert);
    np_close(a);
    return !busy && can_insert ? 0 : 1;
  }

  /* Wait for the next ROM strobe to the CRC's write port (0x99). */
  act_reg_t *cpu = get_chip_data(sim_get_next_chip(a->sim, NULL));
  unsigned cycle;
  for (cycle = 0; cycle < 100000 && a->card_busy; cycle++) {
    rom_word_t word;
    if (cpu->inst_state == inst_normal &&
        sim_read_rom(a->sim, sim_effective_rom_bank(a->sim, cpu->pc), cpu->pc, &word) &&
        ((word == 01360 && cpu->ram_addr == RAMADDR_CRC_BUFFER_WRITE) ||
         (word == ((9 << 6) | 00050) && (cpu->ram_addr & 0xf0) == 0x90))) break;
    sim_advance(a->sim, 1);
  }
  if (!a->card_busy || cycle == 100000) return fail("No further CRC write observed");
  const char *snapshot = "crc-card-resume.nst";
  if (!np_state_save(a, snapshot)) return fail("Could not save partial track");
  sim_advance(a->sim, 250000);
  if (a->card_busy || a->card_completed != 1) return fail("Control did not finish");
  crc_card_side_t control = *side;
  np_app *b = np_open(argv[1]);
  if (!b || !np_state_restore(b, snapshot)) return fail("Restore failed");
  remove(snapshot);
  printf("Uninterrupted: %u track returned. Resumed: busy=%d, track present=%d\n",
         a->card_completed, b->card_busy, b->card != NULL);
  fflush(stdout);
  sim_advance(b->sim, 250000);
  bool ok = !b->card_busy && b->card_completed == 1 && b->card &&
            !memcmp(control.word, ((crc_card_side_t *)b->card)->word, sizeof control.word);
  np_close(b);
  np_close(a);
  return ok ? 0 : fail("Resumed ROM cannot finish the same track");
}
