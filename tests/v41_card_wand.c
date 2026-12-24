/* SPDX-License-Identifier: GPL-3.0-only */
/* 82104A card reader and 82153A wand admitted as ROM-only modules, as in
 * V41 R9O (empty 0xFC/0xFE peripheral handlers). See doc/native/v41-card-wand.md.
 *
 *   np-v41-card-wand-test <41xx.kml> <CARD-RDR.MOD> <WAND.MOD>
 *   np-v41-card-wand-test hepmem <41xx.kml> <HEPAX.MOD> <HEP-MEM.MOD> <HEP-2MEM.MOD>
 */
#include "app.h"
#include "module_info.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>

static np_app *cur;
#define CHECK(c)                                                               \
  do {                                                                         \
    if (!(c)) {                                                                \
      fprintf(stderr, "FAIL %d: %s; display=%s\n", __LINE__, #c,               \
              cur ? np_display_text(cur) : "-");                               \
      exit(1);                                                                 \
    }                                                                          \
  } while (0)

static void key(np_app *a, int k) {
  sim_key(a->sim, k, true);
  sim_advance(a->sim, 1000);
  sim_key(a->sim, k, false);
  sim_advance(a->sim, 5000);
}
static void text(np_app *a, const char *s) {
  for (; *s; s++) {
    np_key(a, *s, true);
    sim_advance(a->sim, 1000);
    np_key(a, *s, false);
    sim_advance(a->sim, 5000);
  }
}
/* In ALPHA mode HP-41 digit keys enter letters; a digit needs the gold shift. */
static void alpha_text(np_app *a, const char *s) {
  for (; *s; s++) {
    if (*s >= '0' && *s <= '9')
      key(a, 31);
    char one[2] = {*s, 0};
    text(a, one);
  }
}
static void xeq(np_app *a, const char *s) {
  key(a, 32); /* XEQ */
  key(a, 4);  /* ALPHA */
  alpha_text(a, s);
  key(a, 4);
  sim_advance(a->sim, 100000);
  fprintf(stderr, "XEQ %s: \"%s\"\n", s, np_display_text(a));
}
static uint64_t x_reg(np_app *a) {
  uint64_t x;
  CHECK(sim_read_ram(a->sim, 3, &x));
  return x;
}
static uint64_t awake(np_app *a) {
  chip_t *cpu = sim_get_next_chip(a->sim, NULL);
  int r = sim_find_register(a->sim, cpu, "awake");
  uint64_t v;
  CHECK(r >= 0);
  CHECK(sim_read_register(a->sim, cpu, r, 0, &v));
  return v;
}
static char *report(np_app *a) {
  size_t n = np_module_report(a, NULL, 0);
  char *b = malloc(n + 1);
  CHECK(b);
  np_module_report(a, b, n + 1);
  return b;
}
static void expect_modules(np_app *a) {
  char *r = report(a);
  CHECK(strstr(r, "[page E bank 1] * module: Card Reader"));
  CHECK(strstr(r, "30,11 E161 7CLREG"));
  CHECK(strstr(r, "30,02 E204 RDTA"));
  CHECK(strstr(r, "[page 8 bank 1] * module: Barcode Wand"));
  CHECK(strstr(r, "27,01 8C10 WNDDTA"));
  free(r);
}
/* Arithmetic through the keyboard proves the calculator is responsive. */
static void expect_responsive(np_app *a) {
  key(a, 44);
  text(a, "2");
  key(a, 41); /* ENTER */
  text(a, "3");
  key(a, 61); /* + */
  sim_advance(a->sim, 50000);
  CHECK(x_reg(a) == 0x05000000000000ULL);
}
/* A hardware-waiting ROM function (RDTA shows CARD, WNDDTA waits for a scan)
 * keeps the Nut polling, exactly as V41's empty 0xFC/0xFE handlers would. The
 * acceptance is that the wait is bounded: it is observed for a fixed cycle
 * budget, it must not stop the keyboard, and backarrow must return control. */
