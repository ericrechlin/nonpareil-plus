/* SPDX-License-Identifier: GPL-2.0-or-later */
/* Run each case in its own scratch directory. Uses only prepared assets. */
#include "test_model_face.h"
#include "firmware.h"
#include "hp41_ports.h"
#include "magcard.h"
#include <errno.h>
#include <signal.h>
#include <stdlib.h>
#include <string.h>
#include <sys/resource.h>
#include <sys/stat.h>

#define REQUIRE(test) do { if (!(test)) { \
  fprintf(stderr, "Fixture failed at line %d: %s\n", __LINE__, #test); exit(2); \
} } while (0)

static const unsigned char program[] = {0x12, 0x83, 0x13, 0x40, 0xc0, 0, 0x0d};

static np_app *open_model(const char *assets, const char *model) {
  char path[4096];
  REQUIRE(snprintf(path, sizeof path, "%s/%s" NP_TEST_MODEL_SUFFIX "/%s.kml", assets, model, model) < (int)sizeof path);
  np_app *a = np_open(path);
  REQUIRE(a);
  sim_advance(a->sim, 100000);
  return a;
}

static bool mixed_memory(np_app *a, const char *assets) {
  /* Import a real dump of the starting calculator, adding a row in the first
     expansion range. Then plug a physical 82181A into the second column. */
  REQUIRE(np_hp41_export_dump(a, "memory.d41"));
  FILE *f = fopen("memory.d41", "ab");
  REQUIRE(f && fputs("200 00000000000000 00000000000017 00000000000000 00000000000000\n", f) >= 0);
  REQUIRE(!fclose(f) && np_hp41_import_dump(a, "memory.d41"));
  char path[4096], why[256];
  REQUIRE(snprintf(path, sizeof path, "%s/modules/EXT-MEM.MOD", assets) < (int)sizeof path);
  REQUIRE(np_module_install(a, path, 2, why, sizeof why));
  uint64_t word = 0x23;
  REQUIRE(sim_write_ram(a->sim, 0x301, &word));
  REQUIRE(sim_read_ram(a->sim, 0x201, &word) && word == 0x17);
  REQUIRE(np_state_save(a, "memory.nst"));
  np_app *fresh = open_model(assets, "41cx");
  bool loaded = np_state_restore(fresh, "memory.nst");
  printf("CX with DM41 RAM at 201 and 82181A RAM at 301: save=1 restore=%d\n", loaded);
  bool intact = loaded && sim_read_ram(fresh->sim, 0x301, &word) && word == 0x23 &&
                sim_read_ram(fresh->sim, 0x201, &word) && word == 0x17;
  np_close(fresh);
  return intact;
}

static void copy_module(const char *assets, const char *name, const char *dest) {
  char path[4096];
  REQUIRE(snprintf(path, sizeof path, "%s/modules/%s", assets, name) < (int)sizeof path);
  FILE *source = fopen(path, "rb");
  FILE *target = fopen(dest, "wb");
  REQUIRE(source && target);
  char data[4096];
  size_t n;
  while ((n = fread(data, 1, sizeof data, source)))
    REQUIRE(fwrite(data, 1, n, target) == n);
  REQUIRE(!ferror(source) && !fclose(source) && !fclose(target));
}

static bool relocated_module(np_app *a, const char *assets) {
  REQUIRE(!mkdir("bundle", 0700) || errno == EEXIST);
  copy_module(assets, "MATH.MOD", "pac.mod");
  char why[256];
  REQUIRE(np_module_install(a, "pac.mod", 1, why, sizeof why));
  REQUIRE(np_state_save(a, "bundle/session.nst"));
  char before[128];
  plugin_module_t *installed = plugin_module_get_by_port(a->sim, 1);
  REQUIRE(installed);
  snprintf(before, sizeof before, "%s", plugin_module_get_name(installed));
  REQUIRE(!rename("pac.mod", "bundle/pac.mod"));
  REQUIRE(np_state_restore(a, "bundle/session.nst"));
  copy_module(assets, "FINANCE.MOD", "pac.mod");
  bool loaded = np_state_restore(a, "bundle/session.nst");
  installed = plugin_module_get_by_port(a->sim, 1);
  REQUIRE(installed);
  const char *after = plugin_module_get_name(installed);
  printf("Relocated state: saved=%s restored=%s success=%d\n",
         before, after, loaded);
  return !loaded || !strcmp(before, after);
}

