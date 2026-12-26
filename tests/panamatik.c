/* SPDX-License-Identifier: GPL-2.0-or-later */
/* Panamatik's Low Power board: the firmware in third_party/panamatik runs on the
   emulated PIC16F1519, so these checks press real keys and read what the
   firmware shows. Expected values come from the LP manual (rev. 1.05). */
#include "app.h"
#include "face.h"
#include "face_raster.h"
#include "firmware.h"
#include "panamatik.h"
#include "lp_pic16.h"
#include "lp_board.h"
#include "register_rows.h"
#include "debug_view.h"
#include "program_library.h"
#include "program_memory.h"
#include "user_registers.h"
#include <time.h>
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

static void check(bool ok, const char *what) {
  if (!ok) {
    fprintf(stderr, "FAIL %s\n", what);
    exit(1);
  }
}
static void press(np_app *a, int key) {
  sim_key(a->sim, key, true);
  sim_advance(a->sim, 600);
  sim_key(a->sim, key, false);
  sim_advance(a->sim, 1200);
}
static void hold(np_app *a, int key, unsigned words) {
  sim_key(a->sim, key, true);
  sim_advance(a->sim, words);
  sim_key(a->sim, key, false);
  sim_advance(a->sim, 1500);
}
static void shows(np_app *a, const char *expected) {
  const char *actual = np_display_text(a);
  if (!strstr(actual, expected)) {
    fprintf(stderr, "Expected [%s], saw [%s]\n", expected, actual);
    exit(1);
  }
}
/* Runs until the display shows the text; a program that stops goes dark soon after. */
static void await(np_app *a, const char *expected, unsigned limit) {
  for (unsigned spent = 0; spent < limit; spent += 2000) {
    if (strstr(np_display_text(a), expected))
      return;
    sim_advance(a->sim, 2000);
  }
  shows(a, expected);
}
static void digits(np_app *a, const char *number) {
  static const int keys[] = {72, 62, 63, 64, 52, 53, 54, 42, 43, 44};
  for (; *number; number++)
    press(a, keys[*number - '0']);
}
/* Every model: the firmware's keys for its menu and shifts. The first six are the Woodstock
   board's calculators, the rest the Spice board's (menu: the shift pressed `shifts` times,
   the period key, a digit; date and time: the shift pressed `date_shifts` times, then a key). */
enum { WOODSTOCKS = 6, MODELS = 14 };
/* --sample (the default test run): the model loops run on the 25, 25C, 31E and 34C (Woodstock and
   Spice, both kinds of board), the Spice menu on the 34C alone; --remaining covers the rest. */
static bool sample, remaining;
static bool selected(bool in_sample) {
  return in_sample ? !remaining : !sample;
}
/* --part K/N: the sections below whose number modulo N is K, so CTest can run the default sample
   as N entries side by side; together they run every section. PANAMATIK_TIMES prints each
   section's time. */
static int parts = 1, part = 0, section_no = 0;
static double seconds_now(void) {
  struct timespec t;
  clock_gettime(CLOCK_MONOTONIC, &t);
  return t.tv_sec + t.tv_nsec / 1e9;
}
#define SECTION(call) do { \
    if (section_no++ % parts == part) { \
      double section_start = seconds_now(); \
      call; \
      if (getenv("PANAMATIK_TIMES")) \
        fprintf(stderr, "section %d %s: %.2f s\n", section_no - 1, #call, seconds_now() - section_start); \
    } \
  } while (0)
static bool sampled(unsigned m) {
  return selected(m == 2 || m == 3 || m == 6 || m == 10);
}
static const struct {
  const char *id, *logo;
  int shift, shifts; /* the key that opens the function menu and how often it is pressed */
  int date_shifts, date_key;
  int dot, time_key;
  const char *result; /* 2 ENTER 3 + */
  unsigned type;      /* the firmware's number of the calculator */
} models[MODELS] = {
    {"21", "HP-21E LP", 15, 2, 1, 42, 13, 0, "5.00", 0},  {"22", "HP-22E LP", 25, 2, 2, 42, 13, 0, "5.00", 1},
    {"25", "HP-25E LP", 15, 1, 1, 41, 13, 0, "5.00", 2},  {"25c", "HP-25E LP", 15, 1, 1, 41, 13, 0, "5.00", 2},
    {"27", "HP-27E LP", 15, 2, 1, 41, 13, 0, "5.00", 3},  {"29c", "HP-29E LP", 15, 2, 1, 41, 13, 0, "5.00", 4},
    /* The Spice calculators; the HP-33C and HP-38C faces run the 33E and 38E programs. The
       firmware names the HP-33C and HP-38C like their E models, and its S looks like a 5. */
    {"31e", "HP-31E 5LP", 25, 2, 2, 42, 73, 52, "5.0000", 5}, {"32e", "HP-32E 5LP", 15, 2, 2, 41, 73, 51, "5.0000", 6},
    {"33e", "HP-33E 5LP", 15, 2, 1, 41, 73, 51, "5.0000", 7}, {"33c", "HP-33E 5LP", 15, 2, 1, 41, 73, 51, "5.0000", 7},
    {"34c", "HP-34E 5LP", 15, 1, 1, 41, 73, 51, "5.0000", 8}, {"37e", "HP-37E 5LP", 25, 2, 2, 42, 73, 52, "5.00", 9},
    {"38e", "HP-38E 5LP", 25, 2, 2, 41, 73, 51, "5.00", 10}, {"38c", "HP-38E 5LP", 25, 2, 2, 41, 73, 51, "5.00", 10},
};

static void function(np_app *a, unsigned m, int n) {
  for (int i = 0; i < models[m].shifts; i++)
    press(a, models[m].shift);
  press(a, models[m].dot);
  char one[2] = {(char)('0' + n), 0};
  digits(a, one);
}

/* The calculator the firmware runs: its RAM copy of the number it keeps in flash (DefaultTypeNr,
   which goes to flash when the firmware saves its settings). Both firmwares keep it there. */
static unsigned running(np_app *a) { return np_lp_board(a->sim)->pic.mem[LP_RUNNING]; }

/* The firmware's model menu (hold 1 for three seconds): + steps forward, - back; ENTER picks
   the entry shown. The calculator switches at once and the face stays the one open. */
static void switch_to(np_app *a, const char *entry, int step) {
  hold(a, 62, 13000);
  for (int i = 0; i < 18 && !strstr(np_display_text(a), entry); i++)
    press(a, step);
  shows(a, entry);
  press(a, 31); /* ENTER */
  sim_advance(a->sim, 12000);
}

static void idle(np_app *a, unsigned seconds) {
  for (unsigned i = 0; i < seconds / 5; i++)
    sim_advance(a->sim, 17000); /* about five seconds of the HP-25's clock */
}

static np_app *start(const char *root, unsigned m) {
  char path[4096], variant[32];
  snprintf(path, sizeof path, "%s/%s-adaptive/%s.kml", root, models[m].id, models[m].id);
  snprintf(variant, sizeof variant, "%s-lp", models[m].id);
  np_app *a = np_open(path);
  check(a && np_firmware_count(a) == 2 && !strcmp(np_firmware_current(a), models[m].id), "stock is the default");
  check(!np_lp_present(a->sim), "stock firmware has no board");
  check(np_firmware_select(a, variant), variant);
  check(np_lp_present(a->sim), "board installed");
  sim_advance(a->sim, 6000);
  shows(a, models[m].logo); /* the firmware's own power-up message */
  press(a, 34);
  press(a, 34); /* the HP-29C shows Error until a key clears it, as stock does */
  return a;
}

/* Arithmetic, LED test, date, time and state, on each model of both boards. */
static void every_model(const char *root, const char *state) {
  for (unsigned m = 0; m < MODELS; m++) {
    if (!sampled(m))
      continue;
    bool spice = m >= WOODSTOCKS;
    np_app *a = start(root, m);
    shows(a, "0.00");
    digits(a, "2");
    press(a, 31);
    digits(a, "3");
    press(a, 51);
    shows(a, models[m].result); /* the original ROM, run by the firmware */
    press(a, 32);
    shows(a, spice ? "-5." : "-5.00"); /* the sign digit */
    press(a, 32);
    press(a, 34);
    function(a, m, 8);
    shows(a, spice ? "8,8,8,8,8,8,8,8,8,8," : "8.8.8.8.8.8.8.8.8.8.8.8."); /* LED test */
    press(a, 34);
    for (int i = 0; i < models[m].date_shifts; i++)
      press(a, models[m].shift);
    press(a, models[m].date_key);
    digits(a, "211017");
    press(a, 31);
    shows(a, "21-10-2017");
    press(a, 34);
    if (spice) {
      for (int i = 0; i < models[m].date_shifts; i++)
        press(a, models[m].shift);
      press(a, models[m].time_key);
      digits(a, "1741");
      press(a, 31);
      shows(a, "17.41.0"); /* hours, minutes, seconds */
      press(a, 34);
    }
    function(a, m, 1);
    shows(a, models[m].logo);
    press(a, 34);
    digits(a, "9");
    check(np_state_save(a, state), "save state");
    press(a, 51);
    digits(a, "4");
    check(np_state_restore(a, state), "restore state");
    sim_advance(a->sim, 2000);
    shows(a, "9.");
    /* The state identifies the firmware: this calculator's, not stock and not the other board's. */
    check(np_lp_flash(a->sim)[LP_TYPE_ADDRESS] == models[m].type, "the flash names this face's calculator");
    np_close(a);
    printf("PASS HP-%s on Panamatik LP: arithmetic, sign, LED test, date%s, model, state\n", models[m].id,
           spice ? ", time" : "");
  }
  remove(state);
}

/* The twenty-six letters the firmware draws, against the manual's alphabet (p. 30):
   the firmware keeps them as a table of RETLW instructions (program word 0x38b1). */
extern const uint16_t lp_firmware_words[LP_PIC_WORDS];
extern const unsigned char lp_flash_image[];
static void alphabet(const char *root) {
  static const char *shapes[26] = {"abcefg", "cdefg", "adef", "bcdeg", "adefg", "aefg", "acdef", "bcefg", "bc",
                                   "bcd", "acefg", "def", "abcef", "ceg", "cdeg", "abefg", "abcfg", "eg", "acdfg",
                                   "defg", "bcdef", "cde", "bcdefg", "cfg", "bcdfg", "abdeg"};
  for (unsigned i = 0; i < 26; i++) {
    unsigned mask = 0;
    for (const char *s = shapes[i]; *s; ++s)
      mask |= 1u << (*s - 'a');
    /* J is the one letter where the published firmware (bcde, 0x1e) differs from the manual's picture (bcd). */
    unsigned expected = i == 9 ? 0x1eu : mask;
    if (lp_firmware_words[0x38b1 + i] != (0x3400u | expected)) {
      fprintf(stderr, "letter %c: manual %02x, firmware %04x\n", (int)('A' + i), mask, lp_firmware_words[0x38b1 + i]);
      exit(1);
    }
  }
  /* W as the firmware shows it: the weekday set to Wednesday. */
  np_app *a = start(root, 2);
  press(a, 15);
  press(a, 71);
  digits(a, "3");
  press(a, 31);
  sim_advance(a->sim, 1500);
  bool seen = false;
  for (int i = 0; i < 200 && !seen; i++) { /* the text scrolls */
    sim_advance(a->sim, 60);
    for (int cell = 0; cell < 11; cell++)
      seen |= (a->display[cell] & 0x7f) == 0x7e && (a->display[cell + 1] & 0x7f) == 0x79;
  }
  check(seen, "Wednesday starts with the W glyph and E");
  np_close(a);
  puts("PASS the 26 letters, including W and X, match the manual's alphabet; W on the display");
}

