/* SPDX-License-Identifier: GPL-2.0-or-later */
/* Program listing loader.
   np-program-loader-test CALCULATORS FIXTURES [--calibrate]
   - every supported model loads and verifies a short generic program built
     from its own key table;
   - the handbook programs in FIXTURES (tests/fixtures/programs, typed in from
     the owner's handbooks, pages cited in each file) load, verify, and their
     .script examples give the published results;
   - a listing the calculator does not store as written is refused;
   - --calibrate measures the fastest pacing each model accepts. */
#include "program_loader.h"
#include "debug_record.h"
#include "hp65_card.h"
#include "keymap.h"
#include "program_model.h"
#include "program_translate.h"
#include "program_memory.h"
#include "../tools/exact_advance.h"   /* card reads (card:), as tools/stamp_card.c */
#include <dirent.h>
#include <unistd.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

static int failures;
#define CHECK(cond, ...) do { if (!(cond)) { fprintf(stderr, "FAIL: " __VA_ARGS__); fputc('\n', stderr); failures++; } } while (0)

static const char *models[] = {"55", "25", "25c", "29c", "19c", "33e", "33c", "34c", "38e", "38c",
                               "10c", "11c", "12c", "15c", "15c-192", "16c", "16c-extended", "95c", "67", "97"};

static const char *code_of(const np_keymap_layout *m, const char *legend, char out[8]) {
  for (unsigned i = 0; i < m->count; i++)
    if (!strcmp(m->keys[i].legend, legend)) {
      int c = m->keys[i].code;
      snprintf(out, 8, "%d", c);   /* the 97 prints its lower keypad negative (-21 ENTER) */
      return out;
    }
  return NULL;
}
/* "1 ENTER 2 +" from the model's own legends. */
static bool generic_listing(const char *model, char *text, size_t size) {
  const np_keymap_layout *m = np_keymap_find(model);
  if (!m) return false;
  char enter[8], plus[8];
  if (!code_of(m, "ENTER↑", enter) && !code_of(m, "ENTER", enter)) return false;
  if (!code_of(m, "+", plus)) return false;
  snprintf(text, size, "model: %s\n1  1  1\n2  ENTER  %s\n3  2  2\n4  +  %s\n", model, enter, plus);
  return true;
}
static int load_text(np_app *a, const char *text, const np_prog_options *o, np_prog_report *r) {
  static np_program p;
  char error[256];
  if (!np_program_parse(text, &p, error, sizeof error)) { fprintf(stderr, "parse: %s\n", error); return -1; }
  return np_program_load(a, &p, o, r);
}

static void generic(const char *dir) {
  for (unsigned i = 0; i < sizeof models / sizeof models[0]; i++) {
    np_app *a = open_model(dir, models[i]);
    CHECK(a, "%s: cannot open", models[i]);
    if (!a) continue;
    char text[512];
    CHECK(generic_listing(models[i], text, sizeof text), "%s: no generic listing", models[i]);
    static np_prog_report r;
    int status = load_text(a, text, NULL, &r);
    CHECK(status == NP_PROG_OK && r.steps_verified == 4, "%s generic: %s", models[i], r.message);
    if (status == NP_PROG_OK) {
      CHECK(sim_program_position_now(a->sim).number == 0,
            "%s: a verified load must leave the program at its start", models[i]);
      printf("generic %-13s %u keys, %llu cycles\n", models[i], r.keys, r.cycles);
    }
    np_close(a);
  }
}

static void translation_capacity(const char *dir) {
  static const struct {
    const char *source, *target, *recall;
    int last_fit, registers;
  } cases[] = {
    {"12c", "10c", "45 9", 9, 9},
    {"15c", "11c", "45 .9", 63, 19},
    {"15c", "34c", "45 .9", 70, 19},
    {"15c", "11c", "43 35", 203, -1},
  };
  for (size_t c = 0; c < sizeof cases / sizeof cases[0]; c++) {
    for (int extra = 0; extra <= 1; extra++) {
      static np_program program;
      static np_prog_report report;
      char text[128], error[256], diagnostic[48];
      const int steps = cases[c].last_fit + extra;
      snprintf(text, sizeof text, "# model: %s\n1 %s\n2 1\n", cases[c].source, cases[c].recall);
      if (!np_program_parse(text, &program, error, sizeof error)) {
        CHECK(false, "capacity sample: %s", error);
        continue;
      }
      for (int i = 2; i < steps; i++) {
        program.step[i] = program.step[1];
        program.step[i].number = i + 1;
      }
      program.count = steps;
      bool accepted = np_program_translate(&program, cases[c].target, &report);
      if (extra) {
        if (cases[c].registers < 0)
          snprintf(diagnostic, sizeof diagnostic, "target holds %d", cases[c].last_fit);
        else
          snprintf(diagnostic, sizeof diagnostic, "target has %d available", cases[c].registers);
        CHECK(!accepted && report.status == NP_PROG_TOO_LONG && strstr(report.message, diagnostic),
              "%s capacity at %d steps: %s", cases[c].target, steps, report.message);
      } else {
        CHECK(accepted, "%s capacity at %d steps: %s", cases[c].target, steps, report.message);
        np_app *app = accepted ? open_model(dir, cases[c].target) : NULL;
        if (!accepted) continue;
        CHECK(app, "capacity sample: cannot open %s", cases[c].target);
        if (!app) continue;
        CHECK(np_program_load(app, &program, NULL, &report) == NP_PROG_OK,
              "%s accepted capacity sample did not load: %s", cases[c].target, report.message);
        np_close(app);
      }
    }
  }
  /* A FIX instruction takes two bytes on the 15C, even though the
     display shows it as a single line. */
  for (int steps = 161; steps <= 162; steps++) {
    static np_program program;
    static np_prog_report report;
    char error[256];
    if (!np_program_parse("# model: 15c-192\n001 42 7 4\n", &program, error, sizeof error)) {
      CHECK(false, "15C byte-capacity sample: %s", error);
      return;
    }
    for (int i = 1; i < steps; i++) {
      program.step[i] = program.step[0];
      program.step[i].number = i + 1;
    }
    program.count = steps;
    bool accepted = np_program_translate(&program, "15c", &report);
    if (steps == 162) {
      CHECK(!accepted && report.status == NP_PROG_TOO_LONG && strstr(report.message, "needs 324 program bytes"),
            "15C oversized byte-capacity sample: %s", report.message);
    } else {
      CHECK(accepted, "15C in-range byte-capacity sample: %s", report.message);
      if (!accepted) continue;
      np_app *app = open_model(dir, "15c");
      CHECK(app, "capacity sample: cannot open 15c");
      if (!app) continue;
      CHECK(np_program_load(app, &program, NULL, &report) == NP_PROG_OK,
            "15C in-range byte-capacity sample did not load: %s", report.message);
      np_close(app);
    }
  }
  static np_program counter;
  static np_prog_report load;
  const char *wraps = "PROG 5\n001: 35\n002: 83\n003: 35 07\n004: 35 08\n005: 35 07\n";
  const char *const counter_targets[] = {"25", "11c"};
  for (size_t i = 0; i < sizeof counter_targets / sizeof counter_targets[0]; i++)
    CHECK(np_hp65_card_program(wraps, &counter) && !np_program_translate(&counter, counter_targets[i], &load) &&
          strstr(load.message, "wrap through the end of program memory"),
          "the HP-65 counter would run again after wrapping on %s: %s", counter_targets[i], load.message);
}

/* GTO with a step-number operand, written as the program display shows it
   (the 38E's GTO is g then the 7 key, displayed "25 7 nn"). */
