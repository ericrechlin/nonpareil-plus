/* SPDX-License-Identifier: GPL-2.0-or-later */
/* X in Stack and Registers while the display does not show it: stopped at a program step, running, stepping, blinking,
   VIEW, and after the paused calculator was saved and opened again. A second calculator, which ran only the steps before
   the breakpoint and shows its X at rest, says what every stack register must be. */
#include "breakpoint.h"
#include "debug_record.h"
#include "hp41_program.h"
#include "hp65_card.h"
#include "firmware.h"
#include "keymap.h"
#include "program_loader.h"
#include "program_mnemonic_catalog.h"
#include "user_registers.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

static int failures, checks;
static const char *root, *name;
#define CHECK(ok, ...) do { checks++; if (!(ok)) { failures++; printf("FAIL %s: ", name); printf(__VA_ARGS__); puts(""); } } while (0)

/* Steps as the program display shows them, separated by "/". P is PSE and S SCI 3, where the model's catalog has them;
   + is the key. A step after ! is not where a program can be cut off (a label's or branch's second half). */
typedef struct { const char *model, *firmware, *label, *store, *go; } row;
static const row rows[] = {
  {"25", 0, "", "23 01", "13 02"}, {"25c", 0, "", "23 01", "13 02"},
  {"33e", 0, "", "23 1", "13 02"}, {"33c", 0, "", "23 1", "13 02"},
  {"34c", 0, "25 13 1/", "23 1", "22 1"}, {"29c", 0, "15 13 1/", "23 1", "13 1"},
  {"19c", 0, "25 14 1/", "45 1", "14 1"}, {"38e", 0, "", "21 1", "25 7 02"},
  {"38c", 0, "", "21 1", "25 7 02"}, {"55", 0, "", "33/!1", "-02"},
  {"65", 0, "23/!11/", "33 01", "22/!11"}, {"67", 0, "31 25 01/", "33 01", "22 01"},
  {"97", 0, "21 01/", "35 01", "22 01"}, {"95c", 0, "61 63 1/", "35 1", "63 1"},
  {"10c", 0, "", "44 1", "22 02"}, {"12c", 0, "", "44 1", "43 33 02"},
  {"12c", "12c-improved", "", "44 1", "43 33 02"},
  {"11c", 0, "42 21 1/", "44 1", "22 1"}, {"15c", 0, "42 21 1/", "44 1", "22 1"},
  {"15c", "15c-ce", "42 21 1/", "44 1", "22 1"}, {"15c", "15c-192", "42 21 1/", "44 1", "22 1"},
  {"16c", 0, "43 22 1/", "44 1", "22 1"}, {"16c", "16c-plus", "43 22 1/", "44 1", "22 1"},
  {"16c", "16c-extended", "43 22 1/", "44 1", "22 1"},
  {"41c", 0, "", "", ""}, {"41cv", 0, "", "", ""}, {"41cx", 0, "", "", ""}};
/* Every other model with a stack. */
static const char *const plain[] = {"35", "45", "70", "80", "21", "22", "27", "31e", "32e", "37e", "91", "92"};

