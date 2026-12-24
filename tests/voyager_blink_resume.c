/* SPDX-License-Identifier: GPL-2.0-or-later */
#include "app.h"
#include <stdio.h>
#include <string.h>

static void tap(np_app *a, int key) {
  sim_key(a->sim, key, true);
  sim_advance(a->sim, 1000);
  sim_key(a->sim, key, false);
  sim_advance(a->sim, 5000);
}

static bool lit(np_app *a) {
  for (unsigned i = 0; i < 15; i++)
    if (a->display[i]) return true;
  return false;
}

int main(int argc, char **argv) {
  if (argc != 2) return 2;
  np_app *a = np_open(argv[1]);
  if (!a) return 2;
  sim_advance(a->sim, 50000);
  if (!lit(a)) tap(a, 41); /* ON */
  /* Overflow on the stock HP-15C: 9 EEX 99 ENTER 2 multiply. */
  int keys[] = {35, 19, 26, 19, 19, 36, 38, 20};
  for (unsigned i = 0; i < sizeof keys / sizeof keys[0]; i++) tap(a, keys[i]);
  chip_t *lcd = sim_find_chip(a->sim, "Voyager LCD", 0);
  int r = lcd ? sim_find_register(a->sim, lcd, "blink") : -1;
  uint64_t blink = 0;
  if (r < 0 || !sim_read_register(a->sim, lcd, r, 0, &blink) || !blink) {
    fprintf(stderr, "ROM did not start blinking: [%s]\n", np_display_text(a));
    return 2;
  }
  const char *path = "voyager-blink-resume.nst";
  if (!np_state_save(a, path)) return 2;
  np_app *b = np_open(argv[1]);
  if (!b || !np_state_restore(b, path)) return 2;
  remove(path);
  unsigned live_lit = 0, resumed_lit = 0;
  /* Four full blink periods, observing every refresh. */
  for (unsigned i = 0; i < 1200; i++) {
    sim_advance(a->sim, 16);
    sim_advance(b->sim, 16);
    live_lit += lit(a);
    resumed_lit += lit(b);
  }
  printf("Lit LCD samples out of 1200: uninterrupted=%u, resumed=%u\n",
         live_lit, resumed_lit);
  np_close(b);
  np_close(a);
  if (!live_lit || live_lit == 1200) return 2;
  return !resumed_lit || resumed_lit == 1200;
}
