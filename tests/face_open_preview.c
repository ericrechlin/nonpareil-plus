/* SPDX-License-Identifier: GPL-2.0-or-later */
/* On Android an adaptive face opens as a thumbnail of its design
 * (np_set_open_preview), so a selection paints the full face once, at the view's size.
 *
 *   np-face-open-preview-test <adaptive skin.kml> <bitmap skin.kml>
 *
 * Opened as a preview the face's longer side is 320 pixels at its design ratio, and it renders.
 * Laid out at a view's size it is exactly what the face opened at its design size gives at that
 * size: the same pixels, key rectangles and display. Selecting the skin for a running calculator
 * (np_select_skin) opens the candidate the same way. Without the preview a face opens at its
 * design size, as before. */
#include "app.h"
#include "face.h"
#include "skin_switch.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

static int failures;
#define CHECK(c, ...)                                                          \
  do {                                                                         \
    if (!(c)) {                                                                \
      fprintf(stderr, "FAIL %d: %s: ", __LINE__, #c);                          \
      fprintf(stderr, __VA_ARGS__);                                            \
      fputc('\n', stderr);                                                     \
      failures++;                                                              \
    }                                                                          \
  } while (0)

int main(int argc, char **argv) {
  if (argc != 3) {
    fprintf(stderr, "usage: np-face-open-preview-test ADAPTIVE.kml BITMAP.kml\n");
    return 2;
  }
  np_app *plain = np_open(argv[1]);
  CHECK(plain && plain->face, "open %s", argv[1]);
  if (!plain || !plain->face)
    return 1;
  int dw = np_face_design_width(plain->face), dh = np_face_design_height(plain->face);
  CHECK(plain->width == dw && plain->height == dh, "without the preview the face opens at its design size");

  np_set_open_preview(true);
  np_app *preview = np_open(argv[1]);
  CHECK(preview && preview->face, "open as a preview");
  if (!preview)
    return 1;
  int longer = preview->width > preview->height ? preview->width : preview->height;
  CHECK(longer == 320, "the preview's longer side is %d", longer);
  CHECK(abs(preview->width * dh - preview->height * dw) <= (dw > dh ? dw : dh),
        "the preview keeps the design ratio (%dx%d for %dx%d)", preview->width, preview->height, dw, dh);
  CHECK(np_render(preview), "the preview renders");

  const int sizes[][2] = {{1200, 1000}, {900, 1600}};
  for (int s = 0; s < 2; s++) {
    int w = sizes[s][0], h = sizes[s][1];
    CHECK(np_set_render_size(plain, w, h) && np_set_render_size(preview, w, h), "lay out at %dx%d", w, h);
    plain->dirty = preview->dirty = true;
    np_render(plain);
    np_render(preview);
    CHECK(plain->width == preview->width && plain->height == preview->height &&
          !memcmp(plain->pixels, preview->pixels, (size_t)plain->width * plain->height * 4),
          "at %dx%d the face is the same as when opened at its design size", w, h);
    CHECK(!memcmp(&plain->kml->display_offset, &preview->kml->display_offset, sizeof plain->kml->display_offset) &&
          !memcmp(&plain->kml->display_size, &preview->kml->display_size, sizeof plain->kml->display_size),
          "the display is placed the same at %dx%d", w, h);
    for (int b = 0; b < plain->kml->button_count; b++) {
      kml_button_t *p = plain->kml->button[b], *q = preview->kml->button[b];
      if (!p || !q)
        continue;
      CHECK(p->offset.x == q->offset.x && p->offset.y == q->offset.y && p->size.width == q->size.width &&
            p->size.height == q->size.height, "key %d is placed the same at %dx%d", b, w, h);
    }
  }

  /* Selecting the skin for a running calculator opens its candidate as a preview too: the
   * running calculator then shows the thumbnail until the view sets its size. */
  char error[512];
  CHECK(np_select_skin(preview, argv[1], error, sizeof error), "select the skin: %s", error);
  longer = preview->width > preview->height ? preview->width : preview->height;
  CHECK(longer == 320, "the selected skin shows its preview (longer side %d)", longer);
  np_set_open_preview(false);
  np_set_keymap_labels(preview, true);
  CHECK(np_select_skin(preview, argv[2], error, sizeof error), "select bitmap: %s", error);
  CHECK(!preview->keymap_offered && !preview->guise_root, "bitmap drops the adaptive face's settings");
  for (int i = 0; i < KML_MAX_SWITCH; i++)
    CHECK(!preview->switch_dx[i] && !preview->switch_dy[i], "bitmap switch %d has no paint offset", i);
  np_app *fresh = np_open(argv[1]);
  CHECK(np_select_skin(preview, argv[1], error, sizeof error), "select adaptive: %s", error);
  CHECK(np_keymap_labels(preview), "the keyboard label choice survives the bitmap skin");
  CHECK(fresh && fresh->guise_root && preview->guise_root && !strcmp(fresh->guise_root, preview->guise_root),
        "the selected skin has its own faceplates folder");
  CHECK(fresh && !memcmp(fresh->switch_dx, preview->switch_dx, sizeof fresh->switch_dx) &&
        !memcmp(fresh->switch_dy, preview->switch_dy, sizeof fresh->switch_dy),
        "the switches have the same offsets as on a newly opened face");
  if (fresh) {
    np_set_keymap_labels(fresh, true);
    CHECK(fresh->width == preview->width && fresh->height == preview->height &&
          !memcmp(fresh->base, preview->base, (size_t)fresh->width * fresh->height * 4),
          "the selected skin repaints the keyboard labels");
    np_close(fresh);
  }
  np_close(preview);
  np_close(plain);
  if (!failures)
    printf("PASS adaptive faces open as a 320-pixel preview and lay out at the view's size exactly as "
           "when opened at their design size\n");
  return failures != 0;
}
