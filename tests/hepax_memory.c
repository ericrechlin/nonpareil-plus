/* SPDX-License-Identifier: GPL-2.0-or-later */
/* HEPAX memory modules (HEP-MEM 8K, HEP-2MEM 16K) with the real HEPAX ROM:
   admission, placement, HEPAX file system use of the extra RAM (HEPROOM,
   HCRFLD beyond the base RAM, HEPDIR), RAMTOG/WPTOG on memory-module RAM,
   state and LOD round trips. See doc/native/v41-hepax-memory.md.
   usage: np-hepax-memory-test <kml> <modules directory> <work directory> */
#include "app.h"
#include "hp41_ports.h"
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#ifdef _WIN32
#include <direct.h>
#define chdir _chdir
#else
#include <unistd.h>
#endif
static np_app *a;
static const char *kml;
static char hepax[1024], mem8[1024], mem16[1024], adv[1024];
static int checks;
#define CHECK(c)                                                               \
  do {                                                                         \
    if (!(c)) {                                                                \
      fprintf(stderr, "FAIL line %d: %s; display=[%s]\n", __LINE__, #c,        \
              a ? np_display_text(a) : "");                                    \
      exit(1);                                                                 \
    }                                                                          \
    checks++;                                                                  \
  } while (0)
static void key(int k) { sim_key(a->sim, k, true); sim_advance(a->sim, 1000); sim_key(a->sim, k, false); sim_advance(a->sim, 5000); }
static void text(const char *s) {
  for (; *s; s++) { np_key(a, *s, true); sim_advance(a->sim, 1000); np_key(a, *s, false); sim_advance(a->sim, 5000); }
}
static void alpha(const char *s) { key(4); text(s); key(4); }
static const char *lcd(void) { return np_display_text(a); }
static bool shows(const char *s) { return strstr(lcd(), s) != NULL; }
static void xeq(const char *s) {
  key(32); alpha(s);
  for (int i = 0; i < 200 && shows("XEQ"); i++) sim_advance(a->sim, 5000);
  sim_advance(a->sim, 200000);
  fprintf(stderr, "  XEQ %-8s [%s]\n", s, lcd());
}
static double x_value(void) {
  uint64_t x = 0;
  CHECK(sim_read_ram(a->sim, 3, &x));
  int e = (int)(((x >> 4) & 15) * 10 + (x & 15));
  if (((x >> 8) & 15) == 9) e = -(100 - e);
  double m = 0;
  for (int i = 12; i >= 3; i--) m = m * 10 + (double)((x >> (4 * i)) & 15);
  double v = m / 1e9 * pow(10, e);
  return ((x >> 52) & 15) == 9 ? -v : v;
}
static double heproom(void) { key(44); sim_advance(a->sim, 50000); xeq("HEPROOM"); return x_value(); }
static void power_cycle(void) {
  sim_advance(a->sim, 200000);
  key(1); sim_advance(a->sim, 200000); key(1); sim_advance(a->sim, 400000);
}
/* Page in bank 1: owner title, RAM and write-enable, "" when empty. */
static const char *page_owner(int page, bool *ram, bool *we) {
  plugin_module_t *m = NULL;
  *ram = *we = false;
  if (!sim_get_page_info(a->sim, 0, (uint8_t)page, &m, ram, we) || !m) return "";
  return plugin_module_get_name(m);
}
static void expect_memory_pages(int first, int count, const char *title) {
  for (int p = first; p < first + count; p++) {
    bool ram, we;
    const char *owner = page_owner(p, &ram, &we);
    fprintf(stderr, "  page %X: %s ram=%d we=%d\n", p, owner, ram, we);
    CHECK(!strcmp(owner, title) && ram && we);
  }
}
static void expect_write_protection(int page, const char *owner) {
  char number[3], message[20];
  snprintf(number, sizeof number, "%u", (unsigned)page);
  for (int enabled = 0; enabled <= 1; enabled++) {
    key(44); text(number); xeq("RAMTOG");
    snprintf(message, sizeof message, "%X:%s", page, enabled ? "NOT PRTCTED" : "WRT PRTCTED");
    CHECK(shows(message));
    bool ram, we;
    CHECK(!strcmp(page_owner(page, &ram, &we), owner) && ram && we == (bool)enabled);
  }
}
static void open_with(const char *const *mods, int n) {
  a = np_open(kml);
  CHECK(a);
  for (int i = 0; i < n; i++) CHECK(np_module_load(a, mods[i]));
  power_cycle();
}
static void open_from_ports(const char *rom, int expansion_port) {
  char why[256];
  a = np_open(kml);
  CHECK(a);
  bool ok = np_module_install(a, rom, 1, why, sizeof why);
  if (ok && expansion_port)
    ok = np_module_install(a, mem16, expansion_port, why, sizeof why);
  if (!ok) fprintf(stderr, "  Modules window: %s\n", why);
  CHECK(ok);
  power_cycle();
}
static int hepax_controllers(void) {
  int n = 0;
  for (chip_t *c = sim_get_next_chip(a->sim, NULL); c; c = sim_get_next_chip(a->sim, c))
    if (sim_get_chip_info(a->sim, c)->type == CHIP_HEPAX) n++;
  return n;
}
/* HEPDIR shows each entry for a moment; watch the display while it runs. */
static bool hepdir_lists(const char *name) {
  key(44); key(32); alpha("HEPDIR");
  bool seen = false;
  for (int i = 0; i < 400 && !seen; i++) {
    sim_advance(a->sim, 2000);
    if (shows(name)) { seen = true; fprintf(stderr, "  HEPDIR [%s]\n", lcd()); }
  }
  sim_advance(a->sim, 300000);
  return seen;
}
static void close_app(void) { np_close(a); a = NULL; }