static void bounded(np_app *a, const char *fn) {
  xeq(a, fn);
  char prompt[64];
  snprintf(prompt, sizeof prompt, "%s", np_display_text(a));
  unsigned long long cycles = 0, self_end = 0;
  for (; cycles < 20000000ULL; cycles += 500000) {
    sim_advance(a->sim, 500000);
    if (awake(a) != 1 && !self_end)
      self_end = cycles + 500000;
  }
  fprintf(stderr, "%s prompt \"%s\"; busy polling ended by cycle %llu (0 = never); after 20M cycles awake=%llu display=\"%s\"\n",
          fn, prompt, self_end,
          (unsigned long long)awake(a), np_display_text(a));
  if (awake(a) == 0) /* powered off by the ROM's own timeout: switch on again */
    key(a, 1);
  key(a, 44);
  sim_advance(a->sim, 200000);
  expect_responsive(a);
  printf("PASS %s bounded: prompt \"%.12s\", %s within 20M cycles, keyboard returns control\n",
         fn, prompt, self_end ? "self-terminated" : "still polling");
}
static void card_functions(np_app *a) {
  /* 7CLREG: HP-67 CL REG equivalent through the actual card-reader ROM. */
  key(a, 44);
  text(a, "5");
  key(a, 33); /* STO */
  text(a, "00");
  key(a, 34); /* RCL */
  text(a, "00");
  CHECK(x_reg(a) == 0x05000000000000ULL);
  xeq(a, "7CLREG");
  key(a, 34);
  text(a, "00");
  CHECK(x_reg(a) == 0);
  printf("PASS 7CLREG cleared R00 (5 -> 0)\n");
  xeq(a, "7DSP2");
  key(a, 44);
  text(a, "1.23456");
  key(a, 41);
  sim_advance(a->sim, 50000);
  CHECK(!strncmp(np_display_text(a), " 1.23 ", 6)); /* sign column, two decimals */
  printf("PASS 7DSP2 display \"%s\"\n", np_display_text(a));
}

static int hepmem(int argc, char **argv) {
  if (argc != 6)
    return 2;
  for (int alone = 0; alone < 2; alone++) {
    np_app *a = np_open(argv[2]);
    cur = a;
    CHECK(a);
    for (int m = 4; m <= 5; m++) {
      if (!alone)
        CHECK(np_module_load(a, argv[3]));
      bool ok = np_module_load(a, argv[m]);
      printf("HEPMEM %s %s: %s\n", alone ? "alone" : "after-HEPAX",
             strrchr(argv[m], '/') ? strrchr(argv[m], '/') + 1 : argv[m],
             ok ? "LOADED" : "REJECTED");
      np_close(a);
      a = np_open(argv[2]);
      cur = a;
      CHECK(a);
    }
    np_close(a);
  }
  cur = NULL;
  return 0;
}

int main(int argc, char **argv) {
  if (argc > 1 && !strcmp(argv[1], "hepmem"))
    return hepmem(argc, argv);
  if (argc != 4)
    return 2;
  char dir[] = "/tmp/np-card-wand-XXXXXX";
  CHECK(mkdtemp(dir));
  char lod[512], state[512];
  snprintf(lod, sizeof lod, "%s/card-wand.lod", dir);
  snprintf(state, sizeof state, "%s/card-wand.xml", dir);

  np_app *a = np_open(argv[1]);
  cur = a;
  CHECK(a);
  CHECK(np_module_load(a, argv[2]));
  CHECK(np_module_load(a, argv[3]));
  expect_modules(a);
  printf("PASS card reader page E (XROM 30, 37 fns) and wand page 8 (XROM 27) admitted\n");
  sim_advance(a->sim, 200000);
  key(a, 44);
  card_functions(a);
  bounded(a, "RDTA");
  bounded(a, "WNDDTA");

  CHECK(np_state_save(a, state));
  np_app *b = np_open(argv[1]);
  cur = b;
  CHECK(b);
  CHECK(np_state_restore(b, state));
  expect_modules(b);
  sim_advance(b->sim, 200000);
  expect_responsive(b);
  np_close(b);
  printf("PASS native state save/restore keeps both modules\n");

  cur = a;
  key(a, 44);
  CHECK(np_hp41_export_lod(a, lod));
  np_close(a);
  np_app *c = np_open(argv[1]);
  cur = c;
  CHECK(c);
  CHECK(np_hp41_import_lod(c, lod));
  expect_modules(c);
  sim_advance(c->sim, 200000);
  key(c, 44);
  card_functions(c);
  np_close(c);
  printf("PASS V41 LOD export/import keeps both modules and card-reader functions\n");
  cur = NULL;
  char cleanup[600];
  snprintf(cleanup, sizeof cleanup, "rm -rf '%s'", dir);
  if (system(cleanup) != 0)
    fprintf(stderr, "warning: could not remove %s\n", dir);
  return 0;
}
