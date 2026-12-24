/* SPDX-License-Identifier: GPL-2.0-or-later */
#include "lite_features.h"
#include "paper_render.h"
#include "resample.h"
#include "paper_text.h"
#include <math.h>
#include <stdlib.h>
#include <string.h>

static bool intersects(kml_offset_t a,kml_size_t size,kml_offset_t b,kml_size_t other) {
  return other.width>0 && other.height>0 && a.x<b.x+other.width &&
    b.x<a.x+size.width && a.y<b.y+other.height && b.y<a.y+size.height;
}
bool np_paper_region_valid(const kml_t *k,int width,int height,bool controls) {
  if(!k)return false;
  if(!k->has_paper)return true;
  kml_offset_t p=k->paper_offset;kml_size_t s=k->paper_size;
  if(p.x<0 || p.y<0 || s.width<=0 || s.height<=0 || p.x>width || p.y>height ||
     s.width>width-p.x || s.height>height-p.y)return false;
  if(!controls)return true;
  if(intersects(p,s,k->display_offset,k->display_size))return false;
  for(int i=0;i<KML_MAX_BUTTON;i++)if(k->button[i] &&
    intersects(p,s,k->button[i]->offset,k->button[i]->size))return false;
  for(int i=0;i<KML_MAX_SWITCH;i++)if(k->kswitch[i] &&
    intersects(p,s,k->kswitch[i]->offset,k->kswitch[i]->size))return false;
  return true;
}
int np_paper_dot_rows(const kml_t *k) {
  if(!k || !k->has_paper || k->paper_size.width<=0 || k->paper_size.height<=0)return 0;
  return (k->paper_size.height*NP_PAPER_WIDTH+k->paper_size.width-1)/k->paper_size.width;
}
/* Roll row `row` (0 = the top of the blank lead): the ink of one printed
   column is bit (row%10 - 2) of its byte, at rows 2..9 of its line's slot;
   the lead and every slot's two feed rows are paper. */
static uint32_t paper_dot(const np_app *a,unsigned lines,int row,int x) {
  int in_slot=row-NP_PAPER_LEAD_ROWS;
  bool ink=a->paper && in_slot>=0 && in_slot<(int)lines*NP_PAPER_SLOT_ROWS &&
    np_paper_slot_ink(a->paper[(in_slot/NP_PAPER_SLOT_ROWS)*NP_PAPER_WIDTH+x],in_slot%NP_PAPER_SLOT_ROWS);
  return ink?0xff202020:0xfffffff8;
}
bool np_paper_dots(const np_app *a,uint32_t *out,int rows) {
  if(!a || !a->kml || !out || rows<=0 || rows!=np_paper_dot_rows(a->kml))return false;
  /* The roll is the blank lead, then each logical line's slot of two blank
     feed rows above eight dot rows, as the separate paper view and the
     exports show it; the full tape itself is never modified. */
  unsigned lines=a->paper_lines>NP_PAPER_LINES?NP_PAPER_LINES:a->paper_lines;
  int first=np_paper_tape_rows(lines)-rows;
  for(int y=0;y<rows;y++)
    for(int x=0;x<NP_PAPER_WIDTH;x++)
      out[(size_t)y*NP_PAPER_WIDTH+x]=paper_dot(a,lines,first+y,x);
  return true;
}
int np_paper_visible_dot_rows(const np_app *a) {
  if(!a || !a->kml || !a->kml->has_paper || (a->kml->paper_after_print && !a->paper_lines))return 0;
  int rows=np_paper_dot_rows(a->kml);
  unsigned lines=a->paper_lines>NP_PAPER_LINES?NP_PAPER_LINES:a->paper_lines;
  int tape=np_paper_tape_rows(lines);
  return tape<rows?tape:rows;  /* a cleared paper shows the blank lead line */
}
int np_paper_visible_top(const kml_t *k, int visible_rows) {
  if(!k || !k->has_paper || visible_rows<=0)return k?k->paper_size.height:0;
  /* Visible skin rows are those whose dot-from-bottom index is below
     visible_rows; the first such row from the top is h - ceil(v*w/168). */
  long w=k->paper_size.width, h=k->paper_size.height;
  long m=((long)visible_rows*w+NP_PAPER_WIDTH-1)/NP_PAPER_WIDTH;
  long top=h-m;
  return top<0?0:(int)top;
}
/* 440 ms to expose the dots, then 110 ms to feed and return, or about
   1.82 lines/s. Advance the visual queue without holding the simulated CPU. */