static void reg_write(np_app *a, char *name, uint64_t value) {
  chip_t *cpu = sim_get_next_chip(a->sim, NULL);
  int reg = sim_find_register(a->sim, cpu, name);
  REQUIRE(reg >= 0 && sim_write_register(a->sim, cpu, reg, 0, &value));
}

static uint64_t reg_read(np_app *a, char *name) {
  uint64_t value = 0;
  chip_t *cpu = sim_get_next_chip(a->sim, NULL);
  int reg = sim_find_register(a->sim, cpu, name);
  REQUIRE(reg >= 0 && sim_read_register(a->sim, cpu, reg, 0, &value));
  return value;
}

static bool classic_recall(np_app *a) {
  /* HP-55 ROM routine r0 (ncd/55/55.asm): C -> data address, NOP, data -> C.
     Enter it at the first instruction using the same registers as the debugger. */
  unsigned pc = 0;
  for (; pc + 2 < (unsigned)sim_get_max_rom_addr(a->sim); pc++) {
    rom_word_t x, y, z;
    if (sim_read_rom(a->sim, 0, pc, &x) && x == 0x270 &&
        sim_read_rom(a->sim, 0, pc + 1, &y) && y == 0 &&
        sim_read_rom(a->sim, 0, pc + 2, &z) && (z & 0xef) == 0xe8) break;
  }
  REQUIRE(pc + 2 < (unsigned)sim_get_max_rom_addr(a->sim));
  reg_write(a, "group", pc >> 11);
  reg_write(a, "rom", (pc >> 8) & 7);
  reg_write(a, "pc", pc & 255);
  reg_write(a, "del_rom_flag", 0);
  reg_write(a, "del_group_flag", 0);
  reg_write(a, "c", UINT64_C(3) << 48);
  uint64_t zero_word = 1, selected_word = 7;
  REQUIRE(sim_write_ram(a->sim, 0, &zero_word) && sim_write_ram(a->sim, 3, &selected_word));
  sim_advance(a->sim, 1);
  REQUIRE(np_state_save(a, "recall.nst"));
  sim_advance(a->sim, 2);
  uint64_t uninterrupted = reg_read(a, "c");
  REQUIRE(uninterrupted == selected_word);
  REQUIRE(np_state_restore(a, "recall.nst"));
  sim_advance(a->sim, 2);
  uint64_t restored = reg_read(a, "c");
  printf("HP-55 recall of register 3: uninterrupted=%llu restored=%llu\n",
         (unsigned long long)uninterrupted, (unsigned long long)restored);
  return restored == uninterrupted;
}

static bool busy_card(np_app *a, const char *assets) {
  REQUIRE(sim_set_switch(a->sim, 1, 0)); /* HP-67 W/PRGM */
  sim_advance(a->sim, 10000);
  REQUIRE(np_card_insert(a, NULL, true, false) && a->card_busy);
  bool saved = np_state_save(a, "writing.nst");
  if (!saved) return true; /* Refusing to checkpoint a transfer is safe. */
  for (int i = 0; a->card_busy && i < 100; i++) sim_advance(a->sim, 10000);
  REQUIRE(a->card_completed == 1 && np_card_save(a, "uninterrupted.xml"));
  np_app *resumed = open_model(assets, "67");
  REQUIRE(np_state_restore(resumed, "writing.nst"));
  for (int i = 0; i < 100; i++) sim_advance(resumed->sim, 10000);
  bool exported = np_card_save(resumed, "resumed.xml");
  printf("HP-67 save during recording: saved=1 uninterrupted card=1 resumed card=%d\n", exported);
  np_close(resumed);
  if (!exported) return false;
  crc_card_side_t original, restored;
  return np_magcard_read("uninterrupted.xml", false, &original) &&
         np_magcard_read("resumed.xml", false, &restored) &&
         !memcmp(original.word, restored.word, sizeof original.word);
}

