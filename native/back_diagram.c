/* SPDX-License-Identifier: GPL-2.0-or-later
 * Drawn back labels (see back_diagram.h). The HP-41 models share a layout
 * for the two versions of the ALPHA keyboard label. The Voyager labels
 * are drawn art (native/back_art.h).
 */
#include "back_diagram.h"
#include "back_art.h"
#include "face_raster.h"
#include "lite_features.h"
#include <math.h>
#include <stdlib.h>
#include <string.h>
#include <stdio.h>

extern const unsigned char np_back_font_regular[], np_back_font_bold[];
extern const size_t np_back_font_regular_size, np_back_font_bold_size;
static np_raster_font fonts(int bold) {
  np_raster_font f = {bold ? np_back_font_bold : np_back_font_regular,
                      bold ? np_back_font_bold_size : np_back_font_regular_size};
  return f;
}

#define RGB(r, g, b) (0xff000000u | (uint32_t)(r) << 16 | (uint32_t)(g) << 8 | (uint32_t)(b))
static const uint32_t GOLD = RGB(212, 175, 55), WHITE = RGB(240, 240, 235), INK = RGB(18, 18, 18);
/* the back art's dark marker (#010101): text printed dark on a gold key */
static const uint32_t DARK = RGB(18, 18, 18), BLUE = RGB(58, 166, 217);

typedef struct { np_face_draw *item; size_t count, cap; bool ok; } list;
static np_face_draw *add(list *l, int kind) {
  if (!l->ok) return NULL;
  if (l->count == l->cap) {
    size_t cap = l->cap ? 2 * l->cap : 256;
    np_face_draw *grown = realloc(l->item, cap * sizeof *grown);
    if (!grown) { l->ok = false; return NULL; }
    l->item = grown; l->cap = cap;
  }
  np_face_draw *d = &l->item[l->count++];
  memset(d, 0, sizeof *d);
  d->kind = kind;
  return d;
}
/* Paint.drawText: baseline at y, alignment as the Paint's. */
static void text(list *l, const char *s, double x, double y, double size, uint32_t colour, int bold, int align) {
  np_face_draw *d = add(l, NP_FACE_TEXT);
  if (!d) return;
  d->text = s; d->x = x; d->y = y; d->size = size; d->fill = colour; d->bold = bold;
  d->align = align; d->baseline = 1;
}
/* A stroke straddles the nominal bounds. A zero-width box is solid. */
static void box(list *l, double x, double y, double w, double h, uint32_t colour, double width, double radius) {
  np_face_draw *d = add(l, NP_FACE_RECT);
  if (!d) return;
  d->x = x - width / 2; d->y = y - width / 2; d->w = w + width; d->h = h + width;
  d->width = width; d->radius = radius;
  if (width > 0) d->stroke = colour;
  else d->fill = colour;
}

static const uint32_t HP41_ORANGE = RGB(243, 173, 54);
static const double HP41_SHIFT_SCALE = 1.5, HP41_LEGEND_SIZE = 36;

/* The two contours are the angle's outline and the space between its arms
   and arc. The arc ends at the upper and lower arms. */
static void measured_angle(list *l, double x, double y) {
  static const np_face_path_vertex vertices[] = {
    {NP_FACE_PATH_MOVE, -20, 0}, {NP_FACE_PATH_LINE, 19, 0},
    {NP_FACE_PATH_LINE, 19, -5}, {NP_FACE_PATH_LINE, 8, -5},
    {NP_FACE_PATH_QUAD, 1, -18, 7, -12}, {NP_FACE_PATH_LINE, 12, -29},
    {NP_FACE_PATH_LINE, 8, -33},
    {NP_FACE_PATH_MOVE, -9, -5}, {NP_FACE_PATH_LINE, -3, -14},
    {NP_FACE_PATH_QUAD, 3, -5, 2, -10}
  };
  np_face_draw *d = add(l, NP_FACE_PATH);
  if (!d) return;
  d->path = vertices;
  d->path_count = sizeof vertices / sizeof vertices[0];
  d->px = x; d->py = y; d->psx = d->psy = HP41_SHIFT_SCALE;
  d->fill = HP41_ORANGE;
}