static void load_application(np_app *a, const char *slot) {
  sim_set_switch(a->sim, 1, 0); /* PRGM */
  sim_advance(a->sim, 3000);
  press(a, 14);
  press(a, 14);
  press(a, 24);
  press(a, 73);
  digits(a, slot);
  sim_advance(a->sim, 2000);
}

/* Program 54 loaded from the library shows the manual's checksum. */
static void checksum(const char *root) {
  np_app *a = start(root, 2);
  load_application(a, "54");
  press(a, 34); /* leaves the program's name */
  function(a, 2, 4); /* in PRGM mode, as in the manual's picture */
  shows(a, "4043"); /* "Pr.54 4043", LP manual p. 27 */
  press(a, 34);
  np_close(a);
  puts("PASS HP book program 54 shows checksum 4043");
}

static void battleships(const char *root) {
  np_app *a = start(root, 2);
  load_application(a, "00");
  sim_set_switch(a->sim, 1, 1);
  sim_advance(a->sim, 3000);
  press(a, 34); /* the first key leaves the program's name */
  digits(a, "50");
  press(a, 23);
  digits(a, "3");
  digits(a, "3");
  press(a, 23);
  digits(a, "4");
  press(a, 14);
  press(a, 32); /* f CLEAR PRGM */
  press(a, 73);
  digits(a, "18");
  press(a, 23);
  digits(a, "0");
  press(a, 74);
  await(a, "0.00", 120000);
  digits(a, "0");
  press(a, 31);
  digits(a, "45");
  press(a, 74);
  await(a, "75.00", 240000);
  np_close(a);
  puts("PASS Battleships (slot 00): 50 STO 3, 3 STO 4, seed .18, 0 ENTER 45 gives 75.00");
}

/* What the LP manual (pp. 22, 32, 53, 54) says is shared when the firmware switches calculators:
   every calculator keeps its own registers and program (its "Continuous Memory") in flash; with
   the "Data interchange" flag, registers 0 to 7 stay as they are instead; the 100 constants are
   one collection for all of them. The model menu is the same as on every other test here. */
static uint64_t flash_constant(np_app *a, unsigned n) {
  const uint8_t *flash = np_lp_flash(a->sim) + 6 * 0x10000 + 0xFC00 + n * 8;
  uint64_t word = 0;
  for (int i = 6; i >= 0; i--)
    word = word << 8 | flash[i];
  return word;
}
static void store_register(np_app *a, const char *value, const char *reg) {
  press(a, 34); /* CLx: a number left in the display would be typed over */
  digits(a, value);
  press(a, 23); /* STO */
  digits(a, reg);
}
static void shared_data(const char *root) {
  np_app *a = start(root, 2); /* the HP-25 */
  uint8_t *flags1 = &np_lp_board(a->sim)->pic.mem[0x4D2];
  check(!(*flags1 & 2), "Data interchange starts off");
  char *panel = np_user_registers(a);
  check(panel && !strstr(panel, "Shared by all") && !strstr(panel, "Shared") &&
            !strstr(panel, "Const"),
        "the panel: nothing shared yet, no fixed text");
  free(panel);
  store_register(a, "5", "3");
  check(np_lp_act_ram(a->sim, 3) >> 48 == 5, "5 STO 3 is RAM word 3 of the HP-25");
  switch_to(a, "HP-27E LP", 51);
  check(running(a) == 3, "on the HP-27");
  check(np_lp_act_ram(a->sim, 3) >> 48 != 5, "off: the HP-27 has its own register 3");
  store_register(a, "9", "3");
  switch_to(a, "HP-25E LP", 41);
  check(np_lp_act_ram(a->sim, 3) >> 48 == 5, "off: the HP-25's register 3 came back");
  switch_to(a, "HP-27E LP", 51);
  check(np_lp_act_ram(a->sim, 3) >> 48 == 9, "off: and the HP-27's");
  /* On: registers 0 to 7 stay, from either side. */
  *flags1 |= 2;
  panel = np_user_registers(a);
  check(panel && strstr(panel, "Shared      R0-R7\n"), "the panel names registers R0-R7 as kept");
  free(panel);
  store_register(a, "4", "3");
  store_register(a, "6", "7");
  switch_to(a, "HP-25E LP", 41);
  check(np_lp_act_ram(a->sim, 3) >> 48 == 4 && np_lp_act_ram(a->sim, 7) >> 48 == 6,
        "on: the registers 0-7 stayed from the HP-27 to the HP-25");
  store_register(a, "2", "0");
  switch_to(a, "HP-27E LP", 51);
  check(np_lp_act_ram(a->sim, 0) >> 48 == 2 && np_lp_act_ram(a->sim, 3) >> 48 == 4,
        "on: and back");
  /* The constants: 20 to 99 are written, every calculator reads them. The HP-25 stores one
     (f STO . 20) and recalls it again (f RCL . 20); the flash holds the one collection. */
  switch_to(a, "HP-25E LP", 41);
  press(a, 34);
  digits(a, "123");
  press(a, 14);
  press(a, 23);
  press(a, 73);
  digits(a, "20");
  sim_advance(a->sim, 20000);
  uint64_t constant = flash_constant(a, 20);
  check(constant >> 48 == 1 && ((constant >> 44) & 15) == 2 && ((constant >> 40) & 15) == 3,
        "f STO . 20 wrote 123 to constant 20 in flash");
  panel = np_user_registers(a);
  check(panel && strstr(panel, "\nConst 20    123.00\n"), "the panel lists constant 20");
  free(panel);
  switch_to(a, "HP-27E LP", 51);
  check(flash_constant(a, 20) == constant, "the constant is still there on the HP-27");
  panel = np_user_registers(a);
  check(panel && !strstr(panel, "Const"), "the HP-27 cannot recall it: not listed");
  free(panel);
  switch_to(a, "HP-25E LP", 41);
  press(a, 34);
  press(a, 14);
  press(a, 24);
  press(a, 73);
  digits(a, "20");
  sim_advance(a->sim, 20000);
  shows(a, "123.");
  /* A fixed constant is not for writing: 0-19 stay as they are. */
  uint64_t fixed = flash_constant(a, 5);
  press(a, 34);
  digits(a, "99");
  press(a, 14);
  press(a, 23);
  press(a, 73);
  digits(a, "05");
  sim_advance(a->sim, 20000);
  check(flash_constant(a, 5) == fixed, "constants 0-19 cannot be overwritten");
  np_close(a);
  puts("PASS Panamatik: registers per calculator, Data interchange keeps 0-7, constants shared");
}

/* The panel names the angle mode, which no LED display shows, under the
   board's firmware too: on its faces, and for the Classics and HP-67E from its menu. */
static void press_stock(np_app *a, bool guise, int code) {
  int keys[2] = {code, 0};
  unsigned n = guise ? np_lp_model_keys(a->sim, code, keys) : 1;
  for (unsigned i = 0; i < n; i++)
    if (guise && code < 21 && n == 1)
      hold(a, keys[i], 13000); /* the Classics' top row is a long press */
    else
      press(a, keys[i]);
}
static void angle_modes(const char *root) {
  static const struct {
    unsigned face;
    const char *entry; /* NULL: the face's own calculator */
    int prefix, angle[3]; /* DEG, RAD, GRD; prefix 0: the HP-21's switch, or no angle mode */
  } cases[] = {
      {0, NULL, 0, {0, 1}},          {1, NULL, 0, {0}},           {2, NULL, 15, {32, 33, 34}},
      {3, NULL, 15, {32, 33, 34}},   {4, NULL, 15, {32, 33, 34}}, {5, NULL, 15, {34, 33, 32}},
      {6, NULL, 25, {21, 22, 23}},   {7, NULL, 15, {34, 32, 33}}, {8, NULL, 15, {21, 22, 23}},
      {9, NULL, 15, {21, 22, 23}},   {10, NULL, 15, {11, 12, 13}}, {11, NULL, 0, {0}},
      {12, NULL, 0, {0}},            {13, NULL, 0, {0}},
      {2, "HP-45E LP", 15, {41, 42, 43}}, {4, "HP-55E LP", 31, {51, 61, 71}},
      {2, "HP-67E LP", 35, {41, 42, 43}}};
  static const char *const names[] = {"Angle       DEG\n", "Angle       RAD\n", "Angle       GRD\n"};
  for (size_t c = 0; c < sizeof cases / sizeof *cases; c++) {
    np_app *a = start(root, cases[c].face);
    bool guise = cases[c].entry != NULL;
    if (guise) {
      switch_to(a, cases[c].entry, 51);
      press(a, 34);
    }
    bool slide = !cases[c].face && !guise;
    int modes = slide ? 2 : cases[c].prefix ? 3 : 0;
    char *panel = modes ? NULL : np_user_registers(a);
    check(modes || (panel && !strstr(panel, "Angle")), "no angle row without an angle mode");
    free(panel);
    for (int i = 0; i < (modes ? modes + 2 : 0); i++) {
      int mode = i % modes;
      if (slide)
        sim_set_switch(a->sim, 1, cases[c].angle[mode]);
      else {
        press_stock(a, guise, cases[c].prefix);
        press_stock(a, guise, cases[c].angle[mode]);
      }
      sim_advance(a->sim, 6000);
      digits(a, "7");
      press_stock(a, guise, 31); /* ENTER */
      panel = np_user_registers(a);
      if (!panel || !strstr(panel, names[mode])) {
        fprintf(stderr, "%s %s, mode %d:\n%s", models[cases[c].face].id,
                guise ? cases[c].entry : "own", mode, panel ? panel : "no panel");
        check(false, "the panel's angle mode");
      }
      free(panel);
    }
    np_close(a);
  }
  puts("PASS Panamatik: the panel's angle mode, on the faces and from the menu");
}

/* The firmware's own calculator menu asks the app for another model. */
static void model_menu(const char *root) {
  np_app *a = start(root, 2);
  hold(a, 62, 13000); /* hold 1 for more than three seconds */
  shows(a, "HP-25E LP");
  press(a, 51);
  shows(a, "HP-27E LP");
  press(a, 51);
  shows(a, "HP-29E LP");
  press(a, 41); /* the minus key goes back */
  shows(a, "HP-27E LP");
  press(a, 34); /* CLx leaves the menu without switching */
  sim_advance(a->sim, 3000);
  check(running(a) == 2, "CLx cancels the model change");
  hold(a, 62, 13000);
  /* The menu is a line (25, 27, 29, 31 ... 38) and keeps its last position. */
  for (int i = 0; i < 12 && !strstr(np_display_text(a), "HP-27E LP"); i++)
    press(a, strstr(np_display_text(a), "HP-25E LP") ? 51 : 41);
  shows(a, "HP-27E LP");
  press(a, 31); /* ENTER starts it */
  sim_advance(a->sim, 12000);
  check(running(a) == 3, "the firmware runs the HP-27");
  check(!strcmp(a->kml->model, "25"), "on the HP-25 face");
  np_close(a);
  puts("PASS hold 1, browse with + and -, CLx cancels, ENTER runs the HP-27 on the HP-25 face");
}

/* The HP-29C's application library (read-only programs 00-49, LP manual p. 38).
   The manual recalls them with f f RCL . nn. The key table in the kit's flash
   image (FlashWLP108_Sr0000.bin) has a PRGM-mode "f f RCL" record for the
   HP-25 only (record 52, program words 0x28e4 and following): firmware 1.11
   takes the double prefix from the matched record, so on the HP-29C the
   single-f record (53) matches and the keys load user program nn. The
   program directory (g g GTO 3 on the HP-29C, + - x / to step, RCL to load)
   reaches the library with the files as published. */
enum { KEY_RECORD = 0x3000, FF_RCL_RECORD = 52 };

