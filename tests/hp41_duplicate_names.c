/* SPDX-License-Identifier: GPL-2.0-or-later */
/* Two HP-41 programs with the same global label.

   np-hp41-duplicate-names-test CALCULATORS MANIFEST

   On the real firmware (a 41CV): two programs LBL "X" are legal, however they got into memory (RAW import,
   or keyed in on the keyboard); CAT 1 lists both; XEQ "X" runs the one nearest the end of memory, as the
   HP-41C Owner's Handbook (Appendix G, p. 259) says: the ALPHA label search goes from the bottom-most program
   to the top-most.

   In the Program Library: loading an HP-41 entry a second time puts it in twice (the old behavior, kept as
   NP_DUP_KEEP_BOTH); np_program_library_duplicates names the labels that are already there; NP_DUP_REPLACE
   takes the old program out first, leaves other programs alone, and counts what the old one freed toward the
   room the new one needs. */
#include "app.h"
#include "hp41_program.h"
#include "program_library.h"
#include "arch.h"
#include "platform.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

static int failures;
#define CHECK(cond, ...) do { if (!(cond)) { failures++; printf("FAIL "); printf(__VA_ARGS__); printf("\n"); } } while (0)

static np_app *a;
static double rate;
static void run(double s) { sim_advance(a->sim, (uint64_t)(s * rate)); }
static void key(int k) { sim_key(a->sim, k, true); sim_advance(a->sim, 1000); sim_key(a->sim, k, false); sim_advance(a->sim, 5000); }
static void shift_key(int k) { key(31); key(k); }
static void text(const char *s) {
  for (; *s; s++) {
    if (*s == '-' || *s == '*' || *s == '/' || *s == '+') key(31);
    np_key(a, *s, true); sim_advance(a->sim, 1000); np_key(a, *s, false); sim_advance(a->sim, 5000);
  }
}
static void alpha(const char *name) { key(4); text(name); key(4); run(0.3); }
static void execute(const char *name) { key(32); alpha(name); run(2); }
static np_app *open_model(const char *calc, const char *model) {
  char path[4096];
  snprintf(path, sizeof path, "%s/%s/%s.kml", calc, model, model);
  np_app *app = np_open(path);
  if (!app) return NULL;
  a = app;
  rate = calcdef_get_clock_frequency(sim_get_calcdef(app->sim)) /
         get_arch_info(calcdef_get_arch(sim_get_calcdef(app->sim)))->word_length;
  np_set_speed(app, 1);
  run(1); key(44); run(0.5);                    /* ON, clear MEMORY LOST */
  return app;
}
static int display_number(void) { return atoi(np_display_text(a)); }
static size_t program_count(void) { return np_hp41_programs(a, NULL, 0); }
static size_t named(const char *name) {
  np_program_info items[64];
  size_t n = np_hp41_programs(a, items, 64), found = 0;
  for (size_t i = 0; i < n; i++) found += !strcmp(items[i].name, name);
  return found;
}
/* CAT 1 as the firmware shows it, as one text of "[LBL?X][END]..." */
static void catalog1(char *out, size_t size) {
  char last[32] = "";
  int stable = 0;
  out[0] = 0;
  shift_key(41);
  sim_key(a->sim, 72, true); run(0.1); sim_key(a->sim, 72, false);
  for (int tick = 0; tick < 3000; tick++) {
    run(0.01);
    const char *d = np_display_text(a);
    if (strcmp(d, last)) { snprintf(last, sizeof last, "%s", d); stable = 0; }
    if (++stable != 14) continue;
    char line[32];
    snprintf(line, sizeof line, "%s", last);
    size_t n = strlen(line);
    while (n && line[n - 1] == ' ') line[--n] = 0;
    snprintf(out + strlen(out), size - strlen(out), "[%s]", line);
    if (strstr(line, ".END.")) break;
  }
  key(3); key(3);
}

static const uint8_t prog_one[] = {0xc0, 0x00, 0xf2, 0x00, 'X', 0x11, 0xc0, 0x00, 0x0d};   /* LBL "X", 1, END */
static const uint8_t prog_two[] = {0xc0, 0x00, 0xf2, 0x00, 'X', 0x12, 0xc0, 0x00, 0x0d};   /* LBL "X", 2, END */
static const uint8_t prog_y[] = {0xc0, 0x00, 0xf2, 0x00, 'Y', 0x13, 0xc0, 0x00, 0x0d};     /* LBL "Y", 3, END */

