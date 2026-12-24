/* SPDX-License-Identifier: GPL-2.0-or-later */
#include "card_library.h"
#include "card_vector.h"
#include "face.h"
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#ifdef _WIN32
#include <windows.h>
#include <windowsx.h>
#include <commctrl.h>
#include <commdlg.h>
#include "win32_cards.h"

/* Use the same GDI painter for library entries without a vector sidecar. */
static bool text_contained(np_app *app, const np_card_entry *entry, const np_card_geometry *g,
                           const uint8_t *mask) {
  RECT band = {g->band.x,g->band.y,g->band.x+g->band.w,g->band.y+g->band.h};
  RECT content = {0,0,app->width,app->height};
  BITMAPINFO info = {0};
  info.bmiHeader.biSize = sizeof(BITMAPINFOHEADER);
  info.bmiHeader.biWidth = g->band.w;
  info.bmiHeader.biHeight = -g->band.h;
  info.bmiHeader.biPlanes = 1;
  info.bmiHeader.biBitCount = 32;
  uint32_t *pixels = NULL;
  HDC dc = CreateCompatibleDC(NULL);
  HBITMAP bitmap = dc ? CreateDIBSection(dc,&info,DIB_RGB_COLORS,(void **)&pixels,NULL,0) : NULL;
  if (!bitmap) {
    if (dc) DeleteDC(dc);
    return false;
  }
  HGDIOBJ previous = SelectObject(dc,bitmap);
  size_t n = (size_t)g->band.w * g->band.h;
  memset(pixels,0,n * sizeof *pixels);
  OffsetRect(&content,-band.left,-band.top);
  OffsetRect(&band,-band.left,-band.top);
  snprintf(app->slot.title,sizeof app->slot.title,"%s",entry->title);
  snprintf(app->slot.name,sizeof app->slot.name,"%s",np_card_display_name(entry));
  memcpy(app->slot.labels,entry->key_labels,sizeof app->slot.labels);
  app->slot.clipped = 0;
  np_cl_paint_text(dc,app,content,band,g);
  GdiFlush();
  app->slot.clipped = 3;
  np_cl_clip_text(dc,band,np_card_band_hp65(app),app->slot.clipped);
  bool any = false, ok = true;
  for (size_t i = 0; i < n; i++) {
    uint32_t rgb = pixels[i] & 0xffffffu;
    if (!rgb || rgb == (NP_CARD_STOCK & 0xffffffu)) continue;
    if (mask[i] != 255 || !PtVisible(dc,i % g->band.w,i / g->band.w)) ok = false;
    any = true;
  }
  SelectObject(dc,previous);
  DeleteObject(bitmap);
  DeleteDC(dc);
  return any && ok;
}
#endif

/* Compare before compositing. A bezel may cover print on the full stock,
   including the code marks along its edge. */
static bool contained(const uint32_t *art, const uint32_t *stock, const uint8_t *mask,
                      size_t n, bool covered_stock) {
  bool ink = false;
  for (size_t i = 0; i < n; i++) {
    if (art[i] == stock[i]) continue;
    if ((!covered_stock && mask[i] != 255) || stock[i] >> 24 != 255 || art[i] >> 24 != 255)
      return false;
    if (mask[i] == 255) ink = true;
  }
  return ink;
}

