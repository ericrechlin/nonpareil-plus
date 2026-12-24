/* SPDX-License-Identifier: GPL-2.0-or-later */
/* V41 parity: module order (Up/Down) with physical-port placement,
   position codes honoured per port, New with/without module removal, LOD
   export order, and V41 configurations that name explicit (fixed) pages:
   imported to exactly those pages or rejected with a clear message. Synthetic
   MOD2 fixtures; see doc/native/v41-module-configuration.md. */
#include "app.h"
#include "mod1_file.h"
#include <stddef.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
static int checks;
#define CHECK(x) do { if (!(x)) { fprintf(stderr, "module order test line %d: %s\n", __LINE__, #x); exit(1); } checks++; } while (0)

typedef struct { int page, group, bank; } spec;
/* One MOD2 file; every page is marked with its index for identification. */
static void write_mod(const char *path, const char *title, const spec *pages, int n, int marker) {
  FILE *f = fopen(path, "wb");
  CHECK(f);
  unsigned char header[MOD1_HEADER_SIZE] = {0};
  memcpy(header, "MOD2", 4);
  memcpy(header + offsetof(mod1_file_header_t, Title), title, strlen(title));
  header[offsetof(mod1_file_header_t, NumPages)] = (unsigned char)n;
  fwrite(header, 1, sizeof header, f);
  for (int p = 0; p < n; p++) {
    unsigned char meta[36] = {0};
    snprintf((char *)meta, 20, "%s%d", title, p);
    meta[29] = (unsigned char)pages[p].page;
    meta[30] = (unsigned char)pages[p].group;
    meta[31] = (unsigned char)pages[p].bank;
    fwrite(meta, 1, sizeof meta, f);
    for (int i = 0; i < 0x1000; i++) {
      unsigned v = i == 0 ? (unsigned)(marker * 16 + p) : 0;   /* page marker at word 0 */
      fputc(v >> 8, f); fputc(v & 0xff, f);
    }
    unsigned char custom[32] = {0};
    fwrite(custom, 1, sizeof custom, f);
  }
  fclose(f);
}
/* "8,9" style list of pages (bank 1) owned by the module in port. */
static void pages_of(np_app *a, int port, char *out) {
  out[0] = 0;
  plugin_module_t *m = plugin_module_get_by_port(a->sim, port);
  if (!m) { strcpy(out, "-"); return; }
  for (int b = 0; b < 4; b++)
    for (int p = 0; p < 16; p++) {
      plugin_module_t *o = NULL;
      if (sim_get_page_info(a->sim, b, p, &o, NULL, NULL) && o == m)
        sprintf(out + strlen(out), "%s%s%X", *out ? "," : "", b ? (b == 1 ? "2:" : b == 2 ? "3:" : "4:") : "", p);
    }
}
static void expect(np_app *a, const char *want) {   /* "port1|port2|port3|port4" */
  char got[128] = "", one[32];
  for (int port = 1; port <= 4; port++) {
    pages_of(a, port, one);
    sprintf(got + strlen(got), "%s%s", port > 1 ? "|" : "", one);
  }
  if (strcmp(got, want)) { fprintf(stderr, "placement got %s want %s\n", got, want); exit(1); }
  checks++;
  printf("  ok %s\n", got);
}
static const char *title_in(np_app *a, int port) {
  plugin_module_t *m = plugin_module_get_by_port(a->sim, port);
  return m ? plugin_module_get_name(m) : "";
}