static bool is(const np_app *a, const char *model) { return !strcmp(a->kml->model, model); }
static bool hp41(const np_app *a) { return !strncmp(a->kml->model, "41", 2); }
static int legend(np_app *a, const char *text) {
  const np_keymap_layout *l = np_keymap_find(a->kml->model);
  for (unsigned i = 0; i < l->count; i++)
    if (!strcmp(l->keys[i].legend, text)) return l->keys[i].code;
  return 0;
}
static bool keys(np_app *a, const char *text) {
  char script[256];
  static np_script_report r;
  snprintf(script, sizeof script, "model: %s\nkeys: %s\n", a->kml->model, text);
  return np_script_run(a, script, &r) == NP_PROG_OK;
}
static np_app *open_model(const char *model, const char *firmware) {
  char path[1024];
  snprintf(path, sizeof path, "%s/%s%s/%s.kml", root, model, strcmp(model, "95c") ? "" : "-adaptive", model);
  np_app *a = np_open(path);
  if (a && firmware && !np_firmware_select(a, firmware)) { np_close(a); a = NULL; }
  if (!a) { CHECK(false, "cannot open %s", path); return NULL; }
  sim_advance(a->sim, 300000);
  if (hp41(a)) keys(a, "1");
  return a;
}
static void field(np_app *a, const char *label, char out[80]) {
  char *all = np_register_fields(a), want[32];
  snprintf(want, sizeof want, "\nS\t%s\t", label);
  char *at = all ? strstr(all, want) : NULL;
  strcpy(out, "(no row)");
  if (at) { at += strlen(want); snprintf(out, 80, "%.*s", (int)strcspn(at, "\n"), at); }
  free(all);
}
/* T, Z, Y, X and Last X. */
static void stack(np_app *a, char out[512]) {
  static const char *const labels[] = {"T", "Z", "Y", "X", "Last X"};
  *out = 0;
  for (int i = 0; i < 5; i++) {
    char value[80];
    field(a, labels[i], value);
    snprintf(out + strlen(out), 512 - strlen(out), "%s=%s; ", labels[i], value);
  }
}
static void lcd(np_app *a, char out[80]) {
  const char *p = np_display_text(a);
  while (*p == ' ') p++;
  snprintf(out, 80, "%s", p);
  for (size_t n = strlen(out); n && out[n - 1] == ' ';) out[--n] = 0;
}
static double number(const char *text) {
  char plain_text[90], *q = plain_text;
  if (*text == '-') *q++ = *text++;
  for (bool exponent = false; *text; text++) {
    if (*text == ',') continue;
    if (!exponent && (*text == ' ' || *text == '-')) { exponent = true; *q++ = 'e'; }
    if (*text != ' ') *q++ = *text;
  }
  *q = 0;
  return strtod(plain_text, NULL);
}
static bool catalog(const char *model, const char *mnemonic, char *out) {
  size_t n = np_progmem_mnemonic_catalog_count(model);
  *out = 0;
  for (size_t i = 0; i < n; i++) {
    np_progmem_step s = {0};
    if (!np_progmem_mnemonic_catalog_step(model, i, &s) || !strstr(s.mnemonic, mnemonic)) continue;
    for (int k = 0; k < s.count; k++) { strcat(out, k ? " " : ""); strcat(out, s.code[k]); }
    return true;
  }
  return false;
}

enum { MAX_STEPS = 24 };
typedef struct { char code[MAX_STEPS][24]; bool whole[MAX_STEPS]; int count; } listing;
static void steps_of(const row *r, bool scientific, listing *p) {
  char all[256];
  bool hp65 = !strcmp(r->model, "65");
  snprintf(all, sizeof all, "%s/%s%s1/2/+/%s/P/%s", scientific ? "S" : "D", scientific && hp65 ? "!3/" : "", r->label, r->store, r->go);
  p->count = 0;
  for (char *t = strtok(all, "/"); t; t = strtok(NULL, "/")) {
    char *out = p->code[p->count];
    bool whole = *t != '!';
    t += !whole;
    if (*t == 'P') { if (!catalog(r->model, "PSE", out) && !catalog(r->model, "PAUSE", out)) continue; }
    /* The first step sets the display, so that a branch by number goes to 2 in every listing. Without SCI it is ENTER. */
    else if (*t == 'S' && catalog(r->model, "SCI 3", out)) {}
    else if (*t == 'S' && !strcmp(r->model, "65")) strcpy(out, "21");
    else if (*t == 'S' || *t == 'D' || *t == '+') {
      const np_keymap_layout *l = np_keymap_find(r->model);
      const char *want = *t == '+' ? "+" : "ENTER";
      for (unsigned i = 0; i < l->count; i++)
        if (!strncmp(l->keys[i].legend, want, strlen(want))) { snprintf(out, 24, "%d", l->keys[i].code); break; }
    }
    else if (strlen(t) == 1) snprintf(out, 24, "%02d", atoi(t));
    else snprintf(out, 24, "%s", t);
    p->whole[p->count++] = whole;
  }
}
/* The first `count` steps of the program, then R/S; all of it when count is 0. */
static bool load(np_app *a, const listing *p, int count) {
  static np_program program;
  static np_prog_report report;
  char text[1024], error[200];
  const char *slot = is(a, "95c") ? "A-" : "";
  size_t used = (size_t)snprintf(text, sizeof text, "model: %s\n", a->kml->model);
  for (int i = 0; i < (count ? count : p->count); i++)
    used += (size_t)snprintf(text + used, sizeof text - used, "%s%03d  k  %s\n", slot, i + 1, p->code[i]);
  if (count) snprintf(text + used, sizeof text - used, "%s%03d  k  %d\n", slot, count + 1, legend(a, "R/S"));
  if (!np_program_parse(text, &program, error, sizeof error)) { CHECK(false, "%s", error); return false; }
  bool ok = (is(a, "65") ? np_hp65_load_program(a, &program, &report) : np_program_load(a, &program, NULL, &report)) == NP_PROG_OK;
  CHECK(ok, "load: %s\n%s", report.message, text);
  const char *top = is(a, "15c") ? "GTO CHS 0 0 0" : is(a, "11c") ? "GTO . 0 0 0" : is(a, "16c") ? "GTO #48 0 0 0" : NULL;
  if (top) keys(a, top);
  return ok;
}
static void settle(np_app *a) { for (int i = 0; i < 600 && sim_running(a->sim); i++) sim_advance(a->sim, 1000); }

