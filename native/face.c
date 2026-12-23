/* SPDX-License-Identifier: GPL-2.0-or-later */
/* Adaptive face descriptions: parser, resolver and np_app integration.
 * Format and stretch rules: doc/native/adaptive-skins-poc.md.
 *
 * The Saturn emulators (Emu71, Emu48, ...) vendor this file and
 * face_raster.c and compile them with NP_FACE_EMBED defined: the format half
 * alone, as far as the "np_app integration" below, which needs the Nonpareil
 * core. What they add to the format is marked Saturn: "matrix", the
 * annunciators and the pressed artwork ("when key") of a dot matrix face,
 * and "compact".
 * What NP_FACE_EMBED compiles is C89, for Visual C++ 6 (face_compat.h, tools/check_face_c89.py). */
#include "face.h"
/* A host whose paths need converting (UTF-8 on Windows) names a header that
 * declares face_fopen. */
#ifdef NP_FACE_PLATFORM_HEADER
#include NP_FACE_PLATFORM_HEADER
#else
#define face_fopen fopen
#endif
#include "face_raster.h"
#ifndef NP_FACE_EMBED
#include "keymap.h"
#include "paper_render.h"
#include "overlay.h"
#include "app.h"
#include "dm41.h"
#include "segment_coverage.h"
#include "path_raster.h"
#include "panamatik.h"
#endif
#include <ctype.h>
#include <errno.h>
#include "face_compat.h"
#include <float.h>
#include <limits.h>
#include <math.h>
#include <stdio.h>
#include <stdarg.h>
#include <stdlib.h>
#include <string.h>
/* The other orientation's faceplate painted ahead on a thread (np_paint_ahead). */
#if (defined __ANDROID__ || defined __linux__) && !defined __EMSCRIPTEN__
#define NP_FACE_AHEAD 1
#include <pthread.h>
#include <sys/resource.h>
#include <sys/syscall.h>
#include <unistd.h>
#endif

#define FACE_MAX_FILE (4u << 20)
#define FACE_MAX_ITEMS 4096
#define FACE_MAX_COLORS 128
#define FACE_MAX_TOKENS 128   /* per line: a segment of 60 points (the HP-19C roundel) is 122 */
#define FACE_MAX_DESIGN 4096.0
#define FACE_MAX_FONT (4u << 20)
#define FACE_MAX_COMPACT_GROUPS 64
#define FACE_MAX_KEY_CODE 999999   /* KML scripts number buttons into the hundreds */

#ifndef NP_FACE_EMBED
_Static_assert(NP_FACE_MAX_SWITCHES == KML_MAX_SWITCH &&
                   NP_FACE_MAX_POSITIONS == KML_MAX_SWITCH_POSITION,
               "face switches map one to one onto kml_t switches");
_Static_assert(NP_FACE_MAX_ANN >= KML_MAX_ANNUNCIATOR,
               "a face holds every kml_t annunciator");
#endif


typedef struct {
  bool active, destination_x;
  double x, y, compact_x, compact_y;
} stretch_anchor;

typedef struct {
  double x, y;
  bool use_x, use_y;
} point_anchor;

typedef struct {
  point_anchor anchor;
  int start, end;
} path_anchor_span;

typedef struct {
  int kind, source_line;
  double x, y, w, h, radius, width;
  uint32_t fill, fill2, stroke;
  bool gradient;
  bool horizontal;                   /* Saturn: "gradient C1 C2 horizontal", the gradient runs along x */
  double size, yscale;
  np_face_texture texture;
  int align, bold;
  char *text;
  int when, when_position;           /* np_face_draw's */
  bool when_key;                     /* Saturn, np_face_draw's: "when key CODE STATE", only while */
  int key, key_state;                /* key "key" is pressed (1) or is not (0) */
#if NP_FACE_TURNS_AND_CAPS
  double angle;                      /* text: "angle", degrees */
  int cap_count, cap_key[NP_FACE_CAP_KEYS];   /* "cap CODE[,CODE...]": moved while one is pressed */
#endif
  int line;                           /* Saturn: the line of a "when key" item, for the cover check */
  int tag;                           /* np_face_draw's */
  int compact_group;
  stretch_anchor stretch;
  bool uniform;                      /* "uniform AX AY": scaled by s about */
  double ux, uy;                     /* the anchor, which follows the layout */
  bool line_anchored;
  point_anchor line_anchor[2];
  np_face_path_vertex *path;         /* "path": its commands */
  int path_count, path_cap;
  path_anchor_span *path_anchors;
  int path_anchor_count, path_anchor_cap;
} face_item;

typedef struct {
  char name[32];
  double dx, dy;
  bool hide;
  int action_line;
} compact_group;

typedef struct { double start, length; int line; } compact_band;

struct np_face {
  bool exact_stretch, stretch_controls;
  bool artwork;                      /* loaded as artwork only: the background keeps its alpha */
  double w, h, amin, amax;
  double overlay_scale;               /* .nov design pixels to face units */
  uint32_t background;
  char *font[NP_FACE_WEIGHTS];        /* regular, bold, medium */
  unsigned char *font_data[NP_FACE_WEIGHTS];
  size_t font_size[NP_FACE_WEIGHTS];
  char color_name[FACE_MAX_COLORS][32];
  uint32_t color_value[FACE_MAX_COLORS];
  int colors;
  face_item *items;
  size_t item_count, item_cap;
  int cur_tag;                        /* "tag NAME": the tag of the items that follow */
  stretch_anchor current_stretch;
  int source_width, source_height;  /* rounded KML FacePixels canvas for uniform zoom */
  int keys;
  int key_code[NP_FACE_MAX_KEYS];
  stretch_anchor key_stretch[NP_FACE_MAX_KEYS];
  double key_cover[NP_FACE_MAX_KEYS][4];
  struct { double dx, dy; } key_travel[NP_FACE_MAX_KEYS];
  double kx[NP_FACE_MAX_KEYS], ky[NP_FACE_MAX_KEYS], kw[NP_FACE_MAX_KEYS],
      kh[NP_FACE_MAX_KEYS];
  bool key_down[NP_FACE_MAX_KEYS];   /* Saturn: "when key CODE 1" items draw the key pressed */
  bool has_display;
  bool has_paper, paper_after_print;
  double px, py, pw, ph;                /* "paper X Y W H" */
  struct {
    bool open, present;
    size_t first, end;
    double ax, ay, x, y, w, h, travel, ink;
  } head;
  bool has_paper_button;
  int paper_button_key;                /* key index + 1 for optional pressed artwork */
  double pbx, pby, pbw, pbh;
  double dx, dy, dw, dh;
  double magnify_left, magnify_right, magnify_top, magnify_bottom;
  stretch_anchor magnify_stretch;    /* a display in a stretch-anchor group: its magnification
                                      * bounds keep their shape about the anchor */
  uint32_t lcd_bg, lcd_fg;
  int digits;
  double gx, gy, cw, ch;
  int cols, rows;                    /* Saturn: "matrix COLS ROWS", the dot matrix of the display; 0 with digits */
  bool has_compact;                  /* Saturn: "compact X Y W H", the display and the keyboard without the bezel */
  double cx, cy, cw2, ch2;           /* its rectangle */
  bool compact;                      /* np_face_set_compact(): resolve that rectangle from now on */
  compact_group groups[FACE_MAX_COMPACT_GROUPS + 1]; /* group zero is unmodified */
  int group_count, current_group;
  int key_group[NP_FACE_MAX_KEYS], display_group, ann_group[NP_FACE_MAX_ANN];
  compact_band collapse[2];          /* one band per axis */
  np_face_polygon seg[NP_FACE_MAX_SEGMENTS];
  bool has_seg[NP_FACE_MAX_SEGMENTS];
  int anns;
  int ann_index[NP_FACE_MAX_ANN];
  double ax[NP_FACE_MAX_ANN], ay[NP_FACE_MAX_ANN], aw[NP_FACE_MAX_ANN],
      ah[NP_FACE_MAX_ANN], asz[NP_FACE_MAX_ANN], ayscale[NP_FACE_MAX_ANN];
  char *atext[NP_FACE_MAX_ANN];
  bool abold[NP_FACE_MAX_ANN];       /* Saturn: "annunciator N ... bold": its text is in the bold font */
  int aweight[NP_FACE_MAX_ANN];      /* its weight: regular unless named (bold, medium or book) */
  int sign_segment;                  /* "sign LETTER": 1 + the letter's bit; 0 none */
  int switches;                      /* "switch N X Y W H POSITIONS DEFAULT" */
  int sw_number[NP_FACE_MAX_SWITCHES], sw_positions[NP_FACE_MAX_SWITCHES],
      sw_default[NP_FACE_MAX_SWITCHES];
  double swx[NP_FACE_MAX_SWITCHES], swy[NP_FACE_MAX_SWITCHES], sww[NP_FACE_MAX_SWITCHES],
      swh[NP_FACE_MAX_SWITCHES];
  double sax[NP_FACE_MAX_SWITCHES], say[NP_FACE_MAX_SWITCHES], saw[NP_FACE_MAX_SWITCHES],
      sah[NP_FACE_MAX_SWITCHES];          /* the area repainted per position */
  stretch_anchor switch_stretch[NP_FACE_MAX_SWITCHES];
  /* "switchlabel N P X Y W H": the printed name of switch
   * N's position P, a tap target selecting P. Parsed in file order into this
   * flat list (the switch may follow its labels), and distributed to the
   * switches once the whole face is read. */
  int labels;
  int lbl_n[NP_FACE_MAX_SWITCHES * NP_FACE_MAX_POSITIONS],
      lbl_p[NP_FACE_MAX_SWITCHES * NP_FACE_MAX_POSITIONS];
  double lbl_x[NP_FACE_MAX_SWITCHES * NP_FACE_MAX_POSITIONS],
      lbl_y[NP_FACE_MAX_SWITCHES * NP_FACE_MAX_POSITIONS],
      lbl_w[NP_FACE_MAX_SWITCHES * NP_FACE_MAX_POSITIONS],
      lbl_h[NP_FACE_MAX_SWITCHES * NP_FACE_MAX_POSITIONS];
  stretch_anchor label_stretch[NP_FACE_MAX_SWITCHES * NP_FACE_MAX_POSITIONS];
  bool swl[NP_FACE_MAX_SWITCHES][NP_FACE_MAX_POSITIONS];
  double swlx[NP_FACE_MAX_SWITCHES][NP_FACE_MAX_POSITIONS],
      swly[NP_FACE_MAX_SWITCHES][NP_FACE_MAX_POSITIONS],
      swlw[NP_FACE_MAX_SWITCHES][NP_FACE_MAX_POSITIONS],
      swlh[NP_FACE_MAX_SWITCHES][NP_FACE_MAX_POSITIONS];
  stretch_anchor switch_label_stretch[NP_FACE_MAX_SWITCHES][NP_FACE_MAX_POSITIONS];
};

/* ---- parsing ---------------------------------------------------------- */

/* "regular", "bold" or "medium" as NP_FACE_REGULAR.., or -1. */
static int weight(const char *name) {
  return !strcmp(name, "regular") ? NP_FACE_REGULAR : !strcmp(name, "bold") ? NP_FACE_BOLD
         : !strcmp(name, "medium") ? NP_FACE_MEDIUM : !strcmp(name, "book") ? NP_FACE_BOOK : -1;
}

typedef struct {
  const char *path;
  int line;
  char *error;
  size_t error_size;
} parse_ctx;

#ifdef NP_LITE_CORE
/* A Nonpareil-Lite page opens only the faces packed in it: where a face is wrong is enough there, and
 * the messages, 10 KB of text, stay out of its engines. */
static bool fail_here(const parse_ctx *c) {
  if (c->error && c->error_size)
    snprintf(c->error, c->error_size, "%s:%d: Cannot read this face.", c->path, c->line);
  return false;
}
#define fail(c, ...) fail_here(c)
#else
static bool NP_FACE_CDECL fail(parse_ctx *c, const char *format, ...) {
  if (c->error && c->error_size) {
    char message[512];
    va_list ap;
    va_start(ap, format);
    vsnprintf(message, sizeof message, format, ap);
    va_end(ap);
    snprintf(c->error, c->error_size, "%s:%d: %s", c->path, c->line, message);
  }
  return false;
}
#endif

/* Split a line into tokens in place. Quoted strings keep their content
 * (no escapes; a quote cannot appear inside a string). Returns -1 on an
 * unterminated string or too many tokens. */
static int tokenize(char *line, char **tok, bool *quoted) {
  int n = 0;
  char *p = line;
  for (;;) {
    while (*p == ' ' || *p == '\t' || *p == '\r')
      p++;
    /* '#' followed by a blank or the line end starts a comment; '#RRGGBB'
     * is a colour token. */
    if (!*p || (*p == '#' && (!p[1] || p[1] == ' ' || p[1] == '\t' || p[1] == '\r')))
      return n;
    if (n == FACE_MAX_TOKENS)
      return -1;
    if (*p == '"') {
      char *end = strchr(p + 1, '"');
      if (!end)
        return -1;
      *end = 0;
      quoted[n] = true;
      tok[n++] = p + 1;
      p = end + 1;
      continue;
    }
    quoted[n] = false;
    tok[n++] = p;
    while (*p && *p != ' ' && *p != '\t' && *p != '\r')
      p++;
    if (*p)
      *p++ = 0;
  }
}

static bool number(const char *s, double lo, double hi, double *out) {
  char *end;
  double v;
  if (!s || !*s)
    return false;
  v = strtod(s, &end);
  if (*end || !isfinite(v) || v < lo || v > hi)
    return false;
  *out = v;
  return true;
}

static bool hex_color(const char *s, uint32_t *out) {
  size_t n = strlen(s);
  uint32_t v;
  size_t i;
  if (s[0] != '#' || (n != 7 && n != 9))
    return false;
  v = 0;
  for (i = 1; i < n; i++) {
    int c = tolower((unsigned char)s[i]), d;
    if (c >= '0' && c <= '9') d = c - '0';
    else if (c >= 'a' && c <= 'f') d = c - 'a' + 10;
    else return false;
    v = v << 4 | (uint32_t)d;
  }
  *out = n == 7 ? 0xff000000u | v : (v >> 8) | (v & 0xffu) << 24; /* #RRGGBBAA */
  return true;
}

static bool color(np_face *f, const char *s, uint32_t *out) {
  int i;
  if (hex_color(s, out))
    return true;
  for (i = 0; i < f->colors; i++)
    if (!strcmp(f->color_name[i], s)) {
      *out = f->color_value[i];
      return true;
    }
  return false;
}

static char *dup_text(const char *s) {
  size_t n = strlen(s) + 1;
  char *d = malloc(n);
  if (d)
    memcpy(d, s, n);
  return d;
}

static char *sibling(const char *path, const char *name) {
  const char *slash, *back;
  size_t dir;
  char *out;
  if (!*name || strstr(name, "..") || strchr(name, '/') || strchr(name, '\\') ||
      strchr(name, ':'))
    return NULL; /* fonts must sit beside the face file */
  slash = strrchr(path, '/'), back = strrchr(path, '\\');
  if (back && (!slash || back > slash))
    slash = back;
  dir = slash ? (size_t) (slash - path + 1) : 0;
  out = malloc(dir + strlen(name) + 1);
  if (!out)
    return NULL;
  memcpy(out, path, dir);
  strcpy(out + dir, name);
  return out;
}

static face_item *add_item(np_face *f) {
  face_item *it;
  if (f->item_count == FACE_MAX_ITEMS)
    return NULL;
  if (f->item_count == f->item_cap) {
    size_t cap = f->item_cap ? f->item_cap * 2 : 256;
    face_item *items = realloc(f->items, cap * sizeof *items);
    if (!items)
      return NULL;
    f->items = items;
    f->item_cap = cap;
  }
  it = &f->items[f->item_count++];
  memset(it, 0, sizeof *it);
  it->tag = f->cur_tag;
  if ((it->tag == NP_FACE_TAG_KEY_LEGEND || it->tag == NP_FACE_TAG_KEY_FRONT) && f->keys)   /* the key it is printed on (no "when key": key_state unused) */
    it->key = f->key_code[f->keys - 1];
  it->compact_group = f->current_group;
  it->stretch = f->current_stretch;
  return it;
}

/* Decimal integers only, with a uint32_t range even on 32-bit hosts. */
static bool texture_uint(const char *s, uint32_t max, uint32_t *out) {
  uint64_t value = 0;
  if (!*s)
    return false;
  for (; *s; s++) {
    if (*s < '0' || *s > '9')
      return false;
    value = value * 10 + (*s - '0');
    if (value > max)
      return false;
  }
  *out = (uint32_t)value;
  return true;
}

/* Bhaskara's sine approximation on [0, 180], rounded to fixed point. */
static int texture_sin(int degrees) {
  int product = degrees * (180 - degrees);
  int denominator = 40500 - product;
  return (16384 * product + denominator / 2) / denominator;
}

/* Light samples in row-major order, one hexadecimal byte per grid point. */
static bool light_grid(parse_ctx *c, np_face_texture *texture, char **t, int n, int *j) {
  uint32_t columns, rows;
  const char *hex;
  size_t size;
  size_t k;
  if (*j + 3 >= n || !texture_uint(t[*j + 1], 256, &columns) || columns < 2 ||
      !texture_uint(t[*j + 2], 256, &rows) || rows < 2)
    return fail(c, "light-grid dimensions must be 2..256");
  hex = t[*j + 3];
  size = columns * rows;
  if (strlen(hex) != 2 * size)
    return fail(c, "light-grid needs one hexadecimal byte per sample");
  texture->light = malloc(size);
  if (!texture->light) return fail(c, "out of memory");
  for (k = 0; k < size; k++) {
    char pair[3];
    pair[0] = hex[2 * k];
    pair[1] = hex[2 * k + 1];
    pair[2] = 0;
    if (!isxdigit((unsigned char)pair[0]) || !isxdigit((unsigned char)pair[1]))
      return fail(c, "invalid light-grid sample");
    texture->light[k] = (unsigned char)strtoul(pair, NULL, 16);
  }
  texture->columns = columns;
  texture->rows = rows;
  *j += 4;
  return true;
}

static bool texture_clause(parse_ctx *c, np_face_texture *texture,
                           char **t, int n, int *i) {
  int j;
  uint32_t strength, scale;
  bool metal;
  bool explicit_phase;
  if (texture->kind || *i + 1 >= n)
    return fail(c, "expected one texture modifier");
  j = *i + 1;
  if (!strcmp(t[j], "sheen"))
    texture->kind = NP_FACE_TEXTURE_SHEEN;
  else if (!strcmp(t[j], "brushed"))
    texture->kind = NP_FACE_TEXTURE_BRUSHED;
  else if (!strcmp(t[j], "grain"))
    texture->kind = NP_FACE_TEXTURE_GRAIN;
  else
    return fail(c, "unknown texture kind");
  j++;
  if (texture->kind == NP_FACE_TEXTURE_BRUSHED) {
    uint32_t angle;
    if (j >= n || !texture_uint(t[j++], 179, &angle))
      return fail(c, "brushed texture angle must be an integer from 0 to 179");
    texture->nx = -texture_sin((int)angle);
    texture->ny = angle <= 90 ? texture_sin(90 - (int)angle)
                             : -texture_sin((int)angle - 90);
  }
  
  if (j + 2 >= n || !texture_uint(t[j], 32, &strength) ||
      !texture_uint(t[j + 1], 32, &scale) ||
      scale < (texture->kind == NP_FACE_TEXTURE_GRAIN ? 4u : 1u) ||
      !texture_uint(t[j + 2], UINT32_MAX, &texture->seed))
    return fail(c, "bad texture strength, scale or seed");
  texture->strength = (int)strength;
  texture->scale = (int)scale;
  j += 3;
  if (texture->kind == NP_FACE_TEXTURE_GRAIN && j < n && t[j][0] >= '0' && t[j][0] <= '9') {
    uint32_t density;
    if (!texture_uint(t[j++], 12, &density))
      return fail(c, "bad grain texture density");
    texture->density = (int)density;
  } else if (texture->kind == NP_FACE_TEXTURE_GRAIN && j < n && !strcmp(t[j], "adaptive")) {
    texture->adaptive_height = -1;
    texture->density = 6;
    j++;
  }
  if (texture->kind == NP_FACE_TEXTURE_SHEEN && j < n && !strcmp(t[j], "signed")) {
    uint32_t density;
    if (++j >= n || !texture_uint(t[j++], 256, &density))
      return fail(c, "signed sheen density must be 0..256");
    texture->signed_sheen = true;
    texture->speckles = density;
    if (j < n && !strcmp(t[j], "fade-height")) {
      uint32_t height;
      if (++j >= n || !texture_uint(t[j++], NP_FACE_MAX_SIZE, &height) || !height)
        return fail(c, "invalid signed sheen fade-height");
      texture->fade_height = (int)height;
    }
    if (j < n && !strcmp(t[j], "light-grid") && !light_grid(c, texture, t, n, &j))
      return false;
  }
  metal = texture->kind == NP_FACE_TEXTURE_BRUSHED || texture->kind == NP_FACE_TEXTURE_SHEEN;
  explicit_phase = metal && j < n && !strcmp(t[j], "phase");
  if (explicit_phase) {
    if (++j >= n || (strcmp(t[j], "item") && strcmp(t[j], "shared")))
      return fail(c, "texture phase must be item or shared");
    texture->item_phase = !strcmp(t[j++], "item");
  }
  *i = j;
  return true;
}

/* Optional "name value..." clauses after a rect/ellipse. "uniform AX AY"
 * keeps the shape's proportions when the face is stretched: it scales by the
 * smaller axis scale about the anchor (AX, AY), which maps like any point, as
 * text does about its own anchor. The HP logo's frame, halves and disc take
 * it, so they stay true to the round roundel. */
static bool paint_clauses(parse_ctx *c, np_face *f, face_item *it, char **t,
                          int n, int i, bool allow_radius) {
  bool has_fill = false;
  while (i < n) {
    if (allow_radius && !strcmp(t[i], "radius") && i + 1 < n) {
      if (!number(t[i + 1], 0, FACE_MAX_DESIGN, &it->radius))
        return fail(c, "Enter a nonnegative corner radius within the face format’s limits.");
      i += 2;
    } else if (!strcmp(t[i], "fill") && i + 1 < n) {
      if (!color(f, t[i + 1], &it->fill))
        return fail(c, "The fill color must be a defined palette name or a hex color.");
      has_fill = true;
      it->gradient = false;
      i += 2;
    } else if (!strcmp(t[i], "gradient") && i + 2 < n) {
      if (!color(f, t[i + 1], &it->fill) || !color(f, t[i + 2], &it->fill2))
        return fail(c, "Each gradient stop needs a defined palette name or a hex color.");
      has_fill = true;
      it->gradient = true;
      i += 3;
      /* Saturn: the direction, for a shading that runs sideways; top to bottom without it */
      if (i < n && (!strcmp(t[i], "horizontal") || !strcmp(t[i], "vertical"))) {
        it->horizontal = t[i][0] == 'h';
        i++;
      }
    } else if (!strcmp(t[i], "texture")) {
      if (!texture_clause(c, &it->texture, t, n, &i))
        return false;
    } else if (!strcmp(t[i], "uniform") && i + 2 < n && !it->uniform) {
      if (!number(t[i + 1], -FACE_MAX_DESIGN, FACE_MAX_DESIGN, &it->ux) ||
          !number(t[i + 2], -FACE_MAX_DESIGN, FACE_MAX_DESIGN, &it->uy))
        return fail(c, "Enter two valid coordinates for the uniform-scaling anchor.");
      it->uniform = true;
      i += 3;
    } else if (!strcmp(t[i], "stroke") && i + 2 < n) {
      if (!color(f, t[i + 1], &it->stroke) ||
          !number(t[i + 2], 0, FACE_MAX_DESIGN, &it->width))
        return fail(c, "The stroke needs a defined color and a valid width.");
      i += 3;
    } else
      return fail(c, "This shape has an unsupported paint or geometry option.");
  }
  if (it->texture.kind && !has_fill)
    return fail(c, "Texture needs a fill or gradient.");
  if (!it->fill && !it->gradient && !it->stroke && !it->texture.kind)
    return fail(c, "Give the shape a fill, gradient, or stroke.");
  return true;
}

static bool box4(char **t, double *x, double *y, double *w, double *h) {
  return number(t[0], -FACE_MAX_DESIGN, FACE_MAX_DESIGN, x) &&
         number(t[1], -FACE_MAX_DESIGN, FACE_MAX_DESIGN, y) &&
         number(t[2], 0, FACE_MAX_DESIGN, w) && number(t[3], 0, FACE_MAX_DESIGN, h);
}

static bool parse_point_anchor(char **t, const bool *quoted, point_anchor *anchor) {
  anchor->use_x = strcmp(t[0], "-") != 0;
  anchor->use_y = strcmp(t[1], "-") != 0;
  return !quoted[0] && !quoted[1] &&
         (!anchor->use_x || number(t[0], -FACE_MAX_DESIGN, FACE_MAX_DESIGN, &anchor->x)) &&
         (!anchor->use_y || number(t[1], -FACE_MAX_DESIGN, FACE_MAX_DESIGN, &anchor->y));
}

/* The switch declared as number n, or -1. */
static int switch_index(const np_face *f, int n) {
  int i;
  for (i = 0; i < f->switches; i++)
    if (f->sw_number[i] == n)
      return i;
  return -1;
}

/* Saturn: the key declared with code code, or -1. */
static int key_index(const np_face *f, int code) {
  int i;
  for (i = 0; i < f->keys; i++)
    if (f->key_code[i] == code)
      return i;
  return -1;
}

/* "M X Y", "L X Y", "Q CX CY X Y" and "C C1X C1Y C2X C2Y X Y" commands from
 * t[i..n) onto path it (traced lettering, filled; the cubic
 * is for SVG paths). The first must be M. */
#define FACE_MAX_PATH 65536
static bool path_commands(parse_ctx *c, face_item *it, char **t, int i, int n) {
  while (i < n) {
    int type = !strcmp(t[i], "M") ? NP_FACE_PATH_MOVE : !strcmp(t[i], "L") ? NP_FACE_PATH_LINE
             : !strcmp(t[i], "Q") ? NP_FACE_PATH_QUAD : !strcmp(t[i], "C") ? NP_FACE_PATH_CUBIC : 0;
    int need = type == NP_FACE_PATH_CUBIC ? 6 : type == NP_FACE_PATH_QUAD ? 4 : 2;
    np_face_path_vertex *v;
    double a[6];
    int k;
    if (!type || i + need >= n)
      return fail(c, "Use Move to, Line to, Quadratic curve, or Cubic curve with its required points.");
    if (!it->path_count && type != NP_FACE_PATH_MOVE)
      return fail(c, "A path must begin with a Move to segment.");
    if (it->path_count == it->path_cap) {
      int cap = it->path_cap ? it->path_cap * 2 : 64;
      np_face_path_vertex *p;
      if (cap > FACE_MAX_PATH || !(p = realloc(it->path, (size_t)cap * sizeof *p)))
        return fail(c, "This path exceeds the maximum number of points.");
      it->path = p;
      it->path_cap = cap;
    }
    v = &it->path[it->path_count];
    
    for (k = 0; k < need; k++)
      if (!number(t[i + 1 + k], -FACE_MAX_DESIGN, FACE_MAX_DESIGN, &a[k]))
        return fail(c, "Enter a path coordinate within the face format’s limits.");
    v->type = type;
    v->cx = v->cy = v->cx1 = v->cy1 = 0;
    if (type == NP_FACE_PATH_CUBIC) {
      v->cx = a[0]; v->cy = a[1]; v->cx1 = a[2]; v->cy1 = a[3]; v->x = a[4]; v->y = a[5];
    } else if (type == NP_FACE_PATH_QUAD) {
      v->cx = a[0]; v->cy = a[1]; v->x = a[2]; v->y = a[3];
    } else {
      v->x = a[0]; v->y = a[1];
    }
    it->path_count++;
    i += 1 + need;
  }
  return true;
}

/* An anchor applies to the commands on one source line. */
static bool anchored_path_commands(parse_ctx *c, face_item *it, char **t, bool *q, int i, int n) {
  path_anchor_span span;
  point_anchor anchor = {0};
  int start;
  if (i == n || strcmp(t[i], "anchor"))
    return path_commands(c, it, t, i, n);
  
  if (i + 3 >= n || q[i] || it->uniform || it->stretch.active || it->when_key || it->when ||
      !parse_point_anchor(t + i + 1, q + i + 1, &anchor) || (!anchor.use_x && !anchor.use_y))
    return fail(c, "expected anchor AX AY COMMANDS on a per-axis path");
  start = it->path_count;
  if (!path_commands(c, it, t, i + 3, n))
    return false;
  if (it->path_anchor_count == it->path_anchor_cap) {
    int cap = it->path_anchor_cap ? it->path_anchor_cap * 2 : 8;
    path_anchor_span *spans = realloc(it->path_anchors, (size_t)cap * sizeof *spans);
    if (!spans)
      return fail(c, "too many path anchors");
    it->path_anchors = spans;
    it->path_anchor_cap = cap;
  }
  memset(&span, 0, sizeof span);
  span.anchor = anchor;
  span.start = start;
  span.end = it->path_count;
  it->path_anchors[it->path_anchor_count++] = span;
  return true;
}

static int group_index(const np_face *f, const char *name) {
  int i;
  for (i = 1; i <= f->group_count; i++)
    if (!strcmp(f->groups[i].name, name))
      return i;
  return 0;
}

static bool compact_directive(parse_ctx *c, np_face *f, char **t, bool *q, int n) {
  compact_band band;
  bool hide;
  int i_3;
  for (i_3 = 1; i_3 < n; i_3++)
    if (q[i_3])
      return fail(c, "Enter Compact options without quotation marks.");
  if (!strcmp(t[0], "compact-group") && n == 2) {
    int i;
    const unsigned char *p;
    if (!strcmp(t[1], "none")) {
      f->current_group = 0;
      return true;
    }
    if (!*t[1] || strlen(t[1]) >= sizeof f->groups[0].name)
      return fail(c, "Use a shorter Compact group name with letters, digits, hyphens, or underscores.");
    for (p = (const unsigned char *) t[1]; *p; p++)
      if (!isalnum(*p) && *p != '-' && *p != '_')
        return fail(c, "Use a shorter Compact group name with letters, digits, hyphens, or underscores.");
    i = group_index(f, t[1]);
    if (!i) {
      if (f->group_count == FACE_MAX_COMPACT_GROUPS)
        return fail(c, "This face exceeds the maximum number of Compact groups.");
      i = ++f->group_count;
      strcpy(f->groups[i].name, t[1]);
    }
    f->current_group = i;
    return true;
  }
  if (!strcmp(t[0], "compact-collapse") && n == 4) {
    int axis = !strcmp(t[1], "x") ? 0 : !strcmp(t[1], "y") ? 1 : -1;
    double start, length;
    if (axis < 0 || f->collapse[axis].line ||
        !number(t[2], 0, FACE_MAX_DESIGN, &start) ||
        !number(t[3], 0.01, FACE_MAX_DESIGN, &length))
      return fail(c, "Give each Compact axis at most one removed band, with a valid start and length.");
    memset(&band, 0, sizeof band);
    band.start = start;
    band.length = length;
    band.line = c->line;
    f->collapse[axis] = band;
    return true;
  }
  hide = !strcmp(t[0], "compact-hide");
  if ((hide && n == 2) || (!strcmp(t[0], "compact-move") && n == 4)) {
    int i = group_index(f, t[1]);
    compact_group *g;
    if (!i)
      return fail(c, "Declare a Compact group named '%s' before applying this instruction.", t[1]);
    g = &f->groups[i];
    if (g->action_line)
      return fail(c, "The Compact group '%s' already has a hide or move instruction.", t[1]);
    if (!hide && (!number(t[2], -FACE_MAX_DESIGN, FACE_MAX_DESIGN, &g->dx) ||
                  !number(t[3], -FACE_MAX_DESIGN, FACE_MAX_DESIGN, &g->dy)))
      return fail(c, "Choose a Compact group and give it a valid horizontal and vertical offset.");
    g->hide = hide;
    g->action_line = c->line;
    return true;
  }
  return fail(c, "Check the Compact instruction and its required fields.");
}