static void gto_operands(const char *dir) {
  static const struct { const char *model, *gto, *one; } runs[] = {
    {"25", "13", "01"}, {"33e", "13", "01"}, {"38e", "25 7", "1"},
    {"10c", "22", "1"}, {"12c", "43 33", "1"}};
  for (unsigned i = 0; i < sizeof runs / sizeof runs[0]; i++) {
    np_app *a = open_model(dir, runs[i].model);
    if (!a) { CHECK(0, "%s: cannot open", runs[i].model); continue; }
    char text[256];
    snprintf(text, sizeof text, "model: %s\n1  1  %s\n2  GTO 01  %s 01\n", runs[i].model, runs[i].one, runs[i].gto);
    static np_prog_report r;
    int s = load_text(a, text, NULL, &r);
    CHECK(s == NP_PROG_OK && r.steps_verified == 2, "%s GTO 01: %s", runs[i].model, r.message);
    np_close(a);
  }
  printf("GTO operands: 25, 33E, 38E, 10C, 12C\n");
}

/* ".n" register operands: the 34C shows STO .0 as "23.0" (point lit on the
   code before it); it reads back as 23 .0. */
static void dotted_operands(const char *dir) {
  np_app *a = open_model(dir, "34c");
  if (!a) { CHECK(0, "34c: cannot open"); return; }
  static np_prog_report r;
  int s = load_text(a, "model: 34c\n1  STO .0  23 .0\n2  RCL .1  24 .1\n3  +  51\n", NULL, &r);
  CHECK(s == NP_PROG_OK && r.steps_verified == 3, "34c STO .0: %s", r.message);
  np_close(a);
  printf("dotted operands: 34C STO .0, RCL .1\n");
}

/* HP-41 scripts (the 41 pacs and Users' Library books): "xeq: NAME" runs a
   function by name, "alpha: TEXT" fills the ALPHA register. */
static void hp41_scripts(const char *dir) {
  np_app *a = open_model(dir, "41cx");
  if (!a) { CHECK(0, "41cx: cannot open"); return; }
  static np_script_report sr;
  int s = np_script_run(a, "model: 41cx\nkeys: 30\nxeq: SIN => 0.5000\nalpha: HELLO\nxeq: AVIEW => HELLO\n", &sr);
  CHECK(s == NP_PROG_OK && sr.passed == 2, "41cx scripts: %s\n%s", sr.message, sr.log);
  np_close(a);
  printf("HP-41 scripts: xeq: SIN, alpha: HELLO / AVIEW\n");
}

/* A translated listing stores what the printed one stores: SD12A keyed on the
   97 from its 97 listing and on the 67 from the translated 67 listing
   (tools/hp6797_keycodes.py) leaves the same 64 RAM registers. */
static void same_memory_6797(const char *dir, const char *fixtures) {
  uint64_t ram[2][64];
  const char *names[2] = {"67", "97"};
  char probe[4096];
  snprintf(probe, sizeof probe, "%s/hp97-sd12a.txt", fixtures);
  FILE *f = fopen(probe, "r");
  if (!f) return;   /* another fixture set (a Teenix book) */
  fclose(f);
  for (int m = 0; m < 2; m++) {
    np_app *a = open_model(dir, names[m]);
    if (!a) { CHECK(0, "%s: cannot open", names[m]); return; }
    char path[4096];
    snprintf(path, sizeof path, "%s/hp%s-sd12a.txt", fixtures, names[m]);
    static np_program prog; char error[256];
    static np_prog_report r;
    CHECK(np_program_parse_file(path, &prog, error, sizeof error), "%s: %s", path, error);
    CHECK(np_program_load(a, &prog, NULL, &r) == NP_PROG_OK, "%s: %s", path, r.message);
    for (unsigned i = 0; i < 64; i++) { ram[m][i] = 0; sim_read_ram(a->sim, i, &ram[m][i]); }
    np_close(a);
  }
  for (unsigned i = 0; i < 64; i++)
    CHECK(ram[0][i] == ram[1][i], "SD12A: RAM register %u differs, 67 %014llx, 97 %014llx", i,
          (unsigned long long)ram[0][i], (unsigned long long)ram[1][i]);
  printf("67/97 SD12A: the same program memory on both\n");
}

/* HP-97 lower-keypad codes are negative, and after f the 97 shows them with
   no space ("001  16-55"): they key in and read back as 16 -55. */
static void negative_codes(const char *dir) {
  np_app *a = open_model(dir, "97");
  if (!a) { CHECK(0, "97: cannot open"); return; }
  static np_prog_report r;
  int s = load_text(a, "model: 97\n001  1  01\n002  ENTER  -21\n003  f -55  16 -55\n004  f -11  16 -11\n", NULL, &r);
  CHECK(s == NP_PROG_OK && r.steps_verified == 4, "97 negative codes: %s", r.message);
  np_close(a);
  printf("negative codes: 97 -21, 16 -55, 16 -11\n");
}

/* HP-97 flag 4 is a stored instruction even though the ordinary flag
   keys accept only 0-3. The loader must store the exact flag-4 bytes. */
static void hp97_flag4_codes(const char *dir) {
  np_app *a = open_model(dir, "97");
  if (!a) { CHECK(0, "97: cannot open"); return; }
  static np_prog_report r;
  int s = load_text(a, "model: 97\n01  16 21 04\n02  16 22 4\n03  16 21 03\n04  16 22 03\n", NULL, &r);
  CHECK(s == NP_PROG_OK && r.steps_verified == 4, "97 flag 4 codes: %s", r.message);
  uint64_t ram = 0;
  CHECK(sim_read_ram(a->sim, 47, &ram) && (ram & UINT64_C(0xffffffff)) == UINT64_C(0x6d8d6e8e),
        "97 SF/CF 4 and 3 stored bytes: %08llx", (unsigned long long)(ram & UINT64_C(0xffffffff)));
  np_close(a);
}
static int load_translation(np_app *app, const char *model, const char *text, np_prog_report *report) {
  static np_program program;
  char error[256];
  if (!np_program_parse(text, &program, error, sizeof error)) {
    CHECK(false, "translation fixture: %s", error);
    return NP_PROG_BAD_CODE;
  }
  if (strcmp(program.model, model) && !np_program_translate(&program, model, report))
    return report->status;
  return np_program_load(app, &program, NULL, report);
}

static void translation_indirect(const char *dir) {
  /* The selector is 3+2. Both banks have a value at R5 and the
     second exchange brings back the original bank. */
  static const char arithmetic[] =
      "# model: 67\n1 44\n2 03\n3 41\n4 02\n5 61\n6 35 33\n7 07\n"
      "8 33 24\n9 31 42\n10 08\n11 33 24\n12 31 42\n13 34 05\n14 84\n";
  static const char keyboard[] =
      "# model: 67\n1 31 42\n2 35 33\n3 34 24\n4 84\n";
  const char *models[] = {"67", "29c", "34c", "11c", "15c", "10c", "12c"};
  for (unsigned i = 0; i < sizeof models / sizeof models[0]; i++) {
    np_app *app = open_model(dir, models[i]);
    CHECK(app, "%s: cannot open for indirect register test", models[i]);
    if (!app) continue;
    static np_prog_report report;
    int status = load_translation(app, models[i], arithmetic, &report);
    CHECK(status == NP_PROG_OK, "%s indexed bank load: %s", models[i], report.message);
    if (status == NP_PROG_OK) {
      static np_script_report result;
      const char *script = i >= 2 && i <= 5 ? "keys: R/S => 7.0000\n" : "keys: R/S => 7.00\n";
      CHECK(np_script_run(app, script, &result) == NP_PROG_OK,
            "%s indexed bank result: %s", models[i], result.log);
    }
    if (i) {
      status = load_translation(app, models[i], keyboard, &report);
      CHECK(status != NP_PROG_OK && strstr(report.message, "which register I selects"),
            "%s keyboard-dependent I should be refused: %s", models[i], report.message);
    }
    np_close(app);
  }
}

