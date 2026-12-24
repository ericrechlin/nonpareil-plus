/* SPDX-License-Identifier: GPL-2.0-or-later */
#include "program_mnemonic_catalog.h"
#include "program_listing.h"
#include "firmware.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

static int failures;
#define CHECK(cond, ...) do { if (!(cond)) { failures++; printf("FAIL "); printf(__VA_ARGS__); printf("\n"); } } while (0)

static void check_listing_format(void) {
  static const struct {
    const char *model, *codes, *name, *row;
    int step, count;
  } cases[] = {
    {"12c", "43 33 11", "g GTO 11", "01 43,33 11  GTO 11\n", 1, 11},
    {"16c", "43 22 b", "g LBL B", "001 43,22,B   LBL B\n", 1, 1},
    {"16c", "43 7", "g #B", "002 43 7      #B\n", 2, 2},
    {"33e", "14 74", "f PAUSE", "01 14 74    PSE\n", 1, 1},
    {"33c", "14 11 0", "f FIX 0", "01 14 11 0  FIX 0\n", 1, 1},
    {"34c", "25 13 11", "h LBL A", "001 25 13 11  LBL A\n", 1, 1},
    {"65", "33 04", "STO 4", "001 33 04  STO 4\n", 1, 100},
    {"41cv", NULL, "RDN", "001 Rv\n", 1, 100},
    {"41cv", NULL, "PAUSE", "01 PSE\n", 1, 1},
  };
  for (size_t i = 0; i < sizeof cases / sizeof *cases; i++) {
    np_listing_text text = {0};
    CHECK(np_listing_step(&text, cases[i].model, 0, cases[i].step, cases[i].count,
                          cases[i].codes, cases[i].name) && !strcmp(text.s, cases[i].row),
          "%s listing row, got %s", cases[i].model, text.s ? text.s : "(nothing)");
    free(text.s);
  }
}

static void check_listing_import(void) {
  np_program *program = malloc(sizeof *program);
  if (!program) {
    CHECK(false, "allocate listing fixture");
    return;
  }
  char error[256];
  CHECK(np_program_read_listing("# Nonpareil program listing 1\n# model: 67\n"
                                "01\tLBL A\t31,25 11\n002 RCL 2\n03 ST+7 33 61,07\n",
                                "67", false, program, error, sizeof error) &&
        program->count == 3 && !strcmp(program->step[2].mnemonic, "STO + 7"), "%s", error);
  CHECK(!np_program_read_listing("model: 67\n01 31 25 11 LBL B\n",
                                 "67", false, program, error, sizeof error) &&
        !strcmp(error, "Line 2: listing has keycode 31 25 11, which is LBL A, but the mnemonic "
                       "LBL B, which is keycode 31 25 12, was given instead."), "%s", error);
  CHECK(!np_program_read_listing("33  34\n", "15c", false, program, error, sizeof error) &&
        strstr(error, "ambiguous"), "ambiguous row: %s", error);
  CHECK(!np_program_read_listing("GTO 07\n", "25", false, program, error, sizeof error) &&
        strstr(error, "absolute step"), "unpositioned GTO: %s", error);
  CHECK(np_program_read_listing("#! 12C under NutEm/PC\n* sample\n|...|\n"
                                "01-43,33 02 GTO 02\n02-31 R/S\n",
                                "15c", false, program, error, sizeof error) &&
        !strcmp(program->model, "12c") && program->count == 2, "NutEm: %s", error);
  CHECK(np_program_read_listing("#T: Sample\n000 { }\n001 { 42 21 11 } f LBL A\n"
                                "002 { 43 32 } g RTN\n", "15c", false, program, error, sizeof error) &&
        program->count == 2, "Manz: %s", error);
  CHECK(np_program_read_listing("{\"ID\":\"RLM-15CX\",\"TYPE\":\"15C\","
                                "\"PRG\":{\"002\":\"43|32\",\"001\":\"42|21|11\"},\"REG\":{}}",
                                "15c", false, program, error, sizeof error) &&
        program->count == 2 && !strcmp(program->step[0].mnemonic, "LBL A") &&
        strstr(program->warning, "Register"), "RLM: %s", error);
  CHECK(np_program_read_listing("HP67\nPROGRAM\nLBL 1\nPAUSE\nGTO 1\nEND\n",
                                "67", false, program, error, sizeof error) &&
        program->count == 3 && !strcmp(program->step[1].mnemonic, "PSE"), "Panamatik: %s", error);
  CHECK(np_program_read_listing("001 43, 22, C: [g] LBL C\n002 10: ÷\n003 34: x<>y\n",
                                "16c", false, program, error, sizeof error) &&
        program->count == 3 && !strcmp(program->step[0].mnemonic, "LBL C"),
        "HP-16C forum layout: %s", error);
  free(program);
}

