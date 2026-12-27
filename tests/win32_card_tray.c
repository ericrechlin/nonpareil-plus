/* SPDX-License-Identifier: GPL-2.0-or-later */
#include <windows.h>
#include <commctrl.h>
#include <commdlg.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "app.h"
#include "face.h"
static unsigned calculator_number;   /* No calculator switches in this test. */
#include "win32_cards.h"

#define CHECK(condition) do { if (!(condition)) { \
  fprintf(stderr, "HP-97 tray:%d: %s\n", __LINE__, #condition); exit(1); \
} } while (0)

static void snapshot(const char *path, const uint32_t *pixels, int w, int h) {
  FILE *out = fopen(path, "wb");
  CHECK(out);
  BITMAPFILEHEADER file = {.bfType=0x4d42,.bfOffBits=54,.bfSize=54+w*h*4};
  BITMAPINFOHEADER info = {.biSize=sizeof info,.biWidth=w,.biHeight=-h,.biPlanes=1,.biBitCount=32};
  CHECK(fwrite(&file, sizeof file, 1, out) == 1);
  CHECK(fwrite(&info, sizeof info, 1, out) == 1);
  CHECK(fwrite(pixels, sizeof *pixels, (size_t)w*h, out) == (size_t)w*h);
  CHECK(!fclose(out));
}

int main(int argc, char **argv) {
  CHECK(argc == 3 || argc == 4);
  np_app *app = np_open(argv[1]);
  CHECK(app);
  np_cl.app = &app;
  np_cl.libraries[0] = np_card_library_open(argv[2]);
  CHECK(np_cl.libraries[0]);
  np_cl.count = 1;
  size_t card = 0;
  while (card < np_card_count(np_cl.libraries[0]) &&
         strcmp(np_card_display_name(np_card_entry_at(np_cl.libraries[0], card)), "EE1-13A"))
    card++;
  CHECK(card < np_card_count(np_cl.libraries[0]));

  for (int halves = 2; halves <= 6; halves += 2) {
    int w = 300 * halves, h = 267 * halves;
    CHECK(np_set_render_size(app, w, h));
    np_card_geometry geometry;
    CHECK(np_cl_geometry(&geometry) && geometry.clip.stock);
    RECT content = {0,0,w,h};
    RECT band = np_cl_rect(geometry.band, content, app);
    int bw = band.right-band.left, bh = band.bottom-band.top;
    np_card_clip opening = np_cl_device_clip(&geometry.clip, content, app, band);
    uint8_t *coverage = malloc((size_t)bw*bh);
    CHECK(coverage && np_card_clip_mask(&opening, bw, bh, coverage));

    uint32_t *pixels, *empty = malloc((size_t)w*h*sizeof *empty);
    HDC dc = CreateCompatibleDC(NULL);
    HBITMAP bitmap = np_cl_card_dib(dc, w, h, &pixels);
    CHECK(dc && bitmap && pixels && empty);
    HGDIOBJ old = SelectObject(dc, bitmap);
    np_render(app);
    memcpy(empty, app->pixels, (size_t)w*h*sizeof *empty);

    for (int load = 0; load <= 1; load++) {
      char message[256];
      CHECK(load ? np_card_load_report(app, np_cl.libraries[0], card, message, sizeof message)
                 : np_card_show(app, np_cl.libraries[0], card, message, sizeof message));
      np_cl_clear_active();
      memcpy(pixels, empty, (size_t)w*h*sizeof *pixels);
      np_cl_paint(dc, content, content);
      GdiFlush();
      CHECK(np_cl.has_drawn);
      unsigned hidden = 0, visible = 0;
      for (int y = 0; y < bh; y++) {
        for (int x = 0; x < bw; x++) {
          size_t i = (size_t)(band.top+y)*w + band.left+x;
          bool different = ((pixels[i] ^ empty[i]) & 0xffffff) != 0;
          if (!coverage[(size_t)y*bw+x]) {
            CHECK(!different);
            hidden++;
          } else {
            visible += different;
          }
        }
      }
      CHECK(hidden && visible);
      printf("%dx%d %s: %u covered pixels match the empty tray, %u visible pixels changed\n",
             w, h, load ? "Load" : "Show", hidden, visible);
      if (argc == 4 && halves == 6 && load) {
        snapshot(argv[3], pixels, w, h);
        printf("band %ld %ld %d %d\n", band.left, band.top, bw, bh);
      }
      CHECK(np_card_remove(app));
    }

    SelectObject(dc, old);
    DeleteObject(bitmap);
    DeleteDC(dc);
    free(empty);
    free(coverage);
  }
  np_cl_close();
  np_close(app);
  return 0;
}
