/* SPDX-License-Identifier: GPL-2.0-or-later */
#include "app.h"
#include "breakpoint.h"
#include "debug_record.h"
#include "firmware.h"
#include "hp41_program.h"
#include "keymap.h"
#include "program_loader.h"
#include <stdio.h>
#include <string.h>

#define CHECK(x) do { if (!(x)) { fprintf(stderr, "%s line %d: %s\n", model, __LINE__, #x); return 1; } } while (0)

int main(int argc, char **argv) {
  if (argc < 2) return 2;
  np_app *a = np_open(argv[1]);
  if (!a) return 2;
  const char *model = a->kml->model;
  if (argc == 3) CHECK(np_firmware_select(a, argv[2]));
  sim_t *sim = a->sim;
  sim_advance(sim, 300000);
  int limit = sim_debug_user_step_limit(sim);
  printf("%s %s steps %d\n", model, np_firmware_current(a), limit);
  CHECK(limit >= 3);
  CHECK(!sim_debug_user_step_set(sim, limit + 1, true));
  CHECK(sim_debug_user_step_set(sim, 3, true));
  CHECK(sim_debug_user_step_set(sim, 2, true));
  sim_debug_record *r = sim_record_current(sim);
  CHECK(r && r->steps[0].number == 2 && r->step_count == 2);
  r->steps[0].enabled = false;

  char script[256], text[256], error[256];
  static np_script_report report;
  bool hp41 = !strncmp(model, "41", 2);
  bool voyager = !strcmp(model, "15c");
  bool topcat = !strcmp(model, "67") || !strcmp(model, "97");
  int run = 0;
  if (hp41) {
    snprintf(script, sizeof script, "model: %s\nkeys: 1\n", model);
    np_script_run(a, script, &report);
    /* LBL "TST", grouped number 12, ENTER, 3, +, END. */
    uint8_t bytes[] = {0xc0,0,0xf4,0,'T','S','T',0x11,0x12,0x83,0x13,0x40,0xc0,0,0x0d};
    CHECK(np_hp41_import_raw_bytes(a, bytes, sizeof bytes));
    snprintf(script, sizeof script, "model: %s\nxeq: TST\nwait: 1\n", model);
  } else {
    const np_keymap_layout *layout = np_keymap_find(model);
    int enter = 0;
    for (int i = 0; i < layout->count; i++) {
      if (!strcmp(layout->keys[i].legend, "R/S")) run = layout->keys[i].code;
      if (strstr(layout->keys[i].legend, "ENTER")) enter = layout->keys[i].code;
    }
    CHECK(run && enter);
    char second[48];
    snprintf(second, sizeof second, "ENTER  %d", enter);
    if (voyager) strcpy(second, "STO + .0  44 40 .0");
    snprintf(text, sizeof text, "model: %s\n1  1  1\n2  %s\n3  2  2\n4  R/S  %d\n", model, second, run);
    static np_program program;
    static np_prog_report load;
    CHECK(np_program_parse(text, &program, error, sizeof error));
    CHECK(np_program_load(a, &program, NULL, &load) == NP_PROG_OK);
    if (voyager) {
      snprintf(script, sizeof script, "model: %s\nkeys: GTO CHS 0 0 0\nwait: 1\n", model);
      np_script_run(a, script, &report);
    }
  }
  CHECK(sim_running(sim)); /* Loading and listing never triggered a user breakpoint. */
  if (hp41) np_script_run(a, script, &report);
  else {
    sim_key(sim, run, true);
    sim_advance(sim, 2000);
    sim_key(sim, run, false);
    sim_advance(sim, 100000);
  }
  addr_t pc;
  CHECK(np_debug_pc(a, &pc));
  printf("stop at %04X\n", pc);
  CHECK(!sim_running(sim) && sim_breakpoint_matches_current(sim));
  uint64_t pointer;
  if (hp41) {
    CHECK((pc == 0x128 || pc == 0x131) && sim_read_ram(sim, 12, &pointer));
    uint64_t word;
    CHECK(sim_read_ram(sim, pointer & 0xfff, &word));
    CHECK(((word >> (8 * ((pointer >> 12) & 15))) & 255) == 0x83);
  } else if (voyager) {
    CHECK((pc == 0x82c || pc == 0xd4f) && sim_read_ram(sim, 23, &pointer));
    CHECK((pointer & 0xfff) == 0x4ff); /* step two occupies two bytes */
  } else if (topcat) {
    CHECK(pc == (!strcmp(model, "67") ? 00355 : 00340));
    CHECK(sim_read_ram(sim, 0x3d, &pointer) && (pointer & 0xfff) == 0x42f);
  } else {
    chip_t *cpu = sim_get_next_chip(sim, NULL);
    CHECK(pc == 01757 && sim_read_register(sim, cpu, sim_find_register(sim, cpu, "m1"), 0, &pointer));
    CHECK(((pointer >> 12) & 255) == 3);
  }
  CHECK(sim_debug_user_step_set(sim, 3, false));
  CHECK(!sim_breakpoint_matches_current(sim) && r->step_count == 1);
  np_close(a);
  return 0;
}
