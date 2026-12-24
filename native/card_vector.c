/* SPDX-License-Identifier: GPL-2.0-or-later */
/* HP-67/97 magnetic cards drawn as vector art (card_vector.h,
 * pacs/card-vector/README.md). Shapes are filled with np_path_fill (back_art.h),
 * text with the vendored stb_truetype from the fonts in card_fonts.c. */
#include "card_vector.h"
#include "magcard.h"
#include "back_art.h"
#include "path_raster.h"
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "strict_assert.h"
#define STBTT_STATIC
#define STB_TRUETYPE_IMPLEMENTATION
#include "../third_party/stb/stb_truetype.h"

extern const unsigned char np_card_font_heros[], np_card_font_dejavu[], np_card_font_variables[];
extern const unsigned char np_card_font_greek[];

/* The template (fractions of the card's width W and height H), measured on 204
 * HP-67/97 manual card images (pacs/card-vector/README.md). */
/* Stock outline measured on physical cards at 1200 dpi, relative to their
 * 3363-pixel width. The cuts remove equal distances from both edges. */
#define CARD_CUT (198.0 / 3363)
#define CARD_JOIN_65 (35.0 / 3363)
#define CARD_JOIN_6797 (30.0 / 3363)
#define CARD_RADIUS_65 (78.0 / 3363)
#define CARD_RADIUS_6797 (75.0 / 3363)
#define CODE_DEPTH 0.08
#define CODE_65_LEFT 912.0
#define CODE_65_PITCH 429.2
#define CODE_65_WIDTH 82.0
#define CODE_65_DEPTH (35.5 / 3363)
#define TITLE_CENTER 0.36
#define TITLE_LEFT 0.075
#define TITLE_RIGHT 0.755
#define TITLE_BASE 0.372
#define ID_LEFT 0.769
#define ID_BASE 0.366
#define CAP 0.122           /* title, ID and label cap height, of H */
#define ROW_BASE_F 0.640
#define ROW_BASE_N 0.890
#define KEY_A 0.142
#define KEY_PITCH NP_CARD_6797_PITCH
#define K65_A 0.147
#define K65_PITCH NP_CARD_65_PITCH
#define KEY_ROOM 0.165      /* widest label, of W */
#define BADGE_6797_LEFT 0.0146
#define BADGE_6797_WIDTH 0.0450
/* The template's proportions: the drawings were measured at this aspect, and every
 * fraction of H above is of a card this tall. The card itself is NP_CARD_VECTOR_ASPECT. */
#define TEMPLATE_ASPECT 6.19

static const uint32_t GOLD = NP_CARD_VECTOR_YELLOW, WHITE = 0xfff3f1ea;

static stbtt_fontinfo heros, dejavu, variables, greek;
static float heros_cap, dejavu_cap, variables_cap, greek_cap;
static bool fonts_ready(void) {
  static int state;
  if (!state) {
    state = -1;
    if (stbtt_InitFont(&heros, np_card_font_heros, 0) && stbtt_InitFont(&dejavu, np_card_font_dejavu, 0) &&
        stbtt_InitFont(&variables, np_card_font_variables, 0) &&
        stbtt_InitFont(&greek, np_card_font_greek, 0)) {
      int x0, y0, x1, y1;
      stbtt_GetCodepointBox(&heros, 'H', &x0, &y0, &x1, &y1); heros_cap = (float)y1;
      stbtt_GetCodepointBox(&dejavu, 'H', &x0, &y0, &x1, &y1); dejavu_cap = (float)y1;
      stbtt_GetCodepointBox(&variables, 'H', &x0, &y0, &x1, &y1); variables_cap = (float)y1;
      stbtt_GetCodepointBox(&greek, 'H', &x0, &y0, &x1, &y1); greek_cap = (float)y1;
      state = heros_cap > 0 && dejavu_cap > 0 && variables_cap > 0 && greek_cap > 0 ? 1 : -1;
    }
  }
  return state > 0;
}

/* ---- loading ------------------------------------------------------------ */
static void copy_field(char *dst, size_t size, const char *src) {
  while (*src == ' ') src++;
  size_t n = strlen(src);
  while (n && (src[n - 1] == ' ' || src[n - 1] == '\r')) n--;
  if (n >= size) n = size - 1;
  memcpy(dst, src, n); dst[n] = 0;
}
static void split_keys(char out[5][96], const char *src) {
  for (int k = 0; k < 5; k++) {
    const char *bar = strchr(src, '|');
    size_t n = bar ? (size_t)(bar - src) : strlen(src);
    char tmp[96]; if (n >= sizeof tmp) n = sizeof tmp - 1;
    memcpy(tmp, src, n); tmp[n] = 0;
    copy_field(out[k], 96, tmp);
    if (!bar) { for (k++; k < 5; k++) out[k][0] = 0; break; }
    src = bar + 1;
  }
}
bool np_card_vector_load(const char *cards_path, const char *side, np_card_vector *out) {
  memset(out, 0, sizeof *out);
  FILE *f = fopen(cards_path, "rb");
  if (!f) return false;
  char header[160]; snprintf(header, sizeof header, "[%s]", side ? side : "");
  static char line[65536];
  bool in = false, found = false;
  while (fgets(line, sizeof line, f)) {
    line[strcspn(line, "\r\n")] = 0;
    if (line[0] == '[') { if (in) break; in = side ? !strcmp(line, header) : true; found |= in; continue; }
    if (!in) continue;
    if (!strncmp(line, "template:", 9)) out->hp65 = strstr(line, "hp65") != NULL;
    else if (!strncmp(line, "badge:", 6)) { out->badge_right = strstr(line, "right") != NULL; out->no_badge = strstr(line, "none") != NULL; }
    else if (!strcmp(line, "layout: reversible")) out->reversible = true;
    else if (!strcmp(line, "track: 1")) out->track = 1;
    else if (!strcmp(line, "track: 2")) out->track = 2;
    else if (!strcmp(line, "tab-1: intact")) out->tab_intact[0] = true;
    else if (!strcmp(line, "tab-2: intact")) out->tab_intact[1] = true;
    else if (!strncmp(line, "rotate:", 7)) out->rotate180 = strstr(line, "180") != NULL;
    else if (!strncmp(line, "band-from:", 10)) out->band_from = atoi(line + 10);
    else if (!strncmp(line, "col-a:", 6)) out->col_a = atoi(line + 6);
    else if (!strncmp(line, "col-pitch:", 10)) out->col_pitch = atoi(line + 10);
    else if (!strncmp(line, "star:", 5)) out->star = strstr(line, "yes") != NULL;
    else if (!strncmp(line, "title-color:", 12)) out->title_gold = strstr(line, "gold") != NULL;
    else if (!strncmp(line, "title-center:", 13)) out->title_center = atoi(line + 13);
    else if (!strncmp(line, "id-right:", 9)) out->id_right = atoi(line + 9);
    else if (!strncmp(line, "id-shift:", 9)) out->id_shift = atoi(line + 9);
    else if (!strncmp(line, "title-shift:", 12)) out->title_shift = atoi(line + 12);
    else if (!strncmp(line, "label-shift:", 12)) out->label_shift = atoi(line + 12);
    else if (!strncmp(line, "label-room:", 11)) out->label_room = atoi(line + 11);
    else if (!strcmp(line, "lettering: ee2")) out->ee2_lettering = true;
    else if (!strcmp(line, "edge-center: yes")) out->edge_centered = true;
    else if (!strncmp(line, "edge:", 5)) copy_field(out->edge, sizeof out->edge, line + 5);
    else if (!strncmp(line, "id:", 3)) copy_field(out->id, sizeof out->id, line + 3);
    else if (!strncmp(line, "title:", 6)) copy_field(out->title, sizeof out->title, line + 6);
    else if (!strncmp(line, "turned:", 7)) copy_field(out->turned, sizeof out->turned, line + 7);
    else if (!strncmp(line, "f:", 2)) split_keys(out->label[0], line + 2);
    else if (!strncmp(line, "n:", 2)) split_keys(out->label[1], line + 2);
    else if (!strncmp(line, "code:", 5)) out->code65 = atoi(line + 5);
    else if (!strncmp(line, "pac:", 4)) out->pac = atoi(line + 4);
    else if (!strncmp(line, "card:", 5)) out->card = atoi(line + 5);
    else if (!strncmp(line, "graphic:", 8) && out->graphic_count < NP_CARD_VECTOR_GRAPHICS) {
      char row[8], key[8], color[8]; int used = 0;
      if (sscanf(line + 8, " %7s %7s %7s %n", row, key, color, &used) < 3) continue;
      np_card_vector_graphic *g = &out->graphic[out->graphic_count];
      if (!strcmp(row, "title")) {   /* "graphic: title COLOUR path" */
        g->row = 2; g->key = -1; g->gold = !strcmp(key, "gold");
        used = 0; sscanf(line + 8, " %7s %7s %n", row, color, &used);
      } else {
        g->row = row[0] == 'f' ? 0 : 1; g->key = key[0] - 'A'; g->gold = !strcmp(color, "gold");
      }
      const char *path = line + 8 + used;
      g->winding = !strncmp(path, "winding ", 8);
      g->path = strdup(path + (g->winding ? 8 : 0));
      if (g->path) out->graphic_count++;
    } else if (!strncmp(line, "legend:", 7) && out->legend_count < NP_CARD_VECTOR_LEGENDS) {
      const char *spec = line + 7;
      while (*spec == ' ') spec++;
      bool attached = !strncmp(spec, "graphic ", 8);
      if (attached) {
        if (!out->graphic_count) continue;
        spec += 8;
      }
      char color[8];
      int x, baseline, cap, used = 0;
      if (sscanf(spec, " %7s %5d %5d %5d %n", color, &x, &baseline, &cap, &used) != 4 ||
          !used || x < 0 || x >= NP_CARD_VECTOR_UNIT || baseline <= 0 || baseline > 2 * NP_CARD_VECTOR_UNIT / 10 ||
          cap <= 0 || cap > baseline || !spec[used]) continue;
      np_card_vector_legend *legend = &out->legend[out->legend_count++];
      legend->x = x;
      legend->baseline = baseline;
      legend->cap = cap;
      legend->graphic = attached ? out->graphic_count : 0;
      legend->gold = !strcmp(color, "gold");
      copy_field(legend->text, sizeof legend->text, spec + used);
    }
  }
  fclose(f);
  return found && (out->id[0] || out->title[0] || out->graphic_count || out->legend_count);
}
bool np_card_vector_load_sidecar(const char *card_path, np_card_vector *out) {
  char path[4096];
  memset(out, 0, sizeof *out);
  if (!card_path || snprintf(path, sizeof path, "%s.vector", card_path) >= (int)sizeof path) return false;
  if (!np_card_vector_load(path, NULL, out)) return false;
  /* Only the bundled pacs ship a drawing beside a card (tools/card_pac_assets.py): a prerecorded card,
     always write-protected, so the tab for each track is cut irrespective of
     the medium's flags. A card the user recorded is drawn from its slot. */
  out->tab_intact[0] = out->tab_intact[1] = false;
  return true;
}
void np_card_vector_slot(const np_app *a, np_card_vector *art, bool original) {
  const np_card_slot *slot = np_card_band(a) ? np_card_band(a) : &a->slot;   /* the shown card first (548c) */
  if (!original) {
    memset(art,0,sizeof *art);
    art->hp65 = np_card_band_hp65(a);
    art->badge_right = art->hp65;
    art->writing_surface = true;
    strcpy(art->title,slot->title);
    strcpy(art->id,slot->name);
    for (int i=0; i<5; i++) {
      const char *label=slot->labels[i], *br=strchr(label,'\n');
      if (art->hp65 || !br) strcpy(art->label[1][i],label);
      else {
        /* The first printed row sits above the second. Catalog shifted
           labels encode the normal key first and mark the upper row "f:". */
        bool shifted=!strncmp(br+1,"f: ",3);
        snprintf(art->label[shifted][i],sizeof art->label[0][i],"%.*s",(int)(br-label),label);
        strcpy(art->label[!shifted][i],br+(shifted?4:1));
      }
    }
  }
  art->source_hp65 = slot->source_hp65;
  art->inserted_scale = a->kml->card_scale;
  if (!original)        /* a recorded card shows its own tabs; a prerecorded card's drawing has its tabs cut */
    for (unsigned track=0; track<2; track++)
      art->tab_intact[track] = !(slot->clipped & (1u<<track));
}
void np_card_vector_free(np_card_vector *card) {
  for (int i = 0; i < card->graphic_count; i++) free(card->graphic[i].path);
  card->graphic_count = 0;
}

