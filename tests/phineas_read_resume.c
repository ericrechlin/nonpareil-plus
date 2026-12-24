/* SPDX-License-Identifier: GPL-2.0-or-later */
#include "app.h"
#include "arch.h"
#include "digit_ops.h"
#include "proc_int.h"
#include "proc_nut.h"
#include "phineas.h"
#include "program_loader.h"
#include <stdio.h>
#include <string.h>

int main(int argc, char **argv) {
  if (argc != 2) return 2;
  np_app *a = np_open_for_keyboard(argv[1]);
  if (!a) return 2;
  sim_advance(a->sim, 100000);
  np_script_report report;
  /* Start the clock at 09:00 and spell XEQ TIME. Closing ALPHA dispatches
     the command. Step to the ROM's actual clock read before taking the save. */
  if (np_script_run(a, "keys: #44 9\nxeq: SETIME\nkeys: #32 #4\n",
                    &report) != NP_PROG_OK) return 2;
  for (const char *p = "time"; *p; p++) {
    np_key(a, *p, true);
    sim_advance(a->sim, 1000);
    np_key(a, *p, false);
    sim_advance(a->sim, 5000);
  }
  sim_key(a->sim, 4, true);
  nut_reg_t *cpu = get_chip_data(sim_get_next_chip(a->sim, NULL));
  unsigned cycle;
  for (cycle = 0; cycle < 100000; cycle++) {
    if (cycle == 1000) sim_key(a->sim, 4, false);
    rom_word_t word;
    if (cpu->awake && cpu->inst_state == inst_normal &&
        cpu->pf_addr == PFADDR_PHINEAS && !cpu->ram_exists[cpu->ram_addr] &&
        sim_read_rom(a->sim, cpu->active_bank[cpu->pc / PAGE_SIZE], cpu->pc, &word) &&
        word == 0x038) break;
    sim_advance(a->sim, 1);
  }
  if (cycle == 100000) {
    fprintf(stderr, "No TIME clock read, display=[%s]\n", np_display_text(a));
    return 2;
  }
  sim_key(a->sim, 4, false);
  const char *path = "phineas-read-resume.nst";
  if (!np_state_save(a, path)) return 2;
  np_app *b = np_open_for_keyboard(argv[1]);
  if (!b || !np_state_restore(b, path)) return 2;
  remove(path);
  sim_advance(a->sim, 1);
  sim_advance(b->sim, 1);
  nut_reg_t *restored = get_chip_data(sim_get_next_chip(b->sim, NULL));
  uint64_t live = reg_to_binary(cpu->c, WSIZE);
  uint64_t resumed = reg_to_binary(restored->c, WSIZE);
  printf("Clock read at PC %04x: uninterrupted=%014llx, resumed=%014llx\n",
         cpu->prev_pc, (unsigned long long)live, (unsigned long long)resumed);
  sim_advance(a->sim, 20000);
  sim_advance(b->sim, 20000);
  char control[64];
  snprintf(control, sizeof control, "%s", np_display_text(a));
  printf("TIME uninterrupted=[%s], resumed=[%s]\n", control, np_display_text(b));
  np_close(b);
  np_close(a);
  return !live ? 2 : live != resumed;
}
