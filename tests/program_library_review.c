/* SPDX-License-Identifier: GPL-2.0-or-later */
/* Run individual regression cases from the repository root with prepared assets. */
#include "card_library.h"
#include "firmware.h"
#include "hp41_card.h"
#include "hp41_program.h"
#include "program_library.h"
#include "program_memory.h"
#include "program_translate.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

static void require(bool ok, const char *why) {
  if (!ok) {
    fprintf(stderr, "Fixture error: %s\n", why);
    exit(2);
  }
}

static np_app *open_calc(const char *model) {
  char path[128];
  snprintf(path, sizeof path, "build/all-calculators/%s/%s.kml", model, model);
  np_app *a = np_open(path);
  require(a != NULL, np_open_error());
  sim_advance(a->sim, 300000);
  return a;
}

static void script(np_app *a, const char *text) {
  np_script_report r;
  if (np_script_run(a, text, &r) != NP_PROG_OK) {
    fprintf(stderr, "%s\n", r.log);
    require(false, r.message);
  }
}

static np_program parse(const char *text) {
  np_program p;
  char error[256];
  require(np_program_parse(text, &p, error, sizeof error), error);
  return p;
}

static void load(np_app *a, const np_program *p) {
  np_prog_report r;
  require(np_program_load(a, p, NULL, &r) == NP_PROG_OK, r.message);
}

static size_t entry(const np_program_library *lib, const char *file) {
  require(lib != NULL, "missing prepared library");
  for (size_t i = 0; i < np_program_library_count(lib); i++)
    if (!strcmp(np_program_library_entry(lib, i)->file, file)) return i;
  require(false, file);
  return 0;
}

static bool long_read(void) {
  np_app *a = open_calc("15c");
  require(np_firmware_select(a, "15c-ce"), "select 15C CE");
  np_program p = parse("model: 15c\n001  1\n");
  for (int i = 1; i < 512; i++) {
    p.step[i] = p.step[0];
    p.step[i].number = i + 1;
  }
  p.count = 512;
  load(a, &p);
  script(a, "keys: GTO CHS 5 1 2 => 0.0000\nkeys: g R/S 7 => 513- 7\nkeys: g R/S\n");
  np_progmem_program editor;
  np_progmem_report r;
  int count = np_progmem_read(a, &editor, &r);
  if (count < 0) {
    np_close(a);
    return true; /* Refusing a partial editable view also protects the tail. */
  }
  printf("ROM has step 513; editor reports %d steps.\n", count);
  char after[32768];
  require(np_progmem_apply(a, &editor, "build/review-15c-restore.state", &r) == NP_PROG_OK, r.message);
  int stored = np_program_readback(a, 514, after, sizeof after);
  printf("After Apply: %d steps; step 513 %s.\n", stored, strstr(after, "513  7\n") ? "present" : "absent");
  np_close(a);
  return stored == 513 && strstr(after, "513  7\n");
}

static bool hp55_goto(void) {
  np_app *a = open_calc("55");
  np_program initial = parse("model: 55\n01  -04\n02  09\n03  84\n04  07\n05  84\n");
  load(a, &initial);
  script(a, "keys: R/S => 7.00\n");
  np_progmem_program p;
  np_progmem_report r;
  require(np_progmem_read(a, &p, &r) >= 5, r.message);
  memmove(p.step + 1, p.step + 2, (p.count - 2) * sizeof *p.step);
  p.count--;
  for (int i = 1; i < p.count; i++) p.step[i].number = i + 1;
  require(np_progmem_shift_branches("55", p.step, p.count, 2, -1, r.message, sizeof r.message), r.message);
  printf("Delete step 2: GTO encoding %s (expected -03).\n", p.step[0].code[0]);
  require(np_progmem_apply(a, &p, "build/review-55-restore.state", &r) == NP_PROG_OK, r.message);
  script(a, "keys: 9 ENTER R/S\nwait: 1\n");
  printf("After Apply: %s (original result 7.00).\n", np_display_text(a));
  np_script_report result;
  bool ok = np_script_run(a, "keys: => 7.00\n", &result) == NP_PROG_OK;
  np_close(a);
  return ok;
}

static bool listing_hash(void) {
  np_progmem_program p = {.model = "16c", .count = 1};
  np_progmem_step *s = &p.step[0];
  *s = (np_progmem_step){.number = 1, .count = 2, .code = {"43", "7"}};
  const char *codes[] = {s->code[0], s->code[1]};
  require(np_progmem_mnemonic(p.model, codes, s->count, s->mnemonic, sizeof s->mnemonic), "16C mnemonic");
  char listing[256], error[256] = "";
  np_program imported;
  np_progmem_listing(&p, listing, sizeof listing);
  bool ok = np_program_parse(listing, &imported, error, sizeof error);
  printf("%sImport: %s\n", listing, ok ? "OK" : error);
  return ok && imported.count == 1 && imported.step[0].count == 2 &&
         !strcmp(imported.step[0].code[0], "43") && !strcmp(imported.step[0].code[1], "7");
}

