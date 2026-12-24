/* SPDX-License-Identifier: GPL-2.0-or-later */
/* np_control_at: np_point_on_key (pause_notice.h) plus switches; the hit test front ends use to keep key presses apart from
   swipes (Android). It must agree
   with what a pointer press actually does: every non-virtual key and switch is
   a control, the display and the bare faceplate are not, and an adaptive face
   is hit-tested at its current render size.
     np-control-at-test <35.kml> <10.kml> <15c-adaptive/15c.kml> */
#include "app.h"
#include "face.h"
#include <assert.h>
#include <stdio.h>
#include <string.h>
static int keys(np_app *a) {
  int n = 0;
  for (int i = 0; i < KML_MAX_BUTTON; i++) {
    kml_button_t *b = a->kml->button[i];
    if (!b || b->virtual) continue;
    int x = b->offset.x + b->size.width / 2, y = b->offset.y + b->size.height / 2;
    assert(np_control_at(a, x, y) && np_point_on_key(a, x, y));
    /* The press path agrees: a press there holds that key. */
    np_pointer(a, x, y, true);
    assert(a->pressed == b->user_keycode);
    np_pointer(a, 0, 0, false);
    n++;
  }
  return n;
}
static void display_and_face(np_app *a) {
  int dx = a->kml->display_offset.x + a->kml->display_size.width / 2;
  int dy = a->kml->display_offset.y + a->kml->display_size.height / 2;
  assert(!np_control_at(a, dx, dy));
  assert(!np_control_at(a, -1, -1) && !np_control_at(a, a->width + 5, a->height + 5));
  /* Some faceplate pixel outside every key and switch exists and is not a control. */
  int bare = 0;
  for (int y = 0; y < a->height && !bare; y += 3)
    for (int x = 0; x < a->width && !bare; x += 3) {
      bool hit = false;
      for (int i = 0; i < KML_MAX_BUTTON && !hit; i++) {
        kml_button_t *b = a->kml->button[i];
        hit = b && !b->virtual && x >= b->offset.x && y >= b->offset.y &&
              x < b->offset.x + b->size.width && y < b->offset.y + b->size.height;
      }
      for (int i = 0; i < KML_MAX_SWITCH && !hit; i++) {
        kml_switch_t *s = a->kml->kswitch[i];
        hit = s && x >= s->offset.x && y >= s->offset.y &&
              x < s->offset.x + s->size.width && y < s->offset.y + s->size.height;
      }
      if (!hit) { assert(!np_control_at(a, x, y)); bare = 1; }
    }
  assert(bare);
}
int main(int argc, char **argv) {
  assert(!np_control_at(NULL, 0, 0));
  if (argc != 4) { puts("SKIP np_control_at: prepared calculators not given"); return 77; }
  np_app *a = np_open(argv[1]);
  assert(a && np_render(a));
  int n = keys(a);
  display_and_face(a);
  printf("PASS HP-35: %d keys are controls and press that key; display and faceplate are not\n", n);
  np_close(a);

  /* HP-10: the power and mode switches count as controls. */
  a = np_open(argv[2]);
  assert(a && np_render(a));
  int switches = 0;
  for (int i = 0; i < KML_MAX_SWITCH; i++) {
    kml_switch_t *s = a->kml->kswitch[i];
    if (!s) continue;
    int x = s->offset.x + s->size.width / 2, y = s->offset.y + s->size.height / 2;
    /* A switch is a control (no swipe) but not a key (no paused notice). */
    assert(np_control_at(a, x, y) && !np_point_on_key(a, x, y));
    switches++;
  }
  assert(switches > 0);
  n = keys(a);
  display_and_face(a);
  printf("PASS HP-10: %d switches and %d keys are controls\n", switches, n);
  np_close(a);

  /* Adaptive 15C: hit tests follow the face laid out at each render size. */
  a = np_open(argv[3]);
  assert(a && np_is_adaptive(a));
  const int sizes[][2] = {{1080, 1584}, {1920, 765}};
  for (int s = 0; s < 2; s++) {
    assert(np_set_render_size(a, sizes[s][0], sizes[s][1]) && np_render(a));
    n = keys(a);
    assert(n == 39);
    display_and_face(a);
    printf("PASS adaptive 15C %dx%d: 39 keys are controls at the resolved layout\n", sizes[s][0], sizes[s][1]);
  }
  np_close(a);
  return 0;
}
