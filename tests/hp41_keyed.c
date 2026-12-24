/* SPDX-License-Identifier: GPL-2.0-or-later
 * HP-41 keyed-in program through the real ROM: keys a sequence into program
 * memory of an emulated 41CV (PRGM mode), then exports the program as RAW and
 * prints its bytes in hex. This is the ROM compiling keystrokes, independent of
 * any table: used to check mnemonic -> byte compiles.
 *
 *   np-hp41-keyed <41cv.kml> <step> ...
 *
 * Steps (run in order, starting in RUN mode with empty memory; PRGM is pressed
 * first and last): k<NN> presses physical key code NN; t<text> types text as
 * host characters (digits and the ALPHA keyboard); r<seconds> runs the emulation;
 * M<path> plugs a module in (give these first, they load before the calculator starts).
 * Output: the RAW program bytes, hex.
 */
#include "app.h"
#include "arch.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>
static np_app *a;
static double rate;
static void run(double s) { sim_advance(a->sim, (uint64_t)(s * rate)); }
static void key(int k) { sim_key(a->sim, k, true); sim_advance(a->sim, 3000); sim_key(a->sim, k, false); sim_advance(a->sim, 30000); }
static void text(const char *s) {
  for (; *s; s++) { np_key(a, *s, true); sim_advance(a->sim, 3000); np_key(a, *s, false); sim_advance(a->sim, 30000); }
}
int main(int argc, char **argv) {
  if (argc < 3) { fprintf(stderr, "usage: %s <41cv.kml> <step>...\n", argv[0]); return 2; }
  a = np_open_for_keyboard(argv[1]);
  if (!a) return 3;
  for (int i = 2; i < argc; i++)
    if (argv[i][0] == 'M' && !np_module_load(a, argv[i] + 1)) { fprintf(stderr, "module %s not loaded\n", argv[i] + 1); return 3; }
  rate = calcdef_get_clock_frequency(sim_get_calcdef(a->sim)) /
         get_arch_info(calcdef_get_arch(sim_get_calcdef(a->sim)))->word_length;
  if (!np_set_speed(a, 1)) return 3;
  run(1); key(44); run(0.5);                  /* ON, clear MEMORY LOST */
  key(3); run(0.3);                           /* PRGM */
  for (int i = 2; i < argc; i++) {
    const char *s = argv[i];
    if (s[0] == 'k') { key(atoi(s + 1)); run(0.2); }
    else if (s[0] == 't') { text(s + 1); run(0.2); }
    else if (s[0] == 'r') run(atof(s + 1));
    else if (s[0] == 'M') continue;
    else { fprintf(stderr, "bad step %s\n", s); return 2; }
  }
  key(3); run(0.5);                           /* PRGM off: the program ends at .END. */
  char path[] = "/tmp/np-hp41-keyed-XXXXXX";
  int fd = mkstemp(path);
  if (fd < 0) return 5;
  close(fd);
  np_program_info items[8];
  size_t n = np_hp41_programs(a, items, 8);
  if (!n || !np_hp41_export_program(a, path, 0)) { fprintf(stderr, "no program\n"); remove(path); return 4; }
  FILE *f = fopen(path, "rb");
  unsigned char buf[8192];
  size_t got = f ? fread(buf, 1, sizeof buf, f) : 0;
  if (f) fclose(f);
  remove(path);
  for (size_t i = 0; i < got; i++) printf("%02x", buf[i]);
  printf("\n");
  np_close(a);
  return 0;
}
