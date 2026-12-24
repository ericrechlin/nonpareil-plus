/* SPDX-License-Identifier: GPL-2.0-or-later */
/* The HP 82184A Plotter Module (PLOTTER.MOD) on a real 41CX or 41CV ROM:
     none     without the HP-IL Module: every function that plots says so
     empty    with it and nothing on the loop: "NO PLOTTER"
     plotter  with an HP 7470A on the loop, a small model of its interface
              below: PINIT finds it and the HP-GL of a plot arrives
   On the 41CX its built-in functions go on working beside the module.
   usage: np-hp41-plotter-test none|empty|plotter <41cx.kml|41cv.kml> <modules> */
#include "app.h"
#include "arch.h"
#include "digit_ops.h"
#include "proc_int.h"
#include "proc_nut.h"
#include "hp41_module_browser.h"
#include "hp41_ports.h"
#include "hpil_disc.h"
#include "hpil_ildev.h"
#include "hpil_tcp.h"
#include "memory_edit.h"
#include "elapsed_time_us.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "hpil_loop.h"

/* The plotter: accessory ID 96, HP-GL in, the answers of its O instructions out. */
typedef struct {
  np_hpil_ildev dev;
  char gl[8192], one[256];
  char answer[64];
  size_t gl_len, one_len, at;
} plotter;
static plotter hp7470a;
static void plotter_clear(np_hpil_ildev *d) { plotter *p = (plotter *)d; p->one_len = p->at = 0; p->answer[0] = '\0'; }
static void plotter_in(np_hpil_ildev *d, uint16_t frame) {
  plotter *p = (plotter *)d;
  char c = (char)(frame & 0xff);
  if (p->gl_len + 1 < sizeof p->gl) p->gl[p->gl_len++] = c;
  if (c != ';' && c != '\n') {
    if (p->one_len + 1 < sizeof p->one && c > ' ') p->one[p->one_len++] = c;
    return;
  }
  p->one[p->one_len] = '\0';
  p->one_len = 0;
  static const struct { const char *ask, *say; } known[] = {   /* 7470A manual: US paper, nothing plotted yet */
    {"OP", "250,596,10250,7796"}, {"OH", "0,0,10300,7650"}, {"OW", "0,0,10300,7650"}, {"OI", "7470A"},
    {"OE", "0"}, {"OS", "16"}, {"OA", "250,596,0"}, {"OC", "250,596,0"}, {"OF", "40,40"}, {"OO", "0,1,0,0,1,0,0,0"}};
  size_t n = strlen(p->one);
  for (unsigned i = 0; n >= 2 && i < sizeof known / sizeof *known; i++)
    if (!strncmp(p->one + n - 2, known[i].ask, 2)) {
      snprintf(p->answer, sizeof p->answer, "%s\r\n", known[i].say);
      p->at = 0;
    }
}
static uint16_t plotter_out(np_hpil_ildev *d, uint16_t frame) {
  plotter *p = (plotter *)d;
  (void)frame;
  return p->answer[p->at] ? (uint16_t)(uint8_t)p->answer[p->at++] : 0x540;   /* then EOT */
}
static uint16_t peer_frame(uint16_t frame) { return np_hpil_ildev_frame(&hp7470a.dev, frame); }

static void run_cycles(uint64_t cycles) {
  while (cycles) {
    uint64_t step = link_ ? 4 : 64;
    if (step > cycles) step = cycles;
    sim_advance(a->sim, step);
    cycles -= step;
    pump();
  }
}
static bool error_shown(void) { bool on = false; CHECK(np_mem_flag_read(a, 50, &on) == NP_MEM_OK); return on; }
static void xeq(const char *name) {
  key(32); alpha(name);
  for (int i = 0; i < 200 && shows("XEQ"); i++) run(0.1);   /* name search through the modules */
  run(1);
  for (int i = 0; i < 100 && !asleep(); i++) run(0.1);
  CHECK(asleep());                                          /* no function hangs */
  fprintf(stderr, "  XEQ %-8s [%s]\n", name, lcd());
}
/* The function answers with this message, and the calculator goes on. */
static void says(const char *name, const char *message) {
  xeq(name);
  CHECK(shows(message) && error_shown());
  key(44); run(0.3);
  CHECK(!error_shown());
}
static void number(const char *digits) { text(digits); run(0.2); }
static void yx(const char *y, const char *x) { number(y); key(41); run(0.2); number(x); }
static void plug(const char *modules, const char *file, int port) {
  char path[2048], why[300] = "";
  snprintf(path, sizeof path, "%s/%s", modules, file);
  bool ok = np_module_install(a, path, port, why, sizeof why);
  if (!ok) fprintf(stderr, "  %s: %s\n", file, why);
  CHECK(ok);
}