enum { CHOICES = 700, CODE_TEXT = NP_PROG_MAX_CODES * 8 + 3 };
static char catalog_codes[CHOICES][CODE_TEXT];

static void codes_text(const np_progmem_step *step, char out[CODE_TEXT]) {
  size_t used = 0;
  for (int i = 0; i < step->count; i++)
    used += (size_t)snprintf(out + used, CODE_TEXT - used, "%s%s", i ? " " : "", step->code[i]);
  if (step->user) snprintf(out + used, CODE_TEXT - used, " u");
}

static void check_catalog(void) {
  static const struct { const char *codes, *label; } labels[] = {
    {"33", "R↓"}, {"43 33", "g R↑"}, {"34", "X⇄Y"}, {"43 15", "g ∆%"}, {"11", "√"},
    {"43 10", "g x≤y?"}, {"43 30 6", "g TEST 6 (x≠y?)"}, {"42 20 11", "f INTEGRATE A"},
    {"44 16 11", "STO MATRIX A"}, {"45 16 15", "RCL MATRIX E"},
    {"45 23 11", "RCL DIM A"}, {"44 11 u", "STO A (USER)"},
    {"44 43 24", "STO g (i)"}, {"45 23 25", "RCL DIM I"}, {"45 24 u", "RCL (i) (USER)"},
  };
  const char *excluded[] = {"22", "42 20", "42 33", "43 31", "44"};
  bool found[sizeof labels / sizeof labels[0]] = {0};
  size_t count = np_progmem_mnemonic_catalog_count("15c");
  CHECK(count == CHOICES, "expected %d distinct choices, found %zu", CHOICES, count);
  CHECK(np_progmem_mnemonic_catalog_count("15c-ce") == count &&
        np_progmem_mnemonic_catalog_count("15c-192") == count, "HP-15C firmware aliases");
  CHECK(!np_progmem_mnemonic_catalog_count(NULL) && !np_progmem_mnemonic_catalog_count("35"),
        "unsupported model should have no catalog");

  np_progmem_step step = {.number = 12};
  CHECK(!np_progmem_mnemonic_catalog_step("15c", count, &step) && step.number == 12 &&
        !np_progmem_mnemonic_catalog_step("15c", 0, NULL), "invalid selection should leave the step intact");

  if (count != CHOICES) return;
  int users = 0;
  for (size_t i = 0; i < count; i++) {
    char mnemonic[sizeof step.mnemonic];
    CHECK(np_progmem_mnemonic_catalog_step("15c", i, &step), "choice %zu", i);
    CHECK(step.number == 0 && step.count > 0 && *step.mnemonic, "empty choice %zu", i);
    size_t index;
    CHECK(np_progmem_mnemonic_catalog_find("15c-192", &step, &index) && index == i,
          "could not reselect choice %zu by key codes and USER flag", i);
    CHECK(np_progmem_mnemonic_label("15c-ce", &step, mnemonic, sizeof mnemonic) &&
          !strcmp(mnemonic, step.mnemonic), "picker/column label mismatch at choice %zu", i);
    codes_text(&step, catalog_codes[i]);
    users += step.user;
    for (size_t j = 0; j < i; j++)
      CHECK(strcmp(catalog_codes[i], catalog_codes[j]), "duplicate choice %s", catalog_codes[i]);
    for (size_t j = 0; j < sizeof excluded / sizeof excluded[0]; j++)
      CHECK(strcmp(catalog_codes[i], excluded[j]), "non-stored key/prefix %s", catalog_codes[i]);
    for (size_t j = 0; j < sizeof labels / sizeof labels[0]; j++)
      if (!strcmp(catalog_codes[i], labels[j].codes)) {
        CHECK(!strcmp(step.mnemonic, labels[j].label), "%s mnemonic: %s", catalog_codes[i], step.mnemonic);
        found[j] = true;
      }
  }
  CHECK(users == 12, "expected 12 USER matrix choices, found %d", users);
  for (size_t i = 0; i < sizeof labels / sizeof labels[0]; i++)
    CHECK(found[i], "missing choice %s", labels[i].codes);

  step = (np_progmem_step){.count = 2, .code = {"44", "01"}};
  size_t index;
  CHECK(np_progmem_mnemonic_catalog_find("15c", &step, &index) &&
        !strcmp(catalog_codes[index], "44 1"), "zero padded keys should select the displayed instruction");
  strcpy(step.code[1], ".1");
  CHECK(np_progmem_mnemonic_catalog_find("15c", &step, &index) &&
        !strcmp(catalog_codes[index], "44 .1"), "dotted operands should select their own instruction");
  step.user = true;
  index = count;
  CHECK(!np_progmem_mnemonic_catalog_find("15c", &step, &index) && index == count,
        "a nonexistent USER variant should not change the selection");
  CHECK(!np_progmem_mnemonic_catalog_find("35", &step, &index) && index == count,
        "models without a picker should not resolve selections");

  step = (np_progmem_step){.count = 1, .code = {"22"}};
  char mnemonic[sizeof step.mnemonic];
  CHECK(np_progmem_mnemonic_label("25", &step, mnemonic, sizeof mnemonic) &&
        !strcmp(mnemonic, "R↓"), "Woodstock unshifted key label");
  CHECK(!np_progmem_mnemonic_label("25", &step, mnemonic, 2) && !*mnemonic,
        "short output buffer should not return partial UTF-8");
}