/* ---- HP-41C/CV/CX ALPHA keyboard ----------------------- */
static void hp41(list *l, bool cx, int *w, int *h, uint32_t *bg) {
  *w = 1200; *h = 2200; *bg = INK;
  const int center = NP_FACE_ALIGN_CENTER;
  const uint32_t outline = cx ? WHITE : HP41_ORANGE;
  const double stroke = 8, corner = 21;
  box(l, 40, 40, *w - 80, *h - 80, outline, stroke, 0);
  box(l, 90, 40, *w - 180, 198, outline, stroke, 0);
  static const char title[] = "ALPHA";
  text(l, title, 1095, 222, 48, outline, 0, NP_FACE_ALIGN_RIGHT);

  static const char *top_c[] = {"ON", "USER", "PRGM", "ALPHA"};
  static const char *top_cx[] = {"EXIT", "←1", "1→", "ALPHA"};
  for (int pair = 0; pair < 2; pair++) {
    double x = 90 + pair * 550, y = 296;
    box(l, x, y, 470, 92, outline, stroke, 0);
    box(l, x + 222, y, 19, 92, outline, 0, 0);
    for (int i = 0; i < 2; i++) {
      int key = pair * 2 + i;
      double mid = x + 111 + 244 * i;
      text(l, cx ? top_cx[key] : top_c[key], mid, y + 68, 63, outline, 1, center);
      if (cx && (key == 1 || key == 2))
        text(l, key == 1 ? "←12" : "12→", mid, y - 11, HP41_LEGEND_SIZE * HP41_SHIFT_SCALE,
             HP41_ORANGE, 1, center);
    }
  }

  static const char *above_c[8][5] = {
    {"a", "b", "c", "d", "e"}, {"Σ", "%", "≠", "<", ">"}, {NULL, "APPEND", "ASTO", "ARCL", "BST"},
    {"↑", NULL, "$", "CLA"}, {"−", "7", "8", "9"}, {"+", "4", "5", "6"}, {"*", "1", "2", "3"},
    {"/", "0", ".", "AVIEW"}};
  static const char *above_cx[8][5] = {
    {"a", "b", "c", "d", "e"}, {"Σ", "%", "≠", "<", ">"}, {NULL, "⊢", "INSERT", "GTO", "REC↑"},
    {"↑", NULL, "$", "−REC"}, {"−", "7", "8", "9"}, {"+", "4", "5", "6"}, {"*", "1", "2", "3"},
    {"/", "0", ".", "+REC↑"}};
  static const char *keys[8][5] = {
    {"A", "B", "C", "D", "E"}, {"F", "G", "H", "I", "J"}, {NULL, "K", "L", "M", "SST"},
    {"N", "O", "P", "←"}, {"Q", "R", "S", "T"}, {"U", "V", "W", "X"}, {"Y", "Z", "=", "?"},
    {":", "space", ",", "R/S"}};
  /* The five-key rows: 172-wide keys on a 211 pitch, from x = 92 to 1108,
   * under the two top boxes. SHIFT is the size of the keys beside it. ENTER
   * (N) takes the first two columns: from SHIFT's left edge to K's right
   * edge, with O, P and ← under L, M and SST. The four-key rows start at that
   * same left edge (so SHIFT, N and Q share it) and end where they did.
   * space and R/S (+REC↓ on the CX) are wider for
   * their legends, and so is the CX's REC↓. */
  const double key = 172, pitch = 211, first = 92, enter_right = first + pitch + key;   /* K's right edge */
  const double four_pitch = (1089 - first - key) / 3;
  for (int r = 0; r < 8; r++) {
    const double y = 487 + 219 * r;
    const int n = r < 3 ? 5 : 4;
    for (int i = 0; i < n; i++) {
      double mid = first + key / 2 + pitch * i, width = key;   /* the five-key rows' columns */
      if (r == 3) {
        if (i == 0) {
          mid = (first + enter_right) / 2;       /* ENTER: SHIFT's left edge to K's right */
          width = enter_right - first;
        } else
          mid = first + key / 2 + pitch * (i + 1);   /* O, P and ← under L, M and SST */
      } else if (r >= 4)
        mid = first + key / 2 + four_pitch * i;
      if (cx && r == 2 && i == 4) width = 208;   /* REC↓ */
      if (r == 7 && (i == 1 || i == 3)) width = 246;
      bool command = !cx && ((r == 2 && i > 0) || (r == 3 && i == 3) || (r == 7 && i == 3));
      const char *above = cx ? above_cx[r][i] : above_c[r][i];
      if (above) text(l, above, mid, y - 17, HP41_LEGEND_SIZE * (command ? 1 : HP41_SHIFT_SCALE),
                      command ? WHITE : HP41_ORANGE, 1, center);
      if (r == 3 && i == 1) measured_angle(l, mid, y - 17);

      bool shift = r == 2 && i == 0;
      box(l, mid - width / 2, y, width, 94, shift ? HP41_ORANGE : outline, shift ? 0 : stroke, corner);
      const char *label = keys[r][i];
      if (cx && r == 2 && i == 4) label = "REC↓";
      if (cx && r == 7 && i == 3) label = "+REC↓";
      bool white_key = !cx && ((r == 2 && i == 4) || (r == 3 && i == 3) || (r == 7 && i == 3));
      if (label) text(l, label, mid, y + 71, 66, white_key ? WHITE : outline, 1, center);
    }
  }
}

