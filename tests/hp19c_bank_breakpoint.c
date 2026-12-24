/* SPDX-License-Identifier: GPL-2.0-or-later */
#include "app.h"
#include "arch.h"
#include "digit_ops.h"
#include "proc_int.h"
#include "proc_woodstock.h"
#include <stdio.h>

int main(int argc, char **argv) {
  if (argc != 2) return 2;
  np_app *a = np_open(argv[1]);
  if (!a) return 2;
  act_reg_t *cpu = get_chip_data(sim_get_next_chip(a->sim, NULL));
  /* The 19C's page at octal 06000 is banked by S0. Locate an actual ROM
     fetch whose words differ so a hit in the other bank cannot pass. */
  sim_advance(a->sim, 100000);
  np_key(a, '1', true); sim_advance(a->sim, 1000);
  np_key(a, '1', false); sim_advance(a->sim, 20000);
  sim_set_switch(a->sim, 2, 1); /* TRACE prints the operation mnemonic. */
  for (unsigned i = 0; i < 150000; i++) {
    if (i == 5000) np_key(a, '2', true);
    if (i == 6000) np_key(a, '2', false);
    if (i == 35000) np_key(a, '+', true);
    if (i == 36000) np_key(a, '+', false);
    rom_word_t zero, one;
    if (cpu->inst_state == inst_normal && cpu->s[0] && cpu->pc >= 06000 &&
        sim_read_rom(a->sim, 0, cpu->pc, &zero) &&
        sim_read_rom(a->sim, 1, cpu->pc, &one) && zero != one) {
      unsigned address = cpu->pc;
      sim_set_breakpoint_bank(a->sim, address, 1);
      sim_advance(a->sim, 1);
      bool hit = !sim_running(a->sim) && cpu->pc == address;
      printf("At %04o with S0=1: bank 0 word=%04o, bank 1 word=%04o. "
             "Bank 1 breakpoint hit=%d, next PC=%04o\n",
             address, zero, one, hit, cpu->pc);
      np_close(a);
      return hit ? 0 : 1;
    }
    sim_advance(a->sim, 1);
  }
  fprintf(stderr, "No bank 1 instruction found\n");
  np_close(a);
  return 2;
}
