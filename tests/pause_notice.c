/* SPDX-License-Identifier: GPL-2.0-or-later
 * The paused notice rule (native/pause_notice.h) and the
 * read-only probes that decide whether input was a calculator key.
 * usage: np-pause-notice-test <calculators root>
 */
#include "app.h"
#include "pause_notice.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#define CHECK(x) do { if (!(x)) { fprintf(stderr, "FAIL line %d: %s\n", __LINE__, #x); exit(1); } } while (0)
int main(int argc, char **argv) {
  CHECK(argc == 2);
  np_pause_notice n = {0};
  CHECK(!np_pause_notice_key(&n, false, true, 1000) && !np_pause_notice_visible(&n, false, 1000));
  CHECK(!np_pause_notice_key(&n, true, false, 1000) && !np_pause_notice_visible(&n, true, 1000));
  CHECK(np_pause_notice_key(&n, true, true, 1000));
  CHECK(np_pause_notice_visible(&n, true, 1000) && np_pause_notice_visible(&n, true, 1000 + NP_PAUSE_NOTICE_MS - 1));
  CHECK(!np_pause_notice_visible(&n, true, 1000 + NP_PAUSE_NOTICE_MS));
  CHECK(!np_pause_notice_visible(&n, false, 1001));            /* resumed: hidden */
  CHECK(np_pause_notice_key(&n, true, true, 2000) && np_pause_notice_visible(&n, true, 2000 + NP_PAUSE_NOTICE_MS - 1));
  np_pause_notice_clear(&n);
  CHECK(!np_pause_notice_visible(&n, true, 2001));
  const char *models[] = {"15c", "41cx", "35", "97"};
  for (unsigned m = 0; m < 4; m++) {
    char skin[4096]; snprintf(skin, sizeof skin, "%s/%s/%s.kml", argv[1], models[m], models[m]);
    np_app *a = np_open(skin); CHECK(a);
    sim_advance(a->sim, 50000); sim_stop(a->sim);
    uint64_t cycles = sim_get_cycle_count(a->sim);
    unsigned keys = 0;
    for (unsigned i = 0; i < KML_MAX_BUTTON; i++) {
      kml_button_t *b = a->kml->button[i];
      if (!b || b->virtual || b->size.width <= 0 || b->size.height <= 0) continue;
      CHECK(np_point_on_key(a, b->offset.x + b->size.width / 2, b->offset.y + b->size.height / 2));
      keys++;
    }
    CHECK(keys >= 30 && !np_point_on_key(a, -1, -1) && !np_point_on_key(a, a->width + 5, a->height + 5));
    CHECK(np_host_key_mapped(a, '2') && np_host_key_mapped(a, 13));
    CHECK(!np_host_key_mapped(a, 0x7fff));
    /* Probes never press a key or run the simulator. */
    CHECK(a->pressed == NP_NO_KEY && a->held_input_count == 0 && sim_get_cycle_count(a->sim) == cycles);
    printf("PASS %s: %u keys hit-tested, keyboard 2/Enter mapped, probes have no effect\n", models[m], keys);
    np_close(a);
  }
  CHECK(!np_point_on_key(NULL, 0, 0) && !np_host_key_mapped(NULL, '2'));
  puts("PASS paused notice shown only for calculator keys while paused, hidden after 2.5 s or on resume");
  return 0;
}
