/* SPDX-License-Identifier: GPL-2.0-or-later */
/* Voyager ON combinations through the shared input path: hold ON, press a key, release ON, from two keyboard sources
   and from an Emu48-style right-click latch plus a left click.  Expected
   firmware results come from the HP-15C Owner's Handbook: ON/x runs the
   self-test and ON/- clears memory ("Pr Error").  The self-test result is
   compared with the same ON/x sequence injected straight into the core with
   sim_key(), so the test checks the input path, not the emulated self-test
   (the stock 11C and 15C must both light all digit segments). */
#include "app.h"
#include "keymap.h"
#include <stdio.h>
#include <string.h>

static np_app *a;
#define CHECK(expr) do { if (!(expr)) { \
  fprintf(stderr, "keymap-selftest line %d: %s (display [%s])\n", __LINE__, \
          #expr, a ? np_display_text(a) : "-"); return 1; } } while (0)

static void tick(double seconds) {
  while (seconds > 0) {
    double frame = seconds > 0.016 ? 0.016 : seconds;
    np_tick(a, frame);
    seconds -= frame;
  }
}
static const char *shown(void) {
  const char *t = np_display_text(a);
  while (*t == ' ') t++;
  return t;
}
static bool center(int key, int *x, int *y) {
  for (int i = 0; i < KML_MAX_BUTTON; i++) {
    kml_button_t *b = a->kml->button[i];
    if (b && !b->virtual && b->user_keycode == key) {
      *x = b->offset.x + b->size.width / 2;
      *y = b->offset.y + b->size.height / 2;
      return true;
    }
  }
  return false;
}
static bool touch_gap(int first, int second, bool horizontal) {
  kml_button_t *buttons[] = {NULL, NULL};
  for (int i = 0; i < KML_MAX_BUTTON; i++) {
    kml_button_t *b = a->kml->button[i];
    if (!b || b->virtual) continue;
    if (b->user_keycode == first) buttons[0] = b;
    if (b->user_keycode == second) buttons[1] = b;
  }
  if (!buttons[0] || !buttons[1]) return false;
  const kml_button_t *b = buttons[0], *next = buttons[1];
  int low = horizontal ? b->offset.x + b->size.width : b->offset.y + b->size.height;
  int high = horizontal ? next->offset.x : next->offset.y;
  int lane = horizontal ? b->offset.y + b->size.height / 2 : b->offset.x + b->size.width / 2;
  if (high - low < 3) return false;
  for (int at = low; at < high; at++) {
    int x = horizontal ? at : lane, y = horizontal ? lane : at;
    int expect = NP_NO_KEY;
    if (3 * (2 * (at - low) + 1) <= 2 * (high - low)) expect = first;
    if (3 * (2 * (high - at) - 1) <= 2 * (high - low)) expect = second;
    a->touch_key_gutters = false;
    if (np_point_on_key(a, x, y) || np_control_at(a, x, y)) return false;
    a->touch_key_gutters = true;
    if (np_point_on_key(a, x, y) != (expect != NP_NO_KEY) ||
        np_control_at(a, x, y) != (expect != NP_NO_KEY)) return false;
    np_pointer_id(a, 0, x, y, true);
    bool correct = expect == NP_NO_KEY ? a->held_input_count == 0 :
                   a->held_input_count == 1 && a->held_input[0].key == expect;
    np_pointer_id(a, 0, x, y, false);
    tick(0.16);
    if (!correct) return false;
  }
  return true;
}
/* Physical keyboard sources, as Win32 scan codes would number them. */
enum { ESC_SOURCE = 0x10001, STAR_SOURCE = 0x10037, MINUS_SOURCE = 0x1004a,
       DIGIT_SOURCE = 0x10002 };

static bool fresh(const char *kml) {
  if (a) np_close(a);
  a = np_open(kml);
  if (!a) return false;
  tick(0.3);
  /* Power on and clear any power-on error. */
  np_key_identity(a, ESC_SOURCE, NP_HOST_ESC, true); tick(0.1);
  np_key_identity(a, ESC_SOURCE, 0, false); tick(0.3);
  np_key_identity(a, 0x1000e, NP_HOST_BACKSPACE, true); tick(0.1);
  np_key_identity(a, 0x1000e, 0, false); tick(0.3);
  return true;
}
/* The self-test ends with the display full of 8s, or with Error 9 when it
   finds a fault.  reference[] is the result of the raw core sequence. */
static char reference[64];
static bool self_test_result(void) {
  const char *t = shown();
  int eights = 0;
  for (const char *p = t; *p; p++) eights += *p == '8';
  return eights >= 9 || (strstr(t, "Error") && strchr(t, '9'));
}
static bool core_reference(const char *kml) {
  if (!fresh(kml)) return false;
  sim_key(a->sim, 41, true); tick(0.2); sim_key(a->sim, 41, false); tick(0.3);
  sim_key(a->sim, 41, true); tick(0.2);
  sim_key(a->sim, 20, true); tick(0.2);
  sim_key(a->sim, 41, false); tick(0.2);
  sim_key(a->sim, 20, false); tick(30.0);
  snprintf(reference, sizeof reference, "%s", shown());
  return self_test_result();
}
static bool all_eights(void) {
  return self_test_result() && !strcmp(shown(), reference);
}

int main(int argc, char **argv) {
  if (argc != 2) return 2;
  np_set_keymap_scheme(NP_KEYMAP_SEMANTIC);
  int x, y;
  CHECK(core_reference(argv[1]));

  /* Keyboard: Esc (ON) held, then '-' pressed, Esc released, '-' released. */
  CHECK(fresh(argv[1]));
  np_key_identity(a, DIGIT_SOURCE, '7', true); tick(0.1);
  np_key_identity(a, DIGIT_SOURCE, 0, false); tick(0.3);
  CHECK(!strncmp(shown(), "7", 1));
  np_key_identity(a, ESC_SOURCE, NP_HOST_ESC, true); tick(0.2);   /* off */
  np_key_identity(a, ESC_SOURCE, 0, false); tick(0.3);
  np_key_identity(a, ESC_SOURCE, NP_HOST_ESC, true); tick(0.2);
  np_key_identity(a, MINUS_SOURCE, '-', true); tick(0.2);
  CHECK(a->held_input_count == 2);
  np_key_identity(a, ESC_SOURCE, 0, false); tick(0.2);
  np_key_identity(a, MINUS_SOURCE, 0, false); tick(1.0);
  CHECK(strstr(shown(), "Pr Error"));

  /* Keyboard: Esc held, '*' pressed, Esc released: the self-test. */
  CHECK(fresh(argv[1]));
  np_key_identity(a, ESC_SOURCE, NP_HOST_ESC, true); tick(0.2);   /* off */
  np_key_identity(a, ESC_SOURCE, 0, false); tick(0.3);
  np_key_identity(a, ESC_SOURCE, NP_HOST_ESC, true); tick(0.2);
  np_key_identity(a, STAR_SOURCE, '*', true); tick(0.2);
  np_key_identity(a, ESC_SOURCE, 0, false); tick(0.2);
  np_key_identity(a, STAR_SOURCE, 0, false); tick(30.0);
  CHECK(all_eights());

  /* Mouse: right-click ON (latched), left-click x: on release the latch
     goes first, then x. */
  CHECK(fresh(argv[1]));
  CHECK(center(41, &x, &y));
  np_pointer(a, x, y, true); tick(0.2);                           /* off */
  np_pointer(a, x, y, false); tick(0.3);
  CHECK(np_pointer_latch(a, x, y)); tick(0.2);
  CHECK(np_latched_count(a) == 1);
  CHECK(center(20, &x, &y));
  np_pointer(a, x, y, true); tick(0.2);
  np_pointer(a, x, y, false); tick(30.0);
  CHECK(np_latched_count(a) == 0 && a->held_input_count == 0);
  CHECK(all_eights());

  /* Focus loss releases all physical sources at once. It must not
     commit a pending continuous-memory reset. */
  CHECK(fresh(argv[1]));
  np_key(a, '7', true); tick(0.1);
  np_key(a, '7', false); tick(0.3);
  np_key(a, NP_HOST_ESC, true); tick(0.2);
  np_key(a, NP_HOST_ESC, false); tick(0.3);
  np_key(a, '-', true);
  np_key(a, NP_HOST_ESC, true); tick(0.2);
  np_release(a); tick(0.5);
  CHECK(a->held_input_count == 0 && !strncmp(shown(), "7", 1));

  /* The operator can be latched first, including Android's long-press
     path. A tap on ON clears the latch and still starts the test. */
  CHECK(fresh(argv[1]));
  CHECK(center(41, &x, &y));
  np_pointer_id(a, 1, x, y, true); tick(0.2);
  np_pointer_id(a, 1, x, y, false); tick(0.3);
  CHECK(center(20, &x, &y));
  np_pointer_id(a, 1, x, y, true); tick(0.5);
  CHECK(np_pointer_hold(a, 1));
  np_pointer_id(a, 1, x, y, false);
  CHECK(np_latched_count(a) == 1);
  CHECK(center(41, &x, &y));
  np_pointer_id(a, 2, x, y, true);
  np_pointer_id(a, 2, x, y, false); tick(30.0);
  CHECK(np_latched_count(a) == 0 && a->held_input_count == 0);
  CHECK(all_eights());

  /* Touch: long-press ON (the frontend calls np_pointer_hold after about
     500 ms), lift, tap -. */
  CHECK(fresh(argv[1]));
  CHECK(center(41, &x, &y));
  np_pointer_id(a, 1, x, y, true); tick(0.2);                     /* off */
  np_pointer_id(a, 1, x, y, false); tick(0.3);
  np_pointer_id(a, 1, x, y, true); tick(0.5);
  CHECK(np_pointer_hold(a, 1));
  np_pointer_id(a, 1, x, y, false);
  CHECK(np_latched_count(a) == 1 && a->held_input_count == 1);
  CHECK(center(30, &x, &y));
  np_pointer_id(a, 2, x, y, true); tick(0.2);
  np_pointer_id(a, 2, x, y, false); tick(1.0);
  CHECK(strstr(shown(), "Pr Error"));
  CHECK(!np_pointer_hold(a, 2)); /* a lifted pointer holds nothing */

  /* Mouse: press ON, drag off it with the button down (latched), click -. */
  CHECK(fresh(argv[1]));
  CHECK(center(41, &x, &y));
  np_pointer(a, x, y, true); tick(0.2);                           /* off */
  np_pointer(a, x, y, false); tick(0.3);
  np_pointer(a, x, y, true); tick(0.2);
  np_pointer_move(a, 0, x + 1, y);                                /* still on ON */
  CHECK(np_latched_count(a) == 0);
  np_pointer_move(a, 0, x, y - 200); tick(0.1);
  np_pointer(a, x, y - 200, false);
  CHECK(np_latched_count(a) == 1);
  CHECK(center(30, &x, &y));
  np_pointer(a, x, y, true); tick(0.2);
  np_pointer(a, x, y, false); tick(1.0);
  CHECK(strstr(shown(), "Pr Error"));

  /* Overlapped typing still enters both digits ("1" held while "2" is
     pressed, then "1" released and "2" released). */
  CHECK(fresh(argv[1]));
  np_key_identity(a, 0x10002, '1', true); tick(0.05);
  np_key_identity(a, 0x10003, '2', true); tick(0.05);
  np_key_identity(a, 0x10002, 0, false); tick(0.05);
  np_key_identity(a, 0x10003, 0, false); tick(0.3);
  CHECK(!strncmp(shown(), "12", 2));
  CHECK(fresh(argv[1]));
  CHECK(touch_gap(17, 18, true));
  CHECK(touch_gap(17, 27, false));
  np_close(a);
  a = NULL;
  puts("PASS: Voyager ON combinations from keyboard, right-click latch, "
       "touch long-press and mouse drag-off; overlapped typing");
  return 0;
}
