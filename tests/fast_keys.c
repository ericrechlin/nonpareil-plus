/* SPDX-License-Identifier: GPL-2.0-or-later */
/* Fast typing reaches the calculator ("123" typed quickly gave
   "13"). Host key presses go through np_key_identity, as the Windows, web and
   Android frontends send them, with no emulated time between the events of
   one frame:
     - taps: 1 down, 1 up, 2 down, 2 up, 3 down, 3 up, all in one frame;
     - typing rollover: 1 down, 2 down, 1 up, 3 down, 2 up, 3 up, all in one
       frame (each key goes down before the one before it is up);
   each must show 123. One model per family: Classic, Woodstock, Spice, Topcat,
   Coconut and Voyager. Then the rollover rule's other side, on the 41CX: a key
   held longer than a typist's overlap (0.15 s) before the next one
   goes down makes a chord at once, two keys both still down 0.15 s after
   they went down are a chord, and a key let go before the key it waited on
   is pressed while that key is still down. The rollover also shows 123 with a
   0.2 s frame after each event (a slow device) on the 35, 25 and 41CX.
   Usage: np-fast-keys-test DIR (DIR holds MODEL/MODEL.kml). */
#include "app.h"
#include "keymap.h"
#include <stdio.h>
#include <string.h>

static int failures;
static void settle(np_app *a, double s) { for (double t = 0; t < s; t += 0.016) np_tick(a, 0.016); }
static void key(np_app *a, int k, bool down) { np_key_identity(a, k, k, down); }
static void tap(np_app *a, int k) { key(a, k, true); settle(a, 0.15); key(a, k, false); settle(a, 0.5); }
static bool lit(np_app *a) {
  for (const char *t = np_display_text(a); *t; t++) if (*t != ' ') return true;
  return false;
}
static np_app *open_model(const char *dir, const char *model) {
  char path[4096];
  snprintf(path, sizeof path, "%s/%s/%s.kml", dir, model, model);
  np_app *a = np_open(path);
  if (!a) { printf("FAIL cannot open %s\n", path); failures++; return NULL; }
  settle(a, 2.0);
  if (!lit(a)) { tap(a, 27); settle(a, 1.0); }   /* Escape is ON where the calculator opens off */
  tap(a, '0'); tap(a, '0');   /* the first clears a cold start's Error */
  return a;
}
static void check(const char *model, const char *what, bool ok, np_app *a) {
  printf("%-4s %s %s [%s]\n", ok ? "ok" : "FAIL", model, what, a ? np_display_text(a) : "");
  failures += !ok;
}
static bool shows_123(np_app *a) {
  char digits[64]; size_t n = 0;
  for (const char *t = np_display_text(a); *t && n + 1 < sizeof digits; t++)
    if (*t >= '0' && *t <= '9') digits[n++] = *t;
  digits[n] = 0;
  return strstr(digits, "123") != NULL;
}
static void typed(const char *dir, const char *model, const char *what, const int *events) {
  np_app *a = open_model(dir, model);
  if (!a) return;
  for (int i = 0; i < 6; i++) key(a, events[i] > 0 ? events[i] : -events[i], events[i] > 0);
  settle(a, 1.0);
  check(model, what, shows_123(a), a);
  np_close(a);
}

int main(int argc, char **argv) {
  if (argc != 2) { fprintf(stderr, "usage: np-fast-keys-test DIR\n"); return 2; }
  static const int taps[] = {'1', -'1', '2', -'2', '3', -'3'};
  static const int rollover[] = {'1', '2', -'1', '3', -'2', -'3'};
  static const char *const models[] = {"35", "25", "34c", "67", "41cx", "15c"};
  for (unsigned m = 0; m < sizeof models / sizeof models[0]; m++) {
    typed(argv[1], models[m], "taps in one frame show 123", taps);
    typed(argv[1], models[m], "typing rollover in one frame shows 123", rollover);
  }

  /* Typing rollover with a long frame (0.2 s) after each key event, as on a slow device: 123. */
  static const char *const slow[] = {"35", "25", "41cx"};
  for (unsigned m = 0; m < 3; m++) {
    np_app *b = open_model(argv[1], slow[m]);
    if (!b) continue;
    for (int i = 0; i < 6; i++) { key(b, rollover[i] > 0 ? rollover[i] : -rollover[i], rollover[i] > 0); np_tick(b, 0.2); }
    settle(b, 1.0);
    check(slow[m], "typing rollover with 0.2 s frames shows 123", shows_123(b), b);
    np_close(b);
  }

  /* Steady typing, 60 ms a key and a 0.1 s pause, at a quarter of the speed: the calculator sees 25 ms of the
     pause, too short for its scan. Every digit of ten must be there, whatever the scan's phase. */
  static const char *const quarter[] = {"35", "45", "55", "25", "67", "41cx"};
  for (unsigned m = 0; m < sizeof quarter / sizeof quarter[0]; m++)
    for (int speed = 0; speed < 2; speed++) {
      np_app *b = open_model(argv[1], quarter[m]);
      if (!b) continue;
      np_set_speed(b, speed ? 0.5 : 0.25);
      int right = 0;
      char what[80];
      for (int n = 0; n < 10; n++) {
        tap(b, NP_HOST_ENTER); settle(b, 1.0 + 0.007 * n);
        for (const char *k = "11223344"; *k; k++) { key(b, *k, true); np_tick(b, 0.06); key(b, *k, false); np_tick(b, 0.1); }
        settle(b, 2.0);
        char digits[64]; size_t d = 0;
        for (const char *t = np_display_text(b); *t && d + 1 < sizeof digits; t++) if (*t >= '0' && *t <= '9') digits[d++] = *t;
        digits[d] = 0;
        right += !strncmp(digits, "11223344", 8);
      }
      snprintf(what, sizeof what, "eight digits typed quickly at %s speed: all there %d of 10 times", speed ? "half" : "a quarter of the", right);
      check(quarter[m], what, right == 10, b);
      np_close(b);
    }

  /* A held key: the next press is a chord at once (two keys down). */
  np_app *a = open_model(argv[1], "41cx");
  if (!a) return 1;
  key(a, '1', true); settle(a, 0.3);
  key(a, '2', true);
  check("41cx", "a key held 0.3 s first: the next is pressed at once (a chord)",
        a->held_input_count == 2 && !a->deferred_input_count, a);
  key(a, '2', false); key(a, '1', false); settle(a, 0.5);
  /* A quick second key let go first: pressed and released while the first is down. */
  key(a, '4', true); key(a, '5', true);
  check("41cx", "a quick second key waits while the first is down",
        a->held_input_count == 1 && a->deferred_input_count == 1, a);
  key(a, '5', false);
  check("41cx", "let go first, it is pressed and released under the first",
        a->held_input_count == 1 && !a->deferred_input_count, a);
  key(a, '4', false); settle(a, 0.5);
  /* Two keys landing together and both still down 0.15 s later: a chord. */
  key(a, '7', true); key(a, '8', true); settle(a, 0.2);
  check("41cx", "two keys pressed together and held: both down (a chord)",
        a->held_input_count == 2 && !a->deferred_input_count, a);
  key(a, '7', false); key(a, '8', false); settle(a, 0.5);
  np_release(a);
  check("41cx", "nothing left held", !a->held_input_count && !a->deferred_input_count, a);
  np_close(a);

  puts(failures ? "fast keys: FAIL" : "fast keys: PASS");
  return failures != 0;
}