static const struct {
  const char *model, *firmware;
  size_t count;
} voyagers[] = {
  {"10c", "10c", 232}, {"11c", "11c", 255},
  {"12c", "12c", 255}, {"12c", "12c-improved", 255},
  {"16c", "16c", 243}, {"16c", "16c-extended", 243}, {"16c", "16c-plus", 243},
};

static void check_voyager_catalogs(void) {
  for (size_t m = 0; m < sizeof voyagers / sizeof voyagers[0]; m++) {
    const char *model = voyagers[m].model, *firmware = voyagers[m].firmware;
    size_t count = np_progmem_mnemonic_catalog_count(firmware);
    CHECK(count == voyagers[m].count, "%s expected %zu picker choices, found %zu",
          firmware, voyagers[m].count, count);
    for (size_t i = 0; i < count; i++) {
      size_t index;
      np_progmem_step step, base;
      char mnemonic[sizeof step.mnemonic];
      if (!np_progmem_mnemonic_catalog_step(firmware, i, &step)) {
        CHECK(false, "%s could not read choice %zu", firmware, i);
        continue;
      }
      CHECK(step.count > 0 && !step.user && *step.mnemonic &&
            np_progmem_mnemonic_catalog_find(firmware, &step, &index) && index == i,
            "%s choice %zu could not be uniquely reselected", firmware, i);
      CHECK(np_progmem_mnemonic_catalog_step(model, i, &base) && base.count == step.count &&
            !memcmp(base.code, step.code, sizeof base.code) && !strcmp(base.mnemonic, step.mnemonic),
            "%s choice %zu differs from the face model", firmware, i);
      CHECK(np_progmem_mnemonic_label(firmware, &step, mnemonic, sizeof mnemonic) &&
            !strcmp(mnemonic, step.mnemonic), "%s choice %zu column label mismatch", firmware, i);
    }
  }

  static const struct {
    const char *model;
    np_progmem_step step;
    const char *codes, *mnemonic;
  } cases[] = {
    {"10c", {.count = 2, .code = {"22", "5"}}, "22 05", "GTO 05"},
    {"10c", {.count = 2, .code = {"42", "04"}}, "42 4", "f DEG"},
    {"10c", {.count = 3, .code = {"44", "20", "9"}}, "44 20 9", "STO × 9"},
    {"11c", {.count = 2, .code = {"22", "11"}}, "22 11", "GTO A"},
    {"11c", {.count = 3, .code = {"44", "10", "24"}}, "44 10 24", "STO ÷ (i)"},
    {"11c", {.count = 2, .code = {"45", ".9"}}, "45 .9", "RCL .9"},
    {"12c-improved", {.count = 3, .code = {"43", "33", "9"}}, "43 33 09", "g GTO 09"},
    {"12c", {.count = 2, .code = {"44", "11"}}, "44 11", "STO n"},
    {"12c", {.count = 3, .code = {"45", "48", "0"}}, "45 48 0", "RCL .0"},
    {"16c", {.count = 2, .code = {"42", "B"}}, "42 b", "f SR"},
    {"16c-plus", {.count = 3, .code = {"43", "22", "D"}}, "43 22 d", "g LBL D"},
    {"16c-extended", {.count = 2, .code = {"44", ".B"}}, "44 .b", "STO .B"},
    {"16c", {.count = 2, .code = {"45", ".f"}}, "45 .F", "RCL .F"},
  };
  for (size_t i = 0; i < sizeof cases / sizeof cases[0]; i++) {
    size_t index;
    np_progmem_step choice;
    char mnemonic[sizeof choice.mnemonic], codes[CODE_TEXT];
    CHECK(np_progmem_mnemonic_label(cases[i].model, &cases[i].step, mnemonic, sizeof mnemonic) &&
          !strcmp(mnemonic, cases[i].mnemonic), "%s column label should be %s, got %s",
          cases[i].model, cases[i].mnemonic, mnemonic);
    if (np_progmem_mnemonic_catalog_find(cases[i].model, &cases[i].step, &index) &&
        np_progmem_mnemonic_catalog_step(cases[i].model, index, &choice)) {
      codes_text(&choice, codes);
      CHECK(!strcmp(codes, cases[i].codes) && !strcmp(choice.mnemonic, cases[i].mnemonic),
            "%s expected %s (%s), got %s (%s)", cases[i].model, cases[i].codes,
            cases[i].mnemonic, codes, choice.mnemonic);
    } else {
      CHECK(false, "%s missing picker choice %s", cases[i].model, cases[i].codes);
    }
  }
}