static void julian_day_check(np_app *a, bool name_shown) {
  if (name_shown)
    press(a, 34); /* the first key leaves the program's name */
  function(a, 5, 4); /* program number and checksum */
  shows(a, "Pr.155 0726");
  press(a, 34);
  sim_set_switch(a->sim, 1, 1); /* RUN */
  sim_advance(a->sim, 3000);
  press(a, 34);
  digits(a, "21");
  press(a, 73);
  digits(a, "102017"); /* 21 October 2017 as DD.MMYYYY */
  press(a, 74);
  await(a, "2458047.50", 600000);
}

static void julian_day(const char *root) {
  /* The way that works with the files as published: the program directory. */
  np_app *a = start(root, 5);
  sim_set_switch(a->sim, 1, 0); /* PRGM */
  sim_advance(a->sim, 3000);
  function(a, 5, 3);
  shows(a, "Pro?");
  for (int i = 0; i < 16; i++)
    press(a, 61); /* x steps ten programs; the list stops at program 159 */
  shows(a, "159");
  for (int i = 0; i < 4; i++)
    press(a, 41); /* minus steps back: 155 is application program 45 */
  shows(a, "JUL1An dAy");
  press(a, 24); /* RCL loads it and leaves the directory */
  julian_day_check(a, false);
  np_close(a);
  puts("PASS HP-29C library program 45 through the program directory: JULIAN DAY, checksum 0726, 21.102017 gives 2458047.50");

  /* f f RCL . 4 5 with the files as published: the key table has no HP-29C double-f record. */
  const uint8_t *table = lp_flash_image + KEY_RECORD + FF_RCL_RECORD * 8;
  check(table[0] == 0x25 && !table[1] && !table[2] && !table[3] && table[4] == 2 && table[5] == (0xA0 | 27),
        "flash key record 52 is the HP-25's f f RCL (PRGM)");
  a = start(root, 5);
  load_application(a, "45");
  shows(a, "Pro?    45"); /* user program 45 (empty), not JULIAN DAY */
  check(!strstr(np_display_text(a), "JUL1"), "the single-f record matched on the HP-29C");
  np_close(a);

  /* The same keys through the same firmware recall it once the record lists the HP-29C: the
     PIC runs the path correctly; the flash table is what differs. */
  a = start(root, 5);
  np_lp_flash(a->sim)[KEY_RECORD + FF_RCL_RECORD * 8 + 1] = 0x29;
  load_application(a, "45");
  shows(a, "JUL1An dAy");
  julian_day_check(a, true);
  np_close(a);
  puts("PASS HP-29C f f RCL . 45: user program 45 with the published key table; JULIAN DAY once the record names the HP-29C (flash table, not the PIC core)");
}

/* The Woodstock firmware's model menu continues past the HP-29 with the Spice calculators HP-31E
   to HP-38E (its flash has their ROMs): they run on the Woodstock face that is open, which stays. */
static void woodstock_to_spice(const char *root, unsigned m, const char *entry, unsigned type) {
  np_app *a = start(root, m);
  switch_to(a, entry, 51);
  check(running(a) == type, "the Woodstock firmware runs the Spice calculator");
  check(!strcmp(a->kml->model, models[m].id), "the face stays");
  press(a, 34);
  digits(a, "1");
  press(a, 31);
  digits(a, "2");
  press(a, 51);
  shows(a, " 3.00"); /* the Spice ROM (FIX 4 on most, FIX 2 on the 37E and 38E) */
  np_close(a);
  printf("PASS HP-%s on Panamatik LP: %s runs on this face, 1 ENTER 2 + = 3\n", models[m].id, entry);
}

/* The menu's HP-67E, 35E, 45E, 55E, 70E and 80E run in the Woodstock calculator itself, as on
   the real board (LP manual pp. 8, 55-57): the face stays, with its keyboard and display. A
   state saved while one runs restores with it, and the menu leads back to the face's own. */

static void woodstock_inside(const char *root, unsigned m, const char *entry, unsigned type, const char *state) {
  np_app *a = start(root, m);
  hold(a, 62, 13000);
  for (int i = 0; i < 16 && !strstr(np_display_text(a), entry); i++)
    press(a, 51);
  shows(a, entry);
  press(a, 31); /* ENTER */
  sim_advance(a->sim, 12000);
  check(!strcmp(a->kml->model, models[m].id), "the face stays");
  check(running(a) == type, "the board runs the calculator picked");
  press(a, 34);
  digits(a, "1");
  press(a, 31);
  digits(a, "2");
  press(a, 51);
  shows(a, " 3."); /* 1 ENTER 2 + on the original ROM, run by the firmware */
  check(np_state_save(a, state), "save state");
  digits(a, "7");
  check(np_state_restore(a, state), "a state saved while it runs restores");
  sim_advance(a->sim, 2000);
  shows(a, " 3.");
  check(running(a) == type, "and runs the same calculator");
  hold(a, 62, 13000);
  for (int i = 0; i < 16 && !strstr(np_display_text(a), models[m].logo); i++)
    press(a, 41);
  shows(a, models[m].logo);
  press(a, 31);
  sim_advance(a->sim, 12000);

  check(running(a) == models[m].type, "the board runs the face's calculator again");
  np_close(a);
  remove(state);
  printf("PASS HP-%s on Panamatik LP: %s runs on this face, 1 ENTER 2 + = 3, state, and back\n", models[m].id, entry);
}

static int button_slot_of(const np_app *a, int key) {
  for (int i = 0; i < KML_MAX_BUTTON; i++)
    if (a->kml->button[i] && !a->kml->button[i]->virtual && a->kml->button[i]->user_keycode == key)
      return i;
  return -1;
}

/* Holds a key with a pointer of its own, as a second finger or a latched key does. */
static void pointer(np_app *a, unsigned id, int key, bool down) {
  for (int i = 0; i < KML_MAX_BUTTON; i++) {
    const kml_button_t *b = a->kml->button[i];
    if (b && !b->virtual && b->user_keycode == key) {
      np_pointer_id(a, id, b->offset.x + b->size.width / 2, b->offset.y + b->size.height / 2, down);
      sim_advance(a->sim, 1500);
      return;
    }
  }
  check(false, "the face has the key");
}

/* The HP-67E's A to E: the f key (second row, first column) held while a top-row key is
   pressed (LP manual p. 57). The app passes both keys to the board; with no program in
   memory B is the square root. */
static void hp67_keys(const char *root) {
  np_app *a = start(root, 2);
  hold(a, 62, 13000);
  for (int i = 0; i < 16 && !strstr(np_display_text(a), "HP-67E"); i++)
    press(a, 51);
  press(a, 31);
  sim_advance(a->sim, 12000);
  press(a, 34);
  digits(a, "4");
  pointer(a, 1, 21, true);  /* f */
  pointer(a, 2, 12, true);  /* B */
  pointer(a, 2, 12, false);
  pointer(a, 1, 21, false);
  sim_advance(a->sim, 3000);
  shows(a, " 2.00");
  /* With a mouse: f latched with a right click (Windows, the web), then B clicked. */
  digits(a, "9");
  for (int i = 0; i < KML_MAX_BUTTON; i++) {
    const kml_button_t *b = a->kml->button[i];
    if (b && !b->virtual && b->user_keycode == 21)
      check(np_pointer_latch(a, b->offset.x + b->size.width / 2, b->offset.y + b->size.height / 2), "f latches");
  }
  sim_advance(a->sim, 1500);
  pointer(a, 3, 12, true);
  pointer(a, 3, 12, false);
  sim_advance(a->sim, 3000);
  shows(a, " 3.00");
  np_close(a);
  puts("PASS HP-67E on the HP-25 face: f held with the B key takes the square root, also with f latched");
}

/* The Spice firmware's menu is a line of its six calculators (the same keys as the Woodstock's):
   every face can go to every other. */
static void spice_menu(const char *root) {
  static const char *const entry[6] = {"HP-31E 5LP", "HP-32E 5LP", "HP-33E 5LP", "HP-34E 5LP", "HP-37E 5LP", "HP-38E 5LP"};
  for (unsigned m = WOODSTOCKS; m < MODELS; m++) {
    if (!selected(m == 10))
      continue;
    unsigned own = models[m].type - 5;
    for (unsigned want = 0; want < 6; want++) {
      /* Exercise every destination on the 34C. On the other keyboards,
         check cancellation on the native entry and travel to both ends. */
      if (m != 10 && want != own && want != 0 && want != 5) continue;
      np_app *a = start(root, m);
      hold(a, 62, 13000);
      shows(a, entry[own]);
      for (int i = 0; i < 12 && !strstr(np_display_text(a), entry[want]); i++)
        press(a, want > own ? 51 : 41); /* + goes forward, - back */
      shows(a, entry[want]);
      if (want == own) { /* CLx leaves the menu without switching */
        press(a, 34);
        sim_advance(a->sim, 3000);
        check(running(a) == models[m].type, "CLx cancels the model change");
        hold(a, 62, 13000);
      }
      press(a, 31); /* ENTER */
      sim_advance(a->sim, 12000);
      check(running(a) == 5 + want, "the firmware runs the calculator picked");
      check(!strcmp(a->kml->model, models[m].id), "on the face that is open");
      np_close(a);
    }
    printf("PASS HP-%s on Panamatik LP: CLx cancels and ENTER runs the selected model on this face\n",
           models[m].id);
  }
}

/* Sleep and the wake key: the board sleeps on the manual's sequence and the divide key wakes it. */
static void spice_sleep(const char *root) {
  static const struct { unsigned m; int key, count; } sleeper[] = {
      {6, 25, 2}, {7, 14, 2}, {8, 14, 1}, {10, 14, 1}, {11, 25, 2}, {12, 24, 2}};
  for (unsigned i = 0; i < sizeof sleeper / sizeof *sleeper; i++) {
    unsigned m = sleeper[i].m;
    np_app *a = start(root, m);
    for (int k = 0; k < sleeper[i].count; k++)
      press(a, sleeper[i].key);
    press(a, 71);
    sim_advance(a->sim, 20000);
    check(!strstr(np_display_text(a), "0.0"), "the board sleeps");
    press(a, 74);
    press(a, 72);
    press(a, 73);
    check(!strstr(np_display_text(a), "HP-"), "the keys of the first rows do not wake it");
    press(a, 71);
    shows(a, models[m].logo); /* it wakes showing the calculator's name */
    np_close(a);
    printf("PASS HP-%s on Panamatik LP: sleep, and key 71 wakes it\n", models[m].id);
  }
}

/* The library of the HP-33E/C and HP-34C (LP manual p. 36 and p. 41): an application program
   loaded with f f f RCL . nn shows its name, and the checksum function shows its number and
   checksum. The manual lists no checksums for these, so the values are the firmware's own; a
   program stored in the library and loaded again must give the same one. */