/* ---- pixels --------------------------------------------------------------- */
typedef struct {
  double left, top, right, bottom;
} ink_box;
typedef struct {
  const np_card_clip *clip;
  const np_card_vector *card;
  np_card_ink_report *report;
  int x, y, height, band_width, band_height, lip;
  bool rotated, handheld, clip_top;
} ink_window;
/* The card is drawn on its template (W x H, H = W / TEMPLATE_ASPECT: every position and
 * size below is a fraction of that), into pixels w x h of the real card's proportions
 * (h = W / NP_CARD_VECTOR_ASPECT). The difference, lift = H - h, comes
 * out of one gap: whatever is drawn below `split` (in template pixels) is moved up by
 * lift, the rest stays, so nothing printed changes size. A group of ink (a path, a glyph)
 * moves as a whole, by where its middle is. The outline uses the finished stock
 * dimensions. In a frame drawn turned (turn_card),
 * split is measured from the other edge (H - split). */
typedef struct {
  uint32_t *px;
  int w, h;
  double W, H;
  const ink_window *window;
  ink_box *bounds;
  int dx, dy;
  double split, lift;
  /* The HP-65 key columns in card pixels when the holder changes the stock
     scale or position. A zero pitch uses the card's own printed columns. */
  double label_left, label_pitch;
} canvas;

/* How far a group whose ink spans top..bottom (template pixels) moves up. */
static double lift_of(const canvas *c, double top, double bottom) {
  return c->lift > 0 && (top + bottom) * 0.5 > c->split ? c->lift : 0;
}

/* Where the lift is taken, as a fraction of the template's height: a line through
 * the gap between what is printed along the top edge and the first text line. */
static double card_split(const np_card_vector *card) {
  if (card->hp65) return 0.08;              /* between the top edge and the title (0.147 at its highest) */
  if (card->writing_surface) return 0.50;   /* through the writing area: the ends' arrows above, the badge below */
  if (card->reversible) return 0.30;        /* between the turned row (to 0.232) and the central title (from 0.478) */
  return 0.12;                              /* below the boxes (0.08), above the title (0.174 at its highest) */
}

static void ink_extent(ink_box *box, double left, double top, double right, double bottom) {
  box->left = fmin(box->left, left);
  box->top = fmin(box->top, top);
  box->right = fmax(box->right, right);
  box->bottom = fmax(box->bottom, bottom);
}

static ink_box upright_box(const canvas *c, ink_box box) {
  const ink_window *window = c->window;
  if (window->rotated)
    box = (ink_box){c->W - box.right, c->h - box.bottom,
                   c->W - box.left, c->h - box.top};
  return (ink_box){floor(box.left), floor(box.top), ceil(box.right), ceil(box.bottom)};
}

static double code_width(const np_card_vector *card) {
  return card->hp65 ? CODE_65_WIDTH : NP_CARD_CODE_WIDTH;
}

static double code_depth(const canvas *c, const np_card_vector *card) {
  return card->hp65 ? CODE_65_DEPTH * c->W : CODE_DEPTH * c->H;
}

int np_card_vector_code_squares(const np_card_vector *card, double left[NP_CARD_CODE_PLACES]) {
  int code;
  double start, pitch;
  if (card->hp65) {
    if (card->code65 < 1 || card->code65 > 799) return 0;
    code = card->code65;
    start = CODE_65_LEFT;
    pitch = CODE_65_PITCH;
  } else {
    if (card->card < 1 || card->card > 39 || card->pac < 0 || card->pac > 24) return 0;
    code = 40 * card->pac + card->card;
    start = NP_CARD_CODE_LEFT;
    pitch = NP_CARD_CODE_PITCH;
  }
  int digit[3] = {code % 10, code / 10 % 10, code / 100}, n = 0;
  left[n++] = start;
  for (int place = 1; place < NP_CARD_CODE_PLACES; place++)
    if (digit[(place - 1) / 4] >> ((place - 1) % 4) & 1)
      left[n++] = start + place * pitch;
  return n;
}

/* A code square is printed white along the card's top edge. Its location follows the stock
   when the card turns, even for the opposed row of a reversible design. */
static bool above_code(const canvas *c, ink_box box) {
  const np_card_vector *card = c->window->card;
  if (card->rotate180)
    box = (ink_box){c->W - box.right, c->h - box.bottom,
                   c->W - box.left, c->h - box.top};
  if (box.top > ceil(code_depth(c, card))) return false;   /* the code squares are never lifted */
  double squares[NP_CARD_CODE_PLACES];
  int n = np_card_vector_code_squares(card, squares);
  for (int i = 0; i < n; i++) {
    double left = squares[i] * c->W / NP_CARD_VECTOR_UNIT;
    double right = left + NP_CARD_CODE_WIDTH * c->W / NP_CARD_VECTOR_UNIT;
    if (box.left < ceil(right) && box.right > floor(left)) return true;
  }
  return false;
}

/* Leave a device pixel between the printed ink and the holder's coverage edge. */
static bool ink_fits(const canvas *c, ink_box box) {
  const ink_window *window = c->window;
  const np_card_clip *clip = window->clip;
  box = upright_box(c, box);
  if (box.top < window->lip || box.bottom > c->h || box.left < 0 || box.right > c->w ||
      above_code(c, box))
    return false;
  double left = window->x + box.left - 1, right = window->x + box.right + 1;
  double scale = window->height / (double)c->h;
  double first_row = window->y + floor(box.top * scale) - 1;
  double last_row = window->y + ceil(box.bottom * scale) + 1;
  if (left < 0 || right > window->band_width || first_row < 0 || last_row > window->band_height)
    return false;
  double cx = (left + right) * 0.5, cy = (first_row + last_row) * 0.5;
  double half_w = (right - left) * 0.5, half_h = (last_row - first_row) * 0.5;
  int winding = 0;
  for (int i = 0; i < clip->count; i++) {
    int j = (i + 1) % clip->count;
    double x1 = clip->point[i].x, y1 = clip->point[i].y;
    double x2 = clip->point[j].x, y2 = clip->point[j].y;
    double dx = x2 - x1, dy = y2 - y1;
    double side = dx * (cy - y1) - dy * (cx - x1);
    if (fmax(x1, x2) >= left && fmin(x1, x2) <= right &&
        fmax(y1, y2) >= first_row && fmin(y1, y2) <= last_row &&
        fabs(side) <= fabs(dy) * half_w + fabs(dx) * half_h)
      return false;
    if (y1 <= cy && y2 > cy && side > 0) winding++;
    if (y2 <= cy && y1 > cy && side < 0) winding--;
  }
  return winding != 0;
}

/* Move a whole group by the minimum clearance at the edge it crossed.
   The fallback uses the opening's inscribed rectangle, then verifies the
   measured bounds against the actual polygon. */
static bool ink_place(const canvas *c, ink_box box, canvas *placed) {
  if (ink_fits(c, box)) return true;
  const ink_window *window = c->window;
  const np_card_clip *clip = window->clip;
  box = upright_box(c, box);
  double top = INFINITY, bottom = -INFINITY;
  for (int i = 0; i < clip->count; i++) {
    double y = clip->point[i].y;
    top = fmin(top, y);
    bottom = fmax(bottom, y);
  }
  double scale = c->h / (double)window->height;
  top = fmax(window->lip, ceil((fmax(0, top) + 2 - window->y) * scale));
  bottom = fmin(c->h, floor((fmin(window->band_height, bottom) - 2 - window->y) * scale));
  if (above_code(c, box)) {
    double clear = ceil(code_depth(c, window->card)) + ceil(scale);
    if (window->card->rotate180) bottom = fmin(bottom, c->h - clear);
    else top = fmax(top, clear);
  }
  if (box.bottom - box.top > bottom - top) return false;
  int dy = (int)fmax(top - box.top, fmin(0, bottom - box.bottom));
  /* Allow clearance at the lip without pulling several printed rows onto
     the same edge of a severely shortened opening. */
  if (window->clip_top && abs(dy) > 2 * window->lip) return false;
  double first = window->y + floor((box.top + dy) / scale) - 1;
  double last = window->y + ceil((box.bottom + dy) / scale) + 1;
  double mid = window->band_width * 0.5;
  double left = 0, right = window->band_width;
  for (int i = 0, j = clip->count - 1; i < clip->count; j = i++) {
    double ax = clip->point[j].x, ay = clip->point[j].y;
    double bx = clip->point[i].x, by = clip->point[i].y;
    double a = fmax(first, fmin(ay, by)), b = fmin(last, fmax(ay, by));
    if (b < a || ay == by) continue;
    double x1 = ax + (bx - ax) * (a - ay) / (by - ay);
    double x2 = ax + (bx - ax) * (b - ay) / (by - ay);
    if ((x1 + x2) * 0.5 < mid) left = fmax(left, fmax(x1, x2));
    else right = fmin(right, fmin(x1, x2));
  }
  left = fmax(0, floor(left + 1 - window->x) + 1);
  right = fmin(c->w, ceil(right - 1 - window->x) - 1);
  if (box.right - box.left > right - left) return false;
  int dx = (int)fmax(left - box.left, fmin(0, right - box.right));
  box = (ink_box){box.left + dx, box.top + dy, box.right + dx, box.bottom + dy};
  if (window->rotated)
    box = (ink_box){c->W - box.right, c->h - box.bottom, c->W - box.left, c->h - box.top};
  if (!ink_fits(c, box)) return false;
  placed->dx += window->rotated ? -dx : dx;
  placed->dy += window->rotated ? -dy : dy;
  return true;
}

/* Measure and place each group from the same glyph and path geometry used to paint it.
   Peripheral stock marks are optional. Titles, IDs, key labels and traced legends are fitted. */
#define PRINT_GROUP(target, legend, draw) do { \
  const canvas *ink = (target); \
  canvas placed = *ink; \
  if (ink->window) { \
    ink_box bounds = {INFINITY, INFINITY, -INFINITY, -INFINITY}; \
    canvas measure = *ink; \
    measure.bounds = &bounds; \
    ink = &measure; \
    draw; \
    if (bounds.right <= bounds.left || bounds.bottom <= bounds.top) break; \
    bool fits = (legend) ? ink_place(ink, bounds, &placed) : ink_fits(ink, bounds); \
    if ((legend) && ink->window->report) { \
      if (fits) ink->window->report->placed++; else ink->window->report->omitted++; \
    } \
    if (!fits) break; \
    ink = &placed; \
  } \
  draw; \
} while (0)
#define PRINT(target, draw) PRINT_GROUP(target, true, draw)
#define STOCK_MARK(target, draw) PRINT_GROUP(target, false, draw)
static void blend(uint32_t *p, uint32_t c, unsigned a) {
  if (!a) return;
  if (a >= 255) { *p = c; return; }
  uint32_t d = *p, r = 0;
  for (int s = 0; s < 24; s += 8) {
    unsigned cv = (c >> s) & 255, dv = (d >> s) & 255;
    r |= ((dv * (255 - a) + cv * a + 127) / 255) << s;
  }
  *p = r | 0xff000000u;
}
/* A path in card units: "M x y L x y ... Z", filled even-odd (or nonzero). */
static bool fill_path(const canvas *c, const char *path, uint32_t color, bool evenodd) {
  size_t cap = 64, ops_n = 0, xy_n = 0;
  uint8_t *ops = malloc(cap); int16_t *xy = malloc(cap * 2 * sizeof *xy);
  if (!ops || !xy) { free(ops); free(xy); return false; }
  const char *p = path; char cmd = 0;
  while (*p) {
    while (*p == ' ') p++;
    if (!*p) break;
    if (*p == 'M' || *p == 'L' || *p == 'Z') { cmd = *p++; if (cmd != 'Z') continue; }
    if (ops_n + 1 >= cap) {
      cap *= 2;
      uint8_t *o2 = realloc(ops, cap); int16_t *x2 = realloc(xy, cap * 2 * sizeof *xy);
      if (!o2 || !x2) { free(o2 ? o2 : ops); free(x2 ? x2 : xy); return false; }
      ops = o2; xy = x2;
    }
    if (cmd == 'Z') { ops[ops_n++] = NP_BACK_ART_CLOSE; cmd = 0; continue; }
    int x, y, used;
    if (sscanf(p, "%d %d%n", &x, &y, &used) != 2) break;
    p += used;
    ops[ops_n++] = cmd == 'M' ? NP_BACK_ART_MOVE : NP_BACK_ART_LINE;
    xy[xy_n++] = (int16_t)x; xy[xy_n++] = (int16_t)y;
    if (cmd == 'M') cmd = 'L';
  }
  /* The lift, in card units (of W): the whole path, or (the outline) each vertex below split. */
  if (c->lift > 0 && xy_n) {
    double to_px = c->W / NP_CARD_VECTOR_UNIT, top = INFINITY, bottom = -INFINITY;
    for (size_t i = 1; i < xy_n; i += 2) { top = fmin(top, xy[i] * to_px); bottom = fmax(bottom, xy[i] * to_px); }
    double up = lift_of(c, top, bottom);
    for (size_t i = 1; up > 0 && i < xy_n; i += 2)
      xy[i] = (int16_t)lround(xy[i] - up / to_px);
  }
  /* card units -> pixels: device = xy / NP_BACK_ART_UNIT * scale */
  if (c->bounds) {
    for (size_t i = 0; i + 1 < xy_n; i += 2) {
      double x = xy[i] * c->W / NP_CARD_VECTOR_UNIT + c->dx;
      double y = xy[i + 1] * c->W / NP_CARD_VECTOR_UNIT + c->dy;
      ink_extent(c->bounds, x, y, x, y);
    }
    free(ops); free(xy);
    return true;
  }
  bool ok = np_path_fill(c->px, c->w, c->h, ops, ops_n, xy, c->W * NP_BACK_ART_UNIT / NP_CARD_VECTOR_UNIT, c->dx, c->dy,
                         color, evenodd);
  free(ops); free(xy);
  return ok;
}
static bool fill_poly(const canvas *c, const double (*pt)[2], int n, uint32_t color) {
  char path[2048]; int w = 0;
  for (int i = 0; i < n && w < (int)sizeof path - 40; i++)
    w += snprintf(path + w, sizeof path - (size_t)w, "%c %d %d ", i ? 'L' : 'M',
                  (int)lround(pt[i][0] / c->W * NP_CARD_VECTOR_UNIT), (int)lround(pt[i][1] / c->W * NP_CARD_VECTOR_UNIT));
  snprintf(path + w, sizeof path - (size_t)w, "Z");
  return fill_path(c, path, color, false);
}
static void fill_rect(const canvas *c, double x0, double y0, double x1, double y1, uint32_t color) {
  const double pt[4][2] = {{x0, y0}, {x1, y0}, {x1, y1}, {x0, y1}};
  fill_poly(c, pt, 4, color);
}