static void check_exact_catalog(const char *model, size_t expected) {
  size_t count = np_progmem_mnemonic_catalog_count(model);
  CHECK(count == expected, "HP-%s expected %zu choices, found %zu", model, expected, count);
  np_progmem_step step = {.number = 12};
  CHECK(!np_progmem_mnemonic_catalog_step(model, count, &step) && step.number == 12,
        "HP-%s invalid index should leave the step intact", model);
  for (size_t i = 0; i < count; i++) {
    size_t index;
    if (!np_progmem_mnemonic_catalog_step(model, i, &step)) {
      CHECK(false, "HP-%s missing choice %zu", model, i);
      continue;
    }
    CHECK(step.number == 0 && step.count > 0 && *step.mnemonic && !step.user,
          "HP-%s invalid choice %zu", model, i);
    CHECK(np_progmem_mnemonic_catalog_find(model, &step, &index) && index == i,
          "HP-%s choice %zu could not be uniquely reselected", model, i);
    for (int k = 0; k < step.count; k++)
      if (step.code[k][0] == '0' && step.code[k][1] && !step.code[k][2]) {
        step.code[k][0] = step.code[k][1];
        step.code[k][1] = 0;
      }
    CHECK(np_progmem_mnemonic_catalog_find(model, &step, &index) && index == i,
          "HP-%s choice %zu could not be reselected without digit padding", model, i);
  }
}

