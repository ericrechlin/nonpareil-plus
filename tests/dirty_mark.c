/* SPDX-License-Identifier: GPL-2.0-or-later */ /* Android draws a face only when np_needs_draw says so, so anything that changes
   what the face shows has to mark it. This drives one face as Android does and,
   after every tick, checks two things:

   1. nothing marked: a render from scratch must give the pixels already there;
   2. the display the simulator holds must be the one the app has, or a mark is
      on its way: a difference that lasts is a lost update.

   np_render alone proves neither: unmarked, it keeps the cached picture. */
#include "app.h"
#include "firmware.h"
#include "arch.h"
#include "digit_ops.h"
#include "proc_int.h"
#include "program_loader.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#define CHECK(x) do { if (!(x)) { fprintf(stderr, "FAIL line %d: %s\n", __LINE__, #x); exit(1); } } while (0)
/* Unmarked: nothing runs between asking np_needs_draw and the fresh render, so no difference is ever
   right. Lost: a Topcat scan stopped half way leaves digit 0 empty in the simulator for a moment
   (12 ticks of 1/60 s seen); a real loss lasts until the next change. */
#define UNMARKED_LIMIT 1
#define LOST_LIMIT 60
typedef struct {
  np_app *a;
  uint32_t *saved;
  size_t pixels;
  unsigned ticks, unmarked_ticks, draws, display_changes;
  unsigned stale, unsent, differing, unmarked_run, longest_unmarked, longest_lost;
  segment_bitmap_t last[15];
  const char *step;
} run;

static segment_bitmap_t held[15];
static void probe(void *ref, int n, segment_bitmap_t *s) {
  (void)ref;
  memset(held, 0, sizeof held);
  for (int i = 0; i < n && i < 15; i++)
    held[i] = s[i];
}
/* What the simulator would send now, without sending it to the app. */
static void read_simulator(np_app *a) {
  display_update_callback_fn_t *callback = a->sim->display_update_callback;
  void *ref = a->sim->display_update_callback_ref;
  a->sim->display_update_callback = probe;
  sim_send_display_update_to_gui(a->sim);
  a->sim->display_update_callback = callback;
  a->sim->display_update_callback_ref = ref;
}

static void tick(run *r) {
  np_app *a = r->a;
  /* the HP-75's cursor follows host time; here it follows the ticks */
  np_hp75_blink_hold((r->ticks / 30) & 1);
  np_tick(a, 1.0 / 60);
  r->ticks++;
  if (memcmp(a->display, r->last, sizeof r->last)) {
    memcpy(r->last, a->display, sizeof r->last);
    r->display_changes++;
  }
  if (np_needs_draw(a)) {
    np_render(a);
    r->draws++;
    r->unmarked_run = 0;
  } else {
    r->unmarked_ticks++;
    memcpy(r->saved, a->pixels, r->pixels * 4);
    a->dirty = true;
    np_render(a);
    if (memcmp(r->saved, a->pixels, r->pixels * 4)) {
      if (++r->unmarked_run > r->longest_unmarked)
        r->longest_unmarked = r->unmarked_run;
      if (r->unmarked_run == UNMARKED_LIMIT && !r->stale++)
        fprintf(stderr, "  first unmarked change: tick %u (%s)\n", r->ticks, r->step);
    } else
      r->unmarked_run = 0;
    /* what the phone still shows: the picture of the last draw */
    memcpy(a->pixels, r->saved, r->pixels * 4);
  }
  read_simulator(a);
  if (memcmp(held, a->display, sizeof held)) {
    if (++r->differing > r->longest_lost)
      r->longest_lost = r->differing;
    if (r->differing == LOST_LIMIT && !r->unsent++)
      fprintf(stderr, "  first lost display update: tick %u (%s)\n", r->ticks, r->step);
  } else
    r->differing = 0;
}
static void ticks(run *r, unsigned n) {
  while (n--)
    tick(r);
}
/* A host key (a character or a keyboard code), as a hardware keyboard sends it. */
static void key(run *r, int code, unsigned down, unsigned after) {
  np_key(r->a, code, true);
  ticks(r, down);
  if (np_has_rollover(r->a))
    np_key(r->a, code, false);
  else
    np_release(r->a);
  ticks(r, after);
}
/* A finger on a key of the face, by its KML number: np_key does not take those. */
static void face(run *r, int number, unsigned down, unsigned after) {
  np_app *a = r->a;
  for (int i = 0; i < KML_MAX_BUTTON; i++) {
    kml_button_t *b = a->kml->button[i];
    if (!b || (int)b->user_keycode != number || b->size.width <= 0 || b->size.height <= 0)
      continue;
    int x = b->offset.x + b->size.width / 2, y = b->offset.y + b->size.height / 2;
    np_pointer(a, x, y, true);
    ticks(r, down);
    np_pointer(a, x, y, false);
    ticks(r, after);
    return;
  }
  fprintf(stderr, "no face key %d\n", number);
  exit(1);
}

