/* SPDX-License-Identifier: GPL-2.0-or-later */
/* The Program Debugger's Into, Over, Out and To cursor stop at the steps they should, whatever the steps do. What the
   calculator does is recorded first, with a breakpoint on every step: Into has to stop at the same steps, at the same
   processor cycle and with the same X. Every program is: 2, call the subroutine, 3, R/S, and the subroutine is label, 4,
   the instruction under test, 6, return. Models without a visible return stack have 2, ENTER, 4, the instruction, 6, R/S.
   Usage: test FACEPLATES MODEL [FIRMWARE|-] [all]; "all" goes through every instruction of the model. */
#include "breakpoint.h"
#include "debug_record.h"
#include "firmware.h"
#include "hp41_program.h"
#include "hp65_card.h"
#include "keymap.h"
#include "program_loader.h"
#include "program_mnemonic_catalog.h"
#include "user_registers.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

static int failures, checks;
#define CHECK(ok, ...) do { checks++; if (!(ok)) { failures++; printf("FAIL %s, %s: ", model, tested); printf(__VA_ARGS__); puts(""); } } while (0)

typedef struct { const char *model, *call, *label, *ret, *top; } row;
/* A / parts two steps: the HP-65 keeps LBL and its letter in two. */
static const row rows[] = {
  {"11c", "32 1", "42 21 1", "43 32", "GTO . 0 0 0"}, {"15c", "32 1", "42 21 1", "43 32", "GTO CHS 0 0 0"},
  {"16c", "21 1", "43 22 1", "43 21", "GTO #48 0 0 0"}, {"34c", "13 1", "25 13 1", "25 12", 0},
  {"33e", "12 05", "05", "15 12", 0}, {"33c", "12 05", "05", "15 12", 0}, {"29c", "12 1", "15 13 1", "15 12", 0},
  {"19c", "13 1", "25 14 1", "25 13", 0}, {"97", "23 1", "21 1", "24", 0}, {"67", "31 22 01", "31 25 01", "35 22", 0},
  {"95c", "53 1", "61 63 1", "61 53", 0}, {"65", "11", "23/11", "24", 0}, {"25", 0, 0, 0, 0}, {"25c", 0, 0, 0, 0},
  {"55", 0, 0, 0, 0}, {"38c", 0, 0, 0, 0}, {"38e", 0, 0, 0, 0}, {"10c", 0, 0, 0, 0}, {"12c", 0, 0, 0, 0},
  {"41c", "", "", "", 0}, {"41cv", "", "", "", 0}, {"41cx", "", "", "", 0}};

static const char *model;
static char tested[96];
static char state[80];
static const row *fixture;
static np_app *a;
static sim_debug_record *r;
static unsigned slot; /* the HP-95C's program A and the HP-41's first are 0 */
static const char *digit; /* what is in X before the instruction */
static int count, at_call, at_tested, at_six, at_return; /* step numbers */

/* The HP-65's steps as its cards have them: a prefix is a step of its own. */
static const char *const codes_65[] = {
  "00", "01", "02", "03", "04", "05", "06", "07", "08", "09", "11", "12", "13", "14", "15", "21/02", "21/03",
  "21/04", "21/06", "21/09", "21/83/00", "21/83/01", "21/83/02", "21/83/04", "22/00", "22/01", "22/02", "22/03",
  "22/04", "22/05", "22/06", "22/09", "22/11", "22/14", "22/15", "24", "31/01", "31/02", "31/03", "31/04", "31/05",
  "31/06", "31/07", "31/08", "31/09", "31/42", "31/43", "31/51", "31/61", "31/71", "31/81", "31/83", "32/01",
  "32/02", "32/03", "32/04", "32/05", "32/06", "32/07", "32/08", "32/09", "32/51", "32/61", "32/71", "32/81",
  "32/83", "33 01", "33 02", "33 03", "33 04", "33 05", "33 06", "33 07", "33 08", "33/09", "33/51/01", "33/51/02",
  "33/61/01", "33/61/02", "33/61/03", "33/61/04", "33/61/05", "33/61/06", "33/61/07", "33/61/08", "33/71/01",
  "33/71/04", "33/71/05", "33/81/04", "33/81/05", "34 01", "34 02", "34 03", "34 04", "34 05", "34 06", "34 07",
  "34 08", "34/09", "35 00", "35 01", "35 07", "35 08", "35 09", "35 21", "35 22", "35 23", "35 24", "41", "42",
  "43", "44", "51", "61", "71", "81", "83", "84",
};
#include "../native/program_commands_95c.inc"