static void check_exact_labels(void) {
  static const struct {
    const char *model;
    np_progmem_step step;
    const char *label;
  } cases[] = {
    {"67", {.count = 2, .code = {"35", "54"}}, "R↑"},
    {"97", {.count = 1, .code = {"-21"}}, "ENT↑"},
    {"97", {.count = 2, .code = {"16", "-14"}}, "PRT STK"},
    {"97", {.count = 3, .code = {"16", "21", "4"}}, "SF 4"},
    {"97", {.count = 3, .code = {"16", "22", "04"}}, "CF 4"},
    {"25", {.count = 2, .code = {"14", "2"}}, "f √x"},
    {"25", {.count = 2, .code = {"14", "51"}}, "f x≥y?"},
    {"25c", {.count = 2, .code = {"13", "49"}}, "GTO 49"},
    {"29c", {.count = 2, .code = {"14", "63"}}, "f √x"},
    {"29c", {.count = 2, .code = {"14", "51"}}, "f x>y?"},
    {"29c", {.count = 2, .code = {"12", "22"}}, "GSB i"},
    {"29c", {.count = 2, .code = {"13", "22"}}, "GTO i"},
    {"29c", {.count = 3, .code = {"15", "13", "05"}}, "g LBL 5"},
    {"29c", {.count = 3, .code = {"23", "51", "05"}}, "STO + 5"},
    {"29c", {.count = 3, .code = {"23", "51", ".5"}}, "STO + .5"},
    {"29c", {.count = 3, .code = {"23", "61", "22"}}, "STO × i"},
    {"29c", {.count = 2, .code = {"24", "25"}}, "RCL Σ+"},
    {"19c", {.count = 2, .code = {"13", "12"}}, "GSB i"},
    {"19c", {.count = 2, .code = {"14", "12"}}, "GTO i"},
    {"19c", {.count = 2, .code = {"55", "35"}}, "RCL Σ+"},
    {"19c", {.count = 3, .code = {"45", "51", "12"}}, "STO × i"},
    {"19c", {.count = 3, .code = {"45", "31", ".5"}}, "STO − .5"},
    {"19c", {.count = 2, .code = {"16", "65"}}, "f PRT STK"},
    {"19c", {.count = 2, .code = {"25", "65"}}, "g SPACE"},
    {"19c", {.count = 2, .code = {"55", ".6"}}, NULL},
    {"55", {.count = 1, .code = {"31"}}, "f"},
    {"55", {.count = 1, .code = {"32"}}, "g"},
    {"55", {.count = 1, .code = {"-00"}}, "GTO 00"},
    {"55", {.count = 1, .code = {"-49"}}, "GTO 49"},
    {"55", {.count = 1, .code = {"-50"}}, NULL},
    {"55", {.count = 2, .code = {"31", "42"}}, NULL},
    {"25c", {.count = 2, .code = {"13", "50"}}, NULL},
    {"25c", {.count = 2, .code = {"24", "08"}}, NULL},
    {"29c", {.count = 2, .code = {"13", "49"}}, NULL},
    {"29c", {.count = 2, .code = {"24", ".6"}}, NULL},
    {"33e", {.count = 2, .code = {"13", "0"}}, "GTO 00"},
    {"33c", {.count = 2, .code = {"12", "1"}}, "GSB 01"},
    {"33c", {.count = 2, .code = {"12", "00"}}, NULL},
    {"33c", {.count = 2, .code = {"13", "50"}}, NULL},
    {"33c", {.count = 2, .code = {"24", "25"}}, "RCL Σ+"},
    {"34c", {.count = 2, .code = {"14", "07"}}, "f SIN"},
    {"34c", {.count = 3, .code = {"14", "72", "11"}}, "f INTEGRATE A"},
    {"34c", {.count = 3, .code = {"14", "72", "4"}}, NULL},
    {"34c", {.count = 3, .code = {"23", "51", "24"}}, "STO + (i)"},
    {"34c", {.count = 3, .code = {"23", "51", ".0"}}, NULL},
    {"38e", {.count = 3, .code = {"25", "07", "5"}}, "g GTO 05"},
    {"38c", {.count = 3, .code = {"25", "7", "100"}}, NULL},
    {"38c", {.count = 2, .code = {"24", "04"}}, "f FIX 4"},
    {"38c", {.count = 2, .code = {"21", "11"}}, "STO n"},
    {"38c", {.count = 3, .code = {"22", "73", "9"}}, "RCL .9"},
  };
  for (size_t i = 0; i < sizeof cases / sizeof cases[0]; i++) {
    size_t index;
    np_progmem_step choice;
    bool found = np_progmem_mnemonic_catalog_find(cases[i].model, &cases[i].step, &index);
    if (cases[i].label)
      CHECK(found && np_progmem_mnemonic_catalog_step(cases[i].model, index, &choice) &&
            !strcmp(choice.mnemonic, cases[i].label),
            "HP-%s missing picker label %s", cases[i].model, cases[i].label);
    else
      CHECK(!found, "HP-%s offered an invalid operand at case %zu", cases[i].model, i);
  }

  np_progmem_step step = {.count = 3, .code = {"16", "21", ".4"}};
  size_t index = 0;
  CHECK(!np_progmem_mnemonic_catalog_find("97", &step, &index) && index == 0,
        "HP-97 dotted operand must not select a digit operand");
  strcpy(step.code[2], "04");
  step.user = true;
  CHECK(!np_progmem_mnemonic_catalog_find("97", &step, &index) && index == 0,
        "HP-97 USER flag must not select an instruction");
}

