/* SPDX-License-Identifier: GPL-2.0-or-later */
#include "app.h"
#include "arch.h"
#include "digit_ops.h"
#include "proc_int.h"
#include "proc_classic.h"
#include <stdio.h>
#include <string.h>

static void tap(np_app *a, int key) {
  sim_key(a->sim, key, true);
  sim_advance(a->sim, 500);
  sim_key(a->sim, key, false);
  sim_advance(a->sim, 2000);
}

int main(int argc, char **argv) {
  if (argc != 3) return 2;
  bool recall = !strcmp(argv[2], "ram");
  if (!recall && strcmp(argv[2], "key")) return 2;
  np_app *a = np_open(argv[1]);
  if (!a) return 2;
  sim_advance(a->sim, 50000);
  /* For the RAM case on the HP-55: 7 STO 5, CLx, RCL 5. Stop just before the ROM reads R5. */
  int keys[] = {52, 33, 63, 44, 34};
  if (recall)
    for (unsigned i = 0; i < sizeof keys / sizeof keys[0]; i++) tap(a, keys[i]);
  int key = recall ? 63 : 52;
  sim_key(a->sim, key, true);
  classic_cpu_reg_t *cpu = get_chip_data(sim_get_next_chip(a->sim, NULL));
  unsigned cycle;
  for (cycle = 0; cycle < 5000; cycle++) {
    unsigned address = ((cpu->group * 8 + cpu->rom) << 8) | cpu->pc;
    rom_word_t word;
    if (!sim_read_rom(a->sim, 0, address, &word)) return 2;
    if (recall && cpu->ram_addr == 0x15 &&
        cpu->op_fcn[word] == cpu->op_fcn[0x0e8]) break;
    if (!recall && word == 0x0d0) break; /* keys -> ROM address */
    sim_advance(a->sim, 1);
  }
  if (cycle == 5000) { fprintf(stderr, "ROM did not reach the requested instruction\n"); return 2; }
  sim_key(a->sim, key, false);
  const char *path = recall ? "classic-ram-resume.nst" : "classic-key-resume.nst";
  if (!np_state_save(a, path)) return 2;
  np_app *b = np_open(argv[1]);
  if (!b || !np_state_restore(b, path)) return 2;
  remove(path);
  sim_advance(a->sim, 10000);
  sim_advance(b->sim, 10000);
  char control[64];
  snprintf(control, sizeof control, "%s", np_display_text(a));
  const char *resumed = np_display_text(b);
  printf("%s uninterrupted=[%s], resumed=[%s]\n", recall ? "RCL 5" : "Key 7", control, resumed);
  int result = !strchr(control, '7') ? 2 : strcmp(control, resumed) != 0;
  np_close(b);
  np_close(a);
  return result;
}