/* Decimal coordinates are stored as doubles. Two sums at the same design
 * edge may differ by roundoff, including when x87 spills just one sum. */
static bool edge_exceeds(double edge, double limit) {
  return edge - limit > 4 * DBL_EPSILON * fmax(1.0, fmax(edge, limit));
}

static bool statement(parse_ctx *c, np_face *f, char **t, bool *q, int n,
                      bool *have_version, bool *have_size) {
  const char *k = t[0];
  if (q[0])
    return fail(c, "Start the line with an unquoted statement type.");
  if (f->current_group && (!strcmp(k, "switch") || !strcmp(k, "switchlabel") ||
      !strcmp(k, "paper") || !strcmp(k, "paperbutton") ||
      (!strcmp(k, "when") && n >= 2 && strcmp(t[1], "key"))))
    return fail(c, "End the Compact group before defining this object.");
  if (*have_size && !strcmp(k, "switch") && (n == 8 || n == 13)) {
    double num, positions, def;
    int i = f->switches;
    if (i == NP_FACE_MAX_SWITCHES || !number(t[1], 0, NP_FACE_MAX_SWITCHES - 1, &num) ||
        num != floor(num) || !box4(t + 2, &f->swx[i], &f->swy[i], &f->sww[i], &f->swh[i]) ||
        f->sww[i] < 2 || f->swh[i] < 2 || !number(t[6], 2, NP_FACE_MAX_POSITIONS, &positions) ||
        positions != floor(positions) || !number(t[7], 0, positions - 1, &def) || def != floor(def) ||
        (n == 13 && (strcmp(t[8], "area") || !box4(t + 9, &f->sax[i], &f->say[i], &f->saw[i], &f->sah[i]))))
      return fail(c, "Enter a switch ID, hit area, position count and default position. The redraw area is optional.");
    if (n == 8) {                       /* the area is the box */
      f->sax[i] = f->swx[i]; f->say[i] = f->swy[i]; f->saw[i] = f->sww[i]; f->sah[i] = f->swh[i];
    }
    if (switch_index(f, (int)num) >= 0)
      return fail(c, "A switch already uses this ID. Choose a different ID.");
    if (f->swx[i] < 0 || f->swy[i] < 0 || edge_exceeds(f->swx[i] + f->sww[i], f->w) ||
        edge_exceeds(f->swy[i] + f->swh[i], f->h) || f->sax[i] < 0 || f->say[i] < 0 ||
        edge_exceeds(f->sax[i] + f->saw[i], f->w) || edge_exceeds(f->say[i] + f->sah[i], f->h))
      return fail(c, "Keep the switch and its redraw area inside the face.");
    if (f->sax[i] > f->swx[i] || f->say[i] > f->swy[i] || edge_exceeds(f->swx[i] + f->sww[i], f->sax[i] + f->saw[i]) ||
        edge_exceeds(f->swy[i] + f->swh[i], f->say[i] + f->sah[i]))
      return fail(c, "The switch’s redraw area must contain its hit area. Enlarge the redraw area in Layout mode.");
    f->sw_number[i] = (int)num;
    f->sw_positions[i] = (int)positions;
    f->sw_default[i] = (int)def;
    if (f->stretch_controls)
      f->switch_stretch[i] = f->current_stretch;
    f->switches++;
    return true;
  }
  if (*have_size && !strcmp(k, "switchlabel") && n == 7) {
    double num, pos;
    int at = f->labels;
    if (at == NP_FACE_MAX_SWITCHES * NP_FACE_MAX_POSITIONS)
      return fail(c, "This face exceeds the maximum number of switch labels.");
    if (!number(t[1], 0, NP_FACE_MAX_SWITCHES - 1, &num) || num != floor(num) ||
        !number(t[2], 0, NP_FACE_MAX_POSITIONS - 1, &pos) || pos != floor(pos))
      return fail(c, "A switch label needs a switch ID, a position and a valid label area.");
    if (!box4(t + 3, &f->lbl_x[at], &f->lbl_y[at], &f->lbl_w[at], &f->lbl_h[at]) ||
        f->lbl_w[at] < 1 || f->lbl_h[at] < 1)
      return fail(c, "A switch label needs a switch ID, a position and a valid label area.");
    if (f->lbl_x[at] < 0 || f->lbl_y[at] < 0 ||
        f->lbl_x[at] + f->lbl_w[at] > f->w || f->lbl_y[at] + f->lbl_h[at] > f->h)
      return fail(c, "Keep the switch label inside the face.");
    f->lbl_n[at] = (int)num;
    f->lbl_p[at] = (int)pos;
    if (f->stretch_controls)
      f->label_stretch[at] = f->current_stretch;
    f->labels++;
    return true;
  }
  if (*have_size && !strcmp(k, "when") && n >= 6 && !strcmp(t[1], "key")) {
    /* Saturn: "when key CODE STATE item": the item is drawn only while key CODE
     * is pressed (STATE 1) or is not (0). The key must be declared first, with
     * a cover that holds the item: that is checked at the end of np_face_load,
     * when the fonts are there to measure text. */
    double code, pos;
    int i = number(t[2], -FACE_MAX_KEY_CODE, FACE_MAX_KEY_CODE, &code) && code == floor(code)
                ? key_index(f, (int)code) : -1;
    size_t before;
    face_item *it;
    if (i < 0)
      return fail(c, "This artwork refers to a key. Declare the key before its artwork.");
    if (!number(t[3], 0, 1, &pos) || pos != floor(pos))
      return fail(c, "Use state 0 for an unpressed key or 1 for a pressed key.");
    if (q[4] || (strcmp(t[4], "rect") && strcmp(t[4], "ellipse") && strcmp(t[4], "line") &&
                 strcmp(t[4], "text") && strcmp(t[4], "path")))
      return fail(c, "Key artwork must be a rectangle, ellipse, line, text, or path.");
    if (!f->key_cover[i][2])
      return fail(c, "Give the key a redraw area to hold its state-specific artwork.");
    before = f->item_count;
    if (!statement(c, f, t + 4, q + 4, n - 4, have_version, have_size))
      return false;
    if (f->item_count != before + 1)
      return fail(c, "Give the key state one drawing statement on this line.");
    it = &f->items[before];
    if (it->line_anchored || it->path_anchor_count)
      return fail(c, "point anchors require unconditional artwork");
    if (it->compact_group && it->compact_group != f->key_group[i])
      return fail(c, "Put the key and its artwork in the same Compact group so they move together.");
    it->compact_group = f->key_group[i];
    if (f->key_stretch[i].active)
      it->stretch = f->key_stretch[i];
    it->when_key = true;
    it->key = (int)code;
    it->key_state = (int)pos;
    if (pos == 1)
      f->key_down[i] = true;
    it->line = c->line;
    return true;
  }
#if NP_FACE_TURNS_AND_CAPS
  if (*have_size && !strcmp(k, "cap") && n >= 4) {
    /* "cap CODE[,CODE...] item": the item is part of the caps of these keys, drawn like any item;
     * while one of them is pressed it is drawn moved by that key's travel. The keys come first,
     * each with a cover that holds the item where it rests and where it moves to (checked with the
     * "when key" items at the end of np_face_load). */
    int codes[NP_FACE_CAP_KEYS], keys[NP_FACE_CAP_KEYS];
    int count = 0, j;
    const char *s = t[1];
    size_t before;
    face_item *it;
    for (;;) {
      char one[16];
      size_t len = strcspn(s, ",");
      double code;
      int i;
      if (q[1] || count == NP_FACE_CAP_KEYS || !len || len >= sizeof one)
        return fail(c, "Name one to four keys after cap, separated by commas.");
      memcpy(one, s, len);
      one[len] = 0;
      if (!number(one, -FACE_MAX_KEY_CODE, FACE_MAX_KEY_CODE, &code) || code != floor(code))
        return fail(c, "Name one to four keys after cap, separated by commas.");
      i = key_index(f, (int)code);
      if (i < 0)
        return fail(c, "This artwork refers to a key. Declare the key before its artwork.");
      if (!f->key_cover[i][2])
        return fail(c, "Give the key a redraw area to hold its state-specific artwork.");
      for (j = 0; j < count; j++)
        if (codes[j] == (int)code)
          return fail(c, "Name each of a cap's keys once.");
      codes[count] = (int)code;
      keys[count++] = i;
      s += len;
      if (!*s)
        break;
      s++;
    }
    if (q[2] || (strcmp(t[2], "rect") && strcmp(t[2], "ellipse") && strcmp(t[2], "line") &&
                 strcmp(t[2], "text") && strcmp(t[2], "path")))
      return fail(c, "Key artwork must be a rectangle, ellipse, line, text, or path.");
    before = f->item_count;
    if (!statement(c, f, t + 2, q + 2, n - 2, have_version, have_size))
      return false;
    if (f->item_count != before + 1)
      return fail(c, "Give the cap one drawing statement on this line.");
    it = &f->items[before];
    if (it->line_anchored || it->path_anchor_count)
      return fail(c, "point anchors require an unconditional item");
    it->cap_count = count;
    for (j = 0; j < count; j++) {
      it->cap_key[j] = codes[j];
      f->key_down[keys[j]] = true;
    }
    it->line = c->line;
    return true;
  }
#endif
  if (*have_size && !strcmp(k, "when") && n >= 4) {
    double num, pos;
    int i = number(t[1], 0, NP_FACE_MAX_SWITCHES - 1, &num) && num == floor(num)
                ? switch_index(f, (int)num) : -1;
    size_t before;
    face_item *it;
    double x0, x1;
    double y0, y1;
    double pad;
    if (i < 0)
      return fail(c, "This artwork refers to a switch. Declare the switch before its artwork.");
    if (!number(t[2], 0, f->sw_positions[i] - 1, &pos) || pos != floor(pos))
      return fail(c, "The switch does not have this position. Use one of the switch’s declared positions.");
    if (q[3] || (strcmp(t[3], "rect") && strcmp(t[3], "ellipse") && strcmp(t[3], "line")))
      return fail(c, "This switch can show a rectangle, ellipse, or line. Use one of those drawing types.");
    before = f->item_count;
    if (!statement(c, f, t + 3, q + 3, n - 3, have_version, have_size))
      return false;
    if (f->item_count != before + 1)
      return fail(c, "Give the switch position one drawing statement on this line.");
    it = &f->items[before];
    if (it->line_anchored)
      return fail(c, "line anchors require an unconditional line");
    /* Only the switch's area is repainted when it moves: the item must lie in it. */
    x0 = it->w < 0 ? it->x + it->w : it->x, x1 = it->w < 0 ? it->x : it->x + it->w;
    y0 = it->h < 0 ? it->y + it->h : it->y, y1 = it->h < 0 ? it->y : it->y + it->h;
    pad = it->kind == NP_FACE_LINE ? it->width / 2 : 0;
    if (x0 - pad < f->sax[i] || y0 - pad < f->say[i] || x1 + pad > f->sax[i] + f->saw[i] ||
        y1 + pad > f->say[i] + f->sah[i])
      return fail(c, "This drawing is part of a switch state and must stay inside the switch’s redraw area. Move the switch in Layout mode to carry its artwork.");
    it->when = (int)num + 1;
    it->when_position = (int)pos;
    if (f->switch_stretch[i].active)
      it->stretch = f->switch_stretch[i];
    return true;
  }
  if (!*have_version) {
    if (strcmp(k, "face") || n != 2 || strcmp(t[1], "1"))
      return fail(c, "Start the file with a face statement that specifies format version 1.");
    *have_version = true;
    return true;
  }
  if (!strcmp(k, "size") && n == 3) {
    if (*have_size || !number(t[1], 16, FACE_MAX_DESIGN, &f->w) ||
        !number(t[2], 16, FACE_MAX_DESIGN, &f->h))
      return fail(c, "Give the face one valid width and height.");
    *have_size = true;
    return true;
  }
  if (!*have_size)
    return fail(c, "Declare the face size immediately after the format version.");
  if (!strncmp(k, "compact-", 8))
    return compact_directive(c, f, t, q, n);
  if (!strcmp(k, "overlay-scale") && n == 2) {
    if (f->overlay_scale || !number(t[1], 0.1, 10, &f->overlay_scale))
      return fail(c, "bad or duplicate overlay scale");
    return true;
  }
  if (!strcmp(k, "aspect")) {
    if (n == 2 && !strcmp(t[1], "free")) {
      f->amin = 0;
      f->amax = HUGE_VAL;
      return true;
    }
    if (n != 3)
      return fail(c, "Enter minimum and maximum aspect ratios, or enter free to allow unrestricted stretching.");
    if (!number(t[1], 0.1, 10, &f->amin) || !number(t[2], f->amin, 10, &f->amax) ||
        f->amin > 1 || f->amax < 1)
      return fail(c, "The minimum aspect ratio must be at most 1 and the maximum at least 1.");
    return true;
  }
  if (!strcmp(k, "color") && n == 3) {
    int i;
    if (f->colors == FACE_MAX_COLORS || strlen(t[1]) >= 32 || t[1][0] == '#')
      return fail(c, "Use a valid palette name and stay within the palette size limit.");
    for (i = 0; i < f->colors; i++)
      if (!strcmp(f->color_name[i], t[1]))
        return fail(c, "This palette name is already in use. Choose a unique name.");
    if (!hex_color(t[2], &f->color_value[f->colors]))
      return fail(c, "Use six hex digits for RGB or eight for RGBA.");
    strcpy(f->color_name[f->colors++], t[1]);
    return true;
  }
  if (!strcmp(k, "background") && n == 2)
    return color(f, t[1], &f->background) ? true : fail(c, "Choose a color from the face palette or enter a hex color.");
  if (!strcmp(k, "matrix") && n == 3) {
    /* Saturn: the display is a dot matrix of COLS x ROWS dots that fills the
     * display rectangle; a dot takes W / COLS x H / ROWS design pixels, whole
     * numbers (the Zoomxy of a Saturn KML). */
    double cols, rows;
    if (f->cols || !f->has_display || !number(t[1], 1, 1024, &cols) || cols != floor(cols) ||
        !number(t[2], 1, 1024, &rows) || rows != floor(rows))
      return fail(c, "Declare one matrix after the display, with valid whole numbers for columns and rows.");
    if (fmod(f->dw, cols) != 0 || fmod(f->dh, rows) != 0 || f->dw / cols < 1 || f->dh / rows < 1)
      return fail(c, "The display width must divide evenly by the column count, and its height by the row count.");
    f->cols = (int)cols;
    f->rows = (int)rows;
    return true;
  }
  if (!strcmp(k, "compact") && n == 5) {
    /* Saturn: the view without the bezel: this rectangle, the display and the
     * keyboard. np_face_set_compact() resolves it in place of the whole face. */
    if (f->has_compact || !box4(t + 1, &f->cx, &f->cy, &f->cw2, &f->ch2) || f->cw2 < 16 || f->ch2 < 16)
      return fail(c, "Give the Compact view one valid crop rectangle.");
    if (f->cx < 0 || f->cy < 0 || f->cx + f->cw2 > f->w || f->cy + f->ch2 > f->h)
      return fail(c, "Keep the Compact crop inside the face.");
    f->has_compact = true;
    return true;
  }
  if (!strcmp(k, "font") && n == 3 && q[2]) {
    int w = weight(t[1]);
    if (w < 0)
      return fail(c, "font must be regular, bold, medium or book");
    if (f->font[w])
      return fail(c, "The face already declares a font for this weight.");
    if (!(f->font[w] = sibling(c->path, t[2])))
      return fail(c, "Use the name of a font file stored beside the face.");
    return true;
  }
  if (!strcmp(k, "stretch-rounding")) {
    if (n != 2 || q[1] || (strcmp(t[1], "natural") && strcmp(t[1], "exact")))
      return fail(c, "stretch-rounding natural or exact");
    f->exact_stretch = !strcmp(t[1], "exact");
    return true;
  }
  if (!strcmp(k, "stretch-controls") && n == 1) {
    f->stretch_controls = true;
    return true;
  }
  if (!strcmp(k, "stretch-anchor")) {
    stretch_anchor *anchor = &f->current_stretch;
    if (n == 2 && !q[1] && !strcmp(t[1], "none")) {
      anchor->active = false;
      return true;
    }
    if (n < 3 || q[1] || q[2] ||
        !number(t[1], -FACE_MAX_DESIGN, FACE_MAX_DESIGN, &anchor->x) ||
        !number(t[2], -FACE_MAX_DESIGN, FACE_MAX_DESIGN, &anchor->y))
      return fail(c, "stretch-anchor X Y [compact-x X] or stretch-anchor none");
    anchor->active = true;
    anchor->compact_x = anchor->x;
    anchor->compact_y = anchor->y;
    anchor->destination_x = false;
    if (n == 3) return true;
    if (n == 5 && !q[3] && !strcmp(t[3], "compact-x")) {
      anchor->destination_x = true;
    } else if (n != 6 || q[3] || strcmp(t[3], "compact") || q[5] ||
               !number(t[5], -FACE_MAX_DESIGN, FACE_MAX_DESIGN, &anchor->compact_y)) {
      return fail(c, "expected compact X Y after stretch-anchor X Y");
    }
    if (q[4] || !number(t[4], -FACE_MAX_DESIGN, FACE_MAX_DESIGN, &anchor->compact_x))
      return fail(c, "expected a compact coordinate after stretch-anchor X Y");
    return true;
  }
  if (!strcmp(k, "tag") && n == 2) {
    static const char *const names[] = {"none", "frame", "panel", "legend", "display-frame", "overlay-up",
                                        "overlay-down", "key-legend", "wordmark", "key-front"};
    size_t i;
    for (i = 0; i < sizeof names / sizeof names[0]; i++)
      if (!strcmp(t[1], names[i])) {
        f->cur_tag = i;
        return true;
      }
    return fail(c, "Choose a supported artwork tag.");
  }
  if ((!strcmp(k, "rect") || !strcmp(k, "ellipse")) && n >= 5) {
    face_item *it = add_item(f);
    if (it) it->source_line = c->line;
    if (!it)
      return fail(c, "The face exceeds the maximum number of drawing statements.");
    it->kind = k[0] == 'r' ? NP_FACE_RECT : NP_FACE_ELLIPSE;
    if (!box4(t + 1, &it->x, &it->y, &it->w, &it->h))
      return fail(c, "Enter valid X and Y coordinates and a nonnegative width and height.");
    return paint_clauses(c, f, it, t, n, 5, it->kind == NP_FACE_RECT);
  }
  /* "path COLOUR [texture ...] [uniform AX AY] CMD...", continued by "path+ CMD..." lines
   * (a line holds 64 tokens): a filled outline, nonzero winding. */
  if (!strcmp(k, "path") && n >= 2) {
    face_item *it = add_item(f);
    int i;
    if (it) it->source_line = c->line;
    if (!it)
      return fail(c, "The face exceeds the maximum number of drawing statements.");
    it->kind = NP_FACE_PATH;
#ifdef NP_FACE_ALPHA_SURROUND
    /* The HP-01 draws its silhouette by masking its rectangular stock. */
    if (!strcmp(t[1], "letterbox"))
      it->fill = NP_FACE_CUTOUT;
    else
#endif
    if (!color(f, t[1], &it->fill))
      return fail(c, "Choose a color from the face palette or enter a hex color for the path.");
    i = 2;
    if (i < n && !strcmp(t[i], "texture") && !texture_clause(c, &it->texture, t, n, &i))
      return false;
    if (i < n && !strcmp(t[i], "uniform")) {
      if (i + 2 >= n || !number(t[i + 1], -FACE_MAX_DESIGN, FACE_MAX_DESIGN, &it->ux) ||
          !number(t[i + 2], -FACE_MAX_DESIGN, FACE_MAX_DESIGN, &it->uy))
        return fail(c, "Enter two valid coordinates for the uniform-scaling anchor.");
      it->uniform = true;
      i += 3;
    }
    return anchored_path_commands(c, it, t, q, i, n);
  }
  if (!strcmp(k, "path+") && n >= 2) {
    face_item *it = f->item_count ? &f->items[f->item_count - 1] : NULL;
    if (!it || it->kind != NP_FACE_PATH)
      return fail(c, "A path continuation needs a preceding path.");
    if (f->current_group && f->current_group != it->compact_group)
      return fail(c, "Keep the continuation in the same Compact group as its path.");
    return anchored_path_commands(c, it, t, q, 1, n);
  }
  if (!strcmp(k, "line") && (n == 7 || n == 10 || n == 12)) {
    face_item *it = add_item(f);
    double x1, y1, x2, y2;
    if (it) it->source_line = c->line;
    
    if (!it)
      return fail(c, "The face exceeds the maximum number of drawing statements.");
    it->kind = NP_FACE_LINE;
    if (!number(t[1], -FACE_MAX_DESIGN, FACE_MAX_DESIGN, &x1) ||
        !number(t[2], -FACE_MAX_DESIGN, FACE_MAX_DESIGN, &y1) ||
        !number(t[3], -FACE_MAX_DESIGN, FACE_MAX_DESIGN, &x2) ||
        !number(t[4], -FACE_MAX_DESIGN, FACE_MAX_DESIGN, &y2) ||
        !number(t[5], 0.01, 256, &it->width) || !color(f, t[6], &it->fill))
      return fail(c, "A line needs two endpoints, a stroke width, and a color. A uniform-scaling anchor is optional.");
    it->x = x1; it->y = y1; it->w = x2 - x1; it->h = y2 - y1;
    if (n == 10) {      /* traced script keeps its shape */
      if (strcmp(t[7], "uniform") ||
          !number(t[8], -FACE_MAX_DESIGN, FACE_MAX_DESIGN, &it->ux) ||
          !number(t[9], -FACE_MAX_DESIGN, FACE_MAX_DESIGN, &it->uy))
        return fail(c, "A line needs two endpoints, a stroke width, and a color. A uniform-scaling anchor is optional.");
      it->uniform = true;
    } else if (n == 12) {
      if (q[7] || strcmp(t[7], "anchors") || it->stretch.active ||
          !parse_point_anchor(t + 8, q + 8, &it->line_anchor[0]) ||
          !parse_point_anchor(t + 10, q + 10, &it->line_anchor[1]))
        return fail(c, "expected line X1 Y1 X2 Y2 WIDTH COLOUR anchors AX1 AY1 AX2 AY2");
      it->line_anchored = true;
    }
    return true;
  }
  if (!strcmp(k, "text") && n >= 7 && n <= (NP_FACE_TURNS_AND_CAPS ? 15 : 13) && q[n - 1]) {
    face_item *it = add_item(f);
    int i;
    if (it) it->source_line = c->line;
    if (!it)
      return fail(c, "The face exceeds the maximum number of drawing statements.");
    it->kind = NP_FACE_TEXT;
    if (!number(t[1], -FACE_MAX_DESIGN, FACE_MAX_DESIGN, &it->x) ||
        !number(t[2], -FACE_MAX_DESIGN, FACE_MAX_DESIGN, &it->y) ||
        !number(t[3], 1, 512, &it->size) || !color(f, t[4], &it->fill))
      return fail(c, "Text needs a valid position, size, color, alignment, and quoted label.");
    if (!strcmp(t[5], "left")) it->align = NP_FACE_ALIGN_LEFT;
    else if (!strcmp(t[5], "center")) it->align = NP_FACE_ALIGN_CENTER;
    else if (!strcmp(t[5], "right")) it->align = NP_FACE_ALIGN_RIGHT;
    else return fail(c, "Choose left, center, or right text alignment.");
    i = 6;
    it->bold = NP_FACE_REGULAR;
    if (i < n - 1 && weight(t[i]) >= 1)
      it->bold = weight(t[i++]);
    it->yscale = 1;
    if (i < n - 1 && !strcmp(t[i], "yscale")) {
      if (i + 1 >= n - 1 || !number(t[i + 1], 0.25, 4, &it->yscale))
        return fail(c, "Enter a text height scale between 0.25 and 4.");
      i += 2;
    }
#if NP_FACE_TURNS_AND_CAPS
    if (i < n - 1 && !strcmp(t[i], "angle")) {
      if (i + 1 >= n - 1 || !number(t[i + 1], -360, 360, &it->angle))
        return fail(c, "Enter a text angle between -360 and 360 degrees.");
      i += 2;
    }
#endif
    if (i < n - 1 && !strcmp(t[i], "uniform")) {
      /* The anchor (X, Y) is placed at s about (AX, AY), which maps like a
       * point: the pieces of one legend, sharing (AX, AY), keep their
       * spacing at any stretch. */
      if (i + 2 >= n - 1 || !number(t[i + 1], -FACE_MAX_DESIGN, FACE_MAX_DESIGN, &it->ux) ||
          !number(t[i + 2], -FACE_MAX_DESIGN, FACE_MAX_DESIGN, &it->uy))
        return fail(c, "Enter two valid coordinates for the uniform-scaling anchor.");
      it->uniform = true;
      i += 3;
    }
    if (i != n - 1)
      return fail(c, "Put optional text settings in order: font weight, height scale, angle, then uniform-scaling anchor.");
    if (!*t[n - 1] || strlen(t[n - 1]) > 256 || !(it->text = dup_text(t[n - 1])))
      return fail(c, "Enter text between 1 and 256 UTF-8 bytes long.");
    return true;
  }
  if (!strcmp(k, "key")) {
    double code;
    int i;
    double *shade;
    int j;
    if (f->keys == NP_FACE_MAX_KEYS)
      return fail(c, "This face exceeds the maximum number of keys.");
    i = f->keys;
    shade = f->key_cover[i];
    f->key_travel[i].dy = -5; /* A pressed cap moves up by default. */
    if ((n != 6 && n != 11 && n != 13 && n != 14) ||
        !number(t[1], -FACE_MAX_KEY_CODE, FACE_MAX_KEY_CODE, &code) || code != floor(code) ||
        !box4(t + 2, &f->kx[i], &f->ky[i], &f->kw[i], &f->kh[i]) ||
        f->kw[i] < 1 || f->kh[i] < 1 ||
        (n >= 11 && (strcmp(t[6], "cover") ||
                     !box4(t + 7, shade, shade + 1, shade + 2, shade + 3) ||
                     shade[2] < 1 || shade[3] < 1)) ||
        (n >= 13 && (strcmp(t[11], "travel") ||
                     !number(t[n - 1], -FACE_MAX_DESIGN, FACE_MAX_DESIGN, &f->key_travel[i].dy))) ||
        (n == 14 && !number(t[12], -FACE_MAX_DESIGN, FACE_MAX_DESIGN, &f->key_travel[i].dx)))
      return fail(c, "A key needs a valid code and hit area. The redraw area and press travel are optional.");
    for (j = 0; j < i; j++)
      if (f->key_code[j] == (int)code)
        return fail(c, "A key already uses this code. Choose a different code.");
    f->key_group[i] = f->current_group;
    if (f->stretch_controls)
      f->key_stretch[i] = f->current_stretch;
    f->key_code[i] = (int)code;
    f->keys++;
    return true;
  }
  if (!strcmp(k, "paper") && (n == 5 || n == 6)) {
    if (f->has_paper || !box4(t + 1, &f->px, &f->py, &f->pw, &f->ph) ||
        f->pw < 8 || f->ph < 8 || (n == 6 && strcmp(t[5], "after-print")))
      return fail(c, "Give the printer one valid paper area, optionally followed by after-print.");
    f->has_paper = true;
    f->paper_after_print = n == 6;
    return true;
  }
  if (!strcmp(k, "printhead")) {
    if (n == 2 && !strcmp(t[1], "end") && f->head.open && f->head.first < f->item_count) {
      f->head.open = false;
      f->head.end = f->item_count;
      return true;
    }
    if (n != 9 || f->head.present ||
        !number(t[1], 0, FACE_MAX_DESIGN, &f->head.ax) ||
        !number(t[2], 0, FACE_MAX_DESIGN, &f->head.ay) ||
        !box4(t + 3, &f->head.x, &f->head.y, &f->head.w, &f->head.h) ||
        !number(t[7], 1, FACE_MAX_DESIGN, &f->head.travel) ||
        !number(t[8], 0, FACE_MAX_DESIGN, &f->head.ink))
      return fail(c, "printhead AX AY X Y W H TRAVEL INK_BOTTOM ... printhead end (once)");
    f->head.present = f->head.open = true;
    f->head.first = f->item_count;
    return true;
  }
  if (!strcmp(k, "paperbutton")) {
    if (f->has_paper_button)
      return fail(c, "duplicate paperbutton");
    if (n == 3 && !strcmp(t[1], "key")) {
      double code;
      int i = number(t[2], -FACE_MAX_KEY_CODE, FACE_MAX_KEY_CODE, &code) && code == floor(code)
                ? key_index(f, (int)code) : -1;
      if (q[1] || q[2] || i < 0 || f->key_group[i])
        return fail(c, "paperbutton key CODE requires a declared key outside compact groups");
      f->paper_button_key = i + 1;
      f->pbx = f->kx[i]; f->pby = f->ky[i];
      f->pbw = f->kw[i]; f->pbh = f->kh[i];
    } else if (n != 5 || !box4(t + 1, &f->pbx, &f->pby, &f->pbw, &f->pbh) ||
               f->pbw < 2 || f->pbh < 2) {
      return fail(c, "paperbutton X Y W H or paperbutton key CODE");
    }
    f->has_paper_button = true;
    return true;
  }
  if (!strcmp(k, "display") && (n == 7 || n == 9 || n == 11)) {
    if (f->has_display || !box4(t + 1, &f->dx, &f->dy, &f->dw, &f->dh) ||
        f->dw < 8 || f->dh < 8 || !color(f, t[5], &f->lcd_bg) ||
        !color(f, t[6], &f->lcd_fg))
      return fail(c, "Declare one display with a valid rectangle, glass color, and ink color.");
    f->magnify_left = f->dx;
    f->magnify_right = f->dx + f->dw;
    if (n >= 9 &&
        (!number(t[7], 0, FACE_MAX_DESIGN, &f->magnify_top) ||
         !number(t[8], 1, FACE_MAX_DESIGN, &f->magnify_bottom)))
      return fail(c, "Enter valid top and bottom magnifier limits.");
    if (n == 11 &&
        (!number(t[9], 0, FACE_MAX_DESIGN, &f->magnify_left) ||
         !number(t[10], 1, FACE_MAX_DESIGN, &f->magnify_right)))
      return fail(c, "Enter valid top, bottom, left, and right magnifier limits.");
    f->display_group = f->current_group;
    f->magnify_stretch = f->current_stretch;
    f->has_display = true;
    return true;
  }
  if (!strcmp(k, "digits") && n == 6) {
    double count;
    if (f->digits || !number(t[1], 1, 15, &count) || count != floor(count) ||
        !number(t[2], -FACE_MAX_DESIGN, FACE_MAX_DESIGN, &f->gx) ||
        !number(t[3], -FACE_MAX_DESIGN, FACE_MAX_DESIGN, &f->gy) ||
        !number(t[4], 2, 512, &f->cw) || !number(t[5], 2, 512, &f->ch))
      return fail(c, "Give the display one digit block with a valid count, origin, and cell size.");
    f->digits = (int)count;
    return true;
  }
  if (!strcmp(k, "segment") && n >= 8 && (n - 2) % 2 == 0) {
    int bit;
    np_face_polygon *p;
    int i;
    if (strlen(t[1]) != 1 || t[1][0] < 'a' || t[1][0] >= 'a' + NP_FACE_MAX_SEGMENTS)
      return fail(c, "Use a segment ID from a through q.");
    bit = t[1][0] - 'a';
    p = &f->seg[bit];
    if (f->has_seg[bit] || (n - 2) / 2 > NP_FACE_MAX_POINTS)
      return fail(c, "Use a unique segment ID and stay within the point limit.");
    p->count = (n - 2) / 2;
    for (i = 0; i < p->count; i++)
      if (!number(t[2 + 2 * i], -512, 512, &p->x[i]) ||
          !number(t[3 + 2 * i], -512, 512, &p->y[i]))
        return fail(c, "Enter segment coordinates within the digit cell coordinate limits.");
    f->has_seg[bit] = true;
    return true;
  }
  /* "sign LETTER": the leftmost digit cell draws its segment g as the segment
   * LETTER, declared before it: the Voyagers' minus sign, a shape of its own, there only. */
  if (!strcmp(k, "sign") && n == 2) {
    if (f->sign_segment || strlen(t[1]) != 1 || t[1][0] < 'a' || t[1][0] >= 'a' + NP_FACE_MAX_SEGMENTS ||
        t[1][0] == 'g' || !f->has_seg[t[1][0] - 'a'])
      return fail(c, "sign LETTER (once, a segment other than g, after its segment line)");
    f->sign_segment = t[1][0] - 'a' + 1;
    return true;
  }
  /* "hole LETTER x y ...": a ring cut from the segment LETTER (after its "segment" line), filled
   * even-odd with the outline (the HP-19C roundel's counters). Old faces have none. */
  if (!strcmp(k, "hole") && n >= 8 && (n - 2) % 2 == 0) {
    int bit;
    np_face_polygon *p;
    int h, m;
    int i;
    if (strlen(t[1]) != 1 || t[1][0] < 'a' || t[1][0] >= 'a' + NP_FACE_MAX_SEGMENTS)
      return fail(c, "Use an existing segment ID from a through q for this hole.");
    bit = t[1][0] - 'a';
    p = &f->seg[bit];
    if (!f->has_seg[bit] || p->holes == NP_FACE_MAX_HOLES || (n - 2) / 2 > NP_FACE_MAX_POINTS)
      return fail(c, "Declare the segment before its holes and stay within the hole and point limits.");
    h = p->holes, m = (n - 2) / 2;
    p->hole_count[h] = m;
    for (i = 0; i < m; i++)
      if (!number(t[2 + 2 * i], -512, 512, &p->hole_x[h][i]) ||
          !number(t[3 + 2 * i], -512, 512, &p->hole_y[h][i]))
        return fail(c, "Enter hole coordinates within the digit cell coordinate limits.");
    p->holes++;
    return true;
  }
  if (!strcmp(k, "annunciator") && n >= 8 && q[n - 1]) {
    double index;
    int i = f->anns;
    /* Saturn: an optional weight before the text ("annunciator N ... bold
     * "TEXT""): the annunciators of a Saturn calculator are LCD segments, drawn
     * heavier than print. N is 0..NP_FACE_MAX_ANN here; its range by the kind of
     * face is checked at the end of np_face_load. */
    int field;
    int j;
    if (i == NP_FACE_MAX_ANN || !number(t[1], 0, NP_FACE_MAX_ANN, &index) ||
        index != floor(index) ||
        !box4(t + 2, &f->ax[i], &f->ay[i], &f->aw[i], &f->ah[i]) ||
        !number(t[6], 1, 256, &f->asz[i]))
      return fail(c, "annunciator N X Y W H SIZE [bold|medium|book] [yscale FACTOR] \"TEXT\"");
    field = 7;
    /* A weight before the text: Saturn's bold; the Voyagers' book. */
    f->aweight[i] = field < n - 1 ? weight(t[field]) : -1;
    if (f->aweight[i] >= 0)
      field++;
    else
      f->aweight[i] = NP_FACE_REGULAR;
    f->abold[i] = f->aweight[i] == NP_FACE_BOLD;
    f->ayscale[i] = 1;
    if (field < n - 1 && !strcmp(t[field], "yscale")) {
      if (field + 1 >= n - 1 || !number(t[field + 1], 0.25, 4, &f->ayscale[i]))
        return fail(c, "Enter an annunciator height scale between 0.25 and 4.");
      field += 2;
    }
    if (field != n - 1)
      return fail(c, "annunciator N X Y W H SIZE [bold|medium|book] [yscale FACTOR] \"TEXT\"");
    for (j = 0; j < i; j++)
      if (f->ann_index[j] == (int)index)
        return fail(c, "An annunciator already uses this ID. Choose a different ID.");
    if (!*t[n - 1] || strlen(t[n - 1]) > 32 || !(f->atext[i] = dup_text(t[n - 1])))
      return fail(c, "Give the annunciator a label between 1 and 32 UTF-8 bytes long.");
    f->ann_group[i] = f->current_group;
    f->ann_index[i] = (int)index;
    f->anns++;
    return true;
  }
  return fail(c, "Check the statement type and its required fields.");
}