/* ---- text ----------------------------------------------------------------- */
static unsigned utf8(const char **s) {
  const unsigned char *p = (const unsigned char *)*s;
  unsigned c = *p++;
  if (c >= 0xf0) { c = ((c & 7) << 18) | ((p[0] & 63) << 12) | ((p[1] & 63) << 6) | (p[2] & 63); p += 3; }
  else if (c >= 0xe0) { c = ((c & 15) << 12) | ((p[0] & 63) << 6) | (p[1] & 63); p += 2; }
  else if (c >= 0xc0) { c = ((c & 31) << 6) | (p[0] & 63); p += 1; }
  *s = (const char *)p;
  return c;
}
/* Draw (or only measure, when c is NULL) one glyph; returns its advance. */
static bool hp65_labels;   /* HP-65 legends use their own arrows and solid markers */
static bool ee2_lettering;
static double squeeze = 1.0;   /* horizontal scale of the lettering (condensed labels) */

static void ee2_arrow(const canvas *c, double x, double y, double width, double height,
                      bool left, uint32_t color) {
  double tail = left ? x + width : x;
  double tip = left ? x : x + width;
  double neck = (tail + tip) / 2;
  double t = height * 0.19;
  fill_rect(c, fmin(tail, neck), y - t, fmax(tail, neck), y + t, color);
  const double head[][2] = {{neck, y - height / 2}, {tip, y}, {neck, y + height / 2}};
  fill_poly(c, head, 3, color);
}

static double glyph(const canvas *c, unsigned cp, double x, double base, double cap, uint32_t color, bool italic) {
  if (hp65_labels && cp == 0x2192) cp = 0x2794;
  if (hp65_labels && cp == 0x2190) {   /* the heavy arrow pointing left */
    if (c) {
      double y = base - cap * 0.46, t = cap * 0.13, hx = x + cap * 0.56, l = x + cap * 0.04, r = x + cap * 1.06;
      const double stem[4][2] = {{hx - 1, y - t}, {r, y - t}, {r, y + t}, {hx - 1, y + t}};
      const double head[3][2] = {{hx, y - cap * 0.36}, {l, y}, {hx, y + cap * 0.36}};
      fill_poly(c, stem, 4, color); fill_poly(c, head, 3, color);
    }
    return cap * 1.12;
  }
  if (cp == 0x2b06 || (hp65_labels && cp == 0x2191)) {
    /* The wider printed head can share the regular arrow's height. */
    double width = cp == 0x2b06 ? 0.94 : 0.82;
    double wing = cp == 0x2b06 ? 0.42 : 0.36;
    if (c) {
      double m = x + cap * (width / 2 - 0.01), t = cap * 0.13, hy = base - cap * 0.55, bot = base;
      const double stem[4][2] = {{m - t, hy - 1}, {m + t, hy - 1}, {m + t, bot}, {m - t, bot}};
      const double head[3][2] = {{m - cap * wing, hy}, {m + cap * wing, hy}, {m, base - cap * 1.02}};
      fill_poly(c, stem, 4, color); fill_poly(c, head, 3, color);
    }
    return cap * width;
  }
  if (hp65_labels && cp == 0x2193) {   /* the heavy arrow pointing down */
    if (c) {
      double m = x + cap * 0.40, t = cap * 0.13, hy = base - cap * 0.45, top = base - cap * 1.0;
      const double stem[4][2] = {{m - t, top}, {m + t, top}, {m + t, hy + 1}, {m - t, hy + 1}};
      const double head[3][2] = {{m - cap * 0.36, hy}, {m + cap * 0.36, hy}, {m, base + cap * 0.02}};
      fill_poly(c, stem, 4, color); fill_poly(c, head, 3, color);
    }
    return cap * 0.82;
  }
  if (hp65_labels && (cp == 0x25bc || cp == 0x25b8 || cp == 0x25c2)) {   /* ▼, ▸ and ◂ */
    bool down = cp == 0x25bc, left = cp == 0x25c2;
    double w = cap * squeeze * (down ? 0.84 : 0.72);
    double h = cap * (down ? 0.79 : 0.77);
    if (c) {
      double l = x + cap * squeeze * 0.05, r = l + w;
      double top = base - (down ? 0.91 * cap : (cap + h) / 2), bot = top + h;
      double side = left ? r : l, tip = left ? l : r;
      const double marker[][2] = {{side, top}, {down ? r : side, down ? top : bot},
                                  {down ? (l+r)/2 : tip, down ? bot : (top+bot)/2}};
      fill_poly(c, marker, 3, color);
    }
    return w + cap * squeeze * 0.10;
  }
  if (cp == 0x21d4) {   /* paired triangles on printed cards, with a shared upright side */
    if (c) {
      double half = cap * 0.48, height = cap * 0.28, stroke = cap * 0.073;
      double mid = x + cap * 0.53, y = base - cap * 0.49;
      const double outer[][2] = {{mid-half, y}, {mid, y-height}, {mid+half, y}, {mid, y+height}};
      fill_rect(c, mid-stroke/2, y-height+stroke/2, mid+stroke/2, y+height-stroke/2, color);
      for (int i = 0; i < 4; i++) {
        const double *p = outer[i], *q = outer[(i+1)%4];
        double dx = (q[1]-p[1])*stroke/(2*hypot(half,height));
        double dy = (p[0]-q[0])*stroke/(2*hypot(half,height));
        const double edge[][2] = {{p[0]+dx,p[1]+dy},{q[0]+dx,q[1]+dy},
                                  {q[0]-dx,q[1]-dy},{p[0]-dx,p[1]-dy}};
        fill_poly(c, edge, 4, color);
      }
    }
    return cap * 1.14;
  }
  if (cp == 0x25b5) {   /* thin outlined triangle printed for a difference on some HP-65 cards */
    if (c) {
      double mid = x + cap * 0.60, half = cap * 0.54, height = cap * 0.96, stroke = cap * 0.10;
      /* The inner triangle has the opposite winding. Both loops meet at the bottom center. */
      double inner = half - stroke * (hypot(half, height) + half) / height;
      const double outline[][2] = {
        {mid, base}, {mid-half, base}, {mid, base-height}, {mid+half, base}, {mid, base},
        {mid, base-stroke}, {mid+inner, base-stroke},
        {mid, base-height+stroke*hypot(half, height)/half}, {mid-inner, base-stroke}, {mid, base-stroke},
      };
      fill_poly(c, outline, sizeof outline / sizeof *outline, color);
    }
    return cap * 1.20;
  }
  if (ee2_lettering && cp == 0x21c4) {   /* the Smith chart's two stacked, solid arrows */
    double w = cap * 1.10 * squeeze;
    if (c) {
      double l = x + cap * 0.05;
      ee2_arrow(c, l, base - cap * 0.75, w, cap * 0.47, false, color);
      ee2_arrow(c, l, base - cap * 0.20, w, cap * 0.47, true, color);
    }
    return w + cap * 0.10;
  }
  if (cp == 0x21c6) {   /* ⇆: a small gold arrow pointing left over a small arrow (the row's ink) pointing right */
    if (c) {
      double t = cap * 0.07, len = cap * 0.62, hw = cap * 0.17, l = x + cap * 0.08, r = l + len;
      double y1 = base - cap * 0.78, y2 = base - cap * 0.22;
      const double s1[4][2] = {{l + hw, y1 - t}, {r, y1 - t}, {r, y1 + t}, {l + hw, y1 + t}};
      const double h1[3][2] = {{l, y1}, {l + hw * 1.3, y1 - hw}, {l + hw * 1.3, y1 + hw}};
      const double s2[4][2] = {{l, y2 - t}, {r - hw, y2 - t}, {r - hw, y2 + t}, {l, y2 + t}};
      const double h2[3][2] = {{r, y2}, {r - hw * 1.3, y2 - hw}, {r - hw * 1.3, y2 + hw}};
      uint32_t shifted = color == WHITE ? GOLD : color;
      fill_poly(c, s1, 4, shifted); fill_poly(c, h1, 3, shifted);
      fill_poly(c, s2, 4, color); fill_poly(c, h2, 3, color);
    }
    return cap * 0.86;
  }
  /* HP printed filled-triangle arrows (the keycap glyphs, card_fonts.c). */
  if (ee2_lettering && cp == 0x2192) {   /* the large arrow between the short edge title's letters */
    if (c) ee2_arrow(c, x + cap * 0.20, base - cap * 0.46, cap * 1.35, cap * 0.80, false, color);
    return cap * 1.78;
  }
  if (cp == 0x2794) {
    /* A thick stem and solid head, as in the HP-65 key legends. */
    if (c) {
      double y = base - cap * 0.46, t = cap * 0.13, hx = x + cap * 0.50, tip = x + cap * 1.02;
      const double stem[4][2] = {{x + cap * 0.04, y - t}, {hx + 1, y - t}, {hx + 1, y + t}, {x + cap * 0.04, y + t}};
      const double head[3][2] = {{hx, y - cap * 0.36}, {tip, y}, {hx, y + cap * 0.36}};
      fill_poly(c, stem, 4, color); fill_poly(c, head, 3, color);
    }
    return cap * 1.12;
  }
  if (cp == 0x2192 && stbtt_FindGlyphIndex(&heros, 0xE108)) cp = 0xE108;
  if (cp == 0x2191 && stbtt_FindGlyphIndex(&heros, 0xE109)) cp = 0xE109;
  if (cp == 0x2277) cp = 0xE102;   /* HP's two tailless exchange heads */
  if (cp >= 0x2460 && cp <= 0x2473) { base += cap * 0.12; cap *= 1.32; }   /* circled numbers, cap-high */
  stbtt_fontinfo *f = italic ? &variables : &heros;
  float fc = italic ? variables_cap : heros_cap;
  if (ee2_lettering && cp >= 0x391 && stbtt_FindGlyphIndex(&greek, (int)cp)) {
    f = &greek;
    fc = greek_cap;
  }
  int g = stbtt_FindGlyphIndex(f, (int)cp);
  if (!g) { f = &dejavu; fc = dejavu_cap; g = stbtt_FindGlyphIndex(&dejavu, (int)cp); }
  if (!g) return 0;
  float s = (float)(cap / fc), sh = (float)(cap / fc * squeeze * (cp == 0xE102 ? 0.80 : 1.0));
  int adv, lsb; stbtt_GetGlyphHMetrics(f, g, &adv, &lsb);
  if (c) {
    int x0, y0, x1, y1;
    float sx = (float)(x - floor(x)), sy = (float)(base - floor(base));
    stbtt_GetGlyphBitmapBoxSubpixel(f, g, sh, s, sx, sy, &x0, &y0, &x1, &y1);
    int bw = x1 - x0, bh = y1 - y0;
    if (bw > 0 && bh > 0 && bw < 4096 && bh < 4096) {
      int ox = (int)floor(x) + x0 + c->dx, oy = (int)floor(base) + y0 + c->dy;
      oy -= (int)lround(lift_of(c, floor(base) + y0, floor(base) + y1));
      if (c->bounds) {
        ink_extent(c->bounds, ox, oy, ox + bw, oy + bh);
        return adv * sh;
      }
      unsigned char *bm = calloc((size_t)bw * bh, 1);
      if (bm) {
        stbtt_MakeGlyphBitmapSubpixel(f, bm, bw, bh, bw, sh, s, sx, sy, g);
        for (int j = 0; j < bh; j++) for (int i = 0; i < bw; i++) {
          int px = ox + i, py = oy + j;
          if (px >= 0 && py >= 0 && px < c->w && py < c->h) blend(&c->px[(size_t)py * c->w + px], color, bm[j * bw + i]);
        }
        free(bm);
      }
    }
  }
  return adv * sh;
}
/* Markup: _{sub} ^{sup} \bar{x} \vec{V} \hat{V}. Returns the width; draws when c. */
static double word_space = 1.0;   /* a space's advance, times: HP spaces title words widely */
/* The end of a {group} whose content starts at b (the matching brace, or end). */
static const char *group_end(const char *b, const char *end) {
  int depth = 1;
  const char *e = b;
  while (e < end && depth) { if (*e == '{') depth++; else if (*e == '}') depth--; if (depth) e++; }
  return e;
}
static unsigned variable_letter(const char *s, const char *end) {
  if (end - s >= 7 && !memcmp(s, "\\var{", 5) && s[6] == '}' && memchr("Exyz", s[5], 4))
    return (unsigned)s[5];
  return 0;
}
static double run(const canvas *c, const char *s, const char *end, double x, double base, double cap,
                  double tracking, uint32_t color);