static void translation_followup(const char *dir) {
  static const struct {
    const char *model, *listing, *checks;
  } cases[] = {
    {"12c", "# model: 67\n1 35 61 00\n2 44\n3 00\n4 31 51\n5 35 51 00\n"
            "6 44\n7 07\n8 35 71 00\n9 33 00\n10 84\n11 34 00\n12 84\n",
     "keys: R/S => 7.00\nkeys: R/S => 7.00\n"},
    {"12c", "# model: 67\n# SET STATUS: flags 0-3 off, DEG, FIX 2.\n"
            "1 44\n2 07\n3 35 71 00\n4 33 00\n5 84\n6 34 00\n7 84\n",
     "keys: R/S => 7.00\nkeys: R/S => 0.00\n"},
    {"55", "# model: 67\n1 44\n2 07\n3 42\n4 31 71\n5 33 00\n6 84\n7 34 00\n8 84\n",
     "keys: R/S => -7.00\nkeys: R/S => -7.00\n"},
    {"10c", "# model: 67\n1 44\n2 01\n3 35 33\n4 31 33\n5 33 00\n6 84\n7 35 34\n8 84\n",
     "keys: R/S => 1.0000\nkeys: R/S => 0.0000\n"},
  };
  for (unsigned i = 0; i < sizeof cases / sizeof cases[0]; i++) {
    np_app *app = open_model(dir, cases[i].model);
    CHECK(app, "%s: cannot open for translation follow-up", cases[i].model);
    if (!app) continue;
    static np_prog_report report;
    if (i == 1) {
      char message[128];
      static np_script_report setup;
      CHECK(np_script_run(app, "keys: 1 STO 2 => 1.00\n", &setup) == NP_PROG_OK,
            "preload flag register: %s", setup.log);
      static np_progmem_program draft;
      CHECK(!np_progmem_import_listing(cases[i].model, cases[i].listing, &draft, message, sizeof message) &&
            strstr(message, "Program Memory imports steps only"),
            "editor must refuse a listing that needs load-time flag setup: %s", message);
    }
    int status = load_translation(app, cases[i].model, cases[i].listing, &report);
    CHECK(status == NP_PROG_OK, "%s translated listing: %s", cases[i].model, report.message);
    if (status == NP_PROG_OK) {
      static np_script_report result;
      CHECK(np_script_run(app, cases[i].checks, &result) == NP_PROG_OK,
            "%s translated listing result: %s", cases[i].model, result.log);
    }
    np_close(app);
  }

  /* Respect the data-card setup even when the stored program does not
     read all the registers that the user is instructed to fill. */
  static np_program program;
  static np_prog_report report;
  static const char data_card[] =
      "# model: 67\n# Data card (printed register list): R0 6, R1 7, R2 8, R3 9, R4 10\n"
      "1 34 00\n2 84\n";
  char error[256];
  CHECK(np_program_parse(data_card, &program, error, sizeof error) &&
        np_program_translate(&program, "65", &report) &&
        !strcmp(program.register_redirect[0], "5"),
        "HP-65 conversion must reserve the registers named by the data card");
}

/* "=> v" compares the display after the program stops: a value shown only
   during a PAUSE must not match. HP-25: 1, PAUSE, 2, then GTO 00 halts. */
static void strict_checks(const char *dir) {
  static const struct { const char *expect; int status; } runs[] = {
    {"1.00", NP_PROG_MISMATCH}, {"2.00", NP_PROG_OK}};
  for (unsigned i = 0; i < 2; i++) {
    np_app *a = open_model(dir, "25");
    if (!a) { CHECK(0, "25: cannot open"); return; }
    static np_prog_report r;
    int s = load_text(a, "model: 25\n01  1  01\n02  f PAUSE  14 74\n03  2  02\n", NULL, &r);
    CHECK(s == NP_PROG_OK, "pause program: %s", r.message);
    char script[128];
    snprintf(script, sizeof script, "model: 25\nkeys: R/S => %s\n", runs[i].expect);
    static np_script_report sr;
    s = np_script_run(a, script, &sr);
    CHECK(s == runs[i].status, "=> %s during/after PAUSE: %s", runs[i].expect, sr.log);
    np_close(a);
  }
  printf("strict checks: a PAUSE value does not match, the stopped display does\n");
}

/* "=> v" counts runs of spaces as one: the 33E shows SCI 2 of 12345 as
   "1.23   04", which a book prints "1.23 04". Digits still compare exactly. */
static void spacing_checks(const char *dir) {
  static const struct { const char *script; int status, passed; } runs[] = {
    {"model: 33e\nkeys: 12345 f GSB 2 => 1.23 04\nkeys: CHS => -1.23   04\n", NP_PROG_OK, 2},
    {"model: 33e\nkeys: 12345 f GSB 2 => 1.2304\n", NP_PROG_MISMATCH, 0}};
  for (unsigned i = 0; i < sizeof runs / sizeof runs[0]; i++) {
    np_app *a = open_model(dir, "33e");
    if (!a) { CHECK(0, "33e: cannot open"); return; }
    static np_script_report sr;
    int s = np_script_run(a, runs[i].script, &sr);
    CHECK(s == runs[i].status && sr.passed == runs[i].passed, "spacing check %u: %s %s", i, sr.message, sr.log);
    np_close(a);
  }
  printf("spacing checks: 33E SCI 2 \"1.23   04\" matches \"1.23 04\", not \"1.2304\"\n");
}

/* "stop:" holds R/S until a running program stops: a 29C loop of 1, PAUSE
   stops wherever the key lands (a short press during the PAUSE is missed),
   and the calculator then takes keys normally. */
static void stop_checks(const char *dir) {
  static const char *waits[] = {"0.3", "1.5", "2.3", "2.7", "3.3", "4.0"};
  for (unsigned i = 0; i < sizeof waits / sizeof waits[0]; i++) {
    np_app *a = open_model(dir, "29c");
    if (!a) { CHECK(0, "29c: cannot open"); return; }
    static np_prog_report r;
    int s = load_text(a, "model: 29c\n01  LBL 9  15 13 09\n02  1  01\n03  PSE  14 74\n04  GTO 9  13 09\n", NULL, &r);
    CHECK(s == NP_PROG_OK, "29c PAUSE loop: %s", r.message);
    char script[160];
    snprintf(script, sizeof script, "model: 29c\nkeys: GSB 9\nwait: %s\nstop:\nkeys: => 1.00\nkeys: 5 => 5.\n", waits[i]);
    static np_script_report sr;
    s = np_script_run(a, script, &sr);
    CHECK(s == NP_PROG_OK && sr.passed == 2, "stop after %s s: %s", waits[i], sr.log);
    np_close(a);
  }
  printf("stop checks: a 29C PAUSE loop stops after any wait from 0.3 to 4.0 s\n");
}

/* "print:" compares the printed lines in order; "switch:" sets the 19C's
   print mode (2 1 = TRACE). PICK symbols read as the book prints them. */
static void print_checks(const char *dir) {
  static const struct { const char *script; int status, passed; } runs[] = {
    {"model: 19c\nswitch: 2 1\nkeys: 2 ENTER 3 + 4 x<>y\n"
     "print: 2.00 ENT↑\nprint: 3.00 +\nprint:   5.00   ***\nprint: 4.00 X⇄Y\n", NP_PROG_OK, 4},
    {"model: 19c\nkeys: 2 ENTER 3 + #65\nprint: 6.00 ***\n", NP_PROG_MISMATCH, 0},
    {"model: 19c\nswitch: 3 0\n", NP_PROG_BAD_CODE, 0}};
  for (unsigned i = 0; i < sizeof runs / sizeof runs[0]; i++) {
    np_app *a = open_model(dir, "19c");
    if (!a) { CHECK(0, "19c: cannot open"); return; }
    static np_script_report sr;
    int s = np_script_run(a, runs[i].script, &sr);
    CHECK(s == runs[i].status && sr.passed == runs[i].passed, "print check %u: %s %s", i, sr.message, sr.log);
    np_close(a);
  }
  printf("print checks: 19C TRACE printout, a wrong printed value fails, unknown switch refused\n");
}

static bool read_file(const char *path, char *buf, size_t size) {
  FILE *f = fopen(path, "rb");
  if (!f) return false;
  size_t n = fread(buf, 1, size - 1, f);
  fclose(f);
  buf[n] = 0;
  return true;
}
/* "card: FILE" (an HP-67/97 card read while a program runs, as a MERGE or a
   card change): FILE, a listing, is keyed into a second calculator of the same
   model, whose ROM writes it on a blank card (one side per 112 steps, as
   tools/stamp_card.c writes cards); the card is then read by calculator a. */