static void spice_library(const char *root) {
  static const struct { unsigned m; const char *name, *checksum; } apps[] = {
      {8, "n1?b", "Pr.115 0302"}, {9, "n1?b", "Pr.115 0302"}, {10, "Hor12. CUr", "Pr.115 4421"}};
  for (unsigned i = 0; i < sizeof apps / sizeof *apps; i++) {
    unsigned m = apps[i].m;
    if (!selected(m == 10)) continue; /* 34C application, 33E user program by default */
    np_app *a = start(root, m);
    sim_set_switch(a->sim, 1, 0); /* PRGM */
    sim_advance(a->sim, 3000);
    press(a, 14);
    press(a, 14);
    press(a, 14);
    press(a, 24);
    press(a, 73);
    digits(a, "05");
    sim_advance(a->sim, 40000);
    shows(a, apps[i].name);
    press(a, 34); /* the first key leaves the program's name */
    for (int k = 0; k < (m == 10 ? 1 : 2); k++)
      press(a, 15);
    press(a, 73);
    digits(a, "4");
    sim_advance(a->sim, 30000);
    shows(a, apps[i].checksum);
    np_close(a);
    printf("PASS HP-%s on Panamatik LP: application program 05 %s, checksum %s\n", models[m].id, apps[i].name,
           apps[i].checksum);
  }
  /* A program of the user's through the library: the same checksum after storing and loading. */
  static const unsigned user[] = {8, 10};
  for (unsigned i = 0; i < 2; i++) {
    if (!selected(user[i] == 8)) continue;
    np_app *a = start(root, user[i]);
    sim_set_switch(a->sim, 1, 0);
    sim_advance(a->sim, 3000);
    press(a, 14);
    press(a, 32); /* f CL PRGM */
    digits(a, "2");
    press(a, 61);
    digits(a, "3");
    press(a, 61);
    sim_advance(a->sim, 2000);
    press(a, 14);
    press(a, 14);
    press(a, 23);
    press(a, 73);
    digits(a, "07"); /* f f STO . 07 */
    sim_advance(a->sim, 30000);
    press(a, 34);
    for (int k = 0; k < (user[i] == 10 ? 1 : 2); k++)
      press(a, 15);
    press(a, 73);
    digits(a, "4");
    sim_advance(a->sim, 30000);
    char stored[16];
    snprintf(stored, sizeof stored, "%s", np_display_text(a) + 8);
    shows(a, "Pr. 07"); /* stored into library slot 07 */
    press(a, 34);
    press(a, 14);
    press(a, 32); /* f CL PRGM */
    sim_advance(a->sim, 3000);
    press(a, 14);
    press(a, 14);
    press(a, 24);
    press(a, 73);
    digits(a, "07"); /* f f RCL . 07 */
    sim_advance(a->sim, 30000);
    press(a, 34);
    for (int k = 0; k < (user[i] == 10 ? 1 : 2); k++)
      press(a, 15);
    press(a, 73);
    digits(a, "4");
    sim_advance(a->sim, 30000);
    shows(a, "Pr. 07");
    shows(a, stored);
    np_close(a);
    printf("PASS HP-%s on Panamatik LP: a program stored in library slot 07 loads back with checksum %s\n",
           models[user[i]].id, stored);
  }
}

/* A state saved with the board restores with the board, on the Spice faces as on the Woodstock's; the
   other board's state and a stock face's are not mixed up with it. */
static void state_identity(const char *root, const char *state) {
  char path[4096];
  unsigned m = 8; /* HP-33E */
  np_app *a = start(root, m);
  digits(a, "9");
  press(a, 31);
  digits(a, "8");
  /* A replacement can be opened and discarded while the current board is
     still running. Each must retain its own flash and clock. */
  uint8_t *flash = np_lp_flash(a->sim);
  np_app *other = start(root, 10);
  check(np_lp_flash(other->sim) != flash, "independent Spice boards");
  np_close(other);
  check(np_lp_flash(a->sim) == flash && flash, "the original Spice board still owns its flash");
  check(np_state_save(a, state), "save the Spice state");
  np_close(a);
  snprintf(path, sizeof path, "%s/33e-adaptive/33e.kml", root);
  a = np_open(path); /* a fresh face, stock firmware */
  check(a && !np_lp_present(a->sim), "stock face");
  check(np_state_restore(a, state), "restore the Spice state into a stock face");
  check(np_lp_present(a->sim), "the state brings the board back");
  sim_advance(a->sim, 3000);
  shows(a, "8.");
  press(a, 34);
  digits(a, "1");
  press(a, 31);
  digits(a, "1");
  press(a, 51);
  shows(a, "2.0000"); /* the Spice firmware, with its own ROM, runs on */
  check(np_lp_flash(a->sim)[LP_TYPE_ADDRESS] == models[m].type, "the flash names the HP-33E");
  np_close(a);
  /* The Woodstock board's state is not the Spice board's: the HP-33E face refuses it. */
  a = start(root, 2);
  check(np_state_save(a, state), "save a Woodstock state");
  np_close(a);
  snprintf(path, sizeof path, "%s/33e-adaptive/33e.kml", root);
  a = np_open(path);
  check(a && np_firmware_select(a, "33e-lp"), "the Spice board on the HP-33E");
  check(!np_state_restore(a, state), "a Woodstock state does not restore into the Spice board");
  np_close(a);
  remove(state);
  puts("PASS a state saved with the Spice board restores with it; a Woodstock state is refused");
}

/* the walk-through: start a 25C, switch to the 27 with the firmware's menu, let it
   sleep, go to the 27 and back with the app's own switcher (each calculator is the app's own
   saved state), then back to the 25 with the firmware's menu. The face never changes by itself,
   and the firmware keeps each of its calculators' memory: no reset anywhere. */
static void store(np_app *a, const char *value, const char *reg) {
  press(a, 34);
  digits(a, value);
  press(a, 23); /* STO: the same key on the HP-25 and the HP-27 */
  digits(a, reg);
  press(a, 34);
}
static void recall(np_app *a, const char *reg, const char *expected) {
  press(a, 34);
  press(a, 24); /* RCL */
  digits(a, reg);
  shows(a, expected);
}
static np_app *reopen(const char *root, unsigned m, const char *state) {
  char path[4096];
  snprintf(path, sizeof path, "%s/%s-adaptive/%s.kml", root, models[m].id, models[m].id);
  np_app *a = np_open(path);
  check(a && np_state_restore(a, state), "the app's switcher reopens the calculator from its state");
  check(np_lp_present(a->sim), "with the board");
  sim_advance(a->sim, 3000);
  return a;
}
static void walk_through(const char *root, const char *state, const char *other) {
  np_app *a = start(root, 3); /* 25C */
  store(a, "9", "1");
  switch_to(a, "HP-27E LP", 51);
  check(running(a) == 3 && !strcmp(a->kml->model, "25c"), "the 25C face runs the 27");
  store(a, "4", "2");
  press(a, 14);
  press(a, 71); /* f divide: sleep, when the firmware writes its settings */
  sim_advance(a->sim, 20000);
  check(lp_board_asleep(np_lp_board(a->sim)), "asleep");
  check(np_lp_board(a->sim)->type == 3, "the firmware recorded the 27");
  press(a, 71);
  sim_advance(a->sim, 3000);
  shows(a, "HP-27E LP");
  check(!strcmp(a->kml->model, "25c"), "and the face is still the 25C");
  check(np_state_save(a, state), "save the 25C as the app's switcher does");
  np_close(a);
  /* The app's switcher: the 27 is a calculator of its own. */
  a = start(root, 4);
  store(a, "5", "3");
  check(np_state_save(a, other), "save the 27");
  np_close(a);
  /* Back to the 25C with the app's switcher: as it was left, running the 27, memory kept. */
  a = reopen(root, 3, state);
  shows(a, "HP-27E LP");
  check(running(a) == 3, "the 25C still runs the 27");
  recall(a, "2", "4.00");
  switch_to(a, "HP-25E LP", 41);
  check(running(a) == 2, "the firmware's menu goes back to the 25");
  recall(a, "1", "9.00"); /* the 25's memory, kept through it all */
  np_close(a);
  a = reopen(root, 4, other);
  recall(a, "3", "5.00");
  check(running(a) == 3, "the 27 kept its own");
  np_close(a);
  remove(state);
  remove(other);
  puts("PASS the walk-through: 25C, its menu to the 27, sleep, the app to the 27 and back, its menu to the 25: "
       "the face never changes by itself, R1 = 9 and R2 = 4 kept, no reset");
}

/* Woodstock to Spice and back on the firmware's menu, with a sleep and a state saved and
   restored while the Spice calculator runs: the switcher stays usable (the Woodstock firmware
   stays) and each calculator keeps its memory. */
static void woodstock_spice_back(const char *root, const char *state) {
  np_app *a = start(root, 3); /* 25C */
  store(a, "9", "1");
  switch_to(a, "HP-33E LP", 51);
  check(running(a) == 7, "the 25C runs the 33E");
  press(a, 34);
  digits(a, "6");
  press(a, 31);
  digits(a, "7");
  press(a, 51);
  shows(a, " 13.0000");
  idle(a, 80); /* past the firmware's minute: it sleeps and writes its settings */
  check(lp_board_asleep(np_lp_board(a->sim)), "the board slept");
  check(np_lp_board(a->sim)->type == 7, "the firmware recorded the 33E");
  press(a, 71);
  sim_advance(a->sim, 3000);
  shows(a, "HP-33E LP");
  check(!strcmp(a->kml->model, "25c") && !strcmp(np_firmware_current(a), "25c-lp"),
        "the face and the Woodstock firmware stay");
  check(np_state_save(a, state), "save while the 33E runs");
  np_close(a);
  a = reopen(root, 3, state);
  check(running(a) == 7, "restores running the 33E");
  press(a, 34);
  shows(a, " 13.0000"); /* the 33E's stack */
  switch_to(a, "HP-25E LP", 41); /* the Woodstock calculators are still in the menu */
  check(running(a) == 2, "back to the 25");
  recall(a, "1", "9.00");
  np_close(a);
  remove(state);
  puts("PASS Woodstock to Spice and back: the 25C runs the 33E, sleeps, saves and restores; its menu goes back to the 25 "
       "with R1 = 9 kept");
}

/* Option B: a default face whose board runs another calculator shows that
   calculator's keys, from its default face, and the firmware's name for it under the keys; the
   HP-67E and the Classics, which have no face, the name only. Back on its own calculator, or
   with the setting off, the face is exactly the plain one again. A bitmap face is left alone. */
static uint64_t picture(const np_app *a) {
  uint64_t h = 1469598103934665603ull;
  for (size_t i = 0; i < (size_t)a->width * a->height; i++)
    h = (h ^ a->base[i]) * 1099511628211ull;
  return h;
}
static void dressed(np_app *a, const char *label, bool keys) {
  check(np_lp_guise_update(a), "the face is laid out again");
  check(!strcmp(a->guise_label, label), label);
  check((a->guise_face[0] != NULL) == keys, keys ? "with the other calculator's keys" : "the name only");
  check(!np_lp_guise_update(a), "once");
}
static void guise(const char *root) {
  static const char *const names[17] = {"HP-21E LP", "HP-22E LP", "HP-25E LP", "HP-27E LP", "HP-29E LP", "HP-31E LP",
      "HP-32E LP", "HP-33E LP", "HP-34E LP", "HP-37E LP", "HP-38E LP", "HP-67E LP", "HP-35E LP", "HP-45E LP",
      "HP-55E LP", "HP-70E LP", "HP-80E LP"};
  np_app *a = start(root, 3); /* 25C */
  char name[24];
  for (unsigned t = 0; t < 17; t++)
    check(np_lp_model_name(a->sim, t, name, sizeof name) && !strcmp(name, names[t]), names[t]);
  check(!np_lp_guise_update(a), "its own calculator: the plain face");
  uint64_t plain = picture(a);
  switch_to(a, "HP-27E LP", 51);
  dressed(a, "Panamatik HP-27E LP", true);
  uint64_t as27 = picture(a);
  check(as27 != plain, "the face changed");
  check(np_face_press_art(a, button_slot_of(a, 23)) != NULL, "a dressed key has its pressed artwork");
  np_set_lp_guise(false);
  check(np_lp_guise_update(a) && picture(a) == plain, "the setting off gives the plain face");
  np_set_lp_guise(true);
  check(np_lp_guise_update(a) && picture(a) == as27, "and on again the dressed one");
  switch_to(a, "HP-33E LP", 51);
  dressed(a, "Panamatik HP-33E LP", true); /* a Spice calculator on the Woodstock board */
  switch_to(a, "HP-67E LP", 51);
  dressed(a, "Panamatik HP-67E LP", true); /* the 67's keys one row down (hp67e_guise) */
  check(a->guise_shift == 1 && !strcmp(a->guise_letters, "ABCDE"), "A-E above the top row");
  switch_to(a, "HP-45E LP", 51);
  dressed(a, "Panamatik HP-45E LP", false);
  switch_to(a, "HP-25E LP", 41);
  check(np_lp_guise_update(a) && !a->guise_label[0] && picture(a) == plain, "its own calculator again: the plain face");
  np_close(a);
  a = start(root, 8); /* 33E */
  switch_to(a, "HP-34E 5LP", 51);
  dressed(a, "Panamatik HP-34E SLP", true);
  np_close(a);
  a = start(root, 0); /* 21 */
  switch_to(a, "HP-25E LP", 51);
  dressed(a, "Panamatik HP-25E LP", true);
  np_close(a);
#ifndef NP_TEST_DEFAULT_FACES
  char path[4096];
  snprintf(path, sizeof path, "%s/25c/25c.kml", root);
  a = np_open(path);
  check(a && !a->face && np_firmware_select(a, "25c-lp"), "the bitmap 25C face with the board");
  sim_advance(a->sim, 6000);
  press(a, 34);
  switch_to(a, "HP-27E LP", 51);
  check(!np_lp_guise_update(a) && !a->guise_label[0], "a bitmap face is left alone");
  np_close(a);
  puts("PASS Panamatik guises leave bitmap faces alone");
#endif
  puts("PASS Panamatik keys: the 25C as the 27, the 33E, the 67E and the 45E (name only), the 33E as the 34C, the 21 as the 25; "
       "the firmware's names for all 17; plain again on its own calculator and with the setting off");
}