int main(int argc, char **argv) {
  bool hp65 = argc > 1 && !strcmp(argv[1],"--hp65");
  if (hp65) { argc--; argv++; }
  if (argc < 5) return 2;
  np_app *a = np_open_rom(argv[2],argv[3]);
  if (!a) {
    fprintf(stderr,"%s\n",np_open_error());
    return 1;
  }
  const int sizes[][2] = {{812,1509},{412,819},{1450,833},{900,650},{916,810},{1090,660}};
  int layout = atoi(argv[1]);
  bool desktop = !strcmp(a->kml->model,"97");
  bool compact = layout >= 6;
  if (compact) layout -= 6;
  if (layout < 0 || layout >= (int)(sizeof sizes / sizeof sizes[0])) return 2;
  char orientation = layout < 2 ? 'P' : 'L';
  if (!desktop) np_set_orientation_lock(a,orientation);
  if (compact) {
    if (!np_has_compact(a)) return 77;
    np_set_compact(a,true);
    if (!np_compact(a)) return 1;
  }
  if (a->face && !np_set_render_size(a,sizes[layout][0],sizes[layout][1])) return 1;
  np_card_rect keys[5] = {0};
  for (int j = 0; j < a->kml->button_count; j++) {
    const kml_button_t *b = a->kml->button[j];
    if (b && b->user_keycode >= 11 && b->user_keycode <= 15)
      keys[b->user_keycode - 11] = (np_card_rect){b->offset.x,b->offset.y,b->size.width,b->size.height};
  }
  np_card_geometry g;
  if (!np_card_geometry_make_skin(a,keys,&g)) return 1;
  if (g.clip.count && !g.clip.stock && !hp65) {
    double left = g.clip.point[0].x, right = left;
    for (int i = 1; i < g.clip.count; i++) {
      left = fmin(left,g.clip.point[i].x);
      right = fmax(right,g.clip.point[i].x);
    }
    g.band.x = (int)floor(left);
    g.band.w = (int)ceil(right) - g.band.x;
    for (int i = 0; i < g.clip.count; i++) {
      g.clip.point[i].x -= g.band.x;
      g.clip.point[i].y -= g.band.y;
    }
  } else if (g.clip.count) {
    for (int i = 0; i < g.clip.count; i++) {
      g.clip.point[i].x -= g.band.x;
      g.clip.point[i].y -= g.band.y;
    }
  } else {
    const int *inset = g.insets;
    g.clip = (np_card_clip){.count=4,.point={{inset[0],0},{g.band.w-inset[1],0},
                                          {g.band.w-inset[2],g.band.h},{inset[3],g.band.h}}};
  }
  double first = keys[0].x + keys[0].w * 0.5 - g.band.x;
  double last = keys[4].x + keys[4].w * 0.5 - g.band.x;
  size_t n = (size_t)g.band.w * g.band.h;
  uint8_t *mask = malloc(n);
  uint32_t *art = malloc(n * sizeof *art), *stock = malloc(n * sizeof *stock);
  if (!mask || !art || !stock || !np_card_clip_mask(&g.clip,g.band.w,g.band.h,mask)) return 1;
  size_t partial = 0;
  for (size_t i = 0; i < n; i++) partial += mask[i] > 0 && mask[i] < 255;
  if (!hp65 && !desktop && !partial) return 1;

  /* The holder is fixed for this run. Reuse the previous blank only if
     every stock attribute, including the cuts and rotation, is unchanged. */
  np_card_vector previous = {0};
  unsigned cards = 0, legends = 0, text_cards = 0, failures = 0;
  for (int j = 4; j < argc; j++) {
    np_card_library *lib = np_card_library_open(argv[j]);
    if (!lib) return 1;
    for (size_t i = 0; i < np_card_count(lib); i++) {
      const np_card_entry *entry = np_card_entry_at(lib,i);
      if (hp65 ? entry->kind != NP_CARD_HP65_PROG : !np_card_compatible(a,entry)) continue;
      char path[4096];
      np_card_vector card;
      if (!np_card_data_path(lib,i,path,sizeof path)) return 1;
      bool original = np_card_vector_load_sidecar(path,&card);
      if (hp65) {
        char message[256];
        if (!np_card_show(a,lib,i,message,sizeof message)) return 1;
        np_card_vector_slot(a,&card,original);
        if (!card.source_hp65 || !card.hp65) return 1;
        text_cards += !original;
      } else if (!original) {
        text_cards++;
#ifdef _WIN32
        if (!text_contained(a,entry,&g,mask)) {
          fprintf(stderr,"HP-%s %s: text missing or outside the holder\n",a->kml->model,entry->card);
          failures++;
        }
#endif
        continue;
      }
      cards++;
      /* A library card is prerecorded, always write-protected: both corners cut, the
         smallest stock, whatever its medium's own flag says. */
      if (card.tab_intact[0] || card.tab_intact[1]) {
        fprintf(stderr,"HP-%s %s: a library card drawn with a corner intact\n",a->kml->model,entry->card);
        failures++;
      }
      np_card_vector blank = card;
      memset(blank.title,0,sizeof blank.title);
      memset(blank.id,0,sizeof blank.id);
      memset(blank.label,0,sizeof blank.label);
      blank.graphic_count = 0;
      memset(blank.graphic,0,sizeof blank.graphic);
      blank.star = false;
      if (hp65) {
        blank.edge[0] = 0;
        blank.legend_count = 0;
        blank.code65 = blank.pac = blank.card = 0;
      }
      np_card_ink_report report;
      if (!np_card_vector_audit_holder(&card,art,g.band.w,g.band.h,!desktop,first,last,&g.clip,&report)) return 1;
      if (cards == 1 || memcmp(&blank,&previous,sizeof blank)) {
        if (!np_card_vector_inserted_in_holder(&blank,stock,g.band.w,g.band.h,!desktop,first,last,&g.clip)) return 1;
        previous = blank;
      }
      bool inside = contained(art,stock,mask,n,g.clip.stock);
      if ((!hp65 && (!report.placed || report.omitted)) || !inside) {
        fprintf(stderr,"HP-%s %dx%d %s: placed %u, omitted %u, raster %s\n",
                a->kml->model,sizes[layout][0],sizes[layout][1],entry->card,
                report.placed,report.omitted,inside ? "inside" : "missing or outside");
        failures++;
      }
      legends += report.placed;
      np_card_vector_free(&card);
    }
    np_card_library_close(lib);
  }
  if (hp65)
    printf("%s HP-%s %s %c%s %dx%d: %u sides with contained ink (%u catalog drawings)\n",
           failures ? "FAIL" : "PASS",a->kml->model,a->face ? "adaptive" : "bitmap",orientation,
           compact ? " Compact" : "",a->width,a->height,cards,cards-text_cards);
  else
  printf("%s HP-%s %c %dx%d: %u drawn sides, %u printed groups, %u text-only sides, %zu partial coverage pixels\n",
         failures ? "FAIL" : "PASS",a->kml->model,orientation,sizes[layout][0],sizes[layout][1],
         cards,legends,text_cards,partial);
  free(art);
  free(stock);
  free(mask);
  np_close(a);
  return failures || (hp65 ? cards != 559 : !cards || !legends);
}
