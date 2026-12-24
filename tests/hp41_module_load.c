/* SPDX-License-Identifier: GPL-2.0-or-later
 * Every bundled third-party HP-41 module loads. Its file
 * validates with src/mod1_file.c (the header and every page record, the size
 * the header gives), it plugs into port 1 of an HP-41CV through
 * np_module_install, the calculator runs with it and is named by its own
 * entry in the port, and it comes out again. One module at a time, in
 * np_standard_modules order; each refusal is reported with its reason.
 * usage: np-hp41-module-load-test <41cv.kml> <modules dir>
 */
#include "app.h"
#include "arch.h"
#include "hp41_ports.h"
#include "hp41_power.h"
#include "mod1_file.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

static np_app *a;
static double rate;
static void run(double seconds) { sim_advance(a->sim, (uint64_t)(seconds * rate)); }

/* The file as the loader reads it: header, then each page record. */
static bool valid(const char *path, char *why, size_t size) {
  FILE *f = fopen(path, "rb");
  if (!f) { snprintf(why, size, "cannot open"); return false; }
  fseek(f, 0, SEEK_END);
  long bytes = ftell(f);
  fseek(f, 0, SEEK_SET);
  mod1_file_header_t h;
  bool ok = mod1_read_file_header(f, &h) && mod1_validate_file_header(&h, (size_t)bytes);
  if (!ok) snprintf(why, size, "header");
  bool mod2 = ok && !memcmp(h.FileFormat, "MOD2", 4);
  for (unsigned i = 0; ok && i < h.NumPages; i++) {
    mod1_file_page_t page;
    ok = (mod2 ? mod2_read_page(f, &page) : mod1_read_page(f, &page)) && mod1_validate_page(&page);
    if (!ok) snprintf(why, size, "page record %u", i);
  }
  fclose(f);
  return ok;
}

int main(int argc, char **argv) {
  if (argc != 3) { fprintf(stderr, "usage: %s <41cv.kml> <modules dir>\n", argv[0]); return 2; }
  a = np_open_for_keyboard(argv[1]);
  if (!a) { fprintf(stderr, "FAIL: cannot open %s\n", argv[1]); return 1; }
  rate = calcdef_get_clock_frequency(sim_get_calcdef(a->sim)) / get_arch_info(calcdef_get_arch(sim_get_calcdef(a->sim)))->word_length;
  run(1);
  unsigned tried = 0, failed = 0;
  for (unsigned i = 0; i < np_standard_module_count; i++) {
    const np_standard_module *s = &np_standard_modules[i];
    if (!strncmp(s->name, "HP ", 3)) continue;
    tried++;
    char path[4096], why[600] = "";
    snprintf(path, sizeof path, "%s/%s", argv[2], s->file);
    bool ok = valid(path, why, sizeof why);
    if (ok) ok = np_module_install(a, path, 1, why, sizeof why);
    if (ok) {
      run(1);
      np_port_module ports[4];
      char label[96] = "";
      ok = np_ports_current(a, ports) && ports[0].present;
      if (ok) np_port_module_label(&ports[0], label, sizeof label);
      if (ok && strcmp(label, s->name)) { snprintf(why, sizeof why, "port 1 is named \"%s\"", label); ok = false; }
      if (!np_module_remove_checked(a, 1, why, sizeof why)) ok = false;
      else if (np_ports_current(a, ports) && ports[0].present) { snprintf(why, sizeof why, "still in port 1"); ok = false; }
      run(0.5);
    }
    printf("%s %-16s %s%s%s\n", ok ? "ok  " : "FAIL", s->file, s->name, ok ? "" : ": ", ok ? "" : why);
    failed += !ok;
  }
  np_close(a);
  printf("hp41 module load: %u of %u third-party modules validate, plug in and come out%s\n",
         tried - failed, tried, failed ? "; FAILED" : "");
  return failed ? 1 : 0;
}