static bool card_wait(np_app *a, unsigned before) {
  for (unsigned i = 0; i < 400 && a->card_busy; ++i) np_exact_advance(a, 10000);
  return !a->card_busy && a->card_completed == before + 1;
}
static bool read_card(const char *dir, np_app *a, const np_program *p, char *why, size_t size) {
  np_app *b = open_model(dir, a->kml->model);
  if (!b) { snprintf(why, size, "cannot open a second %s", a->kml->model); return false; }
  static np_prog_report r;
  bool ok = np_program_load(b, p, NULL, &r) == NP_PROG_OK;
  if (!ok) snprintf(why, size, "keying the card's listing: %s", r.message);
  int prgm = !strcmp(a->kml->model, "97") ? 2 : 1;      /* the W/PRGM switch */
  unsigned sides = p->count > 112 ? 2 : 1;
  char path[2][64] = {"", ""};
  if (ok) { sim_set_switch(b->sim, (uint8_t)prgm, 0); np_exact_advance(b, 100000); }
  for (unsigned side = 0; ok && side < sides; side++) {
    snprintf(path[side], sizeof path[side], "/tmp/np-card-XXXXXX");
    int fd = mkstemp(path[side]);
    if (fd < 0) { ok = false; snprintf(why, size, "no temporary file"); break; }
    close(fd);
    unsigned before = b->card_completed;
    ok = np_card_insert(b, NULL, true, false) && card_wait(b, before) && np_card_save(b, path[side]);
    if (!ok) snprintf(why, size, "the ROM did not write side %u", side + 1);
  }
  np_close(b);
  for (unsigned side = 0; ok && side < sides; side++) {
    unsigned before = a->card_completed;
    ok = np_card_insert(a, path[side], false, true) && card_wait(a, before);
    if (!ok) snprintf(why, size, "the calculator did not read side %u", side + 1);
  }
  for (unsigned side = 0; side < sides; side++) if (path[side][0]) unlink(path[side]);
  return ok;
}

/* A script with no listing beside it (an HP-41 application pac's example):
   it runs on a freshly opened calculator after its "module: FILE"
   lines plug those bundled modules (calculators/modules/FILE, in port order).
   "raw: FILE" lines (HP-41 Users' Library books) import that RAW program, relative
   to the script, after the modules are plugged and before the script runs.
   The module and raw lines are the harness's: they are removed before the script runs. */
static bool hp41_text_listing(const char *path) {
  FILE *file = fopen(path, "r");
  if (!file) return false;
  char header[32];
  bool hp41 = fgets(header, sizeof header, file) && !strncmp(header, "; model: 41", 11);
  fclose(file);
  return hp41;
}
static int script_only(const char *dir, const char *fixtures_dir) {
  DIR *d = opendir(fixtures_dir);
  if (!d) return 0;
  struct dirent *e;
  int scripts = 0;
  while ((e = readdir(d))) {
    size_t n = strlen(e->d_name);
    if (n < 8 || strcmp(e->d_name + n - 7, ".script")) continue;
    char listing[4096], path[4096];
    snprintf(listing, sizeof listing, "%s/%.*s.txt", fixtures_dir, (int)(n - 7), e->d_name);
    FILE *f = fopen(listing, "r");
    if (f) { fclose(f); if (!hp41_text_listing(listing)) continue; }
    snprintf(path, sizeof path, "%s/%s", fixtures_dir, e->d_name);
    static char text[65536], body[65536];
    if (!read_file(path, text, sizeof text)) { CHECK(0, "%s: cannot read", e->d_name); continue; }
    char model[32] = "";
    size_t used = 0;
    body[0] = 0;
    char modules[8][256]; int count = 0;
    char raws[8][256]; size_t raw_at[8]; int raw_count = 0;
    for (char *line = text; line && *line;) {
      char *next = strchr(line, '\n');
      if (next) *next++ = 0;
      if (!strncmp(line, "model:", 6)) sscanf(line + 6, " %31s", model);
      if (!strncmp(line, "module:", 7)) {
        if (count < 8) sscanf(line + 7, " %255s", modules[count++]);
      } else if (!strncmp(line, "raw:", 4)) {
        char *v = line + 4;
        while (*v == ' ') v++;
        size_t vl = strlen(v);
        while (vl && (v[vl - 1] == ' ' || v[vl - 1] == '\r')) v[--vl] = 0;
        if (raw_count >= 8) CHECK(0, "%s: more than 8 raw: lines", e->d_name);
        if (raw_count < 8) { raw_at[raw_count] = used; snprintf(raws[raw_count++], sizeof raws[0], "%s", v); }
      } else {
        int w = snprintf(body + used, sizeof body - used, "%s\n", line);
        if (w > 0 && used + (size_t)w < sizeof body) used += (size_t)w;
      }
      line = next;
    }
    np_app *a = *model ? open_model(dir, model) : NULL;
    CHECK(a, "%s: cannot open model \"%s\"", e->d_name, model);
    if (!a) continue;
    bool plugged = true;
    for (int i = 0; i < count; i++) {
      char mod[4096]; snprintf(mod, sizeof mod, "%s/modules/%s", dir, modules[i]);
      bool ok = np_module_load(a, mod);
      CHECK(ok, "%s: cannot plug %s", e->d_name, mod);
      plugged = plugged && ok;
    }
    sim_advance(a->sim, 300000);
    /* A raw: line imports its program at that point of the script: lines before it (a SIZE the
       program needs, say) run first. raw: lines at the top import before anything runs. */
    static np_script_report sr;
    int st = NP_PROG_OK, total_checks = 0;
    size_t from = 0;
    char hdr[64]; snprintf(hdr, sizeof hdr, "model: %s\n", model);
    for (int i = 0; plugged && i <= raw_count; i++) {
      size_t to = i < raw_count ? raw_at[i] : used;
      if (to > from) {
        /* a segment of only header lines (model:, source:) has nothing to run */
        bool commands = false;
        for (size_t k = from; k < to && !commands;) {
          size_t e2 = k; while (e2 < to && body[e2] != '\n') e2++;
          const char *ln = body + k; size_t ll = e2 - k;
          while (ll && (*ln == ' ' || *ln == '\t')) { ln++; ll--; }
          if (ll && *ln != '#' && strncmp(ln, "model:", 6) && strncmp(ln, "source:", 7)) commands = true;
          k = e2 + 1;
        }
        if (commands) {
          static char seg[65536];
          snprintf(seg, sizeof seg, "%s%.*s", from ? hdr : "", (int)(to - from), body + from);
          st = np_script_run(a, seg, &sr);
          fputs(sr.log, stdout);
          total_checks += sr.checks;
          if (st != NP_PROG_OK) break;
        }
        from = to;
      }
      if (i < raw_count) {
        char rp[4096]; snprintf(rp, sizeof rp, "%s/%s", fixtures_dir, raws[i]);
        bool ok = np_hp41_import_raw(a, rp);
        CHECK(ok, "%s: cannot import %s", e->d_name, rp);
        plugged = plugged && ok;
        sim_advance(a->sim, 300000);
      }
    }
    if (plugged) {
      printf("%-22s %s\n", e->d_name, sr.message);
      CHECK(st == NP_PROG_OK && total_checks > 0, "%s script: %s", e->d_name, sr.message);
    }
    scripts++;
    np_close(a);
  }
  closedir(d);
  return scripts;
}