enum { STOPS = 40 };
typedef struct { unsigned step; uint64_t cycle; char x[80]; } stop;
typedef struct { stop s[STOPS]; int n; bool ended; } trace;

static int legend(const char *text) {
  const np_keymap_layout *l = np_keymap_find(model);
  for (unsigned i = 0; i < l->count; i++)
    if (!strncmp(l->keys[i].legend, text, strlen(text))) return l->keys[i].code;
  return 0;
}
static bool keys(const char *text) {
  char script[200];
  static np_script_report report;
  snprintf(script, sizeof script, "model: %s\n%s\n", model, text);
  return np_script_run(a, script, &report) == NP_PROG_OK;
}
static sim_program_position step(int n) { return (sim_program_position){slot, (unsigned)n}; }

static bool load(const char *codes) {
  static np_program p;
  static np_prog_report report;
  char all[256], text[1024], error[160];
  if (fixture->call) {
    snprintf(all, sizeof all, "02/%s/03/%d/%s/%s/%s/06/%s", fixture->call, legend("R/S"), fixture->label, digit, codes, fixture->ret);
    at_call = 2;
    at_tested = strchr(fixture->label, '/') ? 8 : 7;
  } else {
    snprintf(all, sizeof all, "02/%d/%s/%s/06/%d", legend("ENTER"), digit, codes, legend("R/S"));
    at_call = 0;
    at_tested = 4;
  }
  size_t used = (size_t)snprintf(text, sizeof text, "model: %s\n", model);
  count = 0;
  for (char *t = strtok(all, "/"); t; t = strtok(NULL, "/"))
    used += (size_t)snprintf(text + used, sizeof text - used, "%s%03d  k  %s\n", !strcmp(model, "95c") ? "A-" : "", ++count, t);
  at_six = count - 1;
  at_return = count;
  if (!np_program_parse(text, &p, error, sizeof error)) return false;
  if ((!strcmp(model, "65") ? np_hp65_load_program(a, &p, &report) : np_program_load(a, &p, NULL, &report)) != NP_PROG_OK) return false;
  if (fixture->top) {
    char line[64];
    snprintf(line, sizeof line, "keys: %s", fixture->top);
    keys(line);
  }
  return true;
}
static bool load_41(const uint8_t *code, size_t length) {
  uint8_t raw[64] = {0xc0, 0, 0xf4, 0, 'T', 'S', 'T', 0x12, 0xe0, 0, 1, 0x13, 0x84, 0x02, (uint8_t)(0x10 + atoi(digit))};
  size_t n = 15;
  memcpy(raw + n, code, length);
  n += length;
  memcpy(raw + n, (uint8_t[]){0x16, 0x85, 0xc0, 0, 0x0d}, 5);
  at_call = 3; at_tested = 8; at_six = 9; at_return = count = 10;
  keys("keys: 1");
  return np_hp41_import_raw_bytes(a, raw, n + 5);
}