/* Save, open in a second calculator, compare the panel and the copied text. */
static void reload(np_app *a, const row *r, const char *where) {
  char before[512], after[512];
  stack(a, before);
  char *copy = np_register_clipboard(a);
  CHECK(np_state_save(a, "paused-x.nst"), "save");
  np_app *b = open_model(r->model, r->firmware);
  if (!b) { free(copy); return; }
  sim_stop(b->sim);
  CHECK(np_state_restore(b, "paused-x.nst") && !sim_running(b->sim), "%s: open the saved state, paused", where);
  stack(b, after);
  CHECK(!strcmp(before, after), "%s: before saving %s after opening %s", where, before, after);
  char *again = np_register_clipboard(b), x[80], line[120];
  CHECK(copy && again && !strcmp(copy, again), "%s: Copy after opening", where);
  field(b, "X", x);
  snprintf(line, sizeof line, "  X            %s\r\n", x);
  CHECK(again && strstr(again, line), "%s: Copy has X %s", where, x);
  free(copy);
  free(again);
  np_close(b);
  remove("paused-x.nst");
}

static void programmed(const row *r, bool scientific) {
  listing p;
  steps_of(r, scientific, &p);
  np_app *a = open_model(r->model, r->firmware);
  if (!a) return;
  sim_debug_record *record = sim_program_open(a->sim);
  record->program_view = true;
  if (!load(a, &p, 0)) { np_close(a); return; }
  const char *start = "7 ENTER 1 0 0";
  keys(a, start);
  sim_program_position at = {0, 1};
  for (int i = 1; i <= p.count; i++) sim_program_cycle(a->sim, (sim_program_position){0, (unsigned)i});
  np_program_debug_execute(a, SIM_PROGRAM_RUN, at);
  int stopped[MAX_STEPS + 1] = {0};
  bool hex = !strcmp(r->model, "16c");
  double base = 100;
  for (int i = 0; i < 5 * p.count; i++) {
    settle(a);
    char seen[512], x[80], where[64], shown[80];
    int n = (int)record->current_step.number;
    if (sim_running(a->sim) || n < 1 || n > p.count) { CHECK(false, "did not stop (step %d)", n); break; }
    stack(a, seen);
    field(a, "X", x);
    lcd(a, shown);
    snprintf(where, sizeof where, "step %d (%s)%s, display [%s]", n, p.code[n - 1], scientific ? " SCI" : "", shown);
    CHECK(*x && strcmp(x, "Unavailable"), "%s: X is [%s]", where, x);
    /* by hand, in every round */
    int one = 1;
    while (strcmp(p.code[one], "01")) one++;
    double want = n <= one + 1 ? base : n == one + 2 ? 1 : n == one + 3 ? 12 : base + 12;
    if (hex) { char *end; double v = (double)strtoull(x, &end, 16), w = want; if (w >= 100) w = 256 + 18 * ((w - 100) / 12); if (w == 12) w = 18; CHECK(v == w, "%s: X is [%s], not %g", where, x, w); }
    else CHECK(number(x) == want, "%s: X is [%s], not %g", where, x, want);
    if (n == p.count) base += 12;
    if (!stopped[n]++) {
      reload(a, r, where);
      /* the same steps, ended by R/S, or before any step the number at rest */
      if (n > 1 && p.whole[n - 1]) {
        np_app *b = open_model(r->model, r->firmware);
        if (b && load(b, &p, n - 1)) {
          char rest[512], display[80], idle[80];
          keys(b, start);
          np_program_debug_execute(b, SIM_PROGRAM_RUN, at);
          sim_advance(b->sim, 400000);
          stack(b, rest);
          lcd(b, display);
          field(b, "X", idle);
          CHECK(!strcmp(rest, seen), "%s: %s but at rest %s", where, seen, rest);
          CHECK(!strcmp(idle, display), "%s: at rest X [%s] display [%s]", where, idle, display);
        }
        np_close(b);
      }
    }
    np_program_debug_execute(a, SIM_PROGRAM_RUN, at);
  }
  for (int n = 1; n <= p.count; n++) CHECK(stopped[n], "never stopped at step %d (%s)", n, p.code[n - 1]);
  /* running: a value the program has, or none, never an empty field */
  if (!scientific && !hex) {
    settle(a);
    record->program_disabled = true;
    int wrong = 0, blank = 0, none = 0, caught = 0;
    char example[200] = "";
    np_program_debug_execute(a, SIM_PROGRAM_RUN, at);
    for (int i = 0; i < 400; i++) {
      sim_advance(a->sim, 97);
      char x[80], shown[80];
      field(a, "X", x);
      lcd(a, shown);
      if (!*x) blank++;
      else if (!strcmp(x, "Unavailable")) none++;
      else {
        double v = number(x), rounds = (v - 100) / 12;
        if (v == 1 || v == 12 || (rounds >= 0 && rounds == (int)rounds)) continue;
        /* An LED display can be caught between two digits. */
        if (!strcmp(x, shown)) caught++;
        else if (!wrong++) { addr_t pc = 0; np_debug_pc(a, &pc); snprintf(example, sizeof example, "X [%s] display [%s] at %04x", x, shown, pc); }
      }
    }
    printf("%-13s running: 400 looks, %d empty, %d Unavailable, %d other numbers, %d half shown %s\n", name, blank, none, wrong, caught, example);
    CHECK(!blank && !wrong && caught < 12, "running: %d empty, %d wrong, %s", blank, wrong, example);
  }
  np_close(a);
  /* the calculator's own SST, at rest */
  a = open_model(r->model, r->firmware);
  if (a && load(a, &p, 0)) {
    sim_program_open(a->sim)->program_view = true;
    keys(a, start);
    for (int i = 0; i < p.count; i++) {
      np_program_debug_execute(a, SIM_PROGRAM_INTO, at);
      sim_advance(a->sim, 250000);
      char x[80], shown[80];
      field(a, "X", x);
      lcd(a, shown);
      CHECK(!strcmp(x, shown), "SST %d: X [%s] display [%s]", i + 1, x, shown);
    }
  }
  np_close(a);
  /* Set, at a breakpoint: the next step works with the new X */
  a = open_model(r->model, r->firmware);
  if (a && load(a, &p, 0)) {
    int one = 1;
    while (strcmp(p.code[one], "01")) one++;
    sim_program_position plus = {0, (unsigned)one + 3}, next = {0, (unsigned)one + 4};
    sim_program_open(a->sim)->program_view = true;
    keys(a, start);
    sim_program_cycle(a->sim, plus);
    np_program_debug_execute(a, SIM_PROGRAM_RUN, at);
    settle(a);
    char message[200] = "", x[80];
    bool set = np_register_set(a, 'S', "X", "50", message, sizeof message);
    field(a, "X", x);
    printf("%-13s Set at a breakpoint: %s %s X [%s]\n", name, set ? "done" : "refused", message, x);
    CHECK(set || is(a, "55"), "Set at a breakpoint: %s", message); /* the 55 is still typing 12 */
    if (set) {
      CHECK(number(x) == 50, "X after Set [%s]", x);
      sim_program_cycle(a->sim, next);
      np_program_debug_execute(a, SIM_PROGRAM_RUN, at);
      settle(a);
      field(a, "X", x);
      CHECK(number(x) == 150, "50 + 100 after Set: [%s]", x);
    }
  }
  np_close(a);
}

