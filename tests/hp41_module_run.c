/* SPDX-License-Identifier: GPL-2.0-or-later
 * A third-party module picked in the HP-41 Modules Browser
 * loads and runs. Each module is found as Select finds it (its catalog entry,
 * then the recents list the drop-downs read), plugged in with the Modules
 * windows' own call (np_module_install) and one of its functions is run from
 * the keyboard with XEQ, checking the result it leaves on the display.
 * SandMath and ToolBox4 call into Library 4 (page 04), so it is plugged in
 * with them, as their browser entries say. Modules of the later batches
 * from hp41.org's library run too, four of them converted from ROM images. HP's Service Module,
 * fixed at page 4, takes over the calculator and passes its own ROM, data storage and display tests.
 * NP_MODULE_RUN_TRACE=1 shows the
 * display after every key.
 * usage: np-hp41-module-run-test <41cv.kml> <modules dir>
 */
#include "app.h"
#include "arch.h"
#include "hp41_module_browser.h"
#include "hp41_power.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

static np_app *a;
static double rate;
static char why[400];
#define CHECK(x) do { if (!(x)) { fprintf(stderr, "FAIL line %d: %s (%s); display=[%s]\n", __LINE__, #x, why, \
  a ? np_display_text(a) : ""); exit(1); } } while (0)
enum { K_ALPHA = 4, K_SHIFT = 31, K_XEQ = 32, K_ENTER = 41, K_BACK = 44 };
static void run(double seconds) { sim_advance(a->sim, (uint64_t)(seconds * rate)); }
static void settle(void) {   /* until the display has stopped changing for 0.3 s (10 s at most) */
  char text[64] = "";
  for (double t = 0, stable = 0; t < 10 && stable < 0.3; t += 0.02) {
    run(0.02);
    const char *line = np_display_text(a);
    stable = strcmp(line, text) ? 0 : stable + 0.02;
    snprintf(text, sizeof text, "%s", line);
  }
}
static bool trace;
static void tap(int key) {
  sim_key(a->sim, key, true); run(0.1); sim_key(a->sim, key, false); run(0.1); settle();
  if (trace) printf("  key %d: [%s]\n", key, np_display_text(a));
}
static void type(const char *text, bool alpha) {   /* in Alpha mode a digit needs the shift key */
  for (; *text; text++) {
    if (alpha && *text >= '0' && *text <= '9') tap(K_SHIFT);
    np_key(a, *text, true); run(0.1); np_key(a, *text, false); run(0.1);
    if (trace) printf("  '%c': [%s]\n", *text, np_display_text(a));
  }
  settle();
}
static const char *shown(void) {   /* the display without its padding */
  static char out[64];
  const char *s = np_display_text(a);
  while (*s == ' ') s++;
  snprintf(out, sizeof out, "%s", s);
  size_t n = strlen(out);
  while (n && out[n - 1] == ' ') out[--n] = 0;
  return out;
}

