/* SPDX-License-Identifier: GPL-2.0-or-later */
#include "app.h"
#include "mod1_file.h"
#include <string.h>
#define CHECK(x)                                                               \
  do {                                                                         \
    if (!(x)) {                                                                \
      fprintf(stderr, "placement line %d: %s\n", __LINE__, #x);                \
      np_close(a);                                                             \
      return 1;                                                                \
    }                                                                          \
  } while (0)
typedef struct {
  unsigned position, group, bank, ram;
} page;
static bool fixture(const char *name, const page *pages, unsigned count) {
  FILE *f = fopen(name, "wb");
  if (!f)
    return false;
  mod1_file_header_t h = {0};
  memcpy(h.FileFormat, "MOD1", 5);
  strcpy(h.Title, "Module placement regression fixture");
  h.NumPages = count;
  bool ok = fwrite(&h, 1, sizeof h, f) == sizeof h;
  for (unsigned i = 0; i < count && ok; i++) {
    mod1_file_page_t p = {0};
    p.Page = pages[i].position;
    p.PageGroup = pages[i].group;
    p.Bank = pages[i].bank;
    p.WriteProtect = 1;
    p.RAM = pages[i].ram;
    p.Image[0] = i + 1;
    ok = fwrite(&p, 1, sizeof p, f) == sizeof p;
  }
  if (fclose(f))
    ok = false;
  return ok;
}
static bool word(np_app *a, unsigned bank, unsigned page, unsigned expected) {
  uint16_t v = 0;
  return sim_read_rom(a->sim, bank, page * 4096, &v) && v == expected;
}
int main(int argc, char **argv) {
  if (argc < 2 || argc > 3)
    return 2;
  np_app *a = np_open(argv[1]);
  CHECK(a);
  if (argc == 3) {
    CHECK(np_module_load(a, argv[2]));
    sim_advance(a->sim, 100000);
    CHECK(np_render(a));
    CHECK(np_state_save(a, "placement.nst"));
    CHECK(np_state_restore(a, "placement.nst"));
    CHECK(sim_get_next_module(a->sim, NULL));
    remove("placement.nst");
    np_close(a);
    return 0;
  }
  const page fixed[] = {{14, 0, 1}};
  CHECK(fixture("fixed.mod", fixed, 1));
  CHECK(np_module_load(a, "fixed.mod"));
  CHECK(plugin_module_get_port(sim_get_next_module(a->sim, NULL)) == 4);
  CHECK(word(a, 0, 14, 1));
  CHECK(np_hp41_export_lod(a, "fixed.lod"));
  CHECK(np_hp41_import_lod(a, "fixed.lod"));
  CHECK(word(a, 0, 14, 1));
  CHECK(np_module_remove(a, 4));
  remove("fixed.lod");
  const page ordered[] = {{POSITION_ORDERED, 1, 1},
                          {POSITION_ORDERED, 1, 1},
                          {POSITION_ORDERED, 1, 1},
                          {POSITION_ORDERED, 1, 1}};
  CHECK(fixture("ordered.mod", ordered, 4));
  CHECK(np_module_load(a, "ordered.mod"));
  for (unsigned i = 0; i < 4; i++)
    CHECK(word(a, 0, 8 + i, i + 1));
  const page any[] = {{POSITION_ANY, 0, 1}};
  CHECK(fixture("any.mod", any, 1));
  CHECK(np_module_load(a, "any.mod"));
  CHECK(word(a, 0, 12, 1));
  const page banks[] = {{POSITION_ODD, 1, 1},
                        {POSITION_EVEN, 1, 1},
                        {POSITION_EVEN, 1, 2},
                        {POSITION_ODD, 1, 2}};
  CHECK(fixture("banks.mod", banks, 4));
  CHECK(np_module_load(a, "banks.mod"));
  CHECK(sim_get_rom_page_origin(a->sim, 0, 15) == 0);
  CHECK(sim_get_rom_page_origin(a->sim, 0, 14) == 1);
  CHECK(sim_get_rom_page_origin(a->sim, 1, 14) == 2);
  CHECK(sim_get_rom_page_origin(a->sim, 1, 15) == 3);
  CHECK(word(a, 0, 15, 1));
  CHECK(word(a, 0, 14, 2));
  CHECK(word(a, 1, 14, 3));
  CHECK(word(a, 1, 15, 4));
  CHECK(sim_get_rom_page_origin(a->sim, 1, 15) == 3);
  CHECK(np_state_save(a, "placement.nst"));
  CHECK(np_state_restore(a, "placement.nst"));
  CHECK(word(a, 0, 8, 1));
  CHECK(word(a, 0, 12, 1));
  CHECK(word(a, 1, 15, 4));
  CHECK(sim_get_rom_page_origin(a->sim, 1, 15) == 3);
  const page mixed[] = {{POSITION_ORDERED, 1, 1}, {POSITION_UPPER, 1, 1}};
  CHECK(fixture("mixed.mod", mixed, 2));
  CHECK(!np_module_load(a, "mixed.mod"));
  CHECK(word(a, 0, 8, 1));
  CHECK(word(a, 1, 15, 4));
  CHECK(sim_get_rom_page_origin(a->sim, 1, 15) == 3);
  np_close(a);
  a = np_open(argv[1]);
  CHECK(a);
  const page reversed[] = {{POSITION_UPPER, 1, 1},
                           {POSITION_LOWER, 1, 1},
                           {POSITION_UPPER, 2, 1},
                           {POSITION_LOWER, 2, 1}};
  CHECK(fixture("reversed.mod", reversed, 4));
  CHECK(np_module_load(a, "reversed.mod"));
  CHECK(word(a, 0, 9, 1));
  CHECK(word(a, 0, 8, 2));
  CHECK(sim_get_rom_page_origin(a->sim, 0, 9) == 0);
  CHECK(sim_get_rom_page_origin(a->sim, 0, 8) == 1);
  CHECK(sim_get_rom_page_origin(a->sim, 0, 11) == 2);
  CHECK(sim_get_rom_page_origin(a->sim, 0, 10) == 3);
  CHECK(word(a, 0, 11, 3));
  CHECK(word(a, 0, 10, 4));
  np_close(a);
  a = np_open(argv[1]);
  CHECK(a);
  /* V41 HepaxAdv: independently anchored EVEN/ODD and ORDERED families
     share a PageGroup. Four ROM banks overlay the first of four RAM pages. */
  const page advanced[] = {{POSITION_EVEN,1,1,0}, {POSITION_EVEN,1,2,0},
    {POSITION_EVEN,1,3,0}, {POSITION_EVEN,1,4,0}, {POSITION_EVEN,1,1,1},
    {POSITION_ODD,1,1,1}, {POSITION_ORDERED,1,1,1}, {POSITION_ORDERED,1,1,1}};
  CHECK(fixture("advanced.mod", advanced, 8));
  CHECK(np_module_load(a,"advanced.mod"));
  for(unsigned bank=0;bank<4;bank++) CHECK(word(a,bank,8,bank+1));
  CHECK(word(a,4,8,5));
  CHECK(word(a,0,9,6));CHECK(word(a,0,10,7));CHECK(word(a,0,11,8));
  CHECK(!sim_get_page_info(a->sim,4,9,NULL,NULL,NULL));
  CHECK(np_state_save(a,"placement.nst"));
  CHECK(np_state_restore(a,"placement.nst"));
  CHECK(word(a,4,8,5));CHECK(word(a,0,11,8));
  np_close(a);a=np_open(argv[1]);CHECK(a);
  /* Fragment every even/odd pair's ordered tail; no RAM-on-RAM overlay
     may make this otherwise impossible eight-image placement appear to fit. */
  const page blockers[]={{10,0,1,1},{12,0,1,1},{14,0,1,1}};
  CHECK(fixture("blocked-a.mod",blockers,1));CHECK(np_module_load(a,"blocked-a.mod"));
  CHECK(fixture("blocked-b.mod",blockers+1,1));CHECK(np_module_load(a,"blocked-b.mod"));
  CHECK(fixture("blocked-c.mod",blockers+2,1));CHECK(np_module_load(a,"blocked-c.mod"));
  CHECK(!np_module_load(a,"advanced.mod"));
  CHECK(word(a,0,10,1));CHECK(word(a,0,12,1));CHECK(word(a,0,14,1));
  CHECK(!sim_get_page_info(a->sim,0,8,NULL,NULL,NULL));
  np_close(a);a=np_open(argv[1]);CHECK(a);
  page full[8];
  for (unsigned i = 0; i < 8; i++)
    full[i] = (page){POSITION_ORDERED, 1, 1};
  CHECK(fixture("full.mod", full, 8));
  CHECK(np_module_load(a, "full.mod"));
  CHECK(!np_module_load(a, "any.mod"));
  for (unsigned i = 0; i < 8; i++)
    CHECK(word(a, 0, 8 + i, i + 1));
  np_close(a);
  const char *files[] = {"fixed.mod", "ordered.mod",  "any.mod",
                         "banks.mod", "mixed.mod",    "reversed.mod",
                         "full.mod", "advanced.mod", "blocked-a.mod", "blocked-b.mod", "blocked-c.mod", "placement.nst"};
  for (unsigned i = 0; i < sizeof files / sizeof *files; i++)
    remove(files[i]);
  return 0;
}