static bool print_size(void) {
  np_program_library *lib = np_program_library_open("build/programs/library.xml");
  size_t i = entry(lib, "hp95c-applications/01 Factors.txt");
  np_app *a = open_calc("41cx");
  require(np_module_load(a, "ncd/41c/82143a.mod"), "load printer");
  sim_advance(a->sim, 100000);
  script(a, "keys: #44\nxeq: SIZE\nkeys: 0 0 0\n");
  np_hp41_room room;
  require(np_hp41_room_for(a, 0, &room) && room.size == 0, "set SIZE 000");
  char preview[1500];
  bool offered = np_program_library_hp41_preview(a, lib, i, preview, sizeof preview);
  printf("Factors at SIZE 000: %s\n", preview);
  np_prog_report r;
  int status = np_program_library_load(a, lib, i, false, &r);
  printf("Load: %s\n", r.message);
  if (status == NP_PROG_OK) {
    np_program_info info;
    require(np_hp41_programs(a, &info, 1) == 1, "read imported label");
    char run[128];
    snprintf(run, sizeof run, "keys: 9 2 4\nxeq: %s\nwait: 2\n", info.name);
    script(a, run);
    printf("Run with 924: %s\n", np_display_text(a));
  }
  np_close(a);
  np_program_library_close(lib);
  return !offered && status != NP_PROG_OK;
}

/* Run each listing on its source ROM, then check the result on the HP-41. */
static bool bridge_result(const char *model, const char *steps, double expected) {
  char text[512];
  snprintf(text, sizeof text, "model: %s\n%s", model, steps);
  np_program p = parse(text);
  np_app *source = open_calc(model);
  load(source, &p);
  char run[128];
  snprintf(run, sizeof run, "keys: 9 ENTER R/S => %.2f\n", expected);
  script(source, run);
  printf("HP-%s: %s\n", model, np_display_text(source));
  np_close(source);

  np_app *a = open_calc("41cx");
  script(a, "keys: #44\n");
  uint8_t raw[NP_HP41_BRIDGE_BYTES];
  char caveats[NP_HP41_CAVEATS];
  int regs;
  np_prog_report r = {.first_bad_step = -1};
  size_t n = np_program_translate_hp41(&p, a, "RESULT", raw, &regs, caveats, &r);
  if (!n) {
    printf("Translation declined: %s\n", r.message);
    np_close(a);
    return true;
  }
  require(np_hp41_import_raw_bytes(a, raw, n), "import bridge output");
  np_hp41_listing *listing = malloc(sizeof *listing);
  require(listing && np_hp41_read_program(a, 0, listing) > 0, "read translated listing");
  printf("Translated:");
  for (int i = 0; i < listing->count; i++) printf(" [%s]", listing->step[i].display);
  putchar('\n');
  free(listing);
  script(a, "keys: 9 ENTER\nxeq: RESULT\nwait: 2\n");
  printf("HP-41CX: %s\n", np_display_text(a));
  snprintf(run, sizeof run, "keys: => %.4f\n", expected);
  np_script_report check;
  bool ok = np_script_run(a, run, &check) == NP_PROG_OK;
  np_close(a);
  return ok;
}

static bool failed_load(bool clear) {
  np_app *a = open_calc("15c");
  np_program p = parse("model: 15c\n001  7\n002  8\n");
  load(a, &p);
  script(a, "keys: 63 f SIN COS\n");
  char before[128], after[128];
  int count = np_program_readback(a, 2, before, sizeof before);
  require(count == 2, "read original program");
  np_program_library *lib = np_program_library_open("build/programs/library.xml");
  size_t i = entry(lib, "hp15c-applications/01 Annuities and Compound Amounts.txt");
  np_prog_report r;
  int status = np_program_library_load(a, lib, i, clear, &r);
  require(status != NP_PROG_OK, "book load should exceed available program memory");
  require(np_program_readback(a, 2, after, sizeof after) >= 0, "read after load");
  printf("Load: %s\nBefore:\n%sAfter:\n%s", r.message, before, after);
  np_program_library_close(lib);
  np_close(a);
  return !strcmp(before, after);
}