/* HP-41: LBL "TST", LBL 01, 12, +, STO 01, PSE, VIEW Z, 3, *, GTO 01. */
static void hp41_program(const row *r, bool scientific) {
  static const uint8_t body[] = {0xc0, 0, 0xf4, 0, 'T', 'S', 'T', 2, 0x11, 0x12, 0x40, 0x31, 0x89, 0x98, 1, 0x74, 0x13, 0x42, 0xb2, 0};
  static const int ends[] = {7, 8, 10, 11, 12, 13, 15, 16, 17, 18, 20};
  static const double x[] = {100, 100, 100, 12, 112, 112, 112, 112, 0, 3, 0};
  uint8_t code[64];
  np_app *a = open_model(r->model, NULL);
  if (!a) return;
  if (scientific) keys(a, "shift #73 3");
  memcpy(code, body, sizeof body);
  memcpy(code + sizeof body, (uint8_t[]){0xc0, 0, 0x0d}, 3);
  CHECK(np_hp41_import_raw_bytes(a, code, sizeof body + 3), "import");
  sim_debug_record *record = sim_program_open(a->sim);
  record->program_view = true;
  keys(a, "7 7 ENTER 5 5 ENTER 1 0 0");
  sim_program_position at = {0, 1};
  sim_program_cycle(a->sim, at);
  char script[80];
  snprintf(script, sizeof script, "model: %s\nxeq: TST\n", r->model);
  np_script_run(a, script, NULL);
  for (int n = 1; n <= 11; n++) {
    settle(a);
    char seen[512], value[80], shown[80], where[128];
    field(a, "X", value);
    stack(a, seen);
    lcd(a, shown);
    snprintf(where, sizeof where, "step %d, display [%s]", n, shown);
    CHECK(!sim_running(a->sim) && (int)record->current_step.number == n, "%s: stopped at %u", where, record->current_step.number);
    if (x[n - 1]) CHECK(number(value) == x[n - 1], "%s: X is [%s], not %g", where, value, x[n - 1]);
    reload(a, r, where);
    if (n > 1) {
      np_app *b = open_model(r->model, NULL);
      if (scientific) keys(b, "shift #73 3");
      int end = ends[n - 2];
      memcpy(code, body, (size_t)end);
      memcpy(code + end, (uint8_t[]){0x84, 0xc0, 0, 0x0d}, 4);
      CHECK(np_hp41_import_raw_bytes(b, code, (size_t)end + 4), "import");
      keys(b, "7 7 ENTER 5 5 ENTER 1 0 0");
      np_script_run(b, script, NULL);
      sim_advance(b->sim, 400000);
      char rest[512];
      stack(b, rest);
      CHECK(!strcmp(rest, seen), "%s: %s but at rest %s", where, seen, rest);
      /* take a message off the display: then it shows X */
      if (n > 7) keys(b, "#44");
      char display[80], idle[80];
      lcd(b, display);
      field(b, "X", idle);
      CHECK(!strcmp(idle, display), "%s: at rest X [%s] display [%s]", where, idle, display);
      np_close(b);
    }
    np_program_debug_execute(a, SIM_PROGRAM_INTO, at);
  }
  np_close(a);
}