static void catalog(void) {
  const np_module_info *m = np_module_info_by_file("PLOTTER.MOD");
  CHECK(m && m->hp && m->available && !strcmp(m->name, "HP 82184A Plotter Module") && !strcmp(m->part, "82184A"));
  CHECK(!strcmp(m->overlays, "Plotter Module") && !strcmp(m->overlay_files, "41/other-hp-modules/plotter-module.nov"));
  CHECK(!strcmp(m->manual_url, "https://literature.hpcalc.org/items/483"));
  CHECK(strstr(m->functions, "XROM 17: -PLOTTER 1A, ") && strstr(m->functions, "XROM 18: -PLOTTER 2A, "));
}
/* The 41CX's own Time and Extended Functions, beside the module. */
static void built_in(void) {
  key(4); atext("ABC"); key(4);
  xeq("ALENG"); CHECK(shows("3.0000"));
  xeq("CLK24"); CHECK(!error_shown());
  xeq("DATE"); CHECK(shows("/"));
  key(44); run(0.3);
  xeq("EMDIR"); CHECK(shows("DIR EMPTY"));
  key(44); run(0.3);
}

int main(int argc, char **argv) {
  if (argc != 4) return 2;
  const char *mode = argv[1], *modules = argv[3];
  bool cx = strstr(argv[2], "41cx") != NULL, il = strcmp(mode, "none") != 0;
  catalog();
  a = np_open(argv[2]);
  if (!a) return 1;
  rate = calcdef_get_clock_frequency(sim_get_calcdef(a->sim)) /
         get_arch_info(calcdef_get_arch(sim_get_calcdef(a->sim)))->word_length;
  plug(modules, "PLOTTER.MOD", 1);
  if (il) plug(modules, "HPIL.MOD", 3);
  CHECK(!il == !a->hpil_chip);
  if (!strcmp(mode, "plotter")) {
    np_hpil_ildev_init(&hp7470a.dev, 96, 31, "HP7470A\r\n");
    hp7470a.dev.clear = plotter_clear;
    hp7470a.dev.in_data = plotter_in;
    hp7470a.dev.out_data = plotter_out;
    open_loop();
  }
  run(1); key(1); run(1); key(1); run(2);                   /* off and on: the modules set themselves up */
  CHECK(shows("0.0000"));

  if (strcmp(mode, "plotter")) {
    const char *none = il ? "NO PLOTTER" : "NO HPIL";
    static const char *const first[] = {"MOVE", "DRAW", "PENUP", "LORG", "LOCATE"};   /* these need the buffer PINIT makes */
    for (unsigned i = 0; i < sizeof first / sizeof *first; i++) says(first[i], "PLS PINIT");
    says("PINIT", none);
    static const char *const plots[] = {"FRAME", "GCLEAR", "LABEL", "LDIR", "LTYPE", "PEN", "SETGU", "SETUU", "UNCLIP", "XAXIS", "YAXIS", "BC"};
    for (unsigned i = 0; i < sizeof plots / sizeof *plots; i++) says(plots[i], none);
    says("PLINIT", none);                                   /* the user-code programs of the upper page */
  } else {
    xeq("PINIT");
    CHECK(!error_shown() && hp7470a.dev.il.sai_replies);
    xeq("FRAME"); CHECK(!error_shown());
    yx("20", "10"); xeq("MOVE"); CHECK(!error_shown());
    yx("60", "50"); xeq("DRAW"); CHECK(!error_shown());
    key(4); atext("HP 41"); key(4);
    xeq("LABEL"); CHECK(!error_shown());
    xeq("PENUP"); CHECK(!error_shown());
    fprintf(stderr, "  HP-GL:");
    for (size_t i = 0; i < hp7470a.gl_len; i++)
      fprintf(stderr, hp7470a.gl[i] >= ' ' ? "%c" : "<%02X>", (unsigned char)hp7470a.gl[i]);
    fprintf(stderr, "\n");
    CHECK(strstr(hp7470a.gl, "PA 250,7796,10250,7796,10250,596,250,596"));   /* the frame, P1 to P2 */
    /* 72 plotter units to a graphic unit: 100 of them along the paper's shorter side */
    CHECK(strstr(hp7470a.gl, "PU;PA 970,2036") && strstr(hp7470a.gl, "PD;PA 3850,4916") && strstr(hp7470a.gl, "LBHP 41\003"));
  }
  if (cx) built_in();
  printf("hp41 plotter %s: PASS\n", mode);
  return 0;
}