static int fixtures(const char *dir, const char *fixtures_dir, bool repeat_readback) {
  DIR *d = opendir(fixtures_dir);
  CHECK(d, "cannot open %s", fixtures_dir);
  if (!d) return 0;
  struct dirent *e;
  int programs = 0;
  while ((e = readdir(d))) {
    size_t n = strlen(e->d_name);
    if (n < 5 || strcmp(e->d_name + n - 4, ".txt")) continue;
    char path[4096], script[4096];
    snprintf(path, sizeof path, "%s/%s", fixtures_dir, e->d_name);
    if (hp41_text_listing(path)) continue;
    static np_program p;
    char error[256];
    CHECK(np_program_parse_file(path, &p, error, sizeof error), "%s: %s", e->d_name, error);
    np_app *a = open_model(dir, p.model);
    CHECK(a, "%s: cannot open model %s", e->d_name, p.model);
    if (!a) continue;
    static np_prog_report r;
    int status = np_program_load(a, &p, NULL, &r);
    CHECK(status == NP_PROG_OK && r.steps_verified == p.count, "%s: %s", e->d_name, r.message);
    printf("%-22s %s (%d steps, %u keys, %llu cycles)\n", e->d_name, r.message, p.count, r.keys, r.cycles);
    programs++;
    /* The standalone 95C API reads slot A. Compare that block when present
       at the start; the loader already verifies every slot. */
    int read_steps = p.count;
    if (!strcmp(p.model, "95c")) {
      read_steps = 0;
      const char *line = r.readback;
      while (line && line[0] == 'A') {
        read_steps++;
        const char *newline = strchr(line, '\n');
        line = newline ? newline + 1 : NULL;
      }
    }
    if (repeat_readback && status == NP_PROG_OK && read_steps) {
      static char again[sizeof r.readback];
      int read = np_program_readback(a, read_steps, again, sizeof again);
      size_t size = strlen(again);
      CHECK(read == read_steps && size && !strncmp(again, r.readback, size) &&
            (read_steps < p.count || !r.readback[size]),
            "%s: np_program_readback read %d steps, differing from the load's readback", e->d_name, read);
    }
    snprintf(script, sizeof script, "%s/%.*s.script", fixtures_dir, (int)(n - 4), e->d_name);
    static char text[65536];
    if (status == NP_PROG_OK && read_file(script, text, sizeof text)) {
      /* "load: FILE" (a later card of a multi-card program, Users' Library
         books): the script runs up to it, then FILE (a listing in the same
         folder) is keyed in after CLEAR PRGM, registers kept as when a card
         is read, and the script goes on. The model line is repeated for
         each part. */
      int checks = 0, total_ok = 1;
      struct { char name[64]; char path[64]; } cards[8];
      int ncards = 0;
      char *part = text, model_line[64] = "";
      sscanf(text, "%63[^\n]", model_line);
      while (part) {
        char *load = strstr(part, "\nload:"), *card = strstr(part, "\ncard:"), *data = strstr(part, "\ndata:");
        bool is_card = card && (!load || card < load) && (!data || card < data);
        bool is_data = data && (!load || data < load) && (!card || data < card);
        if (is_card) load = card;
        if (is_data) load = data;
        if (load) *load = 0;
        static char chunk[65536];
        snprintf(chunk, sizeof chunk, "%s%s%s\n", part == text ? "" : model_line, part == text ? "" : "\n", part);
        static np_script_report sr;
        int s = np_script_run(a, chunk, &sr);
        fputs(sr.log, stdout);
        checks += sr.checks;
        if (s != NP_PROG_OK) { total_ok = 0; CHECK(0, "%s script: %s", e->d_name, sr.message); break; }
        if (!load) break;
        char name[512] = "";
        sscanf(load + 6, " %511[^\n]", name);
        if (is_data) {
          /* "data: write NAME" inserts a blank card while the program waits for
             one (Crd): the calculator's ROM writes its data card, kept as NAME;
             "data: read NAME" inserts that card again (Users' Library programs
             that write and read their own data cards). */
          char verb[16] = "", label[64] = "";
          sscanf(name, "%15s %63s", verb, label);
          bool ok = false;
          if (!strcmp(verb, "write") && ncards < 8) {
            snprintf(cards[ncards].path, sizeof cards[ncards].path, "/tmp/np-data-XXXXXX");
            int fd = mkstemp(cards[ncards].path);
            if (fd >= 0) {
              close(fd);
              unsigned before = a->card_completed;
              ok = np_card_insert(a, NULL, true, false) && card_wait(a, before) && np_card_save(a, cards[ncards].path);
              snprintf(cards[ncards].name, sizeof cards[ncards].name, "%s", label);
              ncards++;
            }
          } else if (!strcmp(verb, "read")) {
            for (int c = 0; c < ncards && !ok; c++)
              if (!strcmp(cards[c].name, label)) {
                unsigned before = a->card_completed;
                ok = np_card_insert(a, cards[c].path, false, true) && card_wait(a, before);
              }
          }
          CHECK(ok, "%s: data: %s failed", e->d_name, name);
          if (!ok) { total_ok = 0; break; }
          printf("%-22s data: %s\n", e->d_name, name);
          part = strchr(load + 1, '\n');
          if (part) part++;
          continue;
        }
        for (size_t k = strlen(name); k && (name[k - 1] == ' ' || name[k - 1] == '\r'); k--) name[k - 1] = 0;
        char next_path[4096];
        snprintf(next_path, sizeof next_path, "%s/%s", fixtures_dir, name);
        static np_program next;
        CHECK(np_program_parse_file(next_path, &next, error, sizeof error), "%s: load: %s", e->d_name, error);
        static np_prog_report nr;
        if (is_card) {
          char why[256] = "";
          bool read = read_card(dir, a, &next, why, sizeof why);
          CHECK(read, "%s: card: %s: %s", e->d_name, name, why);
          if (!read) { total_ok = 0; break; }
          printf("%-22s card: %s: written by a second %s and read\n", e->d_name, name, a->kml->model);
        } else {
          int ls = np_program_load(a, &next, NULL, &nr);
          CHECK(ls == NP_PROG_OK, "%s: load: %s: %s", e->d_name, name, nr.message);
          if (ls != NP_PROG_OK) { total_ok = 0; break; }
          printf("%-22s load: %s: %s\n", e->d_name, name, nr.message);
        }
        part = strchr(load + 1, '\n');
        if (part) part++;
      }
      for (int i = 0; i < ncards; ++i) remove(cards[i].path);
      CHECK(!total_ok || checks > 0, "%s script: no checks", e->d_name);
    }
    np_close(a);
  }
  closedir(d);
  return programs + script_only(dir, fixtures_dir);
}

/* HP-15C USER-mode steps ("44,15,u" = uSTO E): keyed with USER on, read
   back with the raised u on exactly those steps (step 3, the same keys without
   USER, reads back without it), and only where the 15C takes them. Planted violations:
   the same step on the 11C is refused, and a 15C-192 listing is not offered to
   the 15C. */
static void user_steps(const char *dir) {
  static np_prog_report r;
  np_app *a = open_model(dir, "15c");
  CHECK(a, "15c: cannot open");
  if (!a) return;
  int s = load_text(a, "model: 15c\n001  42,21,11\n002  44,15,u\n003  44,15\n004  45,15,u\n005  43,32\n", NULL, &r);
  CHECK(s == NP_PROG_OK && r.steps_verified == 5, "15c USER-mode steps: %s", r.message);
  CHECK(strstr(r.readback, "02  44 15 u\n") && strstr(r.readback, "03  44 15\n") && strstr(r.readback, "04  45 15 u\n"),
        "15c USER-mode readback: %s", r.readback);
  np_close(a);
  a = open_model(dir, "11c");
  CHECK(a, "11c: cannot open");
  if (a) {
    s = load_text(a, "model: 11c\n001  42,21,11\n002  44,15,u\n003  43,32\n", NULL, &r);
    CHECK(s == NP_PROG_BAD_CODE, "11c took a USER-mode step: %s", r.message);
    np_close(a);
  }
  CHECK(!np_program_model_accepts("15c", "15c-192") && np_program_model_accepts("15c-192", "15c") &&
        np_program_model_accepts("15c-192", "15c-192"), "15C-192 listings are offered only to the 15C-192");
  printf("USER-mode steps: 15C keys and reads back \"44 15 u\"; the 11C refuses it; 15C-192 listings stay on the 15C-192\n");
}