/* \frac{a}{b}: a over b with a rule; \stack{a}{b}: a over b (stacked limits). */
static double stacked(const canvas *c, const char *a, const char *ae, const char *b, const char *be,
                      double x, double base, double cap, double tracking, uint32_t color, bool rule) {
  double small = cap * (rule ? 0.72 : 0.80);
  double wa = run(NULL, a, ae, 0, 0, small, tracking, 0), wb = run(NULL, b, be, 0, 0, small, tracking, 0);
  double w = (wa > wb ? wa : wb) + cap * 0.1;
  if (c) {
    double top = rule ? base - cap * 0.66 : base - cap * 0.78, bot = rule ? base + cap * 0.32 : base + cap * 0.36;
    run(c, a, ae, x + (w - wa) / 2, top, small, tracking, color);
    run(c, b, be, x + (w - wb) / 2, bot, small, tracking, color);
    if (rule) fill_rect(c, x, base - cap * 0.43, x + w, base - cap * 0.43 + cap * 0.07, color);
  }
  return w;
}
static double run(const canvas *c, const char *s, const char *end, double x, double base, double cap,
                  double tracking, uint32_t color) {
  double x0 = x;
  while (s < end) {
    unsigned variable = variable_letter(s, end);
    if (variable) {
      /* The photographed variables have a taller x-height than Termes at the same cap height. */
      x += glyph(c, variable, x, base, cap * (variable == 'E' ? 1.0 : 1.20), color, true) + tracking * cap;
      s += 7;
      continue;
    }
    if (*s == '\\' && (!strncmp(s, "\\frac{", 6) || !strncmp(s, "\\stack{", 7))) {
      bool rule = s[1] == 'f';
      const char *a = s + (rule ? 6 : 7), *ae = group_end(a, end);
      const char *b = ae < end && ae + 1 < end && ae[1] == '{' ? ae + 2 : ae, *be = b == ae ? ae : group_end(b, end);
      x += stacked(c, a, ae, b, be, x, base, cap, tracking, color, rule);
      s = be < end ? be + 1 : be;
      continue;
    }
    static const struct { const char *tag; double scale, shift; } sizes[] = {
      {"\\big{", 1.60, 0.18}, {"\\large{", 1.25, 0.0},
      {"\\small{", 0.84, 0.0}, {"\\raise{", 0.74, -0.17},
    };
    const char *b = NULL;
    double size = 1, shift = 0;
    if (*s == '\\') for (size_t i = 0; i < sizeof sizes / sizeof *sizes; i++) {
      size_t len = strlen(sizes[i].tag);
      if ((size_t)(end - s) < len || strncmp(s, sizes[i].tag, len)) continue;
      b = s + len;
      size = sizes[i].scale;
      shift = sizes[i].shift;
      break;
    }
    if (b) {
      const char *e = group_end(b, end);
      x += run(c, b, e, x, base + cap * shift, cap * size, tracking, color);
      s = e < end ? e + 1 : e;
      continue;
    }
    if (*s == '\\' && !strncmp(s, "\\key{", 5)) {   /* a small keycap: the key's name in a thin box (the R/S of STAT 2-12A3) */
      const char *b = s + 5, *e = group_end(b, end);
      double small = cap * 0.52, tw = run(NULL, b, e, 0, 0, small, tracking, 0), pad = cap * 0.15, w = tw + pad * 2;
      if (c) {
        double lw = cap * 0.055, l = x + cap * 0.06, r = l + w, bot = base + cap * 0.03, top = bot - cap * 0.80;
        run(c, b, e, l + pad, bot - cap * 0.17, small, tracking, color);
        fill_rect(c, l, top, r, top + lw, color); fill_rect(c, l, bot - lw, r, bot, color);
        fill_rect(c, l, top, l + lw, bot, color); fill_rect(c, r - lw, top, r, bot, color);
      }
      x += w + cap * 0.14;
      s = e < end ? e + 1 : e;
      continue;
    }
    if (*s == '\\' && !strncmp(s, "\\box{", 5)) {   /* text printed in a box (the Finance Pac's key boxes: heavy, and as high as two caps) */
      const char *b = s + 5, *e = group_end(b, end);
      double w = run(NULL, b, e, 0, 0, cap, tracking, 0), padx = cap * 0.72, minw = cap * 2.1;
      if (w + 2 * padx < minw) padx = (minw - w) / 2;
      if (c) {
        run(c, b, e, x + padx, base, cap, tracking, color);
        double lw = cap * 0.27, l = x, r = x + w + 2 * padx, top = base - cap - cap * 0.62, bot = base + cap * 0.48;
        fill_rect(c, l, top, r, top + lw, color); fill_rect(c, l, bot - lw, r, bot, color);
        fill_rect(c, l, top, l + lw, bot, color); fill_rect(c, r - lw, top, r, bot, color);
      }
      x += w + 2 * padx;
      s = e < end ? e + 1 : e;
      continue;
    }
    if (*s == '\\' && (!strncmp(s, "\\dot{", 5) || !strncmp(s, "\\ddot{", 6))) {
      bool two = s[1] == 'd' && s[2] == 'd';
      const char *b = s + (two ? 6 : 5), *e = group_end(b, end);
      double w = run(c, b, e, x, base, cap, tracking, color);
      bool low = e > b;
      for (const char *q = b; q < e && low;) { unsigned u = utf8(&q); low = u < 128 && strchr("acegmnopqrsuvwxyz", (int)u); }
      if (c) {
        double d = cap * 0.16, cy = base - cap * (low ? 0.74 : 1.0) - cap * 0.22, m = x + w / 2;
        if (two) { fill_rect(c, m - d * 1.6, cy - d / 2, m - d * 0.6, cy + d / 2, color); fill_rect(c, m + d * 0.6, cy - d / 2, m + d * 1.6, cy + d / 2, color); }
        else fill_rect(c, m - d / 2, cy - d / 2, m + d / 2, cy + d / 2, color);
      }
      x += w;
      s = e < end ? e + 1 : e;
      continue;
    }
    if ((*s == '_' || *s == '^') && s + 1 < end && s[1] == '{') {
      const char *b = s + 2, *e = b; int depth = 1;
      while (e < end && depth) { if (*e == '{') depth++; else if (*e == '}') depth--; if (depth) e++; }
      double small = cap * 0.74, shift = *s == '_' ? cap * 0.32 : -cap * 0.50;
      x += run(c, b, e, x, base + shift, small, tracking, color);
      s = e < end ? e + 1 : e;
      continue;
    }
    if (*s == '\\' && (!strncmp(s, "\\bar{", 5) || !strncmp(s, "\\vec{", 5) || !strncmp(s, "\\hat{", 5))) {
      bool bar = s[1] == 'b', hat = s[1] == 'h';
      const char *b = s + 5, *e = b; int depth = 1;
      while (e < end && depth) { if (*e == '{') depth++; else if (*e == '}') depth--; if (depth) e++; }
      double w = run(c, b, e, x, base, cap, tracking, color);
      /* Over a capital (or a letter with an ascender); lower over x-height letters. */
      bool low = e > b;
      for (const char *q = b; q < e && low;) {
        unsigned u = utf8(&q);
        low = (u < 128 && strchr("acegmnopqrsuvwxyz", (int)u)) ||
              (u >= 0x3b1 && u <= 0x3c9 && u != 0x3b2 && u != 0x3b4 && u != 0x3b6 && u != 0x3b8 &&
               u != 0x3bb && u != 0x3be && u != 0x3c6 && u != 0x3c8);
      }
      unsigned variable = e - b == 7 ? variable_letter(b, e) : 0;
      if (variable && variable != 'E') low = true;
      if (c) {
        double t = cap * (bar ? 0.085 : hat && ee2_lettering ? 0.125 : 0.07);
        double top = base - cap * (bar ? 1.0 : 1.04) * (low ? 0.74 : 1) - cap * 0.14;
        if (variable && !bar && !hat) top -= cap * 0.08;
        double l = x + w * (bar ? 0.12 : 0.22), r = x + w * (bar ? 0.88 : 0.78);
        if (hat) {    /* a small caret */
          double m = (l + r) / 2, hw = (r - l) * (ee2_lettering ? 0.56 : 0.42), hh = cap * 0.22;
          const double left[4][2] = {{m - hw, top + t}, {m, top - hh}, {m, top - hh + t * 1.6}, {m - hw + t * 0.9, top + t}};
          const double right[4][2] = {{m + hw, top + t}, {m, top - hh}, {m, top - hh + t * 1.6}, {m + hw - t * 0.9, top + t}};
          fill_poly(c, left, 4, color); fill_poly(c, right, 4, color);
        } else fill_rect(c, l, top - t, r, top, color);
        if (!bar && !hat) {   /* the arrowhead */
          const double head[3][2] = {{r + t * 1.6, top - t / 2}, {r - t * 2.2, top - t * 3.2}, {r - t * 2.2, top + t * 2.2}};
          fill_poly(c, head, 3, color);
        }
      }
      x += w;
      s = e < end ? e + 1 : e;
      continue;
    }
    unsigned cp = utf8(&s);
    x += glyph(c, cp, x, base, cap, color, false) * (cp == ' ' ? word_space : 1) + tracking * cap;
  }
  return x - x0;
}
static double text_width(const char *s, double cap, double tracking) {
  return run(NULL, s, s + strlen(s), 0, 0, cap, tracking, 0) - tracking * cap;
}
static void text(const canvas *c, const char *s, double x, double base, double cap, double tracking, uint32_t color) {
  run(c, s, s + strlen(s), x, base, cap, tracking, color);
}

static void paint_legend(const canvas *c, const np_card_vector_legend *legend, uint32_t color) {
  double unit = c->W / NP_CARD_VECTOR_UNIT;
  text(c, legend->text, legend->x * unit, legend->baseline * unit, legend->cap * unit, 0.0, color);
}

static void paint_figure(const np_card_vector *card, const canvas *c, int index,
                         uint32_t normal, uint32_t shifted) {
  const np_card_vector_graphic *graphic = &card->graphic[index];
  fill_path(c, graphic->path, graphic->gold ? shifted : normal, !graphic->winding);
  /* The holder can move a figure to fit. Its lettering moves with it. */
  for (int i = 0; i < card->legend_count; i++) {
    const np_card_vector_legend *legend = &card->legend[i];
    if (legend->graphic == index + 1)
      paint_legend(c, legend, legend->gold ? shifted : normal);
  }
}