#if NP_FACE_TURNS_AND_CAPS
void np_face_turn_box(double ax, double ay, double angle, double *x0, double *y0, double *x1, double *y1) {
  double a = angle * (3.14159265358979323846 / 180), c = cos(a), s = sin(a);
  double left = HUGE_VAL, top = HUGE_VAL, right = -HUGE_VAL, bottom = -HUGE_VAL;
  int i;
  for (i = 0; i < 4; i++) {
    double lx = (i & 1 ? *x1 : *x0) - ax, ly = (i & 2 ? *y1 : *y0) - ay;
    double x = ax + lx * c - ly * s, y = ay + lx * s + ly * c;
    left = fmin(left, x);
    top = fmin(top, y);
    right = fmax(right, x);
    bottom = fmax(bottom, y);
  }
  *x0 = left;
  *y0 = top;
  *x1 = right;
  *y1 = bottom;
}
#endif

/* Saturn: an item's bounds in design units: its box, a line's grown by half
 * its width, a path's over its vertices and controls, and a text's: its
 * advance and an em around its anchor. */
static void item_bounds(const np_face *f, const face_item *it, double *x0, double *y0,
                        double *x1, double *y1) {
  if (it->kind == NP_FACE_TEXT) {
    double w = np_face_text_width(f, it->text, it->size);
    *x0 = it->x - w * (it->align == NP_FACE_ALIGN_CENTER ? 0.5 : it->align == NP_FACE_ALIGN_RIGHT ? 1 : 0);
    *x1 = *x0 + w;
    *y0 = it->y - it->size * it->yscale;
    *y1 = it->y + it->size * it->yscale;
#if NP_FACE_TURNS_AND_CAPS
    if (it->angle)
      np_face_turn_box(it->x, it->y, it->angle, x0, y0, x1, y1);
#endif
  } else if (it->kind == NP_FACE_PATH) {
    int i;
    *x0 = *y0 = 1e30;
    *x1 = *y1 = -1e30;
    for (i = 0; i < it->path_count; i++) {
      const np_face_path_vertex *p = &it->path[i];
      /* a line has no control point: the vertex carries 0 there, as the rasteriser reads it */
      double xs[3];
      double ys[3];
      int k;
      xs[0] = p->x;
      xs[1] = p->type >= NP_FACE_PATH_QUAD ? p->cx : p->x;
      xs[2] = p->type == NP_FACE_PATH_CUBIC ? p->cx1 : p->x;
      ys[0] = p->y;
      ys[1] = p->type >= NP_FACE_PATH_QUAD ? p->cy : p->y;
      ys[2] = p->type == NP_FACE_PATH_CUBIC ? p->cy1 : p->y;
      for (k = 0; k < 3; k++) {
        *x0 = fmin(*x0, xs[k]); *y0 = fmin(*y0, ys[k]);
        *x1 = fmax(*x1, xs[k]); *y1 = fmax(*y1, ys[k]);
      }
    }
  } else {
    double pad = it->kind == NP_FACE_LINE ? it->width / 2 : 0;
    *x0 = (it->w < 0 ? it->x + it->w : it->x) - pad;
    *y0 = (it->h < 0 ? it->y + it->h : it->y) - pad;
    *x1 = (it->w < 0 ? it->x : it->x + it->w) + pad;
    *y1 = (it->h < 0 ? it->y : it->y + it->h) + pad;
  }
}

static bool compact_box(parse_ctx *c, const np_face *f, int group, const char *element,
                        double x, double y, double w, double h, bool must_fit) {
  const compact_group *g = &f->groups[group];
  double starts[2], ends[2];
  int axis;
  x += g->dx;
  y += g->dy;
  if (g->action_line)
    c->line = g->action_line;
  if (g->hide)
    return fail(c, "Compact mode must keep this object visible (%s).", element);
  if (must_fit && (x < f->cx || y < f->cy || x + w > f->cx + f->cw2 || y + h > f->cy + f->ch2))
    return fail(c, "Keep this object inside the Compact crop (%s).", element);
  starts[0] = x;
  starts[1] = y;
  ends[0] = x + w;
  ends[1] = y + h;
  for (axis = 0; axis < 2; axis++) {
    const compact_band *b = &f->collapse[axis];
    if (b->line && starts[axis] < b->start + b->length && ends[axis] > b->start) {
      c->line = b->line;
      return fail(c, "Move this object or adjust the Compact band so the removed area does not cross it (%s).", element);
    }
  }
  return true;
}

/* A compact group that moves could part a printhead from its paper; one that is only hidden cannot. */
static bool compact_groups_move(const np_face *f) {
  int i;
  for (i = 1; i <= f->group_count; i++)
    if (f->groups[i].dx != 0 || f->groups[i].dy != 0)
      return true;
  return false;
}

static bool validate_compact(parse_ctx *c, const np_face *f) {
  int end_line = c->line;
  double start[2], length[2];
  int axis;
  int i;
  if (!f->has_compact && (f->group_count || f->collapse[0].line || f->collapse[1].line))
    return fail(c, "Define a crop rectangle before using Compact instructions.");
  if (!f->has_compact)
    return true;
  start[0] = f->cx;
  start[1] = f->cy;
  length[0] = f->cw2;
  length[1] = f->ch2;
  for (axis = 0; axis < 2; axis++) {
    const compact_band *b = &f->collapse[axis];
    if (b->line && (b->start < start[axis] || b->start + b->length > start[axis] + length[axis] ||
                   length[axis] - b->length < NP_FACE_MIN_SIZE)) {
      c->line = b->line;
      return fail(c, "Keep the removed band inside the Compact crop and leave at least %d pixels.", NP_FACE_MIN_SIZE);
    }
  }
  #define BOX(group, name, x, y, w, h, fit) \
    do { \
      c->line = end_line; \
      if (!compact_box(c, f, group, name, x, y, w, h, fit)) return false; \
    } while (0)
  BOX(f->display_group, "the display", f->dx, f->dy, f->dw, f->dh, true);
  for (i = 0; i < f->keys; i++) {
    const double *cover;
    BOX(f->key_group[i], "a key", f->kx[i], f->ky[i], f->kw[i], f->kh[i], true);
    cover = f->key_cover[i];
    if (cover[2])
      BOX(f->key_group[i], "a key cover", cover[0], cover[1], cover[2], cover[3], false);
  }
  for (i = 0; i < f->anns; i++) {
    int group;
    if (f->digits && f->ann_group[i]) {
      c->line = end_line;
      return fail(c, "Put the annunciators in the same Compact group as the digit display.");
    }
    group = f->digits ? f->display_group : f->ann_group[i];
    BOX(group, "an annunciator", f->ax[i], f->ay[i], f->aw[i], f->ah[i], false);
  }
  if (f->magnify_bottom)
    BOX(f->display_group, "the magnified display", f->magnify_left, f->magnify_top,
        f->magnify_right - f->magnify_left, f->magnify_bottom - f->magnify_top, false);
  if (f->has_paper)
    BOX(0, "the paper", f->px, f->py, f->pw, f->ph, false);
  if (f->has_paper_button)
    BOX(0, "the paper button", f->pbx, f->pby, f->pbw, f->pbh, false);
  for (i = 0; i < f->switches; i++)
    BOX(0, "a switch area", f->sax[i], f->say[i], f->saw[i], f->sah[i], false);
  for (i = 0; i < f->labels; i++)
    BOX(0, "a switch label", f->lbl_x[i], f->lbl_y[i], f->lbl_w[i], f->lbl_h[i], false);
  #undef BOX
  c->line = end_line;
  return true;
}

/* A whole file of at most max bytes, NUL-terminated; NULL with *too_large set when it is longer.
   The buffer is the file's size, not the limit's: a read of the limit (1 MB for a face, 4 MB for
   each of its fonts) cost Windows, and Wine far more, the whole buffer each time, and Choose
   Calculator reads every face. */
static unsigned char *read_whole(FILE *in, size_t max, size_t *size, bool *too_large) {
  long length;
  size_t cap;
  unsigned char *buf;
  size_t n;
  *size = 0;
  *too_large = false;
  length = -1;
  if (fseek(in, 0, SEEK_END) == 0) {
    length = ftell(in);
    if (fseek(in, 0, SEEK_SET) != 0)
      return NULL;
  }
  if (length >= 0 && (unsigned long)length > max) {
    *too_large = true;
    return NULL;
  }
  cap = (length >= 0 ? (size_t) length : max) + 1;
  buf = malloc(cap);
  if (!buf)
    return NULL;
  n = fread(buf, 1, cap, in);
  if (n == cap && cap <= max) { /* it grew since: the rest, to the limit */
    unsigned char *more = realloc(buf, max + 1);
    if (!more) {
      free(buf);
      return NULL;
    }
    buf = more;
    n += fread(buf + n, 1, max + 1 - n, in);
  }
  if (n > max) {
    free(buf);
    *too_large = true;
    return NULL;
  }
  buf[n] = 0;
  *size = n;
  return buf;
}

static bool read_font(const char *path, unsigned char **data, size_t *size) {
  FILE *in = face_fopen(path, "rb");
  size_t n;
  bool too_large;
  unsigned char *buf;
  if (!in)
    return false;
  
  
  buf = read_whole(in, FACE_MAX_FONT, &n, &too_large);
  fclose(in);
  if (!buf || n < 12) {
    free(buf);
    return false;
  }
  *data = buf;
  *size = n;
  return true;
}

np_face *np_face_load_bytes(const char *path, const char *bytes, size_t size,
                            char *error, size_t error_size) {
  return np_face_load_checked(path, bytes, size, error, error_size, NULL);
}

static np_face *load_face(const char *path, const char *bytes, size_t size,
                          char *error, size_t error_size, int *bad_statement, bool artwork) {
  parse_ctx c;
  char *text;
  np_face *f;
  bool have_version, have_size, ok;
  char *line;
  int i_5;
  int i_6;
  int l;
  int a;
  int b;
  int i_7;
  size_t i_8;
  if (bad_statement) *bad_statement = 0;
  c.path = path ? path : "(null)";
  c.line = 0;
  c.error = error;
  c.error_size = error_size;
  if (error && error_size)
    error[0] = 0;
  if (!path || size > FACE_MAX_FILE || memchr(bytes, 0, size)) {
    fail(&c, "invalid path, file too large or embedded NUL");
    return NULL;
  }
  text = malloc(size + 1);
  f = text ? calloc(1, sizeof * f) : NULL;
  if (!f) {
    free(text);
    fail(&c, "out of memory");
    return NULL;
  }
  memcpy(text, bytes, size);
  text[size] = 0;
  f->amin = f->amax = 1;
  f->artwork = artwork;
#ifdef NP_FACE_BACKGROUND_ALPHA
  f->artwork = true;      /* a web view shows its page behind any face */
#endif
  if (f->artwork) f->background = 0xff000000u;   /* unless it declares one, alpha and all */
  have_version = false, have_size = false, ok = true;
  line = text;
  while (ok && line) {
    char *next = strchr(line, '\n');
    char *tok[FACE_MAX_TOKENS];
    bool quoted[FACE_MAX_TOKENS];
    int n;
    if (next)
      *next++ = 0;
    c.line++;
    
    
    n = tokenize(line, tok, quoted);
    if (n < 0) {
      ok = fail(&c, "Close any quoted text and check the number of fields on this line.");
      if (have_version && have_size && bad_statement) *bad_statement = c.line;
    } else if (n) {
      ok = statement(&c, f, tok, quoted, n, &have_version, &have_size);
      if (!ok && have_version && have_size && bad_statement)
        *bad_statement = c.line;
    }
    line = next;
  }
  free(text);
  if (ok && !have_size)
    ok = fail(&c, "Declare the face format version and canvas size.");
  /* A dot matrix face may have no keys: the HP-75C's Large Screen, collapsed, whose
     keyboard is the computer's, typed straight to the calculator (np_key_identity). */
  if (ok && !artwork && (!f->has_display || !(f->digits || f->cols) || (!f->keys && !f->cols)))
    ok = fail(&c, "A face needs a display with a digit block or matrix, and at least one key.");
  if (ok && f->cols && f->digits)
    ok = fail(&c, "Choose either a dot matrix or a digit block for the display.");
  /* Saturn: the annunciators of a dot matrix face are numbered as the KML's
   * "Annunciator N" blocks are, from 1; a face with digits keeps 0..NP_FACE_MAX_ANN - 1. */
  for (i_5 = 0; ok && i_5 < f->anns; i_5++)
    if (f->ann_index[i_5] < (f->cols ? 1 : 0) || f->ann_index[i_5] > NP_FACE_MAX_ANN - (f->cols ? 0 : 1))
      ok = fail(&c, f->cols ? "the annunciators of a dot matrix face are numbered as a KML's are, from 1"
                             : "annunciator N X Y W H SIZE \"TEXT\": N is 0..63");
  if (ok && !artwork && !f->font[0])
    ok = fail(&c, "Declare a regular font stored beside the face.");
  for (i_6 = 0; ok && i_6 < f->keys; i_6++) {
    const double *shade;
    if (f->kx[i_6] < 0 || f->ky[i_6] < 0 || f->kx[i_6] + f->kw[i_6] > f->w ||
        f->ky[i_6] + f->kh[i_6] > f->h)
      ok = fail(&c, "Keep the key hit area inside the face.");
    shade = f->key_cover[i_6];
    if (shade[0] < 0 || shade[1] < 0 || shade[0] + shade[2] > f->w || shade[1] + shade[3] > f->h)
      ok = fail(&c, "Keep the key’s redraw area inside the face.");
  }
  if (ok && (f->dx < 0 || f->dy < 0 || f->dx + f->dw > f->w || f->dy + f->dh > f->h))
    ok = fail(&c, "Keep the display inside the face.");
  if (ok)
    ok = validate_compact(&c, f);
  if (ok && f->magnify_bottom &&
      (f->magnify_left > f->dx || f->magnify_right < f->dx + f->dw ||
       f->magnify_right > f->w || f->magnify_top > f->dy ||
       f->magnify_bottom < f->dy + f->dh || f->magnify_bottom > f->h || f->anns))
    ok = fail(&c, "Magnifier limits must contain the display. Remove any annunciators before adding magnifier limits.");
  if (ok && f->has_paper && (f->px < 0 || f->py < 0 || f->px + f->pw > f->w || f->py + f->ph > f->h))
    ok = fail(&c, "Keep the printer paper area inside the face.");
  if (ok && f->head.present) {
    /* A printing face may have a compact crop, which moves the
     * head with the paper, and compact groups that are only hidden, but no
     * moved groups or bands, which could part them. */
    size_t i;
    if (f->head.open || !f->has_paper ||
        (f->has_compact && (compact_groups_move(f) || f->collapse[0].line || f->collapse[1].line)) ||
        f->head.w < 2 || f->head.h < 2 || f->head.x < 0 || f->head.y < 0 ||
        f->head.x + f->head.w + f->head.travel > f->w ||
        f->head.y + f->head.h > f->h ||
        f->head.ax < f->head.x || f->head.ax > f->head.x + f->head.w ||
        f->head.ay < f->head.y || f->head.ay > f->head.y + f->head.h ||
        f->head.ax < f->px || f->head.ax + f->head.travel > f->px + f->pw ||
        f->head.ink <= f->py + f->ph || f->head.ink > f->head.y + f->head.h)
      ok = fail(&c, "printhead requires a closed group, a cover inside the face, and paper above the ink");
    for (i = f->head.first; ok && i < f->head.end; i++) {
      const face_item *item = &f->items[i];
      if ((item->kind != NP_FACE_RECT && item->kind != NP_FACE_ELLIPSE) ||
          item->when || item->when_key || item->uniform ||
          !item->stretch.active || item->stretch.x != f->head.ax || item->stretch.y != f->head.ay ||
          item->x < f->head.x + 1 || item->y < f->head.y + 1 ||
          item->x + item->w > f->head.x + f->head.w - 1 ||
          item->y + item->h > f->head.y + f->head.h - 1)
        ok = fail(&c, "printhead needs static shapes within the cover that share its stretch-anchor");
    }
  }
  if (ok && f->has_paper_button &&
           (f->pbx < 0 || f->pby < 0 || f->pbx + f->pbw > f->w || f->pby + f->pbh > f->h))
    ok = fail(&c, "Keep the printer’s clear button inside the face.");
  /* The labels, once every switch and key is known: each belongs to a
   * declared switch, selects one of its positions, may not repeat, and may
   * not take the knob's, another switch's or a key's click. */
  for (l = 0; ok && l < f->labels; l++) {
    int i = switch_index(f, f->lbl_n[l]);
    if (i < 0)
      ok = fail(&c, "This label points to a switch that does not exist.");
    else if (f->lbl_p[l] >= f->sw_positions[i])
      ok = fail(&c, "This label points to a position the switch does not have.");
    else if (f->swl[i][f->lbl_p[l]])
      ok = fail(&c, "This switch position already has a label.");
    else {
      double lx, ly, lw, lh;
      int j;
      f->swl[i][f->lbl_p[l]] = true;
      f->swlx[i][f->lbl_p[l]] = f->lbl_x[l];
      f->swly[i][f->lbl_p[l]] = f->lbl_y[l];
      f->swlw[i][f->lbl_p[l]] = f->lbl_w[l];
      f->swlh[i][f->lbl_p[l]] = f->lbl_h[l];
      f->switch_label_stretch[i][f->lbl_p[l]] = f->label_stretch[l];
      lx = f->lbl_x[l], ly = f->lbl_y[l], lw = f->lbl_w[l], lh = f->lbl_h[l];
      if (lx < f->swx[i] + f->sww[i] && f->swx[i] < lx + lw &&
          ly < f->swy[i] + f->swh[i] && f->swy[i] < ly + lh)
        ok = fail(&c, "Keep the label’s hit area clear of the switch.");
      for (j = 0; j < f->keys; j++)
        if (lx < f->kx[j] + f->kw[j] && f->kx[j] < lx + lw &&
            ly < f->ky[j] + f->kh[j] && f->ky[j] < ly + lh)
          ok = fail(&c, "Keep the label’s hit area clear of the key.");
      for (j = 0; j < f->switches; j++)
        if (j != i && lx < f->swx[j] + f->sww[j] && f->swx[j] < lx + lw &&
            ly < f->swy[j] + f->swh[j] && f->swy[j] < ly + lh)
          ok = fail(&c, "Keep the label’s hit area clear of the other switch.");
    }
  }
  /* Every label target must select exactly one position. */
  for (a = 0; ok && a < f->labels; a++)
    for (b = a + 1; ok && b < f->labels; b++)
      if (f->lbl_x[a] < f->lbl_x[b] + f->lbl_w[b] &&
          f->lbl_x[b] < f->lbl_x[a] + f->lbl_w[a] &&
          f->lbl_y[a] < f->lbl_y[b] + f->lbl_h[b] &&
          f->lbl_y[b] < f->lbl_y[a] + f->lbl_h[a])
        ok = fail(&c, "Give each switch label a separate hit area.");
  if (ok && f->digits &&
           (f->gx < f->dx || f->gy < f->dy || edge_exceeds(f->gx + f->digits * f->cw, f->dx + f->dw) ||
            edge_exceeds(f->gy + f->ch, f->dy + f->dh)))
    ok = fail(&c, "Fit all digit cells inside the display. Move the digit block or enlarge the display in Layout mode.");
  if (ok && artwork && f->font[0] && !f->has_display && !f->keys) {
    bool has_text = false;
    size_t i;
    for (i = 0; i < f->item_count; i++)
      has_text |= f->items[i].kind == NP_FACE_TEXT;
    if (!has_text) ok = fail(&c, "A calculator face needs a display.");
  }
  if (ok && artwork && !f->font[0]) {
    int i;
    size_t i_4;
    for (i = 1; ok && i < NP_FACE_WEIGHTS; i++)
      if (f->font[i])
        ok = fail(&c, "Declare a regular font stored beside the face, or use outlined lettering.");
    for (i_4 = 0; ok && i_4 < f->item_count; i_4++)
      if (f->items[i_4].kind == NP_FACE_TEXT)
        ok = fail(&c, "Text requires a font beside the face. Declare one, or use outlined lettering.");
  }
  for (i_7 = 0; ok && i_7 < NP_FACE_WEIGHTS; i_7++)
    if (f->font[i_7] && !read_font(f->font[i_7], &f->font_data[i_7], &f->font_size[i_7])) {
      const char *font = strrchr(f->font[i_7], '/');
      const char *backslash = strrchr(f->font[i_7], '\\');
      char message[320];
      if (backslash && (!font || backslash > font)) font = backslash;
      
      snprintf(message, sizeof message, "cannot read font file: %.260s", font ? font+1 : f->font[i_7]);
      ok = fail(&c, "%s", message);
    }
  if (ok && f->font[0] && !np_face_fonts_valid(f, error, error_size))
    ok = false;
  /* The repaint cover holds the artwork in both key states, including travel. */
  for (i_8 = 0; ok && i_8 < f->item_count; i_8++) {
    const face_item *it = &f->items[i_8];
    double x0, y0, x1, y1;
    int k;
    const double *cover;
#if NP_FACE_TURNS_AND_CAPS
    int j;
    /* A cap's item: where it rests and where each of its keys moves it. */
    for (j = 0; ok && j < it->cap_count; j++) {
      double dx, dy;
      item_bounds(f, it, &x0, &y0, &x1, &y1);
      k = key_index(f, it->cap_key[j]);
      cover = f->key_cover[k];
      dx = f->key_travel[k].dx;
      dy = f->key_travel[k].dy;
      if (fmin(x0, x0 + dx) < cover[0] || fmin(y0, y0 + dy) < cover[1] ||
          fmax(x1, x1 + dx) > cover[0] + cover[2] || fmax(y1, y1 + dy) > cover[1] + cover[3]) {
        c.line = it->line;
        ok = fail(&c, "This artwork belongs to the cap of key %d and must stay inside the key’s redraw area, also where the key moves it. Artwork bounds (%.0f, %.0f) to (%.0f, %.0f). Key area (%.0f, %.0f) to (%.0f, %.0f).",
                  it->cap_key[j], x0, y0, x1, y1, cover[0], cover[1], cover[0] + cover[2], cover[1] + cover[3]);
      }
    }
#endif
    if (!ok || !it->when_key)
      continue;
    item_bounds(f, it, &x0, &y0, &x1, &y1);
    k = key_index(f, it->key);
    cover = f->key_cover[k];
    if (it->key_state) {
      x0 += f->key_travel[k].dx;
      x1 += f->key_travel[k].dx;
      y0 += f->key_travel[k].dy;
      y1 += f->key_travel[k].dy;
    }
    if (x0 < cover[0] || y0 < cover[1] || x1 > cover[0] + cover[2] || y1 > cover[1] + cover[3]) {
      c.line = it->line;
      ok = fail(&c, "This artwork belongs to key %d and must stay inside the key’s redraw area. Move the key in Layout mode to carry its artwork. Artwork bounds (%.0f, %.0f) to (%.0f, %.0f). Key area (%.0f, %.0f) to (%.0f, %.0f).",
                it->key, x0, y0, x1, y1, cover[0], cover[1], cover[0] + cover[2], cover[1] + cover[3]);
    }
  }
  if (!ok) {
    np_face_free(f);
    return NULL;
  }
  return f;
}

np_face *np_face_load_checked(const char *path, const char *bytes, size_t size,
                              char *error, size_t error_size, int *bad_statement) {
  return load_face(path, bytes, size, error, error_size, bad_statement, false);
}

np_face *np_face_load_artwork(const char *path, const char *bytes, size_t size,
                              char *error, size_t error_size) {
  return load_face(path, bytes, size, error, error_size, NULL, true);
}

np_face *np_face_load(const char *path, char *error, size_t error_size) {
  FILE *in = path ? face_fopen(path, "rb") : NULL;
  size_t size;
  bool too_large;
  unsigned char *bytes = in ? read_whole(in, FACE_MAX_FILE, &size, &too_large) : NULL;
  np_face *face;
  if (in) fclose(in);
  face = bytes ? np_face_load_bytes(path, (const char *) bytes, size, error, error_size) : NULL;
  if (!bytes && error && error_size)
    snprintf(error, error_size, "Cannot read face file");
  free(bytes);
  return face;
}

void np_face_free(np_face *f) {
  size_t i;
  int i_9;
  int i_10;
  if (!f)
    return;
  for (i = 0; i < f->item_count; i++) {
    free(f->items[i].text);
    free(f->items[i].path);
    free(f->items[i].path_anchors);
    free(f->items[i].texture.light);
  }
  free(f->items);
  for (i_9 = 0; i_9 < NP_FACE_WEIGHTS; i_9++) {
    free(f->font[i_9]);
    free(f->font_data[i_9]);
  }
  for (i_10 = 0; i_10 < f->anns; i_10++)
    free(f->atext[i_10]);
  free(f);
}

int np_face_design_width(const np_face *f) { return f ? (int)lround(f->compact ? f->cw2 - f->collapse[0].length : f->w) : 0; }
int np_face_design_height(const np_face *f) { return f ? (int)lround(f->compact ? f->ch2 - f->collapse[1].length : f->h) : 0; }
int np_face_whole_width(const np_face *f) { return f ? (int)lround(f->w) : 0; }
int np_face_whole_height(const np_face *f) { return f ? (int)lround(f->h) : 0; }
/* A weight the face has no font for falls back to regular (medium: the
 * Voyagers' shift legends). */
