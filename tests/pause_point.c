/* SPDX-License-Identifier: GPL-2.0-or-later
 * np-pause-point-test CALCULATORS: what the display does while a program shows a number. The HP-67 blinks
 * its decimal point during -x-: hidden eight times in about five seconds, in the picture too. The number
 * stands still during PAUSE, and errors show as they did. Only the picture blinks: Copy takes the number
 * with its point at any moment. */
#include "app.h"
#include "arch.h"
#include "core.h"
#include "debug_record.h"
#include "display_value.h"
#include "face.h"
#include "keymap.h"
#include "program_loader.h"
#include <stdio.h>
#include <string.h>

static const char *root;
static int failures;
#define CHECK(ok, ...) do { if (!(ok) && ++failures <= 40) { printf("FAIL "); printf(__VA_ARGS__); puts(""); } } while (0)

static bool keys(np_app *a, const char *text) {
  char script[256];
  static np_script_report report;
  snprintf(script, sizeof script, "model: %s\nkeys: %s\n", a->kml->model, text);
  return np_script_run(a, script, &report) == NP_PROG_OK;
}
static int code(const char *model, const char *legend) {
  const np_keymap_layout *l = np_keymap_find(model);
  for (unsigned i = 0; l && i < l->count; i++)
    if (!strcmp(l->keys[i].legend, legend)) return l->keys[i].code;
  return 0;
}
static np_app *open_model(const char *model) {
  char path[1024];
  snprintf(path, sizeof path, "%s/%s/%s.kml", root, model, model);
  np_app *a = np_open(path);
  CHECK(a, "cannot open %s", path);
  if (a) sim_advance(a->sim, 300000);
  return a;
}
static double rate(np_app *a) {
  calcdef_t *def = sim_get_calcdef(a->sim);
  return calcdef_get_clock_frequency(def) / get_arch_info(calcdef_get_arch(def))->word_length;
}
static uint64_t picture(np_app *a) {
  uint64_t h = 14695981039346656037u;
  np_render(a);
  for (size_t i = 0; i < (size_t)a->width * a->height; i++) h = (h ^ a->pixels[i]) * 1099511628211u;
  return h;
}
/* Run a program of one step and R/S with 123.45 in X. */
static const char *entry = "1 2 3 . 4 5";
static np_app *start(const char *model, const char *label, const char *step) {
  static np_program program;
  static np_prog_report report;
  char text[256], error[200] = "";
  np_app *a = open_model(model);
  if (!a) return NULL;
  sim_debug_record *record = sim_program_open(a->sim);
  record->program_view = true;
  snprintf(text, sizeof text, "model: %s\n001  k  %s\n002  k  %s\n003  k  %d\n", model, label, step, code(model, "R/S"));
  bool ok = np_program_parse(text, &program, error, sizeof error) &&
            np_program_load(a, &program, NULL, &report) == NP_PROG_OK;
  CHECK(ok, "%s: load %s %s", model, error, report.message);
  record->program_view = false;
  /* RTN, the number, then R/S by hand: a key of a script waits until the pause is over. */
  char number_keys[80];
  snprintf(number_keys, sizeof number_keys, "%s %s", !strcmp(model, "67") ? "#35 #22" : "#24", entry);
  CHECK(keys(a, number_keys), "%s: the number", model);
  for (int i = 0; i < KML_MAX_BUTTON; i++) {
    const kml_button_t *b = a->kml->button[i];
    if (!b || b->user_keycode != code(model, "R/S")) continue;
    int x = b->offset.x + b->size.width / 2, y = b->offset.y + b->size.height / 2;
    np_pointer(a, x, y, true);
    sim_advance(a->sim, 300);
    np_pointer(a, x, y, false);
    break;
  }
  return a;
}
/* The number with its point lit (1), with the point dark (0), or something else (the firmware at work
 * between two steps). Dark or not, the text and the value that is copied have the point. */
