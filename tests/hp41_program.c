/* SPDX-License-Identifier: GPL-2.0-or-later */
#include "app.h"
#include <stdlib.h>
#include "hp41_program.h"
#include "program_loader.h"
#include <string.h>
#include <string.h>
#define CHECK(x)                                                               \
  do {                                                                         \
    if (!(x)) {                                                                \
      fprintf(stderr, "RAW test line %d: %s\n", __LINE__, #x);                 \
      np_close(a);                                                             \
      return 1;                                                                \
    }                                                                          \
  } while (0)
static void press(np_app *a, int k) {
  np_key(a, k, true);
  sim_advance(a->sim, 1000);
  np_key(a, k, false);
  sim_advance(a->sim, 5000);
}
static void physical(np_app *a, int k) {
  sim_key(a->sim, k, true);
  sim_advance(a->sim, 1000);
  sim_key(a->sim, k, false);
  sim_advance(a->sim, 5000);
}
static bool run(np_app *a) {
  physical(a, 32);
  physical(a, 4);
  for (const char *p = "NpTeSt"; *p; p++)
    press(a, *p);
  physical(a, 4);
  sim_advance(a->sim, 100000);
  for (int i = 0; i < 12; i++)
    if ((a->display[i] & 0x3fff) == 0x88d)
      return true;
  for (int i = 0; i < 12; i++)
    fprintf(stderr, "%llx ", (unsigned long long)a->display[i]);
  return false;
}
/* ---- RAW classification: native / foreign / invalid, V41 R9O heuristics */
#define REQUIRE(x)                                                             \
  do {                                                                         \
    if (!(x)) {                                                                \
      fprintf(stderr, "RAW classification line %d: %s\n", __LINE__, #x);       \
      return 1;                                                                \
    }                                                                          \
  } while (0)
static np_app *a_global;
static int write_file(const char *name, const void *data, size_t n) {
  FILE *f = fopen(name, "wb");
  REQUIRE(f);
  REQUIRE(fwrite(data, 1, n, f) == n);
  fclose(f);
  return 0;
}
static bool probe_of(const char *name, np_raw_info *info) {
  if (!np_hp41_raw_probe(a_global, name, info)) {
    fprintf(stderr, "probe failed for %s\n", name);
    return false;
  }
  return true;
}
static int classification_tests(np_app *a) {
  a_global = a;
  /* Native baseline: the executable fixture from the import tests above. */
  const unsigned char native_code[] = {0xc0, 0,    0xf7, 0,   'N',  'P',
                                       'T',  'E',  'S',  'T', 0x12, 0x83,
                                       0x13, 0x40, 0xc0, 0,   0x0d};
  write_file("class-native.raw", native_code, sizeof native_code);
  np_raw_info info;
  REQUIRE(probe_of("class-native.raw", &info));
  REQUIRE(info.kind == NP_RAW_NATIVE);
  REQUIRE(info.all_offsets_zero && info.packed_numbers);
  REQUIRE(info.program_bytes == sizeof native_code);
  REQUIRE(info.missing_registers == 0);

  /* Foreign by HP42S traits: zero offsets, NULL after a number run and a
   * NULL not sandwiched between numbers. */
  const unsigned char foreign_traits[] = {0xc0, 0,    0xf3, 0,   'A', 'B',
                                          0x10, 0x00, 0x40, 0xc0, 0,    0x0d};
  write_file("class-foreign.raw", foreign_traits, sizeof foreign_traits);
  REQUIRE(probe_of("class-foreign.raw", &info));
  REQUIRE(info.kind == NP_RAW_FOREIGN);
  REQUIRE(info.all_offsets_zero && info.null_after_number &&
          !info.packed_numbers);
  REQUIRE(np_hp41_import_raw(a, "class-foreign.raw"));
  np_program_info items[8];
  size_t count = np_hp41_programs(a, items, 8);
  REQUIRE(count >= 1);
  bool found_ab = false;
  for (size_t i = 0; i < count; i++)
    found_ab = found_ab || !strcmp(items[i].name, "AB");
  REQUIRE(found_ab);

  /* Foreign by a calculated offset that misses its global label: this is
   * exactly what import-time normalization repairs, never INVALID. */
  unsigned char foreign_offset[sizeof native_code];
  memcpy(foreign_offset, native_code, sizeof native_code);
  foreign_offset[15] = 0x08; /* C0 08 0d: END offset lands before the file */
  write_file("class-offset.raw", foreign_offset, sizeof foreign_offset);
  REQUIRE(probe_of("class-offset.raw", &info));
  REQUIRE(info.kind == NP_RAW_FOREIGN);
  REQUIRE(!info.hp41_offsets && !info.all_offsets_zero);
  REQUIRE(np_hp41_import_raw(a, "class-offset.raw"));

  /* Invalid: label text that never reaches any GLOBAL END. */
  const unsigned char no_end[] = {0xf2, 0x01, 0x02, 0x03};
  write_file("class-noend.raw", no_end, sizeof no_end);
  REQUIRE(probe_of("class-noend.raw", &info));
  REQUIRE(info.kind == NP_RAW_INVALID && info.program_bytes == 0);
  REQUIRE(!np_hp41_import_raw(a, "class-noend.raw"));
  REQUIRE(probe_of("class-absent.raw", &info)); /* never written: unreadable */
  REQUIRE(info.kind == NP_RAW_INVALID && info.program_bytes == 0);

  /* Oversized-but-decodable program reports the register shortfall and is
   * declined by the importer, preserving calculator memory. */
  unsigned char huge[8003];
  memset(huge, 0, sizeof huge);
  huge[8000] = 0xc0;
  huge[8001] = 0;
  huge[8002] = 0x0d;
  write_file("class-huge.raw", huge, sizeof huge);
  REQUIRE(probe_of("class-huge.raw", &info));
  REQUIRE(info.kind != NP_RAW_INVALID);
  REQUIRE(info.missing_registers > 0);
  REQUIRE(!np_hp41_import_raw(a, "class-huge.raw"));
  remove("class-native.raw");
  remove("class-foreign.raw");
  remove("class-offset.raw");
  remove("class-noend.raw");
  remove("class-huge.raw");
  return 0;
}


int main(int argc, char **argv) {
  if (argc != 2)
    return 2;
  np_app *a = np_open(argv[1]);
  if (!a)
    return 1;
  sim_advance(a->sim, 100000);
  press(a, 8);
  const unsigned char code[] = {0xc0, 0,    0xf7, 0,   'N',  'P',
                                'T',  'E',  'S',  'T', 0x12, 0x83,
                                0x13, 0x40, 0xc0, 0,   0x0d};
  FILE *f = fopen("program-test.raw", "wb");
  CHECK(f);
  CHECK(fwrite(code, 1, sizeof code, f) == sizeof code);
  fclose(f);
  CHECK(np_hp41_import_raw(a, "program-test.raw"));
  CHECK(run(a));
  char ram[65536];
  np_memory_debug(a, ram, sizeof ram);
  CHECK(strstr(ram, "X  5.000000000e+00"));
  np_program_info items[8];
  CHECK(np_hp41_programs(a, items, 8) == 1);
  CHECK(!strcmp(items[0].name, "NPTEST"));
  unsigned char second[sizeof code];
  memcpy(second, code, sizeof code);
  second[4] = '2';
  second[12] = 0x16; /* second listing computes 2 + 6 */
  f = fopen("second.raw", "wb");
  CHECK(f);
  CHECK(fwrite(second, 1, sizeof second, f) == sizeof second);
  fclose(f);
  CHECK(np_hp41_import_raw(a, "second.raw"));
  static np_script_report report;
  CHECK(np_script_run(a, "keys: R/S => 8.0000\n", &report) == NP_PROG_OK);
  CHECK(np_script_run(a, "keys: 0\nxeq: 2PTEST => 8.0000\n", &report) == NP_PROG_OK);
  remove("second.raw");
  CHECK(np_hp41_programs(a, items, 8) == 2);
  size_t selected = strcmp(items[0].name, "NPTEST") ? 1 : 0;
  CHECK(!strcmp(items[selected].name, "NPTEST"));
  CHECK(np_hp41_export_program(a, "selected.raw", selected));
  CHECK(!np_hp41_export_program(a, "invalid-selection.raw", 99));
  CHECK(np_hp41_export_raw(a, "export-test.raw"));
  np_close(a);
  a = np_open(argv[1]);
  CHECK(a);
  sim_advance(a->sim, 100000);
  press(a, 8);
  CHECK(np_hp41_import_raw(a, "export-test.raw"));
  CHECK(np_hp41_programs(a, items, 8) == 2);
  CHECK(run(a));
  np_close(a);
  a = np_open(argv[1]);
  CHECK(a);
  sim_advance(a->sim, 100000);
  press(a, 8);
  CHECK(np_hp41_import_raw(a, "selected.raw"));
  CHECK(np_hp41_programs(a, items, 8) == 1);
  CHECK(!strcmp(items[0].name, "NPTEST"));
  remove("selected.raw");
  CHECK(run(a));
  uint64_t original_x = 0, after_x = 0;
  CHECK(sim_read_ram(a->sim, 3, &original_x));
  FILE *bad = fopen("invalid-test.d41", "wb");
  CHECK(bad);
  fputs("DM41\n3ff  00000000000000  00000000000000  00000000000000  "
        "00000000000000\n",
        bad);
  fclose(bad);
  CHECK(!np_hp41_import_dump(a, "invalid-test.d41"));
  CHECK(sim_read_ram(a->sim, 3, &after_x));
  CHECK(original_x == after_x);
  remove("invalid-test.d41");
  CHECK(np_hp41_export_dump(a, "program-test.d41"));
  np_close(a);
  a = np_open(argv[1]);
  CHECK(a);
  sim_advance(a->sim, 100000);
  CHECK(np_hp41_import_dump(a, "program-test.d41"));
  sim_advance(a->sim, 100000);
  physical(a, 1);
  sim_advance(a->sim, 100000);
  CHECK(run(a));
  CHECK(classification_tests(a) == 0);
  remove("program-test.d41");
  remove("program-test.raw");
  remove("export-test.raw");
  np_close(a);
  return 0;
}