static int font_slot(const np_face *f, int w) {
  return f && w > 0 && w < NP_FACE_WEIGHTS && f->font[w] ? w : NP_FACE_REGULAR;
}

const unsigned char *np_face_font_data(const np_face *f, int bold, size_t *size) {
  int i = font_slot(f, bold);
  if (size)
    *size = f ? f->font_size[i] : 0;
  return f ? f->font_data[i] : NULL;
}

/* Entry i of the face's strings: drawing items (\"\" for non-text), then
 * annunciators; NULL past the end. Used to validate glyph coverage. */
const char *np_face_text(const np_face *f, size_t i, int *bold) {
  if (bold)
    *bold = 0;
  if (!f || i >= f->item_count + (size_t)f->anns)
    return NULL;
  if (i >= f->item_count)
    return f->atext[i - f->item_count];
  if (f->items[i].kind != NP_FACE_TEXT)
    return "";
  if (bold)
    *bold = f->items[i].bold;
  return f->items[i].text;
}

const char *np_face_font(const np_face *f, int bold) {
  return !f ? NULL : f->font[font_slot(f, bold)];
}

int np_face_key_count(const np_face *face) {
  return face ? face->keys : 0;
}

bool np_face_key(const np_face *face, int k, int *code, bool *has_down) {
  if (!face || k < 0 || k >= face->keys)
    return false;
  if (code)
    *code = face->key_code[k];
  if (has_down)
    *has_down = face->key_down[k];
  return true;
}

bool np_face_matrix(const np_face *face, int *cols, int *rows) {
  if (!face || !face->cols)
    return false;
  if (cols)
    *cols = face->cols;
  if (rows)
    *rows = face->rows;
  return true;
}

bool np_face_has_compact(const np_face *face) {
  return face && face->has_compact;
}

void np_face_set_compact(np_face *face, bool on) {
  if (face && face->has_compact && face->compact != on) {
    face->compact = on;
    face->source_width = face->source_height = 0;
  }
}

void np_face_set_source_size(np_face *face, int width, int height) {
  face->source_width = width;
  face->source_height = height;
}

bool np_face_compatible(const np_face *a, const np_face *b, char *error, size_t error_size) {
  const char *why = NULL;
  int i;
  int bit;
  if (!a || !b)
    why = "missing face";
  else if (a->keys != b->keys)
    why = "the faces have different numbers of keys";
  else if (a->anns != b->anns)
    why = "the faces have different numbers of annunciators";
  else if (a->digits != b->digits)
    why = "the faces have different digit counts";
  else if (a->cols != b->cols || a->rows != b->rows)
    why = "the faces have different dot matrices";
  else if (a->has_paper != b->has_paper)
    why = "one face has paper and the other not";
  else if (a->has_paper_button != b->has_paper_button)
    why = "one face has a paper button and the other not";
  else if (!!a->paper_button_key != !!b->paper_button_key ||
           (a->paper_button_key &&
            a->key_code[a->paper_button_key - 1] != b->key_code[b->paper_button_key - 1]))
    why = "the faces have different paper button keys";
  for (i = 0; !why && i < a->keys; i++) {
    bool found = false;
    int j;
    for (j = 0; j < b->keys && !found; j++)
      found = a->key_code[i] == b->key_code[j];
    if (!found)
      why = "the faces have different key codes";
  }
  for (i = 0; !why && i < a->anns; i++) {
    bool found = false;
    int j;
    for (j = 0; j < b->anns && !found; j++)
      found = a->ann_index[i] == b->ann_index[j];
    if (!found)
      why = "the faces have different annunciators";
  }
  for (bit = 0; !why && bit < NP_FACE_MAX_SEGMENTS; bit++)
    if (a->has_seg[bit] != b->has_seg[bit])
      why = "the faces have different segments";
  if (!why && a->sign_segment != b->sign_segment)
    why = "the faces have different signs";
  if (!why && a->switches != b->switches)
    why = "the faces have different numbers of switches";
  for (i = 0; !why && i < a->switches; i++) {
    int j = switch_index(b, a->sw_number[i]);
    int p;
    if (j < 0 || a->sw_positions[i] != b->sw_positions[j] || a->sw_default[i] != b->sw_default[j])
      why = "the faces have different switches";
    /* The twin faces lay their labels out differently (portrait beside the
     * switch, landscape wherever its strip goes), but the same positions
     * must be reachable by their printed names in both. */
    for (p = 0; !why && p < NP_FACE_MAX_POSITIONS; p++)
      if (a->swl[i][p] != b->swl[j][p])
        why = "one face has switch labels the other lacks";
  }
  if (why && error && error_size)
    snprintf(error, error_size, "%s", why);
  return !why;
}


static bool landscape(const np_face *f) { return f->w >= f->h; }
const np_face *np_face_pick(const np_face *current, const np_face *other, int width,
                            int height) {
  if (!current || !other || width <= 0 || height <= 0 || width == height ||
      landscape(current) == landscape(other))
    return current;
  return (width > height) == landscape(current) ? current : other;
}

/* ---- resolving ------------------------------------------------------- */

typedef struct { double sx, sy, s, ox, oy; bool stretched; } xform;
static double X(const xform *t, double x) { return t->ox + x * t->sx; }
static double Y(const xform *t, double y) { return t->oy + y * t->sy; }
static np_face_box face_box(int x, int y, int w, int h) {
  np_face_box box;
  box.x = x;
  box.y = y;
  box.w = w;
  box.h = h;
  return box;
}

/* Stretched box: both edges map, so adjacent boxes stay adjacent. */
static np_face_box stretched(const xform *t, double x, double y, double w, double h) {
  int x0 = (int)lround(X(t, x)), y0 = (int)lround(Y(t, y));
  int x1 = (int)lround(X(t, x + w)), y1 = (int)lround(Y(t, y + h));
  return face_box(x0, y0, x1 - x0, y1 - y0);
}

/* A single zoom can round the two viewport dimensions in opposite directions.
 * The intervals [(width-.5)/w, (width+.5)/w] and the analogous height
 * interval must overlap for a uniform zoom of this source to be possible. */
static bool rounded_uniform_size(double w, double h, double width, double height) {
  return w > 0 && h > 0 && 2 * fabs(width * h - height * w) <= w + h;
}

static bool glyph_design_box(const np_face *f, double box[4]) {
  double x0 = 1e9, y0 = 1e9, x1 = -1e9, y1 = -1e9;
  int b;
  int i;
  for (b = 0; b < NP_FACE_MAX_SEGMENTS; b++)
    if (f->has_seg[b])
      for (i = 0; i < f->seg[b].count; i++) {
        x0 = fmin(x0, f->seg[b].x[i]);
        x1 = fmax(x1, f->seg[b].x[i]);
        y0 = fmin(y0, f->seg[b].y[i]);
        y1 = fmax(y1, f->seg[b].y[i]);
      }
  if (x1 <= x0 || y1 <= y0)
    return false;
  box[0] = x0; box[1] = y0; box[2] = x1; box[3] = y1;
  return true;
}

/* Register the signed LCD's artwork as one group. The design already fits
 * its opening. When the face stretches, preserve the scan's side margins
 * and share the remaining vertical clearance between the two edges. */
static xform lcd_xform(const np_face *f, const xform *display) {
  xform xf;
  double ink[4];
  double top, bottom;
  double ink_height;
  double height;
  double width_scale;
  double height_scale;
  double fitted;
  double slack;
  double above;
  int i;
  if (!f->anns || !glyph_design_box(f, ink))
    return *display;
  top = f->gy + ink[1], bottom = f->gy + ink[3];
  /* Allow for the deepest descender below the centre of a label box. */
  for (i = 0; i < f->anns; i++)
    bottom = fmax(bottom, f->ay[i] + f->ah[i] / 2 + 0.6 * f->asz[i]);
  ink_height = bottom - top;
  height = f->dh * display->sy;
  width_scale = display->sx;
  height_scale = 0.8 * height / ink_height;
  fitted = fmin(width_scale, height_scale);
  slack = f->dh - ink_height;
  above = fitted == width_scale && slack > 0 ? (top - f->dy) / slack : 0.5;
  memset(&xf, 0, sizeof xf);
  xf.sx = fitted;
  xf.sy = fitted;
  xf.s = fitted;
  xf.ox = X(display, f->dx + f->dw / 2) - (f->dx + f->dw / 2) * fitted;
  xf.oy = Y(display, f->dy) + above * (height - ink_height * fitted) - top * fitted;
  return xf;
}

/* The design mapped onto a raster: each axis stretches to the raster within
 * the face's aspect limits, and the face is centred in what is left. */
static bool resolve_xform(const np_face *f, double width, double height, xform *t, bool preview) {
  int limit = preview ? 1 << 24 : NP_FACE_MAX_SIZE;
  int minimum = preview ? 0 : NP_FACE_MIN_SIZE;
  double x0, y0;
  double w, h;
  if (!f || !(width > 0 && height > 0) || width < minimum || height < minimum ||
      width > limit || height > limit)
    return false;
  /* Saturn: the compact rectangle takes the place of the whole face */
  x0 = f->compact ? f->cx : 0, y0 = f->compact ? f->cy : 0;
  w = f->compact ? f->cw2 - f->collapse[0].length : f->w, h = f->compact ? f->ch2 - f->collapse[1].length : f->h;
  t->sx = width / w;
  t->sy = height / h;
  if (t->sx / t->sy > f->amax)
    t->sx = t->sy * f->amax;          /* too wide: letterbox left/right */
  else if (t->sx / t->sy < f->amin)
    t->sy = t->sx / f->amin;          /* too tall: letterbox top/bottom */
  t->stretched = t->sx != t->sy && (f->exact_stretch || (!rounded_uniform_size(w, h, width, height) &&
                 !rounded_uniform_size(f->source_width, f->source_height, width, height)));
  t->s = t->sx < t->sy ? t->sx : t->sy;
  t->ox = (width - w * t->sx) / 2 - x0 * t->sx;
  t->oy = (height - h * t->sy) / 2 - y0 * t->sy;
  return true;
}
/* The crop transform also positions artwork before bands are spliced out.
 * A validated geometry box lies entirely on one side of each band. */
static xform compact_xform(const np_face *f, const xform *base, int group, double x, double y) {
  xform t = *base;
  if (f->compact) {
    const compact_group *g = &f->groups[group];
    t.ox += g->dx * t.sx;
    t.oy += g->dy * t.sy;
    if (x + g->dx >= f->collapse[0].start + f->collapse[0].length)
      t.ox -= f->collapse[0].length * t.sx;
    if (y + g->dy >= f->collapse[1].start + f->collapse[1].length)
      t.oy -= f->collapse[1].length * t.sy;
  }
  return t;
}

static np_face_box resolved_box(const np_face *f, const xform *base, int group,
                                double x, double y, double w, double h) {
  xform t = compact_xform(f, base, group, x, y);
  return stretched(&t, x, y, w, h);
}

/* Move the anchor with the case, then use the smaller scale around it. */
static xform control_xform(const np_face *f, const xform *base, int group,
                           const stretch_anchor *anchor, double x, double y) {
  xform t = compact_xform(f, base, group, x, y);
  if (t.stretched && anchor->active) {
    x = anchor->x;
    y = anchor->y;
    if (f->compact) {
      x = anchor->compact_x - (anchor->destination_x ? f->groups[group].dx : 0);
      y = anchor->compact_y;
    }
    t.ox = X(&t, x) - x * t.s;
    t.oy = Y(&t, y) - y * t.s;
    t.sx = t.sy = t.s;
  }
  return t;
}

/* Offset from the ordinary per-axis position, in target pixels. */
static double anchor_delta(double p, double anchor, double axis_scale, double s) {
  return (anchor - p) * (axis_scale - s);
}

static void anchor_path_point(const xform *t, const point_anchor *anchor, double *x, double *y) {
  if (anchor->use_x)
    *x += anchor_delta(*x, anchor->x, t->sx, t->s) / t->sx;
  if (anchor->use_y)
    *y += anchor_delta(*y, anchor->y, t->sy, t->s) / t->sy;
}

/* Keep the path's raster transform and shared texture phase. Adjust only the
 * vertices that follow rigid neighbors. */
static void anchor_path(const face_item *it, const xform *t, np_face_path_vertex *vertices) {
  int i;
  memcpy(vertices, it->path, (size_t)it->path_count * sizeof *vertices);
  for (i = 0; i < it->path_anchor_count; i++) {
    const path_anchor_span *span = &it->path_anchors[i];
    int j;
    for (j = span->start; j < span->end; j++) {
      np_face_path_vertex *v = &vertices[j];
      anchor_path_point(t, &span->anchor, &v->x, &v->y);
      if (v->type >= NP_FACE_PATH_QUAD)
        anchor_path_point(t, &span->anchor, &v->cx, &v->cy);
      if (v->type == NP_FACE_PATH_CUBIC)
        anchor_path_point(t, &span->anchor, &v->cx1, &v->cy1);
    }
  }
}

/* Each annunciator box holds its text's ink (the PRGM and USER of the 41,
 * and the g of the Voyagers, were cut off at many ratios). Sideways a box grows about
 * its centre by the whole pixels its ink overhangs (touching boxes, G and RAD, may then
 * overlap by those pixels: the paint keeps the greater coverage, so the text shows
 * whole). Downwards every box grows by one common amount, so that boxes of one height
 * stay on one baseline. */
static void hold_annunciator_ink(const np_face *f, np_face_layout *L) {
  int grow_y;
  int i;
  for (i = 0; i < f->anns; i++) {
    np_face_box ink;
    np_face_box *b;
    double cx;
    double over_x;
    int ex;
    if (!np_face_annunciator_ink(f, L, i, &ink) || ink.w == 0)
      continue;
    b = &L->ann[i];
    cx = b->x + b->w / 2.0;
    over_x = fmax(cx - ink.x, ink.x + ink.w - cx) - b->w / 2.0;
    ex = over_x > 0 ? (int) ceil(over_x) : 0;
    b->x -= ex;
    b->w += 2 * ex;
  }
  grow_y = 0;
  for (i = 0; i < f->anns; i++) {
    np_face_box ink;
    np_face_box *b;
    double cy;
    double over_y;
    if (!np_face_annunciator_ink(f, L, i, &ink) || ink.w == 0)
      continue;
    b = &L->ann[i];
    cy = b->y + b->h / 2.0;
    over_y = fmax(cy - ink.y, ink.y + ink.h - cy) - b->h / 2.0;
    if (over_y > 0 && (int)ceil(over_y) > grow_y)
      grow_y = (int)ceil(over_y);
  }
  for (i = 0; i < f->anns; i++) {
    L->ann[i].y -= grow_y;
    L->ann[i].h += 2 * grow_y;
  }
}

/* Saturn: the annunciators of a dot matrix face, where the face has them
 * (beside or in the glass), placed like keys. Below NP_FACE_ANN_MIN_PX their
 * text, and the boxes with it, grow by one common factor about their centres,
 * as those of a digit face do; then each box grows to hold its text's ink, as
 * hold_annunciator_ink() has it. */
static void resolve_matrix_annunciators(const np_face *f, const xform *base, np_face_layout *L, bool preview) {
  double smallest = 1e9, grow = 1;
  int grow_y = 0;
  int i;
  for (i = 0; i < f->anns; i++)
    if (f->asz[i] < smallest)
      smallest = f->asz[i];
  if (f->anns && smallest * base->s < NP_FACE_ANN_MIN_PX)
    grow = NP_FACE_ANN_MIN_PX / (smallest * base->s);
  for (i = 0; i < f->anns; i++) {
    xform mapped = compact_xform(f, base, f->ann_group[i], f->ax[i], f->ay[i]);
    const xform *t = &mapped;
    np_face_box b = stretched(t, f->ax[i], f->ay[i], f->aw[i], f->ah[i]);
    double cx = X(t, f->ax[i] + f->aw[i] / 2), cy = Y(t, f->ay[i] + f->ah[i] / 2);
    int w = (int)lround(b.w * grow), h = (int)lround(b.h * grow);
    L->ann_index[i] = f->ann_index[i];
    L->ann_bold[i] = f->abold[i];
    L->ann_weight[i] = f->aweight[i];
    L->ann[i] = face_box((int) lround(cx) - w / 2 - L->display.x, (int) lround(cy) - h / 2 - L->display.y, w, h);
    L->ann_size[i] = f->asz[i] * t->s * grow;
    L->ann_yscale[i] = f->ayscale[i];
    L->ann_text[i] = f->atext[i];
  }
  if (preview) return;
  for (i = 0; i < f->anns; i++) {
    np_face_box ink;
    np_face_box *b;
    double cx, cy;
    double over_x;
    double over_y;
    int ex;
    if (!np_face_annunciator_ink_around(f, L, i, &ink) || ink.w == 0)
      continue;
    b = &L->ann[i];
    cx = b->x + b->w / 2.0, cy = b->y + b->h / 2.0;
    over_x = fmax(cx - ink.x, ink.x + ink.w - cx) - b->w / 2.0;
    over_y = fmax(cy - ink.y, ink.y + ink.h - cy) - b->h / 2.0;
    ex = over_x > 0 ? (int) ceil(over_x) : 0;
    b->x -= ex;
    b->w += 2 * ex;
    if (over_y > 0 && (int)ceil(over_y) > grow_y)
      grow_y = (int)ceil(over_y);
  }
  for (i = 0; i < f->anns; i++) {
    L->ann[i].y -= grow_y;
    L->ann[i].h += 2 * grow_y;
  }
}

static bool resolve(const np_face *f, double width, double height, np_face_layout *L, bool preview) {
  np_face_printhead head;
  xform t;
  xform display;
  int cw, ch;
  double cx, cy;
  int gx, gy;
  double ann_x, ann_y, lcd_scale;
  int span;
  double grow, smallest, centre[NP_FACE_MAX_ANN];
  size_t path_vertices;
  np_face_path_vertex *vertices;
  int i;
  int j_22;
  int b_23;
  size_t i_24;
  size_t i_25;
  if (!L)
    return false;
  memset(L, 0, sizeof *L);
  
  if (!resolve_xform(f, width, height, &t, preview))
    return false;
  L->width = (int)ceil(width);
  L->compact = f->compact;
  L->height = (int)ceil(height);
  L->sx = t.sx; L->sy = t.sy; L->s = t.s; L->ox = t.ox; L->oy = t.oy;
  L->overlay_scale = t.s * (f->overlay_scale ? f->overlay_scale : 1);
  L->artwork = f->artwork;
  L->background = f->artwork || f->background ? f->background : 0xff000000u;
  if (f->compact) {
    L->compact_clip = stretched(&t, f->cx, f->cy,
                                f->cw2 - f->collapse[0].length, f->ch2 - f->collapse[1].length);
    L->seam_x = (int)lround(X(&t, f->collapse[0].start));
    L->seam_y = (int)lround(Y(&t, f->collapse[1].start));
    L->cut_x = f->collapse[0].length * t.sx;
    L->cut_y = f->collapse[1].length * t.sy;
  }
  L->key_count = f->keys;
  for (i = 0; i < f->keys; i++) {
    int group;
    const stretch_anchor *anchor;
    xform key;
    const double *shade;
    L->key_code[i] = f->key_code[i];
    group = f->key_group[i];
    anchor = &f->key_stretch[i];
    key = control_xform(f, &t, group, anchor, f->kx[i], f->ky[i]);
    L->key[i] = stretched(&key, f->kx[i], f->ky[i], f->kw[i], f->kh[i]);
    shade = f->key_cover[i];
    if (shade[2]) {
      xform box = control_xform(f, &t, group, anchor, shade[0], shade[1]);
      /* Rounded artwork still covers fractions of the edge pixels. */
      int x0 = (int)floor(X(&box, shade[0])), y0 = (int)floor(Y(&box, shade[1]));
      int x1 = (int)ceil(X(&box, shade[0] + shade[2])), y1 = (int)ceil(Y(&box, shade[1] + shade[3]));
      /* The classic painter shades a one-pixel margin around the whole well. */
      if (x0 > 0) --x0;
      if (y0 > 0) --y0;
      if (x1 < width) ++x1;
      if (y1 < height) ++y1;
      L->key_cover[i] = face_box(x0, y0, x1 - x0, y1 - y0);
    }
  }
  display = compact_xform(f, &t, f->display_group, f->dx, f->dy);
  L->display = stretched(&display, f->dx, f->dy, f->dw, f->dh);
  if (f->cols && f->amin == 0) {
    /* The glass stretches, but matrix characters keep their proportions. */
    int w = (int)lround(f->dw * t.s), h = (int)lround(f->dh * t.s);
    if (w > L->display.w) w = L->display.w;
    if (h > L->display.h) h = L->display.h;
    L->dm_matrix = face_box(L->display.x + (L->display.w - w) / 2, L->display.y + (L->display.h - h) / 2, w, h);
  }
  if (f->magnify_bottom && f->magnify_stretch.active && t.stretched) {
    double ax = f->magnify_stretch.x, ay = f->magnify_stretch.y;
    int x0 = (int)lround(X(&display, ax) + (f->magnify_left - ax) * t.s);
    int y0 = (int)lround(Y(&display, ay) + (f->magnify_top - ay) * t.s);
    L->magnified_glass = face_box(x0, y0, (int) lround(X(&display, ax) + (f->magnify_right - ax) * t.s) - x0, (int) lround(Y(&display, ay) + (f->magnify_bottom - ay) * t.s) - y0);
  } else if (f->magnify_bottom)
    L->magnified_glass = resolved_box(f, &t, f->display_group, f->magnify_left, f->magnify_top,
                                   f->magnify_right - f->magnify_left,
                                   f->magnify_bottom - f->magnify_top);
  L->has_paper = f->has_paper;
  L->paper_after_print = f->paper_after_print;
  if (f->has_paper) {
    L->paper = resolved_box(f, &t, 0, f->px, f->py, f->pw, f->ph);
    /* Compact may crop the top of the paper (a Topcat's). The paper is the part that shows:
       it keeps its bottom, the print line, and the printer and the paper renderer stay in view. */
    if (f->compact) {
      np_face_box v = L->compact_clip;
      int x0 = L->paper.x > v.x ? L->paper.x : v.x, y0 = L->paper.y > v.y ? L->paper.y : v.y;
      int x1 = L->paper.x + L->paper.w < v.x + v.w ? L->paper.x + L->paper.w : v.x + v.w;
      int y1 = L->paper.y + L->paper.h < v.y + v.h ? L->paper.y + L->paper.h : v.y + v.h;
      L->paper = face_box(x0, y0, x1 > x0 ? x1 - x0 : 0, y1 > y0 ? y1 - y0 : 0);
    }
  }
  if (f->head.present) {
    double ax = X(&t, f->head.ax), ay = Y(&t, f->head.ay);
    int left = (int)floor(ax + (f->head.x - f->head.ax) * t.s);
    int top = (int)floor(ay + (f->head.y - f->head.ay) * t.s);
    int right = (int)ceil(ax + (f->head.x + f->head.w - f->head.ax) * t.s);
    int bottom = (int)ceil(ay + (f->head.y + f->head.h - f->head.ay) * t.s);
    int ink_x = (int)lround(ax);
    int travel = (int)lround(X(&t, f->head.ax + f->head.travel)) - ink_x;
    double ink = ay + (f->head.ink - f->head.ay) * t.s;
    int x;
    int r;
    int b;
    memset(&head, 0, sizeof head);
    head.tile.x = left;
    head.tile.y = top;
    head.tile.w = right - left;
    head.tile.h = bottom - top;
    head.ink_x = ink_x;
    head.travel = travel;
    head.ink_bottom = ink;
    head.pitch = f->head.travel * t.s / 168.0;
    head.first = f->head.first;
    head.end = f->head.end;
    L->printhead = head;
    x = left < L->paper.x ? left : L->paper.x;
    r = right + travel > L->paper.x + L->paper.w ? right + travel : L->paper.x + L->paper.w;
    b = bottom > ink ? bottom : (int) ceil(ink);
    L->printhead.cover = face_box(x, L->paper.y, r - x, b - L->paper.y);
  }
  L->has_paper_button = f->has_paper_button;
  L->paper_button_key = f->paper_button_key;
  if (L->paper_button_key)
    L->paper_button = L->key[L->paper_button_key - 1];
  else if (f->has_paper_button)
    L->paper_button = resolved_box(f, &t, 0, f->pbx, f->pby, f->pbw, f->pbh);
  L->lcd_bg = f->lcd_bg;
  L->lcd_fg = f->lcd_fg;
  /* The digit block keeps its proportions (it is text-like): uniform cells,
   * centred where the design block's centre maps. */
  L->digit_count = f->digits;
  L->cell_w = f->cw;
  L->cell_h = f->ch;
  /* Round cells down so the block never outgrows the stretched glass. */
  cw = (int) floor(f->cw * t.s + 1e-9), ch = (int) floor(f->ch * t.s + 1e-9);
  if (!preview && f->digits && (cw < 2 || ch < 2))
    return false;
  cx = X(&display, f->gx + f->digits * f->cw / 2), cy = Y(&display, f->gy + f->ch / 2);
  gx = (int) lround(cx - f->digits * cw / 2.0), gy = (int) lround(cy - ch / 2.0);
  if (gx < L->display.x) gx = L->display.x;
  if (gy < L->display.y) gy = L->display.y;
  ann_x = gx, ann_y = gy, lcd_scale = t.s;
  span = (f->digits - 1) * cw;
  if (f->sign_segment && f->digits > 1) {
    /* Round the advance across the full row, then spread the quantization
     * between cells. The chart's pixel bounds leave the ink at its exact
     * uniform scale, and the labels use the same fractional origin. */
    xform lcd = lcd_xform(f, &display);
    double pitch, cell_height;
    lcd_scale = lcd.s;
    pitch = f->cw * lcd_scale, cell_height = f->ch * lcd_scale;
    ann_x = X(&lcd, f->gx);
    ann_y = Y(&lcd, f->gy);
    gx = (int)floor(ann_x);
    gy = (int)floor(ann_y);
    cw = (int)ceil(ann_x + pitch) - gx;
    ch = (int)ceil(ann_y + cell_height) - gy;
    L->cell_w = cw / lcd_scale;
    L->cell_h = ch / lcd_scale;
    L->cell_x0 = (gx - ann_x) / lcd_scale;
    L->cell_y0 = (gy - ann_y) / lcd_scale;
    span = L->digit_span = (int)lround((f->digits - 1) * pitch);
    L->digit_pitch = span / (f->digits - 1);
  }
  L->digits = face_box(gx, gy, cw, ch);
  if (!preview && f->digits && (gx + span + cw > L->display.x + L->display.w ||
                    gy + ch > L->display.y + L->display.h))
    return false;
  /* Annunciators keep their place relative to the digits. Below
   * NP_FACE_ANN_MIN_PX their text, and the boxes with it, grow by one common
   * factor (unreadable at small sizes), so boxes of one
   * height stay on one baseline. Boxes that touch (the 15C's G and RAD read
   * GRAD) grow together about their group's centre, others about their own,
   * and no further than keeps 2 design pixels between neighbours. Grown boxes stay
   * inside the glass. */
  L->ann_count = f->anns;
  grow = 1e9, smallest = 1e9;
#define SAME_LINE(i, j) (f->ay[j] < f->ay[i] + f->ah[i] && f->ay[i] < f->ay[j] + f->ah[j])
  for (i = 0; i < f->anns; i++) {
    double lo = f->ax[i], hi = f->ax[i] + f->aw[i];
    bool more;
    for (more = true; more;) {   /* extend over touching neighbours */
      int j;
      more = false;
      for (j = 0; j < f->anns; j++)
        if (j != i && SAME_LINE(i, j) &&
            ((fabs(f->ax[j] + f->aw[j] - lo) < 1 && f->ax[j] < lo) ||
             (fabs(f->ax[j] - hi) < 1 && f->ax[j] + f->aw[j] > hi))) {
          lo = fmin(lo, f->ax[j]);
          hi = fmax(hi, f->ax[j] + f->aw[j]);
          more = true;
        }
    }
    centre[i] = (lo + hi) / 2;
    if (f->asz[i] < smallest) smallest = f->asz[i];
  }
  for (i = 0; i < f->anns; i++)
    for (j_22 = 0; j_22 < f->anns; j_22++)
      if (j_22 != i && SAME_LINE(i, j_22) && f->ax[j_22] >= f->ax[i] + f->aw[i] + 1) {
        /* The gap between i's right edge and j's left edge, centre[j] -
         * centre[i] - k * grow, keeps at least 2 design pixels (less if the
         * face drew less). */
        double k = (f->ax[i] + f->aw[i] - centre[i]) - (f->ax[j_22] - centre[j_22]);
        double keep = fmin(2, f->ax[j_22] - f->ax[i] - f->aw[i]);
        if (k > 0 && (centre[j_22] - centre[i] - keep) / k < grow)
          grow = (centre[j_22] - centre[i] - keep) / k;
      }
#undef SAME_LINE
  if (f->anns) {
    double want = smallest * lcd_scale < NP_FACE_ANN_MIN_PX ? NP_FACE_ANN_MIN_PX / (smallest * lcd_scale) : 1;
    grow = fmax(1, fmin(grow, want));
  }
  for (i = 0; i < f->anns; i++) {
    double size = f->asz[i] * lcd_scale;
    double w = f->aw[i] * lcd_scale * grow, h = f->ah[i] * lcd_scale * grow;
    double ax = ann_x + (centre[i] - f->gx + (f->ax[i] - centre[i]) * grow) * lcd_scale;
    double ay = ann_y + (f->ay[i] + f->ah[i] / 2 - f->gy) * lcd_scale - h / 2;
    int x0, y0;
    int x1, y1;
    if (ay + h > L->display.y + L->display.h)
      ay = L->display.y + L->display.h - h;
    if (ax < L->display.x)
      ax = L->display.x;
    if (ax + w > L->display.x + L->display.w)
      ax = L->display.x + L->display.w - w;
    x0 = (int) lround(ax), y0 = (int) lround(ay);
    x1 = (int) lround(ax + w), y1 = (int) lround(ay + h);
    L->ann_index[i] = f->ann_index[i];
    L->ann_bold[i] = f->abold[i];
    L->ann_weight[i] = f->aweight[i];
    L->ann[i] = face_box(x0 - L->display.x, y0 - L->display.y, x1 - x0, y1 - y0);
    L->ann_size[i] = size * grow;
    L->ann_yscale[i] = f->ayscale[i];
    L->ann_text[i] = f->atext[i];
  }
  /* Each box holds its text's ink: hold_annunciator_ink. */
  if (!preview) hold_annunciator_ink(f, L);
  /* Saturn: a dot matrix face has no digit block. Its annunciators are placed like
   * keys, where the face has them, beside or in the glass, in place of the above. */
  if (!f->digits)
    resolve_matrix_annunciators(f, &t, L, preview);
  for (b_23 = 0; b_23 < NP_FACE_MAX_SEGMENTS; b_23++)
    L->segment[b_23] = f->has_seg[b_23] ? &f->seg[b_23] : NULL;
  L->sign_segment = f->sign_segment;
  L->switch_count = f->switches;
  for (i = 0; i < f->switches; i++) {
    const stretch_anchor *anchor;
    xform control;
    xform area;
    int p;
    L->switch_number[i] = f->sw_number[i];
    anchor = &f->switch_stretch[i];
    control = control_xform(f, &t, 0, anchor, f->swx[i], f->swy[i]);
    area = control_xform(f, &t, 0, anchor, f->sax[i], f->say[i]);
    L->switch_box[i] = stretched(&control, f->swx[i], f->swy[i], f->sww[i], f->swh[i]);
    L->switch_area[i] = stretched(&area, f->sax[i], f->say[i], f->saw[i], f->sah[i]);
    L->switch_positions[i] = f->sw_positions[i];
    L->switch_default[i] = f->sw_default[i];
    for (p = 0; p < NP_FACE_MAX_POSITIONS; p++) {
      L->switch_has_label[i][p] = f->swl[i][p];
      if (f->swl[i][p]) {
        xform label = control_xform(f, &t, 0, &f->switch_label_stretch[i][p],
                                    f->swlx[i][p], f->swly[i][p]);
        L->switch_label[i][p] = stretched(&label, f->swlx[i][p], f->swly[i][p],
                                        f->swlw[i][p], f->swlh[i][p]);
      }
    }
    L->position[f->sw_number[i]] = f->sw_default[i];
  }
  L->draw = f->item_count ? calloc(f->item_count, sizeof *L->draw) : NULL;
  if (f->item_count && !L->draw) {
    memset(L, 0, sizeof *L);
    return false;
  }
  path_vertices = 0;
  if (t.stretched)
    for (i_24 = 0; i_24 < f->item_count; i_24++)
      if (f->items[i_24].path_anchor_count)
        path_vertices += f->items[i_24].path_count;
  vertices = NULL;
  if (path_vertices) {
    vertices = calloc(path_vertices, sizeof *vertices);
    if (!vertices) {
      np_face_layout_free(L);
      return false;
    }
    L->stretch_path_memory = vertices;
  }
  for (i_25 = 0; i_25 < f->item_count; i_25++) {
    const face_item *it = &f->items[i_25];
    const compact_group *g = &f->groups[f->compact ? it->compact_group : 0];
    np_face_draw *d;
    xform item;
    double dx, dy;
    bool grouped;
    bool uniform;
    double ux, uy;
    if (g->hide)
      continue;
    d = &L->draw[L->draw_count++];
    item = t;
    item.ox += g->dx * t.sx;
    item.oy += g->dy * t.sy;
    dx = 0, dy = 0;
    if (it->when_key && it->key_state) {
      int k = key_index(f, it->key);
      bool anchored = t.stretched && f->key_stretch[k].active;
      dx = f->key_travel[k].dx * (anchored ? t.s : t.sx);
      dy = f->key_travel[k].dy * (anchored ? t.s : t.sy);
    }
    d->kind = it->kind;
    d->source_line = it->source_line;
    d->gradient = it->gradient;
    d->horizontal = it->horizontal;
    d->texture = it->texture;
    if (d->texture.item_phase)
      d->texture.seed ^= ((uint32_t)i_25 + 1u) * 0x9e3779b1u;
    if (d->texture.adaptive_height || d->texture.fade_height) {
      np_face_box bounds = f->compact ? L->compact_clip : stretched(&t, 0, 0, f->w, f->h);
      if (d->texture.adaptive_height)
        d->texture.adaptive_height = bounds.h > 0 ? bounds.h : 1;
      if (d->texture.fade_height && bounds.h < d->texture.fade_height) {
        /* Fixed-point smoothstep of rendered face height, shared by frame and key tiles. */
        unsigned u = 256u * (unsigned)bounds.h / (unsigned)d->texture.fade_height;
        unsigned gain = (u * u * (768u - 2u * u) + 32768u) >> 16;
        d->texture.strength = (d->texture.strength * gain + 128u) >> 8;
        d->texture.speckles = (d->texture.speckles * gain + 128u) >> 8;
      }
      d->texture.origin_x = bounds.x;
      d->texture.origin_y = bounds.y;
    }
    d->fill = it->fill; d->fill2 = it->fill2; d->stroke = it->stroke;
    d->radius = it->radius * t.s;
    d->width = it->width * t.s;
    d->align = it->align; d->bold = it->bold; d->text = it->text;
    d->when = it->when; d->when_position = it->when_position;
    /* Keep the authored transform (and its rounding) at the natural aspect.
     * Only on a non-uniform layout do all members share the stretch anchor. */
    grouped = it->stretch.active && t.stretched;
    uniform = grouped || it->uniform;
    ux = grouped ? it->stretch.x : it->ux, uy = grouped ? it->stretch.y : it->uy;
    if (grouped && f->compact) {
      ux = it->stretch.compact_x - (it->stretch.destination_x ? g->dx : 0);
      uy = it->stretch.compact_y;
    }
    d->uniform = uniform;
    d->legend_anchor = it->kind == NP_FACE_TEXT && it->uniform;
    d->anchor_x = d->legend_anchor ? it->ux : 0;
    d->anchor_y = d->legend_anchor ? it->uy : 0;
    d->tag = it->tag;
    d->when_key = it->when_key; d->key = it->key; d->key_state = it->key_state;
#if NP_FACE_TURNS_AND_CAPS
    d->angle = it->angle;
    d->cap_count = it->cap_count;
    {
      int j;
      for (j = 0; j < it->cap_count; j++) {
        int k = key_index(f, it->cap_key[j]);
        bool anchored = t.stretched && f->key_stretch[k].active;
        d->cap_key[j] = it->cap_key[j];
        d->cap_dx[j] = f->key_travel[k].dx * (anchored ? t.s : t.sx);
        d->cap_dy[j] = f->key_travel[k].dy * (anchored ? t.s : t.sy);
      }
    }
#endif
    if (it->kind == NP_FACE_PATH) {   /* its vertices map as the clause says */
      d->path = it->path;
      if (t.stretched && it->path_anchor_count) {
        anchor_path(it, &item, vertices);
        d->path = vertices;
        vertices += it->path_count;
      }
      d->path_count = it->path_count;
      d->psx = uniform ? t.s : t.sx;
      d->psy = uniform ? t.s : t.sy;
      d->px = (uniform ? X(&item, ux) - ux * t.s : item.ox) + dx;
      d->py = (uniform ? Y(&item, uy) - uy * t.s : item.oy) + dy;
    } else if (it->kind == NP_FACE_TEXT) {
      d->x = (uniform ? X(&item, ux) + (it->x - ux) * t.s : X(&item, it->x)) + dx;
      d->y = (uniform ? Y(&item, uy) + (it->y - uy) * t.s : Y(&item, it->y)) + dy;
      d->size = it->size * t.s;
      d->yscale = it->yscale;
    } else if (uniform) {       /* about its anchor, like text */
      d->x = X(&item, ux) + (it->x - ux) * t.s + dx;
      d->y = Y(&item, uy) + (it->y - uy) * t.s + dy;
      d->w = it->w * t.s;
      d->h = it->h * t.s;
    } else {                        /* shapes and lines stretch per axis */
      d->x = X(&item, it->x) + dx;
      d->y = Y(&item, it->y) + dy;
      d->w = it->w * t.sx;
      d->h = it->h * t.sy;
      if (t.stretched && it->line_anchored) {
        const point_anchor *a = it->line_anchor;
        double ax = a[0].use_x ? anchor_delta(it->x, a[0].x, t.sx, t.s) : 0;
        double ay = a[0].use_y ? anchor_delta(it->y, a[0].y, t.sy, t.s) : 0;
        double bx = a[1].use_x ? anchor_delta(it->x + it->w, a[1].x, t.sx, t.s) : 0;
        double by = a[1].use_y ? anchor_delta(it->y + it->h, a[1].y, t.sy, t.s) : 0;
        d->x += ax;
        d->y += ay;
        d->w += bx - ax;
        d->h += by - ay;
      }
    }
  }
  return true;
}

