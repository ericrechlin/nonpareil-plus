/* SPDX-License-Identifier: GPL-2.0-or-later */
/* Build this probe against either library loader. Print the installed memory,
   with its addresses, so a comparison can identify the first difference. */
#include "program_library.h"
#include "program_model.h"
#include "hp41_program.h"
#include "hp41_ports.h"
#include "proc_capricorn.h"
#include <inttypes.h>
#include <stdlib.h>

static void key41(np_app *a, int key) {
  sim_key(a->sim, key, true);
  sim_advance(a->sim, 1000);
  sim_key(a->sim, key, false);
  sim_advance(a->sim, 5000);
}

static bool prepare41(np_app *a, const char *calculators,
                      const np_program_entry *entry, int placement) {
  char modules[sizeof entry->modules], path[4096], error[256];
  snprintf(modules, sizeof modules, "%s", entry->modules);
  char *save;
  int port = 1;
  for (char *module = strtok_r(modules, ",", &save); module; module = strtok_r(NULL, ",", &save)) {
    snprintf(path, sizeof path, "%s/modules/%s", calculators, module);
    int target = !strcmp(module, "CARD-RDR.MOD") ? 4 : port++;
    if (!np_module_install(a, path, target, error, sizeof error)) {
      fprintf(stderr, "%s: %s\n", entry->file, error);
      return false;
    }
  }
  key41(a, 44);  /* ON, dismiss MEMORY LOST */
  key41(a, 32);  /* XEQ "SIZE", then 000 */
  key41(a, 4);
  for (const char *p = "SIZE"; *p; p++) {
    np_key(a, *p, true);
    sim_advance(a->sim, 1000);
    np_key(a, *p, false);
    sim_advance(a->sim, 5000);
  }
  key41(a, 4);
  sim_advance(a->sim, 100000);
  for (int i = 0; i < 3; i++) {
    np_key(a, '0', true);
    sim_advance(a->sim, 1000);
    np_key(a, '0', false);
    sim_advance(a->sim, 5000);
  }
  sim_advance(a->sim, 100000);
  np_hp41_room room;
  if (!np_hp41_room_for(a, 0, &room) || room.size != 0)
    return false;
  /* LBL "Z9", digit 1, END changes the insertion address and label links. */
  static const uint8_t preceding[] = {0xc0, 0x00, 0xf3, 0x00, 'Z', '9', 0x11, 0xc0, 0x00, 0x0d};
  return !placement || np_hp41_import_raw_bytes(a, preceding, sizeof preceding);
}

static bool prepare75(np_app *a) {
  capricorn_reg_t *reg = capricorn_reg(a->sim);
  if (!reg || !reg->rom_ok) return false;
  sim_advance(a->sim, 300000);
  for (const char *p = "12092026120000\r"; *p; p++) {
    capricorn_type(a->sim, (unsigned char)*p);
    for (int i = 0; i < 500 && hp75_key_pending(capricorn_machine(a->sim)); i++)
      sim_advance(a->sim, 1000);
  }
  sim_advance(a->sim, 300000);
  return true;
}

static unsigned word75(hp75_t *machine, unsigned address) {
  return hp75_peek(machine, address) | hp75_peek(machine, address + 1) << 8;
}

static bool dump75(np_app *a, const char *name) {
  hp75_t *machine = capricorn_machine(a->sim);
  char padded[9];
  snprintf(padded, sizeof padded, "%-8.8s", name);
  for (unsigned dir = 0x854a; dir + 18 < 0x10000 && word75(machine, dir); dir += 18) {
    unsigned n = 0;
    while (n < 8 && hp75_peek(machine, dir + 10 + n) == (unsigned char)padded[n]) n++;
    if (n != 8) continue;
    unsigned address = word75(machine, dir), length = word75(machine, dir + 2);
    if (!length || address + length > 0x10000) return false;
    printf("%04x=%04x%04x%02x%02x", dir, address, length,
           hp75_peek(machine, dir + 4), hp75_peek(machine, dir + 5));
    for (unsigned b = 10; b < 18; b++) printf("%02x", hp75_peek(machine, dir + b));
    /* The timestamp is outside the tokenized program and native file data. */
    printf(" date=%04x%04x", word75(machine, dir + 6), word75(machine, dir + 8));
    for (unsigned b = 0; b < length; b++) printf(" %04x=%02x", address + b, hp75_peek(machine, address + b));
    return true;
  }
  return false;
}

static bool dump_ram(np_app *a) {
  unsigned found = 0;
  for (addr_t reg = 0; reg < sim_get_max_ram_addr(a->sim); reg++) {
    uint64_t word;
    if (!sim_read_ram(a->sim, reg, &word)) continue;
    printf("%s%04x=%014" PRIx64, found++ ? " " : "", (unsigned)reg, word);
  }
  return found != 0;
}

int main(int argc, char **argv) {
  if (argc != 5) {
    fprintf(stderr, "usage: %s CALCULATORS MANIFEST SHARD TOTAL\n", argv[0]);
    return 2;
  }
  unsigned shard = strtoul(argv[3], NULL, 10), total = strtoul(argv[4], NULL, 10);
  if (!total || shard >= total) return 2;
  np_program_library *lib = np_program_library_open(argv[2]);
  if (!lib) return 2;
  int failures = 0;
  for (size_t i = shard; i < np_program_library_count(lib); i += total) {
    const np_program_entry *entry = np_program_library_entry(lib, i);
    bool hp41 = np_program_entry_hp41(entry), hp75 = np_program_entry_hp75(entry);
    for (int placement = 0; placement <= hp41; placement++) {
      np_app *a = open_model(argv[1], entry->model);
      np_prog_report report = {0};
      bool started = a && (!hp41 || prepare41(a, argv[1], entry, placement)) &&
                     (!hp75 || prepare75(a));
      bool loaded = started && np_program_library_load(a, lib, i, true, &report) == NP_PROG_OK;
      printf("%zu\t%d\t%s\t%s\t", i, placement, entry->model, entry->file);
      bool captured = loaded && (hp75 ? dump75(a, entry->name) : dump_ram(a));
      if (!captured) {
        printf("FAIL: %s", started ? loaded ? "no stored memory" : report.message : "calculator setup");
        failures++;
      }
      putchar('\n');
      if (a) np_close(a);
    }
  }
  np_program_library_close(lib);
  return failures != 0 || ferror(stdout);
}