static void paint_diagrams(const np_card_vector *card, const canvas *c, uint32_t normal, uint32_t shifted) {
  for (int i = 0; i < card->graphic_count; i++) {
    canvas column = *c;
    int key = card->graphic[i].key;
    if (card->source_hp65 && c->label_pitch && key >= 0 && key < 5)
      column.dx += (int)lround(c->label_left + key*c->label_pitch - (K65_A + key*K65_PITCH)*c->W);
    PRINT(&column, paint_figure(card, ink, i, normal, shifted));
  }
  for (int i = 0; i < card->legend_count; i++) {
    const np_card_vector_legend *legend = &card->legend[i];
    if (!legend->graphic)
      PRINT(c, paint_legend(ink, legend, legend->gold ? shifted : normal));
  }
}

/* The HP logo (U+E000: the hp-emblem-card.svg: "hp" between two
 * outlined fields), turned a quarter turn as the card prints it, as large as
 * fits a w x h box centered on (cx, cy). */
static void hp_logo(const canvas *c, double cx, double cy, double w, double h, uint32_t color, bool clockwise) {
  int g = stbtt_FindGlyphIndex(&heros, 0xE000);
  if (!g) return;
  int x0, y0, x1, y1; stbtt_GetGlyphBox(&heros, g, &x0, &y0, &x1, &y1);
  if (x1 <= x0 || y1 <= y0) return;
  /* turned, the logo's height runs across the box and its width along it */
  float s = (float)fmin(w / (y1 - y0), h / (x1 - x0));
  int bx0, by0, bx1, by1; stbtt_GetGlyphBitmapBox(&heros, g, s, s, &bx0, &by0, &bx1, &by1);
  int bw = bx1 - bx0, bh = by1 - by0;
  if (bw <= 0 || bh <= 0 || bw > 2048 || bh > 2048) return;
  unsigned char *bm = calloc((size_t)bw * bh, 1);
  if (!bm) return;
  stbtt_MakeGlyphBitmap(&heros, bm, bw, bh, bw, s, s, g);
  /* rotate 90 degrees counter-clockwise: bitmap (i, j) -> (j, bw - 1 - i) */
  int ox = (int)lround(cx - bh / 2.0), oy = (int)lround(cy - bw / 2.0 - lift_of(c, cy, cy));
  for (int j = 0; j < bh; j++) for (int i = 0; i < bw; i++) {
    int px = ox + (clockwise ? bh - 1 - j : j);
    int py = oy + (clockwise ? i : bw - 1 - i);
    if (px >= 0 && py >= 0 && px < c->w && py < c->h) blend(&c->px[(size_t)py * c->w + px], color, bm[j * bw + i]);
  }
  free(bm);
}

/* A label centered on key k of a row, shrunk to its column when wider. A label
 * starting "\\mid{x}" prints x midway between key k-1 and key k first (ME1-15A's
 * "or" between its C and D labels). */
static void label(const canvas *c, const char *s, int k, double base, uint32_t color,
                  double room_fraction) {
  if (!strncmp(s, "\\mid{", 5)) {
    const char *b = s + 5, *e = group_end(b, b + strlen(b));
    char mid[96];
    snprintf(mid, sizeof mid, "%.*s", (int)(e - b), b);
    double cap = CAP * c->H, w = text_width(mid, cap, 0.02);
    text(c, mid, (KEY_A + KEY_PITCH * (k - 0.5)) * c->W - w / 2, base, cap, 0.02, color);
    s = *e ? e + 1 : e;
    while (*s == ' ') s++;
  }
  if (!*s) return;
  double cap = CAP * c->H, room = room_fraction * c->W;
  /* A lone operator (FOLLOW ME's + - x /) is printed as a large symbol. */
  if (!strcmp(s, "+") || !strcmp(s, "\u2212") || !strcmp(s, "\u00d7") || !strcmp(s, "\u00f7")) cap *= 1.6;
  double w = text_width(s, cap, 0.02);
  if (w > room) { cap *= room / w; w = room; }
  text(c, s, (KEY_A + KEY_PITCH * k) * c->W - w / 2, base, cap, 0.02, color);
}

/* ---- the HP-65 card --------------------------------------------------------
 * Measured on the 507 HP-65 manual card images (pacs/card-art; README.md):
 * printing on a card (drawn in the real card's colors, white on black: ink65), a rounded outline with a chamfered upper-left
 * corner, the HP badge at the left end (or the right, on cards without a short
 * name down the right edge), the title, the printed ID (larger), and one row of
 * A-E labels of one or two lines. Key centers 0.147 + 0.1705 k of the width. */
#define PI65 3.14159265358979323846
#define P65 0xff161616      /* the manuals' ink, and the blank card's */
#define W65 0xfffbfaf6      /* the manuals' card, and the blank card's */
/* What the HP-65's printing is drawn in: the real cards are white printing on a black
 * card, as the HP-67/97's are; the manuals print them inverted, black
 * on white. A blank card keeps the manuals' colors (P65). */
static uint32_t ink65 = P65;
#define K65_ROOM 0.160
#define T65_CENTER 0.36     /* title center, of W (measured per card when known) */
#define T65_BASE 0.365      /* one line; a title of two lines sits at T65_BASE2 */
#define T65_BASE2A 0.275
#define T65_BASE2B 0.43
#define T65_CAP 0.128
#define ID65_RIGHT 0.88
#define ID65_BASE 0.40
#define ID65_CAP 0.175
#define L65_CAP1 0.150      /* a single-line label's cap height and baseline */
#define L65_ONE 0.710
#define L65_CAP2 0.140      /* two-line labels: cap height, first and second baselines */
#define L65_TWO1 0.655
#define L65_TWO2 0.835
#define O65_LINE 0.016      /* outline stroke, of H */
static int outline_arc(double (*pt)[2], double x, double y, double radius,
                       int start, int end) {
  int steps = (end - start) / 10 + 1;
  for (int i = 0; i <= steps; i++) {
    double angle = (start + (end - start) * (double)i / steps) * PI65 / 180;
    pt[i][0] = x + radius * cos(angle);
    pt[i][1] = y + radius * sin(angle);
  }
  return steps + 1;
}

/* Inset arcs share the same centers, including the small fillets at the 45-degree cuts. */
static int card_outline(double W, double H, bool hp65, unsigned clipped,
                        double inset, double (*pt)[2]) {
  double r = fmin(W * (hp65 ? CARD_RADIUS_65 : CARD_RADIUS_6797), H / 2);
  double join = fmin(W * (hp65 ? CARD_JOIN_65 : CARD_JOIN_6797), H / 4);
  double cut = fmin(W * CARD_CUT, H / 2);
  double end = cut + (sqrt(2.0) - 1) * join;
  /* The sole HP-65 track has its tab at the upper left. */
  bool top_cut = (clipped & (hp65 ? 1 : 2)) != 0;
  int n = top_cut ? outline_arc(pt, end, join, join-inset, 225, 270)
                  : outline_arc(pt, r, r, r-inset, 180, 270);
  n += outline_arc(pt+n, W-r, r, r-inset, 270, 360);
  if (!hp65 && (clipped & 1)) {
    n += outline_arc(pt+n, W-join, H-end, join-inset, 0, 45);
    n += outline_arc(pt+n, W-end, H-join, join-inset, 45, 90);
  } else {
    n += outline_arc(pt+n, W-r, H-r, r-inset, 0, 90);
  }
  n += outline_arc(pt+n, r, H-r, r-inset, 90, 180);
  if (top_cut)
    n += outline_arc(pt+n, join, end, join-inset, 180, 225);
  return n;
}

int np_card_vector_outline(double width, double height, bool hp65, unsigned clipped,
                           double points[NP_CARD_OUTLINE_POINTS][2]) {
  return card_outline(width, height, hp65, clipped, 0, points);
}

static unsigned card_clipped(const np_card_vector *card) {
  return (card->tab_intact[1] ? 0 : 2) | (card->tab_intact[0] ? 0 : 1);
}

/* The printed surface is opaque. Apply its silhouette once, after the ink,
 * so a partial pixel keeps its stock color when drawn over another surface. */
bool np_card_vector_clip(uint32_t *pixels, int width, int height, bool hp65,
                         unsigned clipped, uint32_t background) {
  if (!pixels || width < 1 || height < 1 ||
      (size_t)width > SIZE_MAX / sizeof *pixels / (size_t)height) return false;
  double points[NP_CARD_OUTLINE_POINTS][2];
  np_face_polygon outline = {.count=np_card_vector_outline(width, height, hp65, clipped, points)};
  for (int i = 0; i < outline.count; i++) {
    outline.x[i] = points[i][0];
    outline.y[i] = points[i][1];
  }
  const size_t count = (size_t)width * height;
  uint32_t *coverage = calloc(count, sizeof *coverage);
  if (!coverage) return false;
  bool ok = np_path_polygon_alpha(coverage, width, height, &outline, 0, 0, 1, 1);
  if (ok) for (size_t i = 0; i < count; i++) {
    unsigned alpha = coverage[i] >> 24;
    if (alpha == 255) {
      pixels[i] |= 0xff000000u;
    } else if (!alpha) {
      pixels[i] = background;
    } else if (!(background >> 24)) {
      pixels[i] = (pixels[i] & 0xffffffu) | (alpha << 24);
    } else {
      unsigned card = alpha * 255, behind = (background >> 24) * (255 - alpha);
      unsigned total = card + behind;
      uint32_t mixed = ((total + 127) / 255) << 24;
      for (int shift = 0; shift < 24; shift += 8) {
        unsigned stock = (pixels[i] >> shift) & 255, ground = (background >> shift) & 255;
        mixed |= ((stock * card + ground * behind + total / 2) / total) << shift;
      }
      pixels[i] = mixed;
    }
  }
  free(coverage);
  return ok;
}

static void paint_code(const np_card_vector *card, const canvas *c) {
  double squares[NP_CARD_CODE_PLACES];
  int count = np_card_vector_code_squares(card, squares);
  for (int i = 0; i < count; i++)
    fill_rect(c, squares[i] * c->W / NP_CARD_VECTOR_UNIT, 0,
              (squares[i] + code_width(card)) * c->W / NP_CARD_VECTOR_UNIT,
              code_depth(c, card), WHITE);
}

/* Text drawn turned a quarter turn clockwise (it reads downwards), its tops
 * facing the right; (x, y) is the left of the column and the top of the run. */
static void text_down(const canvas *c, const char *s, double x, double y, double cap,
                      double tracking, uint32_t color) {
  double tw = text_width(s, cap, tracking);
  int w = (int)ceil(tw) + 4, h = (int)ceil(cap * 1.5) + 4;
  if (w < 1 || h < 1 || w > 8192 || h > 2048) return;
  uint32_t *m = calloc((size_t)w * h, 4);
  if (!m) return;
  for (size_t i = 0; i < (size_t)w * h; i++) m[i] = 0xff000000u;
  canvas t = {.px=m, .w=w, .h=h, .W=c->W, .H=c->H};
  text(&t, s, 2, 2 + cap * 1.2, cap, tracking, 0xffffffffu);
  /* (i, j) in the strip -> (x + (h - 1 - j), y + i) on the card */
  for (int j = 0; j < h; j++) for (int i = 0; i < w; i++) {
    unsigned a = m[(size_t)j * w + i] & 255;
    int px = (int)lround(x) + (h - 1 - j), py = (int)lround(y - lift_of(c, y, y + w)) + i;
    if (a && px >= 0 && py >= 0 && px < c->w && py < c->h) blend(&c->px[(size_t)py * c->w + px], color, a);
  }
  free(m);
}
static double card65_label_x(const canvas *c, double column) {
  return c->label_pitch ? c->label_left + column*c->label_pitch : (K65_A + column*K65_PITCH)*c->W;
}

/* A label of one to three lines ("\\" between them), centered on key k; "\box{x}"
 * prints x in a box (inline, by run()). */