/* The greatest common divisor by repeated subtraction, stopped where X is compared with 0. */
static void divisor_15c(void) {
  static const char *const codes[] = {"44 25", "33", "42 21 0", "36", "45 10 25", "43 44", "45 20 25", "30", "43 20", "22 1",
                                      "42 4 25", "22 0", "42 21 1", "42 4 25", "43 32"};
  static const double want[] = {21, 14, 7, 0};
  static const row r = {"15c", 0, 0, 0, 0};
  listing p = {.count = 15};
  for (int i = 0; i < 15; i++) strcpy(p.code[i], codes[i]);
  np_app *a = open_model("15c", NULL);
  if (!a || !load(a, &p, 0)) { np_close(a); return; }
  keys(a, "9 1 ENTER 3 5");
  sim_program_position at = {0, 9};
  sim_program_open(a->sim);
  sim_program_cycle(a->sim, at);
  int dark = 0;
  for (int i = 0; i < 4; i++) {
    np_program_debug_execute(a, SIM_PROGRAM_RUN, at);
    settle(a);
    char x[80], shown[80];
    field(a, "X", x);
    lcd(a, shown);
    dark += !*shown;
    printf("%-13s 009 X=0?  display [%-7s]  X [%s]\n", name, shown, x);
    CHECK(!sim_running(a->sim) && *x && number(x) == want[i], "stop %d: X [%s] display [%s], not %g", i + 1, x, shown, want[i]);
    reload(a, &r, "009");
  }
  CHECK(dark, "the display was never dark: this proves nothing");
  np_close(a);
}