static void refusals(const char *dir) {
  static np_prog_report r;
  np_app *a = open_model(dir, "25");
  if (!a) { CHECK(0, "25: cannot open"); return; }
  /* GTO 99 is ignored by the HP-25 (first digit above 4): the step the
     calculator stores differs from the listing. */
  int s = load_text(a, "model: 25\n01  1  01\n02  GTO 99  13 99\n03  +  51\n", NULL, &r);
  CHECK(s == NP_PROG_MISMATCH && r.first_bad_step == 1, "GTO 99 accepted: %s", r.message);
  /* A step number out of sequence is refused before any key is pressed. */
  unsigned long long before = sim_get_cycle_count(a->sim);
  s = load_text(a, "model: 25\n01  1  01\n03  2  02\n", NULL, &r);
  CHECK(s == NP_PROG_BAD_CODE && sim_get_cycle_count(a->sim) == before, "step numbering: %s", r.message);
  /* Codes that are not keys on the model are refused up front. */
  s = load_text(a, "model: 25\n01  ?  99\n", NULL, &r);
  CHECK(s == NP_PROG_BAD_CODE, "unknown key: %s", r.message);
  /* Wrong model and too long. */
  s = load_text(a, "model: 15c\n001  1  1\n", NULL, &r);
  CHECK(s == NP_PROG_MODEL_MISMATCH, "model check: %s", r.message);
  char text[8192] = "model: 25\n";
  for (int i = 1; i <= 50; i++) { size_t n = strlen(text); snprintf(text + n, sizeof text - n, "%02d  1  01\n", i); }
  s = load_text(a, text, NULL, &r);
  CHECK(s == NP_PROG_TOO_LONG, "50 steps on the HP-25: %s", r.message);
  /* Paused calculators are not touched. */
  sim_stop(a->sim);
  s = load_text(a, "model: 25\n01  1  01\n", NULL, &r);
  CHECK(s == NP_PROG_NOT_RUNNING, "paused: %s", r.message);
  sim_start(a->sim);
  np_close(a);
  printf("refusals: GTO 99 mismatch, numbering, unknown key, model, length, paused\n");
}

/* ---- Full-memory programs ------------------------------------------------
   The worst case for pacing is a full program memory of multi-key steps:
   storing a step gets slower as memory fills (the 34C, Voyagers and 38E
   move registers to make room), and a key pressed too soon is lost.
   Candidate steps, as the program display shows them; a model keeps those
   it accepts (loaded at generous pacing), and the program repeats them up
   to the longest length that loads. */
static const np_prog_options generous = {true, 512, 20000};

static bool load_ok(const char *dir, const char *model, const char *text,
                    const np_prog_options *o, np_prog_report *r) {
  np_app *a = open_model(dir, model);
  if (!a) return false;
  bool ok = load_text(a, text, o, r) == NP_PROG_OK;
  np_close(a);
  return ok;
}

/* The listing of `steps` steps cycling through `pattern` (count entries). */
static void cycle_listing(const char *model, char pattern[][32], int count, int steps,
                          char *text, size_t size) {
  int n = snprintf(text, size, "model: %s\n", model);
  for (int s = 0; s < steps && (size_t)n < size; s++)
    n += snprintf(text + n, size - (size_t)n, "%d  x  %s\n", s + 1, pattern[s % count]);
}

/* A Clear-first load must work on the same calculator, even after all
   200 steps have been occupied, and leave no steps from the old listing. */
static void reload_95c(const char *dir) {
  np_app *a = open_model(dir, "95c");
  CHECK(a, "95c reload: cannot open");
  if (!a) return;

  char pattern[][32] = {"7"};
  char listing[4096], readback[200 * 24 + 1];
  static np_prog_report r;
  CHECK(np_hp95c_read_program(a, 'D', readback, sizeof readback) == 0 && !readback[0],
        "95c fresh D should be empty: %s", readback);
  cycle_listing("95c", pattern, 1, 200, listing, sizeof listing);
  int status = load_text(a, listing, NULL, &r);
  CHECK(status == NP_PROG_OK && r.steps_verified == 200, "95c fill before reload: %s", r.message);
  if (status == NP_PROG_OK) {
    int count = np_hp95c_read_program(a, 'A', readback, sizeof readback);
    CHECK(count == 200 && !strcmp(readback, r.readback),
          "95c viewer should read all 200 steps, got %d", count);
    CHECK(np_hp95c_read_program(a, 'C', readback, sizeof readback) == 0 && !readback[0],
          "95c C should be empty after full A: %s", readback);
    status = load_text(a, "model: 95c\nA-001  1  1\nB-001  2  2\nC-001  3  3\nD-001  4  4\n", NULL, &r);
    CHECK(status == NP_PROG_OK && r.steps_verified == 4, "95c reload: %s", r.message);
    if (status == NP_PROG_OK) {
      CHECK(!strcmp(r.readback, "A-001  1\nB-001  2\nC-001  3\nD-001  4\n"), "95c reload readback: %s", r.readback);
      static const char *const want[] = {"A-001  1\n", "B-001  2\n", "C-001  3\n", "D-001  4\n"};
      CHECK(sim_set_switch(a->sim, 2, 0), "95c viewer: cannot switch to PRGM");
      sim_advance(a->sim, 20000);
      /* A released numeric key would insert a step in the selected slot. */
      np_key(a, 61, true);
      const int pressed = a->pressed;
      const unsigned held = a->held_input_count;
      sim_stop(a->sim);
      uint64_t cycles = sim_get_cycle_count(a->sim);
      char display[40];
      snprintf(display, sizeof display, "%s", np_display_text(a));
      for (int i = 0; i < 4; i++) {
        int count = np_hp95c_read_program(a, (char)('A' + i), readback, sizeof readback);
        CHECK(count == 1 && !strcmp(readback, want[i]),
              "95c viewer should stop at the wrap for slot %c; got %d (%s)", 'A' + i, count, readback);
      }
      uint8_t mode = 255;
      CHECK(sim_get_switch(a->sim, 2, &mode) && mode == 0 &&
            !sim_running(a->sim) && sim_get_cycle_count(a->sim) == cycles &&
            !strcmp(np_display_text(a), display) && held && a->held_input_count == held &&
            pressed == a->pressed, "95c viewer changed the paused calculator or released a held key");
      sim_start(a->sim);
      np_key(a, 61, false);
      CHECK(sim_set_switch(a->sim, 2, 1), "95c viewer: cannot switch back to RUN");
      status = load_text(a, "model: 95c\nA-001  1  1\nB-001  2  2\nA-002  3  3\n", NULL, &r);
      CHECK(status == NP_PROG_BAD_CODE && r.first_bad_step == 2 && r.keys == 0,
            "95c reload: repeated slot was not refused before keying: %s", r.message);
      int count = np_program_readback(a, 2, readback, sizeof readback);
      CHECK(count == 1 && !strcmp(readback, "A-001  1\n"),
            "95c reload: expected only the new step, read %d steps (%s)", count, readback);
    }
  }
  np_close(a);
}

/* Fills `pattern` with the steps the model accepts; returns their number. */
static int full_pattern(const char *dir, const char *model, char pattern[][32]) {
  const np_keymap_layout *m = np_keymap_find(model);
  char sto[8], rcl[8], plus[8], gto[8];
  if (!m || !code_of(m, "STO", sto) || !code_of(m, "RCL", rcl) || !code_of(m, "+", plus)) return 0;
  bool one_key = !strcmp(model, "55");     /* HP-55: one key per step */
  char cand[8][32];
  int c = 0;
  if (one_key) {
    snprintf(cand[c++], 32, "%s", sto); snprintf(cand[c++], 32, "1");
    snprintf(cand[c++], 32, "%s", rcl); snprintf(cand[c++], 32, "2");
    snprintf(cand[c++], 32, "%s", plus);
  } else {
    snprintf(cand[c++], 32, "%s 1", sto);
    snprintf(cand[c++], 32, "%s %s 3", sto, plus);   /* STO + 3: prefix, operator, operand */
    snprintf(cand[c++], 32, "%s 2", rcl);
    snprintf(cand[c++], 32, "%s", plus);
    /* GTO with its operand: a step number where GTO takes one, else a label. */
    static const struct { const char *model, *gto; } steps_gto[] = {
      {"25 25c 33e 33c 10c", NULL}, {"12c", "43 33"}, {"38e 38c", "25 7"}};
    const char *g = NULL;
    bool by_step = false;
    for (unsigned i = 0; i < 3; i++)
      if (strstr(steps_gto[i].model, model)) { by_step = true; g = steps_gto[i].gto; }
    if (!g && code_of(m, "GTO", gto)) g = gto;
    if (g) snprintf(cand[c++], 32, "%s %s", g, by_step ? "01" : "1");
  }
  int kept = 0;
  for (int i = 0; i < c; i++) {
    char text[256];
    static np_prog_report r;
    snprintf(text, sizeof text, "model: %s\n1  x  %s\n", model, cand[i]);
    if (load_ok(dir, model, text, &generous, &r)) snprintf(pattern[kept++], 32, "%s", cand[i]);
  }
  return kept;
}

