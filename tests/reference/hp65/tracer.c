/* SPDX-License-Identifier: GPL-2.0-or-later */
/*
 * Optional native-side differential tracer for HP-65 auditing. Not part
 * of the test suite; compile manually against a configured build tree:
 *
 *   cc -DNP_NATIVE -Isrc -Inative -I<build> tests/reference/hp65/tracer.c \
 *      -o /tmp/hp65-tracer <build>/libnonpareil_core.a -lxml2 -lm
 *   /tmp/hp65-tracer build/all-calculators/65/65.kml keyless 200000
 *   /tmp/hp65-tracer build/all-calculators/65/65.kml keyed 40000
 *   /tmp/hp65-tracer build/all-calculators/65/65.kml syn 2b4 0a8 0
 *
 * "keyless": one "pc=" line per instruction via the debug-trace callback
 * (SIM_DEBUG_TRACE), comparable line-by-line with the Java harness.
 * "keyed": injects 2 ENTER 3 + at instructions 5000/11000/17000/23000
 * (hold 4000, mirroring the Java harness) and dumps the end state.
 * "syn": patches two microcode words at group g rom 0 pc 0x40/0x41 for
 * every group, executes exactly two instructions from the given group,
 * and prints the resulting group/del_grp/rom/del_rom registers.
 */
#include "app.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

static long count;
static np_app *app;
static const char *mode;

struct {
  long at;
  int key;
} sched[] = {{5000, '2'}, {11000, 13}, {17000, '3'}, {23000, '+'}};

static void trace(void *ref, char *msg) {
  (void)ref;
  if (strncmp(msg, "pc=", 3))
    return;
  if (!strcmp(mode, "keyless"))
    printf("C %ld %s", count++, msg);
  if (!strcmp(mode, "keyed")) {
    for (unsigned i = 0; i < sizeof sched / sizeof sched[0]; i++) {
      if (count == sched[i].at)
        np_key(app, sched[i].key, true);
      if (count == sched[i].at + 4000)
        np_key(app, sched[i].key, false);
    }
    count++;
  }
}

static chip_t *cpu_of(np_app *a) {
  for (chip_t *c = sim_get_next_chip(a->sim, NULL); c;
       c = sim_get_next_chip(a->sim, c)) {
    chip_type_t t = sim_get_chip_info(a->sim, c)->type;
    if (t == CHIP_CLASSIC_CTC || t == CHIP_CLASSIC_ARC)
      return c;
  }
  return NULL;
}

static uint64_t reg(np_app *a, chip_t *cpu, const char *n) {
  uint64_t v = 0;
  int r = sim_find_register(a->sim, cpu, (char *)n);
  if (r >= 0)
    sim_read_register(a->sim, cpu, r, 0, &v);
  return v;
}

static bool put(np_app *a, chip_t *cpu, const char *n, uint64_t v) {
  int r = sim_find_register(a->sim, cpu, (char *)n);
  return r >= 0 && sim_write_register(a->sim, cpu, r, 0, &v);
}

int main(int argc, char **argv) {
  if (argc < 3)
    return 2;
  mode = argv[2];
  app = np_open(argv[1]);
  if (!app)
    return 2;
  chip_t *cpu = cpu_of(app);
  sim_advance(app->sim, 100000);
  if (!strcmp(mode, "syn")) {
    if (argc < 5)
      return 2;
    unsigned w0 = strtoul(argv[3], NULL, 16), w1 = strtoul(argv[4], NULL, 16);
    uint64_t start = argc > 5 ? strtoul(argv[5], NULL, 16) : 0;
    sim_stop(app->sim);
    rom_word_t v;
    for (unsigned g = 0; g < 2; g++) {
      v = (rom_word_t)w0;
      sim_write_rom(app->sim, 0, (addr_t)((g << 11) | 0x40), &v);
      v = (rom_word_t)w1;
      sim_write_rom(app->sim, 0, (addr_t)((g << 11) | 0x41), &v);
    }
    put(app, cpu, "group", start);
    put(app, cpu, "rom", 0);
    put(app, cpu, "pc", 0x40);
    put(app, cpu, "del_group", 0);
    put(app, cpu, "del_group_flag", 0);
    put(app, cpu, "del_rom", 0);
    put(app, cpu, "del_rom_flag", 0);
    sim_single_inst(app->sim);
    sim_single_inst(app->sim);
    printf("native %s %s g%llu -> SYN group=%llu del_grp=%llu rom=%llu "
           "del_rom=%llu\n",
           argv[3], argv[4], (unsigned long long)start,
           (unsigned long long)reg(app, cpu, "group"),
           (unsigned long long)reg(app, cpu, "del_group"),
           (unsigned long long)reg(app, cpu, "rom"),
           (unsigned long long)reg(app, cpu, "del_rom"));
    np_close(app);
    return 0;
  }
  long limit = argc > 3 ? atol(argv[3]) : 200000;
  sim_init_debug_trace_callback(app->sim, trace, NULL);
  sim_set_debug_flag(app->sim, SIM_DEBUG_TRACE, true);
  sim_reset(app->sim);
  while (count < limit)
    sim_advance(app->sim, 1);
  if (!strcmp(mode, "keyed")) {
    printf("DUMP a=%014llX b=%014llX c=%014llX d=%014llX e=%014llX "
           "f=%014llX m=%014llX\n",
           (unsigned long long)reg(app, cpu, "a"),
           (unsigned long long)reg(app, cpu, "b"),
           (unsigned long long)reg(app, cpu, "c"),
           (unsigned long long)reg(app, cpu, "d"),
           (unsigned long long)reg(app, cpu, "e"),
           (unsigned long long)reg(app, cpu, "f"),
           (unsigned long long)reg(app, cpu, "m"));
    printf("RAM");
    for (addr_t r = 0; r < 16; r++) {
      uint64_t v = 0;
      sim_read_ram(app->sim, r, &v);
      printf(" %014llX", (unsigned long long)v);
    }
    printf("\nMEM");
    int rp = sim_find_register(app->sim, cpu, (char *)"hp65_program");
    if (rp >= 0) {
      const reg_info_t *info = sim_get_register_info(app->sim, cpu, rp);
      for (int i = 0; i < info->array_element_count; i++) {
        uint64_t v = 0;
        sim_read_register(app->sim, cpu, rp, i, &v);
        printf(",%llu", (unsigned long long)v);
      }
    }
    printf("\n");
  }
  np_close(app);
  return 0;
}