static void label65(const canvas *c, const char *s, int k, double shift, double room) {
  /* "\\mid{x}" prints x on the upper line, midway between key k-1 and key k, before the label
   * itself (EE 1-07A1's "△→Y" and "Y→△"). */
  if (!strncmp(s, "\\mid{", 5)) {
    const char *b = s + 5, *e = group_end(b, b + strlen(b));
    char mid[96];
    snprintf(mid, sizeof mid, "%.*s", (int)(e - b), b);
    double cap = L65_CAP2 * c->H, w = text_width(mid, cap, 0.02);
    text(c, mid, card65_label_x(c, k - 0.5) - w / 2, (L65_TWO1 + shift) * c->H, cap, 0.02, ink65);
    s = *e ? e + 1 : e;
  }
  if (!*s) return;
  /* "\\boxall{A\\\\B}": the whole label, all its lines, printed in one box. */
  char boxed[320];
  bool boxall = false;
  if (!strncmp(s, "\\boxall{", 8)) {
    size_t n = strlen(s + 8);
    if (n && s[8 + n - 1] == '}') n--;
    snprintf(boxed, sizeof boxed, "%.*s", (int)n, s + 8);
    s = boxed;
    boxall = true;
  }
  double wmax = 0, ctop = 1e9, cbot = 0;
  /* Up to three lines, "\\\\" between them, the first on top. */
  char line[3][96] = {{0}};
  int lines = 0;
  for (const char *p = s; lines < 3; lines++) {
    const char *br = strstr(p, "\\\\");
    const char *lf = strchr(p, '\n');
    if (lf && (!br || lf < br)) br = lf;
    size_t n = br ? (size_t)(br - p) : strlen(p);
    if (n > 95) n = 95;
    memcpy(line[lines], p, n); line[lines][n] = 0;
    if (!br) { lines++; break; }
    p = br + (*br == '\n' ? 1 : 2);
  }
  static const double base1[] = {L65_ONE}, base2[] = {L65_TWO1, L65_TWO2}, base3[] = {0.565, 0.715, 0.865};
  /* A boxed label (\\boxall) sits higher and is centered in its box: measured on the 600 dpi scans of FIN 1-16A/20A/25A/38A. */
  static const double bbox1[] = {0.720}, bbox2[] = {0.580, 0.750};
  const double *bases = lines == 1 ? base1 : lines == 2 ? base2 : base3;
  if (boxall && lines == 1) bases = bbox1;
  if (boxall && lines == 2) bases = bbox2;
  double cx = card65_label_x(c, k);
  for (int i = 0; i < lines; i++) {
    const char *t = line[i];
    double cap = (lines == 1 ? L65_CAP1 : lines == 2 ? L65_CAP2 : 0.118) * c->H;
    /* A label that is one operator is printed as a large symbol (\\big{} enlarges others). */
    if (lines == 1 && (!strcmp(t, "+") || !strcmp(t, "\u2212") || !strcmp(t, "\u00d7") || !strcmp(t, "\u00f7"))) cap *= 1.6;
    double w = text_width(t, cap, 0.02);
    /* HP's condensed lettering: narrow a wide label (to 80%) before making it smaller. */
    squeeze = 1.0;
    if (w > room) { squeeze = room / w < 0.8 ? 0.8 : room / w; w *= squeeze; }
    if (w > room) { cap *= room / w; w = room; }
    double base = (bases[i] + shift) * c->H;
    /* clear of the next line: a subscript here, or a mark or superscript on it */
    if (lines > 1 && i + 1 < lines && (strstr(line[i], "_{") || strpbrk(line[i], "gjpqy") || strstr(line[i + 1], "^{") ||
        strstr(line[i + 1], "\\dot{") || strstr(line[i + 1], "\\ddot{") || strstr(line[i + 1], "\\bar{") ||
        strstr(line[i + 1], "\\hat{") || strstr(line[i + 1], "\\vec{"))) base -= 0.035 * c->H;
    text(c, t, cx - w / 2, base, cap, 0.02, ink65);
    if (w > wmax) wmax = w;
    if (base - cap < ctop) ctop = base - cap;
    if (base + (boxall ? 0.0 : cap * 0.22) > cbot) cbot = base + (boxall ? 0.0 : cap * 0.22);
    squeeze = 1.0;
  }
  if (boxall && wmax > 0) {
    /* The printed box: a heavy line (0.042 of the card's height) and 0.088 round the ink. */
    double pad = 0.088 * c->H, lw = 0.042 * c->H;
    double padx = 0.072 * c->H;
    double l = cx - wmax / 2 - padx, r = cx + wmax / 2 + padx, top = ctop - pad, bot = cbot + pad;
    fill_rect(c, l, top, r, top + lw, ink65); fill_rect(c, l, bot - lw, r, bot, ink65);
    fill_rect(c, l, top, l + lw, bot, ink65); fill_rect(c, r - lw, top, r, bot, ink65);
  }
}
/* Rounded vector rectangles for the writing boxes and the card outline. */
static void rounded(const canvas *c, double x, double y, double w, double h,
                    double radius, uint32_t color) {
  double pts[36][2];
  for (int corner=0; corner<4; corner++) {
    double cx=x+(corner==0 || corner==1 ? w-radius : radius);
    double cy=y+(corner==1 || corner==2 ? h-radius : radius);
    for (int i=0; i<=8; i++) {
      double angle=(corner-1+i/8.0)*PI65/2;
      pts[corner*9+i][0]=cx+radius*cos(angle);
      pts[corner*9+i][1]=cy+radius*sin(angle);
    }
  }
  fill_poly(c,pts,36,color);
}

/* The HP badge: the logo, filling the x, y, w, h box. */
static void card_badge(const canvas *c,double x,double y,double w,double h,uint32_t ink,bool clockwise) {
  hp_logo(c,x+w/2,y+h/2,w,h,ink,clockwise);
}

static void title65(const canvas *c, const np_card_vector *card, double limit) {
  const double W = c->W, H = c->H;
  const char *br = strstr(card->title, "\\\\");
  char line[2][sizeof card->title] = {{0}};
  if (br) {
    snprintf(line[0], sizeof line[0], "%.*s", (int)(br - card->title), card->title);
    snprintf(line[1], sizeof line[1], "%s", br + 2);
  } else snprintf(line[0], sizeof line[0], "%s", card->title);
  double center = (card->title_center ? card->title_center / (double)NP_CARD_VECTOR_UNIT : T65_CENTER) * W;
  for (int i = 0; i < (br ? 2 : 1); i++) {
    if (!line[i][0]) continue;
    double cap = T65_CAP * H * (card->ee2_lettering ? 1.035 : 1.0);
    double tw = text_width(line[i], cap, 0.0);
    double room = limit - 0.07 * W;
    if (tw > room) { cap *= room / tw; tw = room; }
    double x = center - tw / 2;
    if (x < 0.07 * W) x = 0.07 * W;
    if (x + tw > limit) x = limit - tw;
    text(c, line[i], x,
                  ((br ? (i ? T65_BASE2B : T65_BASE2A) : T65_BASE) +
                   card->title_shift / (double)NP_CARD_VECTOR_UNIT) * H, cap, 0.0, ink65);
  }
}

static bool paint65(const np_card_vector *card, canvas *c) {
  const double W = c->W, H = c->H;
  canvas shape = *c;
  shape.lift = 0;
  ink65 = card->writing_surface ? P65 : WHITE;
  if (card->writing_surface) {
    /* HP-65 Owner's Handbook, pp. 75 and 91: one arrow and five light
       writing boxes in the shaded lower band. The title goes above it. */
    uint32_t band = 0xff686866;
    double inner[NP_CARD_OUTLINE_POINTS][2];
    int corners = card_outline(W, c->h, true, card_clipped(card), O65_LINE * H, inner);
    /* the light upper part ends where it did above the boxes, which move up with the lift */
    for (int i=0; i<corners; i++) inner[i][1]=fmin(inner[i][1],0.435*H-c->lift);
    if (!fill_poly(&shape,inner,corners,W65)) return false;
    for (int k=0; k<5; k++) {
      double cx=card65_label_x(c,k);
      STOCK_MARK(c, rounded(ink,cx-.078*W,.46*H,.156*W,.47*H,.06*H,W65));
    }
    if (card->tab_intact[0]) {
      double cut = CARD_CUT*W, width = .025*H;
      const double score[][2]={{0,cut-width},{cut-width,0},{cut,0},{0,cut}};
      fill_poly(&shape,score,4,band);
    }
    const double arrow[][2]={{.021*W,.70*H},{.050*W,.54*H},{.050*W,.86*H}};
    if (!c->window) fill_poly(c,arrow,3,W65);
  }
  /* The badge can be at either end of printed HP-65 cards. */
  paint_code(card, c);
  if (!c->window && !card->no_badge) {
    canvas badge = *c;
    badge.lift = 0;
    if (card->writing_surface)
      card_badge(c,.948*W,.50*H,.032*W,.36*H,W65,false);
    else
      card_badge(&badge,(card->badge_right ? .949 : .0157)*W,
                 (card->badge_right ? .510 : .545)*c->h,.0335*W,.384*c->h,ink65,!card->badge_right);
  }
  /* Title, printed ID and the short name down the right edge. */
  ee2_lettering = card->ee2_lettering;
  double idr = (card->id_right ? card->id_right / (double)NP_CARD_VECTOR_UNIT : ID65_RIGHT) * W;
  double icap = ID65_CAP * H * (ee2_lettering ? 1.125 : 1.0);
  if (ee2_lettering) {
    squeeze = 1.015;
    word_space = 1.34;
  }
  double iw = text_width(card->id, icap, 0.0);
  if (c->window) idr = fmin(idr, ID65_RIGHT * W);
  PRINT(c, text(ink, card->id, idr - iw,
                (ID65_BASE + card->id_shift / (double)NP_CARD_VECTOR_UNIT) * H, icap, 0.0, ink65));
  /* Keep both baselines together if the measured title needs clearance. */
  if (ee2_lettering) {
    squeeze = 1.055;
    word_space = 1.12;
  }
  PRINT(c, title65(ink, card, idr - iw - 0.025 * W));
  squeeze = word_space = 1.0;
  double label_room = (card->label_room > 0 ? card->label_room / (double)NP_CARD_VECTOR_UNIT : K65_ROOM) * W;
  /* Some pac cards print an asterisk at the top left of key
   * A's label cell (every Aviation Pac card; "An asterisk on the left side of
   * the card is a reminder to initialize by pressing [g] [·Y]" — Aviation Pac
   * manual p. 3). Measured on the scans in pacs/card-art, the mark is a small
   * star about 0.05 of the card's height, its ink from 0.495 to 0.55 of the
   * height — the top of the label area, above a one-line label too — ending
   * about 0.023 of the width left of the label's first line (AV 1-02A: at
   * 0.109-0.117 of the width, beside the ↓ of ↓TIME), but never further left
   * than 0.075 of the width, clear of the badge. It was drawn with a 0.19 H
   * cap whose glyph hangs a full cap above its baseline, so the mark landed
   * a label row above the labels — only the top half of an asterisk showed. */
  if (card->star && card->label[1][0][0]) {
    const char *br = strstr(card->label[1][0], "\\\\");
    size_t n = br ? (size_t)(br - card->label[1][0]) : strlen(card->label[1][0]);
    char first[96];
    if (n > 95) n = 95;
    memcpy(first, card->label[1][0], n); first[n] = 0;
    double cap = (br ? L65_CAP2 : L65_CAP1) * H;
    squeeze = 1.0;
    double w = text_width(first, cap, 0.02);
    if (w > label_room) { squeeze = label_room / w < 0.8 ? 0.8 : label_room / w; w *= squeeze; }
    if (w > label_room) { cap *= label_room / w; w = label_room; }
    squeeze = 1.0;
    double right = card65_label_x(c, 0) - w / 2 - 0.023 * W;
    if (right < 0.075 * W) right = 0.075 * W;
    /* the glyph's ink is 0.41 of its cap high and 0.46 wide, hanging from
     * one cap above its baseline down to 0.59 of it (Heros' asterisk) */
    double scap = 0.125 * H;
    PRINT(c, text(ink, "*", right - 0.46 * scap, 0.495 * H + scap, scap, 0, ink65));
  }
  if (!c->window && card->edge[0]) {   /* the short name down the right edge, shrunk to the card's height */
    if (ee2_lettering) squeeze = 0.94;
    double ecap = (ee2_lettering ? 0.144 : 0.15) * H;
    double spacing = ee2_lettering ? 0.035 : 0.06;
    double ew = text_width(card->edge, ecap, spacing);
    double available = (ee2_lettering ? 0.75 : 0.82) * H;
    if (ew > available) {
      ecap *= available / ew;
      ew = available;
    }
    double top = ee2_lettering || card->edge_centered ? (H - ew) * 0.5 : 0.10 * H;
    text_down(c, card->edge, 0.957 * W + (0.15 * H - ecap) * 0.5, top, ecap, spacing, ink65);
    squeeze = 1.0;
  }
  hp65_labels = true;
  double label_shift = card->label_shift / (double)NP_CARD_VECTOR_UNIT;
  for (int k = 0; k < 5; k++) PRINT(c, label65(ink, card->label[1][k], k, label_shift, label_room));
  hp65_labels = false;
  paint_diagrams(card, c, ink65, ink65);
  ee2_lettering = false;
  ink65 = P65;
  return true;
}

static void turn_card(uint32_t *pixels, size_t n) {
  for (size_t i = 0; i < n / 2; i++) {
    uint32_t tmp = pixels[i];
    pixels[i] = pixels[n - 1 - i];
    pixels[n - 1 - i] = tmp;
  }
}

