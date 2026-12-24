/* SPDX-License-Identifier: GPL-2.0-or-later */
#include "app.h"
#include "trace.h"
#include "state_io.h"
#include "mod1_file.h"
#include <string.h>
#define CHECK(x)                                                               \
  do {                                                                         \
    if (!(x)) {                                                                \
      fprintf(stderr, "module test: %s failed\n", #x);                         \
      np_close(a);                                                             \
      return 1;                                                                \
    }                                                                          \
  } while (0)
static bool make_mod2(const char *path) {
  FILE *in = fopen(path, "rb"), *out = fopen("module-v2.mod", "wb");
  if (!in || !out) {
    if (in)
      fclose(in);
    if (out)
      fclose(out);
    return false;
  }
  mod1_file_header_t h;
  bool ok = mod1_read_file_header(in, &h);
  memcpy(h.FileFormat, "MOD2", 5);
  if (ok)
    ok = fwrite(&h, 1, MOD1_HEADER_SIZE, out) == MOD1_HEADER_SIZE;
  for (unsigned i = 0; ok && i < h.NumPages; i++) {
    mod1_file_page_t p;
    ok = mod1_read_page(in, &p);
    if (!ok)
      break;
    ok = fwrite(&p, 1, 36, out) == 36;
    for (unsigned j = 0; ok && j < 1024; j++) {
      const uint8_t *b = &p.Image[j * 5];
      unsigned w[] = {
          b[0] | ((b[1] & 3) << 8), (b[1] >> 2) | ((b[2] & 15) << 6),
          (b[2] >> 4) | ((b[3] & 63) << 4), (b[3] >> 6) | (b[4] << 2)};
      for (unsigned k = 0; k < 4; k++) {
        if (fputc(w[k] >> 8, out) == EOF || fputc(w[k] & 255, out) == EOF)
          ok = false;
      }
    }
    if (fwrite(p.PageCustom, 1, 32, out) != 32)
      ok = false;
  }
  fclose(in);
  if (fclose(out))
    ok = false;
  return ok;
}
int main(int argc, char **argv) {
  if (argc != 3)
    return 2;
  np_app *a = np_open(argv[1]);
  if (!a)
    return 1;
  CHECK(np_module_load(a, argv[2]));
  CHECK(a->printer_chip);
  plugin_module_t *m = sim_get_next_module(a->sim, NULL);
  CHECK(m);
  CHECK(!sim_get_next_module(a->sim, m));
  sim_advance(a->sim, 20000);
  CHECK(np_state_save(a, "module-test.nst"));
  CHECK(np_state_restore(a, "module-test.nst"));
  m=sim_get_next_module(a->sim,NULL);
  CHECK(m);CHECK(!sim_get_next_module(a->sim, m));
  np_close(a);
  a = np_open(argv[1]);
  CHECK(a);
  CHECK(np_state_restore(a, "module-test.nst"));
  np_peripherals_bind(a);
  CHECK(sim_get_next_module(a->sim, NULL));
  CHECK(a->printer_chip);
  sim_advance(a->sim, 20000);
  remove("module-test.nst");
  CHECK(make_mod2(argv[2]));
  np_app *other = np_open(argv[1]);
  CHECK(other);
  CHECK(np_module_load(other, "module-v2.mod"));
  for (unsigned address = 0; address < 65536; address++) {
    uint16_t left = 0, right = 0;
    bool l = sim_read_rom(a->sim, 0, address, &left),
         r = sim_read_rom(other->sim, 0, address, &right);
    CHECK(l == r);
    if (l)
      CHECK(left == right);
  }
  np_close(other);
  /* Unsupported high bits in MOD2 words must reject before installing a page.
   */
  FILE *bad = fopen("module-v2.mod", "r+b");
  CHECK(bad);
  CHECK(!fseek(bad, MOD1_HEADER_SIZE + 36, SEEK_SET));
  CHECK(fputc(0xff, bad) != EOF);
  fclose(bad);
  other = np_open(argv[1]);
  CHECK(other);
  CHECK(!np_module_load(other, "module-v2.mod"));
  CHECK(!sim_get_next_module(other->sim, NULL));
  CHECK(np_module_load(other, argv[2]));
  np_close(other);
  remove("module-v2.mod");
  CHECK(np_trace_start(a,"module-remove-trace.log",false,0,4096));
  CHECK(!np_module_remove(a, 5));
  CHECK(np_module_remove(a, 1));
  CHECK(a->trace==NULL);
  np_trace_stop(a);
  remove("module-remove-trace.log");
  CHECK(!sim_get_next_module(a->sim, NULL));
  CHECK(!a->printer_chip);
  sim_advance(a->sim, 100000);
  CHECK(np_render(a));
  CHECK(np_module_load(a, argv[2]));
  CHECK(a->printer_chip);
  /* An instruction the printer's chip does not have, after the printer is
     selected (user microcode, a damaged state): the calculator goes on. */
  chip_t *cpu = sim_get_next_chip(a->sim, NULL);
  uint64_t value;
  rom_word_t word = 0;
  addr_t at = 0x0100;
  while (sim_read_rom(a->sim, 0, at, &word) &&
         ((word & 0x3f) == 3 || word == 5 || word == 7 || word == 0x3a || !(word & 1)))
    at++;
  CHECK(sim_read_rom(a->sim, 0, at, &word));
  value = at;
  CHECK(sim_write_register(a->sim, cpu, sim_find_register(a->sim, cpu, "pc"), 0, &value));
  value = 9;
  CHECK(sim_write_register(a->sim, cpu, sim_find_register(a->sim, cpu, "selpf"), 0, &value));
  value = inst_nut_selpf;
  CHECK(sim_write_register(a->sim, cpu, sim_find_register(a->sim, cpu, "inst_state"), 0, &value));
  value = 1;
  CHECK(sim_write_register(a->sim, cpu, sim_find_register(a->sim, cpu, "awake"), 0, &value));
  sim_advance(a->sim, 1); /* that one instruction */
  CHECK(sim_read_register(a->sim, cpu, sim_find_register(a->sim, cpu, "inst_state"), 0, &value));
  CHECK(value == inst_normal);
  np_close(a);
  return 0;
}