bool np_face_colour(const np_face *face, const char *name, uint32_t *out) {
  int i;
  if (!face || !name || !out) return false;
  for (i = 0; i < face->colors; i++)
    if (!strcmp(face->color_name[i], name)) { *out = face->color_value[i]; return true; }
  return false;
}
/* A Win32 build (x87) has a second, SSE2 compilation of the resolver and the
 * painter, so that its pixels are those of every other build. */
bool np_face_resolve(const np_face *f, int width, int height, np_face_layout *L) {
#ifdef NP_FACE_WIN32_DISPATCH
  extern __typeof__(np_face_resolve) np_face_resolve_sse2;
  if (__builtin_cpu_supports("sse2"))
    return np_face_resolve_sse2(f, width, height, L);
#endif
  return resolve(f, width, height, L, false);
}

bool np_face_resolve_preview(const np_face *f, double width, double height, np_face_layout *L) {
  return resolve(f, width, height, L, true);
}

/* ---- Panamatik guise (np_face_apply_guise) ----------------------------- */

/* An item's extent in resolved pixels; a text's is its anchor. */
static void item_extent(const np_face_draw *d, double box[4]) {
  box[0] = box[1] = DBL_MAX;
  box[2] = box[3] = -DBL_MAX;
#define GUISE_POINT(px_, py_) do { double x_ = (px_), y_ = (py_); \
    box[0] = fmin(box[0], x_); box[1] = fmin(box[1], y_); box[2] = fmax(box[2], x_); box[3] = fmax(box[3], y_); } while (0)
  switch (d->kind) {
  int i;
  case NP_FACE_RECT:
  case NP_FACE_ELLIPSE:
  case NP_FACE_LINE:
    GUISE_POINT(d->x, d->y);
    GUISE_POINT(d->x + d->w, d->y + d->h);
    break;
  case NP_FACE_PATH:
    for (i = 0; i < d->path_count; i++) {
      const np_face_path_vertex *v = &d->path[i];
      GUISE_POINT(d->px + v->x * d->psx, d->py + v->y * d->psy);
      if (v->type == NP_FACE_PATH_QUAD || v->type == NP_FACE_PATH_CUBIC)
        GUISE_POINT(d->px + v->cx * d->psx, d->py + v->cy * d->psy);
      if (v->type == NP_FACE_PATH_CUBIC)
        GUISE_POINT(d->px + v->cx1 * d->psx, d->py + v->cy1 * d->psy);
    }
    break;
  default:
    GUISE_POINT(d->x, d->y);
  }
#undef GUISE_POINT
}

static bool extent_inside(const double e[4], np_face_box b, double slack) {
  return e[0] >= b.x - slack && e[1] >= b.y - slack && e[2] <= b.x + b.w + slack && e[3] <= b.y + b.h + slack;
}

static np_face_box key_area(const np_face_layout *L, int i) {
  return L->key_cover[i].w > 0 && L->key_cover[i].h > 0 ? L->key_cover[i] : L->key[i];
}

/* The keyboard: every key's cover. */
/* An item's extent with a text's ink (item_extent has its cap-height centre only): from its
   ascenders and superscripts to its descenders, about half an em either way. */
static void ink_extent(const np_face_draw *d, double e[4]) {
  item_extent(d, e);
  if (d->kind == NP_FACE_TEXT) {
    e[1] -= 0.5 * d->size;
    e[3] += 0.5 * d->size;
#if NP_FACE_TURNS_AND_CAPS
    if (d->angle)
      np_face_turn_box(d->x, d->y, d->angle, &e[0], &e[1], &e[2], &e[3]);
#endif
  }
}

/* A row-shifted guest's legend under a key (the HP-67's, between the covers): the key whose cover
   ends just above the text, the nearest across (the gold half of a pair can start left of its
   key's cover); -1 for none. A legend is a text, or a path drawn as one: anchored like a text
   ("uniform"), as the HP-67's arrows and its blue f are. */
static int legend_under(const np_face_layout *G, const np_face_draw *d) {
  double e[4];
  double cx;
  int best;
  double nearest;
  int i;
  if ((d->kind != NP_FACE_TEXT && !(d->kind == NP_FACE_PATH && d->uniform)) || d->tag == NP_FACE_TAG_FRAME ||
      d->when || d->when_key)
    return -1;
  
  item_extent(d, e);
  cx = (e[0] + e[2]) / 2;
  best = -1;
  nearest = DBL_MAX;
  for (i = 0; i < G->key_count; i++) {
    np_face_box b = key_area(G, i);
    double below = e[1] - (b.y + b.h);
    double across = cx < b.x ? b.x - cx : cx > b.x + b.w ? cx - (b.x + b.w) : 0;
    if (below < -2 || below > 0.25 * b.h || e[3] - e[1] > 0.35 * b.h || across > 0.5 * b.w)
      continue;
    if (below + across < nearest) {
      nearest = below + across;
      best = i;
    }
  }
  return best;
}

static np_face_box keyboard(const np_face_layout *L) {
  double x0 = DBL_MAX, y0 = DBL_MAX, x1 = -DBL_MAX, y1 = -DBL_MAX;
  int i;
  for (i = 0; i < L->key_count; i++) {
    np_face_box b = key_area(L, i);
    x0 = fmin(x0, b.x);
    y0 = fmin(y0, b.y);
    x1 = fmax(x1, b.x + b.w);
    y1 = fmax(y1, b.y + b.h);
  }
  return face_box((int) x0, (int) y0, (int) (x1 - x0), (int) (y1 - y0));
}

/* The cover (by layout key index) an item lies in; KEYBOARD_LEGEND for a legend across keys
   (the CLEAR bracket): low, in the keyboard, on no cover; -1 for anything else. */
enum { KEYBOARD_LEGEND = NP_FACE_MAX_KEYS };
/* On a slide switch: its box, the area it repaints, or a position's printed label. */
static bool on_switch(const np_face_layout *L, const double e[4]) {
  int k;
  for (k = 0; k < L->switch_count; k++) {
    int number = L->switch_number[k];
    int p;
    if (extent_inside(e, L->switch_box[k], 2) || extent_inside(e, L->switch_area[k], 2))
      return true;
    for (p = 0; number >= 0 && number < NP_FACE_MAX_SWITCHES && p < NP_FACE_MAX_POSITIONS; p++)
      if (L->switch_has_label[number][p] && extent_inside(e, L->switch_label[number][p], 2))
        return true;
  }
  return false;
}

static int item_key(const np_face_layout *L, np_face_box board, const np_face_draw *d) {
  double e[4];
  /* Shapes get a pixel and a half for rounding at a cover's edge. A text goes by its ink, which
     is all inside its key's cover: a legend between two keys has its cap-height centre inside the
     next cover on a small window, whose covers round outwards (the 67's b and d, 4 design units
     over its second row). */
  int i;
  ink_extent(d, e);
  for (i = 0; i < L->key_count; i++)
    if (extent_inside(e, key_area(L, i), d->kind == NP_FACE_TEXT ? 0.5 : 1.5))
      return i;
  item_extent(d, e);
  if (on_switch(L, e))   /* a landscape keyboard reaches up to the switches: theirs stay */
    return -1;
  if ((d->tag == NP_FACE_TAG_NONE || d->tag == NP_FACE_TAG_LEGEND) && extent_inside(e, board, 1) &&
      e[3] - e[1] < 0.35 * key_area(L, 0).h)
    return KEYBOARD_LEGEND;
  return -1;
}

/* item_key for item k of L, with a legend's runs together: a run on no key and
   not in the keyboard (the 1 of the 37E's 1/x, the superscript x of its y^x, raised above the
   others, past the top row's covers on a large window) goes where another run of its legend,
   sharing its "uniform" anchor, goes: on its key, else with the keyboard's legends. */
static int legend_key(const np_face_layout *L, np_face_box board, size_t k) {
  const np_face_draw *d = &L->draw[k];
  int key = item_key(L, board, d);
  size_t m;
  if (key >= 0 || !d->legend_anchor)
    return key;
  for (m = 0; m < L->draw_count; m++) {
    const np_face_draw *o = &L->draw[m];
    int other;
    if (m == k || !o->legend_anchor || o->anchor_x != d->anchor_x || o->anchor_y != d->anchor_y ||
        o->when != d->when || o->when_position != d->when_position || o->when_key != d->when_key ||
        o->key != d->key || o->key_state != d->key_state)
      continue;
    other = item_key(L, board, o);
    if (other >= 0 && (key < 0 || other != KEYBOARD_LEGEND))
      key = other;
    if (key >= 0 && key != KEYBOARD_LEGEND)
      break;
  }
  return key;
}

/* An untagged item right of the display frame and within its height, on no key or switch. */
static bool beside_display(const np_face_layout *L, np_face_box board, const np_face_draw *d, const double frame[4]) {
  double e[4];
  item_extent(d, e);
  return d->tag == NP_FACE_TAG_NONE && e[1] >= frame[1] - 2 && e[3] <= frame[3] + 2 && e[0] >= frame[2] - 1 &&
         item_key(L, board, d) < 0;
}

static int NP_FACE_CDECL compare_span(const void *a, const void *b) {
  double x = ((const double *)a)[0], y = ((const double *)b)[0];
  return (x > y) - (x < y);
}

/* A guest item moved from its key (from) to the host's (to): positions per axis, sizes by the
 * smaller scale, so a legend keeps its proportions. */
static np_face_draw fit_item(np_face_draw d, np_face_box from, np_face_box to) {
  double sx = (double)to.w / from.w, sy = (double)to.h / from.h, s = fmin(sx, sy);
  double ox = to.x - from.x * sx, oy = to.y - from.y * sy;
  if (d.kind == NP_FACE_TEXT) {
    d.x = ox + d.x * sx;
    d.y = oy + d.y * sy;
    d.size *= s;
  } else if (d.kind == NP_FACE_PATH) {
    d.px = ox + d.px * sx;
    d.py = oy + d.py * sy;
    d.psx *= sx;
    d.psy *= sy;
  } else {
    d.x = ox + d.x * sx;
    d.y = oy + d.y * sy;
    d.w *= sx;
    d.h *= sy;
    d.radius *= s;
  }
  d.width *= s;
#if NP_FACE_TURNS_AND_CAPS
  {
    int i;
    for (i = 0; i < d.cap_count; i++) {
      d.cap_dx[i] *= sx;
      d.cap_dy[i] *= sy;
    }
  }
#endif
  return d;
}

/* The label under the keys: its em size, and its least distance from the legends above it, as
   parts of the room between the covers and the nameplate. */