/* Scored diagonal, broad edge rules and opposed feed arrows on 67/97
   writable stock. Measurements are relative to the edges of the card. */
static void writable_end(const canvas *c, const char *number, bool intact,
                         double cut) {
  double W=c->W,H=c->H;
  if (intact) {
    /* Three dashes along the scored tab. The far ends meet the card edge. */
    for (int i=0; i<3; i++) {
      double a=i*.36,b=a+.22;
      double ax=a*cut,ay=(1-a)*cut;
      double bx=b*cut,by=(1-b)*cut;
      const double dash[][2]={{ax,ay},{bx,by},{bx,by-.052*H},{ax,ay-.052*H}};
      fill_poly(c,dash,4,P65);
    }
  }
  const double arrow[][2]={{.020*W,.39*H},{.046*W,.235*H},{.046*W,.545*H}};
  if (!c->window || !c->window->handheld) {
    fill_poly(c,arrow,3,P65);
    text(c,number,.047*W,.466*H,.136*H,0,P65);
  }
}

static void writable_marks(const np_card_vector *card,canvas *c) {
  double W=c->W,H=c->H;
  size_t n=(size_t)c->w*c->h;
  writable_end(c,"1",card->tab_intact[1],CARD_CUT*W);
  turn_card(c->px,n);
  canvas turned = *c;
  turned.split = H - c->split;   /* the turned frame's split, measured from the other edge */
  writable_end(&turned,"2",card->tab_intact[0],CARD_CUT*W);
  turn_card(c->px,n);
  bool handheld = c->window && c->window->handheld;
  double bottom = handheld ? .975 : 1;
  if (handheld) {
    /* Inset both rules and the rightmost tick from the holder ends. */
    STOCK_MARK(c, fill_rect(ink,.067*W,.065*H,.902*W,.127*H,P65));
    STOCK_MARK(c, fill_rect(ink,.067*W,.950*H,.902*W,bottom*H,P65));
  } else {
    fill_rect(c,.057*W,0,.925*W,.091*H,P65);
    fill_rect(c,.052*W,.950*H,.927*W,H,P65);
  }
  for (int i=0; i<=5; i++) {
    double x=(KEY_A+KEY_PITCH*(i-.5))*W;
    if (handheld) x=fmin(x,.893*W);
    if (handheld) STOCK_MARK(c, fill_rect(ink,x-.0085*W,.865*H,x+.0085*W,bottom*H,P65));
    else fill_rect(c,x-.0085*W,.865*H,x+.0085*W,bottom*H,P65);
  }
  if (!handheld && !card->no_badge)
    card_badge(c,.013*W,.545*H,.033*W,.38*H,P65,false);
}

static bool paint_card(const np_card_vector *card, uint32_t *pixels, int width, int height,
                       uint32_t background, const ink_window *window,
                       double label_left, double label_pitch) {
  if (!card || !pixels || width < 16 || height < 4 || !fonts_ready()) return false;
  if (card->rotate180) {   /* the card turned upside down: paint it upright, then reverse the picture */
    np_card_vector upright = *card;
    upright.rotate180 = false;
    double upright_left = label_pitch ? width - label_left - 4*label_pitch : 0;
    if (!paint_card(&upright, pixels, width, height, background, window, upright_left, label_pitch))
      return false;
    turn_card(pixels, (size_t)width * height);
    return true;
  }
  /* The template is taller than the card by the lift (the card is
   * 71 x 11 mm, 6.45:1; the template was measured at 6.19:1 on the manuals' pictures). */
  double template_h = height * NP_CARD_VECTOR_ASPECT / TEMPLATE_ASPECT;
  canvas c = {.px=pixels, .w=width, .h=height, .W=width, .H=template_h, .window=window,
              .split=card_split(card) * template_h, .lift=template_h - height,
              .label_left=label_left, .label_pitch=label_pitch};
  uint32_t stock = card->hp65 && card->writing_surface ? 0xff686866 : np_card_vector_ground(card);
  for (size_t i = 0; i < (size_t)width * height; i++) pixels[i] = stock;
  if (card->hp65)
    return paint65(card, &c) &&
      np_card_vector_clip(pixels, width, height, true, card_clipped(card), background);
  const double W = c.W, H = c.H;
  canvas shape = c;
  shape.lift = 0;
  /* The writable side is light stock with dark lettering (HP-97 photo). */
  uint32_t ink = card->writing_surface ? P65 : WHITE;
  uint32_t accent = card->writing_surface ? P65 : GOLD;
  /* An intact corner has a scored diagonal. Each track has its own tab. */
  double cut = CARD_CUT * W, score = H * 0.024;
  if (card->tab_intact[0] && !card->writing_surface) {
    const double seam[][2] = {{W-cut,height}, {W-cut+score,height},
                              {W,height-cut+score}, {W,height-cut}};
    fill_poly(&shape, seam, 4, 0xff64625c);
  }
  if (card->tab_intact[1] && !card->writing_surface) {
    const double seam[][2] = {{cut,0}, {cut-score,0}, {0,cut-score}, {0,cut}};
    fill_poly(&shape, seam, 4, 0xff64625c);
  }
  paint_code(card, &c);
  /* The HP badge. */
  if (card->writing_surface)
    writable_marks(card,&c);
  else if ((!window || !window->handheld) && !card->no_badge)
    card_badge(&shape,BADGE_6797_LEFT*W,.409*height,BADGE_6797_WIDTH*W,.510*height,GOLD,false);
  /* Title and printed ID. */
  double cap = CAP * H;
  if (card->title[0]) {
    /* One line, or two where the card breaks it ("\\\\"): smaller, at 0.29 and 0.43 of H. */
    const char *br = strstr(card->title, "\\\\");
    char line[2][sizeof card->title] = {{0}};
    if (br) {
      snprintf(line[0], sizeof line[0], "%.*s", (int)(br - card->title), card->title);
      snprintf(line[1], sizeof line[1], "%s", br + 2);
    } else snprintf(line[0], sizeof line[0], "%s", card->title);
    for (int i = 0; i < (br ? 2 : 1); i++) {
      double tcap = br ? cap * 0.95 : cap, track = br ? 0.02 : 0.08;
      double tw = text_width(line[i], tcap, track);
      double room = (TITLE_RIGHT - TITLE_LEFT) * W;
      if (tw > room) { tcap *= room / tw; tw = room; }
      double x = (card->reversible ? 0.40 : TITLE_CENTER) * W - tw / 2;
      if (x < TITLE_LEFT * W) x = TITLE_LEFT * W;
      if (x + tw > TITLE_RIGHT * W) x = TITLE_RIGHT * W - tw;
      uint32_t color = card->title_gold ? accent : ink;
      PRINT(&c, text(ink, line[i], x,
                     (card->reversible ? 0.60 : br ? (i ? 0.43 : 0.29) : TITLE_BASE) * H,
                     tcap, track, color));
    }
  }
  double id_left = (card->reversible ? 0.85 : ID_LEFT) * W;
  if (window && window->handheld) id_left = fmin(id_left, .90 * W - text_width(card->id, cap, .06));
  PRINT(&c, text(ink, card->id, id_left,
                 (card->reversible ? 0.60 : ID_BASE) * H, cap, 0.06, accent));
  if (card->turned[0]) {
    /* A two-way card's other legend (the Users' Library thermal-07's card 2): one line
     * upside down along the bottom edge, where the white row stands, read with the card turned; set
     * as the title is. The turned frame puts it at the white row's place mirrored (0.110-0.232). */
    turn_card(pixels, (size_t)width * height);
    canvas reverse = c;
    reverse.split = H - c.split;
    ink_window reversed;
    if (window) {
      reversed = *window;
      reversed.rotated = !reversed.rotated;
      reverse.window = &reversed;
    }
    double tcap = cap, tw = text_width(card->turned, tcap, 0.08), room = (TITLE_RIGHT - TITLE_LEFT) * W;
    if (tw > room) { tcap *= room / tw; tw = room; }
    double x = 0.40 * W - tw / 2;
    if (x < TITLE_LEFT * W) x = TITLE_LEFT * W;
    PRINT(&reverse, text(ink, card->turned, x, (1 - ROW_BASE_N + CAP) * H, tcap, 0.08, WHITE));
    turn_card(pixels, (size_t)width * height);
  }
  if (card->reversible) {
    turn_card(pixels, (size_t)width * height);
    canvas reverse = c;
    reverse.split = H - c.split;   /* the turned frame's split, measured from the other edge */
    ink_window reversed;
    if (window) {
      reversed = *window;
      reversed.rotated = !reversed.rotated;
      reverse.window = &reversed;
    }
    for (int k = 0; k < 5; k++)
      PRINT(&reverse, label(ink, card->label[0][k], k, ROW_BASE_N * H, WHITE, KEY_ROOM));
    turn_card(pixels, (size_t)width * height);
  }
  for (int k = 0; k < 5; k++) {
    double room = KEY_ROOM;
    if (k == 0 && !card->writing_surface && !card->no_badge && (!window || !window->handheld))
      room = 2 * (KEY_A - BADGE_6797_LEFT - BADGE_6797_WIDTH - .004);
    if (!card->reversible) PRINT(&c, label(ink, card->label[0][k], k, ROW_BASE_F * H, accent, room));
    uint32_t color = ink;
    const char *white = card->label[1][k], *br = strstr(white, "\\\\");
    if (br && !card->reversible && !card->writing_surface) {
      /* An unshifted label of two lines ("New\\Moon"): the
       * first line where a shifted label would stand, but in the key row's ink. */
      char first[sizeof card->label[1][k]];
      snprintf(first, sizeof first, "%.*s", (int)(br - white), white);
      PRINT(&c, label(ink, first, k, ROW_BASE_F * H, color, room));
      white = br + 2;
    }
    PRINT(&c, label(ink, white, k, (card->writing_surface ? .82 : ROW_BASE_N) * H, color, room));
  }
  paint_diagrams(card, &c, WHITE, GOLD);
  return np_card_vector_clip(pixels, width, height, false, card_clipped(card), background);
}

bool np_card_vector_paint(const np_card_vector *card, uint32_t *pixels, int width, int height,
                          uint32_t background) {
  return paint_card(card, pixels, width, height, background, NULL, 0, 0);
}

/* Average the source rows covered by a destination pixel. Point sampling
   can skip the first ink row of a glyph when the tray is compressed. */
static uint32_t compressed_pixel(const uint32_t *column, int stride, int top, int bottom,
                                  int dest, int height, int visible_h, int lip) {
  unsigned rgb[3] = {0}, weight = 0;
  for (int row = top; row < bottom; row++) {
    if (row < lip) continue;
    uint32_t p = column[(size_t)row * stride];
    unsigned alpha = p >> 24;
    if (!alpha) continue;
    int start = row * visible_h, end = start + visible_h;
    if (start < dest * height) start = dest * height;
    if (end > (dest + 1) * height) end = (dest + 1) * height;
    unsigned part = (end - start) * alpha;
    for (int c = 0; c < 3; c++) rgb[c] += ((p >> (c * 8)) & 255) * part;
    weight += part;
  }
  if (!weight) return 0;
  uint32_t pixel = ((weight + height / 2) / height) << 24;
  for (int c = 0; c < 3; c++) pixel |= ((rgb[c] + weight / 2) / weight) << (c * 8);
  return pixel;
}

/* Find the horizontal span common to the rows occupied by the card.
   Holder contours have one left and one right edge at each height. The
   extrema of the intersecting segments are at a vertex or at top/bottom. */
static bool card65_holder_position(const np_card_clip *clip, int width, int height,
                                   int w, int h, int preferred_x, int *x, int *y) {
  double top = 0, bottom = height;
  if (clip) {
    double min_y = clip->point[0].y, max_y = min_y;
    for (int i = 1; i < clip->count; i++) {
      min_y = fmin(min_y, clip->point[i].y);
      max_y = fmax(max_y, clip->point[i].y);
    }
    top = fmax(top, ceil(min_y));
    bottom = fmin(bottom, floor(max_y));
  }
  if (h > bottom - top) return false;
  *y = (int)floor((top + bottom - h) / 2);
  double left = 0, right = width;
  if (clip) {
    double area = 0;
    for (int i = 0, j = clip->count - 1; i < clip->count; j = i++)
      area += clip->point[j].x * clip->point[i].y - clip->point[i].x * clip->point[j].y;
    for (int i = 0, j = clip->count - 1; i < clip->count; j = i++) {
      double ay = clip->point[j].y, by = clip->point[i].y;
      double first = fmax(*y, fmin(ay, by)), last = fmin(*y + h, fmax(ay, by));
      if (first > last || ay == by) continue;
      double ax = clip->point[j].x, slope = (clip->point[i].x - ax) / (by - ay);
      double a = ax + (first - ay) * slope, b = ax + (last - ay) * slope;
      if ((by > ay) == (area < 0)) left = fmax(left, fmax(a, b));
      else right = fmin(right, fmin(a, b));
    }
  }
  if (w > floor(right) - ceil(left)) return false;
  *x = (int)fmax(ceil(left), fmin(preferred_x, floor(right) - w));
  return true;
}

