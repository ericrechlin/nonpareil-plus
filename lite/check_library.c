/* SPDX-License-Identifier: GPL-2.0-or-later */
#include "../tests/program_model.h"
#include "hp41_listing.h"
#include "hp41_ports.h"
#include "hp41_program.h"
#include "program_loader.h"
#include <stdint.h>
#include <stdlib.h>

static void press(np_app *app, int code, bool host) {
  if (host) np_key(app, code, true);
  else sim_key(app->sim, code, true);
  sim_advance(app->sim, 1000);
  if (host) np_key(app, code, false);
  else sim_key(app->sim, code, false);
  sim_advance(app->sim, 5000);
}

static np_app *calculator(const char *root, const char *model, bool hp41) {
  np_app *app = open_model(root, model);
  if (!app || !hp41) return app;
  if (!strcmp(model, "41c")) {
    char module[4096], error[256];
    snprintf(module, sizeof module, "%s/modules/MEM.MOD", root);
    for (int port = 1; port <= 4; port++) {
      if (np_module_install(app, module, port, error, sizeof error)) continue;
      fprintf(stderr, "%s\n", error);
      np_close(app);
      return NULL;
    }
  }
  sim_advance(app->sim, 50000);
  press(app, 44, false);
  press(app, 32, false);
  press(app, 4, false);
  for (const char *letter = "size"; *letter; letter++) press(app, *letter, true);
  press(app, 4, false);
  sim_advance(app->sim, 20000);
  for (int i = 0; i < 3; i++) press(app, '0', true);
  sim_advance(app->sim, 80000);
  np_hp41_room room;
  if (np_hp41_room_for(app, 0, &room) && room.size == 0) return app;
  fprintf(stderr, "Could not set SIZE 000 on the %s.\n", model);
  np_close(app);
  return NULL;
}

static size_t read_file(const char *path, uint8_t *bytes, size_t capacity) {
  FILE *file = fopen(path, "rb");
  if (!file) return 0;
  size_t length = fread(bytes, 1, capacity - 1, file);
  bool ok = length && feof(file) && !ferror(file);
  fclose(file);
  bytes[length] = 0;
  return ok ? length : 0;
}

static bool load_listing(np_app *app, const char *path, np_prog_report *report) {
  static np_program listing;
  if (!np_program_parse_file(path, &listing, report->message, sizeof report->message))
    return false;
  const np_prog_options options = {.clear = true, .recover = true};
  return np_program_load(app, &listing, &options, report) == NP_PROG_OK;
}

static bool same_ram(sim_t *left, sim_t *right) {
  if (sim_get_max_ram_addr(left) != sim_get_max_ram_addr(right)) return false;
  for (addr_t address = 0; address < sim_get_max_ram_addr(left); address++) {
    uint64_t x, y;
    bool x_exists = sim_read_snapshot_ram(left, address, &x);
    bool y_exists = sim_read_snapshot_ram(right, address, &y);
    if (x_exists != y_exists || (x_exists && x != y)) return false;
  }
  return true;
}

static bool check_hp41(np_app *app, const char *source, const char *compact,
                        char *error, size_t capacity) {
  uint8_t text[65536], original[8192], packed[8192], want[8192], got[8192];
  uint64_t ram[512];
  bool present[512];
  for (addr_t address = 0; address < 512; address++)
    present[address] = sim_read_snapshot_ram(app->sim, address, &ram[address]);
  size_t original_size = read_file(source, text, sizeof text) ?
    np_hp41_assemble((const char *)text, original, sizeof original, error, capacity) : 0;
  size_t packed_size = read_file(compact, packed, sizeof packed);
  if (!original_size || !np_hp41_import_raw_bytes(app, original, original_size))
    return false;
  size_t expected = np_hp41_all_program_bytes(app, want, sizeof want);
  for (addr_t address = 0; address < 512; address++)
    if (present[address]) sim_write_snapshot_ram(app->sim, address, &ram[address]);
  bool imported = packed_size && np_hp41_import_raw_bytes(app, packed, packed_size);
  size_t actual = imported ? np_hp41_all_program_bytes(app, got, sizeof got) : 0;
  for (addr_t address = 0; address < 512; address++)
    if (present[address]) sim_write_snapshot_ram(app->sim, address, &ram[address]);
  return expected && actual == expected && !memcmp(want, got, expected);
}

int main(int argc, char **argv) {
  if (argc != 3) return 2;
  const char *model = argv[2];
  bool hp41 = !strncmp(model, "41", 2);
  np_app *source = calculator(argv[1], model, hp41);
  np_app *packed = hp41 ? NULL : calculator(argv[1], model, false);
  if (!source || (!hp41 && !packed)) return 2;
  unsigned count = 0, errors = 0;
  char line[8192];
  while (fgets(line, sizeof line, stdin)) {
    char *compact = strchr(line, '\t');
    if (!compact) return 2;
    *compact++ = 0;
    compact[strcspn(compact, "\r\n")] = 0;
    static np_prog_report want, got;
    want.message[0] = got.message[0] = 0;
    bool ok;
    if (hp41) {
      ok = check_hp41(source, line, compact, want.message, sizeof want.message);
    } else {
      bool original = load_listing(source, line, &want);
      bool decoded = load_listing(packed, compact, &got);
      ok = original && decoded && !strcmp(want.readback, got.readback) &&
           same_ram(source->sim, packed->sim);
    }
    count++;
    if (ok) continue;
    errors++;
    fprintf(stderr, "HP-%s %s: source [%s], compact [%s]\n", model, line,
            want.message, got.message);
  }
  np_close(source);
  np_close(packed);
  printf("HP-%s: %u of %u programs matched in memory\n", model, count - errors, count);
  return errors || !count;
}