/* Option B in landscape, where nothing fits under the keys: the 25C's Continuous Memory script
   beside the display gives way to the name, on two lines in its column; a landscape Spice face
   puts it above its switches; the switches keep their own labels. */
extern const unsigned char np_card_font_heros[];
static np_face *face_file(const char *root, const char *model, const char *file) {
  char path[4096], error[256];
  snprintf(path, sizeof path, "%s/%s-adaptive/%s", root, model, file);
  np_face *f = np_face_load(path, error, sizeof error);
  check(f != NULL, path);
  return f;
}
static bool text_at(const np_face_layout *L, const char *text, double *x, double *y) {
  for (size_t i = 0; i < L->draw_count; i++)
    if (L->draw[i].kind == NP_FACE_TEXT && L->draw[i].text && !strcmp(L->draw[i].text, text)) {
      if (x)
        *x = L->draw[i].x;
      if (y)
        *y = L->draw[i].y;
      return true;
    }
  return false;
}
static void landscape_guise(const char *root, const char *host, const char *guest, const char *label,
                            const char *first, const char *second, bool column) {
  char file[64];
  snprintf(file, sizeof file, "%s-landscape.face", host);
  np_face *h = face_file(root, host, file);
  snprintf(file, sizeof file, "%s-landscape.face", guest);
  np_face *g = face_file(root, guest, file);
  np_face_layout L = {0}, plain = {0};
  check(np_face_resolve(h, np_face_design_width(h), np_face_design_height(h), &L) &&
        np_face_resolve(h, np_face_design_width(h), np_face_design_height(h), &plain), "resolve landscape");
  np_face_guise guise = {g, label, np_card_font_heros};
  check(np_face_apply_guise(&guise, &L), "dress the landscape face");
  double x1, y1, x2 = 0, y2 = 0;
  check(text_at(&L, first, &x1, &y1) && (!second || text_at(&L, second, &x2, &y2)), label);
  double right = L.display.x + L.display.w;
  if (column)
    check(x1 > right && x2 > right && y1 < y2 && y2 < L.display.y + L.display.h + L.display.h,
          "beside the display, on two lines");
  else
    check(y1 > L.display.y + L.display.h && y1 < L.key[0].y, "under the display, above the keys");
  for (size_t i = 0; i < plain.draw_count; i++)   /* every switch label where it was */
    if (plain.draw[i].kind == NP_FACE_TEXT && plain.draw[i].text && plain.draw[i].y < L.key[0].y &&
        (!strcmp(plain.draw[i].text, "OFF") || !strcmp(plain.draw[i].text, "ON") ||
         !strcmp(plain.draw[i].text, "PRGM") || !strcmp(plain.draw[i].text, "RUN"))) {
      bool kept = false;   /* the same text at the same place (a face may have several) */
      for (size_t j = 0; !kept && j < L.draw_count; j++)
        kept = L.draw[j].kind == NP_FACE_TEXT && L.draw[j].text && !strcmp(L.draw[j].text, plain.draw[i].text) &&
               fabs(L.draw[j].x - plain.draw[i].x) < 0.5 && fabs(L.draw[j].y - plain.draw[i].y) < 0.5;
      if (!kept)
        printf("  %s at %.1f %.1f moved\n", plain.draw[i].text, plain.draw[i].x, plain.draw[i].y);
      check(kept, plain.draw[i].text);
    }
  /* nothing but the name in the column: the script is gone */
  size_t beside = 0;
  for (size_t i = 0; column && i < L.draw_count; i++) {
    const np_face_draw *d = &L.draw[i];
    double x = d->kind == NP_FACE_PATH ? d->px + (d->path_count ? d->path[0].x * d->psx : 0) : d->x;
    double y = d->kind == NP_FACE_PATH ? d->py + (d->path_count ? d->path[0].y * d->psy : 0) : d->y;
    bool name = d->kind == NP_FACE_TEXT && d->text && (!strcmp(d->text, first) || (second && !strcmp(d->text, second)));
    if (!name && d->tag == NP_FACE_TAG_NONE && x > right + 4 && x < x1 + 0.05 * L.width && y > L.display.y &&
        y < L.display.y + L.display.h)
      beside++;
  }
  check(!beside, "the Continuous Memory script gave way");
  np_face_layout_free(&L);
  np_face_layout_free(&plain);
  np_face_free(g);
  np_face_free(h);
}
/* A legend's runs go together at any size. On a large window the 34C as the 37E
   lost the 1 of 1/x and the superscript x of y^x (raised above the rest, past the key's cover),
   and the 37E as the 31E kept its own 1 and x under the 31E's legends. The texts of the guest's
   and the host's a dressed face draws, at half and twice the design size: the same. */
static void dressed_texts(const char *root, const char *host, const char *guest, double scale, int count[2]) {
  char file[64];
  snprintf(file, sizeof file, "%s.face", host);
  np_face *h = face_file(root, host, file);
  snprintf(file, sizeof file, "%s.face", guest);
  np_face *g = face_file(root, guest, file);
  np_face_layout L = {0};
  check(np_face_resolve(h, (int)(np_face_design_width(h) * scale), (int)(np_face_design_height(h) * scale), &L),
        "resolve");
  np_face_guise guise = {g, "Panamatik", np_card_font_heros};
  check(np_face_apply_guise(&guise, &L), "dress the face");
  count[0] = count[1] = 0;
  for (size_t i = 0; i < L.draw_count; i++)
    if (L.draw[i].kind == NP_FACE_TEXT)
      count[L.draw[i].font ? 0 : 1]++;
  np_face_layout_free(&L);
  np_face_free(g);
  np_face_free(h);
}
static void any_size(const char *root) {
  static const char *const pairs[][2] = {{"34c", "37e"}, {"37e", "31e"}};
  for (unsigned p = 0; p < 2; p++) {
    int small[2], large[2];
    dressed_texts(root, pairs[p][0], pairs[p][1], 0.5, small);
    dressed_texts(root, pairs[p][0], pairs[p][1], 2, large);
    char what[96];
    snprintf(what, sizeof what, "the %s as the %s: %d and %d legend runs, %d and %d of its own", pairs[p][0],
             pairs[p][1], small[0], large[0], small[1], large[1]);
    check(small[0] == large[0] && small[1] == large[1], what);
  }
}
static void landscape(const char *root) {
  landscape_guise(root, "25c", "27", "Panamatik HP-27E LP", "Panamatik", "HP-27E LP", true);
  landscape_guise(root, "21", "25", "Panamatik HP-25E LP", "Panamatik", "HP-25E LP", true);
  landscape_guise(root, "33e", "34c", "Panamatik HP-34E SLP", "Panamatik HP-34E SLP", NULL, false);
  any_size(root);
  puts("PASS Panamatik keys in landscape: the name beside the display in place of the 25C's script (the 21 too), "
       "above the switches on the 33E; the switches keep their labels; at any size, every run of a legend");
}

/* The HP-67E on a Woodstock face: the current HP-67 default face's keys one
   row down, as the firmware gives them (a Woodstock key is the 67 key under it on a short press,
   LP manual p. 57), the 67's own top row not shown; A-E above the Woodstock's top row in the
   67's a-e style (its regular font, its shift-legend gold); every legend under a key kept, the
   name under the keys clear of them, and in landscape none of them on the nameplate. */
static const np_face_draw *text_item(const np_face_layout *L, const char *text) {
  for (size_t i = 0; i < L->draw_count; i++)
    if (L->draw[i].kind == NP_FACE_TEXT && L->draw[i].text && !strcmp(L->draw[i].text, text))
      return &L->draw[i];
  return NULL;
}
static bool inside_key(const np_face_layout *L, int code, const np_face_draw *d) {
  for (int i = 0; d && i < L->key_count; i++)
    if (L->key_code[i] == code)
      return d->x >= L->key[i].x && d->x <= L->key[i].x + L->key[i].w && d->y >= L->key[i].y &&
             d->y <= L->key[i].y + L->key[i].h;
  return false;
}
static double nameplate_top(const np_face_layout *L) {
  double bottom = 0, top = 1e9;
  for (int i = 0; i < L->key_count; i++)
    bottom = fmax(bottom, L->key[i].y + L->key[i].h);
  for (size_t i = 0; i < L->draw_count; i++)
    if (L->draw[i].tag == NP_FACE_TAG_FRAME && L->draw[i].kind == NP_FACE_RECT && L->draw[i].y >= bottom)
      top = fmin(top, L->draw[i].y);
  return top;
}

/* Legend paths (a path anchored like a text, "uniform", as the HP-67's arrows and blue f are, not
   pressed art) whose box lies in [x0, x1) x [y0, y1). */
static int legend_paths(const np_face_layout *L, double x0, double y0, double x1, double y1) {
  int n = 0;
  for (size_t i = 0; i < L->draw_count; i++) {
    const np_face_draw *d = &L->draw[i];
    if (d->kind != NP_FACE_PATH || !d->uniform || d->when || d->when_key || d->tag == NP_FACE_TAG_FRAME)
      continue;
    double top = 1e9, bottom = -1e9, left = 1e9, right = -1e9;
    for (int v = 0; v < d->path_count; v++) {
      double x = d->px + d->path[v].x * d->psx, y = d->py + d->path[v].y * d->psy;
      top = fmin(top, y); bottom = fmax(bottom, y); left = fmin(left, x); right = fmax(right, x);
    }
    n += left >= x0 && right < x1 && top >= y0 && bottom < y1;
  }
  return n;
}
static int key_at(const np_face_layout *L, int code) {
  for (int i = 0; i < L->key_count; i++)
    if (L->key_code[i] == code)
      return i;
  return -1;
}
static np_face_box cover_of(const np_face_layout *L, int k) {
  return L->key_cover[k].w > 0 && L->key_cover[k].h > 0 ? L->key_cover[k] : L->key[k];
}
/* Between key k's cover and the next row's keys (their covers can reach up into the legends, as
   the 25C's do): where its legends are. */
