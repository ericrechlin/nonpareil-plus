/* SPDX-License-Identifier: GPL-2.0-or-later */
#include "app.h"
#include "mod1_file.h"
#include "hp41_dump.h"
#include "arch.h"
#include "platform.h"
#include "digit_ops.h"
#include "proc_int.h"
#include "proc_nut.h"
#include <errno.h>
#include <string.h>
#include <sys/stat.h>
#include <sys/types.h>
#ifdef _WIN32
#include <direct.h>
#define np_mkdir(p) _mkdir(p)
#else
#include <unistd.h>
#define np_mkdir(p) mkdir(p, 0755)
#endif
#define CHECK(x)                                                               \
  do {                                                                         \
    if (!(x)) {                                                                \
      fprintf(stderr, "LOD line %d: %s\n", __LINE__, #x);                      \
      np_close(a);                                                             \
      return 1;                                                                \
    }                                                                          \
  } while (0)
static void press(np_app *a, int key) {
  np_key(a, key, true);
  sim_advance(a->sim, 1000);
  np_key(a, key, false);
  sim_advance(a->sim, 5000);
}
static void physical(np_app *a, int key) {
  sim_key(a->sim, key, true);
  sim_advance(a->sim, 1000);
  sim_key(a->sim, key, false);
  sim_advance(a->sim, 5000);
}
static bool module_fixture(const char *path, bool ram_page, unsigned xmem) {
  mod1_file_header_t header = {0};
  memcpy(header.FileFormat, "MOD2", 5);
  strcpy(header.Title, "Native interchange test");
  header.NumPages = ram_page ? 1 : 0;
  header.XMemModules = xmem;
  FILE *f = fopen(path, "wb");
  if (!f) return false;
  bool ok = fwrite(&header, 1, sizeof header, f) == sizeof header;
  if (ram_page) {
    unsigned char meta[36] = {0};
    memcpy(meta, "QROM interoperability", 20);
    meta[29] = 8; meta[31] = 1; meta[33] = 1;
    ok = fwrite(meta, 1, sizeof meta, f) == sizeof meta && ok;
    for (unsigned i = 0; i < 8192 + 32; i++)
      if (fputc(0, f) == EOF) ok = false;
  }
  return fclose(f) == 0 && ok;
}
static bool sidecar_name_from_lod(const char *path, const char *prefix,
                                  char name[256]) {
  FILE *f = fopen(path, "rb");
  if (!f) return false;
  char line[1024]; bool found = false;
  while (fgets(line, sizeof line, f)) {
    if (!strncmp(line, "$MODULE ", 8) &&
        !strncmp(line + 8, prefix, strlen(prefix))) {
      found = sscanf(line + 8, "%250s", name) == 1;
      if (found) strcat(name, ".mod");
      break;
    }
  }
  fclose(f); return found;
}
int main(int argc, char **argv) {
  if (argc < 2 || argc > 4)
    return 2;
  np_app *a = np_open(argv[1]);
  CHECK(a);
  const unsigned char code[] = {0xc0, 0,    0xf7, 0,   'N',  'P',
                                'T',  'E',  'S',  'T', 0x12, 0x83,
                                0x13, 0x40, 0xc0, 0,   0x0d};
  FILE *f = fopen("lod-program.raw", "wb");
  CHECK(f);
  CHECK(fwrite(code, 1, sizeof code, f) == sizeof code);
  fclose(f);
  f = fopen("configuration.lod", "wb");
  CHECK(f);
  fprintf(
      f, "; V41 configuration syntax\r\n$MODULE NUT-%s\r\n$GET lod-program\r\n",
      a->kml->model + 2);
  if (argc >= 3) {
    CHECK(module_fixture("interop-qrom.mod", true, 0));
    fputs("$MODULE interop-qrom\n", f);
  }
  fclose(f);
  CHECK(np_hp41_import_lod(a, "configuration.lod"));
  np_program_info program;
  CHECK(np_hp41_programs(a, &program, 1) == 1);
  CHECK(!strcmp(program.name, "NPTEST"));
  sim_advance(a->sim, 100000);
  press(a, 8);
  physical(a, 32);
  physical(a, 4);
  for (const char *p = "nptest"; *p; p++)
    press(a, *p);
  physical(a, 4);
  sim_advance(a->sim, 100000);
  char ram[65536];
  np_memory_debug(a, ram, sizeof ram);
  CHECK(strstr(ram, "X  5.000000000e+00"));
  if (argc >= 3) {
    rom_word_t qrom = 0x2ab;
    CHECK(sim_write_rom(a->sim, 0, 0x8100, &qrom));
    CHECK(np_hp41_export_lod(a, argv[2]));
  }
  CHECK(np_hp41_export_lod(a, "executed.lod"));
  CHECK(np_hp41_import_lod(a, argc == 4 ? argv[3] : "executed.lod"));
  if (argc >= 3) {
    rom_word_t qrom = 0;
    CHECK(sim_read_rom(a->sim, 0, 0x8100, &qrom));
    CHECK(qrom == 0x2ab);
  }
  np_memory_debug(a, ram, sizeof ram);
  CHECK(strstr(ram, "X  5.000000000e+00"));
  CHECK(np_hp41_programs(a, &program, 1) == 1);
  CHECK(!strcmp(program.name, "NPTEST"));
  press(a, '2');
  press(a, '+');
  np_memory_debug(a, ram, sizeof ram);
  CHECK(strstr(ram, "X  7.000000000e+00"));
  remove("executed.lod");
  /* Frontend-style load, followed by export while normal ticking may
     have stopped between words of a Nut instruction. */
  {
    const char *ncd = sim_get_ncd_fn(a->sim);
    const char *slash = strrchr(ncd, '/'), *backslash = strrchr(ncd, '\\');
    if (backslash && (!slash || backslash > slash)) slash = backslash;
    CHECK(slash);
    char path[4096];
    snprintf(path, sizeof path, "%.*s../modules/HPIL.MOD", (int)(slash + 1 - ncd), ncd);
    CHECK(np_module_load(a, path));
    np_tick(a, 0.013);
    CHECK(np_hp41_export_lod(a, "direct-hpil.lod"));
    CHECK(np_hp41_import_lod(a, "direct-hpil.lod"));
    CHECK(a->hpil_chip);
    remove("direct-hpil.lod");
  }
  f = fopen("configuration.lod", "wb");
  CHECK(f);
  fprintf(f,
          "$MODULE NUT-%s\n$MODULE HPIL\n:RAM 003 12 34 56 78 90 ab cd\n:A_REG "
          "1234567890ABCD\n:ST_REG 12\n:XST_REG 3F\n:active_bank "
          "1111111111111111\n:HPIL_REG 81 00 00 00 01 01 01 A5 00\n",
          a->kml->model + 2);
  fclose(f);
  CHECK(np_hp41_import_lod(a, "configuration.lod"));
  CHECK(a->hpil_chip);
  uint64_t value = 0;
  CHECK(sim_read_ram(a->sim, 3, &value));
  CHECK(value == UINT64_C(0x1234567890abcd));
  chip_t *cpu = sim_get_next_chip(a->sim, NULL);
  int reg = sim_find_register(a->sim, cpu, "a");
  CHECK(reg >= 0);
  CHECK(sim_read_register(a->sim, cpu, reg, 0, &value));
  CHECK(value == UINT64_C(0x1234567890abcd));
  reg = sim_find_register(a->sim, cpu, "s");
  CHECK(sim_read_register(a->sim, cpu, reg, 0, &value));
  CHECK(value == 0x3f12);
  CHECK(np_hp41_export_lod(a, "roundtrip.lod"));
  CHECK(np_hp41_import_lod(a, "roundtrip.lod"));
  CHECK(a->hpil_chip);
  CHECK(sim_read_ram(a->sim, 3, &value));
  CHECK(value == UINT64_C(0x1234567890abcd));
  remove("roundtrip.lod");
  sim_t *old = a->sim;
  const char *bad[] = {":P_REG E",
                       ":A_REG 100000000000000",
                       ":RAM fff 00 00 00 00 00 00 00",
                       ":active_bank 0000000000000000",
                       ":perph_in_control 1",
                       "$MODULE missing-module",
                       "$GET missing-program",
                       "$UNRECOGNIZED command"};
  for (unsigned i = 0; i < sizeof bad / sizeof *bad; i++) {
    f = fopen("configuration.lod", "wb");
    CHECK(f);
    fprintf(f, "$MODULE NUT-%s\n%s\n", a->kml->model + 2, bad[i]);
    fclose(f);
    CHECK(!np_hp41_import_lod(a, "configuration.lod"));
    CHECK(a->sim == old);
    CHECK(sim_read_ram(a->sim, 3, &value));
    CHECK(value == UINT64_C(0x1234567890abcd));
  }
  remove("configuration.lod");

  /* ---- Timer and FI interchange semantics (V41 evidence) ---- */
  chip_t *phineas = NULL;
  {
    f = fopen("configuration.lod", "wb");
    CHECK(f);
    fprintf(f, "$MODULE NUT-%s\n:TIMER_SEL 1\n:FI_REG 0000 1000 0000\n",
            a->kml->model + 2);
    fclose(f);
    CHECK(np_hp41_import_lod(a, "configuration.lod"));
    for (chip_t *c = sim_get_next_chip(a->sim, NULL); c;
         c = sim_get_next_chip(a->sim, c))
      if (sim_get_chip_info(a->sim, c)->type == CHIP_PHINEAS)
        phineas = c;
    cpu = sim_get_next_chip(a->sim, NULL);
    /* FI word 2 (pending timer requests) merges into the Nut FI lines. */
    int fi = sim_find_register(a->sim, cpu, "fo");
    (void)fi;
    /* The merged request is visible through ext_flag 12 on the Nut:
       verify via a fresh export's FI lines instead (registers are
       internal), asserting both the selection and the timer bits. */
    CHECK(np_hp41_export_lod(a, "lod-export-timer.lod"));
    f = fopen("lod-export-timer.lod", "rb");
    CHECK(f);
    char text[65536];
    size_t got = fread(text, 1, sizeof text - 1, f);
    text[got] = 0;
    fclose(f);
    if (phineas) {
      CHECK(strstr(text, ":TIMER_SEL 1\n")); /* timer B */
      CHECK(strstr(text, ":FI_REG 1000 1000 0000\n"));
    }
    remove("lod-export-timer.lod");
    /* Native round trips preserve timer B. */
    CHECK(np_hp41_export_lod(a, "lod-export-timer-rt.lod"));
    CHECK(np_hp41_import_lod(a, "lod-export-timer-rt.lod"));
    remove("lod-export-timer-rt.lod");
    /* The import rebuilt the simulator; refresh the chip pointer. */
    phineas = NULL;
    for (chip_t *c = sim_get_next_chip(a->sim, NULL); c;
         c = sim_get_next_chip(a->sim, c))
      if (sim_get_chip_info(a->sim, c)->type == CHIP_PHINEAS)
        phineas = c;
    if (phineas) {
      int sel = sim_find_register(a->sim, phineas, "timer_sel");
      CHECK(sel >= 0);
      CHECK(sim_read_register(a->sim, phineas, sel, 0, &value));
      CHECK(value == 1);
    }
  }
  remove("configuration.lod");

  /* ---- QROM sidecar export round trip ---- */
  char sidecar_name[256] = "";
  {
    /* Synthetic MOD2 module: one fixed RAM page at 0x8 (QROM). */
    unsigned char header[729];
    memset(header, 0, sizeof header);
    memcpy(header, "MOD2", 4);
    memcpy(header + 5, "NP QROM TEST", 12);
    header[696] = 1; /* NumPages */
    unsigned char page[36 + 8192 + 32];
    memset(page, 0, sizeof page);
    memcpy(page, "QROMPG", 6);
    page[29] = 0x08; /* Page */
    page[31] = 1;    /* Bank */
    page[33] = 1;    /* RAM */
    page[36 + 8192] = 0x5a; /* preserve per-page custom metadata */
    f = fopen("qrom-test.mod", "wb");
    CHECK(f);
    CHECK(fwrite(header, 1, sizeof header, f) == sizeof header);
    CHECK(fwrite(page, 1, sizeof page, f) == sizeof page);
    fclose(f);
    unsigned char before[8192];
    f = fopen("qrom-test.mod", "rb");
    CHECK(f);
    CHECK(fread(before, 1, sizeof before, f) == sizeof before);
    fclose(f);
    f = fopen("configuration.lod", "wb");
    CHECK(f);
    fprintf(f, "$MODULE NUT-%s\n$MODULE qrom-test\n", a->kml->model + 2);
    fclose(f);
    CHECK(np_hp41_import_lod(a, "configuration.lod"));
    /* QROM write at page 8 offset 0x10 through simulator page RAM. */
    rom_word_t word = 0x2ab;
    CHECK(sim_write_rom(a->sim, 0, 0x8000 + 0x10, &word));
    CHECK(np_hp41_export_lod(a, "qrom.lod"));
    f = fopen("qrom.lod", "rb");
    CHECK(f);
    char text[65536];
    size_t got = fread(text, 1, sizeof text - 1, f);
    text[got] = 0;
    fclose(f);
    char *hit = strstr(text, "$MODULE qrom-test-");
    CHECK(hit);
    if (hit) {
      CHECK(sscanf(hit + 8, "%250s", sidecar_name) == 1);
      strcat(sidecar_name, ".mod");
      CHECK(sidecar_name[0]);
    }
    CHECK(sidecar_name[0]);
    if (sidecar_name[0]) {
      /* The sidecar reference name already carries its extension. */
      const char *path = sidecar_name;
      FILE *s = fopen(path, "rb");
      CHECK(s);
      if (s) {
        mod1_file_header_t h;
        CHECK(mod1_read_file_header(s, &h));
        CHECK(!memcmp(h.FileFormat, "MOD2", 4));
        CHECK(h.NumPages == 1);
        mod1_file_page_t p;
        CHECK(mod2_read_page(s, &p));
        CHECK(p.Page == 0x08 && p.Bank == 1 && p.RAM == 1);
        CHECK(!strcmp(p.Name, "QROMPG") && p.PageCustom[0] == 0x5a);
        /* The written QROM word appears in the packed image: address
           offset 0x10 is word 16, the first word of 5-byte group 4. */
        CHECK(p.Image[5 * 4] == 0xab);
        CHECK(p.Image[5 * 4 + 1] == 0x02);
        fclose(s);
      }
      /* Re-import: the RAM word and fixed page placement survive. */
      CHECK(np_hp41_import_lod(a, "qrom.lod"));
      rom_word_t readback = 0;
      CHECK(sim_read_rom(a->sim, 0, 0x8000 + 0x10, &readback));
      CHECK(readback == 0x2ab);
    }
    /* Original module file unchanged by the export. */
    unsigned char after[8192];
    f = fopen("qrom-test.mod", "rb");
    CHECK(f);
    CHECK(fread(after, 1, sizeof after, f) == sizeof after);
    fclose(f);
    CHECK(memcmp(before, after, sizeof before) == 0);
  }

  /* ---- Older LOD files stay valid after later exports ---- */
  {
    CHECK(np_hp41_import_lod(a, "configuration.lod"));
    /* Change QROM content so a second export hashes differently. */
    rom_word_t word = 0x123;
    CHECK(sim_write_rom(a->sim, 0, 0x8000 + 0x11, &word));
    CHECK(np_hp41_export_lod(a, "qrom-new.lod"));
    /* The first export's LOD and sidecar still import coherently. */
    CHECK(np_hp41_import_lod(a, "qrom.lod"));
    rom_word_t readback = 0;
    CHECK(sim_read_rom(a->sim, 0, 0x8000 + 0x10, &readback));
    CHECK(readback == 0x2ab);
    CHECK(sim_read_rom(a->sim, 0, 0x8000 + 0x11, &readback));
    CHECK(readback != 0x123);
  }

  /* ---- Failed export leaves every previous file intact ---- */
  {
    CHECK(np_hp41_export_lod(a, "keepme.lod"));
    f = fopen("keepme.lod", "rb");
    CHECK(f);
    static char before[65536];
    size_t old_size = fread(before, 1, sizeof before, f);
    fclose(f);
    CHECK(old_size > 0);
    CHECK(np_mkdir("keepme-fail.dir") == 0);
    CHECK(!np_hp41_export_lod(a, "keepme-fail.dir")); /* target is a dir */
    rmdir("keepme-fail.dir");
    f = fopen("keepme.lod", "rb");
    CHECK(f);
    if (f) {
      static char now[65536];
      size_t now_size = fread(now, 1, sizeof now, f);
      fclose(f);
      CHECK(now_size == old_size);
      CHECK(memcmp(before, now, now_size) == 0);
    }
    remove("keepme.lod");
  }

  /* Long but supported module basenames retain the exact published name.
   * Names outside the bounded stem budget fail without modifying the LOD. */
  {
    char long_module[256], published[256] = "";
    memset(long_module, 'L', 120); long_module[20] = '.'; strcpy(long_module + 120, ".mod");
    CHECK(module_fixture(long_module, true, 0));
    f = fopen("configuration.lod", "wb"); CHECK(f);
    fprintf(f, "$MODULE NUT-%s\n$MODULE %s\n", a->kml->model + 2, long_module);
    CHECK(fclose(f) == 0);
    CHECK(np_hp41_import_lod(a, "configuration.lod"));
    /* Export may be requested between words of a long branch. It must
       finish that instruction only and retain the run/pause selection. */
    for (unsigned running = 0; running < 2; running++) {
      nut_reg_t *n = get_chip_data(sim_get_next_chip(a->sim, NULL));
      rom_word_t op = 0x001, operand = 0x002;
      CHECK(sim_write_rom(a->sim, 0, 0x8a00, &op));
      CHECK(sim_write_rom(a->sim, 0, 0x8a01, &operand));
      n->pc = 0x8a00; n->awake = true; n->carry = 0;
      n->inst_state = inst_normal;
      sim_single_cycle(a->sim);
      CHECK(n->inst_state == inst_nut_long_branch);
      if (running) sim_start(a->sim); else sim_stop(a->sim);
      uint64_t cycles = sim_get_cycle_count(a->sim);
      CHECK(np_hp41_export_lod(a, "partial.lod"));
      CHECK(n->inst_state == inst_normal && n->pc == 0);
      CHECK(sim_get_cycle_count(a->sim) == cycles + 1);
      CHECK(sim_running(a->sim) == (bool)running);
      remove("partial.lod");
    }
    rom_word_t word = 0x3a5;
    CHECK(sim_write_rom(a->sim, 0, 0x8100, &word));
    CHECK(np_hp41_export_lod(a, "long-module.lod"));
    CHECK(sidecar_name_from_lod("long-module.lod", "LLLL", published));
    CHECK(strlen(published) == 120 + 21);
    CHECK(np_hp41_import_lod(a, "long-module.lod"));
    word = 0; CHECK(sim_read_rom(a->sim, 0, 0x8100, &word)); CHECK(word == 0x3a5);
    char overlong_path[4097]; memset(overlong_path, 'x', sizeof overlong_path - 1);
    overlong_path[sizeof overlong_path - 1] = 0;
    CHECK(!np_hp41_export_lod(a, overlong_path));
    /* A conflicting sidecar must never be overwritten, including Android's
       no-replace rename publication path. The live ROM remains loaded. */
    f = fopen(published, "wb"); CHECK(f);
    CHECK(fwrite("user-owned", 1, 10, f) == 10); CHECK(fclose(f) == 0);
    CHECK(!np_hp41_export_lod(a, "collision.lod"));
    f = fopen(published, "rb"); CHECK(f);
    char sentinel[11] = {0}; CHECK(fread(sentinel, 1, 11, f) == 10);
    CHECK(!strcmp(sentinel, "user-owned")); CHECK(fclose(f) == 0);
    f = fopen("collision.lod", "rb"); CHECK(!f); if (f) fclose(f);
    remove(published); remove(long_module); remove("long-module.lod");
  }
  /* Modules that add only RAM registers still need a portable reference. */
  {
    CHECK(module_fixture("lod-memory.mod", false, 1));
    f = fopen("configuration.lod", "wb"); CHECK(f);
    fprintf(f, "$MODULE NUT-%s\n$MODULE lod-memory\n", a->kml->model + 2);
    CHECK(fclose(f) == 0);
    CHECK(np_hp41_import_lod(a, "configuration.lod"));
    CHECK(np_hp41_export_lod(a, "memory-only.lod"));
    CHECK(np_hp41_import_lod(a, "memory-only.lod"));
    uint64_t memory = 0;
    CHECK(sim_read_ram(a->sim, 0x40, &memory));
    remove("memory-only.lod");
  }

  /* DM41-created RAM has no MOD owner: export supplies its missing MOD,
     even when four ordinary modules already occupy all native ports. */
  {
    f = fopen("configuration.lod", "wb"); CHECK(f);
    fprintf(f, "$MODULE NUT-%s\n", a->kml->model + 2);
    CHECK(fclose(f) == 0);
    CHECK(np_hp41_import_lod(a, "configuration.lod"));
    for (unsigned i = 0; i < 4; i++) {
      char filename[40]; snprintf(filename, sizeof filename, "lod-empty-%u.mod", i);
      CHECK(module_fixture(filename, false, 0));
      CHECK(np_module_load(a, filename));
    }
    CHECK(np_hp41_ensure_xmem(a->sim, 3));
    uint64_t before = UINT64_C(0x123456789abcde), after = 0;
    CHECK(sim_write_ram(a->sim, 0x3ef, &before));
    CHECK(np_hp41_export_lod(a, "auto-memory.lod"));
    char generated[256];
    CHECK(sidecar_name_from_lod("auto-memory.lod", "nonpareil-xmem-", generated));
    CHECK(np_hp41_import_lod(a, "auto-memory.lod"));
    CHECK(np_hp41_xmem_count(a->sim) == 3);
    CHECK(sim_read_ram(a->sim, 0x3ef, &after)); CHECK(before == after);
    remove("auto-memory.lod"); remove(generated); remove("lod-memory.mod");
    for (unsigned i = 0; i < 4; i++) {
      char filename[40]; snprintf(filename, sizeof filename, "lod-empty-%u.mod", i);
      remove(filename);
    }
  }
  if (sidecar_name[0])
    remove(sidecar_name);
  remove("qrom.lod");
  remove("qrom-new.lod");
  remove("qrom-test.mod");
  remove("configuration.lod");
  remove("lod-program.raw");
  np_close(a);
  return 0;
}