int main(int argc, char **argv) {
  if (argc != 4) return 2;
  kml = argv[1];
  snprintf(hepax, sizeof hepax, "%s/HEPAX.MOD", argv[2]);
  snprintf(mem8, sizeof mem8, "%s/HEP-MEM.MOD", argv[2]);
  snprintf(mem16, sizeof mem16, "%s/HEP-2MEM.MOD", argv[2]);
  snprintf(adv, sizeof adv, "%s/HepaxAdv.mod", argv[2]);
  CHECK(!chdir(argv[3]));

  /* 1. HEPAX alone: 8K of HEPAX RAM; no room for a 2000-register file. */
  { const char *m[] = {hepax}; open_with(m, 1); }
  double base = heproom();
  printf("HEPAX alone: HEPROOM %g\n", base);
  CHECK(base == 1304);
  alpha("BIG"); text("2000"); xeq("HCRFLD");
  CHECK(shows("NO ROOM"));
  key(44); text("10"); xeq("RAMTOG");
  CHECK(shows("A:NOT RAM"));
  close_app();

  /* 2. HEPAX + HEP-MEM: two more RAM pages (port 2), used by HEPAX. */
  { const char *m[] = {hepax, mem8}; open_with(m, 2); }
  expect_memory_pages(10, 2, "HEPAX Memory Module 8K");
  CHECK(hepax_controllers() == 1);                /* still one HEPAX controller */
  double with8 = heproom();
  printf("HEPAX + HEP-MEM: HEPROOM %g\n", with8);
  CHECK(with8 == 2610);
  alpha("BIG"); text("2000"); xeq("HCRFLD");
  CHECK(x_value() == 2000 && !shows("NO ROOM"));
  double left = heproom();
  printf("after HCRFLD BIG 2000: HEPROOM %g\n", left);
  CHECK(left == 608);
  CHECK(hepdir_lists("BIG"));
  /* RAMTOG (WPTOG) on the memory module's page A: protect, then enable. */
  key(44); text("10"); xeq("RAMTOG");
  bool ram, we;
  CHECK(shows("A:WRT PRTCTED"));
  page_owner(10, &ram, &we); CHECK(ram && !we);
  key(44); text("10"); xeq("RAMTOG");
  CHECK(shows("A:NOT PRTCTED"));
  page_owner(10, &ram, &we); CHECK(ram && we);
  key(44); text("10"); xeq("RAMTOG");               /* leave page A protected */
  page_owner(10, &ram, &we); CHECK(!we);
  /* Session state keeps the file, the free space and the protection. */
  CHECK(np_state_save(a, "hepmem-state.xml"));
  CHECK(np_hp41_export_lod(a, "hepmem.lod"));
  close_app();
  a = np_open(kml); CHECK(a);
  CHECK(np_state_restore(a, "hepmem-state.xml"));
  sim_advance(a->sim, 200000);
  page_owner(10, &ram, &we); CHECK(ram && !we);
  /* The ROM sees the restored protection: RAMTOG lifts it. (HEPAX file
     functions are not used while its RAM is protected.) */
  key(44); text("10"); xeq("RAMTOG");
  CHECK(shows("A:NOT PRTCTED"));
  CHECK(heproom() == 608);
  CHECK(hepdir_lists("BIG"));
  printf("state round trip: page A protected, HEPROOM 608, BIG listed\n");
  close_app();
  /* V41 configuration (LOD + MOD2 sidecars) round trip. */
  a = np_open(kml); CHECK(a);
  CHECK(np_hp41_import_lod(a, "hepmem.lod"));
  power_cycle();
  expect_memory_pages(11, 1, "HEPAX Memory Module 8K");
  page_owner(10, &ram, &we); CHECK(ram && !we);
  key(44); text("10"); xeq("RAMTOG");
  CHECK(shows("A:NOT PRTCTED"));
  CHECK(heproom() == 608);
  CHECK(hepdir_lists("BIG"));
  printf("LOD round trip: page A protected, HEPROOM 608, BIG listed\n");
  close_app();

  /* 3. HEP-2MEM: four more pages (A-D); 4. both modules (A-F). */
  open_from_ports(hepax, 2);
  expect_memory_pages(10, 4, "HEPAX Memory Module 16K");
  double with16 = heproom();
  printf("HEPAX + HEP-2MEM: HEPROOM %g\n", with16);
  CHECK(with16 == 3916);
  expect_write_protection(13, "HEPAX Memory Module 16K");
  /* Down: the 16K module moves from port 2 (A-D) to port 3 (C-F); at the
     end there is no room for it and the move is refused (Up/Down). */
  CHECK(np_module_move(a, 2, 1));
  power_cycle();
  expect_memory_pages(12, 4, "HEPAX Memory Module 16K");
  CHECK(heproom() == 3916);
  CHECK(!np_module_move(a, 3, 1));
  expect_memory_pages(12, 4, "HEPAX Memory Module 16K");
  printf("HEP-2MEM moved down to pages C-F; further move refused\n");
  close_app();
  { const char *m[] = {hepax, mem8, mem16}; open_with(m, 3); }
  expect_memory_pages(10, 2, "HEPAX Memory Module 8K");
  expect_memory_pages(12, 4, "HEPAX Memory Module 16K");
  double both = heproom();
  printf("HEPAX + HEP-MEM + HEP-2MEM: HEPROOM %g\n", both);
  CHECK(both == 5222);
  /* No page left: a further memory module is refused, nothing changes. */
  CHECK(!np_module_load(a, mem8));
  CHECK(heproom() == 5222);
  alpha("TWO"); text("4000"); xeq("HCRFLD");          /* spans both modules */
  CHECK(x_value() == 4000 && !shows("NO ROOM"));
  double rest = heproom();
  CHECK(rest == 1220);
  CHECK(np_hp41_export_lod(a, "hepmem2.lod"));
  close_app();
  a = np_open(kml); CHECK(a);
  { bool ok = np_hp41_import_lod(a, "hepmem2.lod");
    if (!ok) fprintf(stderr, "  LOD import refused: %s\n", np_hp41_lod_error());
    CHECK(ok); }

  power_cycle();
  expect_memory_pages(10, 2, "HEPAX Memory Module 8K");
  expect_memory_pages(12, 4, "HEPAX Memory Module 16K");
  CHECK(heproom() == rest);
  CHECK(hepdir_lists("TWO"));
  printf("HEP-MEM + HEP-2MEM: 4000-register file, LOD round trip HEPROOM %g\n", rest);
  close_app();

  /* 5. Memory module alone (as V41): plain RAM pages, no HEPAX controller. */
  { const char *m[] = {mem8}; open_with(m, 1); }
  expect_memory_pages(8, 2, "HEPAX Memory Module 8K");
  CHECK(hepax_controllers() == 0);
  close_app();

  /* Advanced has four built-in pages. A 2000-register file needs the extra
     capacity compared to Standard, and the expansion adds four more pages. */
  open_from_ports(adv, 0);
  expect_memory_pages(8, 4, "Advanced HEPAX Module");
  CHECK(hepax_controllers() == 1);
  double advanced = heproom();
  printf("Advanced HEPAX alone: HEPROOM %g\n", advanced);
  CHECK(advanced == 2610);
  expect_write_protection(11, "Advanced HEPAX Module");
  alpha("ADV"); text("2000"); xeq("HCRFLD");
  CHECK(x_value() == 2000 && heproom() == 608);
  CHECK(hepdir_lists("ADV"));
  close_app();

  open_from_ports(adv, 3);
  expect_memory_pages(8, 4, "Advanced HEPAX Module");
  expect_memory_pages(12, 4, "HEPAX Memory Module 16K");
  CHECK(hepax_controllers() == 1);
  double advanced_expanded = heproom();
  printf("Advanced HEPAX + HEP-2MEM: HEPROOM %g\n", advanced_expanded);
  CHECK(advanced_expanded == 5222);
  expect_write_protection(15, "HEPAX Memory Module 16K");
  alpha("ADV"); text("4000"); xeq("HCRFLD");
  CHECK(x_value() == 4000 && heproom() == 1220);
  CHECK(hepdir_lists("ADV"));
  close_app();

  /* A second HEPAX ROM module stays refused (one HEPAX controller). */
  { const char *m[] = {hepax, mem8}; open_with(m, 2); }
  CHECK(!np_module_load(a, adv));
  close_app();

  remove("hepmem-state.xml");
  printf("hepax memory: %d checks PASS\n", checks);
  return 0;
}