static void field_x(char out[80]) {
  char *all = np_register_fields(a), *p = all ? strstr(all, "\nS\tX\t") : NULL;
  strcpy(out, "?");
  if (p) { p += 5; snprintf(out, 80, "%.*s", (int)strcspn(p, "\n"), p); }
  free(all);
}
/* Stopped at a step, or at rest since the program ended. */
static bool wait_stop(stop *s) {
  for (int i = 0, rest = 0; i < 4000 && sim_running(a->sim) && rest < 60; i++) {
    sim_advance(a->sim, 1000);
    rest = r->program_executing || sim_in_pse(a->sim) ? 0 : rest + 1;
  }
  if (sim_running(a->sim)) return false;
  s->step = r->current_step.program == slot ? r->current_step.number : 1000 + r->current_step.number;
  s->cycle = sim_get_cycle_count(a->sim);
  field_x(s->x);
  return true;
}
static void breakpoints(bool on) {
  /* The HP-65 goes on to step 100 when a test skips the return. */
  for (int n = 1; n <= (strcmp(model, "65") ? count : 100); n++)
    if ((sim_program_breakpoint(a->sim, step(n)) == 1) != on) sim_program_cycle(a->sim, step(n));
}
/* From the saved state to the first step, stopped there. */
static bool begin(stop *s) {
  if (!np_state_restore(a, state)) return false;
  sim_start(a->sim);
  r = sim_program_open(a->sim);
  r->program_view = true;
  breakpoints(true);
  if (!strncmp(model, "41", 2)) keys("xeq: TST");
  else np_program_debug_execute(a, SIM_PROGRAM_RUN, step(1));
  if (!wait_stop(s)) return false;
  s->cycle = 0;
  return true;
}
static void collect(trace *t, sim_program_command command, bool every, int limit) {
  uint64_t start = sim_get_cycle_count(a->sim);
  breakpoints(every);
  for (t->ended = false; t->n < STOPS && t->n < limit; t->n++) {
    np_program_debug_execute(a, command, step(1));
    if (!wait_stop(&t->s[t->n])) { t->ended = true; return; }
    t->s[t->n].cycle -= start;
  }
}
static bool same(const stop *x, const stop *y) { return x->step == y->step && x->cycle == y->cycle && !strcmp(x->x, y->x); }
static void show(const char *what, const trace *t) {
  printf("     %s:", what);
  for (int i = 0; i < t->n; i++) printf(" %u[%s]@%llu", t->s[i].step, t->s[i].x, (unsigned long long)t->s[i].cycle);
  puts(t->ended ? " end" : "");
}
static int find(const trace *t, int from, int number) {
  for (int i = from; i < t->n; i++)
    if (t->s[i].step == (unsigned)number) return i;
  return -1;
}
/* One command that leads from stop `from` of the recorded run to stop `to`, or to the end when to is -1. */
static void jump(const char *what, const trace *real, int from, int to, sim_program_command command, int target) {
  stop s;
  if (from < 0 || !begin(&s)) return;
  uint64_t start = sim_get_cycle_count(a->sim);
  for (int i = 0; i < from; i++) {
    np_program_debug_execute(a, SIM_PROGRAM_RUN, step(1));
    wait_stop(&s);
  }
  breakpoints(false);
  bool accepted = np_program_debug_execute(a, command, step(target)), halted = accepted && wait_stop(&s);
  s.cycle -= start;
  if (to < 0) CHECK(accepted && !halted, "%s stopped at step %u, not at the end of the program", what, s.step);
  else CHECK(halted && same(&s, &real->s[to]), "%s from step %u: %s %u [%s], not %u [%s]", what, real->s[from].step,
             halted ? "at" : "ran on, last seen", halted ? s.step : r->current_step.number, halted ? s.x : "", real->s[to].step, real->s[to].x);
}

static bool sst_calls(void) {
  static const char *const models[] = {"19c", "29c", "33c", "33e", "65", "67", "95c", "97"};
  for (size_t i = 0; i < sizeof models / sizeof *models; i++)
    if (!strcmp(model, models[i])) return true;
  return false;
}