static bool raw_extension(np_app *a) {
  REQUIRE(np_write_file_atomic("ADDER.RAW", program, sizeof program));
  const char explicit_name[] = "$MODULE NUT-CX\n$GET ADDER.RAW\n";
  const char implicit_name[] = "$MODULE NUT-CX\n$GET ADDER\n";
  REQUIRE(np_write_file_atomic("program.lod", explicit_name, strlen(explicit_name)));
  REQUIRE(np_hp41_import_lod(a, "program.lod") && np_hp41_programs(a, NULL, 0) == 1);
  REQUIRE(np_write_file_atomic("program.lod", implicit_name, strlen(implicit_name)));
  bool loaded = np_hp41_import_lod(a, "program.lod");
  printf("V41 with ADDER.RAW beside the LOD: explicit extension=1 implicit extension=%d\n", loaded);
  return loaded && np_hp41_programs(a, NULL, 0) == 1;
}

static unsigned fi_word(np_app *a) {
  REQUIRE(np_hp41_export_lod(a, "flags-out.lod"));
  FILE *f = fopen("flags-out.lod", "rb");
  REQUIRE(f);
  char line[256];
  unsigned fi = 0;
  while (fgets(line, sizeof line, f))
    if (sscanf(line, ":FI_REG %x", &fi) == 1) { REQUIRE(!fclose(f)); return fi; }
  REQUIRE(0);
  return 0;
}

static bool native_flags(np_app *a) {
  const char config[] = "$MODULE NUT-CV\n:FI_REG 0001\n";
  REQUIRE(np_write_file_atomic("flags.lod", config, strlen(config)));
  REQUIRE(np_hp41_import_lod(a, "flags.lod") && fi_word(a) == 1);
  REQUIRE(np_state_save(a, "flags.nst") && np_state_restore(a, "flags.nst"));
  unsigned restored = fi_word(a);
  printf("HP-41 FI register: before native save=0001 after restore=%04x\n", restored);
  return restored == 1;
}

static bool firmware_header(np_app *a) {
  REQUIRE(np_firmware_select(a, "15c-ce") && np_state_save(a, "ce.nst"));
  REQUIRE(np_firmware_select(a, "15c") && np_state_restore(a, "ce.nst"));
  REQUIRE(!strcmp(np_firmware_current(a), "15c-ce"));
  FILE *f = fopen("ce.nst", "rb");
  REQUIRE(f);
  FILE *copy = fopen("ce-quoted.nst", "wb");
  REQUIRE(copy);
  char line[8192];
  while (fgets(line, sizeof line, f)) {
    if (strstr(line, "<state ")) {
      char *start = strstr(line, " ncd=\"");
      REQUIRE(start);
      char *end = strchr(start + 6, '"');
      REQUIRE(end);
      start[5] = *end = '\'';
    }
    REQUIRE(fputs(line, copy) >= 0);
  }
  REQUIRE(!ferror(f) && !fclose(f) && !fclose(copy));
  REQUIRE(np_state_restore(a, "ce-quoted.nst"));
  REQUIRE(np_firmware_select(a, "15c"));
  bool loaded = np_state_restore(a, "ce-quoted.nst");
  printf("Single-quoted CE state: restore on CE=1 restore on original 15C=%d\n", loaded);
  bool quoted = loaded && !strcmp(np_firmware_current(a), "15c-ce");
  /* compressed, as the original Nonpareil wrote its files */
  REQUIRE(!system("gzip -c ce.nst > ce-packed.nst"));
  REQUIRE(np_firmware_select(a, "15c"));
  loaded = np_state_restore(a, "ce-packed.nst");
  printf("Compressed CE state: restore on original 15C=%d\n", loaded);
  return quoted && loaded && !strcmp(np_firmware_current(a), "15c-ce");
}