static void legend_band(const np_face_layout *L, int k, double band[4]) {
  np_face_box c = cover_of(L, k);
  double next = 1e9;
  for (int j = 0; j < L->key_count; j++) {
    np_face_box o = L->key[j];
    if (o.y > c.y + c.h / 2 && o.x < c.x + c.w && o.x + o.w > c.x)
      next = fmin(next, o.y);
  }
  band[0] = c.x - c.w / 2.0; band[1] = c.y + c.h - 2; band[2] = c.x + 1.5 * c.w;
  band[3] = next < 1e9 ? next + 2 : c.y + 2.0 * c.h;
}
/* Every legend path of the guest from its second key row down (a path anchored like a text, as the
   HP-67's arrows and blue f are; not pressed art) has its own copy in the dressed layout: the same
   fill and vertices (np_face_apply_guise copies them; only where they go changes). The number of them. */
static int paths_copied(const np_face_layout *G, const np_face_layout *L) {
  double row1 = -1e9;
  for (int i = 0; i < G->key_count; i++)
    if (G->key_code[i] / 10 == 1)
      row1 = fmax(row1, cover_of(G, i).y + cover_of(G, i).h);
  bool *taken = calloc(L->draw_count + 1, 1);
  int n = 0;
  for (size_t i = 0; i < G->draw_count; i++) {
    const np_face_draw *d = &G->draw[i];
    if (d->kind != NP_FACE_PATH || !d->uniform || d->when || d->when_key || d->tag == NP_FACE_TAG_FRAME ||
        legend_paths(&(np_face_layout){.draw = (np_face_draw *)d, .draw_count = 1}, -1e9, row1, 1e9, 1e9) != 1)
      continue;
    size_t found = L->draw_count;
    for (size_t j = 0; j < L->draw_count && found == L->draw_count; j++) {
      const np_face_draw *e = &L->draw[j];
      if (!taken[j] && e->kind == NP_FACE_PATH && e->fill == d->fill && e->path_count == d->path_count &&
          !memcmp(e->path, d->path, (size_t)d->path_count * sizeof *d->path))
        found = j;
    }
    if (found == L->draw_count) {
      free(taken);
      return -1;
    }
    taken[found] = true;
    n++;
  }
  free(taken);
  return n;
}
static void hp67e_dressed(const char *root, const char *host, bool wide, double scale) {
  char file[64];
  snprintf(file, sizeof file, "%s%s.face", host, wide ? "-landscape" : "");
  np_face *h = face_file(root, host, file);
  np_face *g = face_file(root, "67", wide ? "67-landscape.face" : "67.face");
  np_face_layout L = {0}, G = {0};
  /* scale: a small window too, where a legend between two keys comes within a pixel of a cover */
  check(np_face_resolve(h, (int)lround(np_face_design_width(h) * scale), (int)lround(np_face_design_height(h) * scale), &L),
        "resolve the host");
  check(np_face_resolve(g, np_face_design_width(g), np_face_design_height(g), &G), "resolve the 67");
  np_face_guise guise = {g, "Panamatik HP-67E LP", np_card_font_heros, 1, "ABCDE"};
  check(np_face_apply_guise(&guise, &L), "dress the face as the 67E");
  /* The 67's second row on the Woodstock's top row, its ENTER row on the Woodstock's. */
  check(inside_key(&L, 12, text_item(&L, "GTO")) && inside_key(&L, 13, text_item(&L, "DSP")) &&
        inside_key(&L, 15, text_item(&L, "SST")), "GTO DSP SST on the top row");
  check(inside_key(&L, 23, text_item(&L, "STO")) && inside_key(&L, 24, text_item(&L, "RCL")), "STO RCL under them");
  const np_face_draw *enter = NULL;   /* "ENTER" and its arrow */
  for (size_t i = 0; !enter && i < L.draw_count; i++)
    if (L.draw[i].kind == NP_FACE_TEXT && L.draw[i].text && !strncmp(L.draw[i].text, "ENTER", 5))
      enter = &L.draw[i];
  check(inside_key(&L, 31, enter), "ENTER");
  check(inside_key(&L, 74, text_item(&L, "SPACE")), "R/S (SPACE) at the bottom right");
  check(!text_item(&L, "FIX") || text_item(&L, "FIX")->y > L.key[0].y + L.key[0].h, "the host's FIX is gone");
  /* The 67's top row is not there: its a-e. */
  for (const char *const *t = (const char *const[]){"a", "b", "c", "d", "e", NULL}; *t; t++)
    check(!text_item(&L, *t), "no a-e");
  /* A-E above the top row, in the 67's a-e style. */
  const np_face_draw *style = text_item(&G, "a");
  check(style != NULL, "the 67's a");
  const char *const letters[5] = {"A", "B", "C", "D", "E"};
  double line = -1;   /* the letters' cap-height centre: one line across the row */
  for (int c = 0; c < 5; c++) {
    const np_face_draw *d = NULL;
    for (size_t i = 0; i < L.draw_count; i++)   /* the topmost (the 67's D of D>R is gold too) */
      if (L.draw[i].kind == NP_FACE_TEXT && L.draw[i].text && !strcmp(L.draw[i].text, letters[c]) &&
          L.draw[i].fill == style->fill && (!d || L.draw[i].y < d->y))
        d = &L.draw[i];
    check(d != NULL, letters[c]);
    int k = -1;
    for (int i = 0; i < L.key_count; i++)
      if (L.key_code[i] == 11 + c)
        k = i;
    check(k >= 0 && fabs(d->x - (L.key[k].x + L.key[k].w / 2.0)) < 1 && d->y < L.key[k].y &&
          d->y > L.key[k].y - L.key[k].h, "over its key");
    check(d->bold == NP_FACE_REGULAR && d->font == np_face_font_data(g, NP_FACE_REGULAR, NULL), "the 67's regular font");
    check(line < 0 || fabs(d->y - line) < 0.01, "A-E on one line");
    line = d->y;
  }
  /* Every text is drawn with glyphs its font has (the guest's own fonts for its legends). */
  char glyphs[256];
  check(np_face_layout_glyphs_valid(h, &L, glyphs, sizeof glyphs), glyphs);
  /* The legends the 67 draws as paths: R->P, D->R and H->H.MS's arrows under 1, 2 and 3 (host 62 to
     64, the 67's 72 to 74), the blue f of GSB f and LBL f (under host 12 and 15), and the others:
     each of the 67's from its second key row down has its copy. */
  check(paths_copied(&G, &L) >= 14, "every legend path of the 67 (its arrows, the blue f) under the Woodstock's keys");
  for (int code = 62; code <= 64; code++) {
    double band[4];
    legend_band(&L, key_at(&L, code), band);
    check(legend_paths(&L, band[0], band[1], band[2], band[3]) >= 4, "the double arrow under 1, 2 and 3");
  }
  for (const char *const *t = (const char *const[]){"GSB", "LBL", NULL}; *t; t++) {
    const np_face_draw *d = text_item(&L, *t);
    check(d && legend_paths(&L, d->x, d->y - d->size, d->x + 4 * d->size, d->y + d->size) >= 1, "the blue f after GSB and LBL");
  }
  /* Every legend under a 67 key from its second row down comes (the gold half of the pairs too). */
  static const char *const legends[] = {"GSB", "FIX", "SCI", "LBL", "DSZ", "ISZ", "CL REG", "CL PRGM", "LN", "LOG",
                                        "SIN", "COS", "TAN", "%", "%CH", "INT", "FRAC", "STK",
                                        "\xee\x84\x83=0", NULL};   /* x=0 (U+E103, the 67 font's x) */
  for (int i = 0; legends[i]; i++)
    check(text_item(&L, legends[i]) != NULL, legends[i]);
  /* Nothing under the bottom row reaches the nameplate; the name clears the legends. */
  double plate = nameplate_top(&L), caps = 0;
  for (int i = 0; i < L.key_count; i++)
    caps = fmax(caps, L.key[i].y + L.key[i].h);
  const np_face_draw *name = text_item(&L, "Panamatik HP-67E LP");
  for (size_t i = 0; i < L.draw_count; i++) {
    const np_face_draw *d = &L.draw[i];
    if (d->kind != NP_FACE_TEXT || d == name || d->y < caps || d->y > plate || d->tag == NP_FACE_TAG_FRAME)
      continue;
    check(d->y + 0.5 * d->size <= plate, "a legend clear of the nameplate");
    if (name)
      check(d->y + 0.5 * d->size < name->y - 0.36 * name->size, "the name clear of the legends");
  }
  check(wide || name, "the name under the keys");
  if (wide)
    check(text_at(&L, "Panamatik", NULL, NULL) && text_at(&L, "HP-67E LP", NULL, NULL), "the name beside the display");
  np_face_layout_free(&L);
  np_face_layout_free(&G);
  np_face_free(g);
  np_face_free(h);
}

/* The guise's keys press as the face's own do (the pivot press): each host key with
   pressed art ("when key CODE 1") looks different held down, and its art answers to the host's
   key code, not the guest's (the HP-67E's keys are the 67's one row down). */
static void guise_press(const char *root, const char *host, const char *guest, int shift, bool wide) {
  char file[64];
  snprintf(file, sizeof file, "%s%s.face", host, wide ? "-landscape" : "");
  np_face *h = face_file(root, host, file);
  snprintf(file, sizeof file, "%s%s.face", guest, wide ? "-landscape" : "");
  np_face *g = face_file(root, guest, file);
  np_face_layout L = {0};
  int W = (int)lround(np_face_design_width(h) * 0.5), H = (int)lround(np_face_design_height(h) * 0.5);
  check(np_face_resolve(h, W, H, &L), "resolve the host");
  np_face_guise guise = {g, "Panamatik", np_card_font_heros, shift, shift ? "ABCDE" : NULL};
  check(np_face_apply_guise(&guise, &L), "dress the face");
  for (size_t i = 0; i < L.draw_count; i++)
    if (L.draw[i].when_key)
      check(key_at(&L, L.draw[i].key) >= 0, "pressed art answers to a host key's code");
  uint32_t *rest = malloc((size_t)W * H * sizeof *rest);
  check(rest && np_face_paint(h, &L, rest), "paint the dressed face");
  int pressed = 0;
  for (int k = 0; k < L.key_count; k++) {
    int code;
    bool down = false;
    if (!np_face_key(h, k, &code, &down) || !down)
      continue;
    np_face_box b = cover_of(&L, k);
    uint32_t *img = malloc((size_t)b.w * b.h * sizeof *img);
    check(img && np_face_paint_key(h, &L, L.key_code[k], b, img), "paint a held key");
    long differ = 0;
    for (int y = 0; y < b.h; y++)
      for (int x = 0; x < b.w; x++)
        differ += img[y * b.w + x] != rest[(b.y + y) * W + b.x + x];
    if (differ < (long)b.w * b.h / 50) {
      fprintf(stderr, "%s as %s%s: key %d held looks as it rests (%ld pixels differ)\n", host, guest, wide ? " (landscape)" : "",
              L.key_code[k], differ);
      check(false, "a held key rises");
    }
    pressed++;
    free(img);
  }
  check(pressed >= L.key_count - 1, "the keys have pressed art");
  free(rest);
  np_face_layout_free(&L);
  np_face_free(g);
  np_face_free(h);
}
static void guise_presses(const char *root) {
  for (int wide = 0; wide < 2; wide++) {
    guise_press(root, "25c", "67", 1, wide);
    guise_press(root, "29c", "67", 1, wide);
    guise_press(root, "25c", "27", 0, wide);
    guise_press(root, "33c", "34c", 0, wide);
  }
  puts("PASS Panamatik keys press as the face's own: the HP-67E's (the 67's keys one row down), the 27E's and a "
       "Spice guise's keys rise and pivot when held (portrait and landscape)");
}
static void hp67e_guise(const char *root) {
  /* The design size, and the sizes of small windows (the Windows and web defaults are about half). */
  static const double scales[] = {1, 0.6, 0.54, 0.5, 0.45, 0.4, 0.36};
  for (size_t i = 0; i < sizeof scales / sizeof scales[0]; i++) {
    hp67e_dressed(root, "25c", false, scales[i]);
    hp67e_dressed(root, "29c", false, scales[i]);
    hp67e_dressed(root, "25c", true, scales[i]);
    hp67e_dressed(root, "29c", true, scales[i]);
  }
  puts("PASS Panamatik keys for the HP-67E: the 67's keys one row down, A-E above the top row in its a-e style, "
       "every legend (the path ones too, every text's glyphs in its font), the name clear of them, none on "
       "the nameplate (25C and 29C, portrait and landscape, at the design size and small windows)");
}