int main(int argc, char **argv) {
  if (argc != 2) return 2;
  static const spec any1[] = {{0x1f, 0, 1}};
  static const spec pair[] = {{0x2f, 1, 1}, {0x3f, 1, 1}};          /* lower/upper 8K */
  static const spec odd1[] = {{0x5f, 1, 1}};                        /* odd page only */
  static const spec ordered[] = {{0x6f, 1, 1}, {0x6f, 1, 1}};       /* ordered block */
  static const spec fixedC[] = {{0x0c, 0, 1}};
  static const spec fixedC2[] = {{0x0c, 0, 1}};
  write_mod("ANYA.MOD", "ANYA", any1, 1, 1);
  write_mod("ANYB.MOD", "ANYB", any1, 1, 2);
  write_mod("PAIR.MOD", "PAIR", pair, 2, 3);
  write_mod("ODD.MOD", "ODD", odd1, 1, 4);
  write_mod("ORDER.MOD", "ORDER", ordered, 2, 5);
  write_mod("FIXC.MOD", "FIXC", fixedC, 1, 6);
  write_mod("FIXC2.MOD", "FIXC2", fixedC2, 1, 7);

  np_app *a = np_open(argv[1]);
  CHECK(a);
  /* Load order = port order; each module occupies its port's pages. */
  CHECK(np_module_load(a, "ANYA.MOD") && np_module_load(a, "PAIR.MOD") && np_module_load(a, "ODD.MOD"));
  expect(a, "8|A,B|D|-");
  /* Up: PAIR (port 2) swaps with ANYA (port 1): lower memory. */
  CHECK(np_module_move(a, 2, -1));
  CHECK(!strcmp(title_in(a, 1), "PAIR") && !strcmp(title_in(a, 2), "ANYA"));
  expect(a, "8,9|A|D|-");
  /* Down into an empty port: ODD moves from port 3 to port 4, its odd page F. */
  CHECK(np_module_move(a, 3, 1));
  expect(a, "8,9|A|-|F");
  /* Boundaries and empty ports change nothing. */
  CHECK(!np_module_move(a, 1, -1) && !np_module_move(a, 4, 1) && !np_module_move(a, 3, 1));
  expect(a, "8,9|A|-|F");
  /* Ordered block placed at its port's first pages. */
  CHECK(np_module_load(a, "ORDER.MOD"));
  expect(a, "8,9|A|C,D|F");
  CHECK(np_module_move(a, 3, 1));                 /* ORDER <-> ODD */
  expect(a, "8,9|A|D|E,F");                     /* port 3 odd page D; port 4 block E,F */
  /* A fixed-address module cannot change port: rejected, nothing changes. */
  np_close(a); a = np_open(argv[1]); CHECK(a);
  CHECK(np_module_load(a, "ANYA.MOD") && np_module_load(a, "FIXC.MOD"));
  expect(a, "8|-|C|-");                         /* fixed page C => port 3 */
  CHECK(!np_module_move(a, 3, -1) && !np_module_move(a, 3, 1));
  expect(a, "8|-|C|-");

  /* New: keep modules (memory cleared) or remove them (V41 File/New prompt). */
  uint64_t v = 0x123456789abULL, r = 0;
  CHECK(sim_write_ram(a->sim, 0x0f0, &v));
  CHECK(np_hp41_new(a, false));
  expect(a, "8|-|C|-");
  CHECK(sim_read_ram(a->sim, 0x0f0, &r) && r == 0);
  CHECK(np_hp41_new(a, true));
  expect(a, "-|-|-|-");

  /* LOD export follows the reordered configuration; import restores it. */
  np_close(a); a = np_open(argv[1]); CHECK(a);
  CHECK(np_module_load(a, "ANYA.MOD") && np_module_load(a, "ANYB.MOD"));
  CHECK(np_module_move(a, 2, -1));
  expect(a, "8|A|-|-");
  CHECK(!strcmp(title_in(a, 1), "ANYB") && !strcmp(title_in(a, 2), "ANYA"));
  CHECK(np_hp41_export_lod(a, "order.lod"));
  FILE *f = fopen("order.lod", "r"); CHECK(f);
  char line[512]; int b_at = -1, a_at = -1, n = 0;
  while (fgets(line, sizeof line, f)) {
    if (!strncmp(line, "$MODULE", 7)) {
      if (strstr(line, "ANYB")) b_at = n;
      if (strstr(line, "ANYA")) a_at = n;
      n++;
    }
  }
  fclose(f);
  printf("  LOD $MODULE order: ANYB at %d, ANYA at %d\n", b_at, a_at);
  CHECK(b_at >= 0 && a_at > b_at);
  np_app *b = np_open(argv[1]); CHECK(b);
  CHECK(np_hp41_import_lod(b, "order.lod"));
  CHECK(!strcmp(title_in(b, 1), "ANYB") && !strcmp(title_in(b, 2), "ANYA"));
  expect(b, "8|A|-|-");
  np_close(b);

  /* V41 configuration naming an explicit page: imported to exactly that page. */
  f = fopen("explicit.lod", "w"); CHECK(f);
  fprintf(f, "$MODULE NUT-%s\n$MODULE FIXC\n$MODULE ANYA\n", a->kml->model + 2);
  fclose(f);
  b = np_open(argv[1]); CHECK(b);
  CHECK(np_hp41_import_lod(b, "explicit.lod"));
  CHECK(!strcmp(title_in(b, 3), "FIXC"));
  expect(b, "8|-|C|-");
  np_close(b);
  /* Two modules naming the same explicit page: rejected, with the reason. */
  f = fopen("conflict.lod", "w"); CHECK(f);
  fprintf(f, "$MODULE NUT-%s\n$MODULE FIXC\n$MODULE FIXC2\n", a->kml->model + 2);
  fclose(f);
  b = np_open(argv[1]); CHECK(b);
  CHECK(np_module_load(b, "ANYA.MOD"));
  CHECK(!np_hp41_import_lod(b, "conflict.lod"));
  printf("  rejection: %s\n", np_hp41_lod_error());
  CHECK(strstr(np_hp41_lod_error(), "Module FIXC2 needs its fixed page C (bank 1)") &&
        strstr(np_hp41_lod_error(), "occupied by FIXC") && strstr(np_hp41_lod_error(), "nothing was relocated"));
  expect(b, "8|-|-|-");                        /* the failed import left the calculator unchanged */
  np_close(b);

  /* A saved session keeps explicit pages exactly. */
  CHECK(np_module_load(a, "FIXC.MOD"));
  expect(a, "8|A|C|-");
  CHECK(np_state_save(a, "order-state.xml"));
  b = np_open(argv[1]); CHECK(b);
  CHECK(np_state_restore(b, "order-state.xml"));
  expect(b, "8|A|C|-");
  np_close(b);
  np_close(a);
  const char *files[] = {"ANYA.MOD", "ANYB.MOD", "PAIR.MOD", "ODD.MOD", "ORDER.MOD", "FIXC.MOD", "FIXC2.MOD",
                         "order.lod", "explicit.lod", "conflict.lod", "order-state.xml"};
  for (unsigned i = 0; i < sizeof files / sizeof files[0]; i++) remove(files[i]);
  printf("module order and explicit pages: %d checks PASS\n", checks);
  return 0;
}