static void firmware_facts(const char *calc) {
  char cat[256];
  /* Two RAW programs, the second one imported last. */
  CHECK(open_model(calc, "41cv"), "cannot open the 41CV");
  CHECK(np_hp41_import_raw_bytes(a, prog_one, sizeof prog_one) && np_hp41_import_raw_bytes(a, prog_two, sizeof prog_two),
        "the RAW import refused two programs of one name");
  CHECK(program_count() == 2 && named("X") == 2, "two programs LBL \"X\": %zu programs, %zu named X", program_count(), named("X"));
  CHECK(np_hp41_has_global_label(a, "X"), "has_global_label");
  execute("X");
  CHECK(display_number() == 2, "XEQ \"X\" with the second imported last ran %d, not 2 (display [%s])", display_number(), np_display_text(a));
  catalog1(cat, sizeof cat);
  {
    size_t listed = 0;
    for (const char *p = cat; (p = strstr(p, "LBL?X")); p += 5) listed++;
    CHECK(listed == 2, "CAT 1 lists %zu programs LBL \"X\", not 2: %s", listed, cat);
  }
  np_close(a);

  /* The other way round: the first one imported last. */
  open_model(calc, "41cv");
  np_hp41_import_raw_bytes(a, prog_two, sizeof prog_two);
  np_hp41_import_raw_bytes(a, prog_one, sizeof prog_one);
  execute("X");
  CHECK(display_number() == 1, "XEQ \"X\" with the first imported last ran %d, not 1", display_number());
  np_close(a);

  /* The keyboard: the real firmware takes the second LBL "X" without a word. */
  open_model(calc, "41cv");
  key(3);                                   /* PRGM */
  shift_key(34); text(".."); run(0.3);      /* GTO .. */
  shift_key(33); alpha("X"); text("1"); execute("END");
  shift_key(33); alpha("X"); text("2"); execute("END");
  CHECK(strstr(np_display_text(a), "REG") != NULL, "the keyboard entry of the second program ended in [%s]", np_display_text(a));
  key(3);
  CHECK(program_count() == 2 && named("X") == 2, "keyed in: %zu programs, %zu named X", program_count(), named("X"));
  execute("X");
  CHECK(display_number() == 2, "keyed in: XEQ \"X\" ran %d, not 2", display_number());
  np_close(a);
}

static void core_functions(const char *calc) {
  char names[4][8], error[160] = "";
  open_model(calc, "41cv");
  np_hp41_import_raw_bytes(a, prog_one, sizeof prog_one);
  np_hp41_import_raw_bytes(a, prog_y, sizeof prog_y);
  CHECK(np_hp41_duplicate_labels(a, prog_two, sizeof prog_two, names, 4) == 1 && !strcmp(names[0], "X"),
        "the duplicate of \"X\" is not found");
  CHECK(np_hp41_duplicate_labels(a, prog_y, sizeof prog_y, names, 4) == 1 && !strcmp(names[0], "Y"), "the duplicate of \"Y\"");
  static const uint8_t fresh[] = {0xc0, 0x00, 0xf2, 0x00, 'Z', 0x11, 0xc0, 0x00, 0x0d};
  CHECK(np_hp41_duplicate_labels(a, fresh, sizeof fresh, names, 4) == 0, "\"Z\" is not in memory");
  size_t removed = 0;
  int registers = 0;
  CHECK(np_hp41_replace_labels(a, prog_two, sizeof prog_two, true, &removed, &registers, NULL, 0, NULL, error, sizeof error) &&
        removed == 1 && registers == 2 && program_count() == 2, "a dry run: removed %zu, %d registers, %zu programs", removed, registers, program_count());
  uint8_t saved[64];
  size_t kept = 0;
  CHECK(np_hp41_replace_labels(a, prog_two, sizeof prog_two, false, &removed, &registers, saved, sizeof saved, &kept, error, sizeof error) &&
        removed == 1 && kept == sizeof prog_one && !memcmp(saved, prog_one, 6) &&   /* the END keeps its own link bytes */ program_count() == 1 && named("X") == 0 && named("Y") == 1,
        "the replace took %zu program(s), %zu kept (%02x %02x %02x %02x %02x %02x %02x %02x %02x), %zu left, X %zu, Y %zu: %s", removed, kept,
        saved[0], saved[1], saved[2], saved[3], saved[4], saved[5], saved[6], saved[7], saved[8], program_count(), named("X"), named("Y"), error);
  CHECK(np_hp41_import_raw_bytes(a, saved, kept) && named("X") == 1 && program_count() == 2, "putting the old program back");
  np_close(a);
}