/* What is typed, a result, an error and its blinking, on every model. */
static void at_rest(const char *model) {
  np_app *a = open_model(model, NULL);
  if (!a) return;
  static const char *const typed[] = {"7", "ENTER", ".", "0", "5", "CHS", "+", "1 . 2 3 4 5 6 7 8 9 1", "CHS", "ENTER", "1 . 2", "EEX", "3", "CHS",
                                      "ENTER", "3", "\xc3\xb7", "9 9 9 9 9", "\xc3\x97", "\xc3\x97", "0"};
  for (size_t i = 0; i < sizeof typed / sizeof *typed; i++) {
    if (!keys(a, typed[i])) continue;
    char x[80], shown[80];
    field(a, "X", x);
    lcd(a, shown);
    for (int k = 0; k < 40 && !*shown; k++) { /* the printing ones are dark while they print */
      sim_advance(a->sim, 50000);
      field(a, "X", x);
      lcd(a, shown);
    }
    if (!strcmp(shown, "._")) strcpy(shown, "0.0000");
    CHECK(!strcmp(x, shown), "key %s: X [%s] display [%s]", typed[i], x, shown);
  }
  int divide = legend(a, "\xc3\xb7");
  if (!divide) divide = !strcmp(model, "10c") || !strcmp(model, "12c") ? 10 : 0;
  if (divide) {
    char first[80] = "", x[80], shown[80];
    int other = 0;
    sim_key(a->sim, divide, true);
    sim_advance(a->sim, 1200);
    sim_key(a->sim, divide, false);
    sim_advance(a->sim, 9000);
    for (int i = 0; i < 40; i++) {
      sim_advance(a->sim, 317);
      field(a, "X", x);
      lcd(a, shown);
      CHECK(*x, "after an error X is empty, display [%s]", shown);
      if (!*first) strcpy(first, x);
      if (strcmp(first, x) && !other++) printf("%-13s look %d: X [%s] then [%s], display [%s]\n", name, i, first, x, shown);
    }
    printf("%-13s error: X [%s], other values %d of 40\n", name, first, other);
    CHECK(!other, "X changes while the error blinks, last [%s], display [%s]", x, shown);
  }
  np_close(a);
}

int main(int argc, char **argv) {
  if (argc < 2) return 2;
  setvbuf(stdout, NULL, _IOLBF, 0);
  root = argv[1];
  const char *only = argc > 2 ? argv[2] : NULL;
  for (size_t i = 0; i < sizeof rows / sizeof *rows; i++) {
    const row *r = rows + i;
    name = r->firmware ? r->firmware : r->model;
    if (only && strcmp(only, name)) continue;
    int before = failures;
    for (int scientific = 0; scientific < 2; scientific++) {
      if (!strncmp(r->model, "41", 2)) hp41_program(r, scientific);
      else programmed(r, scientific);
    }
    if (!r->firmware) at_rest(r->model);
    if (!strcmp(name, "15c")) divisor_15c();
    printf("%-13s %s\n", name, failures == before ? "PASS" : "FAIL");
  }
  for (size_t i = 0; i < sizeof plain / sizeof *plain; i++) {
    name = plain[i];
    if (only && strcmp(only, name)) continue;
    int before = failures;
    at_rest(name);
    printf("%-13s %s\n", name, failures == before ? "PASS" : "FAIL");
  }
  printf("%d checks, %d failures\n", checks, failures);
  return failures || !checks;
}