static bool heat_exchanger(void) {
  const char *pac = "pacs/cards-hp67-97-me1/";
  np_card_library *lib = np_card_library_open("pacs/cards-hp67-97-me1/manifest.xml");
  require(lib != NULL, "open Mechanical Engineering Pac");
  np_app *a = open_calc("41cx");
  require(np_module_load(a, "ncd/41c/82104a.mod"), "install reader");
  sim_advance(a->sim, 100000);
  script(a, "keys: #44\nxeq: SIZE\nkeys: 0 2 6\n");
  /* The first program track stays the same while the book swaps overlays. */
  const char *tracks[] = {"ME1-23A1.xml", "ME1-23A2.xml"};
  crc_card_side_t sides[2];
  for (int j = 0; j < 2; j++) {
    char path[128];
    snprintf(path, sizeof path, "%s%s", pac, tracks[j]);
    require(np_magcard_read(path, true, &sides[j]), path);
  }
  np_prog_report r = {0};
  uint8_t bytes[4096];
  size_t length;
  require(np_hp41_card_program(a, sides, 2, bytes, sizeof bytes, &length, NULL, &r), r.message);
  printf("82104A paired %s and %s: %zu bytes.\n", tracks[0], tracks[1], length);
  size_t index = 0;
  while (index < np_card_count(lib) && strcmp(np_card_entry_at(lib, index)->file, tracks[1])) index++;
  require(index < np_card_count(lib), tracks[1]);
  char message[512];
  bool offered = np_card_preview_hp41(a, lib, index, message, sizeof message);
  printf("Preview: %s\n", message);
  bool loaded = np_card_load_report(a, lib, index, message, sizeof message);
  printf("Load: %s\n", message);
  np_card_library_close(lib);
  np_close(a);
  return offered && loaded;
}

static bool card_mode(const char *model) {
  np_app *a = open_calc(model);
  char text[64];
  snprintf(text, sizeof text, "model: %s\n001  7\n002  8\n", model);
  np_program p = parse(text);
  load(a, &p);
  char before[128];
  require(np_program_readback(a, 2, before, sizeof before) == 2, "read original steps");
  bool hp67 = !strcmp(model, "67");
  sim_set_switch(a->sim, hp67 ? 1 : 2, 0); /* W/PRGM */
  sim_advance(a->sim, 30000);
  np_card_library *lib = np_card_library_open("pacs/cards-hp67-97-surveying/manifest.xml");
  require(lib != NULL, "open Surveying Pac");
  char msg[512];
  printf("Loading the Surveying Pac SU01 card on the HP-%s in W/PRGM.\n", model);
  fflush(stdout);
  bool ok = np_card_load_report(a, lib, 0, msg, sizeof msg);
  printf("In W/PRGM: %s; display: %s\n", msg, np_display_text(a));
  char after[128];
  require(np_program_readback(a, 2, after, sizeof after) == 2, "read after load");
  printf("First two steps after loading SU01:\n%s", after);
  np_card_library_close(lib);
  np_close(a);
  return ok ? strstr(after, hp67 ? "31 25 11" : "21 11") != NULL : !strcmp(before, after);
}

static bool user_mode(void) {
  np_app *a = open_calc("15c");
  np_program p = parse("model: 15c\n001  1\n002  44 11 u\n");
  load(a, &p);
  script(a, "keys: f RCL\n");
  np_progmem_program edit;
  np_progmem_report r;
  require(np_progmem_read(a, &edit, &r) == 2 && edit.step[1].user, "read USER instruction");
  int status = np_progmem_apply(a, &edit, "build/review-user-restore.state", &r);
  printf("Apply with USER on: %s\n", r.message);
  np_close(a);
  return status == NP_PROG_OK;
}

int main(int argc, char **argv) {
  if (argc != 2) return 2;
  bool ok;
  if (!strcmp(argv[1], "editor-tail")) ok = long_read();
  else if (!strcmp(argv[1], "hp55-goto")) ok = hp55_goto();
  else if (!strcmp(argv[1], "listing-hash")) ok = listing_hash();
  else if (!strcmp(argv[1], "printer-size")) ok = print_size();
  else if (!strcmp(argv[1], "failed-load-clear")) ok = failed_load(true);
  else if (!strcmp(argv[1], "failed-load-top")) ok = failed_load(false);
  else if (!strcmp(argv[1], "guard-digits"))
    ok = bridge_result("25", "01  15 71\n02  1\n03  2\n04  74\n", 2);
  else if (!strcmp(argv[1], "guard-nop"))
    ok = bridge_result("25", "01  15 71\n02  15 74\n03  2\n04  74\n", 2);
  else if (!strcmp(argv[1], "guard-exit"))
    ok = bridge_result("25", "01  15 71\n02  13 00\n03  2\n04  74\n", 2);
  else if (!strcmp(argv[1], "flag-two"))
    ok = bridge_result("67", "01  35 51 02\n02  35 71 02\n03  1\n04  41\n05  35 71 02\n06  7\n07  84\n", 1);
  else if (!strcmp(argv[1], "double-point"))
    ok = bridge_result("25", "01  1\n02  73\n03  2\n04  73\n05  5\n06  74\n", 1.25);
  else if (!strcmp(argv[1], "heat-exchanger")) ok = heat_exchanger();
  else if (!strcmp(argv[1], "card-mode-67")) ok = card_mode("67");
  else if (!strcmp(argv[1], "card-mode-97")) ok = card_mode("97");
  else if (!strcmp(argv[1], "user-mode")) ok = user_mode();
  else return 2;
  return ok ? 0 : 1;
}
