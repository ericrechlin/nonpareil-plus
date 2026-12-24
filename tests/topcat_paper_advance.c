/* SPDX-License-Identifier: GPL-2.0-or-later */
/* The paper advance feeds while it is held and stops when it is
 * released, and the power switch's OFF position stops everything, on the
 * printer faces with the moving carriage.
 *
 *   np-topcat-paper-test <skin.kml> <rom.ncd>
 *
 * Through the pointer API and np_tick, the path the frontends use, at 1x, 8x
 * and Maximum speed: a click on the paper advance feeds one line; a pointer
 * kept on it feeds one line per carriage cycle, never with a second line
 * waiting, and nothing once it leaves. Sliding the power switch OFF while
 * the button is held and a line is playing releases the button, settles the
 * queued lines and leaves the carriage at rest; switching ON again feeds
 * nothing by itself. The HP-19C and HP-10, which feed from the keyboard, get
 * the same OFF during a printed line. */
#include "app.h"
#include "face.h"
#include "keymap.h"
#include "paper_render.h"
#include "power_switch.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

static int failures;
#define CHECK(c, ...)                                                          \
  do {                                                                         \
    if (!(c)) {                                                                \
      fprintf(stderr, "FAIL %s:%d: %s: ", model, __LINE__, #c);                \
      fprintf(stderr, __VA_ARGS__);                                            \
      fputc('\n', stderr);                                                     \
      failures++;                                                              \
    }                                                                          \
  } while (0)

static char model[64];
static const double FRAME = 1.0 / 60;
static const double TO_OFF[] = {0.8, 0.65, 0.5, 0.35, 0.2};
static const double TO_ON[] = {0.2, 0.35, 0.5, 0.65, 0.8};
static uint32_t *previous;   /* the last rendered frame */
static unsigned high_water;  /* the most lines waiting at once while held */

static uint8_t position(np_app *a, int sw) {
  uint8_t p = 255;
  sim_get_switch(a->sim, (uint8_t)sw, &p);
  return p;
}

#ifdef NP_TEST_FRAME_CLOCK
/* Give Maximum a fixed number of CPU slices per frame. Carriage motion
 * still uses the full 1/60 second supplied by the host through np_tick. */
uint64_t __wrap_get_elapsed_time_us(void) {
  static uint64_t now;
  return now += 250;
}
#endif

/* Compare only the cover, the part of the frame where the carriage moves. */
static bool snapshot(np_app *a) {
  np_face_box cover = a->printer.geometry.cover;
  bool changed = false;
  for (int y = 0; y < cover.h; ++y) {
    const uint32_t *row = a->pixels + (size_t)(cover.y + y) * a->width + cover.x;
    uint32_t *old = previous + (size_t)y * cover.w;
    size_t bytes = cover.w * sizeof *row;
    if (!changed && memcmp(old, row, bytes)) changed = true;
    memcpy(old, row, bytes);
  }
  return changed;
}

/* One frame: the hosts' tick and repaint. True when the printer's cover changed. */
static bool frame(np_app *a) {
  np_tick(a, FRAME);
  np_render(a);
  if (a->paper_pending > high_water)
    high_water = a->paper_pending;
  return snapshot(a);
}

/* The frames in which the carriage moved. */
static unsigned frames(np_app *a, unsigned count) {
  unsigned moved = 0;
  for (unsigned i = 0; i < count; i++)
    moved += frame(a);
  return moved;
}

/* A point at fraction f along switch sw, on its middle line. */
static void at(np_app *a, int sw, double f, int *x, int *y) {
  kml_switch_t *s = a->kml->kswitch[sw];
  bool across = s->size.width >= s->size.height;
  *x = s->offset.x + (across ? (int)(s->size.width * f) : s->size.width / 2);
  *y = s->offset.y + (across ? s->size.height / 2 : (int)(s->size.height * f));
}

/* Slide switch sw along a path of fractions of its length, two frames apart. */
static void slide(np_app *a, int sw, const double *path, int n) {
  int x, y;
  at(a, sw, path[0], &x, &y);
  np_pointer_id(a, 3, x, y, true);
  for (int i = 1; i < n; i++) {
    at(a, sw, path[i], &x, &y);
    np_pointer_move(a, 3, x, y);
    frames(a, 2);
  }
  np_pointer_id(a, 3, x, y, false);
  np_render(a);
  snapshot(a);
}

/* A press on the paper advance of one frame, as a click. */
static void click(np_app *a, int x, int y) {
  np_pointer(a, x, y, true);
  frames(a, 1);
  np_pointer(a, x, y, false);
}

static void tap(np_app *a, int key) {
  sim_key(a->sim, key, true);
  sim_advance(a->sim, 20000);
  sim_key(a->sim, key, false);
  sim_advance(a->sim, 200000);
}

static void keyboard_advance(np_app *a) {
  for (int scheme = NP_KEYMAP_SEMANTIC; scheme <= NP_KEYMAP_ALPHABETIC; scheme++) {
    np_set_keymap_scheme(scheme);
    int control = 0;
    CHECK(np_key_lookup(a, NP_HOST_PAGE_DOWN, &control) && control == NP_KEYMAP_PAPER_ADVANCE,
          "Page Down is unmapped in scheme %d", scheme);
    np_paper_clear(a);
    np_key(a, NP_HOST_PAGE_DOWN, true);
    np_key(a, NP_HOST_PAGE_DOWN, false);
    frames(a, 100);
    CHECK(a->paper_lines == 1, "Page Down tap fed %u lines", a->paper_lines);
  }
  np_paper_clear(a);
  np_key(a, NP_HOST_PAGE_DOWN, true);
  frames(a, 160);
  np_key(a, NP_HOST_PAGE_DOWN, false);
  unsigned fed = a->paper_lines;
  frames(a, 100);
  // The ROM may finish one line already requested when the key went up.
  unsigned settled = a->paper_lines;
  CHECK(fed > 1 && settled <= fed + 1 && !np_paper_button_held(a) && !a->paper_pending,
        "Page Down hold fed %u lines and settled at %u", fed, settled);
  frames(a, 60);
  CHECK(a->paper_lines == settled, "Page Down continued feeding after release");
  np_set_keymap_scheme(NP_KEYMAP_SEMANTIC);
}

/* The paper advance of a Topcat at one emulation speed. */
static void topcat(np_app *a, double speed, int sw, int on) {
  int start = failures;
  int x = a->kml->paper_button_offset.x + a->kml->paper_button_size.width / 2;
  int y = a->kml->paper_button_offset.y + a->kml->paper_button_size.height / 2;
  np_set_speed(a, speed);

  /* A click feeds one line, which plays out and leaves the carriage at rest. */
  np_paper_clear(a);
  click(a, x, y);
  unsigned moved = frames(a, 120);
  CHECK(a->paper_lines == 1, "a click fed %u lines", a->paper_lines);
  CHECK(moved >= 25 && moved <= 45 && !a->paper_pending, "the click's line played in %u frames",
        moved);
  CHECK(frames(a, 60) == 0 && a->paper_lines == 1, "the carriage moved on after the click");

  /* Held for three seconds: one line per carriage cycle, one waiting at most. The emulated
   * feed takes a quarter of a second at 1x, so four lines arrive there and six at 8x. */
  np_paper_clear(a);
  high_water = 0;
  np_pointer(a, x, y, true);
  frames(a, 190);
  unsigned fed = a->paper_lines;
  np_pointer(a, x, y, false);
  CHECK(fed >= 4 && fed <= 6 && high_water == 1, "held 3 s: %u lines, %u waiting at most", fed,
        high_water);
  frames(a, 40);
  CHECK(a->paper_lines == fed && !a->paper_pending, "after the release: %u lines, %u waiting",
        a->paper_lines, a->paper_pending);
  CHECK(frames(a, 60) == 0 && a->paper_lines == fed, "feeding went on after the release");

  /* OFF while the button is held and a line is playing. */
  np_paper_clear(a);
  np_pointer(a, x, y, true);
  frames(a, 72);
  CHECK(a->paper_lines >= 2 && a->paper_pending == 1 && a->paper_button_pointers,
        "before OFF: %u lines, %u waiting", a->paper_lines, a->paper_pending);
  slide(a, sw, TO_OFF, 5);
  CHECK(np_power_is_off(a->sim) && position(a, sw) != on, "the slide did not switch it off");
  CHECK(!a->paper_button_pointers && !a->paper_pending,
        "OFF left the button %s and %u lines waiting",
        a->paper_button_pointers ? "held" : "released", a->paper_pending);
  /* The released button shows its rest artwork. */
  {
    kml_button_t *b = a->kml->button[a->kml->paper_button_slot - 1];
    kml_offset_t o = b->shade_size.width ? b->shade_offset : b->offset;
    kml_size_t s = b->shade_size.width ? b->shade_size : b->size;
    bool rest = true;
    for (int row = 0; row < s.height && rest; row++)
      rest = !memcmp(a->pixels + (size_t)(o.y + row) * a->width + o.x,
                     a->base + (size_t)(o.y + row) * a->width + o.x, s.width * sizeof *a->pixels);
    CHECK(rest, "the paper button stayed pressed after OFF");
  }
  unsigned held = a->paper_lines;
  moved = frames(a, 120);
  CHECK(moved == 0 && a->paper_lines == held && !a->paper_pending,
        "after OFF the carriage moved %u frames and %u lines arrived", moved, a->paper_lines - held);

  /* ON again: nothing feeds by itself, and a click feeds one line. */
  slide(a, sw, TO_ON, 5);
  CHECK(!np_power_is_off(a->sim) && position(a, sw) == on, "the slide did not switch it on");
  moved = frames(a, 60);
  CHECK(moved == 0 && a->paper_lines == held, "switching ON moved the carriage %u frames", moved);
  click(a, x, y);
  frames(a, 120);
  CHECK(a->paper_lines == held + 1 && !a->paper_pending, "a click after ON fed %u lines",
        a->paper_lines - held);
  if (failures == start)
    printf("PASS HP-%s at %s speed: a click feeds one line; held, %u lines in three seconds with one waiting at most; OFF releases the button and rests the carriage; ON feeds nothing by itself\n",
           a->kml->model, speed == 0 ? "Maximum" : speed == 1 ? "1x" : "8x", fed);
}

/* The HP-19C and HP-10 print from the keyboard; OFF stops the line playing. */
static void keyboard_printer(np_app *a, int sw, int off) {
  int start = failures;
  const bool hp10 = !strcmp(a->kml->model, "10");
  /* OFF is at the start of the power switch: slide to it from ON's end. */
  const double TO_START[] = {0.9, 0.75, 0.6, 0.45, 0.3, 0.15};
  if (hp10) {
    /* The keys tests/embedded_paper.c prints with: 5 2 5 4, then PRINT. */
    sim_set_switch(a->sim, 2, 1);
    tap(a, 52); tap(a, 54); tap(a, 53); tap(a, 54);
    np_paper_clear(a);
    tap(a, 34);
  } else {
    /* MAN mode; 0 2 ENTER 3 + by the keyboard, then print x. */
    sim_set_switch(a->sim, 2, 0);
    sim_advance(a->sim, 300000);
    const int keys[] = {'0', '2', 13, '3', '+'};
    for (unsigned i = 0; i < sizeof keys / sizeof keys[0]; i++) {
      np_key(a, keys[i], true); sim_advance(a->sim, 1000);
      np_key(a, keys[i], false); sim_advance(a->sim, 100000);
    }
    np_paper_clear(a);
    tap(a, 65);
  }
  CHECK(a->paper_lines >= 1 && a->paper_pending >= 1, "the printed line: %u lines, %u waiting",
        a->paper_lines, a->paper_pending);
  unsigned held = a->paper_lines;
  a->dirty = true;
  np_render(a);
  snapshot(a);
  CHECK(frames(a, 6) >= 4, "the line's carriage did not start");
  slide(a, sw, TO_START, 6);
  CHECK(np_power_is_off(a->sim) && position(a, sw) == off, "the slide did not switch it off");
  CHECK(!a->paper_pending, "OFF left %u lines waiting", a->paper_pending);
  unsigned moved = frames(a, 120);
  CHECK(moved == 0 && a->paper_lines == held, "after OFF the carriage moved %u frames and %u lines arrived",
        moved, a->paper_lines - held);
  if (failures == start)
    printf("PASS HP-%s: OFF during a printed line rests the carriage\n", a->kml->model);
}

int main(int argc, char **argv) {
  if (argc != 3) return 2;
  np_app *a = np_open_rom(argv[1], argv[2]);
  if (!a) { fprintf(stderr, "FAIL %s: open: %s\n", argv[1], np_open_error()); return 1; }
  snprintf(model, sizeof model, "%s", a->kml->model);
  CHECK(np_set_render_size(a, 1005, 893) && np_render(a), "no face at 1005 x 893");
  if (failures) return 1;
  np_face_box cover = a->printer.geometry.cover;
  CHECK(a->printer.back && cover.w > 0 && cover.h > 0, "no moving carriage");
  if (failures) return 1;
  previous = calloc((size_t)cover.w * cover.h, sizeof *previous);
  if (!previous) return 1;
  snapshot(a);
  sim_advance(a->sim, 200000);
  int off = -1, on = -1, sw = -1;
  for (int i = 0; i < KML_MAX_SWITCH; i++)
    if (a->kml->kswitch[i] && np_power_switch(a->sim, i, &off, &on))
      sw = i;
  CHECK(sw >= 0 && off < on, "no OFF/ON power switch");
  if (!failures) {
    if (a->kml->has_paper_button) {
      keyboard_advance(a);
      const double speeds[] = {1.0, 8.0, 0};
      for (unsigned i = 0; i < sizeof speeds / sizeof speeds[0]; i++)
        topcat(a, speeds[i], sw, on);
    } else
      keyboard_printer(a, sw, off);
  }
  free(previous);
  np_close(a);
  if (failures) fprintf(stderr, "FAIL HP-%s: %d check(s)\n", model, failures);
  return failures ? 1 : 0;
}
