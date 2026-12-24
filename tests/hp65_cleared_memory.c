/* SPDX-License-Identifier: GPL-2.0-or-later */
/* Observe what a cleared HP-65 program memory holds, on the real ROM.
 *
 * Fresh ROM, W/PRGM mode, f PRGM (clear program memory); then single-step (SST)
 * through all 100 steps and print the program-mode display of each step as the
 * ROM shows it, plus the raw words of the "hp65_program" register. Read-only:
 * physical key events and public register reads; no injection. Used to derive
 * the value of unprinted trailing steps (tools/hp65_manual_pac.py), rather than
 * assuming it.
 *
 * usage: np-hp65-cleared-memory <65.kml>
 */
#include "app.h"
#include <ctype.h>
#include <stdint.h>
#include <stdio.h>

static void key(np_app *a, int code) {
  sim_key(a->sim, code, true); sim_advance(a->sim, 2000);
  sim_key(a->sim, code, false); sim_advance(a->sim, 200000);
}

static chip_t *cpu_of(np_app *a) {
  for (chip_t *c = sim_get_next_chip(a->sim, NULL); c; c = sim_get_next_chip(a->sim, c)) {
    chip_type_t t = sim_get_chip_info(a->sim, c)->type;
    if (t == CHIP_CLASSIC_CTC || t == CHIP_CLASSIC_ARC) return c;
  }
  return NULL;
}

int main(int argc, char **argv) {
  if (argc != 2) return 2;
  np_app *a = np_open(argv[1]);
  if (!a) return 2;
  sim_advance(a->sim, 100000);
  if (!sim_set_switch(a->sim, 1, 1)) return 2;   /* W/PRGM */
  sim_advance(a->sim, 20000);
  key(a, 31); key(a, 44);                         /* f PRGM: clear program memory */
  chip_t *cpu = cpu_of(a);
  int r = cpu ? sim_find_register(a->sim, cpu, (char *)"hp65_program") : -1;
  int rl = cpu ? sim_find_register(a->sim, cpu, (char *)"hp65_length") : -1;
  uint64_t length = 102;
  if (rl >= 0) sim_read_register(a->sim, cpu, rl, 0, &length);
  printf("register hp65_program (%llu slots):", (unsigned long long)length);
  for (int slot = 0; r >= 0 && slot < (int)length; slot++) {
    uint64_t v = 0;
    sim_read_register(a->sim, cpu, r, slot, &v);
    printf(" %llu", (unsigned long long)v);
  }
  printf("\n");
  for (int step = 1; step <= 100; step++) {
    key(a, 25);                                   /* SST */
    char compact[64]; size_t n = 0;
    for (const char *p = np_display_text(a); *p && n + 1 < sizeof compact; ++p)
      if (!isspace((unsigned char)*p) || (n && compact[n-1] != ' ')) compact[n++] = isspace((unsigned char)*p) ? ' ' : *p;
    while (n && compact[n-1] == ' ') --n;
    compact[n] = 0;
    printf("step %03d display [%s]\n", step, compact);
  }
  np_close(a);
  return 0;
}