/* Edit > Reset (it went back to the HP-67E he had left): the board's reset, after
   which the firmware starts the calculator its flash names. The firmware keeps that number in RAM
   (DefaultTypeNr, HP25LP.c 3224) and writes it to flash only when it goes to sleep (3478-3486);
   it reads it from flash when it starts (3717-3732). So a calculator picked on the menu survives a
   reset once the board has slept with it; Factory Reset gives the face's own. */
static void reset_starts_saved(const char *root) {
  np_app *a = start(root, 3); /* 25C */
  switch_to(a, "HP-67E LP", 51);
  hold(a, 71, 40000); /* divide held: sleep on every calculator (LP manual p. 57); its settings go to flash */
  sim_advance(a->sim, 20000);
  check(lp_board_asleep(np_lp_board(a->sim)), "asleep in the 67E");
  press(a, 71);
  sim_advance(a->sim, 30000);
  press(a, 34);
  press(a, 34);
  switch_to(a, "HP-25E LP", 41);
  check(running(a) == 2, "the 25 picked, no sleep since");
  sim_reset(a->sim);
  sim_advance(a->sim, 12000);
  check(running(a) == 11, "Reset starts the 67E, the calculator in flash");
  np_lp_factory_reset(a->sim);
  sim_advance(a->sim, 12000);
  check(running(a) == 2, "Factory Reset starts the face's calculator");
  press(a, 34);
  switch_to(a, "HP-27E LP", 51);
  hold(a, 71, 40000);
  sim_advance(a->sim, 20000);
  check(lp_board_asleep(np_lp_board(a->sim)), "asleep in the 27");
  press(a, 71);
  sim_advance(a->sim, 30000);
  sim_reset(a->sim);
  sim_advance(a->sim, 12000);
  check(running(a) == 3, "after a sleep in the 27, Reset starts the 27");
  np_close(a);
  puts("PASS Reset starts the calculator the board last slept with (the firmware's flash): the 67E after picking the "
       "25 without a sleep, the 27 after a sleep in it; Factory Reset starts the face's");
}

/* A stock face is untouched by the board code: the original ROM answers. */
static void stock_unchanged(const char *root) {
  char path[4096];
  snprintf(path, sizeof path, "%s/25-adaptive/25.kml", root);
  np_app *a = np_open(path);
  check(a, "open stock");
  sim_advance(a->sim, 6000);
  digits(a, "2");
  press(a, 31);
  digits(a, "3");
  press(a, 51);
  shows(a, "5.");
  check(!np_lp_present(a->sim), "no board on stock firmware");
  np_close(a);
  puts("PASS stock firmware runs without the board");
}

/* The register editor of the Android app and the register windows build a table of the sim's
   registers on every refresh. The LP board has about half a million elements (its flash and
   RAM), far past the table's limit: the build must refuse at once. It once grew the table a
   row at a time first, which kept an Android phone's main thread busy for minutes. */
static void registers_refused(const char *root) {
  np_app *a = start(root, 2);
  np_register_rows rows = {0};
  double best = 1e9;
  for (int i = 0; i < 5; i++) {
    struct timespec t0, t1;
    clock_gettime(CLOCK_MONOTONIC, &t0);
    bool built = np_rr_build(a, &rows);
    clock_gettime(CLOCK_MONOTONIC, &t1);
    check(!built && !rows.rows && !rows.count, "the register table of the LP board is refused");
    double ms = (t1.tv_sec - t0.tv_sec) * 1e3 + (t1.tv_nsec - t0.tv_nsec) / 1e6;
    if (ms < best) best = ms;
  }
  printf("  register table refused in %.3f ms\n", best);
  check(best < 1.0, "the refusal does not build the table first");
  np_close(a);
  puts("PASS register table of the LP board refused at once");
}

/* The clock shows the host's local time whenever the board is used (request): on a
   fresh board, whose firmware sets 1 January 2000 at its start, and on a restored state, whatever
   the calculator was set to. It ticks with the host clock.

   The digits are lit in turn, and for one word, about once in 1500, the digit being switched on
   reads as a blank. With the computer's clock, the seconds shifted the firmware's work a little
   from run to run, so any reading could meet that word. With GNU ld the test supplies the host
   clock: it stands still except where the test moves it, and every run reads the same words. */
#ifdef NP_TEST_HOST_CLOCK
static time_t host_seconds = 1709211958; /* 2024-02-29 13:05:58 UTC */
time_t __wrap_time(time_t *out) {
  if (out)
    *out = host_seconds;
  return host_seconds;
}
int __real_clock_gettime(clockid_t id, struct timespec *ts);
int __wrap_clock_gettime(clockid_t id, struct timespec *ts) {
  if (id != CLOCK_REALTIME)
    return __real_clock_gettime(id, ts);
  ts->tv_sec = host_seconds;
  ts->tv_nsec = 0;
  return 0;
}
static void host_passes(int seconds) { host_seconds += seconds; }
enum { LATE = 0 };
#else
static void host_passes(int seconds) {
  const struct timespec nap = {seconds, 0};
  nanosleep(&nap, NULL);
}
enum { LATE = 2 }; /* seconds the display may be behind the computer's clock */
#endif
static bool shows_now(np_app *a, const char *format) {
  for (int late = 0; late <= LATE; late++) {
    time_t now = time(NULL) - late;
    char text[32];
    strftime(text, sizeof text, format, localtime(&now));
    if (strstr(np_display_text(a), text))
      return true;
  }
  return false;
}
static void host_clock(const char *root, const char *state) {
  np_app *a = start(root, 2);
  press(a, 15);
  press(a, 41);
  check(shows_now(a, "%d-%m-%Y"), "a fresh board shows the host's date");
  press(a, 34);
  press(a, 15);
  press(a, 51);
  check(shows_now(a, " %H.%M.%S"), "and the host's time");
  time_t now = time(NULL);
  check(np_lp_board(a->sim)->rtc->reg[7] == (unsigned)localtime(&now)->tm_wday, "and weekday");
  char before[64];
  snprintf(before, sizeof before, "%s", np_display_text(a));
  host_passes(2); /* into the next minute */
  sim_advance(a->sim, 600);
  check(strcmp(before, np_display_text(a)) != 0, "the time display ticks");
  check(shows_now(a, " %H.%M.%S"), "with the host's time");
  press(a, 34);
  press(a, 15);
  press(a, 41);
  digits(a, "211017");
  press(a, 31);
  shows(a, "21-10-2017"); /* the calculator's own date entry */
  press(a, 34);
  check(np_state_save(a, state), "save state");
  check(np_state_restore(a, state), "restore state");
  sim_advance(a->sim, 2000);
  press(a, 15);
  press(a, 41);
  check(shows_now(a, "%d-%m-%Y"), "a restored state shows the host's date again");
  np_close(a);
  remove(state);
  a = start(root, 10); /* HP-34C */
  for (int i = 0; i < models[10].date_shifts; i++)
    press(a, models[10].shift);
  press(a, models[10].date_key);
  check(shows_now(a, "%d-%m-%Y"), "the Spice board shows the host's date");
  np_close(a);
  puts("PASS the board's clock is the host's local time on opening and restoring, and it ticks");
}

/* A lit digit is steady between its turns: no word shows it blank while the firmware switches it
   on. What the firmware does blank still goes blank: the whole display for a moment at a key
   pressed while the date shows, the digits a shorter number leaves, and everything in sleep. */
static bool blank_display(np_app *a) {
  const char *text = np_display_text(a);
  return !text[strspn(text, " ")];
}
static void steady_digits(const char *root) {
  np_app *a = start(root, 2);
  char zero[64], date[64];
  snprintf(zero, sizeof zero, "%s", np_display_text(a));
  press(a, 15);
  press(a, 41);
  snprintf(date, sizeof date, "%s", np_display_text(a));
  for (int word = 0; word < 6000; word++) {
    sim_advance(a->sim, 1);
    shows(a, date);
  }
  sim_key(a->sim, 34, true); /* CLx: the firmware darkens the display for 24 ms, about 80 words */
  int dark = 0;
  for (int word = 0; word < 600; word++) {
    sim_advance(a->sim, 1);
    dark += blank_display(a);
  }
  sim_key(a->sim, 34, false);
  sim_advance(a->sim, 1200);
  printf("  dark for %d words at the key\n", dark);
  check(dark >= 40 && dark <= 160, "the display blinks at a key");
  function(a, 2, 8);
  shows(a, "8.8.8.8.8.8.8.8.8.8.8.8."); /* LED test */
  press(a, 34);
  check(!strcmp(np_display_text(a), zero), "the unused digits are blank again");
  press(a, 14);
  press(a, 71); /* f divide: sleep */
  sim_advance(a->sim, 20000);
  check(lp_board_asleep(np_lp_board(a->sim)) && blank_display(a), "dark in sleep");
  np_close(a);
  puts("PASS HP-25 on Panamatik LP: steady digits, the blink at a key, blank digits and sleep");
}

/* The voltage and temperature displays show what the app gives the board, 3.00 V (to the
   nearest step the firmware shows, 3.01) and 20 degrees Celsius by default. */
static void sensor_display(np_app *a, int key, const char *expected) {
  press(a, 34);
  sim_advance(a->sim, 12000); /* the firmware measures every two seconds */
  press(a, 14);
  press(a, key);
  shows(a, expected);
}
static void host_sensors(const char *root) {
  np_app *a = start(root, 2);
  sensor_display(a, 51, " 3.01 ");
  sensor_display(a, 61, " 20");
  np_lp_set_host_sensors(4.12, 31.0);
  sensor_display(a, 51, " 4.12 ");
  sensor_display(a, 61, " 31");
  press(a, 32); /* CHS: Fahrenheit */
  shows(a, " 87");
  press(a, 32);
  np_lp_set_host_sensors(3.71, 38.4);
  sensor_display(a, 51, " 3.71 ");
  sensor_display(a, 61, " 38");
  np_lp_set_host_sensors(0.0 / 0.0, 0.0 / 0.0);
  sensor_display(a, 51, " 3.01 ");
  sensor_display(a, 61, " 20");
  np_close(a);
  puts("PASS the voltage and temperature displays show the host's values, 3.01 V and 20 C without");
}

/* Keep awake: the firmware's Sleep mode flag stays off and the board stays on past its minute;
   the divide-key sleep still works, and turning the setting off gives the flag back. */
