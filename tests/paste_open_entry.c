/* SPDX-License-Identifier: GPL-2.0-or-later */
/* Paste while a number is still being keyed in: that number is ended first and stays in the stack. Usage: the KML files
   of any RPN models, and of the HP-01, which has no stack and refuses. */
#include "browser_paste.h"
#include <math.h>
#include <stdlib.h>

static int failures;

static void run(np_app *a, unsigned frames) {
  while (frames--) np_tick(a, 0.02);
}
static void raw(np_app *a, int code) {
  sim_key(a->sim, code, true);
  run(a, 7);
  sim_key(a->sim, code, false);
  run(a, 25);
}
static void type(np_app *a, const char *keys) {
  for (; *keys; keys++) {
    np_key(a, *keys, true);
    run(a, 7);
    np_key(a, *keys, false);
    run(a, 25);
  }
}
static bool paste(np_app *a, const char *text) {
  const char *error = np_browser_paste(a, text);
  run(a, 25);
  if (*error) fprintf(stderr, "HP-%s: Paste %s: %s\n", a->kml->model, text, error);
  return !*error;
}
static void expect(np_app *a, const char *what, double want) {
  char value[NP_VALUE_CAPACITY] = "";
  np_value_kind kind = np_display_value(a, value, sizeof value);
  bool ok = kind == NP_VALUE_NUMBER && fabs(strtod(value, NULL) - want) < 0.006;
  printf("%s HP-%s %s: [%s], %g expected\n", ok ? "PASS" : "FAIL", a->kml->model, what, np_display_text(a), want);
  if (!ok) failures++;
}
static void check(np_app *a, const char *what, bool ok) {
  if (ok) return;
  fprintf(stderr, "FAIL HP-%s %s: [%s]\n", a->kml->model, what, np_display_text(a));
  failures++;
}

static void watch(np_app *a) {
  type(a, "12");
  char shown[80];
  snprintf(shown, sizeof shown, "%s", np_display_text(a));
  const char *error = np_browser_paste(a, "5");
  check(a, "refuses while 12 is being keyed in", strstr(shown, "12") && strstr(error, "Finish or clear"));
  check(a, "and types nothing", !strcmp(shown, np_display_text(a)));
  raw(a, 57); /* C */
  check(a, "takes it afterwards", paste(a, "5") && strstr(np_display_text(a), "5") && !strstr(np_display_text(a), "12"));
}

static void face(const char *path) {
  np_app *a = np_open(path);
  if (!a) {
    fprintf(stderr, "FAIL %s: %s\n", path, np_open_error());
    failures++;
    return;
  }
  const char *model = a->kml->model;
  run(a, 80);
  if (!strcmp(model, "01")) {
    watch(a);
    np_close(a);
    return;
  }
  const int platform = calcdef_get_platform(sim_get_calcdef(a->sim));
  const bool voyager = platform == PLATFORM_VOYAGER;
  if (voyager && !np_display_text(a)[strspn(np_display_text(a), " ")]) raw(a, 41); /* ON */
  type(a, "\b\b");
  if (!strcmp(model, "16c")) { /* f FLOAT 2 */
    raw(a, 42);
    raw(a, 45);
    type(a, "2\b");
  }

  /* The number that was open is Y afterwards, and what was below it is still there. */
  type(a, "1\r2\r3.25");
  check(a, "Paste 4", paste(a, "4"));
  expect(a, "3.25, Paste 4", 4);
  type(a, "+");
  expect(a, "then +", 7.25);
  const bool deep = strcmp(model, "70") && strcmp(model, "80"); /* a stack of four, all of them for the user */
  if (deep) {
    type(a, "++");
    expect(a, "and two more +", 10.25);
  }

  /* Paste after Paste, as it was found: 3.25 and then a number with a sign and an exponent. */
  char error[192];
  np_paste_keys plan;
  type(a, "\b");
  check(a, "Paste 3.25", paste(a, "3.25"));
  const bool exponents = np_paste_plan(a, "-1.5E-1", &plan, error, sizeof error);
  check(a, "Paste -0.15", paste(a, exponents ? "-1.5E-1" : "-0.15"));
  expect(a, "3.25, Paste -0.15", -0.15);
  type(a, "+");
  expect(a, "then +", 3.1);
  if (exponents) {
    check(a, "Paste 1.5E1", paste(a, "1.5E1"));
    check(a, "Paste 2", paste(a, "2"));
    type(a, "*");
    expect(a, "15 with its exponent open, Paste 2, then *", 30);
  }

  /* A finished number is left as it is: after ENTER, and after a cleared X, nothing is lifted. */
  type(a, "7\r");
  check(a, "Paste 2", paste(a, "2"));
  type(a, "*");
  expect(a, "7 ENTER, Paste 2, then *", 14);
  type(a, "5\r4\b");
  check(a, "Paste 3", paste(a, "3"));
  type(a, "+");
  expect(a, "5 ENTER, 4 cleared, Paste 3, then +", 8);
  if ((voyager && strcmp(model, "10c") && strcmp(model, "12c")) || platform == PLATFORM_COCONUT) { /* those have only CLx */
    type(a, "5\r47\b"); /* one digit is taken back, the 4 is still open */
    check(a, "Paste 3", paste(a, "3"));
    type(a, "+");
    expect(a, "5 ENTER 4, Paste 3, then +", 7);
  }
  if (voyager && strcmp(model, "16c")) { /* f FIX 2: the 2 is no entry */
    type(a, "5\r4\b");
    raw(a, 42);
    if (strcmp(model, "12c")) raw(a, 17); /* FIX; the HP-12C has f 2 */
    type(a, "2");
    check(a, "Paste 3", paste(a, "3"));
    type(a, "+");
    expect(a, "5 ENTER, 4 cleared, two places, Paste 3, then +", 8);
  }
  if (!strcmp(model, "16c")) { /* f 2'S, HEX */
    raw(a, 23);
    type(a, "\b" "1f");
    check(a, "Paste A in hexadecimal", paste(a, "A"));
    type(a, "+");
    check(a, "1F, Paste A, then + is 29", strstr(np_display_text(a), "29 h") != NULL);
  }
  np_close(a);
}

int main(int argc, char **argv) {
  if (argc < 2) return 2;
  setvbuf(stdout, NULL, _IONBF, 0);
  for (int i = 1; i < argc; i++) face(argv[i]);
  printf("%d failures\n", failures);
  return failures ? 1 : 0;
}