static const double sweep = 0.44, cycle = NP_PAPER_CYCLE;

typedef struct {
  np_resample_cache cache;
  const uint32_t *pixels;
  uint64_t raster_revision;
  unsigned first, count, revision;
  bool font;
  int height;
} ink_band;

struct np_printer_ink {
  ink_band printed, active;
};

void np_paper_art_free(np_face_printer *printer) {
  if (printer->ink) {
    np_resample_free(&printer->ink->printed.cache);
    np_resample_free(&printer->ink->active.cache);
    free(printer->ink);
  }
  free(printer->back);
  free(printer->head);
  free(printer->front);
  *printer = (np_face_printer){0};
}

void np_paper_motion_reset(np_app *a) {
  a->paper_pending = 0;
  a->paper_elapsed = 0;
  a->paper_dirty = false;
}

void np_paper_line_arrived(np_app *a) {
  /* A pointer held on the paper advance clicks again one carriage cycle after
     the line it fed has arrived (native/app.c). */
  if (np_paper_button_held(a))
    a->paper_button_wait = NP_PAPER_CYCLE;
  if (!a->printer.back) {
    a->dirty = true;
    return;
  }
  if (a->paper_pending < a->paper_lines)
    a->paper_pending++;
  else
    a->paper_elapsed = 0; /* the retained tape rolled past the active line */
  a->paper_dirty = true;
}

void np_paper_tick(np_app *a, double seconds) {
  if (!a->paper_pending)
    return;
  a->paper_elapsed += seconds;
  while (a->paper_pending && a->paper_elapsed >= cycle) {
    a->paper_pending--;
    a->paper_elapsed -= cycle;
  }
  if (!a->paper_pending)
    a->paper_elapsed = 0;
  a->paper_dirty = true;
}

static double paper_feed(const np_app *a) {
  return fmax(0, (a->paper_elapsed - sweep) / (cycle - sweep));
}

static int moving_paper_top(const np_app *a, double feed) {
  const np_face_printhead *head = &a->printer.geometry;
  unsigned done = a->paper_lines - a->paper_pending;
  /* A freshly torn roll is flush with the exit. The section from the
     carriage to the exit is already threaded inside the printer. */
  int exit = a->kml->paper_offset.y + a->kml->paper_size.height;
  return exit - (int)lround((done + feed) * NP_PAPER_SLOT_ROWS * head->pitch);
}

bool np_printed_paper_at(const np_app *a, int x, int y) {
  if (!a || !a->paper_lines || !a->kml || !a->kml->has_paper) return false;
  kml_offset_t p = a->kml->paper_offset;
  kml_size_t s = a->kml->paper_size;
  if (a->printer.back)
    return x >= p.x && x < p.x + s.width && y >= p.y &&
           y >= moving_paper_top(a, paper_feed(a)) && y < a->printer.geometry.ink_bottom;
  int top = np_paper_visible_top(a->kml, np_paper_visible_dot_rows(a));
  return x >= p.x && x < p.x + s.width && y >= p.y + top && y < p.y + s.height;
}

bool np_paper_visible_dots(const np_app *a,uint32_t *out,int visible_rows) {
  if(!a || !a->kml || !out || visible_rows<=0 || visible_rows>np_paper_dot_rows(a->kml))return false;
  unsigned lines=a->paper_lines>NP_PAPER_LINES?NP_PAPER_LINES:a->paper_lines;
  /* The bottom visible_rows rows of the roll (a cleared roll is its blank lead). */
  int first=np_paper_tape_rows(lines)-visible_rows;
  for(int y=0;y<visible_rows;y++)
    for(int x=0;x<NP_PAPER_WIDTH;x++)
      out[(size_t)y*NP_PAPER_WIDTH+x]=paper_dot(a,lines,first+y,x);
  return true;
}
/* Composite premultiplied cached artwork over the opaque face. */
static void printer_over(uint32_t *dst, uint32_t src) {
  unsigned alpha = src >> 24;
  if (!alpha)
    return;
  if (alpha == 255) {
    *dst = src;
    return;
  }
  uint32_t result = 0xff000000u;
  for (int shift = 0; shift < 24; shift += 8) {
    unsigned v = (src >> shift & 255) + (((*dst >> shift & 255) * (255 - alpha) + 127) / 255);
    result |= (v > 255 ? 255 : v) << shift;
  }
  *dst = result;
}