#define LABEL_SIZE 0.34
#define LABEL_GAP 0.04
bool np_face_apply_guise(const np_face_guise *g, np_face_layout *L) {
  double keys_bottom, left, right;
  double plate, caps;
  bool nameplate;
  const char *label;
  bool under;
  np_face_box band;
  np_face_box board = keyboard(L), guest_board = {0};
  double emblem_top, emblem_bottom;
  double frame[4] = {DBL_MAX, DBL_MAX, -DBL_MAX, -DBL_MAX};
  bool column;
  double script_from, script_to, badge;
  np_face_layout G = {0};
  int guest_key[NP_FACE_MAX_KEYS];
  size_t guests, vertices;
  int *guest_to;
  bool *beneath;
  np_face_draw letter_style = {0};
  size_t letters;
  int top_row;
  double letter_y[NP_FACE_MAX_KEYS];
  double row_y;
  size_t label_copy;
  size_t bytes;
  size_t most;
  np_face_draw *draw;
  int *under_key;
  np_face_path_vertex *memory;
  size_t n, used;
  bool placed;
  uint32_t ink;
  int i_33;
  size_t i_34;
  int i_35;
  size_t i_36;
  size_t i_37;
  int i_38;
  size_t k_39;
  int i_40;
  size_t k_41;
  size_t k_42;
  int i_43;
  size_t i_44;
  size_t k_45;
  int i_46;
  if (!g || !L || L->key_count < 1)
    return false;
  /* Under the keys: from the bottom of the lowest cover to the nameplate (the first frame item
     below the keys), across the keyboard. */
  keys_bottom = 0, left = DBL_MAX, right = -DBL_MAX;
  for (i_33 = 0; i_33 < L->key_count; i_33++) {
    np_face_box b = key_area(L, i_33);
    keys_bottom = fmax(keys_bottom, b.y + b.h);
    left = fmin(left, b.x);
    right = fmax(right, b.x + b.w);
  }
  plate = DBL_MAX, caps = 0;
  for (i_34 = 0; i_34 < L->draw_count; i_34++) {
    double e[4];
    item_extent(&L->draw[i_34], e);
    if (L->draw[i_34].tag == NP_FACE_TAG_FRAME && e[1] >= keys_bottom - 1)
      plate = fmin(plate, e[1]);
  }
  nameplate = plate < DBL_MAX;   /* the Woodstock faces tag theirs; the Spice faces have no room */
  if (!nameplate)
    plate = keys_bottom;
  for (i_35 = 0; i_35 < L->key_count; i_35++)
    caps = fmax(caps, L->key[i_35].y + L->key[i_35].h);
  label = g->label && *g->label && g->label_font ? g->label : NULL;
  /* Only on an upright face: a landscape one has the name beside the display. */
  under = nameplate && plate - keys_bottom >= 0.03 * L->height && L->height > L->width;
  /* Below the bottom row's caps (an emblem may reach up beside their legends), on no cover. */
  band.x = (int) floor(left);
  band.y = (int) ceil(caps);
  band.w = (int) ceil(right - left);
  band.h = (int) floor(plate - caps);
  
  emblem_top = DBL_MAX, emblem_bottom = -DBL_MAX;
  /* Beside the display, when there is no room under the keys (the landscape Woodstock faces): the
     column between the display frame and the badge, where the 25C and 29C have their Continuous
     Memory script. The untagged items there, in clusters along x: the last is the badge, any
     before it the script. */
  
  for (i_36 = 0; i_36 < L->draw_count; i_36++)
    if (L->draw[i_36].tag == NP_FACE_TAG_DISPLAY_FRAME) {
      double e[4];
      item_extent(&L->draw[i_36], e);
      frame[0] = fmin(frame[0], e[0]);
      frame[1] = fmin(frame[1], e[1]);
      frame[2] = fmax(frame[2], e[2]);
      frame[3] = fmax(frame[3], e[3]);
    }
  if (L->display.w > 0 && L->display.h > 0)   /* the glass and its bezel, where no tag says so: */
    for (i_37 = 0; i_37 < L->draw_count; i_37++) {   /* what holds the display, about its height */
      double e[4];
      item_extent(&L->draw[i_37], e);
      if (L->draw[i_37].kind == NP_FACE_TEXT || e[0] > L->display.x + 1 || e[1] > L->display.y + 1 ||
          e[2] < L->display.x + L->display.w - 1 || e[3] < L->display.y + L->display.h - 1 ||
          e[3] - e[1] > 2 * L->display.h || e[2] - e[0] > 0.9 * L->width)
        continue;
      frame[0] = fmin(frame[0], e[0]);
      frame[1] = fmin(frame[1], e[1]);
      frame[2] = fmax(frame[2], e[2]);
      frame[3] = fmax(frame[3], e[3]);
    }
  column = false;
  script_from = DBL_MAX, script_to = -DBL_MAX, badge = L->width;
  if (label && !under && frame[0] <= frame[2]) {
    size_t spans;
    double from, to, gap;
    size_t i;
    double (*span)[2] = L->draw_count ? malloc(L->draw_count * sizeof *span) : NULL;
    spans = 0;
    for (i = 0; span && i < L->draw_count; i++) {
      double e[4];
      item_extent(&L->draw[i], e);
      if (beside_display(L, board, &L->draw[i], frame))
        span[spans][0] = e[0], span[spans++][1] = e[2];
    }
    if (spans)
      qsort(span, spans, sizeof *span, compare_span);
    from = DBL_MAX, to = -DBL_MAX, gap = 0.012 * L->width;
    for (i = 0; i <= spans; i++) {
      if (i < spans && from != DBL_MAX && span[i][0] <= to + gap) {
        to = fmax(to, span[i][1]);
        continue;
      }
      if (i < spans && from != DBL_MAX) {   /* a cluster with another after it: the script */
        script_from = fmin(script_from, from);
        script_to = fmax(script_to, to);
      }
      if (i < spans) {
        from = span[i][0];
        to = span[i][1];
      }
    }
    free(span);
    if (from != DBL_MAX)
      badge = from;
    column = badge - frame[2] >= 0.1 * L->width;
  }

  
  
  for (i_38 = 0; i_38 < L->key_count; i_38++)
    guest_key[i_38] = -1;
  if (g->guest) {
    int w = (int)lround(np_face_design_width(g->guest) * L->s), h = (int)lround(np_face_design_height(g->guest) * L->s);
    int i_28;
    int j;
    if (w < NP_FACE_MIN_SIZE || h < NP_FACE_MIN_SIZE) {
      w = np_face_design_width(g->guest);
      h = np_face_design_height(g->guest);
    }
    if (!np_face_resolve(g->guest, w, h, &G))
      return false;
    for (i_28 = 0; i_28 < L->key_count; i_28++)
      for (j = 0; j < G.key_count; j++)
        if (G.key_code[j] == L->key_code[i_28] + 10 * g->row_shift && G.key[j].w > 0 && G.key[j].h > 0)
          guest_key[i_28] = j;
    guest_board = keyboard(&G);
    if (g->row_shift) {               /* the guest's keyboard is the rows the host's keys take */
      double x0 = DBL_MAX, y0 = DBL_MAX, x1 = -DBL_MAX, y1 = -DBL_MAX;
      int i;
      for (i = 0; i < L->key_count; i++)
        if (guest_key[i] >= 0) {
          np_face_box b = key_area(&G, guest_key[i]);
          x0 = fmin(x0, b.x);
          y0 = fmin(y0, b.y);
          x1 = fmax(x1, b.x + b.w);
          y1 = fmax(y1, b.y + b.h);
        }
      if (x0 < x1)
        guest_board = face_box((int) x0, (int) y0, (int) (x1 - x0), (int) (y1 - y0));
    }
  }
  /* The guest's items, by the host key they go to. */
  guests = 0, vertices = 0;
  guest_to = G.draw_count ? malloc(G.draw_count * sizeof * guest_to) : NULL;
  beneath = G.draw_count ? calloc(G.draw_count, sizeof * beneath) : NULL;   /* a legend under its key */
  if (G.draw_count && (!guest_to || !beneath)) {
    free(guest_to);
    free(beneath);
    np_face_layout_free(&G);
    return false;
  }
  /* With a row shift, the style of the letters above the host's top row: a legend under the
     guest's first top-row key (the 67's "a"). */
  
  for (k_39 = 0; k_39 < G.draw_count; k_39++) {
    int j = legend_key(&G, guest_board, k_39);
    int i;
    if (g->row_shift && (j < 0 || j == KEYBOARD_LEGEND)) {
      /* Under a key: with it (gone with the guest's top row); else not shown. */
      j = legend_under(&G, &G.draw[k_39]);
      beneath[k_39] = j >= 0;
      if (j >= 0 && G.key_code[j] == 11 && !letter_style.text && G.draw[k_39].kind == NP_FACE_TEXT &&
          G.draw[k_39].bold == NP_FACE_REGULAR)
        letter_style = G.draw[k_39];
    }
    guest_to[k_39] = j == KEYBOARD_LEGEND ? KEYBOARD_LEGEND : -1;
    if (j == KEYBOARD_LEGEND) {
      guests++;
      vertices += G.draw[k_39].kind == NP_FACE_PATH ? (size_t)G.draw[k_39].path_count : 0;
    }
    for (i = 0; j >= 0 && j < KEYBOARD_LEGEND && i < L->key_count; i++)
      if (guest_key[i] == j) {
        guest_to[k_39] = i;
        guests++;
        vertices += G.draw[k_39].kind == NP_FACE_PATH ? (size_t)G.draw[k_39].path_count : 0;
      }
  }
  /* The letters above the host's top row (row_shift): where the row's own legends above the keys
     were (their cap-height centre), else midway between each key's cover top and the key. */
  letters = g->guest && g->row_shift && g->top_letters && letter_style.text ? strlen(g->top_letters) : 0;
  top_row = INT_MAX;
  
  for (i_40 = 0; i_40 < L->key_count; i_40++) {
    np_face_box c;
    top_row = L->key_code[i_40] / 10 < top_row ? L->key_code[i_40] / 10 : top_row;
    c = key_area(L, i_40);
    letter_y[i_40] = (c.y + L->key[i_40].y) / 2.0;
  }
  for (k_41 = L->draw_count; letters && k_41-- > 0;) {   /* the first such legend wins */
    const np_face_draw *d = &L->draw[k_41];
    int i = d->kind == NP_FACE_TEXT ? item_key(L, board, d) : -1;
    double e[4];
    item_extent(d, e);
    if (i >= 0 && i < KEYBOARD_LEGEND && e[3] <= L->key[i].y + 1)
      letter_y[i] = d->y;
  }
  /* One line across the row: where the row's own legends are (the 25C has none over f and g). */
  row_y = DBL_MAX;
  for (k_42 = 0; letters && k_42 < L->draw_count; k_42++) {
    const np_face_draw *d = &L->draw[k_42];
    int i = d->kind == NP_FACE_TEXT ? item_key(L, board, d) : -1;
    double e[4];
    item_extent(d, e);
    if (i >= 0 && i < KEYBOARD_LEGEND && L->key_code[i] / 10 == top_row && e[3] <= L->key[i].y + 1)
      row_y = fmin(row_y, d->y);
  }
  for (i_43 = 0; row_y < DBL_MAX && i_43 < L->key_count; i_43++)
    if (L->key_code[i_43] / 10 == top_row)
      letter_y[i_43] = row_y;
  /* Two label lines beside the display, and the letters: the vertex memory carries their text. */
  label_copy = label && column ? strlen(label) + 1 : 0;
  bytes = vertices * sizeof (np_face_path_vertex) + label_copy + 2 * letters;
  most = L->draw_count + guests + 2 + letters;
  draw = malloc(most * sizeof * draw);
  under_key = malloc(most * sizeof * under_key);   /* the host key a drawn legend is under, else -1 */
  memory = bytes ? malloc(bytes) : NULL;
  if (!draw || !under_key || (bytes && !memory)) {
    free(draw);
    free(under_key);
    free(memory);
    free(guest_to);
    free(beneath);
    np_face_layout_free(&G);
    return false;
  }
  n = 0, used = 0;
  placed = false;
  ink = 0;
  for (i_44 = 0; i_44 <= L->draw_count; i_44++) {
    bool end = i_44 == L->draw_count;
    const np_face_draw *d = end ? NULL : &L->draw[i_44];
    int key = end ? -1 : legend_key(L, board, i_44);
    bool replaced = key == KEYBOARD_LEGEND ? g->guest != NULL : key >= 0 && guest_key[key] >= 0;
    double e[4] = {0};
    bool emblem;
    if (d)
      item_extent(d, e);
    emblem = d && label && under && d->tag != NP_FACE_TAG_FRAME && key < 0 && extent_inside(e, band, 1);
    if (d && label && column && script_from <= script_to && e[0] >= script_from - 1 && e[2] <= script_to + 1 &&
        beside_display(L, board, d, frame))
      emblem = true;   /* the Continuous Memory script beside the display */
    if (emblem) {
      if (!ink && (d->kind == NP_FACE_PATH || d->kind == NP_FACE_TEXT))
        ink = d->fill;
      emblem_top = fmin(emblem_top, e[1]);
      emblem_bottom = fmax(emblem_bottom, e[3]);
    }
    if ((replaced || end) && !placed) { /* the guest's key artwork, where the host's began */
      char *letter;
      size_t k;
      int i_44;
      placed = true;
      for (k = 0; k < G.draw_count; k++) {
        np_face_draw t;
        if (guest_to[k] < 0 || beneath[k])   /* a legend under its key: over the host's items, below */
          continue;
        t = guest_to[k] == KEYBOARD_LEGEND ? fit_item(G.draw[k], guest_board, board) : fit_item(G.draw[k], G.key[guest_key[guest_to[k]]], L->key[guest_to[k]]);
        /* A key's pressed and resting art ("when key CODE 1|0", the pivot press) and its legends
           answer to the host's key: the HP-67E's are the 67's key one row down, another code. */
        if (guest_to[k] != KEYBOARD_LEGEND && (t.when_key || t.tag == NP_FACE_TAG_KEY_LEGEND ||
                                               t.tag == NP_FACE_TAG_KEY_FRONT))
          t.key = L->key_code[guest_to[k]];
#if NP_FACE_TURNS_AND_CAPS
        if (guest_to[k] != KEYBOARD_LEGEND && t.cap_count) {   /* its cap's: the host key moves it */
          t.cap_count = 1;
          t.cap_key[0] = L->key_code[guest_to[k]];
        }
#endif
        if (t.kind == NP_FACE_TEXT && !t.font)
          t.font = np_face_font_data(g->guest, t.bold, NULL);
        if (t.kind == NP_FACE_PATH) {
          memcpy(memory + used, t.path, (size_t)t.path_count * sizeof *memory);
          t.path = memory + used;
          used += (size_t)t.path_count;
        }
        under_key[n] = -1;
        draw[n++] = t;
      }
      letter = (char *) (memory + vertices) + label_copy;
      for (i_44 = 0; letters && i_44 < L->key_count; i_44++) {
        int col = L->key_code[i_44] % 10;
        np_face_box from, to;
        np_face_draw t;
        if (L->key_code[i_44] / 10 != top_row || col < 1 || (size_t)col > letters || guest_key[i_44] < 0)
          continue;
        from = G.key[guest_key[i_44]], to = L->key[i_44];
        t = letter_style;
        letter[0] = g->top_letters[col - 1];
        letter[1] = 0;
        t.text = letter;
        letter += 2;
        t.align = NP_FACE_ALIGN_CENTER;
        t.x = to.x + to.w / 2.0;
        t.y = letter_y[i_44];
        t.size *= fmin((double)to.w / from.w, (double)to.h / from.h);
        if (!t.font)
          t.font = np_face_font_data(g->guest, NP_FACE_REGULAR, NULL);
        under_key[n] = -1;
        draw[n++] = t;
      }
    }
    if (d && !replaced && !emblem) {
      under_key[n] = -1;
      draw[n++] = *d;
    }
  }
  for (k_45 = 0; k_45 < G.draw_count; k_45++)
    if (guest_to[k_45] >= 0 && guest_to[k_45] < KEYBOARD_LEGEND && beneath[k_45]) {
      np_face_draw t = fit_item(G.draw[k_45], G.key[guest_key[guest_to[k_45]]], L->key[guest_to[k_45]]);
      if (t.kind == NP_FACE_TEXT && !t.font)
        t.font = np_face_font_data(g->guest, t.bold, NULL);
      if (t.kind == NP_FACE_PATH) {   /* the guest's layout is freed below */
        memcpy(memory + used, t.path, (size_t)t.path_count * sizeof *memory);
        t.path = memory + used;
        used += (size_t)t.path_count;
      }
      under_key[n] = guest_to[k_45];
      draw[n++] = t;
    }
  free(guest_to);
  free(beneath);
  np_face_layout_free(&G);
  /* The legends under a key, fitted from the guest, go where the host has room: between the keys
     and what is under them (the next keys, the nameplate's frame), a key row's together, centred
     there when they would reach it, and smaller only when they cannot fit (the landscape
     Woodstock faces). */
  for (i_46 = 0; g->row_shift && i_46 < L->key_count; i_46++) {
    int row = L->key_code[i_46] / 10;
    bool first = true;
    double top, bottom, key_bottom, floor_y;
    double margin;
    double room;
    double f;
    double centre, middle;
    int j_29;
    int r;
    size_t k_30;
    for (j_29 = 0; j_29 < i_46; j_29++)
      first = first && L->key_code[j_29] / 10 != row;
    if (!first)
      continue;
    top = DBL_MAX, bottom = -DBL_MAX, key_bottom = -DBL_MAX, floor_y = DBL_MAX;
    for (r = i_46; r < L->key_count; r++) {
      double kb, x0, x1;
      size_t k;
      int j;
      if (L->key_code[r] / 10 != row)
        continue;
      kb = L->key[r].y + L->key[r].h, x0 = L->key[r].x, x1 = L->key[r].x + L->key[r].w;
      key_bottom = fmax(key_bottom, kb);
      for (k = 0; k < n; k++) {
        double e[4];
        item_extent(&draw[k], e);
        if (under_key[k] == r) {
          double ink[4];
          ink_extent(&draw[k], ink);
          top = fmin(top, ink[1]);
          bottom = fmax(bottom, ink[3]);
        }
        if (draw[k].tag == NP_FACE_TAG_FRAME && e[1] >= kb - 1 && e[0] < x1 && e[2] > x0)
          floor_y = fmin(floor_y, e[1]);
      }
      for (j = 0; j < L->key_count; j++)
        if (L->key[j].y >= kb && L->key[j].x < x1 && L->key[j].x + L->key[j].w > x0)
          floor_y = fmin(floor_y, L->key[j].y);
    }
    if (top > bottom || floor_y == DBL_MAX)
      continue;
    margin = 0.12 * (floor_y - key_bottom);
    if (bottom <= floor_y - margin)
      continue;
    room = floor_y - margin - (key_bottom + margin);
    f = room < bottom - top ? fmax(room, 1) / (bottom - top) : 1;
    centre = (key_bottom + floor_y) / 2, middle = (top + bottom) / 2;
    for (k_30 = 0; k_30 < n; k_30++)
      if (under_key[k_30] >= 0 && L->key_code[under_key[k_30]] / 10 == row) {
        np_face_draw *d = &draw[k_30];
        if (d->kind == NP_FACE_PATH) {   /* about its box's centre, as a text about its anchor */
          double e[4];
          double cx, cy, to;
          item_extent(d, e);
          cx = (e[0] + e[2]) / 2, cy = (e[1] + e[3]) / 2, to = centre + (cy - middle) * f;
          d->px = cx + (d->px - cx) * f;
          d->py = to + (d->py - cy) * f;
          d->psx *= f;
          d->psy *= f;
        } else {
          d->y = centre + (d->y - middle) * f;
          d->size *= f;
        }
      }
  }
  free(under_key);
  if (label) {
    np_face_draw t;
    size_t length;
    memset(&t, 0, sizeof t);
    t.kind = NP_FACE_TEXT;
    t.align = NP_FACE_ALIGN_CENTER;
    t.text = label;
    t.font = g->label_font;
    t.fill = ink ? ink : 0xffd5d0c8u;
    length = strlen(label);
    if (under) {
      /* Where the emblem was, or midway between the covers and the nameplate. */
      double top = emblem_top < emblem_bottom ? emblem_top : keys_bottom;
      double bottom = emblem_top < emblem_bottom ? emblem_bottom : plate;
      /* Clear of the legends under the bottom row's caps (the HP-67's): below their ink. */
      double legends = -DBL_MAX;
      double room;
      size_t k_31;
      for (k_31 = 0; k_31 < n; k_31++) {
        double e[4];
        item_extent(&draw[k_31], e);
        if ((draw[k_31].kind == NP_FACE_TEXT || (draw[k_31].kind == NP_FACE_PATH && draw[k_31].uniform)) &&
            draw[k_31].tag != NP_FACE_TAG_FRAME && e[1] >= caps - 1 &&
            e[3] < plate && e[0] < right && e[2] > left) {
          double ink[4];
          ink_extent(&draw[k_31], ink);
          legends = fmax(legends, ink[3]);
        }
      }
      room = plate - keys_bottom;
      if (legends > -DBL_MAX) {
        /* Down to the case under them: the first piece across the keyboard that reaches past the
           nameplate's top (the 25C's and 29C's dark strip), else the nameplate. */
        double floor_y = plate;
        size_t k;
        for (k = 0; k < n; k++) {
          double e[4];
          item_extent(&draw[k], e);
          if (draw[k].kind != NP_FACE_TEXT && e[1] > legends && e[1] < floor_y && e[3] > plate &&
              e[2] - e[0] >= 0.5 * (right - left) && e[0] < right && e[2] > left)
            floor_y = e[1];
        }
        top = legends + LABEL_GAP * room;
        bottom = floor_y - LABEL_GAP * room;
      }
      t.x = (left + right) / 2;
      t.y = (top + bottom) / 2;
      /* Its capitals (0.72 em in Heros) take at most 85% of the band. */
      t.size = fmin(fmin(room * LABEL_SIZE, (bottom - top) * 0.85 / 0.72), (right - left) * 0.85 / (0.62 * length));
    } else if (column) {
      /* Beside the display, on two lines as the script ("Panamatik" over the model's name). */
      char *copy = (char *)(memory + vertices);
      char *second;
      double cx, cy, w, h;
      strcpy(copy, label);
      second = strchr(copy, ' ');
      cx = (frame[2] + badge) / 2, cy = (frame[1] + frame[3]) / 2, w = badge - frame[2], h = frame[3] - frame[1];
      if (second) {
        size_t longest;
        np_face_draw first;
        *second++ = 0;
        longest = strlen(copy) > strlen(second) ? strlen(copy) : strlen(second);
        t.size = fmin(h * 0.2, w * 0.85 / (0.62 * longest));
        first = t;
        first.text = copy;
        first.x = cx;
        first.y = cy - 0.62 * t.size;
        draw[n++] = first;
        t.text = second;
        t.y = cy + 0.62 * t.size;
      } else {
        t.text = copy;
        t.size = fmin(h * 0.3, w * 0.85 / (0.62 * length));
        t.y = cy;
      }
      t.x = cx;
    } else if (L->switch_count >= 1) {
      /* Above the top key row, under the slide switches (the Spice faces), in their labels' ink. */
      double top = 0, bottom = board.y;
      int k;
      for (k = 0; k < L->switch_count; k++) {
        int number = L->switch_number[k];
        int p;
        top = fmax(top, L->switch_box[k].y + L->switch_box[k].h);
        for (p = 0; number >= 0 && number < NP_FACE_MAX_SWITCHES && p < NP_FACE_MAX_POSITIONS; p++)
          if (L->switch_has_label[number][p]) {
            np_face_box b = L->switch_label[number][p];
            size_t k2;
            top = fmax(top, b.y + b.h);
            for (k2 = 0; !ink && k2 < n; k2++)
              if (draw[k2].kind == NP_FACE_TEXT && draw[k2].x >= b.x && draw[k2].x <= b.x + b.w &&
                  draw[k2].y >= b.y && draw[k2].y <= b.y + b.h && (draw[k2].fill >> 24) == 0xff)
                ink = draw[k2].fill;
          }
      }
      if (bottom - top >= 0.012 * L->height) {
        t.x = (left + right) / 2;
        t.y = (top + bottom) / 2;
        t.size = fmin((bottom - top) * 0.62, (right - left) * 0.85 / (0.62 * length));
      } else if (frame[0] <= frame[2]) {
        /* No room there either (a landscape Spice face, its switches beside the keys): above the
           switches' fascia, under the display, across the switches. */
        double from = DBL_MAX, to = -DBL_MAX, fascia = DBL_MAX;
        bool clear;
        int k2;
        size_t k2_32;
        for (k2 = 0; k2 < L->switch_count; k2++) {
          np_face_box b = L->switch_box[k2];
          int number;
          int p;
          from = fmin(from, b.x);
          to = fmax(to, b.x + b.w);
          fascia = fmin(fascia, b.y);
          number = L->switch_number[k2];
          for (p = 0; number >= 0 && number < NP_FACE_MAX_SWITCHES && p < NP_FACE_MAX_POSITIONS; p++)
            if (L->switch_has_label[number][p]) {
              np_face_box c = L->switch_label[number][p];
              from = fmin(from, c.x);
              to = fmax(to, c.x + c.w);
              fascia = fmin(fascia, c.y);
            }
        }
        for (k2_32 = 0; k2_32 < n; k2_32++) {   /* a strip the switches sit in */
          double e[4];
          item_extent(&draw[k2_32], e);
          if (draw[k2_32].kind != NP_FACE_TEXT && e[1] < fascia && e[1] >= frame[3] && e[0] <= from && e[2] >= to)
            fascia = e[1];
        }
        clear = fascia - frame[3] >= 0.03 * L->height;
        for (k2 = 0; clear && k2 < L->key_count; k2++) {
          np_face_box b = key_area(L, k2);
          clear = b.x >= to || b.x + b.w <= from || b.y >= fascia || b.y + b.h <= frame[3];
        }
        if (clear) {
          t.x = (from + to) / 2;
          t.y = (frame[3] + fascia) / 2;
          t.size = fmin((fascia - frame[3]) * 0.42, (to - from) * 0.85 / (0.62 * length));
        }
      }
    }
    if (t.size > 0)
      draw[n++] = t;
  }
  free(L->draw);
  free(L->guise_memory);
  L->draw = draw;
  L->draw_count = n;
  L->guise_memory = memory;
  return true;
}

/* ---- Help > Show Keyboard Mappings ---------------------- */

static uint32_t keymap_fade(uint32_t c) {
  return (c & 0xffffffu) | (((c >> 24) * NP_FACE_KEYMAP_FADE + 127) / 255) << 24;
}

/* A key's own legend: a text, a path drawn as one, or an item tagged as one, its ink in the
   key's cover. */
#ifndef NP_FACE_EMBED
static bool keymap_legend(const np_face_layout *L, const np_face_draw *d, const bool *labelled) {
  if (d->tag == NP_FACE_TAG_FRAME || d->tag == NP_FACE_TAG_WORDMARK)
    return false;
  if (d->kind != NP_FACE_TEXT && !(d->kind == NP_FACE_PATH && d->uniform) && d->tag != NP_FACE_TAG_KEY_LEGEND)
    return false;
  int key = item_key(L, (np_face_box){0, 0, 0, 0}, d);
  return key >= 0 && key < L->key_count && labelled[key];
}

bool np_face_apply_keymap(const np_face_keymap *map, np_face_layout *L) {
  if (!map || !map->font || !L)
    return false;
  np_raster_font font = {map->font, map->font_size};
  int which[NP_FACE_MAX_KEYS];      /* the map's entry for each layout key, or -1 */
  bool labelled[NP_FACE_MAX_KEYS] = {0};
  int keys = 0;
  size_t text = 0;
  for (int i = 0; i < L->key_count; i++) {
    which[i] = -1;
    for (int j = 0; j < map->count && j < NP_FACE_MAX_KEYS; j++)
      if (map->code[j] == L->key_code[i] && map->label[j][0][0] && L->key[i].w > 0 && L->key[i].h > 0) {
        which[i] = j;
        labelled[i] = true;
        keys++;
        for (int k = 0; k < NP_FACE_KEYMAP_LABELS; k++)
          text += strnlen(map->label[j][k], NP_FACE_KEYMAP_TEXT - 1) + 1;
        break;
      }
  }
  int paper = -1;
  if (L->has_paper_button && L->paper_button.w > 0 && L->paper_button.h > 0 &&
      (!L->paper_button_key || which[L->paper_button_key - 1] < 0)) {
    for (int j = 0; j < map->count; j++) {
      if (map->code[j] != NP_KEYMAP_PAPER_ADVANCE) continue;
      paper = j;
      keys++;
      for (int k = 0; k < NP_FACE_KEYMAP_LABELS; k++)
        text += strnlen(map->label[j][k], NP_FACE_KEYMAP_TEXT - 1) + 1;
      break;
    }
  }
  if (!keys)
    return true;
  /* The names are as large on a flat key (the HP-41's top row) as on the others, as far as the
     key is tall: sized from the keys' median height. */
  int heights[NP_FACE_MAX_KEYS], hn = 0;
  for (int i = 0; i < L->key_count; i++)
    if (L->key[i].h > 0)
      heights[hn++] = L->key[i].h;
  for (int i = 1; i < hn; i++)           /* insertion sort: at most 64 */
    for (int j = i; j > 0 && heights[j - 1] > heights[j]; j--) {
      int t = heights[j];
      heights[j] = heights[j - 1];
      heights[j - 1] = t;
    }
  double typical = hn ? heights[hn / 2] : 0;
  /* Each name: a shadow, its box and its text. */
  np_face_draw *draw = malloc((L->draw_count + (size_t)keys * NP_FACE_KEYMAP_LABELS * 3) * sizeof *draw);
  char *memory = malloc(text);
  if (!draw || !memory) {
    free(draw);
    free(memory);
    return false;
  }
  size_t n = 0, used = 0;
  for (size_t i = 0; i < L->draw_count; i++) {
    np_face_draw d = L->draw[i];
    if (keymap_legend(L, &d, labelled)) {
      d.fill = keymap_fade(d.fill);
      d.fill2 = keymap_fade(d.fill2);
      if (d.stroke)
        d.stroke = keymap_fade(d.stroke);
    }
    draw[n++] = d;
  }
  for (int i = 0; i <= L->key_count; i++) {
    bool advance = i == L->key_count;
    int j = advance ? paper : which[i];
    if (j < 0) continue;
    const char (*label)[NP_FACE_KEYMAP_TEXT] = map->label[j];
    np_face_box b = advance ? L->paper_button : L->key[i];
    int count = label[1][0] ? 2 : 1;
    /* The names fill a box about half the key's height, as wide as the key allows; two side by
       side, or the first alone when two would be too small to read. */
    double size = 0, width[NP_FACE_KEYMAP_LABELS] = {0}, pad = 0, gap = 0, total = 0;
    for (;;) {
      size = fmin(fmin(0.36 * fmax(typical, b.h), 0.62 * b.h), 0.42 * b.w);
      pad = 0.3 * size;
      gap = 0.3 * size;
      total = gap * (count - 1);
      for (int k = 0; k < count; k++) {
        double w = np_raster_text_width(&font, label[k], size);
        if (w < 0)
          return free(draw), free(memory), false;
        width[k] = fmax(w + 2 * pad, 1.5 * size);   /* a square at least, as a key */
        total += width[k];
      }
      double room = 0.92 * b.w;
      if (total > room) {
        double k = room / total;
        size *= k;
        pad *= k;
        gap *= k;
        for (int j = 0; j < count; j++)
          width[j] *= k;
        total = room;
      }
      if (count == 1 || size >= 0.24 * fmin(b.h, fmax(typical, 1)))
        break;
      count = 1;
    }
    double h = 1.5 * size, x = b.x + (b.w - total) / 2, cy = b.y + b.h / 2.0;
    double line = fmax(1, 0.07 * h), drop = fmax(1, 0.08 * h);
    for (int k = 0; k < count; k++) {
      size_t length = strnlen(label[k], NP_FACE_KEYMAP_TEXT - 1);
      char *copy = memory + used;
      memcpy(copy, label[k], length);
      copy[length] = 0;
      used += length + 1;
      np_face_draw shadow = {0};
      shadow.kind = NP_FACE_RECT;
      shadow.x = x;
      shadow.y = cy - h / 2 + drop;
      shadow.w = width[k];
      shadow.h = h;
      shadow.radius = 0.22 * h;
      shadow.fill = 0x70000000u;
      shadow.tag = NP_FACE_TAG_KEY_LEGEND;
      np_face_draw box = shadow;
      box.y = cy - h / 2;
      box.fill = NP_FACE_KEYMAP_BOX;
      box.stroke = NP_FACE_KEYMAP_INK;
      box.width = line;
      np_face_draw name = {0};
      name.kind = NP_FACE_TEXT;
      name.x = x + width[k] / 2;
      name.y = cy;
      name.size = size;
      name.align = NP_FACE_ALIGN_CENTER;
      name.bold = NP_FACE_BOLD;
      name.fill = NP_FACE_KEYMAP_INK;
      name.text = copy;
      name.font = map->font;
      name.tag = NP_FACE_TAG_KEY_LEGEND;
      draw[n++] = shadow;
      draw[n++] = box;
      draw[n++] = name;
      x += width[k] + gap;
    }
  }
  free(L->draw);
  free(L->keymap_memory);
  L->draw = draw;
  L->draw_count = n;
  L->keymap_memory = memory;
  return true;
}

#endif

void np_face_layout_free(np_face_layout *L) {
  if (!L)
    return;
  free(L->draw);
  free(L->stretch_path_memory);
  free(L->overlay_memory);
  free(L->guise_memory);
  free(L->keymap_memory);
  memset(L, 0, sizeof *L);
}

#ifndef NP_FACE_EMBED
/* ---- np_app integration ---------------------------------------------- */

/* Segment chart supersampling: the chart is drawn in exact KML colours at
 * this multiple of the cell, and segment_coverage.c area-averages it to the
 * cell, giving SS*SS coverage levels without changing the display code. */
#define FACE_CHART_SS 4
static const uint8_t segment_rgb[NP_FACE_MAX_SEGMENTS][3] = {
  {255, 0, 0}, {0, 255, 0}, {0, 0, 255}, {255, 255, 0}, {255, 0, 255},
  {0, 255, 255}, {255, 128, 0}, {255, 0, 128}, {128, 0, 0}, {0, 128, 0},
  {0, 0, 128}, {128, 128, 0}, {128, 0, 128}, {0, 128, 128}, {128, 128, 255},
  {255, 128, 128}, {128, 255, 128}};

typedef struct {
  np_face_layout layout;
  const np_face *face;                          /* the face laid out */
  uint32_t *key_press_image[NP_FACE_MAX_KEYS]; /* by layout key index */
  uint32_t *switch_image[NP_FACE_MAX_SWITCHES][NP_FACE_MAX_POSITIONS]; /* by number */
  uint32_t *base, *pixels, *ann, *chart, *masks;
  int chart_w, chart_h;
  struct np_segment_coverage *coverage;
  np_face_printer printer;
} face_build;

static void build_free(face_build *b) {
  for (int i = 0; i < NP_FACE_MAX_KEYS; i++)
    free(b->key_press_image[i]);
  for (int i = 0; i < NP_FACE_MAX_SWITCHES; i++)
    for (int p = 0; p < NP_FACE_MAX_POSITIONS; p++)
      free(b->switch_image[i][p]);
  np_face_layout_free(&b->layout);
  np_paper_art_free(&b->printer);
  free(b->base); free(b->pixels); free(b->ann); free(b->chart); free(b->masks);
  np_segment_coverage_free(b->coverage);
  memset(b, 0, sizeof *b);
}

/* The lit segments' horizontal extent as a fraction of the digit cell
 * (0..1): how much of a cell one glyph can fill, so packed cells keep the
 * glyphs apart. */
/* The ink box of a digit, in design units of its cell: the bounds of every
 * segment polygon (decimal point and comma included). False when the face
 * has no segments. */

int np_hp10_compact_digits(np_face_box *cell, int count) {
  int w = (cell->w + 1) / 2, h = (cell->h + 1) / 2;
  int span = 0;
  if (count > 1)
    span = count * cell->w - w;
  else
    cell->x += (cell->w - w) / 2;
  cell->y += (cell->h - h) / 2;
  cell->w = w;
  cell->h = h;
  return span;
}

/* Does the box x0..x1 by y0..y1 come within gap of annunciator i? */
static bool near_annunciator(const np_face_box *display, const np_face_box *ann, double x0,
                             double y0, double x1, double y1, double gap) {
  double ax = display->x + ann->x, ay = display->y + ann->y;
  return x0 < ax + ann->w + gap && ax < x1 + gap && y0 < ay + ann->h + gap && ay < y1 + gap;
}

bool np_face_magnify_layout(const np_face_box *display, const np_face_box *glyph,
                            double pitch, int digit_count, const np_face_box *anns,
                            int ann_count, np_face_magnified *out) {
  if (!display || !glyph || !out || digit_count < 1 || display->w < 4 ||
      display->h < 4 || glyph->w < 1 || glyph->h < 1)
    return false;
  int n = digit_count;
  if (n == 1 || pitch < glyph->w)
    pitch = fmax(pitch, glyph->w);
  memset(out, 0, sizeof *out);
  out->x = glyph->x;
  out->y = glyph->y;
  out->sx = out->sy = 1;
  out->pitch = pitch;
  /* The plain row, from the first glyph's left edge to the last one's right. */
  double rx0 = glyph->x, rx1 = glyph->x + (n - 1) * pitch + glyph->w;
  double ry0 = glyph->y, ry1 = glyph->y + glyph->h;
  /* The room: the glass less a margin, never less than the plain row has. */
  double m = fmax(1.0, lround(fmin(display->w, display->h) * 0.06));
  double gap = fmax(1.0, m / 2);
  double mx = fmax(m, lround(display->w * 0.03));
  double left = fmin(display->x + mx, rx0), right = fmax(display->x + display->w - mx, rx1);
  double top = fmin(display->y + m, ry0), bottom = fmax(display->y + display->h - m, ry1);
  /* Annunciators among the plain digits stay where they are; the others are
   * kept clear: those beside the row limit its width, then those above or
   * below the row's full width limit its height. */
  bool among[NP_FACE_MAX_ANN] = {false};
  if (ann_count > NP_FACE_MAX_ANN) ann_count = NP_FACE_MAX_ANN;
  for (int i = 0; i < ann_count; i++)
    among[i] = near_annunciator(display, &anns[i], rx0, ry0, rx1, ry1, 0);
  for (int i = 0; i < ann_count; i++) {
    double ax = display->x + anns[i].x, ay = display->y + anns[i].y;
    if (among[i] || !(ay < ry1 && ry0 < ay + anns[i].h)) continue;
    if (ax + anns[i].w <= rx0) left = fmax(left, ax + anns[i].w + gap);
    else if (ax >= rx1) right = fmin(right, ax - gap);
  }
  for (int i = 0; i < ann_count; i++) {
    double ax = display->x + anns[i].x, ay = display->y + anns[i].y;
    if (among[i] || !(ax < right && left < ax + anns[i].w)) continue;
    if (ay + anns[i].h <= ry0) top = fmax(top, ay + anns[i].h + gap);
    else if (ay >= ry1) bottom = fmin(bottom, ay - gap);
  }
  left = fmin(left, rx0); right = fmax(right, rx1);
  top = fmin(top, ry0); bottom = fmax(bottom, ry1);
  /* The gap between glyphs may close to 0.45 of a glyph's width (or the plain
   * face's own, if closer); the glyphs grow alike in both axes as far as
   * that and the height allow, and up to 1.75 times taller when only the
   * width holds them back (an aspect change of at most 1.75). */
  double ratio = fmax(0.0, fmin((pitch - glyph->w) / glyph->w, 0.45));
  double fit_h = (bottom - top) / glyph->h;
  double fit_w = (right - left) / (glyph->w * ((n - 1) * (1 + ratio) + 1));
  double sx = fmax(1.0, fmin(fit_h, fit_w));
  double sy = fmax(1.0, fmin(fit_h, fmin(1.75 * sx, fmax(sx, 1.75))));
  for (int tries = 0; tries < 64; tries++) {
    if (sx < 1.02 && sy < 1.02)
      return false;
    double w = glyph->w * sx, h = glyph->h * sy;
    double p = n > 1 ? fmin(pitch * sx, (right - left - w) / (n - 1)) : pitch;
    double row = (n - 1) * p + w;
    double x = fmin(fmax((rx0 + rx1) / 2 - row / 2, left), right - row);
    double y = fmin(fmax((ry0 + ry1) / 2 - h / 2, top), bottom - h);
    bool clear = true;
    for (int i = 0; i < ann_count && clear; i++)
      clear = among[i] || !near_annunciator(display, &anns[i], x, y, x + row, y + h, gap / 2);
    if (clear) {
      out->x = x;
      out->y = y;
      out->sx = sx;
      out->sy = sy;
      out->pitch = p;
      return true;
    }
    sx = fmax(1.0, sx * 0.97);
    sy = fmax(1.0, sy * 0.97);
  }
  return false;
}

/* The right side of the DM Style glass:
 *
 *   f g     C      PRGM
 *   GRAD           USER
 *   D.MY           BEGIN
 *
 * A label's place is its text's: three rows.  The first column starts by the dot matrix
 * (g follows f with a gap; G and RAD touch, so that they read GRAD: RAD alone is
 * radians), C is centred in the middle of its row, and PRGM, USER and BEGIN start at the
 * same place. The reserved battery indicator is centred in the second row.
 * Unrecognised labels take the middle column, its rows in turn. The font is
 * as large as the widest row allows. */