static void keep_awake(const char *root) {
  static const unsigned faces[] = {2, 10};
  for (unsigned i = 0; i < 2; i++) {
    unsigned m = faces[i];
    np_lp_set_keep_awake(true);
    np_app *a = start(root, m);
    idle(a, 75); /* past the firmware's minute */
    check(!lp_board_asleep(np_lp_board(a->sim)), "the board stays awake");
    shows(a, "0.00");
    check(!(np_lp_board(a->sim)->pic.mem[LP_USER_FLAGS] & LP_SLEEP_MODE), "the firmware's Sleep mode flag is off");
    if (m == 2) {
      press(a, 14);
      press(a, 71); /* f divide: sleep now */
      sim_advance(a->sim, 20000);
      check(lp_board_asleep(np_lp_board(a->sim)), "the divide-key sleep still works");
      press(a, 71);
      sim_advance(a->sim, 3000);
      check(!lp_board_asleep(np_lp_board(a->sim)), "and the divide key wakes it");
    }
    np_lp_set_keep_awake(false);
    sim_advance(a->sim, 2000);
    check(np_lp_board(a->sim)->pic.mem[LP_USER_FLAGS] & LP_SLEEP_MODE, "turning it off gives the flag back");
    if (m == 2) {
      idle(a, 75);
      check(lp_board_asleep(np_lp_board(a->sim)), "and the board sleeps after its minute again");
    }
    np_close(a);
    printf("PASS HP-%s on Panamatik LP: keep awake holds the board on%s\n", models[m].id, m == 2 ? ", the divide-key sleep still works, and the setting off gives sleep back" : "");
  }
}

/* Book examples exercise the real model menu, loader and PIC keyboard on
   each supported face. The other destinations have no program memory. */
static bool active_tools(const char *root, const char *manifest, const char *pacs, const char *scope) {
  static const struct {
    const char *model, *logo, *file, *source, *example;
  } cases[] = {
    {"21", "HP-21E"}, {"22", "HP-22E"},
    {"25", "HP-25E", "hp25-applications/HP25-AP02", "programs-teenix",
     "model: 25\nkeys: f #32 6 CHS ENTER 1 ENTER 1 R/S => -3.00\nkeys: R/S => 2.00\n"},
    {"27", "HP-27E"},
    {"29c", "HP-29E", "hp19c29c-applications/29c/01 Quadratic Equation", "programs-teenix"},
    {"31e", "HP-31E"}, {"32e", "HP-32E"},
    {"33e", "HP-33E", "hp33e-statistics/04 Factorial", "programs-teenix",
     "model: 33e\nkeys: 5 GSB 0 1 => 120.0000\n"},
    {"34c", "HP-34E", "hp34c-statistics/04 Norm Distribution", "programs-teenix",
     "model: 34c\nkeys: f B 2\nkeys: 1.18 A => 1.99 -01\n"},
    {"37e", "HP-37E"},
    {"38e", "HP-38E", "hp38e-marketing/07 Operating Leverage", "programs-teenix",
     "model: 38e\nkeys: 35000 STO 1 8.25 STO 2 12.5 STO 3\n"
     "keys: 9000 R/S => 11.77\nkeys: 20000 R/S => 1.70\n"},
    {"67", "HP-67E", "ul6797/marketing/67/04 Price Elasticity of Demand", "programs-ul-6797"},
    {"35", "HP-35E"}, {"45", "HP-45E"},
    {"55", "HP-55E"},
    {"70", "HP-70E"}, {"80", "HP-80E"}
  };
  np_program_library *library = np_program_library_open(manifest);
  check(library, "open Program Library");
  bool all = true;
  bool sweep = !strcmp(scope, "all"), sample_only = !strcmp(scope, "sample");
  np_lp_set_keep_awake(true);
  for (unsigned host = 0; host < MODELS; host++) {
    if (!sweep && host != 4 && (sample_only || host != 10)) continue;
    unsigned first = host < WOODSTOCKS ? 0 : 5;
    unsigned end = host < WOODSTOCKS ? 17 : 11;
    for (unsigned type = first; type < end; type++) {
      if (sample_only && type != 2 && type != 8 && type != 14) continue;
      if (!sweep && host == 10 && type != 8 && type != 10) continue;
      np_app *a = start(root, host);
      if (running(a) != type)
        switch_to(a, cases[type].logo, type > running(a) ? 51 : 41);
      unsigned caps = np_capabilities(a);
      bool programmable = cases[type].file != NULL;
      bool ok = !strcmp(np_active_model(a), cases[type].model) &&
        !strcmp(np_firmware_listing_model(a), cases[type].model) &&
        !strcmp(a->kml->model, models[host].id) &&
        !!(caps & NP_CAP_PROGRAM_LIBRARY) == programmable &&
        !!(caps & NP_CAP_PROGRAM_MEMORY) == programmable &&
        !!sim_debug_user_step_limit(a->sim) == programmable &&
        !(caps & NP_CAP_CARD);
      printf("HP-%s -> HP-%s: ", models[host].id, cases[type].model);
      if (programmable && ok) {
        char file[256];
        snprintf(file, sizeof file, "%s.txt", cases[type].file);
        size_t index = 0;
        for (; index < np_program_library_count(library); index++)
          if (!strcmp(np_program_library_entry(library, index)->file, file)) break;
        np_prog_report report = {0};
        ok = np_program_library_offers_active(library, index, a) &&
             np_program_library_load(a, library, index, true, &report) == NP_PROG_OK;
        if (!ok)
          printf("%s ", *report.message ? report.message : "listing unavailable");
        else {
          np_progmem_program draft;
          np_progmem_report memory = {0};
          if (np_progmem_read(a, &draft, &memory) < 0 ||
              strcmp(draft.model, cases[type].model) || draft.count < report.steps_verified) {
            printf("readback: %s (%d steps) ", memory.message, draft.count);
            ok = false;
          }
          if (host == 4 && type == 2) {
            char *listing = np_progmem_export_text(a, 0, &draft);
            np_progmem_program imported;
            char error[256];
            ok &= listing && !strncmp(listing, "model: 25\n", 10) &&
                  np_progmem_import_listing("25", listing, &imported, error, sizeof error) &&
                  imported.count == draft.count;
            free(listing);
            char *rows = np_debug_report_text(a, true, NP_DB_ROWS, 0, -1, false);
            ok &= rows && strstr(rows, "35\t35\t");
            free(rows);
            printf("HP-25 text round trip and debugger rows %s\n", ok ? "PASS" : "FAIL");
          }
          char input[8192] = "";
          const char *script = cases[type].example;
          if (!script) {
            const char *relative = cases[type].file;
            if (type == 11) relative += strlen("ul6797/");
            snprintf(file, sizeof file, "%s/%s/%s.script", pacs, cases[type].source, relative);
            FILE *f = fopen(file, "r");
            check(f && fread(input, 1, sizeof input - 1, f), file);
            fclose(f);
            script = input;
          }
          np_script_report result;
          bool example_ok = np_script_run(a, script, &result) == NP_PROG_OK && result.checks > 0;
          ok &= example_ok;
          printf("%s (%d/%d)\n%s", report.message, result.passed, result.checks, result.log);
          if (!example_ok) printf("%s ", result.message);
          if (host == 4 && type == 2 && example_ok) {
            bool stored = np_script_run(a, "keys: 123 STO 7 => 123.00\n", &result) == NP_PROG_OK;
            char *registers = np_register_fields(a);
            bool stack_ok = stored && registers && strstr(registers, "R\tR7\t123.00") &&
                            !strstr(registers, "R\tR9\t");
            printf("HP-25 register R7 reads back 123.00 %s\n", stack_ok ? "PASS" : "FAIL");
            free(registers);
            ok &= stack_ok;
          }
        }
      } else if (!programmable) {
        press(a, 34);
        digits(a, "1"); press(a, 31); digits(a, "2"); press(a, 51);
        char *stack = np_user_registers(a);
        ok &= stack && strstr(stack, "3.") != NULL;
        free(stack);
        printf("%s; 1 ENTER 2 + = %s ",
               type == 14 ? "firmware has no HP-55E program RAM" : "no program library",
               np_display_text(a));
      }
      puts(ok ? "PASS" : "FAIL");
      all &= ok;
      np_close(a);
    }
  }
  np_lp_set_keep_awake(false);
  np_program_library_close(library);
  return all;
}

int main(int argc, char **argv) {
  setvbuf(stdout, NULL, _IONBF, 0);
  if (argc == 6 && !strcmp(argv[2], "--tools"))
    return active_tools(argv[1], argv[3], argv[4], argv[5]) ? 0 : 1;
  bool usage = argc >= 3;
  for (int i = 3; i < argc; i++) {
    if (!strcmp(argv[i], "--sample"))
      sample = true;
    else if (!strcmp(argv[i], "--remaining"))
      remaining = true;
    else if (!strcmp(argv[i], "--part") && i + 1 < argc &&
             sscanf(argv[i + 1], "%d/%d", &part, &parts) == 2 && parts > 0 && part >= 0 && part < parts)
      i++;
    else
      usage = false;
  }
  check(usage && !(sample && remaining), "faceplates root and scratch state path [--sample|--remaining] [--part K/N]");
  if (getenv("PANAMATIK_ANGLES_ONLY")) {
    angle_modes(argv[1]);
    return 0;
  }
  if (getenv("PANAMATIK_SHARED_ONLY")) {
    shared_data(argv[1]);
    return 0;
  }
  SECTION(every_model(argv[1], argv[2]));
  if (!remaining) {
    SECTION(alphabet(argv[1]));
    SECTION(checksum(argv[1]));
    SECTION(battleships(argv[1]));
    SECTION(model_menu(argv[1]));
    SECTION(shared_data(argv[1]));
    SECTION(julian_day(argv[1]));
    SECTION(angle_modes(argv[1]));
  }
  static const char *const entries[] = {"HP-31E LP", "HP-32E LP", "HP-33E LP", "HP-34E LP", "HP-37E LP", "HP-38E LP"};
  for (unsigned i = 0; i < 6; i++)
    if (selected(i == 0 || i == 5))
      SECTION(woodstock_to_spice(argv[1], 2, entries[i], 5 + i)); /* every Spice entry of the menu on the HP-25 */
  if (!sample) {
    SECTION(woodstock_to_spice(argv[1], 0, "HP-31E LP", 5));
    SECTION(woodstock_to_spice(argv[1], 5, "HP-38E LP", 10));
  }
  static const struct { unsigned from; const char *entry; unsigned type; } guises[] = {
    {2, "HP-67E LP", 11}, {3, "HP-45E LP", 13}, /* the 25C in the 45E and out */
    {0, "HP-35E LP", 12}, {1, "HP-45E LP", 13}, {4, "HP-55E LP", 14},
    {5, "HP-70E LP", 15}, {3, "HP-80E LP", 16},
  };
  for (size_t i = 0; i < sizeof guises / sizeof *guises; i++)
    if (selected(i < 2))
      SECTION(woodstock_inside(argv[1], guises[i].from, guises[i].entry, guises[i].type, argv[2]));
  if (!remaining) {
    SECTION(hp67_keys(argv[1]));
    SECTION(host_clock(argv[1], argv[2]));
    SECTION(host_sensors(argv[1]));
    SECTION(spice_sleep(argv[1]));
  }
  SECTION(spice_menu(argv[1]));
  SECTION(spice_library(argv[1]));
  if (!sample) SECTION(keep_awake(argv[1])); /* three full firmware timeouts */
  if (remaining) return 0;
  SECTION(state_identity(argv[1], argv[2]));
  char other[4096];
  snprintf(other, sizeof other, "%s.other", argv[2]);
  SECTION(walk_through(argv[1], argv[2], other));
  SECTION(woodstock_spice_back(argv[1], argv[2]));
  SECTION(guise(argv[1]));
  SECTION(landscape(argv[1]));
  SECTION(hp67e_guise(argv[1]));
  SECTION(guise_presses(argv[1]));
  SECTION(reset_starts_saved(argv[1]));
  SECTION(registers_refused(argv[1]));
  SECTION(stock_unchanged(argv[1]));
  SECTION(steady_digits(argv[1]));
  return 0;
}