/* Longest program of the pattern that loads at generous pacing. A listing
   over a fixed program memory is refused before any key is pressed (cheap
   to search); a shared memory runs out while keying in, and the first step
   that does not load gives the length. */
static int full_length(const char *dir, const char *model, char pattern[][32], int count) {
  static char text[NP_PROG_MAX_STEPS * 40];
  static np_prog_report r;
  int lo = 1, hi = NP_PROG_MAX_STEPS;
  np_app *a = open_model(dir, model);
  if (!a) return 0;
  sim_stop(a->sim);       /* the length is checked first; nothing is keyed */
  while (lo < hi) {
    int mid = (lo + hi + 1) / 2;
    cycle_listing(model, pattern, count, mid, text, sizeof text);
    if (load_text(a, text, &generous, &r) == NP_PROG_TOO_LONG) hi = mid - 1; else lo = mid;
  }
  np_close(a);
  cycle_listing(model, pattern, count, lo, text, sizeof text);
  if (load_ok(dir, model, text, &generous, &r)) return lo;
  int fits = r.first_bad_step;               /* memory ran out there */
  cycle_listing(model, pattern, count, fits, text, sizeof text);
  return fits > 0 && load_ok(dir, model, text, &generous, &r) ? fits : 0;
}

/* Every model loads its full-memory program with the shipped pacing. */
static void full_memory(const char *dir) {
  for (unsigned i = 0; i < sizeof models / sizeof models[0]; i++) {
    char pattern[8][32];
    int count = full_pattern(dir, models[i], pattern);
    CHECK(count >= 3, "%s: only %d full-memory step kinds", models[i], count);
    if (count < 3) continue;
    int steps = full_length(dir, models[i], pattern, count);
    static char text[NP_PROG_MAX_STEPS * 40];
    cycle_listing(models[i], pattern, count, steps, text, sizeof text);
    static np_prog_report r;
    bool ok = load_ok(dir, models[i], text, NULL, &r);
    CHECK(ok && r.steps_verified == steps, "%s full memory (%d steps) at the shipped pacing: %s", models[i], steps, r.message);
    printf("full memory %-13s %3d steps (%d kinds), %u keys, %llu cycles%s\n", models[i], steps, count, r.keys, r.cycles, ok ? "" : " FAILED");
  }
}

/* Smallest hold, then smallest gap (cycles after each key), that still load
   and verify the model's full-memory program. */
static void calibrate(const char *dir) {
  for (unsigned i = 0; i < sizeof models / sizeof models[0]; i++) {
    char pattern[8][32];
    int count = full_pattern(dir, models[i], pattern);
    if (count < 3) { printf("calibrate %-13s no full-memory program\n", models[i]); continue; }
    int steps = full_length(dir, models[i], pattern, count);
    static char text[NP_PROG_MAX_STEPS * 40];
    cycle_listing(models[i], pattern, count, steps, text, sizeof text);
    unsigned hold = 0, gap = 0;
    static np_prog_report r;
    for (unsigned h = 8; h <= 8192 && !hold; h *= 2) {
      np_prog_options o = {true, h, generous.gap};
      if (load_ok(dir, models[i], text, &o, &r)) hold = h;
    }
    unsigned lo = 1, hi = generous.gap;
    while (hold && lo < hi) {
      unsigned mid = (lo + hi) / 2;
      np_prog_options o = {true, hold, mid};
      if (load_ok(dir, models[i], text, &o, &r)) hi = mid; else lo = mid + 1;
    }
    gap = hold ? lo : 0;
    printf("calibrate %-13s %3d steps: hold %u gap %u cycles\n", models[i], steps, hold, gap);
  }
}

/* Loading speed at full length: 49 steps on the HP-25, 200 on the 15C. */
#include <time.h>
static void speed(const char *dir) {
  static const struct { const char *model; int steps; const char *one; } runs[] = {
    {"25", 49, "01"}, {"15c", 200, "1"}};
  for (unsigned i = 0; i < 2; i++) {
    static char text[16384];
    int n = snprintf(text, sizeof text, "model: %s\n", runs[i].model);
    for (int s = 1; s <= runs[i].steps; s++)
      n += snprintf(text + n, sizeof text - (size_t)n, "%d  1  %s\n", s, runs[i].one);
    np_app *a = open_model(dir, runs[i].model);
    if (!a) { CHECK(0, "%s: cannot open", runs[i].model); continue; }
    static np_prog_report r;
    struct timespec t0, t1;
    clock_gettime(CLOCK_MONOTONIC, &t0);
    int s = load_text(a, text, NULL, &r);
    clock_gettime(CLOCK_MONOTONIC, &t1);
    double ms = (t1.tv_sec - t0.tv_sec) * 1e3 + (t1.tv_nsec - t0.tv_nsec) / 1e6;
    CHECK(s == NP_PROG_OK && r.steps_verified == runs[i].steps, "%s %d steps: %s", runs[i].model, runs[i].steps, r.message);
    printf("speed %-4s %3d steps verified: %u keys, %llu cycles, %.0f ms\n", runs[i].model, runs[i].steps, r.keys, r.cycles, ms);
    np_close(a);
  }
}

/* ---- Label search in every program register (Spice/Woodstock core) ------
   A program LBL A (LBL 2 on the 29C and 19C), GTO 1, filler, then LBL 1, 7, R/S, with LBL 1 placed in
   each 7-step block of program memory in turn: A must find it and show 7.
   The HP-34C's label search failed in every even register below 0x10
   (steps 106-112, 120-126, ...: an upstream emulation hack left p = 1 where
   the firmware tests the address's low digit). The 29C and 19C go through
   the same hack at their own label search and are checked as well. */
static const struct { const char *model, *lbl_a, *gto1, *lbl1, *filler, *seven, *rs, *a, *shown; int steps; } label_models[] = {
  {"34c", "25 13 11", "22 1", "25 13 1", "1", "7", "74", "A", "7.0000", 210},
  {"29c", "15 13 2", "13 1", "15 13 1", "1", "7", "74", "GSB 2", "7.00", 98},
  {"19c", "25 14 2", "14 1", "25 14 1", "1", "7", "64", "GSB 2", "7.00", 98},
};
static void label_blocks(const char *dir, unsigned m) {
  const char *model = label_models[m].model;
  int ok = 0, blocks = 0;
  char failed[512] = "";
  for (int at = 3; at + 2 <= label_models[m].steps; at += 7) {
    static char text[NP_PROG_MAX_STEPS * 32];
    int n = snprintf(text, sizeof text, "model: %s\n1  x  %s\n2  x  %s\n", model, label_models[m].lbl_a, label_models[m].gto1);
    for (int s = 3; s < at; s++) n += snprintf(text + n, sizeof text - (size_t)n, "%d  x  %s\n", s, label_models[m].filler);
    snprintf(text + n, sizeof text - (size_t)n, "%d  x  %s\n%d  x  %s\n%d  x  %s\n", at, label_models[m].lbl1,
             at + 1, label_models[m].seven, at + 2, label_models[m].rs);
    np_app *a = open_model(dir, model);
    if (!a) { CHECK(0, "%s: cannot open", model); return; }
    static np_prog_report r;
    int s = load_text(a, text, NULL, &r);
    char script[128];
    snprintf(script, sizeof script, "model: %s\nkeys: %s => %s\n", model, label_models[m].a, label_models[m].shown);
    static np_script_report sr;
    bool found = s == NP_PROG_OK && np_script_run(a, script, &sr) == NP_PROG_OK;
    blocks++;
    if (found) ok++;
    else { size_t k = strlen(failed); snprintf(failed + k, sizeof failed - k, " %d", at); }
    CHECK(found, "%s: LBL 1 at step %d not found by %s (%s)", model, at, label_models[m].a,
          s == NP_PROG_OK ? sr.log : r.message);
    np_close(a);
  }
  printf("label search %s: %d/%d register blocks found%s%s\n", model, ok, blocks, *failed ? "; missed at steps" : "", failed);
}

