/* SPDX-License-Identifier: GPL-2.0-or-later
 * np-switch-positions-test BASE_KML SKIN_KML: click every switch position the skin places. Each selects
 * itself, at its middle and its corners. Only a slide turns off power. Prints "positions N failures N". */
#include "app.h"
#include "power_switch.h"
#include "skin_switch.h"
#include <stdio.h>

static int failures;
static int at(np_app *a, int sw) {
  uint8_t position = 255;
  sim_get_switch(a->sim, (uint8_t)sw, &position);
  return position;
}
static void click(np_app *a, int x, int y) {
  np_pointer(a, x, y, true);
  np_pointer(a, x, y, false);
}
static void expect(np_app *a, int sw, int want, const char *what, int position) {
  if (at(a, sw) == want) return;
  failures++;
  printf("switch %d, %s position %d: at %d, not at %d\n", sw, what, position, at(a, sw), want);
}

int main(int argc, char **argv) {
  if (argc != 3) return 2;
  char error[512] = "";
  np_app *a = np_open(argv[1]);
  if (!a || !np_select_skin(a, argv[2], error, sizeof error)) {
    fprintf(stderr, "%s\n", a ? error : np_open_error());
    return 1;
  }
  int count = 0;
  for (int i = 0; i < KML_MAX_SWITCH; i++) {
    const kml_switch_t *sw = a->kml->kswitch[i];
    if (!sw) continue;
    int off = -1, on = -1, w = 0, h = 0, last = -1;
    bool power = np_power_switch(a->sim, i, &off, &on);
    for (int p = 0; p < KML_MAX_SWITCH_POSITION; p++)
      if (sw->position[p] && sw->position[p]->has_offset) {
        last = p;
        w = sw->has_label[p] ? sw->label_size[p].width : sw->size.width;
        h = sw->has_label[p] ? sw->label_size[p].height : sw->size.height;
      }
    for (int p = 0; p <= last; p++) {
      if (!sw->position[p] || !sw->position[p]->has_offset) continue;
      count++;
      int x = sw->position[p]->offset.x, y = sw->position[p]->offset.y;
      int other = p ? 0 : last;
      const int points[5][2] = {{x + w / 2, y + h / 2}, {x, y}, {x + w - 1, y}, {x, y + h - 1}, {x + w - 1, y + h - 1}};
      for (int n = 0; n < 5; n++) {
        sim_set_switch(a->sim, (uint8_t)i, (uint8_t)other);
        if (!np_control_at(a, points[n][0], points[n][1])) {
          failures++;
          printf("switch %d position %d: no control there\n", i, p);
        }
        click(a, points[n][0], points[n][1]);
        expect(a, i, power && p == off ? other : p, "click on", p);
      }
    }
    if (power && last > 0) {
      const kml_offset_t from = sw->position[on]->offset, to = sw->position[off]->offset;
      sim_set_switch(a->sim, (uint8_t)i, (uint8_t)on);
      np_pointer(a, from.x + w / 2, from.y + h / 2, true);
      np_pointer_move(a, 0, to.x + w / 2, to.y + h / 2);
      np_pointer(a, to.x + w / 2, to.y + h / 2, false);
      expect(a, i, off, "slide to", off);
    }
  }
  printf("positions %d failures %d\n", count, failures);
  np_close(a);
  return failures != 0;
}
