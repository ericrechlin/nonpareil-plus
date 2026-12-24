/* SPDX-License-Identifier: GPL-2.0-or-later */
#include "app.h"
#include "mod1_file.h"
#include "state_io.h"
#include <string.h>
#define CHECK(x)                                                               \
  do {                                                                         \
    if (!(x)) {                                                                \
      fprintf(stderr, "memory module line %d: %s\n", __LINE__, #x);            \
      np_close(a);                                                             \
      return 1;                                                                \
    }                                                                          \
  } while (0)
static bool fixture(const char *path, unsigned main, unsigned extended) {
  mod1_file_header_t h = {0};
  memcpy(h.FileFormat, "MOD1", 5);
  strcpy(h.Title, "Native memory regression fixture");
  h.MemModules = main;
  h.XMemModules = extended;
  FILE *f = fopen(path, "wb");
  if (!f)
    return false;
  bool ok = fwrite(&h, 1, sizeof h, f) == sizeof h;
  if (fclose(f))
    ok = false;
  return ok;
}
int main(int argc, char **argv) {
  if (argc != 2)
    return 2;
  np_app *a = np_open(argv[1]);
  CHECK(a);
  sim_advance(a->sim, 100000);
  uint64_t value;
  CHECK(!sim_read_ram(a->sim, 0x100, &value));
  CHECK(fixture("quad-memory.mod", 4, 0));
  CHECK(np_module_load(a, "quad-memory.mod"));
  value = 0x123456789abcdeULL;
  CHECK(sim_write_ram(a->sim, 0x1ff, &value));
  CHECK(!np_module_load(a, "quad-memory.mod"));
  CHECK(fixture("extended-memory.mod", 0, 3));
  CHECK(np_module_load(a, "extended-memory.mod"));
  value = 0x9876543210abcdULL;
  CHECK(sim_write_ram(a->sim, 0x3ef, &value));
  CHECK(!sim_read_ram(a->sim, 0x200, &value));
  CHECK(!sim_read_ram(a->sim, 0x2f0, &value));
  CHECK(!sim_read_ram(a->sim, 0x3f0, &value));
  CHECK(np_state_save(a, "memory-module.nst"));
  np_close(a);
  a = np_open(argv[1]);
  CHECK(a);
  CHECK(np_state_restore(a, "memory-module.nst"));
  CHECK(sim_read_ram(a->sim, 0x1ff, &value));
  CHECK(value == 0x123456789abcdeULL);
  CHECK(sim_read_ram(a->sim, 0x3ef, &value));
  CHECK(value == 0x9876543210abcdULL);
  sim_t *original = a->sim;
  CHECK(!rename("extended-memory.mod", "extended-memory.hidden"));
  CHECK(!np_module_remove(a, 1));
  CHECK(a->sim == original);
  CHECK(sim_read_ram(a->sim, 0x1ff, &value));
  CHECK(value == 0x123456789abcdeULL);
  CHECK(!rename("extended-memory.hidden", "extended-memory.mod"));
  CHECK(np_module_remove(a, 1));
  CHECK(!sim_read_ram(a->sim, 0x1ff, &value));
  /* 0.16: the module that stays in its port keeps its memory (hp41_power.h). */
  CHECK(sim_read_ram(a->sim, 0x3ef, &value));
  CHECK(value == 0x9876543210abcdULL);
  sim_advance(a->sim, 100000);
  np_close(a);
  remove("quad-memory.mod");
  remove("extended-memory.mod");
  remove("memory-module.nst");
  return 0;
}