void np_face_layout_dm_display(const np_face *f, np_face_layout *L, bool magnify) {
  const np_face_box *glass = &L->display;
  int margin = (int)fmax(1, fmin(glass->w, glass->h) / 16);
  int split = magnify ? glass->w * 7 / 10 : glass->w * 2 / 3;
  int matrix_w = (int)fmax(1, fmin(split - 2 * margin,
                                  (glass->h - 2 * margin) * NP_DM_TEXT_COLS / NP_DM_STACK_ROWS));
  int matrix_h = (int)fmax(1, lround((double)matrix_w * NP_DM_STACK_ROWS / NP_DM_TEXT_COLS));
  /* The box sets the original 84x16 pitch. The added row and column use
   * the surrounding glass, keeping all stack cells at their original scale. */
  int matrix_y = (glass->h - matrix_h) / 2;
  if (matrix_y + np_dm_painted_height(matrix_h) > glass->h)
    matrix_y = (int)fmax(0, glass->h - np_dm_painted_height(matrix_h));
  L->dm_matrix = (np_face_box){glass->x + (split - matrix_w) / 2,
                              glass->y + matrix_y,
                              matrix_w, matrix_h};
  enum { COLUMN_LEFT, COLUMN_MIDDLE, COLUMN_RIGHT, COLUMNS };
  enum { ROWS = 3 };
  enum { AT_F, AT_G, AT_C, AT_PRGM, AT_GRAD, AT_RAD, AT_USER, AT_STAR, AT_DMY, AT_BEGIN, PLACES };
  static const struct { const char *text; unsigned char row, column; } places[PLACES] = {
      [AT_F] = {"f", 0, COLUMN_LEFT},         [AT_G] = {"g", 0, COLUMN_LEFT},
      [AT_C] = {"C", 0, COLUMN_MIDDLE},       [AT_PRGM] = {"PRGM", 0, COLUMN_RIGHT},
      [AT_GRAD] = {"G", 1, COLUMN_LEFT},      [AT_RAD] = {"RAD", 1, COLUMN_LEFT},
      [AT_USER] = {"USER", 1, COLUMN_RIGHT},  [AT_STAR] = {"*", 1, COLUMN_MIDDLE},
      [AT_DMY] = {"D.MY", 2, COLUMN_LEFT},    [AT_BEGIN] = {"BEGIN", 2, COLUMN_RIGHT}};
  const double after_f = 0.16;    /* where g starts, in widths of the rest of the glass */
  const double middle = 0.45;     /* where C, and *, are centred */
  const double right = 0.60;      /* where PRGM, USER and BEGIN start */
  const double gap = 0.4;         /* at least this between neighbours, in em of the font */
  double left = split + margin;   /* the rest of the glass, from its own origin */
  double w = fmax(1, glass->w - split - 2 * margin), h = fmax(1, glass->h - 2 * margin);
  int row[NP_FACE_MAX_ANN], column[NP_FACE_MAX_ANN], at[NP_FACE_MAX_ANN], spare = 0;
  double advance[PLACES] = {0};                /* the sketched labels, at font size 1 */
  double widest[ROWS][COLUMNS] = {{0}};        /* the widest label of a row and column */
  for (int i = 0; i < L->ann_count; i++) {
    int p;
    for (p = 0; p < PLACES && strcmp(places[p].text, L->ann_text[i]); p++)
      ;
    if (L->ann_index[i] == 1)  /* Voyager low battery, independent of its glyph. */
      p = AT_STAR;
    bool sketched = p < PLACES;
    row[i] = sketched ? places[p].row : spare++ % ROWS;   /* a label without a place: the middle column */
    column[i] = sketched ? places[p].column : COLUMN_MIDDLE;
    at[i] = p;
    double a = np_face_text_width(f, L->ann_text[i], 1);
    if (sketched)
      advance[p] = a;
    if (a > widest[row[i]][column[i]])
      widest[row[i]][column[i]] = a;
  }
  /* G and RAD are one word, as wide as both. */
  widest[1][COLUMN_LEFT] = fmax(widest[1][COLUMN_LEFT], advance[AT_GRAD] + advance[AT_RAD]);
  /* The font: every label fits its row, between its neighbours and the edge of the glass. */
  double size = 0.85 * h / ROWS;
  for (int r = 0; r < ROWS; r++) {
    if (widest[r][COLUMN_RIGHT] > 0)             /* the last column ends at the edge */
      size = fmin(size, (1 - right) * w / widest[r][COLUMN_RIGHT]);
    if (r > 0 && widest[r][COLUMN_LEFT] > 0) {
      /* GRAD clears the centred battery symbol. D.MY has the rest of its
       * row up to BEGIN, since its middle column is empty. */
      double next = widest[r][COLUMN_MIDDLE] > 0 ? middle : right;
      size = fmin(size, next * w / (widest[r][COLUMN_LEFT] + widest[r][COLUMN_MIDDLE] / 2 + gap));
    }
    if (widest[r][COLUMN_MIDDLE] > 0)            /* the middle ends before the last column */
      size = fmin(size, (right - middle) * w / (widest[r][COLUMN_MIDDLE] / 2 + gap));
  }
  if (advance[AT_F] > 0)                         /* f, then g */
    size = fmin(size, after_f * w / (advance[AT_F] + gap));
  if (advance[AT_G] > 0 || advance[AT_C] > 0)    /* g, then C */
    size = fmin(size, (middle - after_f) * w / (advance[AT_G] + advance[AT_C] / 2 + 2 * gap));
  size = fmax(1, size);
  for (int i = 0; i < L->ann_count; i++) {
    double a = np_face_text_width(f, L->ann_text[i], size);
    int p = at[i];
    double start = column[i] == COLUMN_RIGHT ? right * w
                 : column[i] == COLUMN_MIDDLE ? middle * w - a / 2
                 : p == AT_G ? after_f * w
                 : p == AT_RAD ? np_face_text_width(f, places[AT_GRAD].text, size)   /* right after G */
                 : 0;
    int x0 = (int)lround(left + start) - (p == AT_RAD ? 0 : 1);     /* G and RAD: no margin between them */
    int x1 = (int)lround(left + start + a) + (p == AT_GRAD ? 0 : 1);
    int y0 = margin + (int)lround(h * row[i] / ROWS);
    int y1 = margin + (int)lround(h * (row[i] + 1) / ROWS);
    L->ann[i] = (np_face_box){x0, y0, fmax(1, x1 - x0), fmax(1, y1 - y0)};
    L->ann_size[i] = size;
  }
  hold_annunciator_ink(f, L);
}

/* TeX Gyre Heros Bold, the faces' own letters (native/card_fonts.c): the subsets of the faces
   lack some of the label's. */
extern const unsigned char np_card_font_heros[];
/* The layout a faceplate is painted from: the face resolved at width x height, its display
 * magnified or not, the HP-41 overlay applied, and (Panamatik) dressed as guise says (NULL: as
 * it is). dm_style and hp10 are the KML's; floor_w and floor_x return the digit band as
 * resolved, before magnification. */
static bool build_layout(const np_face *f, int width, int height, const np_overlay *overlay,
                         const np_face_guise *guise, const np_face_keymap *keymap, bool magnify,
                         bool dm_style, bool hp10, np_face_layout *L, int *floor_w, int *floor_x) {
  if (!np_face_resolve(f, width, height, L))
    return false;
  *floor_w = L->digits.w;          /* the digit band as resolved, for build's packed pitch */
  *floor_x = L->digits.x;
  /* With the display magnified the digit cells grow
   * inside the glass (the segment polygons, and so the chart, coverage and
   * masks below, all scale with the cell); annunciators keep their place. */
  if (dm_style) {
    /* The Voyagers' dot matrix; the HP-41's tall screen (dm41.h) keeps the face's own digit cells. */
    if (f->digits == NP_DM_CELLS)
      np_face_layout_dm_display(f, L, magnify);
  } else if (hp10) {
    if (!magnify) {
      L->digit_span = np_hp10_compact_digits(&L->digits, L->digit_count);
      if (L->digit_span)
        L->digit_pitch = L->digit_span / (L->digit_count - 1);
    }
  } else if (magnify && L->digit_count > 0 && L->display.w > 3 && L->display.h > 3) {
    /* The cell is cropped to the glyphs' ink, and the ink box
     * grows (np_face_magnify_layout); the plain layout keeps the full cell. */
    np_face_box glass = L->magnified_glass.w ? L->magnified_glass : L->display;
    double ink[4], kx = L->digits.w / L->cell_w, ky = L->digits.h / L->cell_h;
    np_face_magnified grown;
    if (glyph_design_box(f, ink)) {
      /* The fit uses the ink itself; the cell keeps a little room around it
       * for the antialiased edge (crop, design units, inside the cell). */
      double pad = 0.02 * f->ch;
      double crop[4] = {fmax(0, ink[0] - pad), fmax(0, ink[1] - pad),
                        fmin(f->cw, ink[2] + pad), fmin(f->ch, ink[3] + pad)};
      double gx = L->digits.x + (ink[0] - L->cell_x0) * kx;
      double gy = L->digits.y + (ink[1] - L->cell_y0) * ky;
      double gw = (ink[2] - ink[0]) * kx, gh = (ink[3] - ink[1]) * ky;
      np_face_box glyph = {(int)lround(gx), (int)lround(gy), (int)lround(fmax(1, gw)),
                           (int)lround(fmax(1, gh))};
      double pitch = L->sign_segment && L->digit_span > 0 && L->digit_count > 1
                     ? (double)L->digit_span / (L->digit_count - 1)
                     : L->digit_pitch > 0 ? L->digit_pitch : L->digits.w;
      np_face_box room = glass;
      int ann_count = L->ann_count;
      if (L->sign_segment && ann_count) {
        /* Voyager labels form a row below the digits. Reserve the strip
         * above them for magnification. At small sizes the padded boxes
         * can touch the digits, so use the actual ink edge in that case. */
        for (int i = 0; i < ann_count; i++) {
          int y = L->ann[i].y;
          np_face_box ink_box;
          if (L->display.y + y < glyph.y + glyph.h &&
              np_face_annunciator_ink(f, L, i, &ink_box) && ink_box.w)
            y = ink_box.y;
          int height = L->display.y + y - glass.y;
          if (height < room.h)
            room.h = height;
        }
        ann_count = 0;
      }
      if (np_face_magnify_layout(&room, &glyph, pitch, L->digit_count, L->ann,
                                 ann_count, &grown)) {
        if (glass.w != L->display.w || glass.h != L->display.h ||
            glass.x != L->display.x || glass.y != L->display.y) {
          double sx = (double)glass.w / L->display.w, sy = (double)glass.h / L->display.h;
          for (size_t i = 0; i < L->draw_count; i++) {
            np_face_draw *draw = &L->draw[i];
            if (draw->tag != NP_FACE_TAG_DISPLAY_FRAME || draw->kind != NP_FACE_RECT) continue;
            draw->x = glass.x + (draw->x - L->display.x) * sx;
            draw->y = glass.y + (draw->y - L->display.y) * sy;
            draw->w *= sx;
            draw->h *= sy;
          }
        }
        /* Design units to target pixels in the grown digit. */
        double ux = (double)glyph.w / (ink[2] - ink[0]) * grown.sx;
        double uy = (double)glyph.h / (ink[3] - ink[1]) * grown.sy;
        L->display = glass;
        L->cell_x0 = crop[0];
        L->cell_y0 = crop[1];
        L->cell_w = crop[2] - crop[0];
        L->cell_h = crop[3] - crop[1];
        L->digits.x = (int)lround(grown.x - (ink[0] - crop[0]) * ux);
        L->digits.y = (int)lround(grown.y - (ink[1] - crop[1]) * uy);
        L->digits.w = (int)lround(L->cell_w * ux);
        L->digits.h = (int)lround(L->cell_h * uy);
        L->digit_pitch = (int)floor(grown.pitch);
        L->digit_span = L->digit_count > 1 ? (int)lround(grown.pitch * (L->digit_count - 1)) : 0;
      }
    }
  }
  /* A keyboard overlay re-lays the faceplate before it is painted. */
  if (overlay && !np_overlay_apply(overlay, f, L)) {
    np_face_layout_free(L);
    return false;
  }
  /* Panamatik: the keys of the calculator the board runs, and its name (np_lp_guise_update).
     A guise that does not fit leaves the face as it is. */
  if (guise)
    np_face_apply_guise(guise, L);
  /* The computer keys over the keys' legends, the guest's too. */
  if (keymap && !np_face_apply_keymap(keymap, L)) {
    np_face_layout_free(L);
    return false;
  }
  return true;
}

static bool kml_hp10(const kml_t *kml) { return kml->model && !strcmp(kml->model, "10"); }

/* The guise the face f of a dressed app shows (np_lp_guise_update), in g; NULL for none. */
static const np_face_guise *guise_for(const np_app *dressed, const np_face *f, np_face_guise *g) {
  if (!dressed || !dressed->guise_shown)
    return NULL;
  const np_face *guest = dressed->guise_face[landscape(f)] ? dressed->guise_face[landscape(f)]
                                                           : dressed->guise_face[0];
  *g = (np_face_guise){guest, dressed->guise_label, np_card_font_heros, dressed->guise_shift,
                       dressed->guise_letters};
  return g;
}

extern const size_t np_card_font_heros_size;
/* The computer keys' names the face of app a shows (Help > Show Keyboard Mappings), in m; NULL
   for none. Each key's from np_key_bindings, the input path's own. */
unsigned np_key_names(const np_app *a, int code, char names[NP_FACE_KEYMAP_LABELS][NP_FACE_KEYMAP_TEXT]) {
  int hosts[NP_FACE_KEYMAP_LABELS * 4];
  unsigned found = np_key_bindings(a, code, hosts, sizeof hosts / sizeof hosts[0]), k = 0;
  memset(names, 0, NP_FACE_KEYMAP_LABELS * NP_FACE_KEYMAP_TEXT);
  /* Two bindings that print alike (the HP-75C's w and W both read [W]) show once; the next
     binding with a name of its own takes the second place. */
  for (unsigned j = 0; j < found && k < NP_FACE_KEYMAP_LABELS; j++)
    if (np_keymap_host_cap(hosts[j], names[k], NP_FACE_KEYMAP_TEXT) &&
        !(k && !strcmp(names[k], names[k - 1])))
      k++;
    else
      names[k][0] = 0;
  return k;
}

static const np_face_keymap *keymap_for(const np_app *a, np_face_keymap *m) {
  if (!np_has_keymap_labels(a) || !a->keymap_shown)
    return NULL;
  memset(m, 0, sizeof *m);
  m->font = np_card_font_heros;
  m->font_size = np_card_font_heros_size;
  bool paper_mapped = false;
  for (unsigned i = 0; i < KML_MAX_BUTTON && m->count < NP_FACE_MAX_KEYS; i++) {
    const kml_button_t *b = a->kml->button[i];
    if (!b || b->virtual)
      continue;
    if (np_key_names(a, b->user_keycode, m->label[m->count])) {
      m->code[m->count++] = b->user_keycode;
      if (b->user_keycode == NP_KEYMAP_PAPER_ADVANCE) paper_mapped = true;
    }
  }
  if (!paper_mapped && m->count < NP_FACE_MAX_KEYS &&
      np_key_names(a, NP_KEYMAP_PAPER_ADVANCE, m->label[m->count]))
    m->code[m->count++] = NP_KEYMAP_PAPER_ADVANCE;
  return m;
}

/* The sign and g can occupy the same part of a cell. Give each segment
 * its own coverage plane and rasterize at the resolved fractional scale. */
static np_segment_coverage *polygon_coverage(const np_face_layout *L, const uint32_t *bits,
                                              size_t count) {
  int w = L->digits.w, h = L->digits.h;
  size_t area = (size_t)w * h;
  uint32_t *planes = calloc(area, count * sizeof *planes);
  if (!planes)
    return NULL;
  size_t plane = 0;
  for (int bit = 0; bit < NP_FACE_MAX_SEGMENTS; bit++) {
    if (L->segment[bit] && !np_path_polygon_alpha(planes + area * plane++, w, h, L->segment[bit],
        L->cell_x0, L->cell_y0, w / L->cell_w, h / L->cell_h)) {
      free(planes);
      return NULL;
    }
  }
  np_segment_coverage *coverage = np_segment_coverage_create_alpha(planes, w, h * (int)count,
                                                                   w, h, w, h, bits, count);
  free(planes);
  return coverage;
}

static bool chart_coverage(np_face_layout *L, face_build *b, const uint32_t by_bit[NP_FACE_MAX_SEGMENTS],
                           const uint32_t *colors, const uint32_t *bits, size_t count) {
  int sign = L->sign_segment - 1;
  const np_face_polygon *sign_polygon = sign >= 0 ? L->segment[sign] : NULL;
  if (sign_polygon)
    L->segment[sign] = NULL;
  np_face_paint_segment_chart(L, b->chart, b->chart_w, b->chart_h, by_bit);
  if (sign_polygon)
    L->segment[sign] = sign_polygon;
  np_segment_coverage_free(b->coverage);
  b->coverage = sign_polygon ? polygon_coverage(L, bits, count)
      : np_segment_coverage_create(b->chart, b->chart_w, b->chart_h, 0, 0,
          b->chart_w, b->chart_h, L->digits.w, L->digits.h, colors, bits, count);
  return b->coverage != NULL;
}

/* build: reuse, when not NULL and *reuse is, is the faceplate already painted for this face,
 * size, overlay, guise and magnification; the build takes it (*reuse becomes NULL) instead of
 * painting. dressed: the app whose Panamatik guise the face shows, or NULL. */
static bool build(const np_face *f, int width, int height, const np_overlay *overlay,
                  const np_app *dressed, bool magnify, const kml_t *kml, uint32_t **reuse,
                  face_build *b) {
  memset(b, 0, sizeof *b);
  b->face = f;
  int floor_w, floor_x;
  np_face_guise g;
  np_face_keymap *m = malloc(sizeof *m);
  bool laid = m && build_layout(f, width, height, overlay, guise_for(dressed, f, &g),
                                keymap_for(dressed, m), magnify, kml->dm_style, kml_hp10(kml),
                                &b->layout, &floor_w, &floor_x);
  free(m);
  if (!laid)
    return false;
  np_face_layout *L = &b->layout;
  if (f->cols && L->digits.w <= 0) {
    /* a dot matrix face (the HP-75C's): no digits; a one-pixel cell keeps the
       segment chart below well formed */
    L->digits = (np_face_box){L->display.x, L->display.y, 1, 1};
    L->digit_count = 0;
  }
  size_t px = (size_t)width * height;
  bool painted = reuse && *reuse;
  if (painted) {
    b->base = *reuse;
    *reuse = NULL;
  } else
    b->base = malloc(px * 4);
  b->pixels = malloc(px * 4);
  b->ann = calloc((size_t)L->display.w * L->display.h, 4);
  b->chart_w = L->digits.w * FACE_CHART_SS;
  b->chart_h = L->digits.h * FACE_CHART_SS;
  b->chart = malloc((size_t)b->chart_w * b->chart_h * 4);
  b->masks = calloc((size_t)L->digits.w * L->digits.h, sizeof(uint32_t));
  if (!b->base || !b->pixels || !b->ann || !b->chart || !b->masks) {
    build_free(b);
    return false;
  }
  if (!(painted || np_face_paint(f, L, b->base)) || !np_face_paint_annunciators(f, L, b->ann) ||
      !np_face_prepare_printer(f, L, &b->printer)) {
    build_free(b);
    return false;
  }
  /* A key's pressed artwork is painted the first time the key is held
   * (np_face_press_art), not here: painting all of them took about 40% of a layout, and a
   * phone lays the face out again at every rotation. */
  /* Each switch position: its area repainted with the switch there. */
  for (int i = 0; i < L->switch_count; i++)
    for (int p = 0; p < L->switch_positions[i]; p++) {
      np_face_box box = L->switch_area[i];
      uint32_t **img = &b->switch_image[L->switch_number[i]][p];
      if (box.w < 1 || box.h < 1 || !(*img = malloc((size_t)box.w * box.h * 4)) ||
          !np_face_paint_switch(f, L, i, p, *img)) {
        build_free(b);
        return false;
      }
    }
  uint32_t colors[NP_FACE_MAX_SEGMENTS], bits[NP_FACE_MAX_SEGMENTS];
  size_t count = 0;
  for (int bit = 0; bit < NP_FACE_MAX_SEGMENTS; bit++)
    if (L->segment[bit]) {
      colors[count] = (uint32_t)segment_rgb[bit][0] << 16 |
                      (uint32_t)segment_rgb[bit][1] << 8 | segment_rgb[bit][2];
      bits[count++] = 1u << bit;
    }
  uint32_t by_bit[NP_FACE_MAX_SEGMENTS];
  for (int bit = 0; bit < NP_FACE_MAX_SEGMENTS; bit++)
    by_bit[bit] = (uint32_t)segment_rgb[bit][0] << 16 |
                  (uint32_t)segment_rgb[bit][1] << 8 | segment_rgb[bit][2];
  /* The packed pitch must clear the ink the coverage really draws: the
   * area filter's edges move with the cell size, so measure and tighten
   * (a cell narrower each round, never under the resolved one). */
  for (;;) {
    if (!chart_coverage(L, b, by_bit, colors, bits, count)) {
      build_free(b);
      return false;
    }
    free(b->masks);
    b->masks = calloc((size_t)L->digits.w * L->digits.h, sizeof(uint32_t));
    if (!b->masks) {
      build_free(b);
      return false;
    }
    for (int y = 0; y < L->digits.h; y++)
      for (int x = 0; x < L->digits.w; x++) {
        uint32_t c = b->chart[(y * FACE_CHART_SS + FACE_CHART_SS / 2) * b->chart_w +
                              x * FACE_CHART_SS + FACE_CHART_SS / 2] & 0xffffff;
        for (size_t i = 0; i < count; i++)
          if (c == colors[i])
            b->masks[y * L->digits.w + x] |= bits[i];
      }
    int pitch = L->digit_pitch > 0 ? L->digit_pitch : L->digits.w;
    if (pitch >= L->digits.w)
      break;                       /* not packed: the cells cannot touch */
    uint8_t *ink = malloc((size_t)L->digits.w * L->digits.h);
    int lo = 0, hi = L->digits.w;
    if (ink) {
      lo = L->digits.w;
      np_segment_coverage_mask(b->coverage, 0xffffffffu, ink);
      for (int y = 0; y < L->digits.h; y++)
        for (int x = 0; x < L->digits.w; x++)
          if (ink[y * L->digits.w + x]) {
            if (x < lo) lo = x;
            if (x + 1 > hi) hi = x + 1;
          }
      free(ink);
    }                                /* else: assume the full cell, tighten */
    if (pitch >= hi - lo + 1)
      break;                       /* the glyphs clear each other by a pixel */
    if (L->digits.w <= floor_w) {  /* nothing left to trade: the plain band */
      L->digits.w = floor_w;
      L->digits.x = floor_x;
      L->digit_pitch = 0;
      b->chart_w = L->digits.w * FACE_CHART_SS;
      free(b->chart);
      b->chart = malloc((size_t)b->chart_w * b->chart_h * 4);
      if (!b->chart) {
        build_free(b);
        return false;
      }
      continue;                    /* rebuild, then break (pitch == width) */
    }
    L->digits.w--;
    b->chart_w = L->digits.w * FACE_CHART_SS;
    free(b->chart);
    b->chart = malloc((size_t)b->chart_w * b->chart_h * 4);
    if (!b->chart) {
      build_free(b);
      return false;
    }
  }
  return true;
}

static color_t *rgb(uint32_t argb) {
  color_t *c = calloc(1, sizeof *c);
  if (c) {
    c->r = argb >> 16 & 255;
    c->g = argb >> 8 & 255;
    c->b = argb & 255;
  }
  return c;
}

static int button_slot(const kml_t *k, int code) {
  for (int i = 0; i < k->button_count; i++)
    if (k->button[i] && k->button[i]->user_keycode == code)
      return i;
  return -1;
}

/* Give the kml_t the resolved geometry. Allocates the button, colour,
 * segment and annunciator records on first use; later calls only move them. */
static bool apply_kml(kml_t *k, const np_face_layout *L) {
  if (!k->button_count) {
    for (int i = 0; i < L->key_count; i++) {
      if (!(k->button[i] = calloc(1, sizeof *k->button[i])))
        return false;
      k->button[i]->user_keycode = L->key_code[i];
      k->button_count = i + 1;
    }
    for (int i = 0; i < 3; i++)
      if (!(k->display_color[i] = rgb(i == 2 ? L->lcd_fg : L->lcd_bg)))
        return false;
    for (int bit = 0; bit < NP_FACE_MAX_SEGMENTS; bit++)
      if (L->segment[bit]) {
        if (!(k->segment[bit] = calloc(1, sizeof *k->segment[bit])))
          return false;
        k->segment[bit]->color = (color_t){segment_rgb[bit][0], segment_rgb[bit][1],
                                           segment_rgb[bit][2]};
      }
    for (int i = 0; i < L->ann_count; i++)
      if (L->ann_index[i] >= KML_MAX_ANNUNCIATOR || !(k->annunciator[L->ann_index[i]] =
                calloc(1, sizeof *k->annunciator[0])))
        return false;
    for (int i = 0; i < L->switch_count; i++) {
      int n = L->switch_number[i];
      kml_switch_t *sw = k->kswitch[n] ? NULL : calloc(1, sizeof *sw);
      if (!sw)
        return false;               /* also: the KML declared it too */
      k->kswitch[n] = sw;
      sw->default_position = L->switch_default[i];
      for (int p = 0; p < L->switch_positions[i]; p++)
        if (!(sw->position[p] = calloc(1, sizeof *sw->position[p])))
          return false;
    }
  } else {
    /* A later layout, possibly of the KML's other face: the buttons keep
     * their records and order (a held key stays held), found by key code.
     * Check every one before moving any. */
    if (k->button_count != L->key_count)
      return false;
    for (int i = 0; i < L->key_count; i++)
      if (button_slot(k, L->key_code[i]) < 0)
        return false;
    for (int i = 0; i < L->ann_count; i++)
      if (!k->annunciator[L->ann_index[i]])
        return false;
    for (int bit = 0; bit < NP_FACE_MAX_SEGMENTS; bit++)
      if (!k->segment[bit] != !L->segment[bit])
        return false;
    for (int i = 0; i < L->switch_count; i++)
      if (!k->kswitch[L->switch_number[i]])
        return false;
  }
  for (int i = 0; i < L->switch_count; i++) {
    kml_switch_t *sw = k->kswitch[L->switch_number[i]];
    sw->offset = (kml_offset_t){L->switch_box[i].x, L->switch_box[i].y};
    sw->size = (kml_size_t){L->switch_box[i].w, L->switch_box[i].h};
    for (int p = 0; p < KML_MAX_SWITCH_POSITION; p++) {
      sw->has_label[p] = L->switch_has_label[i][p];
      if (L->switch_has_label[i][p]) {
        sw->label_offset[p] = (kml_offset_t){L->switch_label[i][p].x, L->switch_label[i][p].y};
        sw->label_size[p] = (kml_size_t){L->switch_label[i][p].w, L->switch_label[i][p].h};
      }
    }
  }
  for (int i = 0; i < 3; i++) {
    uint32_t c = i == 2 ? L->lcd_fg : L->lcd_bg;
    *k->display_color[i] = (color_t){c >> 16 & 255, c >> 8 & 255, c & 255};
  }
  for (int i = 0; i < L->key_count; i++) {
    kml_button_t *button = k->button[button_slot(k, L->key_code[i])];
    button->offset = (kml_offset_t){L->key[i].x, L->key[i].y};
    button->size = (kml_size_t){L->key[i].w, L->key[i].h};
    np_face_box shade = L->key_cover[i];
    button->shade_offset = (kml_offset_t){shade.x, shade.y};
    button->shade_size = (kml_size_t){shade.w, shade.h};
  }
  k->sign_segment = L->sign_segment;
  k->has_paper = L->has_paper;
  k->paper_after_print = L->paper_after_print;
  if (L->has_paper) {
    k->paper_offset = (kml_offset_t){L->paper.x, L->paper.y};
    k->paper_size = (kml_size_t){L->paper.w, L->paper.h};
  }
  k->has_paper_button = L->has_paper_button;
  k->paper_button_slot = L->paper_button_key
    ? button_slot(k, L->key_code[L->paper_button_key - 1]) + 1 : 0;
  if (L->has_paper_button) {
    k->paper_button_offset = (kml_offset_t){L->paper_button.x, L->paper_button.y};
    k->paper_button_size = (kml_size_t){L->paper_button.w, L->paper_button.h};
  }
  k->display_offset = (kml_offset_t){L->display.x, L->display.y};
  k->display_size = (kml_size_t){L->display.w, L->display.h};
  k->display_digits = L->digit_count;
  k->digit_size = (kml_size_t){L->digits.w, L->digits.h};
  k->digit_offset = (kml_offset_t){L->digits.x - L->display.x, L->digits.y - L->display.y};
  k->digit_span = L->digit_span;
  k->digit_pitch = L->digit_pitch > 0 ? L->digit_pitch : L->digits.w;
  k->has_segment_image_offset = k->has_segment_image_size = true;
  k->segment_image_offset = (kml_offset_t){0, 0};
  k->segment_image_size = (kml_size_t){L->digits.w * FACE_CHART_SS, L->digits.h * FACE_CHART_SS};
  for (int i = 0; i < L->ann_count; i++) {
    kml_annunciator_t *an = k->annunciator[L->ann_index[i]];
    an->offset = (kml_offset_t){L->ann[i].x, L->ann[i].y};
    an->size = (kml_size_t){L->ann[i].w, L->ann[i].h};
  }
  k->orientation = L->width >= L->height ? KML_ORIENTATION_HORIZONTAL
                                         : KML_ORIENTATION_VERTICAL;
  return true;
}

/* What a held key's pressed artwork is painted from, kept from the last build (the layout
 * and the face it laid out, owned by the app's face or face_alt), by KML button slot. */
struct np_face_key_art {
  np_face_layout layout;
  const np_face *face;
  short index[KML_MAX_BUTTON];   /* layout key index + 1 of a key with pressed artwork, else 0 */
};

void np_face_key_art_free(struct np_face_key_art *art) {
  if (!art)
    return;
  np_face_layout_free(&art->layout);
  free(art);
}

const uint32_t *np_face_press_art(np_app *a, int slot) {
  struct np_face_key_art *art = a->key_art;
  if (slot < 0 || slot >= KML_MAX_BUTTON)
    return NULL;
  if (a->key_press_images[slot] || !art || !art->index[slot])
    return a->key_press_images[slot];
  int i = art->index[slot] - 1;
  np_face_box box = art->layout.key_cover[i];
  uint32_t *img = box.w > 0 && box.h > 0 ? malloc((size_t)box.w * box.h * sizeof *img) : NULL;
  if (!img || !np_face_paint_key(art->face, &art->layout, art->layout.key_code[i], box, img)) {
    free(img);
    art->index[slot] = 0;   /* drawn darkened, as a key without pressed artwork */
    return NULL;
  }
  return a->key_press_images[slot] = img;
}

np_segment_coverage *np_face_segment_coverage(np_app *a, int w, int h) {
  struct np_face_key_art *art = a ? a->key_art : NULL;
  if (!art || w <= 0 || h <= 0)
    return NULL;
  np_face_layout L = art->layout;          /* a copy: only the cell changes size */
  L.digits.w = w;
  L.digits.h = h;
  uint32_t bits[NP_FACE_MAX_SEGMENTS];
  size_t count = 0;
  for (int bit = 0; bit < NP_FACE_MAX_SEGMENTS; bit++)
    if (L.segment[bit])
      bits[count++] = UINT32_C(1) << bit;
  return count ? polygon_coverage(&L, bits, count) : NULL;
}

/* A lit annunciator of a dot matrix face (the HP-75C's), KML number n: its
 * text, in the ink colour, onto the frame, where the face has it (beside the
 * glass). False when the face has no such annunciator. */
bool np_face_matrix_annunciator(np_app *a, int n, uint32_t fg) {
  struct np_face_key_art *art = a ? a->key_art : NULL;
  if (!art || !art->face || !art->face->cols)
    return false;
  const np_face_layout *L = &art->layout;
  for (int i = 0; i < L->ann_count; i++) {
    if (L->ann_index[i] != n)
      continue;
    np_face_box b = L->ann[i];
    if (b.w <= 0 || b.h <= 0)
      return false;
    uint32_t *img = malloc((size_t)b.w * b.h * 4);
    if (!img || !np_face_paint_annunciator(art->face, L, i, img)) {
      free(img);
      return false;
    }
    for (int y = 0; y < b.h; y++)
      for (int x = 0; x < b.w; x++) {
        uint32_t c = img[y * b.w + x], al = c >> 24;
        int px = L->display.x + b.x + x, py = L->display.y + b.y + y;
        if (!al || px < 0 || py < 0 || px >= a->width || py >= a->height)
          continue;
        uint32_t *d = &a->pixels[py * a->width + px], out = 0xff000000u;
        for (int sh = 0; sh < 24; sh += 8)
          out |= ((((fg >> sh) & 255) * al + ((*d >> sh) & 255) * (255 - al) + 127) / 255) << sh;
        *d = out;
      }
    free(img);
    return true;
  }
  return false;
}