/* The two bands have independent edges so Lanczos cannot expose any ink
   from the still-hidden part of the current line on the previous line. */
static void prepare_ink(const np_app *a, ink_band *band, unsigned first, unsigned count) {
  if (!count || !a->paper) {
    band->pixels = NULL;
    return;
  }
  bool font = a->paper_font_raster != NULL;
  if (band->pixels && band->first == first && band->count == count &&
      band->revision == a->paper_revision && band->font == font)
    return;

  const np_face_printhead *head = &a->printer.geometry;
  int rows = (int)count * NP_PAPER_SLOT_ROWS;
  int samples = font ? 3 : 1;
  uint32_t *source = malloc((size_t)rows * NP_PAPER_WIDTH * samples * samples * sizeof *source);
  band->pixels = NULL;
  if (!source)
    return;
  if (!font || !a->paper_font_raster(a, first, count, samples, source)) {
    samples = 1;
    for (int y = 0; y < rows; y++) {
      const uint8_t *line = a->paper + (first + y / NP_PAPER_SLOT_ROWS) * NP_PAPER_WIDTH;
      for (int x = 0; x < NP_PAPER_WIDTH; x++)
        source[(size_t)y * NP_PAPER_WIDTH + x] =
          np_paper_slot_ink(line[x], y % NP_PAPER_SLOT_ROWS) ? 0xff000000u : 0xffffffffu;
    }
  }
  band->height = (int)fmax(1, round(rows * head->pitch));
  band->pixels = np_resample_get(&band->cache, source, NP_PAPER_WIDTH * samples,
                                rows * samples, ++band->raster_revision,
                                head->travel, band->height, (np_resample_options){0});
  band->first = first;
  band->count = count;
  band->revision = a->paper_revision;
  band->font = font;
  free(source);
}

static void paint_ink(uint32_t *dst, const ink_band *band, int bottom, int y,
                      int width, int first, uint32_t ink) {
  int row = y - bottom + band->height;
  if (!band->pixels || row < 0 || row >= band->height)
    return;
  const uint32_t *src = band->pixels + (size_t)row * width;
  for (int x = first; x < width; x++) {
    unsigned alpha = 255 - (src[x] & 255);
    if (!alpha)
      continue;
    uint32_t color = alpha << 24;
    for (int shift = 0; shift < 24; shift += 8)
      color |= (((ink >> shift & 255) * alpha + 127) / 255) << shift;
    printer_over(&dst[x], color);
  }
}

static void paint_moving_paper(np_app *a) {
  np_face_printer *printer = &a->printer;
  const np_face_printhead *head = &printer->geometry;
  np_face_box cover = head->cover, tile = head->tile;
  kml_offset_t paper = a->kml->paper_offset;
  kml_size_t size = a->kml->paper_size;
  double feed = paper_feed(a);
  double reveal = fmin(1, a->paper_elapsed / sweep);
  double head_position = feed > 0 ? feed : 1 - reveal;
  int dx = (int)lround(head_position * head->travel);
  int hidden = feed > 0 ? 0 : dx;
  unsigned done = a->paper_lines - a->paper_pending;
  int paper_top = moving_paper_top(a, feed);
  double slot = NP_PAPER_SLOT_ROWS * head->pitch;
  int active_bottom = (int)lround(head->ink_bottom - feed * slot);
  int printed_bottom = (int)lround(head->ink_bottom - (1 + feed) * slot);
  if (a->paper_lines && !printer->ink)
    printer->ink = calloc(1, sizeof *printer->ink);
  if (printer->ink) {
    unsigned visible = (unsigned)ceil(cover.h / slot) + 1;
    unsigned count = done < visible ? done : visible;
    prepare_ink(a, &printer->ink->printed, done - count, count);
    prepare_ink(a, &printer->ink->active, done, a->paper_pending ? 1 : 0);
  }
  uint32_t ink = a->paper_blue ? 0xff000000u | NP_PAPER_BLUE_RGB : 0xff202020u;

  for (int y = cover.y; y < cover.y + cover.h; y++) {
    size_t row = (size_t)(y - cover.y) * cover.w;
    uint32_t *dst = a->pixels + (size_t)y * a->width + cover.x;
    memcpy(dst, printer->back + row, (size_t)cover.w * sizeof *dst);
    if (y >= paper_top && y < paper.y + size.height)
      for (int x = paper.x - cover.x; x < paper.x - cover.x + size.width; x++)
        dst[x] = 0xfffffff8u;
    if (printer->ink) {
      uint32_t *tape = dst + head->ink_x - cover.x;
      paint_ink(tape, &printer->ink->printed, printed_bottom, y, head->travel, 0, ink);
      if (y >= printed_bottom)
        paint_ink(tape, &printer->ink->active, active_bottom, y, head->travel, hidden, ink);
    }
    if (y >= tile.y && y < tile.y + tile.h) {
      const uint32_t *src = printer->head + (size_t)(y - tile.y) * tile.w;
      int start = tile.x + dx - cover.x;
      for (int x = 0; x < tile.w; x++)
        printer_over(&dst[start + x], src[x]);
    }
    for (int x = 0; x < cover.w; x++)
      printer_over(&dst[x], printer->front[row + x]);
  }
}