/* ---- Voyagers: drawn art (native/back_art.h) -------------------------------- */
/* the drawings are dark ink with no background, like a printed manual
   page; the labels themselves are printed light on black (silver on the
   10C, 11C, 15C and 16C, pale gold on the 12C: the 15C and 12C label
   photographs). The art's shapes are painted unchanged in the label's ink. */
static const uint32_t LABEL = RGB(26, 24, 22), SILVER = RGB(232, 232, 228), PALE_GOLD = RGB(222, 196, 140);
/* The Collector's Editions' labels are the reverse: black on brushed silver,
   the metal of their faceplates' case (the adaptive CE faces). */
static const uint32_t METAL = RGB(213, 212, 214), METAL_FROM = RGB(202, 201, 204), METAL_TO = RGB(224, 224, 224);
static const np_face_texture BRUSHED = {.kind = NP_FACE_TEXTURE_BRUSHED, .strength = 11, .scale = 1,
                                        .seed = 4202, .ny = 4096};
#define ART_WIDTH 2400   /* pixels across the art and its margin */
#define ART_MARGIN 8.0   /* viewBox units around the ink, on every side */
/* No text on the Voyager backs: they carry no credit line.
   The drawings' provenance is in third_party/back-labels,
   native/back_labels/README.md, doc/native/back-labels-sources.txt and CREDITS. The
   15C-192 and 16C-EXTENDED show the original HP-15C and HP-16C labels.
   Each Voyager also has a portrait label: the same art with
   its grouped regions stacked to fill a tall window; a model id with
   "-portrait" added names it. */