static const struct {
  const char *file;       /* the module, as the browser lists it */
  const char *with;       /* a module it needs, plugged into port 2 first, or NULL */
  const char *x, *alpha;  /* typed into X, or into Alpha, first */
  const char *function;   /* then XEQ "function" */
  const char *display;    /* what the display then shows */
} cases[] = {
  {"SMATH44_4x4.MOD", "LIBRARY4.MOD", "27", NULL, "CBRT", "3.0000"},   /* SandMath: the cube root */
  {"SANDBOX.MOD", NULL, "2", NULL, "SINH", "3.6269"},                  /* SandBox: sinh 2 = 3.62686 */
  {"ALPHA.MOD", NULL, NULL, "ABCDE", "AREV", "EDCBA"},                 /* the Alpha ROM: Alpha reversed */
  {"TBOX4_L4.MOD", "LIBRARY4.MOD", NULL, NULL, "DSP?", "4.0000"},   /* ToolBox4, a utility ROM: the digits FIX shows */
  /* modules added from hp41.org's module library; DISASM 4E, the IEC 287
     Module, MINDEF MORTAR and the Play ROM were converted from its ROM images
     by tools/hp41_rom2mod.py */
  {"JMB-MATH.MOD", NULL, "1", NULL, "TH", "0.7616"},                   /* JMB Math: tanh 1 = 0.76159 */
  {"JMB-MATH.MOD", NULL, "1", NULL, "SH", "1.1752"},                   /* and sinh 1 = 1.17520 */
  {"DISASM4E.MOD", NULL, NULL, NULL, "DIS", "ADR? ____"},              /* DISASM 4E: the disassembler asks for an address */
  {"IEC287.MOD", NULL, NULL, NULL, "KWB1", "D, E, F ?"},               /* IEC 287: the cable program asks for its inputs */
  {"NUMTHRY.MOD", NULL, "10", NULL, "FIB", "55.0000"},                 /* Number Theory: the 10th Fibonacci number */
  {"NUMTHRY.MOD", NULL, "12", NULL, "PHI", "4.0000"},                  /* and Euler's phi of 12 */
  {"MORTAR.MOD", NULL, NULL, NULL, "TGT", "TGT/OP="},                  /* MINDEF MORTAR (from MORTAR.ROM): asks for the target */
  {"PLAY1C.MOD", NULL, NULL, NULL, "ADOW", "TIMER ERROR?"},            /* Play ROM (from PLAY1C.ROM): a 41CV has no Time module */
  {"TIDES.MOD", NULL, "12", "WL=", "AINT", "WL=12"},                   /* Tides ROM: AINT appends X's integer to Alpha */
  {"SIM.MOD", NULL, NULL, NULL, "OUTPUT", "AZIMUTH"},                  /* SIM, four pages in two port pairs: asks for the azimuth */
};
/* After XEQ: the ROM looks the name up and runs it, the display blank or
   showing the name meanwhile; then the result (10 s at most). */
static void finish(void) {
  for (double t = 0; t < 10; t += 0.05) {
    const char *s = shown();
    if (*s && strncmp(s, "XEQ", 3)) break;
    run(0.05);
  }
  settle();
}