static void check_hp55_context(void) {
  char label[72];
  CHECK(np_progmem_hp55_shift_label("-09", "31", label, sizeof label) &&
        !strcmp(label, "f x≤y? GTO 09"), "HP-55 f branch");
  CHECK(np_progmem_hp55_shift_label("-00", "32", label, sizeof label) &&
        !strcmp(label, "g x=y? GTO 00"), "HP-55 g branch");
  CHECK(np_progmem_hp55_shift_label("42", "31", label, sizeof label) &&
        !strcmp(label, "f √x"), "HP-55 f square root");
  CHECK(np_progmem_hp55_shift_label("01", "32", label, sizeof label) &&
        !strcmp(label, "g H→H.MS"), "HP-55 g conversion");
  CHECK(!np_progmem_hp55_shift_label("42", "31 42", label, sizeof label) &&
        !*label, "HP-55 only a separate physical shift can affect the next step");
  CHECK(!np_progmem_hp55_shift_label("42", "31", label, 4) &&
        !*label, "HP-55 short output should not return partial UTF-8");
}

static void tap(np_app *a, int key) {
  sim_key(a->sim, key, true);
  sim_advance(a->sim, 2000);
  sim_key(a->sim, key, false);
  sim_advance(a->sim, 60000);
}

static void check_hp19c_formats(const char *calculators) {
  static const struct { const char *codes, *label, *display; } formats[] = {
    {"16 13 02", "f FIX 2", "  12345.68     "},
    {"16 14 02", "f SCI 2", "  1.23      04 "},
    {"16 15 02", "f ENG 2", "  12.3      03 "},
  };
  char path[4096];
  snprintf(path, sizeof path, "%s/19c/19c.kml", calculators);
  np_app *a = np_open(path);
  CHECK(a, "cannot open %s", path);
  if (!a) return;

  for (size_t i = 0; i < sizeof formats / sizeof formats[0]; i++) {
    char listing[64], error[128];
    static np_program program;
    static np_prog_report report;
    static np_progmem_program memory;
    snprintf(listing, sizeof listing, "model: 19c\n01  %s\n", formats[i].codes);
    bool parsed = np_program_parse(listing, &program, error, sizeof error);
    CHECK(parsed, "HP-19C parse %s: %s", formats[i].codes, error);
    if (!parsed) continue;
    np_prog_options options = {true, 0, 0};
    bool loaded = np_program_load(a, &program, &options, &report) == NP_PROG_OK &&
                  report.steps_verified == 1;
    CHECK(loaded, "HP-19C key in %s: %s", formats[i].codes, report.message);
    if (!loaded) continue;

    int count = np_progmem_read(a, &memory, NULL);
    CHECK(count > 0, "HP-19C read back %s", formats[i].codes);
    if (count <= 0) continue;
    const np_progmem_step *stored = &memory.step[0];
    char codes[CODE_TEXT];
    codes_text(stored, codes);
    CHECK(!strcmp(codes, formats[i].codes) && !strcmp(stored->mnemonic, formats[i].label),
          "HP-19C %s expected %s, read %s (%s)", formats[i].codes, formats[i].label,
          codes, stored->mnemonic);
    size_t index;
    np_progmem_step choice;
    CHECK(np_progmem_mnemonic_catalog_find("19c", stored, &index) &&
          np_progmem_mnemonic_catalog_step("19c", index, &choice) &&
          !strcmp(choice.mnemonic, formats[i].label), "HP-19C picker should offer %s", formats[i].label);

    tap(a, 24); /* CLx */
    const char *number = "12345.6789";
    const int digit_keys[] = {62, 52, 53, 54, 42, 43, 44, 32, 33, 34};
    for (const char *p = number; *p; p++)
      tap(a, *p == '.' ? 63 : digit_keys[*p - '0']);
    tap(a, 15); /* SST in RUN executes the stored step. */
    const char *display = np_display_text(a);
    CHECK(!strcmp(display, formats[i].display), "HP-19C %s produced [%s], expected [%s]",
          formats[i].label, display, formats[i].display);
  }
  np_close(a);
}