/* ---- HP-38E bank select (Spice core) ---------------------------------------
   The 38E's bank-1 routines end by jumping or returning into CPU ROM code;
   the bank select must then be back at bank 0 (it belongs to the banked ROM,
   not to the 38E's 1820-2122 CPU). With the bank left at 1 the 38E solved i
   with Error 3, gave 0.00 for y-hat, lost the first key after IRR and cleared
   i when a program ran sqrt(x). Expected values: the HP-38C, whose routines
   agree here, and the 38E handbook's own results. */
static void bank_select_38e(const char *dir) {
  static const struct { const char *what, *listing, *script; } cases[] = {
    {"i with a payment", NULL, "keys: 3 n 100 PV 40 CHS PMT i => 9.70\n"},
    {"y-hat after three points", NULL, "keys: f CLx 1 ENTER 1 f R/S 3 ENTER 2 f R/S 5 ENTER 3 f R/S 4 g 2 => 2.50\n"},
    {"the first key after IRR", NULL,
     "keys: f CLx 100 CHS g PV 50 g PMT 60 g PMT\nkeys: f FV\nwait: 60\nkeys: => 6.39\nkeys: f PV => 0.000000001\n"},
    {"RCL i after sqrt(x) in a running program", "1  x  4\n2  x  24 21\n3  x  5\n4  x  22 12\n5  x  74\n",
     "keys: 0.1 i\nwait: 1\nkeys: R/S => 0.10\n"},
  };
  int ok = 0;
  for (unsigned i = 0; i < sizeof cases / sizeof cases[0]; i++) {
    np_app *a = open_model(dir, "38e");
    if (!a) { CHECK(0, "38e: cannot open"); return; }
    static char text[1024];
    static np_prog_report r;
    bool loaded = true;
    if (cases[i].listing) {
      snprintf(text, sizeof text, "model: 38e\n%s", cases[i].listing);
      loaded = load_text(a, text, NULL, &r) == NP_PROG_OK;
    }
    snprintf(text, sizeof text, "model: 38e\n%s", cases[i].script);
    static np_script_report sr;
    bool pass = loaded && np_script_run(a, text, &sr) == NP_PROG_OK;
    CHECK(pass, "38e %s: %s", cases[i].what, loaded ? sr.log : r.message);
    ok += pass;
    np_close(a);
  }
  printf("38E bank select: %d/%u cases\n", ok, (unsigned)(sizeof cases / sizeof cases[0]));
}

/* ---- Spice ROM self-test ---------------------------------------------------
   STO ENTER runs each Spice model's own self-test, which checks the CRC of
   every ROM quad and the RAM: it must show -8,8,8,8,8,8,8,8,8,8, (not
   Error 9). The 1820-2162 CPU ROM (32E, 34C, 38C) failed because uasm's
   ".check" emitted the CRC of the quad instead of the word that makes it
   0x078 (src/wasm.c). */
static void spice_selftests(const char *dir) {
  static const char *spice[] = {"31e", "32e", "33e", "33c", "34c", "37e", "38e", "38c"};
  int ok = 0;
  for (unsigned i = 0; i < sizeof spice / sizeof spice[0]; i++) {
    np_app *a = open_model(dir, spice[i]);
    if (!a) { CHECK(0, "%s: cannot open", spice[i]); continue; }
    char script[64];
    snprintf(script, sizeof script, "model: %s\nkeys: STO ENTER\n", spice[i]);
    static np_script_report sr;
    np_script_run(a, script, &sr);
    bool pass = false;
    char shown[64] = "";
    for (int k = 0; k < 60 && !pass; k++) {
      sim_advance(a->sim, 70000);
      snprintf(shown, sizeof shown, "%s", np_display_text(a));
      pass = strstr(shown, "-8,8,8,8,8,8,8,8,8,8,") != NULL;
    }
    CHECK(pass, "%s self-test shows \"%s\"", spice[i], shown);
    ok += pass;
    np_close(a);
  }
  printf("Spice ROM self-tests: %d/%u pass\n", ok, (unsigned)(sizeof spice / sizeof spice[0]));
}

int main(int argc, char **argv) {
  if (argc < 3) return 2;
  /* CALCULATORS --listings [--no-repeat-readback] DIR...: load and verify
     every listing and run every example; optionally skip the second pass
     through the same program display (tools/ul_6797.py). */
  if (!strcmp(argv[2], "--listings")) {
    bool repeat_readback = argc < 4 || strcmp(argv[3], "--no-repeat-readback") != 0;
    int programs = 0;
    for (int i = repeat_readback ? 3 : 4; i < argc; i++)
      programs += fixtures(argv[1], argv[i], repeat_readback);
    CHECK(programs > 0, "no listings found");
    if (failures) { fprintf(stderr, "%d failures\n", failures); return 1; }
    printf("PASS: %d listing(s)\n", programs);
    return 0;
  }
  if (argc > 3 && !strcmp(argv[3], "--calibrate")) { calibrate(argv[1]); return 0; }
  if (argc > 3 && !strcmp(argv[3], "--translation-capacity")) {
    translation_capacity(argv[1]);
    return failures ? 1 : 0;
  }
  if (argc > 3 && !strcmp(argv[3], "--full-memory")) {
    full_memory(argv[1]);
    if (failures) { fprintf(stderr, "%d failures\n", failures); return 1; }
    puts("PASS: every supported model loads a full-memory program at the shipped pacing");
    return 0;
  }
  if (argc > 3 && !strcmp(argv[3], "--spice-selftest")) {
    spice_selftests(argv[1]);
    if (failures) { fprintf(stderr, "%d failures\n", failures); return 1; }
    puts("PASS: every Spice model passes its own ROM self-test");
    return 0;
  }
  if (argc > 3 && !strcmp(argv[3], "--spice-38e")) {
    bank_select_38e(argv[1]);
    if (failures) { fprintf(stderr, "%d failures\n", failures); return 1; }
    puts("PASS: HP-38E bank select (i, y-hat, the key after IRR, sqrt in a program)");
    return 0;
  }
  if (argc > 3 && !strcmp(argv[3], "--label-search")) {
    for (unsigned m = 0; m < sizeof label_models / sizeof label_models[0]; m++) label_blocks(argv[1], m);
    if (failures) { fprintf(stderr, "%d failures\n", failures); return 1; }
    puts("PASS: labels are found in every program register (34C, 29C, 19C)");
    return 0;
  }
  generic(argv[1]);
  reload_95c(argv[1]);
  gto_operands(argv[1]);
  dotted_operands(argv[1]);
  negative_codes(argv[1]);
  hp97_flag4_codes(argv[1]);
  hp41_scripts(argv[1]);
  same_memory_6797(argv[1], argv[2]);
  strict_checks(argv[1]);
  translation_indirect(argv[1]);
  translation_followup(argv[1]);
  print_checks(argv[1]);
  spacing_checks(argv[1]);
  stop_checks(argv[1]);
  /* One or more listing folders (a community book holds one or two). */
  int programs = 0;
  for (int i = 2; i < argc; i++) programs += fixtures(argv[1], argv[i], true);
  CHECK(programs >= 5, "only %d handbook programs found", programs);
  user_steps(argv[1]);
  refusals(argv[1]);
  speed(argv[1]);
  if (failures) { fprintf(stderr, "%d failures\n", failures); return 1; }
  puts("PASS: program loader (all supported models, handbook programs, refusals)");
  return 0;
}