static const struct { const char *model, *art; } voyagers[] = {
  {"10c", "10c"}, {"10c-portrait", "10c-portrait"},
  {"11c", "11c"}, {"11c-portrait", "11c-portrait"},
  {"12c", "12c"}, {"12c-portrait", "12c-portrait"},
  {"15c", "15c"}, {"15c-portrait", "15c-portrait"},
  {"15c-192", "15c"}, {"15c-192-portrait", "15c-portrait"},
  {"16c", "16c"}, {"16c-portrait", "16c-portrait"},
  {"16c-extended", "16c"}, {"16c-extended-portrait", "16c-portrait"},
  {"15c-ce", "15c"}, {"15c-ce-portrait", "15c-portrait"},   /* np_back_diagram_id */
  {"16c-ce", "16c"}, {"16c-ce-portrait", "16c-portrait"},
  {"19c", "19c"}, {"19c-portrait", "19c-portrait"},   /* The Classic labels */
  {"67", "67"}, {"67-portrait", "67-portrait"},
  {"65", "65"}, {"65-portrait", "65-portrait"},   /* The HP-65 user aids */
  {"35", "35"}, {"35-portrait", "35-portrait"},   /* The HP-35 instruction card */
  {"35-early", "35-early"}, {"35-early-portrait", "35-early-portrait"},   /* the red-dot HP-35: "MODEL 35" */
  {"45", "45"}, {"45-portrait", "45-portrait"},   /* The HP-45 instruction card */
  {"80", "80"}, {"80-portrait", "80-portrait"},   /* The HP-80 instruction card */
  {"70", "70"}, {"70-portrait", "70-portrait"},   /* The HP-70 information card */
  {"55", "55"}, {"55-portrait", "55-portrait"},   /* The HP-55 instruction card */
};
static bool silver(int v) { return strstr(voyagers[v].model, "-ce") != NULL; }
static int voyager(const char *model) {
  for (unsigned i = 0; model && i < sizeof voyagers / sizeof voyagers[0]; i++)
    if (!strcmp(model, voyagers[i].model)) return (int)i;
  return -1;
}
static const np_back_art *art_of(int v) {
#ifdef NP_LITE_CORE
  extern np_back_art np_lite_back_views[2];
  if (np_lite_hp41) return NULL;
  const np_back_art *labels = np_lite_back_views;
  size_t count = 2;
#else
  const np_back_art *labels = np_back_art_labels;
  size_t count = np_back_art_label_count;
#endif
  for (size_t i = 0; v >= 0 && i < count; i++)
    if (labels[i].model && !strcmp(labels[i].model, voyagers[v].art)) return &labels[i];
  return NULL;
}
static double art_scale(const np_back_art *art) { return ART_WIDTH / (art->x1 - art->x0 + 2 * ART_MARGIN); }
static void voyager_size(int v, int *W, int *H, uint32_t *bg) {
  const np_back_art *art = art_of(v);
  *W = ART_WIDTH;
  *H = (int)ceil((art->y1 - art->y0 + 2 * ART_MARGIN) * art_scale(art));
  *bg = silver(v) ? METAL : LABEL;
}
/* The art at scale times its design size, shifted so that (ox, oy) of that
   is the buffer's top left. */
static bool voyager_paint(int v, uint32_t *pixels, int w, int h, double scale, int ox, int oy) {
  const np_back_art *art = art_of(v);
  double k = art_scale(art) * scale, dx = (ART_MARGIN - art->x0) * k - ox, dy = (ART_MARGIN - art->y0) * k - oy;
  uint32_t ink = silver(v) ? DARK :
                 strncmp(voyagers[v].art, "12c", 3) ? SILVER : PALE_GOLD;   /* the 12C and its portrait */
  uint32_t ops = 0, xy = 0;
  for (size_t i = 0; i < art->count; i++) {
    const np_back_art_shape *s = &art->shapes[i];
    /* a shape the drawing fills with the gold marker (#d4af37, the gold shift keys) is gold */
    uint32_t marked = art->colours[s->colour] & 0xffffffu;
    uint32_t shape_ink = marked == 0xd4af37u ? GOLD : marked == 0x3aa6d9u ? BLUE : marked == 0x010101u ? DARK : ink;   /* gold keys; dark text on them */
    if (!np_path_fill(pixels, w, h, art->ops + ops, s->op_end - ops, art->xy + xy, k, dx, dy, shape_ink, s->evenodd))
      return false;
    ops = s->op_end; xy = s->xy_end;
  }
  return true;
}

const char *np_back_diagram_id(const char *model, const char *title) {
  if (model && title) {
    if (!strcmp(model, "15c") && !strcmp(title, "HP 15c CE")) return "15c-ce";
    if (!strcmp(model, "16c") && !strcmp(title, "HP 16c CE")) return "16c-ce";
  }
  return model;
}

const char *np_back_diagram_orient(const char *model, bool portrait) {
  if (!portrait || voyager(model) < 0)
    return model;
  /* The table's portrait entry for this model, if it has one. */
  size_t n = strlen(model);
  if (n + 10 > 32) return model;
  static _Thread_local char id[32];        /* one caller at a time; small and fixed */
  snprintf(id, sizeof id, "%s-portrait", model);
  return np_back_diagram_available(id) ? (const char *)id : model;
}

