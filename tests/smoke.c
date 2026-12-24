/* SPDX-License-Identifier: GPL-2.0-or-later */
#include "core.h"
static unsigned updates;
static segment_bitmap_t display[15];
static void update(void *ref, int n, segment_bitmap_t *s) {
  updates++;
  for (int i = 0; i < n && i < 15; i++)
    display[i] = s[i];
}
int main(int argc, char **argv) {
  if (argc != 2)
    return 2;
  sim_t *s = sim_init(argv[1], update, NULL);
  sim_reset(s);
  sim_start(s);
  sim_advance(s, 10000);
  sim_key(s, 41, true);
  sim_advance(s, 5000);
  sim_key(s, 41, false);
  sim_advance(s, 10000);
  int keys[] = {35, 38, 36, 39, 40};
  for (unsigned k = 0; k < sizeof(keys) / sizeof(keys[0]); k++) {
    sim_key(s, keys[k], true);
    sim_advance(s, 5000);
    sim_key(s, keys[k], false);
    sim_advance(s, 5000);
  }
  printf("display updates: %u\n", updates);
  for (int i = 0; i < 11; i++)
    printf("%llx ", (unsigned long long)display[i]);
  puts("");
  chip_t *c = sim_get_next_chip(s, NULL);
  for (int r = 0; r < sim_get_reg_count(s, c); r++) {
    uint64_t v;
    sim_read_register(s, c, r, 0, &v);
    printf("%s=%llx\n", sim_get_register_info(s, c, r)->name,
           (unsigned long long)v);
  }
  sim_quit(s);
  return updates ? 0 : 1;
}