void np_paper_render(np_app *a) {
#ifdef NP_LITE_CORE
  if (!np_lite_printer) return;
#endif
  if (a->printer.back) {
    paint_moving_paper(a);
    a->paper_dirty = false;
    return;
  }
  if(!a || !a->kml || !a->pixels || !a->kml->has_paper ||
     !np_paper_region_valid(a->kml,a->width,a->height,false))return;
  kml_offset_t p=a->kml->paper_offset;kml_size_t s=a->kml->paper_size;
  int visible=np_paper_visible_dot_rows(a);
  if(visible<=0)return;
  uint32_t *dots=malloc((size_t)visible*NP_PAPER_WIDTH*sizeof *dots);
  if(!dots || !np_paper_visible_dots(a,dots,visible)){free(dots);return;}
  /* Bottom-anchored nearest mapping: skin row y (counted up from the bottom
     of the rectangle) shows dot row floor((h-1-y)*168/w) from the bottom.
     Rows above the visible paper are left as the face drew them. */
  int top=np_paper_visible_top(a->kml,visible);
  for(int y=top;y<s.height;y++) {
    int fromBottom=(s.height-1-y)*NP_PAPER_WIDTH/s.width;
    const uint32_t *line=dots+(size_t)(visible-1-fromBottom)*NP_PAPER_WIDTH;
    for(int x=0;x<s.width;x++)a->pixels[(p.y+y)*a->width+p.x+x]=line[x*NP_PAPER_WIDTH/s.width];
  }
  free(dots);
}

void np_paper_font_compose(const np_app *a, unsigned first, int lines, int samples,
                           const uint8_t *font, uint32_t *pixels) {
  int width = NP_PAPER_WIDTH * samples, slot = NP_PAPER_SLOT_ROWS * samples;
  for (int line = 0; line < lines; line++) {
    const uint8_t *tape = a->paper + (size_t)(first + line) * NP_PAPER_WIDTH;
    bool dots[NP_PAPER_WIDTH];
    for (int x = 0; x < NP_PAPER_WIDTH; x++)
      dots[x] = true;
    np_paper_cell cells[NP_PAPER_TEXT_CELLS];
    int count = np_paper_line_cells(a, first + (unsigned)line, cells, NP_PAPER_TEXT_CELLS);
    for (int i = 0; i < count; i++)
      if (cells[i].glyph && cells[i].glyph != ' ')
        for (int x = cells[i].column - 2; x < cells[i].column + 5; x++)
          if (x >= 0 && x < NP_PAPER_WIDTH)
            dots[x] = false;
    for (int y = 0; y < slot; y++) {
      size_t at = ((size_t)line * slot + y) * width;
      for (int x = 0; x < width; x++) {
        int column = x / samples;
        unsigned ink = font[at + x];
        if (dots[column] && np_paper_slot_ink(tape[column], (unsigned)(y / samples)))
          ink = 255;
        pixels[at + x] = 0xff000000u | (255 - ink) * 0x010101u;
      }
    }
  }
}