/* Shift the entire HP-65 design into the opening. Only reduce its width
   when the original size cannot fit. Keep its own proportions and print
   positions, including the vertical text beside the logo. */
static bool card65_fit_holder(const np_card_clip *clip, int width, int height,
                              double anchor, double first, int *w, int *h, int *x, int *y) {
  int low = 16, high = *w;
  while (low <= high) {
    int candidate = low + (high - low) / 2;
    int rows = (int)lround(candidate / NP_CARD_VECTOR_ASPECT);
    int left, top;
    if (card65_holder_position(clip, width, height, candidate, rows,
                               (int)lround(anchor - first * candidate), &left, &top)) {
      *w = candidate;
      *h = rows;
      *x = left;
      *y = top;
      low = candidate + 1;
    } else {
      high = candidate - 1;
    }
  }
  return *h > 0;
}

bool np_card_vector_audit_holder(const np_card_vector *card, uint32_t *pixels,
                                 int width, int height, bool handheld,
                                 double key_a, double key_e, const np_card_clip *clip,
                                 np_card_ink_report *report) {
  if (report) *report = (np_card_ink_report){0};
  if (!card || !pixels || width < 16 || height < 4 || width > 16384 || height > 16384)
    return false;
  if (clip && (clip->count < 3 || clip->count > NP_CARD_CLIP_MAX_POINTS)) return false;
  /* An HP-65 card has the same dimensions as an HP-67 card. Use the
     HP-67 holder's stock placement and lay out the HP-65 ink over its keys. */
  bool cross_hp67 = handheld && card->source_hp65;
  bool hp67_holder = handheld && (!card->hp65 || cross_hp67);
  double pitch = cross_hp67 ? KEY_PITCH :
    card->col_pitch ? card->col_pitch / 10000.0 : card->hp65 ? K65_PITCH : KEY_PITCH;
  double first = cross_hp67 ? KEY_A :
    card->col_a ? card->col_a / 10000.0 : card->hp65 ? K65_A : KEY_A;
  if (!(key_a >= 0 && key_e > key_a && key_e <= width && pitch > 0 && first >= 0 && first < 1)) return false;
  double requested = (key_e-key_a) / (4*pitch);
  if (!(requested >= 16 && requested <= 32768)) return false;
  /* A faceplate may draw the card smaller than its keys (kml card_scale, a percentage). */
  const int scale = card->inserted_scale ? card->inserted_scale : 100;
  int w = (int)lround(requested * scale / 100);
  if (w < 16) return false;
  double inset = (key_e - key_a) * (100-scale) / 200;
  int h = 0, x, y, lip, visible_h;
  double label_pitch = 0;
  bool clip_top = false;
  const np_card_clip *ink_clip = clip;
  const np_card_clip stock = {.count=4,.point={{0,0},{width,0},{width,height},{0,height}}};
  np_card_vector translated;
  if (card->source_hp65) {
    translated = *card;
    translated.no_badge = true;
    card = &translated;
  }
  if (clip && clip->stock) {
    /* Render the full card on the authored stock. The face's bezel clips
       it afterward, so the covered edges do not squeeze the artwork. */
    w = width;
    h = (int)lround(w / NP_CARD_VECTOR_ASPECT);
    x = y = lip = 0;
    visible_h = height;
    if (card->source_hp65) label_pitch = (key_e-key_a)/4;
    ink_clip = &stock;
  } else if (card->source_hp65 && !handheld) {
    if (!card65_fit_holder(clip, width, height, key_a + inset, first, &w, &h, &x, &y)) return false;
    visible_h = h;
    lip = 0;
    ink_clip = NULL;
  } else {
    if (!handheld && w>width) w=width;
    h = (int)lround(w / NP_CARD_VECTOR_ASPECT);
    lip = handheld ? (int)lround(h * 0.035) : 0;
    x = (int)lround(key_a + inset - first*w);
    if (!handheld) x = (int)fmax(0, fmin(x, width-w));
    if (card->hp65 && (cross_hp67 || scale != 100)) label_pitch = (key_e-key_a)/4;
    /* The HP-67's lower rail locates the card. In a shallow opening the
       upper edge slips behind the bezel at its original printed size. */
    clip_top = hp67_holder && h > height;
    visible_h = clip_top || h < height ? h : height;
    y = clip_top ? height - h : (height-visible_h+1)/2;
    if (clip_top && !ink_clip) ink_clip = &stock;
  }
  uint32_t *full = malloc((size_t)w * h * sizeof *full);
  if (!full) return false;
  const uint32_t slot = 0; /* unpainted faceplate, including both clipped ends */
  ink_window window = {.clip=ink_clip, .card=card, .report=report, .x=x, .y=y, .height=visible_h,
                       .band_width=width, .band_height=height, .lip=lip,
                       .rotated=card->rotate180, .handheld=handheld, .clip_top=clip_top};
  bool ok = paint_card(card, full, w, h, slot,
                       ink_clip ? &window : NULL, key_a-x, label_pitch);
  if (ok) {
    for (size_t i = 0; i < (size_t)width * height; i++) pixels[i] = slot;
    int start = (int)fmax(-x, 0), end = (int)fmin(width-x, w);
    for (int dest=clip_top ? -y : 0; dest<visible_h; dest++) {
      int row=(int)(((2LL*dest+1)*h)/(2*visible_h));
      if (row<lip) continue;
      if (end <= start) continue;
      uint32_t *out = pixels + (size_t)(y + dest) * width + (x + start);
      if (clip && handheld && visible_h < h) {
        int top = dest * h / visible_h;
        int bottom = ((dest + 1) * h + visible_h - 1) / visible_h;
        for (int col = start; col < end; col++)
          out[col - start] = compressed_pixel(full + col, w, top, bottom, dest, h, visible_h, lip);
      } else {
        memcpy(out, full + (size_t)row * w + start, (size_t)(end - start) * sizeof *full);
      }
    }
  }
  free(full);
  if (ok && clip && clip->stock) {
    /* The tray's retaining edges cover the stock and its print together. */
    size_t count = (size_t)width * height;
    uint8_t *coverage = malloc(count);
    ok = coverage && np_card_clip_mask(clip, width, height, coverage);
    if (ok) {
      for (size_t i = 0; i < count; i++) {
        uint32_t pixel = pixels[i];
        unsigned alpha = ((pixel >> 24) * coverage[i] + 127) / 255;
        pixels[i] = alpha ? (pixel & 0xffffff) | (alpha << 24) : 0;
      }
    }
    free(coverage);
  }
  return ok;
}

bool np_card_vector_inserted_in_holder(const np_card_vector *card, uint32_t *pixels,
                                      int width, int height, bool handheld,
                                      double key_a, double key_e, const np_card_clip *clip) {
  return np_card_vector_audit_holder(card, pixels, width, height, handheld, key_a, key_e, clip, NULL);
}

bool np_card_vector_inserted(const np_card_vector *card, uint32_t *pixels,
                             int width, int height, bool handheld, double key_a, double key_e) {
  return np_card_vector_inserted_in_holder(card, pixels, width, height, handheld, key_a, key_e, NULL);
}

/* Key k's column of the card (its gold and white labels) fitted into a cell,
 * centered, on the card's black: what a card band shows over that key. */
#define COLUMN_TOP 0.46
#define COLUMN_BOTTOM 0.97
/* A template fraction of the height (as the constants above and a card's band-from) as a
 * fraction of the painted card's: below the split it moved up by the lift. */
static double card_fraction(const np_card_vector *card, double f) {
  double r = NP_CARD_VECTOR_ASPECT / TEMPLATE_ASPECT;
  return f > card_split(card) ? f * r - (r - 1) : f * r;
}
bool np_card_vector_paint_key(const np_card_vector *card, int k, uint32_t *pixels, int width, int height) {
  if (!card || k < 0 || k > 4 || !pixels || width < 1 || height < 1) return false;
  uint32_t ground = np_card_vector_ground(card);
  for (size_t i = 0; i < (size_t)width * height; i++) pixels[i] = ground;
  /* The card size at which the column fits the cell. */
  double top = card_fraction(card, card->band_from > 0 && card->band_from < 9000 ?
                                     card->band_from / (double)NP_CARD_VECTOR_UNIT : COLUMN_TOP);
  double rows = card_fraction(card, COLUMN_BOTTOM) - top;
  double pitch = card->col_pitch > 0 ? card->col_pitch / (double)NP_CARD_VECTOR_UNIT : card->hp65 ? K65_PITCH : KEY_PITCH;
  double W = width / pitch, Wh = height * NP_CARD_VECTOR_ASPECT / rows;
  if (Wh < W) W = Wh;
  int cw = (int)lround(W), ch = (int)lround(W / NP_CARD_VECTOR_ASPECT);
  if (cw < 16 || ch < 4 || cw > 20000) return false;
  uint32_t *full = malloc((size_t)cw * ch * sizeof *full);
  if (!full) return false;
  bool ok = np_card_vector_paint(card, full, cw, ch, ground);
  double ka = card->col_a > 0 ? card->col_a / (double)NP_CARD_VECTOR_UNIT : card->hp65 ? K65_A : KEY_A, kp = pitch;
  int x0 = (int)lround((ka + kp * (k - 0.5)) * cw), y0 = (int)lround(top * ch);
  int colw = (int)lround(kp * cw), colh = (int)lround(rows * ch);
  int dx = (width - colw) / 2, dy = (height - colh) / 2;
  for (int y = 0; ok && y < colh; y++) {
    int sy = y0 + y, ty = dy + y;
    if (sy < 0 || sy >= ch || ty < 0 || ty >= height) continue;
    for (int x = 0; x < colw; x++) {
      int sx = x0 + x, tx = dx + x;
      if (sx >= 0 && sx < cw && tx >= 0 && tx < width) pixels[(size_t)ty * width + tx] = full[(size_t)sy * cw + sx];
    }
  }
  free(full);
  return ok;
}

/* The card's own ground color: the color behind its ink and the color a card
 * band paints under the drawn card (a band in any other black
 * shows the key columns as a grid of lines). */
uint32_t np_card_vector_ground(const np_card_vector *card) {
  return card && card->writing_surface ? W65 : NP_CARD_STOCK;
}

/* The title strip of a card band, from the card's own picture: the title and the
 * printed ID as the card prints them. The strip's height center
 * is the card's title block (card height 0.29); key 0's center sits at key0 px and
 * one key pitch is pitch px, so the strip lines up with the five key columns of the
 * same band. Pixels outside the card take the card's ground. */
#define STRIP_CENTRE 0.29
bool np_card_vector_paint_strip(const np_card_vector *card, int width, int height, int key0, int pitch,
                                uint32_t *pixels) {
  if (!card || !pixels || width < 1 || height < 1 || pitch < 8 || !fonts_ready()) return false;
  double ka = card->col_a > 0 ? card->col_a / (double)NP_CARD_VECTOR_UNIT : card->hp65 ? K65_A : KEY_A;
  double kp = card->col_pitch > 0 ? card->col_pitch / (double)NP_CARD_VECTOR_UNIT : card->hp65 ? K65_PITCH : KEY_PITCH;
  /* Card pixels per card width: the same scale the key columns are painted at. */
  int cw = (int)lround(pitch / kp), ch = (int)lround(cw / NP_CARD_VECTOR_ASPECT);
  if (cw < 16 || ch < 4 || cw > 20000) return false;
  uint32_t ground = np_card_vector_ground(card);
  uint32_t *full = malloc((size_t)cw * ch * sizeof *full);
  if (!full) return false;
  bool ok = np_card_vector_paint(card, full, cw, ch, ground);
  double scale = kp * cw / pitch;   /* card pixels per device pixel, horizontally */
  for (int y = 0; ok && y < height; y++) {
    double sy = card_fraction(card, STRIP_CENTRE) * ch + (y + 0.5 - height / 2.0);
    for (int x = 0; x < width; x++) {
      double sx = ka * cw + (x + 0.5 - key0) * scale;
      int ix = (int)floor(sx), iy = (int)floor(sy);
      pixels[(size_t)y * width + x] = ix >= 0 && ix < cw && iy >= 0 && iy < ch ? full[(size_t)iy * cw + ix] : ground;
    }
  }
  free(full);
  return ok;
}