static void check_rom(const char *calculators, const char *model, const char *firmware) {
  char path[4096];
  snprintf(path, sizeof path, "%s/%s/%s.kml", calculators, model, model);
  np_app *a = np_open(path);
  CHECK(a, "cannot open %s", path);
  if (!a) return;

  bool ready = !strcmp(model, firmware) || np_firmware_select(a, firmware);
  CHECK(ready, "cannot select HP-%s firmware %s", model, firmware);
  int choices = (int)np_progmem_mnemonic_catalog_count(firmware);
  int verified = 0;
  for (int offset = 0; ready && offset < choices; offset += 32) {
    int count = choices - offset < 32 ? choices - offset : 32;
    char listing[32 * (CODE_TEXT + 8) + 24];
    size_t used = (size_t)snprintf(listing, sizeof listing, "model: %s\n", model);
    for (int i = 0; i < count; i++) {
      char codes[CODE_TEXT];
      np_progmem_step step;
      if (!np_progmem_mnemonic_catalog_step(firmware, offset + i, &step)) {
        CHECK(false, "HP-%s missing choice %d", model, offset + i);
        np_close(a);
        return;
      }
      codes_text(&step, codes);
      used += (size_t)snprintf(listing + used, sizeof listing - used, "%02d  %s\n", i + 1, codes);
    }
    static np_program program;
    static np_prog_report report;
    char error[128];
    ready = np_program_parse(listing, &program, error, sizeof error);
    CHECK(ready, "HP-%s %s catalog listing at %d: %s", model, firmware, offset, error);
    if (!ready) break;
    np_prog_options options = {true, 0, 0};
    ready = np_program_load(a, &program, &options, &report) == NP_PROG_OK &&
            report.steps_verified == count;
    CHECK(ready, "HP-%s %s catalog at %d: %s", model, firmware, offset, report.message);
    verified += report.steps_verified;
  }
  printf("HP-%s (%s): %d/%d picker choices verified through the ROM\n", model, firmware, verified, choices);
  np_close(a);
}

int main(int argc, char **argv) {
  check_listing_format();
  check_listing_import();
  if (argc > 2) return 2;
  check_catalog();
  check_voyager_catalogs();
  check_exact_catalog("67", 250);
  check_exact_catalog("97", 252);
  check_exact_labels();
  check_exact_catalog("25", 193);
  check_exact_catalog("25c", 193);
  check_exact_catalog("29c", 232);
  check_exact_catalog("33c", 250);
  check_exact_catalog("33e", 250);
  check_exact_catalog("34c", 255);
  check_exact_catalog("38c", 256);
  check_exact_catalog("38e", 256);
  check_exact_catalog("19c", 237);
  check_exact_catalog("55", 82);
  check_hp55_context();
  if (!failures && argc == 2) {
    check_hp19c_formats(argv[1]);
    for (size_t i = 0; i < sizeof voyagers / sizeof voyagers[0]; i++)
      check_rom(argv[1], voyagers[i].model, voyagers[i].firmware);
    check_rom(argv[1], "15c", "15c");
    check_rom(argv[1], "15c", "15c-ce");
    check_rom(argv[1], "15c", "15c-192");
    check_rom(argv[1], "67", "67");
    check_rom(argv[1], "97", "97");
    check_rom(argv[1], "25", "25");
    check_rom(argv[1], "25c", "25c");
    check_rom(argv[1], "29c", "29c");
    check_rom(argv[1], "33c", "33c");
    check_rom(argv[1], "33e", "33e");
    check_rom(argv[1], "34c", "34c");
    check_rom(argv[1], "38c", "38c");
    check_rom(argv[1], "38e", "38e");
    check_rom(argv[1], "19c", "19c");
    check_rom(argv[1], "55", "55");
  }
  return failures ? 1 : 0;
}