static void examine(void) {
  static trace real, into, over;
  if (!np_state_save(a, state)) { CHECK(false, "save"); return; }
  real = into = over = (trace){0};
  if (!begin(&real.s[0])) { CHECK(false, "the program does not start"); return; }
  real.n = 1;
  collect(&real, SIM_PROGRAM_RUN, true, STOPS);
  CHECK(find(&real, 0, at_tested) >= 0, "the instruction is never reached");
  begin(&into.s[0]);
  into.n = 1;
  collect(&into, SIM_PROGRAM_INTO, false, real.n);
  bool equal = into.n == real.n;
  for (int i = 0; equal && i < real.n; i++) equal = same(&into.s[i], &real.s[i]);
  CHECK(equal, "Into stops elsewhere");
  if (!equal) { show("breakpoints", &real); show("Into", &into); }
  /* At rest Into presses SST, which carries out one step. A subroutine that SST goes into itself, and flag 3, which a
   * digit from SST sets, are the calculator's own. */
  if (strncmp(model, "41", 2) && !strstr(tested, "SOLVE") && !strstr(tested, "INTEGRATE") && !strstr(tested, "GSB") &&
      !strstr(tested, "F3?") && np_state_restore(a, state)) {
    sim_start(a->sim);
    r = sim_program_open(a->sim);
    r->program_view = true;
    breakpoints(false);
    int last = find(&real, 0, at_tested);
    for (int i = 0, next; i <= last && i + 1 < real.n; i = next) {
      stop s;
      np_program_debug_execute(a, SIM_PROGRAM_INTO, step(1));
      CHECK(!wait_stop(&s), "Into at rest: stopped as if it ran");
      next = i + 1;
      if (sst_calls() && real.s[i].step == (unsigned)at_call) {
        /* These models' SST carries out the whole subroutine. */
        next = find(&real, i, at_call + 1);
        if (next < 0 || real.s[next - 1].step != (unsigned)at_return) break;
      }
      unsigned done = real.s[next - 1].step;
      CHECK(r->current_step.number == done, "Into at rest: step %u, not %u", r->current_step.number, done);
      char x[80];
      field_x(x);
      /* The HP-55 shows the step that comes next. A number that is still being keyed in has no fixed places yet. */
      const char *right = real.s[strcmp(model, "55") ? next : next - 1].x;
      CHECK(!strcmp(x, right) || (*x && atof(x) == atof(right)), "Into at rest: X at step %u is %s, not %s", done, x, right);
    }
  }
  /* A loop has no end to go to. */
  if (!real.ended) return;
  int before = find(&real, 0, at_tested), six = find(&real, before < 0 ? 0 : before, at_six);
  if (six >= 0) jump("To cursor", &real, 0, six, SIM_PROGRAM_CURSOR, at_six);
  if (before >= 0 && six == before + 1 && !strstr(tested, "GSB")) jump("Over", &real, before, six, SIM_PROGRAM_OVER, 1);
  /* An error, R/S or a jump out of the subroutine leaves no return to look for. */
  int back = six < 0 || !at_call ? -1 : find(&real, six, at_call + 1);
  if (back == six + 2) {
    jump("Out", &real, before, back, SIM_PROGRAM_OUT, 1);
    jump("Over the call", &real, find(&real, 0, at_call), back, SIM_PROGRAM_OVER, 1);
  }
}
static bool start(const char *root, const char *firmware) {
  char path[1024];
  snprintf(path, sizeof path, "%s/%s%s/%s.kml", root, model, strcmp(model, "95c") ? "" : "-adaptive", model);
  a = np_open(path);
  if (!a || (firmware && !np_firmware_select(a, firmware))) return false;
  sim_advance(a->sim, 300000);
  return true;
}

