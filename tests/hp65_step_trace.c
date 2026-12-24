/* SPDX-License-Identifier: GPL-2.0-or-later */
/* Trace HP-65 program-step execution on the real ROM while a scenario runs.
 *
 * The HP-65 controller keeps a main pointer marker (code 61) among the 100
 * program words in the "hp65_program" register; it moves as the ROM steps
 * through the program. This driver runs the same scenario format as
 * hp65_pac_examples.c (card / keys / wait / expect lines; expect lines are
 * reported, not enforced) and, while advancing the simulator in small slices,
 * samples the marker. For every scenario line it prints the program step
 * numbers (1-based: the step about to execute = words before the marker + 1)
 * that the pointer occupied, plus the display afterwards.
 * Read-only observation through the public register interface; no injection.
 */
#include "app.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <ctype.h>

static chip_t *cpu_of(np_app *a) {
  for (chip_t *c = sim_get_next_chip(a->sim, NULL); c; c = sim_get_next_chip(a->sim, c)) {
    chip_type_t t = sim_get_chip_info(a->sim, c)->type;
    if (t == CHIP_CLASSIC_CTC || t == CHIP_CLASSIC_ARC) return c;
  }
  return NULL;
}

/* Returns the 1-based step at the main pointer, or 0 if not determinable. */
static int pointer_step(np_app *a) {
  chip_t *cpu = cpu_of(a);
  int r = cpu ? sim_find_register(a->sim, cpu, (char *)"hp65_program") : -1;
  int rl = cpu ? sim_find_register(a->sim, cpu, (char *)"hp65_length") : -1;
  if (r < 0) return 0;
  uint64_t length = 102;
  if (rl >= 0) sim_read_register(a->sim, cpu, rl, 0, &length);
  int words = 0;
  for (int slot = 1; slot < (int)length; slot++) {
    uint64_t v = 0;
    if (!sim_read_register(a->sim, cpu, r, slot, &v)) return 0;
    if (v == 61) return words + 1;
    if (v == 57) continue;
    words++;
  }
  return 0;
}

static unsigned char seen[102];

static void advance(np_app *a, unsigned long cycles) {
  while (cycles) {
    unsigned long slice = cycles < 64 ? cycles : 64;
    sim_advance(a->sim, slice);
    cycles -= slice;
    int s = pointer_step(a);
    if (s > 0 && s <= 101) seen[s] = 1;
  }
}

int main(int argc, char **argv) {
  if (argc != 3) return 2;
  np_app *a = np_open(argv[1]);
  FILE *f = fopen(argv[2], "r");
  if (!a || !f) return 2;
  advance(a, 100000);
  char line[1024]; unsigned lineno = 0;
  while (fgets(line, sizeof line, f)) {
    lineno++; line[strcspn(line, "\r\n")] = 0;
    if (!line[0] || line[0] == '#') continue;
    memset(seen, 0, sizeof seen);
    if (!strncmp(line, "card ", 5)) {
      if (!np_card_insert(a, line + 5, false, false)) { fprintf(stderr, "card failed\n"); return 1; }
      advance(a, 20000);
      printf("line %u: card %s\n", lineno, line + 5);
      continue;
    } else if (!strncmp(line, "keys ", 5)) {
      char *p = line + 5, *end;
      while (*p) {
        long key = strtol(p, &end, 10);
        if (p == end) return 2;
        sim_key(a->sim, key, true); advance(a, 2000);
        sim_key(a->sim, key, false); advance(a, 200000);
        p = end; while (isspace((unsigned char)*p)) p++;
      }
    } else if (!strncmp(line, "wait ", 5)) {
      advance(a, strtoul(line + 5, NULL, 10));
    } else if (!strncmp(line, "expect ", 7)) {
      const char *s = np_display_text(a); char compact[128]; unsigned n = 0;
      for (; *s && n < sizeof compact - 1; s++) if (!isspace((unsigned char)*s)) compact[n++] = *s;
      compact[n] = 0;
      printf("line %u: expect %s display %s\n", lineno, line + 7, compact);
      continue;
    } else continue;
    printf("line %u: %s | steps:", lineno, line);
    for (int s = 1; s <= 101; s++) if (seen[s]) printf(" %d", s);
    printf("\n");
  }
  fclose(f); np_close(a);
  return 0;
}