/* The Program Library: the first HP-41 entry that fits a bare 41C once but not twice, and a small one. */
static void library(const char *calc, const char *manifest) {
  np_program_library *lib = np_program_library_open(manifest);
  CHECK(lib, "cannot open %s", manifest);
  if (!lib) return;
  size_t count = np_program_library_count(lib), small = count, large = count;
  open_model(calc, "41cv");
  for (size_t i = 0; i < count; i++) {
    const np_program_entry *e = np_program_library_entry(lib, i);
    if (!np_program_entry_hp41(e) || !np_program_library_offers_active(lib, i, a)) continue;
    np_program_capacity cap;
    np_program_library_capacity(lib, i, a, &cap);
    if (cap.lacking != 0) continue;
    if (small == count && e->bytes && e->bytes < 150) small = i;
  }
  CHECK(small < count, "the library has no small HP-41 program");
  static np_prog_report r;
  char names[128];
  if (small < count) {
    const np_program_entry *e = np_program_library_entry(lib, small);
    CHECK(np_program_library_duplicates(a, lib, small, names, sizeof names) == 0 && !names[0], "\"%s\" is not in a fresh 41 yet: %s", e->title, names);
    CHECK(np_program_library_load(a, lib, small, false, &r) == NP_PROG_OK, "first load of \"%s\": %s", e->title, r.message);
    size_t one = program_count();
    size_t dups = np_program_library_duplicates(a, lib, small, names, sizeof names);
    CHECK(dups >= 1 && names[0] == '"', "\"%s\" loaded: duplicates %zu [%s]", e->title, dups, names);
    /* Keep both: today's behavior. */
    CHECK(np_program_library_load_dup(a, lib, small, false, NP_DUP_KEEP_BOTH, &r) == NP_PROG_OK && program_count() == one + 1,
          "keep both: %zu programs, not %zu: %s", program_count(), one + 1, r.message);
    /* Replace: the two with that label become one at the end; other programs stay. */
    CHECK(np_hp41_import_raw_bytes(a, prog_y, sizeof prog_y), "a bystander");
    size_t before = program_count();
    CHECK(np_program_library_load_dup(a, lib, small, false, NP_DUP_REPLACE, &r) == NP_PROG_OK, "replace: %s", r.message);
    CHECK(strstr(r.message, "replaced") != NULL, "replace says so: %s", r.message);
    CHECK(program_count() == before - 1 && named("Y") == 1, "replace: %zu programs, not %zu; Y %zu", program_count(), before - 1, named("Y"));
    /* Without duplicates, replace loads as before. */
    np_close(a);
    open_model(calc, "41cv");
    CHECK(np_program_library_load_dup(a, lib, small, false, NP_DUP_REPLACE, &r) == NP_PROG_OK && program_count() == 1 &&
          !strstr(r.message, "replaced"), "replace into a fresh 41: %s", r.message);
  }
  np_close(a);

  /* A bare 41C: memory that holds the program once but not twice. Loading again is refused; replacing it fits. */
  open_model(calc, "41c");
  np_program_capacity cap;
  for (size_t i = 0; i < count; i++) {
    const np_program_entry *e = np_program_library_entry(lib, i);
    if (!np_program_entry_hp41(e) || !np_program_library_offers_active(lib, i, a)) continue;
    np_program_library_capacity(lib, i, a, &cap);
    if (cap.lacking == 0 && e->bytes > 170 && large == count) large = i;
  }
  CHECK(large < count, "the library has no HP-41 program that fills half a bare 41C");
  if (large < count) {
    const np_program_entry *e = np_program_library_entry(lib, large);
    static np_prog_report r2;
    CHECK(np_program_library_load(a, lib, large, false, &r2) == NP_PROG_OK, "a bare 41C takes \"%s\" once: %s", e->title, r2.message);
    size_t one = program_count();
    CHECK(np_program_library_load_dup(a, lib, large, false, NP_DUP_KEEP_BOTH, &r2) != NP_PROG_OK && program_count() == one,
          "a bare 41C must not take \"%s\" twice: %s", e->title, r2.message);
    CHECK(np_program_library_load_dup(a, lib, large, false, NP_DUP_REPLACE, &r2) == NP_PROG_OK && program_count() == one,
          "replacing \"%s\" on a bare 41C: %zu programs, not %zu: %s", e->title, program_count(), one, r2.message);
  }
  np_close(a);
  np_program_library_close(lib);
}

int main(int argc, char **argv) {
  if (argc < 3) return 2;
  firmware_facts(argv[1]);
  core_functions(argv[1]);
  library(argv[1], argv[2]);
  if (failures) { printf("%d failures\n", failures); return 1; }
  printf("hp41 duplicate names: ok\n");
  return 0;
}