static uint32_t state = 7;
static unsigned draw_random(unsigned n) {
  state ^= state << 13;
  state ^= state >> 17;
  state ^= state << 5;
  return state % n;
}

/* Keys as a person might hit them, the face's switches now and then. */
static void random_input(run *r, unsigned events) {
  np_app *a = r->a;
  int codes[KML_MAX_BUTTON], n = 0, switches[KML_MAX_SWITCH], m = 0;
  for (int i = 0; i < KML_MAX_BUTTON; i++)
    if (a->kml->button[i] && a->kml->button[i]->size.width > 0 && a->kml->button[i]->size.height > 0)
      codes[n++] = (int)a->kml->button[i]->user_keycode;
  for (int i = 0; i < KML_MAX_SWITCH; i++)
    if (a->kml->kswitch[i])
      switches[m++] = i;
  CHECK(n);
  for (unsigned e = 0; e < events; e++) {
    if (m && !draw_random(25)) {
      kml_switch_t *s = a->kml->kswitch[switches[draw_random((unsigned)m)]];
      int x = s->offset.x + (int)draw_random((unsigned)s->size.width);
      int y = s->offset.y + (int)draw_random((unsigned)s->size.height);
      np_pointer(a, x, y, true);
      ticks(r, 6);
      np_pointer(a, x, y, false);
      ticks(r, 20);
    } else
      face(r, codes[draw_random((unsigned)n)], 3 + draw_random(8), draw_random(30));
  }
}

int main(int argc, char **argv) {
  CHECK(argc >= 2 && argc <= 3);
  np_app *a = np_open(argv[1]);
  CHECK(a);
  run r = {.a = a, .pixels = (size_t)a->width * a->height, .step = "power on"};
  r.saved = malloc(r.pixels * 4);
  CHECK(r.saved);
  if (argc == 3)
    CHECK(np_firmware_select(a, argv[2]));
  ticks(&r, 180);
  const char *model = a->kml->model;
  bool voyager = !strcmp(model, "10c") || !strcmp(model, "11c") || !strcmp(model, "12c") ||
                 !strcmp(model, "15c") || !strcmp(model, "16c");
  if (voyager) {
    face(&r, 41, 6, 120); /* ON */
    face(&r, 35, 6, 60);  /* clear the memory message */
  }
  unsigned booted = r.display_changes;

  r.step = "digits and divide by zero";
  const int sum[] = {'1', 13, '0', '/'};
  for (unsigned i = 0; i < sizeof sum / sizeof *sum; i++)
    key(&r, sum[i], 6, 20);
  ticks(&r, 180);

  r.step = "program";
  static np_program program;
  char listing[] = "01  LBL 1\n02  1\n03  +\n04  PSE\n05  GTO 1\n", error[256];
  bool loaded = false;
  if (np_program_read_listing(listing, np_firmware_listing_model(a), false, &program, error, sizeof error)) {
    np_prog_options options = {.clear = true, .recover = true};
    static np_prog_report report;
    np_program_load(a, &program, &options, &report);
    loaded = report.status == NP_PROG_OK;
  }
  if (loaded) {
    int rs = !strcmp(model, "97") ? 51 : !strcmp(model, "19c") || !strcmp(model, "95c") ? 64
             : voyager ? 31 : !strcmp(model, "67") || !strcmp(model, "55") || !strcmp(model, "65") ? 84 : 74;
    ticks(&r, 120);
    ticks(&r, 60);
    unsigned before = r.display_changes;
    face(&r, rs, 6, 600);
    unsigned changes = r.display_changes - before;
    printf("  program: %u display changes in 10 s\n", changes);
    CHECK(changes >= 4); /* it counts and pauses: a still display means it never ran */
    face(&r, rs, 6, 60);
  }

  r.step = "random input";
  random_input(&r, 250);
  r.step = "idle";
  ticks(&r, 600);

  printf("%s%s%s: %u ticks, %u drawn, %u checked unmarked, %u display changes (%u at power on), "
         "%u unmarked changes (longest %u ticks), %u lost updates (longest %u ticks)\n",
         model, argc == 3 ? " " : "", argc == 3 ? argv[2] : "", r.ticks, r.draws, r.unmarked_ticks,
         r.display_changes, booted, r.stale, r.longest_unmarked, r.unsent, r.longest_lost);
  free(r.saved);
  np_close(a);
  return r.stale || r.unsent || !r.display_changes || !r.unmarked_ticks;
}