static unsigned layout_counter;
static void install(np_app *a, face_build *b) {
  a->layout_serial = ++layout_counter;
  free(a->base); free(a->pixels); free(a->ann); free(a->segments); free(a->segment_masks);
  np_segment_coverage_free(a->segment_coverage);
  a->base = b->base; a->pixels = b->pixels; a->ann = b->ann;
  a->segments = b->chart; a->segment_masks = b->masks; a->segment_coverage = b->coverage;
  a->width = b->layout.width; a->height = b->layout.height;
  a->sw = b->chart_w; a->sh = b->chart_h;
  a->dm_matrix = b->layout.dm_matrix;
  np_paper_art_free(&a->printer);
  a->printer = b->printer;
  b->printer = (np_face_printer){0};
  if (!a->printer.back)
    np_paper_motion_reset(a);
  a->aw = b->layout.display.w; a->ah = b->layout.display.h;
  /* The switch images and their sizes, read from the layout before it moves to the key art below. */
  for (int i = 0; i < NP_FACE_MAX_SWITCHES && i < KML_MAX_SWITCH; i++)
    for (int p = 0; p < NP_FACE_MAX_POSITIONS && p < KML_MAX_SWITCH_POSITION; p++) {
      free(a->switch_images[i][p]);
      a->switch_images[i][p] = b->switch_image[i][p];
      b->switch_image[i][p] = NULL;
      a->switch_width[i][p] = a->switch_height[i][p] = 0;
    }
  for (int i = 0; i < KML_MAX_SWITCH; i++)
    a->switch_dx[i] = a->switch_dy[i] = 0;
  for (int i = 0; i < b->layout.switch_count; i++) {
    int n = b->layout.switch_number[i];
    for (int p = 0; p < b->layout.switch_positions[i]; p++) {
      a->switch_width[n][p] = b->layout.switch_area[i].w;
      a->switch_height[n][p] = b->layout.switch_area[i].h;
    }
    a->switch_dx[n] = b->layout.switch_area[i].x - b->layout.switch_box[i].x;
    a->switch_dy[n] = b->layout.switch_area[i].y - b->layout.switch_box[i].y;
  }
  for (int slot = 0; slot < KML_MAX_BUTTON; slot++) {
    free(a->key_press_images[slot]);
    a->key_press_images[slot] = NULL;
  }
  np_face_key_art_free(a->key_art);
  a->key_art = calloc(1, sizeof *a->key_art);
  if (a->key_art) {
    for (int i = 0; i < b->layout.key_count; i++)
      if (b->face->key_down[i] || b->layout.key_overlay[i]) {
        int slot = button_slot(a->kml, b->layout.key_code[i]);
        if (slot >= 0 && slot < KML_MAX_BUTTON)
          a->key_art->index[slot] = (short)(i + 1);
      }
    a->key_art->face = b->face;
    a->key_art->layout = b->layout;           /* moved: the build no longer owns it */
    memset(&b->layout, 0, sizeof b->layout);
  }
  b->base = b->pixels = b->ann = b->chart = b->masks = NULL;
  b->coverage = NULL;
  memcpy(a->pixels, a->base, (size_t)a->width * a->height * 4);
  a->dirty = true;
}

np_face *np_face_load_beside(const char *kml_path, const char *face_name, char *error,
                             size_t error_size) {
  char *path = kml_path && face_name ? sibling(kml_path, face_name) : NULL;
  if (!path) {
    if (error && error_size)
      snprintf(error, error_size, "The face must be a plain file name beside the KML.");
    return NULL;
  }
  np_face *f = np_face_load(path, error, error_size);
  free(path);
  return f;
}

/* ---- Panamatik guise --------------------------------------------------- */

static void kept_drop(np_app *a);

static bool guise_on = true;

void np_set_lp_guise(bool on) { guise_on = on; }
bool np_lp_guise(void) { return guise_on; }

/* A new face: no guise yet, and whether it is a default face (a vector face in the model's
   "<model>-adaptive" folder, or its "<model>-old" variant), whose sibling folders hold the
   other models' default faces. */
/* The folder a KML is in, as <model><suffix> (e.g. "15c-adaptive", "41cx-basic"). */
static bool kml_folder_is(const char *kml_path, const char *model, const char *suffix) {
  const char *slash = kml_path ? strrchr(kml_path, '/') : NULL;
#ifdef _WIN32
  const char *back = kml_path ? strrchr(kml_path, '\\') : NULL;
  if (back && (!slash || back > slash))
    slash = back;
#endif
  if (!model || !slash)
    return false;
  const char *dir = slash;
  while (dir > kml_path && dir[-1] != '/' && dir[-1] != '\\')
    dir--;
  size_t m = strlen(model), n = strlen(suffix), d = (size_t)(slash - dir);
  return d == m + n && !strncmp(dir, model, m) && !strncmp(dir + m, suffix, n);
}

static void guise_reset(np_app *a, const char *kml_path) {
  np_face_free(a->guise_face[0]);
  np_face_free(a->guise_face[1]);
  a->guise_face[0] = a->guise_face[1] = NULL;
  a->guise_label[0] = a->guise_missing[0] = 0;
  a->guise_shown = a->guise_shift = 0;
  a->guise_letters = NULL;
  free(a->guise_root);
  a->guise_root = NULL;
  const char *model = a->kml ? a->kml->model : NULL;
  const char *slash = kml_path ? strrchr(kml_path, '/') : NULL;
#ifdef _WIN32
  const char *back = kml_path ? strrchr(kml_path, '\\') : NULL;
  if (back && (!slash || back > slash))
    slash = back;
#endif
  if (!model || !slash)
    return;
  const char *dir = slash;
  while (dir > kml_path && dir[-1] != '/' && dir[-1] != '\\')
    dir--;
  size_t m = strlen(model), d = (size_t)(slash - dir);
  bool standard = d > m && !strncmp(dir, model, m) &&
                  ((d - m == 9 && !strncmp(dir + m, "-adaptive", 9)) || (d - m == 4 && !strncmp(dir + m, "-old", 4)));
  if (!standard)
    return;
  size_t root = (size_t)(dir - kml_path);
  a->guise_root = malloc(root + 1);
  if (a->guise_root) {
    memcpy(a->guise_root, kml_path, root);
    a->guise_root[root] = 0;               /* ends with the separator, or empty */
  }
}

static np_face *guise_load(const np_app *a, const char *model, const char *suffix, bool *missing) {
  size_t size = strlen(a->guise_root) + 2 * strlen(model) + 32;
  char *path = malloc(size);
  if (!path)
    return NULL;
  snprintf(path, size, "%s%s-adaptive/%s%s.face", a->guise_root, model, model, suffix);
  char error[256];
  np_face *f = np_face_load(path, error, sizeof error);
  if (!f && missing) {
    FILE *probe = fopen(path, "rb");
    if (probe)
      fclose(probe);
    else
      *missing = true;
  }
  free(path);
  return f;
}

bool np_lp_guise_update(np_app *a) {
  if (!a || !a->face)
    return false;
  int running = np_lp_running(a->sim);
  int want = guise_on && a->guise_root && running != np_lp_own_type(a->sim) ? running + 1 : 0;
  bool labels_changed = np_keymap_labels(a) && a->guise_key_model != running + 1;
  if (want == a->guise_shown && !labels_changed)
    return false;
  np_face *old[2] = {a->guise_face[0], a->guise_face[1]};
  char old_label[sizeof a->guise_label];
  memcpy(old_label, a->guise_label, sizeof old_label);
  int old_shown = a->guise_shown;
  int old_shift = a->guise_shift;
  const char *old_letters = a->guise_letters;
  a->guise_face[0] = a->guise_face[1] = NULL;
  a->guise_label[0] = a->guise_missing[0] = 0;
  a->guise_shift = 0;
  a->guise_letters = NULL;
  if (want) {
    char name[24];
    if (np_lp_model_name(a->sim, (unsigned)want - 1, name, sizeof name))
      snprintf(a->guise_label, sizeof a->guise_label, "Panamatik %s", name);
    const char *model = np_lp_guise_face(a->sim, (unsigned)want - 1, &a->guise_shift, &a->guise_letters);
    if (model) {   /* the Classics have no face: the label only */
      bool missing = false;
      a->guise_face[0] = guise_load(a, model, "", &missing);
      a->guise_face[1] = guise_load(a, model, "-landscape", NULL);
      if (missing)
        snprintf(a->guise_missing, sizeof a->guise_missing, "%s", model);
    }
  }
  a->guise_shown = want;
  kept_drop(a);                      /* painted (or being painted) in the old guise */
  face_build b;
  bool built = build(a->face, a->width, a->height, a->overlay, a, a->magnify, a->kml, NULL, &b);
  if (built && !apply_kml(a->kml, &b.layout)) {
    build_free(&b);
    built = false;
  }
  if (!built) {                      /* the previous face stays */
    np_face_free(a->guise_face[0]);
    np_face_free(a->guise_face[1]);
    a->guise_face[0] = old[0];
    a->guise_face[1] = old[1];
    memcpy(a->guise_label, old_label, sizeof old_label);
    a->guise_shown = old_shown;
    a->guise_shift = old_shift;
    a->guise_letters = old_letters;
    return false;
  }
  install(a, &b);
  build_free(&b);
  np_face_free(old[0]);              /* after install: the old key art pointed into them */
  np_face_free(old[1]);
  a->guise_key_model = running + 1;
  return true;
}

const char *np_lp_guise_missing(const np_app *a) {
  return a && a->guise_missing[0] ? a->guise_missing : NULL;
}

void np_lp_guise_retry(np_app *a) {
  if (a && a->guise_missing[0]) {
    a->guise_missing[0] = 0;
    a->guise_shown = -1;             /* differs from any: the next update loads again */
  }
}

enum { OPEN_PREVIEW = 320 };   /* the longer side of a face opened as a preview */
static _Thread_local bool open_preview;
void np_set_open_preview(bool on) { open_preview = on; }

static void kept_drop(np_app *a);
bool np_face_open(np_app *a, const char *kml_path) {
  kept_drop(a);                      /* another face: the kept faceplate is not its */
  char error[512];
  np_face *f = np_face_load_beside(kml_path, a->kml->face_fn, error, sizeof error);
  if (!f) {
    fprintf(stderr, "%s\n", error);
    return false;
  }
  if (a->kml->image_fn || a->kml->button_count || a->kml->display_digits ||
      a->kml->has_paper) {
    fprintf(stderr, "%s: a face skin must not also declare images, buttons, "
            "a display or paper\n", kml_path);
    np_face_free(f);
    return false;
  }
  np_face *alt = NULL;
  if (a->kml->face_alt_fn) {
    alt = np_face_load_beside(kml_path, a->kml->face_alt_fn, error, sizeof error);
    if (!alt || !np_face_compatible(f, alt, error, sizeof error)) {
      fprintf(stderr, "%s: %s\n", kml_path, error);
      np_face_free(alt);
      np_face_free(f);
      return false;
    }
  }
  face_build b;
  if (a->kml->dm_style && ((f->digits != NP_DM_CELLS && f->digits != NP_DM41_COLS) || f->anns > 12)) {
    np_face_free(alt);
    np_face_free(f);
    return false;
  }
  /* A host that sizes the face before it draws it (Android) opens it at a
   * thumbnail of its design, so a selection paints the full face once, at the view's size,
   * instead of at its design size first (the HP-97's is 2010 x 1785). */
  int width = np_face_design_width(f), height = np_face_design_height(f);
  bool built = false;
  if (open_preview && (width > OPEN_PREVIEW || height > OPEN_PREVIEW)) {
    double k = (double)OPEN_PREVIEW / (width > height ? width : height);
    int w = (int)lround(width * k), h = (int)lround(height * k);
    /* A face too small to lay out at the thumbnail opens at its design size. */
    built = w >= NP_FACE_MIN_SIZE && h >= NP_FACE_MIN_SIZE &&
            build(f, w, h, NULL, NULL, a->magnify, a->kml, NULL, &b);
  }
  if (!(built || build(f, width, height, NULL, NULL, a->magnify, a->kml, NULL, &b)) ||
      !apply_kml(a->kml, &b.layout)) {
    build_free(&b);
    np_face_free(alt);
    np_face_free(f);
    return false;
  }
  a->face = f;
  a->face_alt = alt;
  a->face_standard = f;
  guise_reset(a, kml_path);
  a->keymap_shown = false;           /* the frontend restores the calculator's choice */
  /* Show Keyboard Mappings: on the Default faces and their variants (the HP-75C's Large Screen,
     the 35's versions, ...), every painted face but a Basic one (pacs/basic: <model>-basic), and
     only where there are keys to name (not the HP-75C's collapsed Large Screen). */
  a->keymap_offered = a->kml && np_face_key_count(f) > 0 && !kml_folder_is(kml_path, a->kml->model, "-basic");
  np_overlay_free(a->overlay);       /* a new skin shows the plain faceplate */
  a->overlay = NULL;
  a->overlay_choice = 0;
  a->overlay_from_module = false;
  install(a, &b);
  build_free(&b);
  return true;
}

bool np_is_adaptive(const np_app *a) { return a && a->face; }

bool np_face_background(const np_app *a, uint32_t *colour) {
  if (!a || !a->face || !colour)
    return false;
  *colour = a->face->background ? a->face->background : 0xff000000u;
  return true;
}

void np_set_orientation_lock(np_app *a, char lock) {
  if (a) a->orientation_lock = lock == 'L' || lock == 'P' ? lock : 0;
}
char np_orientation_lock(const np_app *a) { return a ? a->orientation_lock : 0; }
bool np_show_orientation(np_app *a, char orientation) {
  if ((orientation != 'L' && orientation != 'P') || !np_has_two_orientations(a))
    return false;
  const np_face *f = landscape(a->face) == (orientation == 'L') ? a->face : a->face_alt;
  return np_set_render_size(a, np_face_design_width(f), np_face_design_height(f)); /* compact or whole */
}
bool np_show_locked_face(np_app *a) {
  return a && a->orientation_lock && np_show_orientation(a, a->orientation_lock);
}
char np_standard_orientation(const np_app *a) {
  return a && a->face_standard ? (landscape(a->face_standard) ? 'L' : 'P') : 0;
}
bool np_has_two_orientations(const np_app *a) {
  return a && a->face && a->face_alt && landscape(a->face) != landscape(a->face_alt);
}

/* The face np_set_render_size shows at width x height: np_face_pick's choice
 * for the shape, or the locked face whatever the shape. */
static const np_face *face_for(const np_app *a, int width, int height) {
  const np_face *pick = np_face_pick(a->face, a->face_alt, width, height);
  if (a->orientation_lock && np_has_two_orientations(a))
    pick = landscape(a->face) == (a->orientation_lock == 'L') ? a->face : a->face_alt;
  return pick;
}

bool np_set_render_size_fitted(np_app *a, int width, int height) {
  if (!a || !a->face || width <= 0 || height <= 0) return false;
  const np_face *face = face_for(a, width, height);
  double w = np_face_design_width(face), h = np_face_design_height(face);   /* compact or whole */
  double scale = fmin(width / w, height / h);
  int fw = (int)lround(w * scale), fh = (int)lround(h * scale);
  /* A window sized to these proportions is whole pixels, so the fitted face can
     come out a few pixels short of it: fill the window, or the gap is a black
     line along the bottom or the right side. */
  if (width - fw <= 3 && height - fh <= 3) {
    fw = width;
    fh = height;
  }
  return np_set_render_size(a, fw, fh);
}

/* A phone lays the face out again at every rotation, and painting the
 * faceplate is most of that. The faceplate of the size being left is kept, and a resize back to
 * it (the same face, size, overlay and magnification: the faceplate depends on nothing else)
 * takes it instead of painting it again. Opening a face, an overlay or magnification drop it.
 *
 * The kept slot can also hold the faceplate of the other orientation painted ahead,
 * on a background thread at the lowest priority, right after a face is opened (np_paint_ahead),
 * so the first rotation is instant too. The slot holds one faceplate at most, painted or being
 * painted: memory for one extra face. Dropping the slot stops a paint in progress. */
#ifdef NP_FACE_AHEAD
struct np_face_job {
  /* Set before the thread starts, read-only after: what np_paint_ahead was asked for. Each
   * stays alive while the job runs: the slot is dropped (and the job stopped and joined) before
   * a face, an overlay or the app is freed. */
  const np_face *face;
  const np_overlay *overlay;
  np_face_guise guise;             /* Panamatik: label points at label below; guest NULL: none */
  char label[sizeof ((np_app *)0)->guise_label];
  bool dressed;
  np_face_keymap keymap;           /* Help > Show Keyboard Mappings: count 0 for none */
  int width, height;
  bool magnify, dm_style, hp10;
  uint32_t *base;                  /* the faceplate, once finished (NULL: failed or stopped) */
  atomic_bool stop;                /* give up: the slot is dropped */
  atomic_bool finished;
  atomic_bool hurry;               /* a resize waits for it: back to the waiter's priority */
  atomic_int tid, nice;            /* the painting thread's id; the waiter's nice value */
  pthread_t thread;
};

static int thread_id(void) { return (int)syscall(SYS_gettid); }

static void *job_main(void *arg) {
  struct np_face_job *j = arg;
  int tid = thread_id();
  atomic_store(&j->tid, tid);
  /* The lowest priority, below the UI and audio: it takes only what the app leaves idle. A
   * waiter that sets hurry before tid was stored is answered here, after the drop. */
  if (!atomic_load(&j->hurry))      /* np_paint_soon's job keeps the caller's priority */
    setpriority(PRIO_PROCESS, (id_t)tid, 19);
  if (atomic_load(&j->hurry))
    setpriority(PRIO_PROCESS, (id_t)tid, atomic_load(&j->nice));
  np_face_layout L;
  int floor_w, floor_x;
  if (!atomic_load(&j->stop) &&
      build_layout(j->face, j->width, j->height, j->overlay, j->dressed ? &j->guise : NULL,
                   j->keymap.count ? &j->keymap : NULL, j->magnify, j->dm_style, j->hp10, &L,
                   &floor_w, &floor_x)) {
    uint32_t *base = malloc((size_t)j->width * j->height * 4);
    if (base && np_face_paint_stoppable(j->face, &L, base, &j->stop))
      j->base = base;
    else
      free(base);
    np_face_layout_free(&L);
  }
  atomic_store_explicit(&j->finished, true, memory_order_release);
  return NULL;
}

static struct np_face_job *job_start(const np_face *f, const np_overlay *overlay,
                                     const np_face_guise *guise, const np_face_keymap *keymap,
                                     int width, int height, bool magnify, const kml_t *kml,
                                     bool soon) {
  struct np_face_job *j = calloc(1, sizeof *j);
  if (!j)
    return NULL;
  if (soon) {                      /* np_paint_soon: at the caller's priority from the start */
    errno = 0;
    int nice = getpriority(PRIO_PROCESS, (id_t)thread_id());
    atomic_store(&j->nice, errno ? 0 : nice);
    atomic_store(&j->hurry, true);
  }
  if (keymap)
    j->keymap = *keymap;
  j->face = f;
  j->overlay = overlay;
  if (guise) {                     /* the guest face stays: a guise change drops the slot first */
    j->dressed = true;
    j->guise = *guise;
    snprintf(j->label, sizeof j->label, "%s", guise->label ? guise->label : "");
    j->guise.label = j->label;
  }
  j->width = width;
  j->height = height;
  j->magnify = magnify;
  j->dm_style = kml->dm_style;
  j->hp10 = kml_hp10(kml);
  pthread_attr_t attr;
  pthread_attr_init(&attr);
  pthread_attr_setstacksize(&attr, 8u << 20);   /* as a main thread's: the painter's frames */
  bool started = !pthread_create(&j->thread, &attr, job_main, j);
  pthread_attr_destroy(&attr);
  if (!started) {
    free(j);
    return NULL;
  }
  return j;
}

/* Stop the job (stop) or wait for it at the caller's priority; either way it is joined and
 * freed, and its faceplate returned (NULL: failed or stopped). */
static uint32_t *job_finish(struct np_face_job *j, bool stop) {
  if (stop)
    atomic_store(&j->stop, true);
  else if (!atomic_load_explicit(&j->finished, memory_order_acquire)) {
    errno = 0;
    int nice = getpriority(PRIO_PROCESS, (id_t)thread_id());
    atomic_store(&j->nice, errno ? 0 : nice);
    atomic_store(&j->hurry, true);
    int tid = atomic_load(&j->tid);
    if (tid)                       /* may be refused (RLIMIT_NICE): then it finishes as it is */
      setpriority(PRIO_PROCESS, (id_t)tid, atomic_load(&j->nice));
  }
  pthread_join(j->thread, NULL);
  uint32_t *base = j->base;
  free(j);
  return base;
}
#endif

void np_face_kept_drop(np_app *a) {
#ifdef NP_FACE_AHEAD
  if (a->kept.job)
    free(job_finish(a->kept.job, true));
#endif
  free(a->kept.base);
  memset(&a->kept, 0, sizeof a->kept);
}
static void kept_drop(np_app *a) { np_face_kept_drop(a); }
/* The Magnify Display a resize to face pick builds with (per orientation). */
static bool face_magnify(const np_app *a, const np_face *pick) {
  return pick == a->face ? a->magnify : a->magnify_by[!landscape(pick)];
}
/* Whether the slot holds (or is painting) the faceplate a resize to width x height shows. */
static bool kept_is(const np_app *a, const np_face *f, int width, int height) {
  return (a->kept.base || a->kept.job) && a->kept.face == f && a->kept.width == width &&
         a->kept.height == height && a->kept.overlay == a->overlay &&
         a->kept.magnify == face_magnify(a, f);
}
static uint32_t *kept_take(np_app *a, const np_face *f, int width, int height) {
  if (!kept_is(a, f, width, height))
    return NULL;
  uint32_t *base = a->kept.base;
#ifdef NP_FACE_AHEAD
  if (a->kept.job)                 /* painted ahead: wait for the rest of it */
    base = job_finish(a->kept.job, false);
#endif
  memset(&a->kept, 0, sizeof a->kept);
  return base;                     /* NULL: the paint ahead failed; the build paints */
}

int np_render_size_kept(np_app *a, int width, int height) {
  if (!a || !a->face)
    return 0;
  const np_face *pick = face_for(a, width, height);
  if (!kept_is(a, pick, width, height))
    return 0;
#ifdef NP_FACE_AHEAD
  if (a->kept.job && !atomic_load_explicit(&a->kept.job->finished, memory_order_acquire))
    return 2;
#endif
  return 1;
}

static bool paint_ahead(np_app *a, int width, int height, bool soon) {
#ifdef NP_FACE_AHEAD
  if (!a || !a->face || width < NP_FACE_MIN_SIZE || height < NP_FACE_MIN_SIZE)
    return false;
  const np_face *pick = face_for(a, width, height);
  if ((width == a->width && height == a->height && pick == a->face) ||
      kept_is(a, pick, width, height))
    return false;                  /* shown, or kept already */
  kept_drop(a);                    /* one extra faceplate at most */
  bool magnify = face_magnify(a, pick);
  np_face_guise g;
  np_face_keymap *m = malloc(sizeof *m);
  struct np_face_job *j = m ? job_start(pick, a->overlay, guise_for(a, pick, &g), keymap_for(a, m),
                                        width, height, magnify, a->kml, soon)
                            : NULL;
  free(m);
  if (!j)
    return false;
  a->kept.job = j;
  a->kept.ahead = true;
  a->kept.face = pick;
  a->kept.overlay = a->overlay;
  a->kept.width = width;
  a->kept.height = height;
  a->kept.magnify = magnify;
  return true;
#else
  (void)a, (void)width, (void)height, (void)soon;
  return false;
#endif
}
bool np_paint_ahead(np_app *a, int width, int height) { return paint_ahead(a, width, height, false); }
bool np_paint_soon(np_app *a, int width, int height) { return paint_ahead(a, width, height, true); }

bool np_set_render_size(np_app *a, int width, int height) {
  if (!a || !a->face)
    return false;
  const np_face *pick = face_for(a, width, height);
  if (width == a->width && height == a->height && pick == a->face)
    return true;
  face_build b;
  /* The other face shows with its orientation's Magnify Display. */
  bool magnify = face_magnify(a, pick);
  uint32_t *reuse = kept_take(a, pick, width, height);
  bool built = build(pick, width, height, a->overlay, a, magnify, a->kml, &reuse, &b);
  free(reuse);                     /* not taken: the build failed before it */
  if (!built)
    return false;
  /* The faces were checked compatible at open, so this cannot fail. */
  if (!apply_kml(a->kml, &b.layout)) {
    build_free(&b);
    return false;
  }
  /* The faceplate being replaced: kept for a resize back (install would free it), unless the
   * slot holds one painted ahead for the other orientation still (a resize within this one, such
   * as a side pane opening): the slot keeps one faceplate. */
  if (a->kept.ahead && (a->kept.width > a->kept.height) != (width > height)) {
    free(a->base);
  } else {
    kept_drop(a);
    a->kept.base = a->base;
    a->kept.face = a->face;
    a->kept.overlay = a->overlay;
    a->kept.width = a->width;
    a->kept.height = a->height;
    a->kept.magnify = a->magnify;
  }
  a->base = NULL;
  if (pick != a->face) {           /* keep the other face for the next resize */
    a->face_alt = a->face;
    a->face = (np_face *)pick;
    a->magnify = magnify;
  }
  install(a, &b);
  build_free(&b);
  return true;
}

bool np_face_rect(struct np_app *a, int width, int height, int rect[5]) {
  if (!a || !a->face || !rect)
    return false;
  const np_face *pick = face_for(a, width, height);
  xform t;
  if (!resolve_xform(pick, width, height, &t, false))
    return false;
  /* the face shown: the compact rectangle or the whole face */
  double x0 = t.ox + (pick->compact ? pick->cx : 0) * t.sx, y0 = t.oy + (pick->compact ? pick->cy : 0) * t.sy;
  *rect++ = (int)lround(x0);
  *rect++ = (int)lround(y0);
  *rect++ = lround(x0 + np_face_design_width(pick) * t.sx) - lround(x0);
  *rect++ = lround(y0 + np_face_design_height(pick) * t.sy) - lround(y0);
  *rect = landscape(pick) ? 'L' : 'P';
  return true;
}
/* app.c: a bitmap skin's magnified digit geometry, coverage and masks. */
void np_bitmap_magnify(np_app *a);


bool np_magnify(const np_app *a) { return a && a->magnify; }

char np_shown_orientation(const np_app *a) {
  if (!a || !a->kml)
    return 0;
  if (a->face)
    return landscape(a->face) ? 'L' : 'P';
  return a->width >= a->height ? 'L' : 'P';
}

bool np_magnify_orientation(const np_app *a, char orientation) {
  return a && (orientation == 'L' || orientation == 'P') && a->magnify_by[orientation == 'P'];
}

void np_set_magnify_orientation(np_app *a, char orientation, bool on) {
  if (!a || (orientation != 'L' && orientation != 'P'))
    return;
  if (orientation == np_shown_orientation(a))
    np_set_magnify(a, on);
  else
    a->magnify_by[orientation == 'P'] = on;
}

void np_magnify_refresh(np_app *a) {
  char shown = np_shown_orientation(a);
  if (shown)
    np_set_magnify(a, a->magnify_by[shown == 'P']);
}

void np_set_magnify(np_app *a, bool on) {
  if (!a)
    return;
  a->magnify = on;
  char shown = np_shown_orientation(a);
  if (shown)
    a->magnify_by[shown == 'P'] = on;
  kept_drop(a);
  if (a->face) {                     /* adaptive: rebuild the resolved face */
    face_build b;
    if (!build(a->face, a->width, a->height, a->overlay, a, on, a->kml, NULL, &b))
      return;                        /* the previous build stays on screen */
    if (!apply_kml(a->kml, &b.layout)) {
      build_free(&b);
      return;
    }
    install(a, &b);
    build_free(&b);
  }
#ifndef NP_LITE_CORE               /* Lite draws the Default faces only: keeps its pages small */
  else
    np_bitmap_magnify(a);            /* a bitmap skin's geometry (app.c) */
#endif
}

/* Compact mode, the face's "compact" rectangle in place of the
 * whole face, in both orientations. */
bool np_has_compact(const np_app *a) {
  return a && a->face && a->face->has_compact && (!a->face_alt || a->face_alt->has_compact);
}

bool np_compact(const np_app *a) { return np_has_compact(a) && a->face->compact; }

void np_set_compact(np_app *a, bool on) {
  if (!np_has_compact(a) || a->face->compact == on)
    return;
  kept_drop(a);                      /* painted at the other design size */
  np_face_set_compact(a->face, on);
  if (a->face_alt)
    np_face_set_compact(a->face_alt, on);
  face_build b;                      /* rebuild at the size shown; the frontend resizes after */
  if (!build(a->face, a->width, a->height, a->overlay, a, a->magnify, a->kml, NULL, &b))
    return;
  if (!apply_kml(a->kml, &b.layout)) {
    build_free(&b);
    return;
  }
  install(a, &b);
  build_free(&b);
}

/* Help > Show Keyboard Mappings. A default face only: the names are laid out in
 * its own keys' places (np_face_apply_keymap). */
bool np_has_keymap_labels(const np_app *a) { return a && a->face && a->kml && a->keymap_offered; }

bool np_keymap_labels(const np_app *a) { return np_has_keymap_labels(a) && a->keymap_shown; }

static void keymap_rebuild(np_app *a) {
  kept_drop(a);                      /* painted with the other names */
  face_build b;
  if (!build(a->face, a->width, a->height, a->overlay, a, a->magnify, a->kml, NULL, &b))
    return;                          /* the previous build stays on screen */
  if (!apply_kml(a->kml, &b.layout)) {
    build_free(&b);
    return;
  }
  install(a, &b);
  build_free(&b);
}

void np_set_keymap_labels(np_app *a, bool on) {
  if (!np_has_keymap_labels(a) || a->keymap_shown == on)
    return;
  a->keymap_shown = on;
  keymap_rebuild(a);
}

void np_keymap_labels_refresh(np_app *a) {
  if (np_keymap_labels(a))
    keymap_rebuild(a);
}

const np_overlay *np_overlay_shown(const np_app *a) { return a ? a->overlay : NULL; }

bool np_set_overlay(np_app *a, np_overlay *overlay, char *error, size_t error_size) {
  if (error && error_size)
    *error = 0;
  if (!a || !a->face) {
    np_overlay_free(overlay);
    if (error && error_size)
      snprintf(error, error_size, "Overlays need an adaptive skin.");
    return false;
  }
  /* The legends must be in the fonts of both faces (the portrait and the landscape one). */
  if (overlay && (!np_overlay_fonts_cover(overlay, a->face, error, error_size) ||
                  (a->face_alt && !np_overlay_fonts_cover(overlay, a->face_alt, error, error_size)))) {
    np_overlay_free(overlay);
    return false;
  }
  kept_drop(a);                      /* the overlay it was painted with may be freed */
  face_build b;
  if (!build(a->face, a->width, a->height, overlay, a, a->magnify, a->kml, NULL, &b)) {
    np_overlay_free(overlay);
    if (error && error_size)
      snprintf(error, error_size, "This skin's faceplate cannot take an overlay.");
    return false;
  }
  /* A board moves the keys it presses onto its buttons and hides the others (overlay.h). */
  if (!apply_kml(a->kml, &b.layout)) {
    build_free(&b);
    np_overlay_free(overlay);
    if (error && error_size)
      snprintf(error, error_size, "This skin's faceplate cannot take an overlay.");
    return false;
  }
  np_overlay_free(a->overlay);
  a->overlay = overlay;
  install(a, &b);
  build_free(&b);
  return true;
}

#endif /* NP_FACE_EMBED */