static const char *shows = "123.45", *copies = "123.45";
static void squeeze(const char *text, char *out) { /* without points and spaces */
  for (; *text; text++)
    if (*text != '.' && *text != ' ') *out++ = *text;
  *out = 0;
}
static int number(np_app *a) {
  const char *text = np_display_text(a);
  while (*text == ' ') text++;
  char now[80], want[80], digits[80], value[NP_VALUE_CAPACITY];
  snprintf(now, sizeof now, "%s", text);
  for (size_t n = strlen(now); n && now[n - 1] == ' ';) now[--n] = 0;
  squeeze(now, digits);
  squeeze(shows, want);
  if (strcmp(digits, want)) return -1;
  bool lit = false;
  for (int i = 0; i < 15; i++) lit |= (a->display[i] & 0x80) != 0;
  np_value_kind kind = np_display_value(a, value, sizeof value);
  CHECK(!strcmp(now, shows) && kind == NP_VALUE_NUMBER && !strcmp(value, copies),
        "%s: text [%s] copies [%s], point %s", a->kml->model, now, value, lit ? "lit" : "dark");
  return lit;
}
/* From the moment the step shows the number to the moment it is over: how often the point goes out. */
static void point(const char *model, const char *label, const char *step, int wanted, double least, double most) {
  np_app *a = start(model, label, step);
  if (!a) return;
  double word = 1 / rate(a);
  int still = 0;
  for (int i = 0; i < 1000 && still < 20; i++) {
    sim_advance(a->sim, 16);
    still = number(a) == 1 ? still + 1 : 0;
  }
  CHECK(still == 20, "%s %s: shows [%s]", model, step, np_display_text(a));
  double t = 0, since = 0, shortest = 100, longest = 0;
  int shown = 1, hidden = 0;
  uint64_t with = picture(a), without = 0;
  for (; t < 9; t += 16 * word) {
    sim_advance(a->sim, 16);
    int now = number(a);
    if (now < 0) break;
    if (now == shown) continue;
    if (hidden) {
      shortest = t - since < shortest ? t - since : shortest;
      longest = t - since > longest ? t - since : longest;
    }
    since = t;
    shown = now;
    if (shown) {
      CHECK(picture(a) == with, "%s %s: the picture with the point", model, step);
      continue;
    }
    hidden++;
    if (!without) without = picture(a);
    CHECK(without == picture(a) && without != with, "%s %s: the picture without the point", model, step);
  }
  printf("%s %s: %.2f s, point out %d times, each phase %.2f to %.2f s\n", model, step, t, hidden,
         hidden ? shortest : 0, longest);
  CHECK(hidden == wanted, "%s %s: the point went out %d times, not %d", model, step, hidden, wanted);
  CHECK(t > least && t < most, "%s %s: took %.2f s", model, step, t);
  if (wanted) CHECK(shortest > .2 && longest < .5, "%s %s: uneven", model, step);
  sim_advance(a->sim, (unsigned)(2 / word));
  CHECK(number(a) == 1, "%s %s: afterwards [%s]", model, step, np_display_text(a));
  np_close(a);
}
/* The stack review: T, Z, Y and X, all 123.45, with the point out twice for each. */
static void stack(const char *step) {
  np_app *a = open_model("67");
  if (!a) return;
  CHECK(keys(a, "1 2 3 . 4 5 ENTER ENTER ENTER"), "67: the stack");
  int hidden = 0, last = 1, shift = 0, key = 0;
  sscanf(step, "%d %d", &shift, &key);
  int codes[] = {shift, key};
  for (int i = 0; i < 2; i++) {
    sim_key(a->sim, codes[i], true);
    sim_advance(a->sim, 300);
    sim_key(a->sim, codes[i], false);
    if (!i) sim_advance(a->sim, 300);
  }
  for (double t = 0; t < 14; t += 16 / rate(a)) {
    sim_advance(a->sim, 16);
    int now = number(a);
    if (now < 0) continue;
    hidden += last && !now;
    last = now;
  }
  printf("67 %s: the stack, point out %d times\n", step, hidden);
  CHECK(hidden == 8 && last == 1, "67 %s: the point went out %d times, not 8", step, hidden);
  np_close(a);
}
static void error(const char *model, const char *want, int least) {
  np_app *a = open_model(model);
  if (!a) return;
  char divide[40];
  snprintf(divide, sizeof divide, "1 ENTER 0 #%d", code(model, "\xc3\xb7") ? code(model, "\xc3\xb7") : code(model, "/"));
  CHECK(keys(a, divide), "%s: %s", model, divide);
  char before[80] = "";
  int changes = 0, seen = 0;
  for (double t = 0; t < 3; t += 64 / rate(a)) {
    sim_advance(a->sim, 64);
    const char *text = np_display_text(a);
    while (*text == ' ') text++;
    char now[80];
    snprintf(now, sizeof now, "%s", text);
    for (size_t n = strlen(now); n && now[n - 1] == ' ';) now[--n] = 0;
    changes += *before && strcmp(now, before);
    snprintf(before, sizeof before, "%s", *now ? now : " ");
    seen += !strcmp(now, want);
  }
  printf("%s error: [%s], %d changes\n", model, want, changes);
  CHECK(seen && (least ? changes >= least : !changes), "%s: [%s] seen %d times, %d changes, last [%s]", model, want, seen, changes, before);
  np_close(a);
}

int main(int argc, char **argv) {
  if (argc != 2) return 2;
  root = argv[1];
  point("67", "31 25 01", "31 84", 8, 4, 6);
  stack("32 84");
  entry = "1 2 3 . 4 5 CHS", shows = copies = "-123.45";
  point("67", "31 25 01", "31 84", 8, 4, 6);
  entry = "1 . 2 3 EEX 4 5", shows = "1.230000000 45", copies = "1.23E45";
  point("67", "31 25 01", "31 84", 8, 4, 6);
  entry = "1 2 3 . 4 5", shows = copies = "123.45";
  point("67", "31 25 01", "35 72", 0, .5, 2);   /* PAUSE */
  point("97", "21 01", "16 51", 0, .5, 2);
  error("67", "Error", 0);
  error("97", "Error", 0);
  error("19c", "Error", 2);
  error("55", "0.00", 8);
  error("65", "0.00", 8);
  puts(failures ? "FAIL pause point" : "PASS pause point");
  return failures != 0;
}
