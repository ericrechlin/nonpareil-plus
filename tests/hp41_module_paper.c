/* SPDX-License-Identifier: GPL-2.0-or-later */
/* The HP-41's printer paper keeps its contents when
   modules are plugged in, replaced, moved or removed, on every frontend (each
   makes module changes through np_hp41_rebuild_powered_off, which used to
   clear the tape with the simulator). Prints with the 82143A, changes the
   modules and compares the tape byte for byte and as its export shows it;
   printing afterwards adds to the kept tape. The paper is the printer's, not
   the simulator's, so Open State and V41 File/New keep it too: only Clear
   (np_paper_clear) or closing the calculator empties it.
   usage: np-hp41-module-paper-test <calculators root with modules/> */
#include "test_model_face.h"
#include "app.h"
#include "hp41_ports.h"
#include "hp41_power.h"
#include "arch.h"
#include "digit_ops.h"
#include "proc_int.h"
#include "proc_nut.h"
#include "helios.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

static np_app *a;
static char root[4096], why[600];
#define CHECK(c) do { if (!(c)) { \
  fprintf(stderr, "FAIL line %d: %s; paper_lines=%u why=[%s]\n", __LINE__, #c, a ? a->paper_lines : 0, why); \
  exit(1); } } while (0)

/* The bundled module file of the module a Modules window lists under this
   name (np_standard_modules: name, or part for the HP modules). */
static const char *module(const char *name) {
  static char path[8192];
  for (unsigned i = 0; i < np_standard_module_count; i++)
    if (!strcmp(np_standard_modules[i].name, name) || !strcmp(np_standard_modules[i].part, name)) {
      snprintf(path, sizeof path, "%s/modules/%s", root, np_standard_modules[i].file);
      return path;
    }
  fprintf(stderr, "no %s\n", name); exit(2);
}
/* One printed line through the 82143A, as the ROM's print routines drive it
   (tests/thermal_udp.c): each byte to the printer buffer, then end of line. */
static void print_byte(uint8_t value) {
  nut_reg_t *n = get_chip_data(sim_get_next_chip(a->sim, NULL));
  CHECK(n && n->helios_chip && a->printer_chip == n->helios_chip);
  n->c[0] = value & 15; n->c[1] = value >> 4;
  n->selpf_fcn[HELIOS_NPIC_PERTCT_ADDR](a->sim, 0x007);
}
static void print_line(const char *text) {
  for (const char *p = text; *p; p++) print_byte((uint8_t)*p);
  print_byte(0xe0);   /* end of line: the printer prints what the buffer holds */
}
/* The tape as first printed: its bytes, and the PBM the paper windows save. */
static uint8_t *tape;
static unsigned lines;
static char *export;
static char *slurp(const char *path) {
  FILE *f = fopen(path, "rb"); CHECK(f);
  fseek(f, 0, SEEK_END); long n = ftell(f); fseek(f, 0, SEEK_SET);
  char *t = malloc((size_t)n + 1); CHECK(t && fread(t, 1, (size_t)n, f) == (size_t)n);
  t[n] = 0; fclose(f); return t;
}
static void remember(void) {
  lines = a->paper_lines;
  CHECK(lines > 0);
  free(tape); tape = malloc((size_t)lines * NP_PAPER_WIDTH); CHECK(tape);
  memcpy(tape, a->paper, (size_t)lines * NP_PAPER_WIDTH);
  CHECK(np_paper_save(a, "module-paper.pbm"));
  free(export); export = slurp("module-paper.pbm");
}
static void kept(const char *change) {
  CHECK(a->paper_lines == lines);
  CHECK(!memcmp(a->paper, tape, (size_t)lines * NP_PAPER_WIDTH));
  CHECK(np_paper_save(a, "module-paper-after.pbm"));
  char *now = slurp("module-paper-after.pbm");
  CHECK(!strcmp(now, export));
  free(now);
  fprintf(stderr, "  kept across %s: %u lines, %zu export bytes\n", change, lines, strlen(export));
}
static void install(const char *part, int port) {
  why[0] = 0;
  CHECK(np_module_install(a, module(part), port, why, sizeof why));
}
static void unplug(int port) {
  why[0] = 0;
  CHECK(np_module_remove_checked(a, port, why, sizeof why));
}
int main(int argc, char **argv) {
  if (argc != 2) return 2;
  snprintf(root, sizeof root, "%s", argv[1]);
  char kml[8192]; snprintf(kml, sizeof kml, "%s/41cv" NP_TEST_MODEL_SUFFIX "/41cv.kml", root);
  a = np_open(kml); CHECK(a);
  double rate = calcdef_get_clock_frequency(sim_get_calcdef(a->sim)) /
                get_arch_info(calcdef_get_arch(sim_get_calcdef(a->sim)))->word_length;
  CHECK(np_set_speed(a, 1));
  sim_advance(a->sim, (uint64_t)(2 * rate));      /* the power-up routine */
  CHECK(!a->printer_chip);
  install("82143A", 1);                           /* plug in the printer */
  CHECK(a->printer_chip);
  print_line("ISSUE 29");
  print_line("ITEM 367");
  print_line("KEPT PAPER");
  CHECK(a->paper_lines == 3);
  remember();

  install("82182A", 2);                           /* plug in beside it */
  kept("plugging in the Time module");
  install("82104A", 4);                           /* port 4 only: the card reader */
  kept("plugging in the Card Reader");
  install("82153A", 3);
  kept("plugging in the Barcode Wand");
  why[0] = 0;
  CHECK(np_module_move_to(a, 2, 3, why, sizeof why));
  kept("moving the Time module to port 3");
  unplug(4);
  kept("removing the Card Reader");
  install("PPC ROM", 4);
  kept("plugging in the PPC ROM");
  unplug(4);
  install("Advantage Application", 4);            /* replace what is in the port */
  kept("replacing the module in port 4");
  print_line("STILL PRINTS");                     /* the kept tape grows */
  CHECK(a->paper_lines == 4 && !memcmp(a->paper, tape, (size_t)3 * NP_PAPER_WIDTH));
  remember();

  /* Unplugging the printer takes the printer away, not its paper; plugging it
     back shows the tape again. */
  unplug(1);
  CHECK(!a->printer_chip);
  kept("removing the printer");
  install("82143A", 2);
  CHECK(a->printer_chip);
  kept("plugging the printer back in");
  print_line("AGAIN");
  CHECK(a->paper_lines == 5);
  remember();

  /* The tape is not the calculator's state: Open State and File/New keep it. */
  CHECK(np_state_save(a, "module-paper.nst"));
  CHECK(np_state_restore(a, "module-paper.nst"));
  kept("Open State");
  CHECK(np_hp41_new(a, false));
  kept("File/New");
  print_line("AFTER NEW");
  CHECK(a->paper_lines == 6);
  /* Clear is what empties it. */
  np_paper_clear(a);
  CHECK(a->paper_lines == 0);
  remove("module-paper.pbm"); remove("module-paper-after.pbm"); remove("module-paper.nst");
  np_close(a);
  return 0;
}