bool np_back_diagram_reflowable(const char *model) {
  /* np_back_diagram_orient returns the id passed in, itself, when the label
     has no other layout. */
  return np_back_diagram_orient(model, true) != model;
}

bool np_back_diagram_available(const char *model) {
  static const char *models[] = {"41c", "41cv", "41cx"};
#ifdef NP_LITE_CORE
  if (!np_lite_hp41) return art_of(voyager(model)) != NULL;
#endif
  for (unsigned i = 0; model && i < sizeof models / sizeof models[0]; i++)
    if (!strcmp(model, models[i])) return true;
  return art_of(voyager(model)) != NULL;
}
np_face_draw *np_back_diagram_items(const char *model, size_t *count, int *width, int *height,
                                    uint32_t *background) {
  if (!np_back_diagram_available(model)) return NULL;
  list l = {NULL, 0, 0, true};
  int v = voyager(model);
  if (v >= 0) {
    voyager_size(v, width, height, background);
    l.item = calloc(1, sizeof *l.item);  /* no text: an empty list, not a failure */
    l.ok = l.item != NULL;
    if (l.ok && silver(v)) {
      l.item[0] = (np_face_draw){.kind = NP_FACE_RECT, .w = *width, .h = *height, .fill = METAL_FROM,
                                 .fill2 = METAL_TO, .gradient = true, .horizontal = true,
                                 .texture = BRUSHED};
      l.count = 1;
    }
  } else
    hp41(&l, !strcmp(model, "41cx"), width, height, background);
  if (!l.ok) { free(l.item); return NULL; }
  *count = l.count;
  return l.item;
}
bool np_back_diagram_size(const char *model, int *width, int *height) {
  size_t count; uint32_t background;
  np_face_draw *items = np_back_diagram_items(model, &count, width, height, &background);
  free(items);
  return items != NULL;
}
uint32_t *np_back_diagram_render_view(const char *model, double scale, int x, int y, int width,
                                      int height) {
  if (!(scale >= 1.0 / 64 && scale <= 16) || width < 1 || height < 1 || width > 16384 ||
      height > 16384)
    return NULL;
  size_t count; uint32_t background; int w, h;
  np_face_draw *items = np_back_diagram_items(model, &count, &w, &h, &background);
  if (!items) return NULL;
  /* Preserve the positioned geometry when clipping. The canvas origin
     selects the same pixels the rasterizer would paint for a whole label.
     Cap distant origins to keep the rasterizer's integer clip bounds in range. */
  x = (int)fmin(fmax(x, -width), ceil(w * scale));
  y = (int)fmin(fmax(y, -height), ceil(h * scale));
  for (size_t i = 0; i < count; i++) {
    np_face_draw *d = &items[i];
    d->x *= scale; d->y *= scale;
    d->w *= scale; d->h *= scale;
    d->radius *= scale; d->width *= scale; d->size *= scale;
    d->px *= scale; d->py *= scale; d->psx *= scale; d->psy *= scale;
  }
  uint32_t *pixels = malloc((size_t)width * height * sizeof *pixels);
  np_raster_font f[2] = {{0}};
#ifdef NP_LITE_CORE
  if (np_lite_hp41)
#endif
  if (count && voyager(model) < 0) { f[0] = fonts(0); f[1] = fonts(1); }   /* text */
  if (!pixels || !np_raster_paint(f, items, count, background, pixels, width, height, x, y)) {
    free(pixels); pixels = NULL;
  }
  int v = voyager(model);
  if (pixels && v >= 0 && !voyager_paint(v, pixels, width, height, scale, x, y)) {
    free(pixels); pixels = NULL;
  }
  free(items);
  return pixels;
}
uint32_t *np_back_diagram_render(const char *model, int *width, int *height) {
  int w, h;
  if (!np_back_diagram_size(model, &w, &h)) return NULL;
  uint32_t *pixels = np_back_diagram_render_view(model, 1.0, 0, 0, w, h);
  if (pixels) { *width = w; *height = h; }
  return pixels;
}
