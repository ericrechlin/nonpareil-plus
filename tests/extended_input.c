/* SPDX-License-Identifier: GPL-2.0-or-later */
#include "app.h"
#include "firmware_open.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#define CHECK(expr) do { if (!(expr)) { \
  fprintf(stderr, "16C input line %d: %s (display [%s])\n", __LINE__, \
          #expr, np_display_text(a)); np_close(a); return 1; } } while (0)

static void tick(np_app *a, double seconds) {
  while (seconds > 0) {
    double frame = seconds > 0.016 ? 0.016 : seconds;
    np_tick(a, frame);
    seconds -= frame;
  }
}
static bool press(np_app *a, int key, double hold) {
  for (int i = 0; i < KML_MAX_BUTTON; i++) {
    kml_button_t *b = a->kml->button[i];
    if (!b || b->virtual || b->user_keycode != key) continue;
    int x = b->offset.x + b->size.width / 2;
    int y = b->offset.y + b->size.height / 2;
    np_pointer(a, x, y, true);
    tick(a, hold);
    np_pointer(a, x, y, false);
    tick(a, 0.220);
    return true;
  }
  return false;
}
static bool display_is(np_app *a, const char *want) {
  const char *text = np_display_text(a);
  while (*text == ' ') text++;
  return !strcmp(text, want);
}
static bool ram_is(np_app *a, unsigned address, uint64_t want) {
  uint64_t actual;
  return sim_read_ram(a->sim, address, &actual) && actual == want;
}
int main(int argc, char **argv) {
  if (argc != 2) return 2;
  const double holds[] = {0.090, 0.001, 0.300};
  for (unsigned mode = 0; mode < sizeof holds / sizeof holds[0]; mode++) {
    np_app *a = np_test_open(argv[1]);
    if (!a) return 2;
    double hold = holds[mode];
    tick(a, 0.350);
    CHECK(press(a, 41, hold));  /* ON */
    CHECK(press(a, 35, hold));  /* clear power-on error */
    CHECK(display_is(a, "0 h"));
    CHECK(press(a, 24, hold));  /* DEC */
    CHECK(display_is(a, "0 d"));
    for (int trial = 0; trial < 6; trial++) {
      CHECK(press(a, 43, hold)); CHECK(press(a, 35, hold)); /* g CLx */
      CHECK(display_is(a, "0 d"));
      CHECK(press(a, 37, hold)); CHECK(display_is(a, "1 d"));
      CHECK(press(a, 38, hold)); CHECK(display_is(a, "12 d"));
      CHECK(press(a, 39, hold)); CHECK(display_is(a, "123 d"));
      /* ENTER converts the input to the integer Y register. This checks
         numeric state independently of formatted display characters. */
      CHECK(press(a, 36, hold)); CHECK(ram_is(a, 0, 123));
      CHECK(press(a, 43, hold)); CHECK(press(a, 35, hold));
      CHECK(press(a, 38, hold)); CHECK(press(a, 36, hold));
      CHECK(ram_is(a, 0, 2));
      CHECK(press(a, 39, hold)); CHECK(press(a, 40, hold));
      CHECK(display_is(a, "5 d"));
      CHECK(press(a, 36, hold)); CHECK(ram_is(a, 0, 5));
    }
    printf("%s hold %.3fs: six pointer/tick 123 and 2 ENTER 3 + trials, numeric RAM PASS\n",
           a->kml->model, hold);
    np_close(a);
  }
  return 0;
}