int main(int argc, char **argv) {
  if (argc != 3) { fprintf(stderr, "usage: %s <41cv.kml> <modules dir>\n", argv[0]); return 2; }
  trace = getenv("NP_MODULE_RUN_TRACE") != NULL;
  a = np_open_for_keyboard(argv[1]);
  CHECK(a);
  rate = calcdef_get_clock_frequency(sim_get_calcdef(a->sim)) / get_arch_info(calcdef_get_arch(sim_get_calcdef(a->sim)))->word_length;
  run(1); tap(K_BACK); run(0.5);   /* a fresh calculator shows MEMORY LOST */
  /* First, on the fresh calculator, HP's Service Module, a diagnostic ROM fixed at page 4: the HP-41
     hands it the calculator at power-on (SELECT TEST), and its tests run on the emulated hardware: TAN
     the ROM checksums, COS data storage, SIN the display. */
  {
    char path[4096];
    snprintf(path, sizeof path, "%s/SERVICE.MOD", argv[2]);
    *why = 0;
    CHECK(np_module_install(a, path, 1, why, sizeof why));
    static const struct { int key; const char *shows; } tests[] = {{0, "SELECT TEST"}, {25, "ROM OK"}, {84, "SELECT TEST"},
                                                                     {24, "D/S OK"}, {84, "SELECT TEST"},   /* R/S: back to the menu */
                                                                     {23, "@@@@@@@@@@@@"}};
    /* SIN, the display test: it checks the LCD drivers (DISP DRV BAD if they fail) before its segment
       patterns, of which "@@@@@@@@@@@@" is one; its check needs WRAB1L (display write 0x328) */
    for (size_t t = 0; t < sizeof tests / sizeof tests[0]; t++) {
      if (tests[t].key) { sim_key(a->sim, tests[t].key, true); run(0.1); sim_key(a->sim, tests[t].key, false); }
      bool seen = false;
      for (double s = 0; s < 30 && !seen; s += 0.05) {   /* the display, its spaces squeezed */
        char text[64] = "";
        size_t n = 0;
        for (const char *c = np_display_text(a); *c && n + 1 < sizeof text; c++)
          if (*c != ' ' || (n && text[n - 1] != ' ')) text[n++] = *c;
        text[n] = 0;
        seen = strstr(text, tests[t].shows) != NULL;
        if (!seen) run(0.05);
      }
      snprintf(why, sizeof why, "the Service Module never shows \"%s\" (shows \"%s\")", tests[t].shows, shown());
      CHECK(seen);
      run(5);   /* a key pressed just after a test's OK is not read: the module is still busy */
      printf("HP Service Module: %s\n", tests[t].shows);
    }
    *why = 0;
    CHECK(np_module_remove_checked(a, 1, why, sizeof why));
    settle();
  }
  char recents[1024] = "";
  int failed = 0;
  for (size_t c = 0; c < sizeof cases / sizeof cases[0]; c++) {
    /* Select in the browser: the catalog entry, made the most recent */
    const np_module_info *m = np_module_info_by_file(cases[c].file);
    snprintf(why, sizeof why, "%s is in the catalog as a third-party module", cases[c].file);
    CHECK(m && !m->hp);
    np_module_recents_add(recents, m->file, recents, sizeof recents);
    int list[NP_MODULE_RECENTS];
    CHECK(np_module_recents_indices(recents, list, NP_MODULE_RECENTS) >= 1 && &np_module_infos[list[0]] == m);
    /* the port's drop-down lists it; Load plugs it in */
    int menu[128];
    size_t n = np_module_menu(NULL, recents, menu, 128);
    bool listed = false;
    for (size_t k = 0; k < n; k++) listed |= &np_module_infos[menu[k]] == m;
    CHECK(listed);
    char path[4096];
    snprintf(path, sizeof path, "%s/%s", argv[2], m->file);
    *why = 0;
    if (cases[c].with) {
      char with[4096];
      snprintf(with, sizeof with, "%s/%s", argv[2], cases[c].with);
      CHECK(np_module_install(a, with, 2, why, sizeof why));
      settle();
    }
    CHECK(np_module_install(a, path, 1, why, sizeof why));
    settle();
    /* run one of its functions */
    if (cases[c].x) { type(cases[c].x, false); tap(K_ENTER); }
    if (cases[c].alpha) { tap(K_ALPHA); type(cases[c].alpha, true); tap(K_ALPHA); }
    tap(K_XEQ); tap(K_ALPHA); type(cases[c].function, true); tap(K_ALPHA);
    finish();
    if (cases[c].alpha) tap(K_ALPHA);   /* show Alpha */
    snprintf(why, sizeof why, "%s: XEQ \"%s\" shows \"%s\", not \"%s\"", m->name, cases[c].function, shown(),
             cases[c].display);
    bool ok = strstr(shown(), cases[c].display) != NULL;
    printf("%-12s XEQ \"%s\" -> \"%s\"%s\n", m->name, cases[c].function, shown(), ok ? "" : "  (wrong)");
    failed += !ok;
    if (cases[c].alpha) tap(K_ALPHA);
    tap(K_BACK);   /* a message is cleared */
    *why = 0;
    CHECK(np_module_remove_checked(a, 1, why, sizeof why));
    if (cases[c].with) CHECK(np_module_remove_checked(a, 2, why, sizeof why));
    settle();
  }
  printf("recents now: %s", recents);
  snprintf(why, sizeof why, "%d of the functions gave another result", failed);
  CHECK(!failed);
  printf("hp41 module run: %zu third-party modules picked, loaded and run\n", sizeof cases / sizeof cases[0]);
  np_close(a);
  return 0;
}