/* Tests, branches, pauses, stops, storage arithmetic, arithmetic, functions that take long, and errors: two of a kind. */
static bool chosen(const char *name, bool first) {
  static const char *const parts[] = {
    "PSE", "PAUSE", "R/S", "GTO 1", "GTO 01", "RTN", "RAN", "STO +", "STO+", "STO \xe2\x88\x92", "STO \xc3\x97", "STO \xc3\xb7", "STO 1",
    "x=0", "X=0", "x\xe2\x89\xa4y", "X<=Y", "DSZ", "ISG", "DSE", "sin", "SIN", "LN", "ln", "\xe2\x88\x9ax", "1/x", "y\xcb\xa3", "+",
    "\xe2\x88\x92", "\xc3\x97", "\xc3\xb7", "n!", "x!", "SOLVE", "INTEGRATE", "PRINT", "CHS"};
  static int seen[sizeof parts / sizeof *parts];
  if (first) memset(seen, 0, sizeof seen);
  for (size_t i = 0; i < sizeof parts / sizeof *parts; i++)
    if (strstr(name, parts[i])) return seen[i]++ < 2;
  return false;
}
int main(int argc, char **argv) {
  if (argc < 3) return 2;
  setvbuf(stdout, NULL, _IOLBF, 0);
  model = argv[2];
  const char *firmware = argc > 3 && strcmp(argv[3], "-") ? argv[3] : NULL;
  bool all = argc > 4;
  for (size_t i = 0; i < sizeof rows / sizeof *rows; i++)
    if (!strcmp(rows[i].model, model)) fixture = rows + i;
  if (!fixture) return 2;
  snprintf(state, sizeof state, "step-through-%.20s-%.40s.nst", model, firmware ? firmware : "");
  bool hp41 = !strncmp(model, "41", 2), hp65 = !strcmp(model, "65"), hp95 = !strcmp(model, "95c");
  size_t n = hp41 ? 0x90 : hp65 ? sizeof codes_65 / sizeof *codes_65 : hp95 ? sizeof hp95c_commands / sizeof *hp95c_commands :
             np_progmem_mnemonic_catalog_count(model);
  int programs = 0, refused = 0;
  for (size_t i = 0; i < 2 * n; i++) {
    /* First with 4 in X, then with 0, where a division stops with an error. */
    size_t k = i % n;
    digit = i < n ? "04" : "00";
    char codes[64] = "";
    uint8_t raw[2] = {(uint8_t)(0x40 + k), 5};
    size_t length = raw[0] < 0x90 ? 1 : 2;
    if (hp41) {
      unsigned c = raw[0];
      if ((c >= 0xa0 && c <= 0xa7) || c == 0xaf || (c >= 0xb0 && c < 0xce) || c == 0x8b || c == 0x8f) continue;
      if (!all && c >= 0x44 && c % 8 != 1) continue; /* with PSE, 89 */
      if (c >= 0x9c && c <= 0x9f) raw[1] = 2;
      snprintf(tested, sizeof tested, "code %02X with %s", c, digit);
    } else if (hp65 || hp95) {
      if (hp65 && !all && k % 5 && strcmp(codes_65[k], "84")) continue;
      const char *name = hp65 ? "" : hp95c_commands[k].name;
      if (hp95 && !strncmp(name, "JUMP", 4)) continue; /* to another program */
      if (hp95 && !all && !chosen(name, !k)) continue;
      snprintf(codes, sizeof codes, "%s", hp65 ? codes_65[k] : hp95c_commands[k].codes);
      snprintf(tested, sizeof tested, "%.24s (%.24s) with %s", name, codes, digit);
    } else {
      np_progmem_step s = {0};
      if (!np_progmem_mnemonic_catalog_step(model, k, &s) || !s.count) continue;
      if (!all && !chosen(s.mnemonic, !k)) continue;
      for (int part = 0; part < s.count; part++) { strcat(codes, part ? " " : ""); strcat(codes, s.code[part]); }
      snprintf(tested, sizeof tested, "%.24s (%.24s) with %s", s.mnemonic, codes, digit);
    }
    if (!start(argv[1], firmware)) return 2;
    if (hp41 ? load_41(raw, length) : load(codes)) { programs++; examine(); }
    else { refused++; printf("%s, %s: not loaded\n", model, tested); }
    np_close(a);
  }
  remove(state);
  printf("%s%s%s: %d programs, %d not loaded, %d checks, %d failures\n", model, firmware ? " " : "", firmware ? firmware : "", programs, refused, checks, failures);
  return failures || refused || !programs;
}
