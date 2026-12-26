/* SPDX-License-Identifier: GPL-2.0-or-later
 * The HP-41 program list (Program Memory) shows programs typed on the
 * keyboard. A program keyed in on a fresh calculator ends at the permanent
 * .END., not at an END, and used to be left out ("no programs available").
 * Headless, real HP-41CX ROM. usage: np-hp41-program-catalog-test <41cx.kml>
 */
#include "app.h"
#include "arch.h"
#include "hp41_program.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
static np_app *a;
static double rate;
#define CHECK(c) do { if (!(c)) { fprintf(stderr, "FAIL line %d: %s; display=[%s]\n", __LINE__, #c, np_display_text(a)); exit(1); } } while (0)
static void run(double seconds) { sim_advance(a->sim, (uint64_t)(seconds * rate)); }
static void key(int k) { sim_key(a->sim, k, true); sim_advance(a->sim, 1000); sim_key(a->sim, k, false); sim_advance(a->sim, 5000); }
static void shift_key(int k) { key(31); key(k); }
static void text(const char *s) {
  for (; *s; s++) { np_key(a, *s, true); sim_advance(a->sim, 1000); np_key(a, *s, false); sim_advance(a->sim, 5000); }
}
static void alpha(const char *s) { key(4); text(s); key(4); }
static np_app *fresh(const char *kml) {
  np_app *calc = np_open(kml);
  if (!calc) exit(3);
  a = calc;
  rate = calcdef_get_clock_frequency(sim_get_calcdef(a->sim)) /
         get_arch_info(calcdef_get_arch(sim_get_calcdef(a->sim)))->word_length;
  CHECK(np_set_speed(a, 1));
  run(1); key(44); run(0.5);                   /* ON, clear MEMORY LOST */
  return calc;
}
int main(int argc, char **argv) {
  if (argc != 2) return 2;
  fresh(argv[1]);
  np_program_info items[8];
  CHECK(np_hp41_programs(a, items, 8) == 0);    /* empty memory: nothing listed */
  /* PRGM, LBL "AB", 1, +, PRGM: no GTO .., so the program ends at .END. */
  key(3); run(0.3);
  shift_key(33); alpha("ab"); run(0.3);
  text("1"); key(61); run(0.3);                 /* 1 + (key 61 is +) */
  key(3); run(0.5);
  size_t count = np_hp41_programs(a, items, 8);
  fprintf(stderr, "typed program: %zu listed, first [%s] %zu bytes\n", count,
          count ? items[0].name : "", count ? items[0].bytes : 0);
  CHECK(count == 1 && !strcmp(items[0].name, "AB"));
  /* LBL "AB" (6 bytes), 1, + and END (3 bytes), plus any NULLs the
     calculator keeps between lines */
  CHECK(items[0].bytes >= 11 && items[0].bytes <= 20);
  char path[] = "hp41-catalog-ab.raw";
  CHECK(np_hp41_export_program(a, path, 0));
  FILE *f = fopen(path, "rb"); CHECK(f);
  unsigned char raw[64]; size_t n = fread(raw, 1, sizeof raw, f); fclose(f);
  CHECK(n == items[0].bytes && raw[n - 3] == 0xc0 && raw[n - 1] < 0xf0); /* closed by an END */
  /* The exported program imports into a fresh calculator and is listed. */
  np_close(a);
  fresh(argv[1]);
  CHECK(np_hp41_import_raw(a, path));
  CHECK(np_hp41_programs(a, items, 8) == 1 && !strcmp(items[0].name, "AB"));
  /* Run it: XEQ "AB" with 41 in X gives 42. */
  text("41"); key(32); alpha("ab"); run(1.5);
  CHECK(strstr(np_display_text(a), "42"));
  remove(path);
  np_close(a);

  /* The last step's own bytes are kept: GTO 01 ends with its jump byte, a null, and a
     text line can reach up to .END. with no null after it. */
  static const struct { bool go; const char *text; size_t length; uint8_t bytes[16]; } last[] = {
    {true, "", 11, {0xc0, 0, 0xf3, 0, 'A', 'B', 0xb2, 0, 0xc0, 0, 0x0d}},
    {false, "abcd", 14, {0xc0, 0, 0xf3, 0, 'A', 'B', 0xf4, 'A', 'B', 'C', 'D', 0xc0, 0, 0x0d}},
  };
  for (size_t i = 0; i < sizeof last / sizeof last[0]; i++) {
    fresh(argv[1]);
    key(3); run(0.3);
    shift_key(33); alpha("ab"); run(0.3);
    if (last[i].go) { shift_key(34); text("01"); }
    else alpha(last[i].text);
    run(0.3); key(3); run(0.5);
    uint8_t got[64];
    size_t want = last[i].length;
    size_t n41 = np_hp41_program_bytes(a, 0, got, sizeof got);
    fprintf(stderr, "ends in %s:", last[i].go ? "GTO 01" : "a text");
    for (size_t k = 0; k < n41; k++) fprintf(stderr, " %02x", got[k]);
    fprintf(stderr, "\n");
    CHECK(np_hp41_programs(a, NULL, 0) == 1);
    CHECK(n41 == want && !memcmp(got, last[i].bytes, want));
    np_close(a);
  }
  puts("PASS a program typed on the keyboard (ending at .END.) is listed, exported with END, re-imported and run");
  return 0;
}