static bool save_document(np_app *a, const char *format, unsigned card_word) {
  if (!strcmp(format, "raw")) return np_hp41_export_raw(a, "saved.raw");
  if (!strcmp(format, "dump")) return np_hp41_export_dump(a, "saved.dump");
  crc_card_side_t side = {.word = {card_word}};
  return np_magcard_write("saved.card", &side);
}

static bool short_write(np_app *a, const char *format) {
  char path[64];
  snprintf(path, sizeof path, "saved.%s", format);
  if (!strcmp(format, "raw")) {
    REQUIRE(np_write_file_atomic("source.raw", program, sizeof program));
    REQUIRE(np_hp41_import_raw(a, "source.raw"));
  }
  REQUIRE(save_document(a, format, 0x1234567));
  struct stat before, after;
  REQUIRE(stat(path, &before) == 0 && before.st_size > 3);
  FILE *f = fopen(path, "rb");
  unsigned char *original = malloc(before.st_size), *current = malloc(before.st_size);
  REQUIRE(f && original && current && fread(original, 1, before.st_size, f) == (size_t)before.st_size);
  REQUIRE(!fclose(f));
  if (!strcmp(format, "raw")) REQUIRE(np_hp41_import_raw(a, "source.raw"));
  if (!strcmp(format, "dump")) {
    uint64_t changed = 0x12345;
    REQUIRE(sim_write_ram(a->sim, 3, &changed));
  }
  struct rlimit previous;
  REQUIRE(!getrlimit(RLIMIT_FSIZE, &previous));
  struct rlimit limited = previous;
  limited.rlim_cur = 3;
  REQUIRE(signal(SIGXFSZ, SIG_IGN) != SIG_ERR && !setrlimit(RLIMIT_FSIZE, &limited));
  bool saved = save_document(a, format, 0x7654321);
  REQUIRE(!setrlimit(RLIMIT_FSIZE, &previous) && !stat(path, &after));
  f = fopen(path, "rb");
  REQUIRE(f);
  size_t length = fread(current, 1, before.st_size, f);
  REQUIRE(!ferror(f) && !fclose(f));
  bool intact = length == (size_t)before.st_size && after.st_size == before.st_size &&
                !memcmp(original, current, length);
  free(original);
  free(current);
  printf("%s overwrite: save=%d previous=%lld bytes remaining=%lld bytes intact=%d\n",
         format, saved, (long long)before.st_size, (long long)after.st_size, intact);
  return !saved && intact;
}

int main(int argc, char **argv) {
  if (argc != 3) return 2;
  const char *test = argv[1], *assets = argv[2];
  const char *model = !strcmp(test, "classic-recall") ? "55" :
                      !strcmp(test, "firmware-header") ? "15c" :
                      !strcmp(test, "native-flags") ? "41cv" :
                      !strcmp(test, "busy-card") ? "67" : "41cx";
  np_app *a = open_model(assets, model);
  bool ok;
  if (!strcmp(test, "mixed-memory")) ok = mixed_memory(a, assets);
  else if (!strcmp(test, "relocated-module")) ok = relocated_module(a, assets);
  else if (!strcmp(test, "classic-recall")) ok = classic_recall(a);
  else if (!strcmp(test, "busy-card")) ok = busy_card(a, assets);
  else if (!strcmp(test, "raw-extension")) ok = raw_extension(a);
  else if (!strcmp(test, "firmware-header")) ok = firmware_header(a);
  else if (!strcmp(test, "native-flags")) ok = native_flags(a);
  else if (!strcmp(test, "raw") || !strcmp(test, "dump") || !strcmp(test, "card"))
    ok = short_write(a, test);
  else { np_close(a); return 2; }
  np_close(a);
  return ok ? 0 : 1;
}
