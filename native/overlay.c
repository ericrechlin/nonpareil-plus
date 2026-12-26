/* SPDX-License-Identifier: GPL-2.0-or-later */
/* Keyboard overlays: see overlay.h and doc/native/overlay-format.md. */
#include "overlay.h"
#include "face_raster.h"
/* NP_OVERLAY_EMBED leaves out the library and the parts bound to the running
 * calculator, for a host that only reads and draws overlays. */
#ifndef NP_OVERLAY_EMBED
#include "app.h"
#include "calcdef.h"
#include "hp41_module_browser.h"
#include "hp41_ports.h"
#include "platform.h"
#include "proc_capricorn.h"
#include "sha-256.h"
#include "path_trust.h"
#include <libxml/parser.h>
#include <libxml/tree.h>
#endif
#include <ctype.h>
#include <math.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#define OV_MAX_BYTES ((size_t)8 << 20)
#define OV_MAX_TOKENS 64
#define OV_MAX_ELEMENTS 2048
#define OV_MAX_PATH 65536
#define OV_MAX_COLOURS 32
#define OV_MAX_COORD 64.0
#define OV_MAX_INDEX ((size_t)1 << 20)    /* overlays.xml */
#define OV_MAX_ENTRIES 512
#define OV_MAX_GROUPS 64
#define OV_MAX_RELABEL 64
#define OV_FAMILY_MAX 16
#define OV_MAX_BUTTONS 64                 /* NP_FACE_MAX_KEYS */
#define OV_MAX_BOARD 10000.0              /* a board's units */

enum { OV_TEXT = 1, OV_RECT, OV_LINE, OV_PATH };
typedef struct { int key; double dx, dy, front_dy; bool legend, front, wordmark, board; } ov_point;
/* DY is "legend" or "front" (front_dy: "front-N"/"front+N", N ems of the text off that line); wordmark: KEY is "wordmark"; board: KEY is "board", DX and DY the board's units */
typedef struct { int type; ov_point p[3]; } ov_segment; /* p[]: controls then the end point */

typedef struct {
  int kind, source_line;
  ov_point a, b;            /* text/rect: a; line or two-corner rect: a to b */
  double w, h;              /* rect, in key units */
  double radius, width, size;
  double xscale;            /* text: its width's factor ("xscale F", condensed below 1), 1 by default */
  uint32_t fill, stroke;
  int fill_ref, stroke_ref; /* a colour the face supplies ("color NAME #hex face FACECOLOUR"): its index + 1; 0 none */
  int align, weight;
  bool on_keys;             /* "layer keys": drawn over the keys */
  bool fallback;            /* "layer fallback": on the plate, where its relabelled key keeps its top */
  bool replaced;            /* "layer replaced": on the plate, where its relabelled key takes the new top */
  char *text;
  ov_segment *path;
  int path_count, path_cap;
  int button;               /* the button whose art it is (index + 1), drawn pressed with it; 0 none */
} ov_element;

/* A board's button: the box at a (board units) W x H presses the calculator's key code; host is the
   host keyboard's character that presses it too (0 none). */
typedef struct { int code; ov_point a; double w, h, radius; int host; } ov_button;

struct np_overlay {
  char *name, *description, *source;
  char family[OV_FAMILY_MAX];          /* "41", "voyager" or "hp75" */
  int relabel[OV_MAX_RELABEL];         /* keys whose printed top the overlay replaces */
  int relabels;
  bool keep_legends;                   /* "keep legends": the face's legends stay ... */
  int unlabel[OV_MAX_RELABEL];         /* ... but for those over these keys */
  int unlabels;
  int front[OV_MAX_RELABEL];           /* keys whose printed front (a Voyager's blue legend) it replaces */
  int fronts;
  bool unlabel_wordmark;               /* "unlabel wordmark": the face's wordmark goes too */
  bool on_keys;                        /* the layer of the elements that follow */
  bool fallback, replaced;
  bool has_plate, has_edge;
  uint32_t plate, edge;
  int plate_ref, edge_ref;
  /* "ring": its name in the keyboard ring's bottom line, which breaks for it (ring_glyph: its characters,
     for the wordmark's letter spacing) */
  char *ring_text;
  char *ring_glyph[64];
  int ring_glyphs;
  bool ring_wordmark;                  /* "ring wordmark": in the face's wordmark's style and place */
  double ring_size;
  uint32_t ring_fill;
  int ring_ref, ring_weight;
  bool board;                          /* "board W H": the overlay replaces the keys inside the keyboard ring */
  double board_w, board_h;
  ov_button button[OV_MAX_BUTTONS];
  int buttons;
  int art;                             /* the button whose art the elements that follow are (index + 1) */
  char colour_name[OV_MAX_COLOURS][32];
  uint32_t colour_value[OV_MAX_COLOURS];
  char colour_face[OV_MAX_COLOURS][32]; /* the face's colour that replaces it, "" none */
  int colours;
  bool face_colours;                   /* some colour is the face's */
  ov_element *element;
  size_t count, cap;
};

static bool known_family(const char *family) {
  return !strcmp(family, "41") || !strcmp(family, "voyager") || !strcmp(family, "hp75");
}

typedef struct { int line; char *error; size_t error_size; } ctx;
static bool fail(ctx *c, const char *message) {
  if (c->error && c->error_size)
    snprintf(c->error, c->error_size, "line %d: %s", c->line, message);
  return false;
}

/* Split in place; quoted strings keep their content (no escapes). A '#' that
 * is followed by a blank or the line end starts a comment ('#RRGGBB' is a colour). */
static int tokenize(char *p, char **tok, bool *quoted) {
  int n = 0;
  for (;;) {
    while (*p == ' ' || *p == '\t' || *p == '\r')
      p++;
    if (!*p || (*p == '#' && (!p[1] || p[1] == ' ' || p[1] == '\t' || p[1] == '\r')))
      return n;
    if (n == OV_MAX_TOKENS)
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
  if (!s || !*s)
    return false;
  double v = strtod(s, &end);
  if (*end || !isfinite(v) || v < lo || v > hi)
    return false;
  *out = v;
  return true;
}

static bool hex(const char *s, uint32_t *out) {
  size_t n = strlen(s);
  if (s[0] != '#' || (n != 7 && n != 9))
    return false;
  uint32_t v = 0;
  for (size_t i = 1; i < n; i++) {
    int ch = tolower((unsigned char)s[i]), d;
    if (ch >= '0' && ch <= '9') d = ch - '0';
    else if (ch >= 'a' && ch <= 'f') d = ch - 'a' + 10;
    else return false;
    v = v << 4 | (uint32_t)d;
  }
  *out = n == 7 ? 0xff000000u | v : (v >> 8) | (v & 0xffu) << 24;
  return true;
}

/* A colour: #RRGGBB[AA] or a name; ref (when not NULL) receives the name's index + 1 when the face
   supplies it, else 0. */
static bool colour(const np_overlay *o, const char *s, uint32_t *out, int *ref) {
  if (ref)
    *ref = 0;
  if (hex(s, out))
    return true;
  for (int i = 0; i < o->colours; i++)
    if (!strcmp(o->colour_name[i], s)) {
      *out = o->colour_value[i];
      if (ref && o->colour_face[i][0])
        *ref = i + 1;
      return true;
    }
  return false;
}

static char *copy(const char *s) {
  size_t n = strlen(s) + 1;
  char *p = malloc(n);
  if (p)
    memcpy(p, s, n);
  return p;
}

/* "front", or "front-N" / "front+N": N ems of the text (0 to 2) above or below the front legend's line,
   for a front of two lines. */
static bool front_dy(const char *s, double *out) {
  *out = 0;
  if (strncmp(s, "front", 5))
    return false;
  if (!s[5])
    return true;
  double n;
  if ((s[5] != '-' && s[5] != '+') || !number(s + 6, 0, 2, &n))
    return false;
  *out = s[5] == '-' ? -n : n;
  return true;
}

/* KEY DX DY; DY "front" (a text's only) stands where the face prints the key's front legend.
   "wordmark DX DY": DX and DY across the face's wordmark, its ink's box (a text's only). */
static bool point(char **t, ov_point *p, bool text) {
  double key;
  p->front_dy = 0;
  p->board = !strcmp(t[0], "board");     /* "board X Y": in the board's units, from its top left */
  if (p->board) {
    p->key = 0; p->legend = p->front = p->wordmark = false;
    return number(t[1], -OV_MAX_BOARD, OV_MAX_BOARD, &p->dx) && number(t[2], -OV_MAX_BOARD, OV_MAX_BOARD, &p->dy);
  }
  p->wordmark = text && !strcmp(t[0], "wordmark");
  if (p->wordmark) {
    p->key = 0; p->legend = p->front = false;
    return number(t[1], -OV_MAX_COORD, OV_MAX_COORD, &p->dx) && number(t[2], -OV_MAX_COORD, OV_MAX_COORD, &p->dy);
  }
  p->legend = !strcmp(t[2], "legend");   /* at the height of the face's legend over the key */
  p->front = text && front_dy(t[2], &p->front_dy);
  if (!number(t[0], 1, 255, &key) || key != floor(key) || !number(t[1], -OV_MAX_COORD, OV_MAX_COORD, &p->dx) ||
      (!p->legend && !p->front && !number(t[2], -OV_MAX_COORD, OV_MAX_COORD, &p->dy)))
    return false;
  if (p->legend)
    p->dy = -0.5;                        /* above the key, for the fit's sake */
  if (p->front)
    p->dy = 0.8;                         /* on the key */
  p->key = (int)key;
  return true;
}

static ov_element *add(np_overlay *o) {
  if (o->count == OV_MAX_ELEMENTS)
    return NULL;
  bool on_keys = o->on_keys, fallback = o->fallback, replaced = o->replaced;
  if (o->count == o->cap) {
    size_t cap = o->cap ? o->cap * 2 : 64;
    ov_element *e = realloc(o->element, cap * sizeof *e);
    if (!e)
      return NULL;
    o->element = e;
    o->cap = cap;
  }
  ov_element *e = &o->element[o->count++];
  memset(e, 0, sizeof *e);
  e->on_keys = on_keys;
  e->fallback = fallback;
  e->replaced = replaced;
  e->button = o->art;
  return e;
}

/* "M p", "L p", "Q c p", "C c c p" and "Z" from t[i..n); p is "KEY DX DY". */
static bool path_commands(ctx *c, ov_element *e, char **t, int i, int n) {
  while (i < n) {
    int type = !strcmp(t[i], "M") ? 'M' : !strcmp(t[i], "L") ? 'L' : !strcmp(t[i], "Q") ? 'Q'
             : !strcmp(t[i], "C") ? 'C' : !strcmp(t[i], "Z") ? 'Z' : 0;
    int points = type == 'C' ? 3 : type == 'Q' ? 2 : type == 'Z' || !type ? 0 : 1;
    if (!type || i + 1 + 3 * points > n)
      return fail(c, "path takes M p, L p, Q c p, C c c p and Z, a point being KEY DX DY");
    if (!e->path_count && type != 'M')
      return fail(c, "a path starts with M");
    if (e->path_count == e->path_cap) {
      int cap = e->path_cap ? e->path_cap * 2 : 32;
      ov_segment *s;
      if (cap > OV_MAX_PATH || !(s = realloc(e->path, (size_t)cap * sizeof *s)))
        return fail(c, "path too long");
      e->path = s;
      e->path_cap = cap;
    }
    ov_segment *s = &e->path[e->path_count++];
    memset(s, 0, sizeof *s);
    s->type = type;
    for (int k = 0; k < points; k++)
      if (!point(t + i + 1 + 3 * k, &s->p[k], false))
        return fail(c, "bad path point");
    i += 1 + 3 * points;
  }
  return true;
}

/* The keys of a family's keyboard ring, which a board may press: the 41's 11-15, 21-25, 31-35,
   41-44 and 51-84 by four; a Voyager's 11-19 and 10 to 41-49 and 40 (ENTER is 36: no 46). */
static bool family_key(const char *family, int code) {
  int row = code / 10, column = code % 10;
  if (!strcmp(family, "41"))
    return code >= 11 && code <= 84 && column >= 1 && column <= (row <= 3 ? 5 : 4);
  return code >= 10 && code <= 49 && code != 46;
}

/* "button CODE board X Y W H [radius R] [key "C"]": a box of the board that presses key CODE.
   Its box lies on the board and meets no other button's; a key has one button, a host key one. */
static bool button(ctx *c, np_overlay *o, char **t, bool *q, int n) {
  static const char *usage = "button CODE board X Y W H [radius R] [key \"C\"]";
  double code;
  if (!o->board)
    return fail(c, "a button needs a board: board W H before it");
  if (o->buttons == OV_MAX_BUTTONS)
    return fail(c, "at most 64 buttons");
  ov_button *b = &o->button[o->buttons];
  memset(b, 0, sizeof *b);
  if (q[1] || !number(t[1], 1, 255, &code) || code != floor(code) || strcmp(t[2], "board") ||
      !point(t + 2, &b->a, false) || !number(t[5], 0, OV_MAX_BOARD, &b->w) ||
      !number(t[6], 0, OV_MAX_BOARD, &b->h))
    return fail(c, usage);
  b->code = (int)code;
  for (int i = 7; i < n;) {
    if (!strcmp(t[i], "radius") && !q[i] && i + 1 < n && number(t[i + 1], 0, OV_MAX_BOARD, &b->radius))
      i += 2;
    else if (!strcmp(t[i], "key") && !q[i] && i + 1 < n && q[i + 1] && strlen(t[i + 1]) == 1 &&
             t[i + 1][0] > ' ' && t[i + 1][0] < 0x7f && !b->host) {
      b->host = (unsigned char)t[i + 1][0];
      i += 2;
    } else
      return fail(c, usage);
  }
  const double slack = 1e-9;
  if (b->w <= 0 || b->h <= 0 || b->a.dx < -slack || b->a.dy < -slack || b->a.dx + b->w > o->board_w + slack ||
      b->a.dy + b->h > o->board_h + slack)
    return fail(c, "a button's box must have a size and lie on the board");
  for (int i = 0; i < o->buttons; i++) {
    const ov_button *u = &o->button[i];
    char why[96];
    if (u->code == b->code) {
      snprintf(why, sizeof why, "key %d has a button already", b->code);
      return fail(c, why);
    }
    if (b->host && u->host == b->host) {
      snprintf(why, sizeof why, "the host key \"%c\" presses another button already", b->host);
      return fail(c, why);
    }
    if (b->a.dx < u->a.dx + u->w && u->a.dx < b->a.dx + b->w && b->a.dy < u->a.dy + u->h && u->a.dy < b->a.dy + b->h) {
      snprintf(why, sizeof why, "the buttons of keys %d and %d overlap", u->code, b->code);
      return fail(c, why);
    }
  }
  o->art = ++o->buttons;               /* the elements that follow are its art */
  o->on_keys = false;
  o->fallback = o->replaced = false;
  return true;
}

static bool statement(ctx *c, np_overlay *o, char **t, bool *q, int n, bool *have_header) {
  const char *k = t[0];
  if (q[0])
    return fail(c, "statement keyword expected");
  if (!*have_header) {
    double v;
    if (strcmp(k, "overlay") || n != 2 || !number(t[1], 1, 1, &v))
      return fail(c, "an overlay file starts with \"overlay 1\"");
    *have_header = true;
    return true;
  }
  if (!strcmp(k, "name") && n == 2 && q[1])
    return (o->name = copy(t[1])) ? true : fail(c, "out of memory");
  if (!strcmp(k, "description") && n == 2 && q[1])
    return (o->description = copy(t[1])) ? true : fail(c, "out of memory");
  if (!strcmp(k, "model")) {
    /* Face Editor 1.0 wrote model 41 for the HP-41 keyboard. */
    if (n != 2 || strcmp(t[1], "41"))
      return fail(c, "unknown overlay model (expected model 41)");
#ifndef NP_OVERLAY_EMBED
    if (q[1])
      return fail(c, "expected model 41 without quotes");
#endif
    k = "family";
  }
  if (!strcmp(k, "family") && n == 2) {
    if (*o->family || !known_family(t[1]))
      return fail(c, "family 41, voyager or hp75, once");
    strcpy(o->family, t[1]);
    return true;
  }
  if (!strcmp(k, "layer") && n == 2) {
    if (strcmp(t[1], "plate") && strcmp(t[1], "keys") && strcmp(t[1], "fallback") && strcmp(t[1], "replaced"))
      return fail(c, "layer plate, layer keys, layer fallback or layer replaced");
    if (o->board && strcmp(t[1], "plate"))
      return fail(c, "a board hides the keys: it has no keys, fallback or replaced layer");
    o->on_keys = !strcmp(t[1], "keys");
    o->fallback = !strcmp(t[1], "fallback");
    o->replaced = !strcmp(t[1], "replaced");
    o->art = 0;                        /* a button's art ends */
    return true;
  }
  if (!strcmp(k, "board") && n == 3) {
    if (o->board || o->on_keys || !number(t[1], 1, OV_MAX_BOARD, &o->board_w) ||
        !number(t[2], 1, OV_MAX_BOARD, &o->board_h))
      return fail(c, "board W H (1 to 10000 units each), once, and not after layer keys");
    o->board = true;
    return true;
  }
  if (!strcmp(k, "button") && n >= 7)
    return button(c, o, t, q, n);
  if (!strcmp(k, "keep") && n == 2) {
    if (strcmp(t[1], "legends"))
      return fail(c, "keep legends");
    o->keep_legends = true;
    return true;
  }
  if (!strcmp(k, "unlabel") && n == 2 && !strcmp(t[1], "wordmark")) {
    o->unlabel_wordmark = true;
    return true;
  }
  if (!strcmp(k, "unlabel") && n == 2) {
    double key;
    if (o->unlabels == OV_MAX_RELABEL || !number(t[1], 1, 255, &key) || key != floor(key))
      return fail(c, "unlabel KEY");
    o->unlabel[o->unlabels++] = (int)key;
    return true;
  }
  if (!strcmp(k, "relabel") && (n == 2 || (n == 3 && !strcmp(t[2], "front")))) {
    double key;
    bool front = n == 3;                 /* the key's front, not its top */
    if ((front ? o->fronts : o->relabels) == OV_MAX_RELABEL || !number(t[1], 1, 255, &key) || key != floor(key))
      return fail(c, "relabel KEY [front]");
    if (front)
      o->front[o->fronts++] = (int)key;
    else
      o->relabel[o->relabels++] = (int)key;
    return true;
  }
  if (!strcmp(k, "source") && n == 2 && q[1])
    return true;                       /* provenance for people; not used */
  if (!strcmp(k, "color") && (n == 3 || n == 5)) {
    uint32_t v;
    if (o->colours == OV_MAX_COLOURS || strlen(t[1]) > 31 || t[1][0] == '#' || !hex(t[2], &v) ||
        (n == 5 && (strcmp(t[3], "face") || q[4] || strlen(t[4]) > 31)))
      return fail(c, "color NAME #RRGGBB [face FACECOLOR]");
    strcpy(o->colour_name[o->colours], t[1]);
    strcpy(o->colour_face[o->colours], n == 5 ? t[4] : "");   /* the face's colour of that name, where it has one */
    o->face_colours |= n == 5;
    o->colour_value[o->colours++] = v;
    return true;
  }
  if (!strcmp(k, "ring") && (n == 3 || n == 4 || n == 5) && q[n - 1]) {
    static const char *usage = "ring wordmark \"TEXT\" or ring SIZE COLOR [bold|medium] \"TEXT\"";
    if (o->ring_text)
      return fail(c, "one ring name");
    o->ring_wordmark = !strcmp(t[1], "wordmark");
    if (o->ring_wordmark ? n != 3
        : n == 3 || !number(t[1], 0.5, 256, &o->ring_size) || !colour(o, t[2], &o->ring_fill, &o->ring_ref) ||
          (n == 5 && strcmp(t[3], "bold") && strcmp(t[3], "medium")))
      return fail(c, usage);
    o->ring_weight = o->ring_wordmark || (n == 5 && !strcmp(t[3], "bold")) ? NP_FACE_BOLD
                   : n == 5 ? NP_FACE_MEDIUM : NP_FACE_REGULAR;
    const char *s = t[n - 1];
    if (!*s || strlen(s) > 64 || !(o->ring_text = copy(s)))
      return fail(c, "ring text must be 1-64 bytes");
    while (*s) {                       /* its characters, one UTF-8 sequence each */
      size_t len = 1;
      while (s[len] && ((unsigned char)s[len] & 0xc0) == 0x80)
        len++;
      char *g = malloc(len + 1);
      if (!g)
        return fail(c, "out of memory");
      memcpy(g, s, len);
      g[len] = 0;
      o->ring_glyph[o->ring_glyphs++] = g;
      s += len;
    }
    return true;
  }
  if (!strcmp(k, "plate") && (n == 2 || n == 4)) {
    if (!colour(o, t[1], &o->plate, &o->plate_ref) ||
        (n == 4 && (strcmp(t[2], "edge") || !colour(o, t[3], &o->edge, &o->edge_ref))))
      return fail(c, "plate COLOUR [edge COLOUR]");
    o->has_plate = true;
    o->has_edge = n == 4;
    return true;
  }
  if (!strcmp(k, "text") && n >= 8 && n <= 11 && q[n - 1]) {
    ov_element *e = add(o);
    if (!e)
      return fail(c, "too many elements");
    e->kind = OV_TEXT;
    e->xscale = 1;
    if (!point(t + 1, &e->a, true) || !number(t[4], 0.5, 256, &e->size) || !colour(o, t[5], &e->fill, &e->fill_ref))
      return fail(c, "text KEY DX DY SIZE COLOUR ALIGN [bold|medium] [xscale F] \"TEXT\"");
    e->align = !strcmp(t[6], "left") ? NP_FACE_ALIGN_LEFT : !strcmp(t[6], "center") ? NP_FACE_ALIGN_CENTER
             : !strcmp(t[6], "right") ? NP_FACE_ALIGN_RIGHT : -1;
    if (e->align < 0)
      return fail(c, "align must be left, center or right");
    int i = 7;                         /* then a weight, an xscale, in that order */
    if (i < n - 1 && (!strcmp(t[i], "bold") || !strcmp(t[i], "medium")))
      e->weight = !strcmp(t[i++], "bold") ? NP_FACE_BOLD : NP_FACE_MEDIUM;
    if (i < n - 1 && !strcmp(t[i], "xscale")) {
      if (i + 1 >= n - 1 || !number(t[i + 1], 0.25, 4, &e->xscale))
        return fail(c, "text xscale F: 0.25 to 4");
      i += 2;
    }
    if (i != n - 1)
      return fail(c, i == 7 ? "only bold or medium may precede the text"
                            : "text KEY DX DY SIZE COLOUR ALIGN [bold|medium] [xscale F] \"TEXT\"");
    if (!*t[n - 1] || strlen(t[n - 1]) > 64 || !(e->text = copy(t[n - 1])))
      return fail(c, "text must be 1-64 bytes");
    return true;
  }
  if (!strcmp(k, "rect") && n >= 6) {
    ov_element *e = add(o);
    if (!e)
      return fail(c, "too many elements");
    e->kind = OV_RECT;
    double most = !strcmp(t[1], "board") ? OV_MAX_BOARD : OV_MAX_COORD;   /* a board's rect: in its units */
    const char *usage = "rect KEY DX DY (W H | to KEY DX DY) [radius R] [fill COLOUR] [stroke COLOUR WIDTH]";
    bool corners = !strcmp(t[4], "to");
    if (!point(t + 1, &e->a, false) ||
        (corners ? (n < 8 || e->a.board || !point(t + 5, &e->b, false) || e->b.board) :
                   (!number(t[4], -most, most, &e->w) || !number(t[5], -most, most, &e->h))))
      return fail(c, usage);
    for (int i = corners ? 8 : 6; i < n;) {
      if (!strcmp(t[i], "radius") && i + 1 < n && number(t[i + 1], 0, 256, &e->radius))
        i += 2;
      else if (!strcmp(t[i], "fill") && i + 1 < n && colour(o, t[i + 1], &e->fill, &e->fill_ref))
        i += 2;
      else if (!strcmp(t[i], "stroke") && i + 2 < n && colour(o, t[i + 1], &e->stroke, &e->stroke_ref) &&
               number(t[i + 2], 0.01, 256, &e->width))
        i += 3;
      else
        return fail(c, usage);
    }
    return e->fill || e->stroke ? true : fail(c, "a rect needs fill or stroke");
  }
  if (!strcmp(k, "line") && n == 9) {
    ov_element *e = add(o);
    if (!e)
      return fail(c, "too many elements");
    e->kind = OV_LINE;
    if (!point(t + 1, &e->a, false) || !point(t + 4, &e->b, false) || !number(t[7], 0.01, 256, &e->width) ||
        !colour(o, t[8], &e->fill, &e->fill_ref))
      return fail(c, "line KEY DX DY KEY DX DY WIDTH COLOUR");
    return true;
  }
  if (!strcmp(k, "path") && n >= 3) {
    ov_element *e = add(o);
    if (!e)
      return fail(c, "too many elements");
    e->kind = OV_PATH;
    if (!colour(o, t[1], &e->fill, &e->fill_ref))
      return fail(c, "path COLOUR M p L p ... Z");
    return path_commands(c, e, t, 2, n);
  }
  if (!strcmp(k, "path+") && n >= 2) {
    ov_element *e = o->count ? &o->element[o->count - 1] : NULL;
    if (!e || e->kind != OV_PATH)
      return fail(c, "path+ continues a path");
    return path_commands(c, e, t, 1, n);
  }
  return fail(c, "unknown statement");
}

void np_overlay_free(np_overlay *o) {
  if (!o)
    return;
  for (size_t i = 0; i < o->count; i++) {
    free(o->element[i].text);
    free(o->element[i].path);
  }
  free(o->element);
  free(o->ring_text);
  for (int i = 0; i < o->ring_glyphs; i++)
    free(o->ring_glyph[i]);
  free(o->name);
  free(o->description);
  free(o->source);
  free(o);
}

np_overlay *np_overlay_parse(const char *text, size_t length, char *error, size_t error_size) {
  ctx c = {0, error, error_size};
  if (error && error_size)
    *error = 0;
  if (!text || length > OV_MAX_BYTES || memchr(text, 0, length)) {
    fail(&c, "missing overlay text, embedded NUL, or more than 8 MB");
    return NULL;
  }
  np_overlay *o = calloc(1, sizeof *o);
  char *buf = malloc(length + 1);
  if (!o || !buf) {
    free(o); free(buf);
    fail(&c, "out of memory");
    return NULL;
  }
  memcpy(buf, text, length);
  buf[length] = 0;
  bool header = false, ok = true;
  char *p = buf;
  while (p && ok) {
    char *eol = strchr(p, '\n');
    if (eol)
      *eol = 0;
    c.line++;
    if (c.line == 1 && length >= 3 && (unsigned char)p[0] == 0xEF && (unsigned char)p[1] == 0xBB && (unsigned char)p[2] == 0xBF)
      p += 3;                          /* a byte order mark */
    char *tok[OV_MAX_TOKENS];
    bool quoted[OV_MAX_TOKENS];
    int n = tokenize(p, tok, quoted);
    if (n < 0)
      ok = fail(&c, "unterminated string or more than 64 tokens on a line");
    else if (n > 0) {
      size_t before = o->count;
      ok = statement(&c, o, tok, quoted, n, &header);
      if (o->count > before)
        o->element[before].source_line = c.line;
    }
    p = eol ? eol + 1 : NULL;
  }
  free(buf);
  if (ok && !header)
    ok = fail(&c, "an overlay file starts with \"overlay 1\"");
  if (ok && !o->name)
    ok = fail(&c, "the overlay needs a name");
  if (ok && !*o->family)
#ifdef NP_OVERLAY_EMBED
    strcpy(o->family, "41");               /* older HP-41 overlays omit it */
#else
    ok = fail(&c, "the overlay needs its keyboard: family 41, voyager or hp75");
#endif
  if (ok && o->board && o->ring_text)
    ok = fail(&c, "a board has no ring name");
  if (ok && o->board && (o->keep_legends || o->relabels || o->fronts || o->unlabels || o->unlabel_wordmark))
    ok = fail(&c, "a board hides the keys and the face's legends: no keep legends, unlabel or relabel");
  if (ok && o->board && !o->buttons)
    ok = fail(&c, "a board needs a button for each key it presses");
  for (int i = 0; ok && i < o->buttons; i++)
    if (!family_key(o->family, o->button[i].code)) {
      char why[96];
      snprintf(why, sizeof why, "the %s keyboard has no key %d", !strcmp(o->family, "41") ? "HP-41" : "Voyager",
               o->button[i].code);
      ok = fail(&c, why);
    }
  for (size_t i = 0; ok && o->board && i < o->count; i++)
    if (o->element[i].on_keys || o->element[i].fallback || o->element[i].replaced)
      ok = fail(&c, "a board hides the keys: it has no keys, fallback or replaced layer");
  for (size_t i = 0; ok && i < o->count && !o->board; i++) {
    const ov_element *e = &o->element[i];
    bool board = e->a.board || e->b.board;
    for (int k = 0; k < e->path_count; k++)
      board |= e->path[k].p[0].board || e->path[k].p[1].board || e->path[k].p[2].board;
    if (board)
      ok = fail(&c, "a point on the board (board X Y) needs a board W H statement");
  }
  for (size_t i = 0; ok && i < o->count; i++) {
    const ov_element *e = &o->element[i];
    bool relabelled_front = false;
    for (int k = 0; k < o->fronts; k++)
      relabelled_front |= o->front[k] == e->a.key;
    /* A front text is drawn only in place of the key's front legend; a name over the wordmark only
       where the wordmark is gone. */
    if (e->kind == OV_TEXT && e->a.front && !relabelled_front)
      ok = fail(&c, "a text at DY front needs \"relabel KEY front\" for its key");
    else if (e->kind == OV_TEXT && e->a.wordmark && o->keep_legends && !o->unlabel_wordmark)
      ok = fail(&c, "a text at the wordmark needs \"unlabel wordmark\" (with keep legends)");
  }
  if (!ok) {
    np_overlay_free(o);
    return NULL;
  }
  return o;
}

const char *np_overlay_name(const np_overlay *o) { return o && o->name ? o->name : ""; }
bool np_overlay_has_board(const np_overlay *o) { return o && o->board; }
int np_overlay_host_key(const np_overlay *o, int ch) {
  for (int i = 0; o && ch > ' ' && ch < 0x7f && i < o->buttons; i++)
    if (o->button[i].host == ch)
      return o->button[i].code;
  return 0;
}
const char *np_overlay_file_family(const np_overlay *o) { return o ? o->family : ""; }
const char *np_overlay_description(const np_overlay *o) { return o && o->description ? o->description : ""; }

/* The app's own HP-41 keyboard font (native/hp41_keyboard_fonts.c, tools/embed_hp41_keyboard_fonts.py), by weight. */
extern const unsigned char np_hp41_keyboard_font_regular[], np_hp41_keyboard_font_bold[], np_hp41_keyboard_font_medium[];
extern const size_t np_hp41_keyboard_font_regular_size, np_hp41_keyboard_font_bold_size, np_hp41_keyboard_font_medium_size;

/* The font a text of an overlay is drawn in on a face: NULL for the face's own keyboard font, which has all
   its characters; on an HP-41 face whose font lacks one (a faceplate pac's subset, made before the glyph
   was added), the app's own HP-41 keyboard font if it has them all. *covered: whether one of the two does. */
static const unsigned char *text_font(const np_overlay *o, const np_face *face, int weight, const char *text,
                                      bool *covered) {
  size_t size = 0;
  const unsigned char *data = np_face_font_data(face, weight, &size);
  np_raster_font own = {data, size};
  *covered = true;
  if (!text || (data && np_raster_covers(&own, text)))
    return NULL;
#ifndef NP_LITE_CORE
  if (!strcmp(o->family, "41")) {
    np_raster_font app = weight == NP_FACE_BOLD     ? (np_raster_font){np_hp41_keyboard_font_bold, np_hp41_keyboard_font_bold_size}
                         : weight == NP_FACE_MEDIUM ? (np_raster_font){np_hp41_keyboard_font_medium, np_hp41_keyboard_font_medium_size}
                                                    : (np_raster_font){np_hp41_keyboard_font_regular, np_hp41_keyboard_font_regular_size};
    if (np_raster_covers(&app, text))
      return app.data;
  }
#endif
  *covered = false;
  return NULL;
}

bool np_overlay_fonts_cover(const np_overlay *o, const np_face *face, char *error, size_t error_size) {
  if (!o || !face)
    return false;
  bool covered;
  for (size_t i = 0; i < o->count; i++) {
    const ov_element *e = &o->element[i];
    if (e->kind != OV_TEXT)
      continue;
    text_font(o, face, e->weight, e->text, &covered);
    if (!covered) {
      if (error && error_size)
        snprintf(error, error_size, "the legend \"%s\" has a character the keyboard font lacks", e->text);
      return false;
    }
  }
  if (o->ring_text) {
    text_font(o, face, o->ring_weight, o->ring_text, &covered);
    if (!covered) {
      if (error && error_size)
        snprintf(error, error_size, "the ring name \"%s\" has a character the keyboard font lacks", o->ring_text);
      return false;
    }
  }
  return true;
}

static const np_face_box *key_box(const np_face_layout *L, int code) {
  for (int i = 0; i < L->key_count; i++)
    if (L->key_code[i] == code)
      return &L->key[i];
  return NULL;
}

/* The height DY counts in. A key much taller than wide (the landscape ENTER, 39 x 89) is one row high for
   placement, as it is on the portrait face, so that the legends over it keep their distance. */
static double key_h(const np_face_box *b) {
  return b->h > 1.5 * b->w ? 0.85 * b->w : b->h;
}

/* The key a face's legend text stands over: the nearest key below it whose width takes in
   the text's x; 0 for none (a bracket's heading between two keys). */
static int legend_key(const np_face_layout *L, const np_face_draw *d) {
  if (d->tag != NP_FACE_TAG_LEGEND || d->kind != NP_FACE_TEXT)
    return 0;
  int code = 0;
  double top = 0;
  for (int i = 0; i < L->key_count; i++) {
    const np_face_box *b = &L->key[i];
    if (d->x >= b->x && d->x <= b->x + b->w && b->y > d->y && (!code || b->y < top)) {
      code = L->key_code[i];
      top = b->y;
    }
  }
  return code;
}

/* The face's (first) legend text over a key, or NULL. */
static const np_face_draw *face_legend(const np_face_layout *L, int key) {
  for (size_t i = 0; i < L->draw_count; i++)
    if (legend_key(L, &L->draw[i]) == key)
      return &L->draw[i];
  return NULL;
}

/* Where the points that are not a key's stand: mark, the face's wordmark's ink box (x0, y0, x1, y1),
   or NULL when it has none; a board's top left (x, y) and its pixels per unit across and down, kx
   and ky (0: no board; they differ when the board is stretched to fill the ring, apply_board). */
typedef struct { const double *mark; double x, y, kx, ky; bool fit; } ov_where;

/* ENTER is this much wider than the keys beside it on the portrait face, for which DX is given. Right
   of a key much taller than wide (the landscape ENTER, one key wide), DX past 1 counts in that width:
   a word or a mark beside it keeps its size and its distance. Not for lines and frames, whose other
   points lie at other keys, nor for the editor, which shows a point where it is given. */
#define OV_WIDE_KEY (91.6 / 37.6)
#define OV_WORD 3            /* a path of this many outlines is a word, one of fewer a line, a frame or a sign */

static double beside(const ov_where *w, const np_face_box *b, double dx) {
  return w->fit && dx > 1 && key_h(b) < b->h ? OV_WIDE_KEY : 1;
}

static bool place(const np_face_layout *L, const ov_where *w, const ov_point *p, double *x, double *y) {
  const double *mark = w->mark;
  if (p->board) {
    if (!w->kx)
      return false;
    *x = w->x + p->dx * w->kx;
    *y = w->y + p->dy * w->ky;
    return true;
  }
  if (p->wordmark) {
    if (!mark)
      return false;
    *x = mark[0] + p->dx * (mark[2] - mark[0]);
    *y = mark[1] + p->dy * (mark[3] - mark[1]);
    return true;
  }
  const np_face_box *b = key_box(L, p->key);
  if (!b)
    return false;
  double wide = beside(w, b, p->dx);
  *x = wide > 1 ? b->x + b->w + (p->dx - 1) * b->w * wide : b->x + p->dx * b->w;
  if (p->legend) {
    const np_face_draw *legend = face_legend(L, p->key);
    if (!legend)
      return false;
    *y = legend->y;
    return true;
  }
  double h = key_h(b);
  /* Below a tall key is below its bottom (DY counts from there past 1). */
  *y = p->dy > 1 && h < b->h ? b->y + b->h + (p->dy - 1) * h : b->y + p->dy * h;
  return true;
}

static bool relabelled(const np_overlay *o, int key) {
  for (int i = 0; i < o->relabels; i++)
    if (o->relabel[i] == key)
      return true;
  return false;
}

static bool fronted(const np_overlay *o, int key) {
  for (int i = 0; i < o->fronts; i++)
    if (o->front[i] == key)
      return true;
  return false;
}

static bool unlabelled(const np_overlay *o, int key) {
  for (int i = 0; key && i < o->unlabels; i++)
    if (o->unlabel[i] == key)
      return true;
  return false;
}

/* Does the face print this key's top as an item an overlay can drop (tagged key-legend)? */
static bool face_tags_top(const np_face_layout *L, int key) {
  for (size_t i = 0; i < L->draw_count; i++)
    if (L->draw[i].tag == NP_FACE_TAG_KEY_LEGEND && L->draw[i].key == key)
      return true;
  return false;
}

/* An element its face leaves out. A relabelled key takes the overlay's new top
   ("layer keys") only where the face tags its own, to drop: on a face that does not,
   the new top would stand on the printed one, so the key keeps its printing and the
   overlay's fallback ("layer fallback", on the plate: the name as an ordinary legend) is drawn
   instead. A fallback element of a key that is not relabelled is never drawn. The replaced layer
   ("layer replaced", on the plate) is its mirror: drawn only where the face takes the new top, as
   the plate's part of that layout (a legend over the key that the fallback moves elsewhere). */
static bool left_out(const np_overlay *o, const np_face_layout *L, const ov_element *e) {
  if (e->on_keys && !e->a.front)
    return relabelled(o, e->a.key) && !face_tags_top(L, e->a.key);
  if (e->fallback)
    return !relabelled(o, e->a.key) || face_tags_top(L, e->a.key);
  if (e->replaced)
    return !relabelled(o, e->a.key) || !face_tags_top(L, e->a.key);
  return false;
}

/* A face's item the overlay replaces: its legends and wordmark (or, when it keeps the legends,
   those over its unlabelled keys), and the printing on a relabelled key's top or front. */
static bool dropped_item(const np_overlay *o, const np_face_layout *L, const np_face_draw *d) {
  if (d->tag == NP_FACE_TAG_WORDMARK)
    return !o->keep_legends || o->unlabel_wordmark || o->ring_text;
  if (d->tag == NP_FACE_TAG_LEGEND)
    return !o->keep_legends || unlabelled(o, legend_key(L, d));
  if (d->tag == NP_FACE_TAG_KEY_FRONT)
    return fronted(o, d->key);
  return d->tag == NP_FACE_TAG_KEY_LEGEND && relabelled(o, d->key);
}

/* The first of the face's items printing a key's front in one key state: a legend set in several
   pieces (x², a superscript) is replaced once. */
static bool first_front(const np_face_layout *L, size_t i) {
  const np_face_draw *d = &L->draw[i];
  for (size_t j = 0; j < i; j++) {
    const np_face_draw *e = &L->draw[j];
    if (e->tag == NP_FACE_TAG_KEY_FRONT && e->key == d->key && e->key_state == d->key_state &&
        e->when_key == d->when_key && e->when == d->when && e->when_position == d->when_position)
      return false;
  }
  return true;
}

/* A text's em size, size pixels high, its width xscale of that: the face draws a text size pixels per
   em across and yscale times that down. */
static void text_size(np_face_draw *d, double size, double xscale) {
  d->size = size * xscale;
  d->yscale = xscale == 1 ? 0 : 1 / xscale;
}

/* A text at DY "front" in place of the face's front legend d of its key (in each key state, so that
   it travels with the key): the face's height and baseline, DX across the key as anywhere. */
static bool front_draw(const ov_element *e, const np_face_layout *L, const np_face_draw *d, np_face_draw *out) {
  const np_face_box *b = key_box(L, e->a.key);
  if (!b || e->kind != OV_TEXT || !e->a.front || e->a.key != d->key)
    return false;
  *out = *d;
  out->tag = NP_FACE_TAG_NONE;
  out->source_line = e->source_line;
  out->x = b->x + e->a.dx * b->w;
  out->y += e->a.front_dy * e->size * L->overlay_scale;   /* a line of a two-line front */
  text_size(out, e->size * L->overlay_scale, e->xscale);
  out->fill = e->fill; out->align = e->align; out->bold = e->weight; out->text = e->text;
  return true;
}

/* One overlay element as a draw item of layout L; false when it names a key L lacks. Path
   vertices go to memory[*used...]. An element placed on a board takes its sizes in the board's
   units too. */
static bool element_draw(const ov_element *e, const np_face_layout *L, const ov_where *w, np_face_path_vertex *memory, size_t *used,
                         np_face_draw *out) {
  np_face_draw d;
  memset(&d, 0, sizeof d);
  double x, y, x1, y1;
  int outlines = 0;
  for (int k = 0; e->kind == OV_PATH && k < e->path_count; k++)
    outlines += e->path[k].type == 'M';
  ov_where plain = *w;                /* a line or a frame, not a word or a mark: beside() */
  plain.fit = false;
  if (e->kind == OV_LINE || (e->kind == OV_PATH && outlines < OV_WORD) || (e->kind == OV_RECT && e->b.key))
    w = &plain;
  /* A board's sizes: down by ky, across by kx; a corner or a frame by their mean. */
  double scale = e->a.board ? sqrt(w->kx * w->ky) : L->overlay_scale;
  if (e->kind != OV_PATH && !place(L, w, &e->a, &x, &y))
    return false;                     /* a path's points name their own keys */
  if (e->kind == OV_TEXT) {
    d.kind = NP_FACE_TEXT; d.x = x; d.y = y;
    if (e->a.board)
      text_size(&d, e->size * w->ky, e->xscale * w->kx / w->ky);
    else
      text_size(&d, e->size * scale, e->xscale);
    d.fill = e->fill; d.align = e->align; d.bold = e->weight; d.text = e->text;
    if (e->a.legend)
      d.baseline = face_legend(L, e->a.key)->baseline;
  } else if (e->kind == OV_RECT) {
    d.kind = NP_FACE_RECT; d.x = x; d.y = y;
    if (e->b.key) {
      if (!place(L, w, &e->b, &x1, &y1)) return false;
      d.w = x1 - x; d.h = y1 - y;
    } else if (e->a.board) {
      d.w = e->w * w->kx; d.h = e->h * w->ky;
    } else {
      const np_face_box *b = key_box(L, e->a.key);
      d.w = e->w * b->w * beside(w, b, e->a.dx); d.h = e->h * key_h(b);
    }
    if (d.w < 0) { d.x += d.w; d.w = -d.w; }
    if (d.h < 0) { d.y += d.h; d.h = -d.h; }
    d.radius = e->radius * scale; d.width = e->width * scale;
    d.fill = e->fill; d.stroke = e->stroke;
  } else if (e->kind == OV_LINE) {
    if (!place(L, w, &e->b, &x1, &y1))
      return false;
    d.kind = NP_FACE_LINE; d.x = x; d.y = y; d.w = x1 - x; d.h = y1 - y;
    /* a board's by the smaller factor: its round ends reach no further than in the board's units */
    d.width = e->width * (e->a.board ? fmin(w->kx, w->ky) : scale); d.fill = e->fill;
  } else {
    np_face_path_vertex *v = memory + *used;
    int count = 0;
    bool good = true;
    for (int k = 0; k < e->path_count && good; k++) {
      const ov_segment *s = &e->path[k];
      np_face_path_vertex *pv = &v[count];
      double px[3] = {0}, py[3] = {0};
      int points = s->type == 'C' ? 3 : s->type == 'Q' ? 2 : s->type == 'Z' ? 0 : 1;
      for (int m = 0; m < points; m++)
        good = place(L, w, &s->p[m], &px[m], &py[m]) && good;
      if (s->type == 'Z')
        continue;                    /* contours close themselves */
      pv->type = s->type == 'M' ? NP_FACE_PATH_MOVE : s->type == 'L' ? NP_FACE_PATH_LINE
               : s->type == 'Q' ? NP_FACE_PATH_QUAD : NP_FACE_PATH_CUBIC;
      if (s->type == 'C') { pv->cx = px[0]; pv->cy = py[0]; pv->cx1 = px[1]; pv->cy1 = py[1]; pv->x = px[2]; pv->y = py[2]; }
      else if (s->type == 'Q') { pv->cx = px[0]; pv->cy = py[0]; pv->x = px[1]; pv->y = py[1]; }
      else { pv->x = px[0]; pv->y = py[0]; }
      count++;
    }
    if (!good || !count)
      return false;
    d.kind = NP_FACE_PATH; d.fill = e->fill; d.path = v; d.path_count = count;
    d.psx = d.psy = 1;
    *used += (size_t)count;
  }
  d.source_line = e->source_line;
  *out = d;
  return true;
}

/* ---- Fitting the plate's legends on any face (portrait first) ----
   The legends are placed for the portrait face. On another face (the
   landscape one, a stretch) a legend that does not fit there is made smaller about its anchor,
   as little as it takes: it must not run into the legend of another key (a gap of FIT_GAP
   between legends over keys), reach into a key, or extend past the keyboard ring. The legends
   of one key and side shrink together, so they keep one size. On a face where everything fits
   nothing changes. */
#define FIT_GAP 6.0          /* face design px between the legends of two keys; tests/overlay.c */
#define FIT_BASELINE 2.0     /* face design px: two legends this close are on one line */
#define FIT_TOUCH 0.3        /* face design px two inks may overlap, or the ring be crossed by */
#define FIT_CORNER 2.0       /* face design px of a key's round corner a legend's ink box may reach into */
#define FIT_OVER 0.5         /* face design px two ink boxes may share, across and down (tests/overlay.c) */
#define FIT_LINE 2.0         /* face design px between two lines of one key's legend */
#define FIT_LEAST_NAME 0.7   /* the overlay's name is made no smaller than this for a legend beside it */
#define FIT_SMALLEST 4.5     /* design px: no legend is made smaller than this */

typedef struct {
  size_t draw;               /* index in the layout's draw list */
  const ov_element *e;
  double box[4];             /* ink at the overlay's size, relative to the anchor (d.x, d.y) */
  double scale;
  int pin;                   /* shrinking keeps: 0 its anchor, 1 its (group's) ink bottom, -1 its top */
  double pin_y;              /* that height, in layout pixels */
  double least;              /* the smallest factor: FIT_SMALLEST design px, or 1 for one that small already */
  bool legend;               /* centered over its key's column, above or below it */
  double shift;              /* across, to keep its group's middle */
  bool set;                  /* already placed for this face: beside another label, or a line higher */
} fit_text;

/* The baseline of t at factor s (tests/overlay.c: the cap height is 0.729 of the size). */
static double fit_baseline(const fit_text *t, const np_face_draw *d, double s) {
  double y = t->pin ? t->pin_y + (d->y - t->pin_y) * s : d->y;
  return y + 0.729 / 2 * d->size * s;
}

/* A text beside its key's column with another one of the key's at its side of the key, between
   its top and foot: a letter of a label stacked up the gutter (tests/overlay.c: no legend). */
static bool stacked(const np_overlay *o, const ov_element *e) {
  if (e->kind != OV_TEXT || fabs(e->a.dx - 0.5) <= 0.4)
    return false;
  for (size_t i = 0; i < o->count; i++) {
    const ov_element *f = &o->element[i];
    if (f != e && f->kind == OV_TEXT && f->a.key == e->a.key && fabs(f->a.dx - e->a.dx) <= 0.06 &&
        f->a.dy >= 0 && f->a.dy <= 1)
      return true;
  }
  return false;
}

/* The ink of t at factor s (made smaller about its pin, the lines of a key's legend together),
   in layout pixels. */
static void fit_ink(const fit_text *t, const np_face_draw *d, double s, double out[4]) {
  double y = t->pin ? t->pin_y + (d->y - t->pin_y) * s : d->y;
  out[0] = d->x + t->box[0] * s;
  out[2] = d->x + t->box[2] * s;
  out[1] = y + t->box[1] * s;
  out[3] = y + t->box[3] * s;
}

/* t and the other legends of its key and side (t alone, if no legend) as one group. */
static bool fit_together(const fit_text *t, const fit_text *u) {
  return t == u || (t->legend && u->legend && t->e->a.key == u->e->a.key && (t->e->a.dy < 0) == (u->e->a.dy < 0));
}

/* Pin t's group at its ink's foot (dir 1) or top (-1), unshrunk. */
static void fit_pin(fit_text *all, size_t n, const fit_text *t, const np_face_layout *L, int dir) {
  double edge = dir > 0 ? -1e9 : 1e9, ink[4];
  for (size_t j = 0; j < n; j++)
    if (fit_together(t, &all[j]) && all[j].scale == 1) {
      fit_ink(&all[j], &L->draw[all[j].draw], 1, ink);
      edge = dir > 0 ? fmax(edge, ink[3]) : fmin(edge, ink[1]);
    }
  for (size_t j = 0; j < n; j++)
    if (fit_together(t, &all[j]) && all[j].scale == 1 && !all[j].pin) {
      all[j].pin = dir;
      all[j].pin_y = edge;
    }
}

/* The x extent of the keyboard ring at height y: the first and last crossing of the
   frame's outline (its vertices' polygon) with that line. */
static bool ring_span(const np_face_draw *ring, double y, double *left, double *right) {
  if (!ring || ring->kind != NP_FACE_PATH || ring->path_count < 3)
    return false;
  bool found = false;
  const np_face_path_vertex *v = ring->path;
  int n = ring->path_count;
  for (int i = 0; i < n; i++) {
    double ax = ring->px + v[i].x * ring->psx, ay = ring->py + v[i].y * ring->psy;
    int j = (i + 1) % n;
    double bx = ring->px + v[j].x * ring->psx, by = ring->py + v[j].y * ring->psy;
    if ((ay <= y) == (by <= y))
      continue;
    double x = ax + (y - ay) / (by - ay) * (bx - ax);
    if (!found) {
      *left = *right = x;
      found = true;
    } else {
      *left = fmin(*left, x);
      *right = fmax(*right, x);
    }
  }
  return found;
}

static bool meets(const double a[4], const double b[4]) {
  return a[2] > b[0] && a[0] < b[2] && a[3] > b[1] && a[1] < b[3];
}

/* The largest factor (at most limit) at which t keeps clear of a key's well (x0, y0, x1, y1).
   A legend that runs into a key above it shrinks up from its foot, into one below it down
   from its top: away from the key. */
static double fit_clear_of(fit_text *all, size_t n, fit_text *t, const np_face_layout *L, const double k[4],
                           double limit) {
  const np_face_draw *d = &L->draw[t->draw];
  double ink[4];
  fit_ink(t, d, limit, ink);
  if (!meets(ink, k))
    return limit;
  if (!t->pin && t->scale == 1) {
    fit_pin(all, n, t, L, (k[1] + k[3]) / 2 < (ink[1] + ink[3]) / 2 ? 1 : -1);
    fit_ink(t, d, limit, ink);
    if (!meets(ink, k))
      return limit;
  }
  double s = limit;
  for (int i = 0; i < 60 && s >= t->least; i++) {
    s *= 0.97;
    fit_ink(t, d, s, ink);
    if (!meets(ink, k))
      return s;
  }
  return s;
}

/* What the face draws over the plate (its keys and wells, the retainer): the boxes of the
   shapes from `at` on that an overlay shows, smaller than a quarter of the face. */
static size_t covers(const np_face_layout *L, size_t at, double (*box)[4]) {
  size_t n = 0;
  double face = (double)L->width * L->height;
  for (size_t i = at; i < L->draw_count; i++) {
    const np_face_draw *d = &L->draw[i];
    if (d->kind == NP_FACE_TEXT || d->tag == NP_FACE_TAG_OVERLAY_DOWN || d->tag == NP_FACE_TAG_LEGEND ||
        d->tag == NP_FACE_TAG_WORDMARK || d->tag == NP_FACE_TAG_KEY_LEGEND || d->tag == NP_FACE_TAG_KEY_FRONT ||
        d->tag == NP_FACE_TAG_FRAME ||
        d->tag == NP_FACE_TAG_PANEL)
      continue;
    double b[4];
    if (d->kind == NP_FACE_PATH) {
      if (d->path_count < 1)
        continue;
      b[0] = b[2] = d->px + d->path[0].x * d->psx;
      b[1] = b[3] = d->py + d->path[0].y * d->psy;
      for (int k = 1; k < d->path_count; k++) {
        double x = d->px + d->path[k].x * d->psx, y = d->py + d->path[k].y * d->psy;
        b[0] = fmin(b[0], x); b[2] = fmax(b[2], x); b[1] = fmin(b[1], y); b[3] = fmax(b[3], y);
      }
    } else if (d->kind == NP_FACE_LINE) {
      double half = d->width / 2;
      b[0] = fmin(d->x, d->x + d->w) - half; b[2] = fmax(d->x, d->x + d->w) + half;
      b[1] = fmin(d->y, d->y + d->h) - half; b[3] = fmax(d->y, d->y + d->h) + half;
    } else {
      b[0] = d->x; b[1] = d->y; b[2] = d->x + d->w; b[3] = d->y + d->h;
    }
    if ((b[2] - b[0]) * (b[3] - b[1]) > face / 4)
      continue;
    memcpy(box[n++], b, sizeof b);
  }
  return n;
}

/* Whether two ink boxes cover each other by more than a touch. */
static bool over(const double a[4], const double b[4], double s) {
  return fmin(a[2], b[2]) - fmax(a[0], b[0]) > FIT_OVER * s && fmin(a[3], b[3]) - fmax(a[1], b[1]) > FIT_OVER * s;
}

/* The overlay's own straight lines, up (or across), that pass through a box (x0, y0, x1, y1): where each
   begins and ends across (or down). frames: the sides of its rectangles too. */
static size_t fit_strokes(const np_face_layout *L, bool up, bool frames, const double box[4], double (*found)[2],
                          size_t most) {
  size_t n = 0;
  int c = up ? 0 : 1;                                 /* the direction it is narrow in */
  for (size_t i = 0; i < L->draw_count; i++) {
    const np_face_draw *d = &L->draw[i];
    if (!d->source_line || (d->kind == NP_FACE_RECT && !(frames && d->stroke)))
      continue;
    int sides = d->kind == NP_FACE_LINE ? 1 : d->kind == NP_FACE_RECT ? 4 : d->kind == NP_FACE_PATH ? d->path_count : 0;
    int outlines = 0;
    for (int k = 0; d->kind == NP_FACE_PATH && k < sides; k++)
      outlines += d->path[k].type == NP_FACE_PATH_MOVE;
    if (outlines >= OV_WORD)
      continue;
    for (int k = 0; k < sides && n < most; k++) {
      double a[2], b[2], half = d->kind == NP_FACE_PATH && !d->stroke ? 0 : d->width / 2;
      if (d->kind == NP_FACE_PATH) {
        if (!k || d->path[k].type != NP_FACE_PATH_LINE)
          continue;
        a[0] = d->px + d->path[k - 1].x * d->psx; a[1] = d->py + d->path[k - 1].y * d->psy;
        b[0] = d->px + d->path[k].x * d->psx;     b[1] = d->py + d->path[k].y * d->psy;
      } else if (d->kind == NP_FACE_LINE) {
        a[0] = d->x; a[1] = d->y; b[0] = d->x + d->w; b[1] = d->y + d->h;
      } else {                                        /* left, right, top, foot */
        a[0] = d->x + (k == 1 ? d->w : 0); b[0] = d->x + (k == 0 ? 0 : d->w);
        a[1] = d->y + (k == 3 ? d->h : 0); b[1] = d->y + (k == 2 ? 0 : d->h);
      }
      if (fabs(a[c] - b[c]) > L->s || fabs(a[!c] - b[!c]) < 4 * L->s || fmax(a[c], b[c]) + half <= box[c] ||
          fmin(a[c], b[c]) - half >= box[c + 2] || fmax(a[!c], b[!c]) <= box[!c] || fmin(a[!c], b[!c]) >= box[!c + 2])
        continue;
      found[n][0] = fmin(a[c], b[c]) - half;
      found[n++][1] = fmax(a[c], b[c]) + half;
    }
  }
  return n;
}

/* Where a text stands by its key: above it (-1), below it (1), left (-2) or right (2) of it, 0 on it. */
static int fit_side(const ov_element *e) {
  return e->a.dy < 0 ? -1 : e->a.dy > 1 ? 1 : e->a.dx > 0.9 ? 2 : e->a.dx < 0.1 ? -2 : 0;
}

/* Whether two texts of one key are two functions: over it, each in its color, and no slash that joins them. */
static bool fit_functions(const fit_text *a, const fit_text *b, const np_face_draw *da, const np_face_draw *db) {
  return a->e->a.dy < 0 && da->fill != db->fill && a->e->a.dx != b->e->a.dx &&
         strncmp(a->e->text, "\xee\x84\x87", 3) && strncmp(b->e->text, "\xee\x84\x87", 3);
}

/* The texts on one side of a key that are set from their left or right ends (a name's letters and its
   subscript, two functions side by side) stand further apart on the portrait face's keys than on a
   narrower one, where they can run into each other. They move apart there as far as it takes, about their
   middle. Two functions with no room side by side (over ENTER, much narrower on the landscape
   faces) stand on two lines, the left one above, each in the middle of the key. */
static void fit_parts(np_face_layout *L, fit_text *t, size_t n, size_t first, double (*cover)[4], size_t covered) {
  enum { MOST = 16 };
  size_t part[MOST], count = 0;
  int side = fit_side(t[first].e);
  bool ends = false;
  for (size_t i = 0; i < n; i++) {
    if (t[i].e->a.key != t[first].e->a.key || fit_side(t[i].e) != side)
      continue;
    if (i < first || count == MOST)
      return;                                         /* seen with its first one */
    ends = ends || t[i].e->align != NP_FACE_ALIGN_CENTER;
    size_t at = count++;                              /* from the left: by the place, then by the end set there */
    for (; at > 0; at--) {
      const ov_element *e = t[i].e, *p = t[part[at - 1]].e;
      if (p->a.dx < e->a.dx || (p->a.dx == e->a.dx && (p->align == NP_FACE_ALIGN_RIGHT || e->align != NP_FACE_ALIGN_RIGHT)))
        break;
      part[at] = part[at - 1];
    }
    part[at] = i;
  }
  const np_face_box *key = key_box(L, t[first].e->a.key);
  if (!ends || count < 2 || !side || !key)
    return;
  double s = L->s, ink[MOST][4], shift[MOST] = {0}, worst = 0, x0 = 1e9, x1 = -1e9, was0 = 1e9, was1 = -1e9;
  size_t split = 0;
  bool hit = false;
  for (size_t k = 0; k < count; k++) {
    fit_ink(&t[part[k]], &L->draw[t[part[k]].draw], 1, ink[k]);
    shift[k] = k ? shift[k - 1] : 0;
    for (size_t j = 0; j < k; j++) {
      if (!over(ink[j], ink[k], s))
        continue;
      const np_face_draw *dj = &L->draw[t[part[j]].draw], *dk = &L->draw[t[part[k]].draw];
      bool two = fit_functions(&t[part[j]], &t[part[k]], dj, dk);
      double shared = ink[j][2] - ink[k][0];
      hit = true;
      shift[k] = fmax(shift[k], shift[j] + shared + (two ? FIT_GAP : FIT_OVER) * s);
      if (two && shared > worst) {
        worst = shared;
        split = k;
      }
    }
    x0 = fmin(x0, ink[k][0] + shift[k]);
    x1 = fmax(x1, ink[k][2] + shift[k]);
    was0 = fmin(was0, ink[k][0]);
    was1 = fmax(was1, ink[k][2]);
  }
  if (!hit)
    return;
  double center = key->x + key->w / 2.0;
  if (split && x1 - x0 > key->w + 9 * s) {
    double line[2][4] = {{1e9, 1e9, -1e9, -1e9}, {1e9, 1e9, -1e9, -1e9}};
    for (size_t k = 0; k < count; k++) {
      double *l = line[k >= split];
      l[0] = fmin(l[0], ink[k][0]); l[1] = fmin(l[1], ink[k][1]);
      l[2] = fmax(l[2], ink[k][2]); l[3] = fmax(l[3], ink[k][3]);
    }
    double up = line[0][3] - line[1][1] + FIT_LINE * s, foot = line[1][3], ceiling = -1e9;
    for (size_t k = 0; k < covered; k++) {            /* between the key above and this one */
      if (cover[k][2] <= fmin(line[0][0], line[1][0]) || cover[k][0] >= fmax(line[0][2], line[1][2]))
        continue;
      if (cover[k][1] > line[1][1])
        foot = fmin(foot, cover[k][1] - 1.01);
      else if (cover[k][3] < foot)
        ceiling = fmax(ceiling, cover[k][3] + 1.01);
    }
    double rows[4] = {fmin(line[0][0], line[1][0]), line[1][1], fmax(line[0][2], line[1][2]), line[1][3]}, rule[8][2];
    for (size_t k = fit_strokes(L, false, true, rows, rule, 8); k-- > 0;)     /* and over a line that runs along it */
      if (rule[k][0] > (rows[1] + rows[3]) / 2)
        foot = fmin(foot, rule[k][0]);
    double lift = line[1][3] - foot, top = line[0][1] - up - lift;
    double f = top < ceiling ? (foot - ceiling) / (foot - top) : 1;
    for (size_t k = 0; k < count; k++)
      f = fmax(f, t[part[k]].least);
    for (size_t k = 0; k < count; k++) {
      fit_text *a = &t[part[k]];
      np_face_draw *d = &L->draw[a->draw];
      const double *l = line[k >= split];
      d->x = center + (d->x - (l[0] + l[2]) / 2) * f;
      d->y -= lift + (k < split ? up : 0);
      a->pin = 1; a->pin_y = foot; a->scale = f; a->set = true;
    }
    return;
  }
  for (size_t k = 0; k < count; k++) {
    L->draw[t[part[k]].draw].x += shift[k] + (was0 + was1 - x0 - x1) / 2;
    t[part[k]].set = true;
  }
}

/* Whether a text is one of the letters beside key's side (2 right, -2 left): one column up a gutter. */
static bool fit_column(const fit_text *t, int key, int side) {
  return t->e->a.key == key && !t->legend && t->e->align == NP_FACE_ALIGN_CENTER && fit_side(t->e) == side;
}

/* Whether the overlay's line up the gutter runs through a label where it stands, or, if it runs into a key
   there, in the middle of the gutter, where fit_plate would move it. Not the side of a frame, and not a label
   on a patch of its own: that stands on the line on purpose. */
static bool fit_crossed(const np_face_layout *L, const fit_text *t, double middle, double (*cover)[4],
                        size_t covered) {
  double ink[4], rule[1][2], x, y;
  fit_ink(t, &L->draw[t->draw], 1, ink);
  x = (ink[0] + ink[2]) / 2;
  y = (ink[1] + ink[3]) / 2;
  for (size_t i = 0; i < L->draw_count; i++) {
    const np_face_draw *d = &L->draw[i];
    if (d->source_line && d->kind == NP_FACE_RECT && !d->stroke && d->x < x && x < d->x + d->w && d->y < y &&
        y < d->y + d->h)
      return false;
  }
  for (size_t k = 0; k < covered; k++)
    if (meets(ink, cover[k])) {
      ink[0] += middle - x;
      ink[2] += middle - x;
      break;
    }
  return fit_strokes(L, true, false, ink, rule, 1) > 0;
}

/* The label right of one key and the label left of the next share a gutter on a face whose keys stand in
   another order. Where they cover each other, each takes its key's half, as much smaller as that
   needs. Where the overlay's line up the gutter runs through a label, there also alone, it stands on its
   key's side of the line. t[i] is a label on either side. */
static void fit_columns(np_face_layout *L, fit_text *t, size_t n, size_t i, double (*cover)[4], size_t covered) {
  const np_face_box *own = key_box(L, t[i].e->a.key), *a = own, *b = own;
  double s = L->s, ink[4], other[4], wide[2] = {0, 0}, least[2] = {0, 0};
  int side = fit_side(t[i].e), key[2] = {t[i].e->a.key, t[i].e->a.key}, next = -1;
  if (!own || t[i].set || abs(side) != 2 || !fit_column(&t[i], key[0], side))
    return;
  fit_ink(&t[i], &L->draw[t[i].draw], 1, ink);
  for (int k = 0; k < L->key_count; k++) {            /* the key across the gutter from the label */
    const np_face_box *o = &L->key[k];
    double gap = side > 0 ? o->x - (own->x + own->w) : own->x - (o->x + o->w);
    if (gap <= 0 || gap > own->w || o->y >= ink[3] || o->y + o->h <= ink[1])
      continue;
    if (next < 0 || (side > 0 ? o->x < L->key[next].x : o->x > L->key[next].x))
      next = k;
  }
  if (next < 0)
    return;
  *(side > 0 ? &b : &a) = &L->key[next];
  key[side > 0] = L->key_code[next];
  bool hit = false;
  double left = a->x + a->w, right = b->x, middle = (left + right) / 2, line0 = 0, line1 = 0;
  double gutter[4] = {left, 1e9, right, -1e9}, rule[8][2];
  for (size_t k = 0; k < n; k++)
    for (int c = 0; c < 2; c++)
      if (fit_column(&t[k], key[c], c ? -2 : 2)) {
        if (t[k].set)
          return;
        wide[c] = fmax(wide[c], t[k].box[2] - t[k].box[0]);
        least[c] = fmax(least[c], t[k].least);
        fit_ink(&t[k], &L->draw[t[k].draw], 1, ink);
        gutter[1] = fmin(gutter[1], ink[1]);
        gutter[3] = fmax(gutter[3], ink[3]);
        hit = hit || fit_crossed(L, &t[k], middle, cover, covered);
        for (size_t m = 0; m < n && !c && !hit; m++)
          if (fit_column(&t[m], key[1], -2)) {
            fit_ink(&t[m], &L->draw[t[m].draw], 1, other);
            hit = over(ink, other, s);
          }
      }
  if (!hit)
    return;
  for (size_t k = 0; k < covered; k++) {
    const double *c = cover[k];
    if (c[3] <= gutter[1] || c[1] >= gutter[3] || c[2] < a->x || c[0] > b->x + b->w)
      continue;
    if (c[2] - c[0] < 3 * s && c[0] > left && c[2] < right) {
      line0 = c[0];
      line1 = c[2];
    } else if ((c[0] + c[2]) / 2 < middle)
      left = fmax(left, c[2]);
    else
      right = fmin(right, c[0]);
  }
  for (size_t k = fit_strokes(L, true, true, gutter, rule, 8); k-- > 0;) {
    double x0 = rule[k][0], x1 = rule[k][1];
    if (x0 - gutter[0] < 4 * s)                          /* the side of a frame round the key */
      left = fmax(left, x1);
    else if (gutter[2] - x1 < 4 * s)
      right = fmin(right, x0);
    else {
      line0 = line1 > line0 ? fmin(line0, x0) : x0;
      line1 = fmax(line1, x1);
    }
  }
  if (line1 <= line0 && (wide[0] <= 0 || wide[1] <= 0))
    return;                                           /* alone, and only touched by a frame */
  double off = 1 + FIT_TOUCH * s, f = 1, half[2], at[2];     /* clear of the keys as the passes below ask for it */
  left += off;
  right -= off;
  if (line1 > line0) {
    line0 -= off / 2;
    line1 += off / 2;
    if (wide[0] > 0)
      f = fmin(f, (line0 - left) / wide[0]);
    if (wide[1] > 0)
      f = fmin(f, (right - line1) / wide[1]);
  } else
    f = fmin(f, (right - left - 1.5 * s) / (wide[0] + wide[1]));
  for (int c = 0; c < 2; c++)
    half[c] = fmax(least[c], f);
  double space = (right - left - wide[0] * half[0] - wide[1] * half[1]) / 3;
  at[0] = left + space + wide[0] * half[0] / 2;
  at[1] = right - space - wide[1] * half[1] / 2;
  if (line1 > line0) {                                /* at the smallest size rather nearer to the key than on the line */
    at[0] = fmin((left + line0) / 2, line0 - wide[0] * half[0] / 2);
    at[1] = fmax((line1 + right) / 2, line1 + wide[1] * half[1] / 2);
  }
  for (size_t k = 0; k < n; k++)
    for (int c = 0; c < 2; c++)
      if (fit_column(&t[k], key[c], c ? -2 : 2)) {
        L->draw[t[k].draw].x = at[c] - (t[k].box[0] + t[k].box[2]) / 2 * half[c];
        t[k].scale = half[c];
        t[k].set = true;
      }
}

static void vertex_at(const np_face_draw *d, int k, double *x, double *y) {
  *x = d->px + d->path[k].x * d->psx;
  *y = d->py + d->path[k].y * d->psy;
}

static void path_box(const np_face_draw *d, double box[4]) {
  box[0] = box[1] = INFINITY;
  box[2] = box[3] = -INFINITY;
  for (int k = 0; k < d->path_count; k++) {
    double x, y;
    vertex_at(d, k, &x, &y);
    box[0] = fmin(box[0], x); box[2] = fmax(box[2], x); box[1] = fmin(box[1], y); box[3] = fmax(box[3], y);
  }
}

/* A landscape face: its keys are all of one width, and ENTER is taller than wide. */
static bool fit_narrow(const np_face_layout *L) {
  const np_face_box *enter = key_box(L, 41);
  return enter && key_h(enter) < enter->h;
}

/* The labels between two keys stand in the middle of a gutter on the portrait face, whose number keys are wider
   and further apart. At the same share of a landscape face's key they stand against the next key and read as its
   own, or run into it. There all labels on that side of a key move together to the middle, nearer to each other
   where they need to. A legend above or below its key that stands over a gutter moves likewise. Not where
   the overlay draws a line up that gutter, or a sign beside them (an integral with its limits). */
static void fit_middle(np_face_layout *L, fit_text *t, size_t n, size_t first, double (*cover)[4], size_t covered) {
  const np_face_box *own = key_box(L, t[first].e->a.key), *next = NULL;
  const ov_element *e = t[first].e;
  double s = L->s, ink[4], box[4] = {1e9, 1e9, -1e9, -1e9}, rule[8][2], wide = 0;
  int right = e->a.dx > 0.5;
  bool legend = t[first].legend;
  bool centered = e->align == NP_FACE_ALIGN_CENTER;   /* those set from an end: a sign and its digit; a mark below */
  if (!fit_narrow(L) || !own || t[first].set || fabs(e->a.dx - 0.5) <= 0.5 ||
      (!centered && (e->a.dy < 0 || (e->a.dy > 1 && e->a.key / 10 == 8))))
    return;
  for (int k = 0; k < L->key_count; k++) {            /* the key across the gutter */
    const np_face_box *o = &L->key[k];
    double gap = right ? o->x - (own->x + own->w) : own->x - (o->x + o->w);
    if (gap > 0 && gap < own->w && o->y < own->y + own->h && o->y + o->h > own->y && (!next || o->y < next->y))
      next = o;
  }
  if (!next)
    return;
  double edge[2] = {right ? own->x + own->w : next->x + next->w, right ? next->x : own->x};
  double gutter[4] = {edge[0], own->y, edge[1], own->y + own->h};
  for (size_t k = 0; k < covered && !legend; k++) {   /* the keys' wells */
    const double *c = cover[k];
    if (c[1] < gutter[3] && c[3] > gutter[1] && c[0] < gutter[0] && c[2] > gutter[0] && c[2] < gutter[2])
      edge[0] = fmax(edge[0], c[2]);
    if (c[1] < gutter[3] && c[3] > gutter[1] && c[2] > gutter[2] && c[0] < gutter[2] && c[0] > gutter[0])
      edge[1] = fmin(edge[1], c[0]);
  }
  for (size_t i = 0; i < L->draw_count && !legend; i++) {
    const np_face_draw *d = &L->draw[i];
    double sign[4];
    if (d->kind != NP_FACE_PATH || !d->source_line)
      continue;
    path_box(d, sign);
    if (sign[0] > gutter[0] - 3 * s && sign[2] < gutter[2] + 3 * s && sign[1] < gutter[3] && sign[3] > gutter[1] &&
        sign[2] - sign[0] > 2 * s)
      return;
  }
  for (int pass = 0; pass < 2; pass++) {
    double middle = (edge[0] + edge[1]) / 2, center = (box[0] + box[2]) / 2, room = edge[1] - edge[0] - wide;
    double spread = box[2] - box[0] - wide, share = spread > 0 ? fmin(1, fmax(0, room / spread)) : 1;
    for (size_t i = 0; i < n; i++) {
      const ov_element *o = t[i].e;
      bool same = o->a.key == e->a.key && (o->align == NP_FACE_ALIGN_CENTER) == centered && t[i].legend == legend &&
                  (o->a.dx > 0.5) == right && fabs(o->a.dx - 0.5) > (legend ? 0.5 : 0.4) &&
                  (!legend || (o->a.dy < 0) == (e->a.dy < 0)) && (centered || (o->a.dy > 1) == (e->a.dy > 1));
      np_face_draw *d = &L->draw[t[i].draw];
      fit_ink(&t[i], d, 1, ink);
      if (pass && same) {
        double x = (ink[0] + ink[2]) / 2;
        d->x += middle + (x - center) * share - x;
        t[i].set = true;
      } else if (!pass && same) {
        if (i < first || t[i].set)
          return;                                     /* done with its first one */
        wide = fmax(wide, ink[2] - ink[0]);
        box[0] = fmin(box[0], ink[0]); box[1] = fmin(box[1], ink[1]);
        box[2] = fmax(box[2], ink[2]); box[3] = fmax(box[3], ink[3]);
      }
    }
    if (pass)
      break;
    if (legend) {
      gutter[1] = box[1];
      gutter[3] = box[3];
    }
    center = (box[0] + box[2]) / 2;
    bool hit = right ? center > middle + s : center < middle - s;
    for (size_t k = 0; k < covered; k++)
      hit = hit || (box[2] - box[0] < 3 * (edge[1] - edge[0]) && meets(box, cover[k]));
    for (size_t i = 0; i < n; i++)                    /* the next key's own labels there */
      if (key_box(L, t[i].e->a.key) == next && t[i].legend == legend && (t[i].e->a.dx > 0.5) != right &&
          fabs(t[i].e->a.dx - 0.5) > 0.5 && (legend || (t[i].e->a.dy >= 0 && t[i].e->a.dy <= 1)))
        hit = false;
    if (!hit)
      return;
    for (size_t k = fit_strokes(L, true, !legend, gutter, rule, 8); k-- > 0;)
      if (rule[k][0] - gutter[0] < 4 * s)             /* the side of a frame round a key */
        edge[0] = fmax(edge[0], rule[k][1]);
      else if (gutter[2] - rule[k][1] < 4 * s)
        edge[1] = fmin(edge[1], rule[k][0]);
      else
        return;
    double off = legend ? 0 : 1 + FIT_TOUCH * s;
    if (edge[1] - edge[0] > 2 * off + wide) {
      edge[0] += off;
      edge[1] -= off;
    }
  }
}

/* What still overlaps once the legends are fitted. A legend below its key that stands on the legends over
   the next key down (on a face where that key has some) goes beside its key, at its foot. A legend whose foot is
   still a little in its key, at the smallest size, moves up off it. */
static void fit_rest(np_face_layout *L, fit_text *t, size_t n, const double outer[4], double (*cover)[4],
                     size_t covered) {
  double s = L->s, ink[4], other[4];
  for (size_t i = 0; i < n; i++) {
    fit_text *a = &t[i];
    np_face_draw *d = &L->draw[a->draw];
    const np_face_box *key = key_box(L, a->e->a.key);
    if (!a->legend || a->set || !key)
      continue;
    fit_ink(a, d, a->scale, ink);
    bool alone = true, hit = false;
    double depth = 0;
    for (size_t j = 0; j < n; j++) {
      if (j == i)
        continue;
      alone = alone && !fit_together(a, &t[j]);
      fit_ink(&t[j], &L->draw[t[j].draw], t[j].scale, other);
      hit = hit || (t[j].e->a.key != a->e->a.key && t[j].e->a.dy < 0 && over(ink, other, s));
    }
    if (a->e->a.dy > 1 && alone && hit) {
      double left = key->x + key->w + 1, right = 1e9, y = key->y + 0.9 * key_h(key);
      for (int k = 0; k < L->key_count; k++)
        if (L->key[k].x > left && L->key[k].y < key->y + key->h && L->key[k].y + L->key[k].h > key->y)
          right = fmin(right, L->key[k].x - 1);
      double foot[4] = {left, y + a->box[1], right, y + a->box[3]}, rule[8][2], share = 0.8;
      for (size_t k = right < 1e9 ? fit_strokes(L, true, true, foot, rule, 8) : 0; k-- > 0; share = 0.95)
        if (rule[k][0] + rule[k][1] < foot[0] + foot[2])     /* between the frames round the two keys */
          left = fmax(left, rule[k][1]);
        else
          right = fmin(right, rule[k][0]);
      double width = a->box[2] - a->box[0], f = fmin(a->scale, share * (right - left) / width);
      double middle = (a->box[0] + a->box[2]) / 2, box[4] = {(left + right - width * f) / 2, y + a->box[1] * f,
                                                             (left + right + width * f) / 2, y + a->box[3] * f};
      bool room = right < 1e9 && f >= a->least;
      for (size_t j = 0; room && j < n; j++)
        if (j != i) {
          fit_ink(&t[j], &L->draw[t[j].draw], t[j].scale, other);
          room = !meets(box, other);
        }
      if (room) {
        d->x = (left + right) / 2 - middle * f;
        d->y = y;
        a->pin = 0; a->scale = f; a->legend = false; a->set = true;
      }
      continue;
    }
    if (a->e->a.dy >= 0 || a->scale == 1)
      continue;
    for (size_t j = 0; j < n; j++) {                  /* with all of its key's legends on that side */
      if (!fit_together(a, &t[j]))
        continue;
      fit_ink(&t[j], &L->draw[t[j].draw], t[j].scale, other);
      for (size_t k = 0; k < covered; k++)
        if (cover[k][1] > other[1] && cover[k][1] < other[3] && cover[k][0] < other[2] && cover[k][2] > other[0])
          depth = fmax(depth, other[3] - cover[k][1]);
    }
    if (depth <= FIT_OVER * s || depth > 3 * s)
      continue;
    bool room = true;
    for (size_t j = 0; room && j < n; j++)
      if (fit_together(a, &t[j])) {
        fit_ink(&t[j], &L->draw[t[j].draw], t[j].scale, other);
        other[1] -= depth; other[3] -= depth;
        room = other[1] >= outer[1];
        for (size_t k = 0; room && k < covered; k++)
          room = cover[k][1] > other[1] || !meets(other, cover[k]);
      }
    for (size_t j = 0; room && j < n; j++)
      if (fit_together(a, &t[j])) {
        L->draw[t[j].draw].y -= depth;
        t[j].pin_y -= depth;
      }
  }
}

static void fit_plate(const np_face *face, np_face_layout *L, fit_text *t, size_t n, const np_face_draw *ring,
                      const double frame[4], double (*cover)[4], size_t covered) {
  if (!face || !n)
    return;
  const np_face_draw **items = malloc(n * sizeof *items);
  double *boxes = malloc(n * 4 * sizeof *boxes);
  bool measured = items && boxes;
  for (size_t i = 0; measured && i < n; i++)
    items[i] = &L->draw[t[i].draw];
  measured = measured && np_face_text_inks(face, items, n, boxes);
  for (size_t i = 0; measured && i < n; i++) {
    const np_face_draw *d = items[i];
    for (int k = 0; k < 4; k++)
      t[i].box[k] = boxes[4 * i + k] - (k % 2 ? d->y : d->x);
    t[i].scale = 1;
    t[i].least = fmin(1, FIT_SMALLEST / t[i].e->size);
  }
  free(items);
  free(boxes);
  if (!measured)
    return;
  double s = L->s, gap = FIT_GAP * s, line = FIT_BASELINE * s, corner = FIT_CORNER * s;
  double touch = FIT_TOUCH * s;
  double outer[4] = {frame[0], frame[1], frame[2], frame[3]};   /* the ring's outer box */
  if (ring && ring->kind == NP_FACE_PATH && ring->path_count > 0) {
    outer[0] = outer[2] = ring->px + ring->path[0].x * ring->psx;
    outer[1] = outer[3] = ring->py + ring->path[0].y * ring->psy;
    for (int k = 1; k < ring->path_count; k++) {
      double x = ring->px + ring->path[k].x * ring->psx, y = ring->py + ring->path[k].y * ring->psy;
      outer[0] = fmin(outer[0], x); outer[2] = fmax(outer[2], x);
      outer[1] = fmin(outer[1], y); outer[3] = fmax(outer[3], y);
    }
  }
  for (size_t i = 0; i < n; i++)
    fit_columns(L, t, n, i, cover, covered);
  for (size_t i = 0; i < n; i++)
    fit_middle(L, t, n, i, cover, covered);
  for (size_t i = 0; i < n; i++)
    fit_parts(L, t, n, i, cover, covered);
  /* A label beside its key (up the gutter between two keys) that runs into a key moves to the
     middle of the gutter: one face's gutters are narrower than another's. */
  for (size_t i = 0; i < n; i++) {
    fit_text *a = &t[i];
    np_face_draw *d = &L->draw[a->draw];
    if (a->set || a->legend || fabs(a->e->a.dx - 0.5) <= 0.4 || a->e->align != NP_FACE_ALIGN_CENTER)
      continue;                                       /* a legend, text on its key's column, a name */
    double ink[4], mid;
    fit_ink(a, d, 1, ink);
    mid = (ink[0] + ink[2]) / 2;
    bool hits = false;
    double left = -1e9, right = 1e9;
    for (size_t k = 0; k < covered; k++) {
      const double *c = cover[k];
      if (c[3] <= ink[1] || c[1] >= ink[3])
        continue;
      hits = hits || meets(ink, c);
      if ((c[0] + c[2]) / 2 < mid)
        left = fmax(left, c[2]);
      else
        right = fmin(right, c[0]);
    }
    double l0, r0, l1, r1;                          /* beside the last key of a row: between it and the ring */
    if (hits && (left <= -1e9) != (right >= 1e9) && ring_span(ring, ink[1], &l0, &r0) &&
        ring_span(ring, ink[3], &l1, &r1)) {
      if (left <= -1e9)
        left = fmax(l0, l1);
      else
        right = fmin(r0, r1);
    }
    if (hits && left > -1e9 && right < 1e9 && right > left)
      d->x += (left + right) / 2 - mid;
  }
  /* Lettering in the ring's line under the last row (keys 81-84, left-aligned below the key,
     as the .nov files have it), placed for the bundled portrait, that runs into its key's
     well on another face moves down clear of it where the ring leaves room, before it is made
     smaller (CLR and DEC were drawn at the smallest size on Adaptive). It stays
     above the ring's stroke, so on the bundled portrait, where it sits on that line, it never moves. */
  for (size_t i = 0; i < n; i++) {
    fit_text *a = &t[i];
    np_face_draw *d = &L->draw[a->draw];
    if (a->e->align != NP_FACE_ALIGN_LEFT || a->e->a.dy < 1.1 || a->e->a.key / 10 != 8 || outer[3] <= outer[1])
      continue;
    double ink[4], drop = 0;
    fit_ink(a, d, 1, ink);
    for (size_t k = 0; k < covered; k++) {         /* a key or well above it that it reaches into */
      const double *c = cover[k];
      if (c[0] + corner < ink[2] && c[2] - corner > ink[0] && c[1] < ink[1] && c[3] + 1 > ink[1])
        drop = fmax(drop, c[3] + 1.01 - ink[1]);
    }
    double floor = outer[3] - (ring ? ring->width : 0) - touch;
    if (drop <= 0 || ink[3] + drop > floor)
      continue;
    bool clear = true;                              /* and into nothing else of the face */
    double moved[4] = {ink[0], ink[1] + drop, ink[2], ink[3] + drop};
    for (size_t k = 0; clear && k < covered; k++)
      clear = !meets(moved, cover[k]);
    if (!clear)
      continue;
    d->y += drop;
    if (a->pin)
      a->pin_y += drop;
  }
  for (int pass = 0; pass < 12; pass++) {
    bool changed = false;
    for (size_t i = 0; i < n; i++) {
      fit_text *a = &t[i];
      const np_face_draw *da = &L->draw[a->draw];
      double limit = a->scale, ia[4], ib[4];
      for (size_t k = 0; k < covered; k++) {        /* clear of the keys, their wells, the retainer, */
        const double *c = cover[k];                  /* but for their round corners */
        double across[4] = {c[0] + corner, c[1] - 1, c[2] - corner, c[3] + 1};   /* and a pixel off */
        double down[4] = {c[0] - 1, c[1] + corner, c[2] + 1, c[3] - corner};
        if (across[2] > across[0])
          limit = fit_clear_of(t, n, a, L, across, limit);
        if (down[3] > down[1])
          limit = fit_clear_of(t, n, a, L, down, limit);
      }
      if (outer[3] > outer[1]) {                     /* not above the ring's top or below its foot */
        double above[4] = {-1e6, -1e6, 1e6, outer[1] - touch}, below[4] = {-1e6, outer[3] + touch, 1e6, 1e6};
        limit = fit_clear_of(t, n, a, L, above, limit);
        limit = fit_clear_of(t, n, a, L, below, limit);
      }
      fit_ink(a, da, limit, ia);                    /* inside the ring */
      double l0, r0, l1, r1;
      bool spans = ring_span(ring, ia[1], &l0, &r0) && ring_span(ring, ia[3], &l1, &r1);
      if (!spans && frame[2] > frame[0]) {          /* a ring of rectangles: inside their box */
        l0 = l1 = frame[0];
        r0 = r1 = frame[2];
        spans = true;
      }
      if (spans) {
        double left = fmax(l0, l1) - touch, right = fmin(r0, r1) + touch;
        for (int k = 0; k < 60 && limit >= a->least &&
                        (da->x + a->box[0] * limit < left || da->x + a->box[2] * limit > right); k++)
          limit *= 0.97;
      }
      for (size_t j = 0; j < n; j++) {               /* clear of the other keys' legends */
        fit_text *b = &t[j];
        const np_face_draw *db = &L->draw[b->draw];
        bool same_line = fabs(fit_baseline(a, da, a->scale) - fit_baseline(b, db, b->scale)) <= line;
        /* On one key, only two legends side by side on a line (two functions, two colours) keep a
           gap; a slash between them is part of them (tests/overlay.c fit_crowded). */
        if (j == i || (b->e->a.key == a->e->a.key &&
                       (!a->legend || !b->legend || !same_line || da->fill == db->fill ||
                        !strcmp(a->e->text, "\xee\x84\x87") || !strcmp(b->e->text, "\xee\x84\x87"))))
          continue;
        fit_ink(a, da, a->scale, ia);
        fit_ink(b, db, b->scale, ib);
        double vgap = fmax(ib[1] - ia[3], ia[1] - ib[3]);
        if (same_line)
          vgap = 0;
        double need = a->legend && b->legend ? gap : 0;
        if (vgap >= need && (need > 0 || vgap > -touch))
          continue;
        /* Two labels (letters stacked up a gutter, a word beside a key) that only touch, or meet
           one above the other, are as the overlay draws them. */
        double hover = fmin(ia[2], ib[2]) - fmax(ia[0], ib[0]);
        if (need == 0 && (hover <= touch || hover > -vgap))
          continue;
        double h = sqrt(fmax(0, need * need - fmax(0, vgap) * fmax(0, vgap)));
        bool a_left = ia[0] + ia[2] < ib[0] + ib[2];
        const fit_text *lt = a_left ? a : b, *rt = a_left ? b : a;
        const np_face_draw *dl = a_left ? da : db, *dr = a_left ? db : da;
        const double *il = a_left ? ia : ib, *ir = a_left ? ib : ia;
        if (ir[0] - il[2] >= h)
          continue;
        /* both at factor f: dr->x + rt->box[0] f - dl->x - lt->box[2] f >= h */
        double span = lt->box[2] - rt->box[0];
        if (span <= 0)
          continue;
        double f = (dr->x - dl->x - h) / span;
        if (f < limit)
          limit = fmax(f, a->least * 0.99);
      }
      if (limit < a->least)
        limit = a->least;
      if (limit < a->scale - 1e-9) {
        a->scale = limit;
        for (size_t j = 0; j < n; j++)               /* the legends of one key and side shrink together */
          if (fit_together(a, &t[j]) && t[j].scale > limit)
            t[j].scale = limit;
        changed = true;
      }
    }
    if (!changed)
      break;
  }
  fit_rest(L, t, n, outer, cover, covered);
  for (size_t i = 0; i < n; i++) {             /* a key's legends on one side keep their middle */
    if (!t[i].legend || t[i].scale == 1)
      continue;
    bool one = true;                            /* and those of one color, one legend, their proportions */
    double most = 0, before[2] = {1e9, -1e9}, after[2] = {1e9, -1e9}, ink[4];
    for (size_t j = 0; j < n; j++)
      if (fit_together(&t[i], &t[j])) {
        fit_ink(&t[j], &L->draw[t[j].draw], 1, ink);
        before[0] = fmin(before[0], ink[0]); before[1] = fmax(before[1], ink[2]);
        fit_ink(&t[j], &L->draw[t[j].draw], t[j].scale, ink);
        after[0] = fmin(after[0], ink[0]); after[1] = fmax(after[1], ink[2]);
        one = one && L->draw[t[j].draw].fill == L->draw[t[i].draw].fill;
        most = fmax(most, t[j].scale);
      }
    t[i].shift = one ? (L->draw[t[i].draw].x - (before[0] + before[1]) / 2) * (most - 1)
                     : (before[0] + before[1] - after[0] - after[1]) / 2;
  }
  for (size_t i = 0; i < n; i++) {
    np_face_draw *d = &L->draw[t[i].draw];
    double ink[4];
    d->x += t[i].shift;
    fit_ink(&t[i], d, t[i].scale, ink);
    d->y = ink[1] - t[i].box[1] * t[i].scale;   /* its pin stays */
    d->size *= t[i].scale;
  }
}

/* The ink box (x0, y0, x1, y1) of the face's wordmark, its items tagged "wordmark" (lettering drawn
   as paths or as text); false when the face has none. */
static bool wordmark_box(const np_face *face, const np_face_layout *L, double box[4]) {
  bool found = false;
  for (size_t i = 0; i < L->draw_count; i++) {
    const np_face_draw *d = &L->draw[i];
    if (d->tag != NP_FACE_TAG_WORDMARK)
      continue;
    double b[4];
    if (d->kind == NP_FACE_PATH) {
      if (d->path_count < 1)
        continue;
      b[0] = b[2] = d->px + d->path[0].x * d->psx;
      b[1] = b[3] = d->py + d->path[0].y * d->psy;
      for (int k = 1; k < d->path_count; k++) {
        double x = d->px + d->path[k].x * d->psx, y = d->py + d->path[k].y * d->psy;
        b[0] = fmin(b[0], x); b[2] = fmax(b[2], x); b[1] = fmin(b[1], y); b[3] = fmax(b[3], y);
      }
    } else if (d->kind == NP_FACE_TEXT) {
      const np_face_draw *items[1] = {d};
      if (!face || !np_face_text_inks(face, items, 1, b) || b[2] <= b[0])
        continue;                     /* a blank (the dot's spacing) has no ink */
    } else if (d->kind == NP_FACE_LINE) {
      double half = d->width / 2;
      b[0] = fmin(d->x, d->x + d->w) - half; b[2] = fmax(d->x, d->x + d->w) + half;
      b[1] = fmin(d->y, d->y + d->h) - half; b[3] = fmax(d->y, d->y + d->h) + half;
    } else {
      b[0] = d->x; b[1] = d->y; b[2] = d->x + d->w; b[3] = d->y + d->h;
    }
    if (!found)
      memcpy(box, b, sizeof b);
    box[0] = fmin(box[0], b[0]); box[1] = fmin(box[1], b[1]);
    box[2] = fmax(box[2], b[2]); box[3] = fmax(box[3], b[3]);
    found = true;
  }
  return found;
}

/* The box (x0, y0, x1, y1) of a draw item's shape, in layout pixels. */
static void item_box(const np_face_draw *d, double b[4]) {
  if (d->kind == NP_FACE_PATH && d->path_count > 0) {
    b[0] = b[2] = d->px + d->path[0].x * d->psx;
    b[1] = b[3] = d->py + d->path[0].y * d->psy;
    for (int k = 1; k < d->path_count; k++) {
      double x = d->px + d->path[k].x * d->psx, y = d->py + d->path[k].y * d->psy;
      b[0] = fmin(b[0], x); b[2] = fmax(b[2], x); b[1] = fmin(b[1], y); b[3] = fmax(b[3], y);
    }
  } else if (d->kind == NP_FACE_LINE) {
    double half = d->width / 2;
    b[0] = fmin(d->x, d->x + d->w) - half; b[2] = fmax(d->x, d->x + d->w) + half;
    b[1] = fmin(d->y, d->y + d->h) - half; b[3] = fmax(d->y, d->y + d->h) + half;
  } else {
    b[0] = d->x; b[1] = d->y; b[2] = d->x + d->w; b[3] = d->y + d->h;
  }
}

/* A board's button pressed: its art a little lower (BOARD_TRAVEL of its height, a pixel at least)
   and darker, under a shade (nui/overlays/README.md). */
#define BOARD_TRAVEL 0.05
#define BOARD_DARKER 0.88
#define BOARD_SHADE 0x30000000u

static uint32_t darker(uint32_t c) {
  uint32_t out = c & 0xff000000u;
  for (int shift = 0; shift < 24; shift += 8)
    out |= (uint32_t)lround(((c >> shift) & 255) * BOARD_DARKER) << shift;
  return out;
}

/* The pixel box of button b on the board at w. */
static np_face_box button_box(const ov_button *b, const ov_where *w) {
  double x0 = w->x + b->a.dx * w->kx, y0 = w->y + b->a.dy * w->ky;
  double x1 = w->x + (b->a.dx + b->w) * w->kx, y1 = w->y + (b->a.dy + b->h) * w->ky;
  return (np_face_box){(int)lround(x0), (int)lround(y0), (int)lround(x1) - (int)lround(x0),
                       (int)lround(y1) - (int)lround(y0)};
}

static double button_travel(const np_face_box *box) {
  return fmax(1, round(BOARD_TRAVEL * box->h));
}

/* d as drawn while key code is up (pressed false) or held (true: travel lower, darker). */
static np_face_draw key_state(np_face_draw d, int code, bool pressed, double travel) {
  d.when_key = true;
  d.key = code;
  d.key_state = pressed;
  if (pressed) {
    d.y += travel;
    d.py += travel;
    if (d.fill) d.fill = darker(d.fill);
    if (d.fill2) d.fill2 = darker(d.fill2);
    if (d.stroke) d.stroke = darker(d.stroke);
  }
  return d;
}

/* A board (nui/overlays/README.md): the keyboard ring is drawn again over the face's keys,
   the board fitted inside it, its buttons press their keys (the layout's key boxes become the
   buttons') and the other keys in the ring are hidden: no box, so no press reaches them. */
/* A key's center inside the ring's box. */
static bool in_ring(const np_face_box *k, const double ring[4]) {
  double cx = k->x + k->w / 2.0, cy = k->y + k->h / 2.0;
  return k->w > 0 && cx >= ring[0] && cx <= ring[2] && cy >= ring[1] && cy <= ring[3];
}

/* A key a board leaves: in the ring, and not one of the family's keyboard (the 41's ON, USER, PRGM
   and ALPHA, which the landscape faces put in the ring). It keeps its box, and its items (those
   after the ring that lie within its cover, its legends' room above it included) are drawn again
   over the ring. The index of the key whose item draw item i is, or -1. */
static int kept_item(const np_overlay *o, const np_face_layout *L, const double ring[4], size_t after, size_t i) {
  const np_face_draw *d = &L->draw[i];
  if (i <= after || dropped_item(o, L, d))          /* only what is drawn after the ring */
    return -1;
  double b[4];
  item_box(d, b);
  double x = (b[0] + b[2]) / 2, y = (b[1] + b[3]) / 2, best = 1e300, centre = 1e300;
  int key = -1;
  for (int k = 0; k < L->key_count; k++) {     /* the key nearest the item's middle: its own */
    const np_face_box *c = L->key_cover[k].w > 0 ? &L->key_cover[k] : &L->key[k];
    if (c->w <= 0)
      continue;
    double dx = fmax(fmax(c->x - x, x - (c->x + c->w)), 0), dy = fmax(fmax(c->y - y, y - (c->y + c->h)), 0);
    double far = hypot(dx, dy), mid = hypot(x - (c->x + c->w / 2.0), y - (c->y + c->h / 2.0));
    if (far < best - 1e-9 || (far < best + 1e-9 && mid < centre)) {
      best = far;
      centre = mid;
      key = k;
    }
  }
  if (key < 0 || !in_ring(&L->key[key], ring) || family_key(o->family, L->key_code[key]))
    return -1;
  const np_face_box *c = L->key_cover[key].w > 0 ? &L->key_cover[key] : &L->key[key];
  double side = 0.3 * c->h, above = 0.6 * c->h;   /* its well and the legend over it, no more */
  return b[0] >= c->x - side && b[2] <= c->x + c->w + side && b[1] >= c->y - above && b[3] <= c->y + c->h + side
             ? key : -1;
}

/* How far a board may stretch to fill the inside of the ring: its units at most this much longer one
   way than the other (nui/overlays/README.md). The portrait faces need a few percent; a ring much
   wider or taller than the board (the landscape faces) leaves the extra room around it. */
#define BOARD_STRETCH 1.15
#define BOARD_FILLS 0.04

/* The box of a board's art in its units: its rects, lines, paths and buttons, and its texts' anchors. */
static void board_art(const np_overlay *o, double a[4]) {
  a[0] = a[1] = HUGE_VAL;
  a[2] = a[3] = -HUGE_VAL;
#define ART(X, Y) (a[0] = fmin(a[0], X), a[1] = fmin(a[1], Y), a[2] = fmax(a[2], X), a[3] = fmax(a[3], Y))
  for (size_t i = 0; i < o->count; i++) {
    const ov_element *e = &o->element[i];
    if (e->kind == OV_PATH) {
      for (int k = 0; k < e->path_count; k++)
        for (int m = 0; m < 3; m++)
          if (e->path[k].p[m].board)
            ART(e->path[k].p[m].dx, e->path[k].p[m].dy);
      continue;
    }
    if (!e->a.board)
      continue;
    ART(e->a.dx, e->a.dy);
    if (e->kind == OV_RECT)
      ART(e->a.dx + e->w, e->a.dy + e->h);
    else if (e->kind == OV_LINE && e->b.board)
      ART(e->b.dx, e->b.dy);
  }
  for (int b = 0; b < o->buttons; b++) {
    const ov_button *u = &o->button[b];
    ART(u->a.dx, u->a.dy);
    ART(u->a.dx + u->w, u->a.dy + u->h);
  }
#undef ART
}

/* Whether the box b (pixels) lies inside the panel, the face's area inside the ring, as its outline
   (its path items) runs: at each of a few heights over b, between the outline's sides. A face whose
   panel is no path has only its box. */
static bool in_panel(const np_face_layout *L, const double b[4]) {
  enum { ROWS = 24 };
  for (int r = 0; r <= ROWS; r++) {
    double y = b[1] + (b[3] - b[1]) * (r == 0 ? 0.001 : r == ROWS ? 0.999 : (double)r / ROWS);
    double left = HUGE_VAL, right = -HUGE_VAL;
    bool paths = false;
    for (size_t i = 0; i < L->draw_count; i++) {
      const np_face_draw *d = &L->draw[i];
      double l, rr;
      if (d->tag != NP_FACE_TAG_PANEL || d->kind != NP_FACE_PATH)
        continue;
      paths = true;
      if (ring_span(d, y, &l, &rr)) {
        left = fmin(left, l);
        right = fmax(right, rr);
      }
    }
    if (!paths)
      return true;
    if (b[0] < left - 0.5 || b[2] > right + 0.5)
      return false;
  }
  return true;
}

static bool apply_board(const np_overlay *o, np_face_layout *L, ov_where *w) {
  double ring[4] = {0, 0, 0, 0}, panel[4] = {HUGE_VAL, HUGE_VAL, -HUGE_VAL, -HUGE_VAL};
  size_t plate_items = 0, dropped = 0, vertices = 0, art = 0, after = 0;
  bool found = false;
  for (size_t i = 0; i < L->draw_count; i++) {
    const np_face_draw *d = &L->draw[i];
    if (d->tag == NP_FACE_TAG_FRAME || d->tag == NP_FACE_TAG_PANEL) {
      after = i;
      double b[4];
      item_box(d, b);
      if (!found)
        memcpy(ring, b, sizeof b);
      ring[0] = fmin(ring[0], b[0]); ring[1] = fmin(ring[1], b[1]);
      ring[2] = fmax(ring[2], b[2]); ring[3] = fmax(ring[3], b[3]);
      if (d->tag == NP_FACE_TAG_PANEL) {
        panel[0] = fmin(panel[0], b[0]); panel[1] = fmin(panel[1], b[1]);
        panel[2] = fmax(panel[2], b[2]); panel[3] = fmax(panel[3], b[3]);
      }
      found = true;
      plate_items++;
    } else if (dropped_item(o, L, d))
      dropped++;
  }
  if (!found || ring[2] <= ring[0] || ring[3] <= ring[1])
    return false;
  /* The board fills the inside of the ring (the panel; on a face with no panel, the ring's box),
     stretched by up to BOARD_STRETCH to do so, in the middle. Then it is made smaller, as little as it
     takes, until its art lies inside the ring's outline (the 41's narrows toward the bottom). */
  if (panel[2] <= panel[0] || panel[3] <= panel[1])
    memcpy(panel, ring, sizeof panel);
  double kx = (panel[2] - panel[0]) / o->board_w, ky = (panel[3] - panel[1]) / o->board_h, art_box[4];
  kx = fmin(kx, ky * BOARD_STRETCH);
  ky = fmin(ky, kx * BOARD_STRETCH);
  board_art(o, art_box);
  for (int i = 0; i < 200; i++, kx *= 0.995, ky *= 0.995) {
    w->kx = kx;
    w->ky = ky;
    w->x = (panel[0] + panel[2] - o->board_w * kx) / 2;
    w->y = (panel[1] + panel[3] - o->board_h * ky) / 2;
    double b[4] = {w->x + art_box[0] * kx, w->y + art_box[1] * ky, w->x + art_box[2] * kx, w->y + art_box[3] * ky};
    if (in_panel(L, b))
      break;
  }
  /* Its plate: the whole inside of the ring when the board fills it (to within BOARD_FILLS of either
     side); otherwise, where the ring is far wider or taller, a card of the board's own size. */
  L->editor_overlay_board[0] = w->x;
  L->editor_overlay_board[1] = w->y;
  L->editor_overlay_board[2] = w->kx;
  L->editor_overlay_board[3] = w->ky;
  double gap = fmax(w->x - panel[0], w->y - panel[1]);
  bool fills = gap <= BOARD_FILLS * fmax(panel[2] - panel[0], panel[3] - panel[1]);
  bool card = o->has_plate && !fills;
  for (size_t i = 0; i < o->count; i++) {
    vertices += 2 * (size_t)o->element[i].path_count;
    art += o->element[i].button ? 2 : 1;
  }
  size_t kept = 0;                          /* the items of the keys the board leaves (kept_key) */
  for (size_t i = 0; i < L->draw_count; i++)
    kept += kept_item(o, L, ring, after, i) >= 0;
  size_t total = L->draw_count - dropped + plate_items + art + (size_t)o->buttons + kept + 1;
  np_face_draw *draw = calloc(total ? total : 1, sizeof *draw);
  np_face_path_vertex *memory = calloc(vertices ? vertices : 1, sizeof *memory);
  if (!draw || !memory) {
    free(draw); free(memory);
    return false;
  }
  size_t out = 0, used = 0;
  for (int pass = 0; pass < 2; pass++)      /* the face, then its ring again over the keys */
    for (size_t i = 0; i < L->draw_count; i++) {
      np_face_draw d = L->draw[i];
      bool plate = d.tag == NP_FACE_TAG_FRAME || d.tag == NP_FACE_TAG_PANEL;
      if ((pass && !plate) || dropped_item(o, L, &d))
        continue;
      if ((d.tag == NP_FACE_TAG_PANEL && o->has_plate && !card) || (d.tag == NP_FACE_TAG_FRAME && o->has_edge)) {
        uint32_t c = d.tag == NP_FACE_TAG_PANEL ? o->plate : o->edge;
        if (d.fill || d.gradient) { d.fill = c; d.gradient = false; }
        if (d.stroke) d.stroke = c;
      }
      if (pass)
        d.tag = NP_FACE_TAG_NONE;           /* the ring's first drawing is the one an overlay recolours */
      draw[out++] = d;
    }
  if (card) {                               /* corners rounded by 1.5% of its width */
    np_face_draw d = {0};
    d.kind = NP_FACE_RECT;
    d.x = w->x; d.y = w->y; d.w = o->board_w * w->kx; d.h = o->board_h * w->ky;
    d.radius = 0.015 * d.w;
    d.fill = o->plate;
    draw[out++] = d;
  }
  np_face_box box[OV_MAX_BUTTONS];
  double travel[OV_MAX_BUTTONS];
  size_t last[OV_MAX_BUTTONS];              /* a button's shade goes after its last art */
  for (int b = 0; b < o->buttons; b++) {
    box[b] = button_box(&o->button[b], w);
    travel[b] = button_travel(&box[b]);
    last[b] = SIZE_MAX;
  }
  for (size_t j = 0; j < o->count; j++)
    if (o->element[j].button)
      last[o->element[j].button - 1] = j;
  for (size_t j = 0; j <= o->count; j++) {
    for (int b = 0; b < o->buttons; b++)    /* the shade over a pressed button */
      if ((j && last[b] == j - 1) || (j == o->count && last[b] == SIZE_MAX)) {
        const ov_button *u = &o->button[b];
        np_face_draw d = {0};
        d.kind = NP_FACE_RECT;
        d.x = box[b].x; d.y = box[b].y + travel[b]; d.w = box[b].w; d.h = box[b].h;
        d.radius = u->radius * sqrt(w->kx * w->ky);
        d.fill = BOARD_SHADE;
        d.when_key = true; d.key = u->code; d.key_state = 1;
        draw[out++] = d;
      }
    if (j == o->count)
      break;
    const ov_element *e = &o->element[j];
    if (e->on_keys || e->a.front)
      continue;
    np_face_draw d;
    if (!element_draw(e, L, w, memory, &used, &d))
      continue;
    if (!e->button) {
      draw[out++] = d;
      continue;
    }
    int b = e->button - 1;
    draw[out++] = key_state(d, o->button[b].code, false, travel[b]);
    np_face_draw down = key_state(d, o->button[b].code, true, travel[b]);
    if (d.kind == NP_FACE_PATH) {           /* its own vertices, lower */
      np_face_path_vertex *v = memory + used;
      memcpy(v, d.path, (size_t)d.path_count * sizeof *v);
      used += (size_t)d.path_count;
      down.path = v;
    }
    draw[out++] = down;
  }
  for (size_t i = 0; i < L->draw_count; i++)    /* the keys it leaves, over the ring and the board */
    if (kept_item(o, L, ring, after, i) >= 0)
      draw[out++] = L->draw[i];
  /* The keys: a button's takes its box (and the room it moves down in); the family's others in
     the ring have none. */
  for (int i = 0; i < L->key_count; i++) {
    np_face_box *k = &L->key[i];
    int b = 0;
    while (b < o->buttons && o->button[b].code != L->key_code[i])
      b++;
    if (b < o->buttons) {
      *k = box[b];
      L->key_cover[i] = (np_face_box){box[b].x, box[b].y, box[b].w, box[b].h + (int)travel[b] + 1};
      L->key_overlay[i] = true;
    } else if (in_ring(k, ring) && family_key(o->family, L->key_code[i])) {
      *k = (np_face_box){0, 0, 0, 0};
      L->key_cover[i] = *k;
    }
  }
  free(L->draw);
  free(L->overlay_memory);
  L->draw = draw;
  L->draw_count = out;
  L->overlay_memory = memory;
  L->overlay_shown = true;
  return true;
}

/* ---- The overlay's name in the keyboard ring ("ring") ----
   Like a Voyager's wordmark: in the ring's bottom line, which breaks for it. On a face with a
   wordmark there (the Voyagers, the landscape 41s) the name starts where the wordmark did, and the
   line after it (a rectangle of the ring, or the edge of the ring's opening) is moved to stand as far
   from the name as it stood from the wordmark; on a ring drawn as one closed outline (the portrait
   41s) a stretch of the line is painted out for it at its bottom left. "ring wordmark" sets it in
   the wordmark's own lettering: its letters' height, weight, paint and spacing (a wordmark drawn as
   outlines, with the ring's sheen, gets the name as outlines too). A name too long for its line is
   spaced closer, then condensed. */
#define RING_ITEMS 66
typedef struct {
  int count;
  np_face_draw item[RING_ITEMS];       /* the break (a rect of the plate's colour), then the name */
  long seg;                            /* the ring's rectangle whose left edge moves (an index of L->draw), -1 none */
  double seg_x;                        /* its new left edge */
  long frame;                          /* the ring's outline whose opening's right edge moves, -1 none */
  np_face_path_vertex *frame_v;        /* its vertices, moved (layout pixels; px, py 0, psx, psy 1) */
  int name_path;                       /* the item that is the name's outline (its vertices v), -1 none */
  np_face_path_vertex *v;
  size_t nv;
  double edge_x, edge_max;             /* the moved edge (seg_x, or the opening's), and its place for the wordmark */
  double band_y0, band_y1, gap;        /* the line's height, and the gap the name keeps before the edge */
} ov_ring;

static void ring_free(ov_ring *r) {
  if (r) {
    free(r->frame_v);
    free(r->v);
    free(r);
  }
}

/* The ink of text item d: its left edge's offset from d->x and its width; false for no ink. */
static bool ring_ink(const np_face *face, const np_face_draw *d, double *left, double *width) {
  const np_face_draw *items[1] = {d};
  double b[4];
  if (!np_face_text_inks(face, items, 1, b) || b[2] <= b[0])
    return false;
  *left = b[0] - d->x;
  *width = b[2] - b[0];
  return true;
}

static int by_double(const void *a, const void *b) {
  double x = *(const double *)a, y = *(const double *)b;
  return x < y ? -1 : x > y;
}

/* The wordmark's letters' spacing: the median space between the inks of its letters (texts, or
   the contours of its outlines joined where they overlap across); 0 when it has fewer than two. */
static double wordmark_spacing(const np_face *face, const np_face_layout *L) {
  double span[256][2], gap[256];
  int spans = 0, gaps = 0;
  for (size_t i = 0; i < L->draw_count; i++) {
    const np_face_draw *d = &L->draw[i];
    if (d->tag != NP_FACE_TAG_WORDMARK)
      continue;
    double l, w;
    if (d->kind == NP_FACE_TEXT && spans < 256 && ring_ink(face, d, &l, &w)) {
      span[spans][0] = d->x + l;
      span[spans++][1] = d->x + l + w;
    } else if (d->kind == NP_FACE_PATH)
      for (int k = 0; k < d->path_count; k++) {
        double x, y;
        vertex_at(d, k, &x, &y);
        if (d->path[k].type == NP_FACE_PATH_MOVE && spans < 256) {
          span[spans][0] = span[spans][1] = x;
          spans++;
        } else if (spans) {
          span[spans - 1][0] = fmin(span[spans - 1][0], x);
          span[spans - 1][1] = fmax(span[spans - 1][1], x);
        }
      }
  }
  qsort(span, (size_t)spans, sizeof span[0], by_double);
  int letters = 0;
  for (int i = 0; i < spans; i++)        /* a letter's counters lie within it */
    if (letters && span[i][0] < span[letters - 1][1])
      span[letters - 1][1] = fmax(span[letters - 1][1], span[i][1]);
    else {
      span[letters][0] = span[i][0];
      span[letters++][1] = span[i][1];
    }
  for (int i = 1; i < letters; i++)
    gap[gaps++] = span[i][0] - span[i - 1][1];
  qsort(gap, (size_t)gaps, sizeof gap[0], by_double);
  return gaps ? gap[gaps / 2] : 0;
}

/* The name's glyphs from left: their inks' widths (letters) and how many gaps they leave
   (between inks, and one more for each word space), spaced or as one text. */
typedef struct { double width[64], left[64]; size_t vertices[64]; int n, gaps; double letters; } ring_measure;

/* Lay out the name, its ink from left to at most right: as glyph outlines (outline: the wordmark's
   capitals cap high), as a text per glyph (spaced), or as one text; spaced closer (to a tenth of an
   em), then condensed (to half), to fit. Returns its ink's right edge. */
static double ring_text(const np_overlay *o, const np_face *face, ov_ring *r, const np_face_draw *style,
                        bool spaced, bool outline, double cap, double baseline, double gap, double left, double right) {
  ring_measure m = {.n = spaced || outline ? o->ring_glyphs : 1};
  double em = outline ? cap / 0.729 : style->size;
  size_t total = 0;
  int inked = 0, blanks = 0;
  for (int i = 0; i < m.n; i++) {
    const char *g = spaced || outline ? o->ring_glyph[i] : o->ring_text;
    bool ink;
    if (outline) {
      m.vertices[i] = np_face_glyph_outline(face, style->bold, g, cap, 0, 0, NULL, 0, &m.width[i]);
      m.left[i] = 0;
      ink = m.vertices[i] > 0;
      total += m.vertices[i];
    } else {
      np_face_draw d = *style;
      d.x = 0;
      d.text = g;
      ink = ring_ink(face, &d, &m.left[i], &m.width[i]);
    }
    if (ink) {
      m.letters += m.width[i];
      inked++;
    } else {
      m.width[i] = -1;                 /* a blank: a word space, one gap more (the wordmark's dot stands in two) */
      blanks++;
    }
  }
  if (!inked)
    return left;
  m.gaps = spaced || outline ? inked - 1 + blanks : 0;
  double need = m.letters + m.gaps * gap, xs = 1;
  if (need > right - left && m.gaps) {
    gap = fmax((right - left - m.letters) / m.gaps, 0.1 * em);
    need = m.letters + m.gaps * gap;
  }
  if (need > right - left)
    xs = fmax((right - left - m.gaps * gap) / m.letters, 0.5);
  if (outline && !(r->v = calloc(total ? total : 1, sizeof *r->v)))
    return left;
  double x = left;
  for (int i = 0; i < m.n; i++) {
    if (m.width[i] < 0) {
      x += gap;
      continue;
    }
    if (outline) {
      double w;
      np_face_path_vertex *v = r->v + r->nv;
      size_t n = np_face_glyph_outline(face, style->bold, o->ring_glyph[i], cap, 0, baseline, v, total - r->nv, &w);
      for (size_t k = 0; k < n; k++) {  /* condensed about its left edge, at x */
        v[k].x = x + v[k].x * xs; v[k].cx = x + v[k].cx * xs; v[k].cx1 = x + v[k].cx1 * xs;
      }
      r->nv += n;
    } else if (r->count < RING_ITEMS) {
      np_face_draw d = *style;
      d.text = spaced ? o->ring_glyph[i] : o->ring_text;
      d.x = x - m.left[i] * xs;
      text_size(&d, style->size * xs, 1);
      if (xs != 1)
        d.yscale = 1 / xs;
      r->item[r->count++] = d;
    }
    x += m.width[i] * xs + gap;
  }
  if (outline && r->nv && r->count < RING_ITEMS) {
    np_face_draw d = *style;          /* the wordmark's paint (its colour, the ring's sheen) */
    d.path_count = (int)r->nv;
    d.px = d.py = 0;
    d.psx = d.psy = 1;
    r->name_path = r->count;
    r->item[r->count++] = d;
  }
  return x - gap;
}

/* The edge of the ring's opening for its wordmark (an outline's vertices just right of it, x and the
   line's top and bottom there); false for none. */
static bool ring_opening(const np_face_draw *ring, const double *mark, double *x, double *y0, double *y1) {
  double h = mark[3] - mark[1];
  *x = INFINITY;
  for (int k = 0; k < ring->path_count; k++) {
    double vx, vy;
    vertex_at(ring, k, &vx, &vy);
    if (ring->path[k].type != NP_FACE_PATH_MOVE && vx > mark[2] - 0.5 && vy > mark[1] - h && vy < mark[3] + h)
      *x = fmin(*x, vx);
  }
  if (!isfinite(*x))
    return false;
  *y0 = INFINITY;
  *y1 = -INFINITY;
  for (int k = 0; k < ring->path_count; k++) {
    double vx, vy;
    vertex_at(ring, k, &vx, &vy);
    if (fabs(vx - *x) < 0.01 && vy > mark[1] - h && vy < mark[3] + h) {
      *y0 = fmin(*y0, vy);
      *y1 = fmax(*y1, vy);
    }
  }
  return *y1 > *y0;
}

static void ring_layout(const np_overlay *o, const np_face *face, const np_face_layout *L, const double *mark,
                        ov_ring *r) {
  r->count = 0;
  r->seg = r->frame = -1;
  r->name_path = -1;
  if (!o->ring_text || !face)
    return;
  np_face_draw style;
  memset(&style, 0, sizeof style);
  style.kind = NP_FACE_TEXT;
  style.align = NP_FACE_ALIGN_LEFT;
  style.bold = o->ring_weight;
  style.fill = o->ring_fill;
  style.size = o->ring_size * L->overlay_scale;
  bool covered;
  style.font = text_font(o, face, style.bold, o->ring_text, &covered);
  /* The line's part after the wordmark: a rectangle of the ring, or the right edge of the ring's
     opening for it. */
  long seg = -1, ring = -1;
  const np_face_draw *panel = NULL;
  for (size_t i = 0; i < L->draw_count; i++) {
    const np_face_draw *d = &L->draw[i];
    if (mark && d->tag == NP_FACE_TAG_FRAME && d->kind == NP_FACE_RECT && d->x >= mark[2] - 1 && d->w > d->h &&
        d->y < mark[3] && d->y + d->h > mark[1] && (seg < 0 || d->x < L->draw[seg].x))
      seg = (long)i;
    if (d->tag == NP_FACE_TAG_FRAME && d->kind == NP_FACE_PATH && d->path_count > 0 && ring < 0)
      ring = (long)i;
    if (d->tag == NP_FACE_TAG_PANEL && !panel)
      panel = d;
  }
  double at, y0, y1, end_right;
  bool opening = mark && seg < 0 && ring >= 0 && ring_opening(&L->draw[ring], mark, &at, &y0, &y1);
  if (seg >= 0) {
    const np_face_draw *s = &L->draw[seg];
    at = s->x; y0 = s->y; y1 = s->y + s->h; end_right = s->x + s->w;
  } else if (opening) {
    double box[4];
    path_box(&L->draw[ring], box);
    end_right = box[2];
  }
  if (seg >= 0 || opening) {
    double gap = at - mark[2], thick = y1 - y0;
    double right = end_right - gap - fmax(4 * thick, 2), end;
    if (o->ring_wordmark) {           /* the wordmark's lettering: its first item's paint */
      const np_face_draw *first = NULL;
      for (size_t i = 0; i < L->draw_count && !first; i++)
        if (L->draw[i].tag == NP_FACE_TAG_WORDMARK && (L->draw[i].kind == NP_FACE_TEXT || L->draw[i].kind == NP_FACE_PATH))
          first = &L->draw[i];
      if (!first)
        return;
      style = *first;
      style.tag = NP_FACE_TAG_NONE;
      style.uniform = 0;
      style.legend_anchor = false;
      style.align = NP_FACE_ALIGN_LEFT;
      if (first->kind == NP_FACE_PATH)
        style.bold = NP_FACE_BOLD;     /* outlines of the keyboard font's bold */
      else if (!style.font)
        style.font = text_font(o, face, style.bold, o->ring_text, &covered);
      double spacing = wordmark_spacing(face, L);
      end = ring_text(o, face, r, &style, true, first->kind == NP_FACE_PATH, mark[3] - mark[1], mark[3],
                      spacing > 0 ? spacing : 0.1 * (mark[3] - mark[1]), mark[0], right);
    } else {
      style.y = (y0 + y1) / 2;
      end = ring_text(o, face, r, &style, false, false, 0, 0, 0, mark[0], right);
      gap = 0.6 * style.size;
    }
    double x = fmin(end + gap, end_right);
    r->edge_x = x; r->edge_max = at;
    r->band_y0 = y0; r->band_y1 = y1; r->gap = gap;
    if (seg >= 0) {
      r->seg = seg;
      r->seg_x = x;
      return;
    }
    const np_face_draw *d = &L->draw[ring];  /* the opening's right edge, moved */
    if (!(r->frame_v = malloc((size_t)d->path_count * sizeof *r->frame_v)))
      return;
    for (int k = 0; k < d->path_count; k++) {
      np_face_path_vertex v = d->path[k];
      double vx, vy;
      vertex_at(d, k, &vx, &vy);
      v.x = fabs(vx - at) < 0.01 && vy >= y0 - 0.01 && vy <= y1 + 0.01 ? x : vx;
      v.y = vy;
      v.cx = d->px + v.cx * d->psx; v.cy = d->py + v.cy * d->psy;
      v.cx1 = d->px + v.cx1 * d->psx; v.cy1 = d->py + v.cy1 * d->psy;
      r->frame_v[k] = v;
    }
    r->frame = ring;
    return;
  }
  if (o->ring_wordmark || ring < 0)
    return;
  /* A ring drawn as a closed outline (tag frame) round the plate (tag panel): its bottom line lies
     between their bottoms; the name starts past the corner. */
  const np_face_draw *outer = &L->draw[ring];
  double ob[4], ib[4] = {0, 0, 0, 0};
  path_box(outer, ob);
  if (panel && panel->kind == NP_FACE_PATH && panel->path_count > 0)
    path_box(panel, ib);
  else if (panel && panel->kind == NP_FACE_RECT)
    ib[3] = panel->y + panel->h;
  double thick = ob[3] - ib[3];
  if (!panel || thick <= 0 || thick > 0.05 * (ob[3] - ob[1]))
    return;
  double x0 = INFINITY, x1 = -INFINITY;
  for (int k = 0; k < outer->path_count; k++) {      /* the straight bottom line's ends */
    double x, y;
    vertex_at(outer, k, &x, &y);
    if (y >= ob[3] - thick / 2) {
      x0 = fmin(x0, x);
      x1 = fmax(x1, x);
    }
  }
  if (x1 <= x0)
    return;
  double gap = 0.6 * style.size;
  style.y = (ib[3] + ob[3]) / 2;
  r->count = 1;                        /* the break, once the name's length is known */
  double left = x0 + 2 * gap, end = ring_text(o, face, r, &style, false, false, 0, 0, 0, left, x1 - 2 * gap);
  if (r->count == 1) {
    r->count = 0;
    return;
  }
  np_face_draw *b = &r->item[0];
  memset(b, 0, sizeof *b);
  b->kind = NP_FACE_RECT;
  b->x = left - gap; b->w = end - left + 2 * gap;
  b->y = ib[3] - 0.75; b->h = thick + 1.5;
  b->fill = o->has_plate ? o->plate : panel->fill;
}

/* A word drawn as outlines beside a key (one turned to read up the gutter) that runs into a key, or on a
   landscape face stands nearer to the next one, moves to the middle of the gutter, as a label does. */
static void fit_word(np_face_layout *L, np_face_draw *d, const ov_element *e, const np_face_draw *ring,
                     double (*cover)[4], size_t covered) {
  int outlines = 0;
  for (int k = 0; k < d->path_count; k++)
    outlines += d->path[k].type == NP_FACE_PATH_MOVE;
  if (outlines < OV_WORD || !e->path_count || fabs(e->path[0].p[0].dx - 0.5) <= 0.5)
    return;                                           /* a sign, a frame; not beside its key */
  double b[4], left = -1e9, right = 1e9, l0, r0, l1, r1;
  bool hit = false;
  path_box(d, b);
  for (size_t k = 0; k < covered; k++) {
    if (cover[k][3] <= b[1] || cover[k][1] >= b[3])
      continue;
    hit = hit || over(b, cover[k], L->s);
    if ((cover[k][0] + cover[k][2]) / 2 < (b[0] + b[2]) / 2)
      left = fmax(left, cover[k][2]);
    else
      right = fmin(right, cover[k][0]);
  }
  if (!hit && fit_narrow(L) && left > -1e9 && right < 1e9) {
    double past = (b[0] + b[2] - left - right) / 2;
    hit = e->path[0].p[0].dx > 0.5 ? past > L->s : past < -L->s;
  }
  if (hit && ring_span(ring, b[1], &l0, &r0) && ring_span(ring, b[3], &l1, &r1)) {
    left = fmax(left, fmax(l0, l1));
    right = fmin(right, fmin(r0, r1));
  }
  if (hit && left > -1e9 && right < 1e9 && right - left >= b[2] - b[0])
    d->px += (left + right - b[0] - b[2]) / 2;
}

/* The overlay's name in the ring's line is made smaller where a legend below the bottom row stands at its end. */
static void fit_name(const np_face *face, np_face_layout *L, np_face_draw *name, const fit_text *t, size_t n) {
  double ink[4], legend[4];
  const np_face_draw *d = name;
  if (name->kind != NP_FACE_TEXT || name->align != NP_FACE_ALIGN_LEFT || !np_face_text_inks(face, &d, 1, ink))
    return;
  double end = ink[2];
  for (size_t i = 0; i < n; i++) {
    d = &L->draw[t[i].draw];
    if (np_face_text_inks(face, &d, 1, legend) && over(ink, legend, L->s))
      end = fmin(end, legend[0] - 3 * L->s);
  }
  double f = (end - name->x) / (ink[2] - name->x);
  if (f < 1 && f >= FIT_LEAST_NAME)
    name->size *= f;
}

/* The line after the name also breaks for the overlay's printing that crosses it (a legend under
   the bottom row that stood in the wordmark's gap), as far as it broke for the wordmark at most:
   the edge moves past such a legend's ink by the name's gap. After fitting, where the texts lie. */
static void ring_clear(const np_face *face, np_face_layout *L, const fit_text *texts, size_t n, const ov_ring *r,
                       long seg, np_face_path_vertex *v, int nv) {
  double x = r->edge_x;
  for (bool moved = true; moved;) {
    moved = false;
    for (size_t k = 0; k < n; k++) {
      const np_face_draw *d = &L->draw[texts[k].draw];
      double b[4];
      if (!np_face_text_inks(face, &d, 1, b) || b[2] <= b[0])
        continue;
      if (b[3] > r->band_y0 && b[1] < r->band_y1 && b[2] + r->gap > x && b[0] < r->edge_max &&
          fmin(b[2] + r->gap, r->edge_max) > x) {
        x = fmin(b[2] + r->gap, r->edge_max);
        moved = true;
      }
    }
  }
  if (x <= r->edge_x)
    return;
  if (seg >= 0) {
    np_face_draw *s = &L->draw[seg];
    double right = s->x + s->w;
    s->x = x;
    s->w = right - x;
  }
  for (int k = 0; k < nv; k++)
    if (fabs(v[k].x - r->edge_x) < 0.01 && v[k].y >= r->band_y0 - 0.01 && v[k].y <= r->band_y1 + 0.01)
      v[k].x = x;
}

static bool apply_overlay(const np_overlay *o, const np_face *face, np_face_layout *L, bool fit) {
  if (!o || !L || !L->draw)
    return false;
  /* Reference artwork has no source rows in the overlay document. */
  for (size_t i = 0; i < L->draw_count; i++)
    L->draw[i].source_line = 0;
  double mark_box[4];
  ov_where where = {wordmark_box(face, L, mark_box) ? mark_box : NULL, 0, 0, 0, 0, fit && !strcmp(o->family, "41")};
  if (where.mark)
    memcpy(L->editor_overlay_wordmark, where.mark, sizeof L->editor_overlay_wordmark);
  for (int i = 0; i < L->key_count; i++) {
    const np_face_draw *legend = face_legend(L, L->key_code[i]);
    L->editor_overlay_legend[i] = legend ? legend->y : NAN;
  }
  if (o->board)
    return apply_board(o, L, &where);
  ov_ring *name = calloc(1, sizeof *name);
  if (!name)
    return false;
  ring_layout(o, face, L, where.mark, name);
  size_t at = 0, dropped = 0, fronts = 0, vertices = 0;
  bool plate = false;
  for (size_t i = 0; i < L->draw_count; i++) {
    int tag = L->draw[i].tag;
    if (tag == NP_FACE_TAG_FRAME || tag == NP_FACE_TAG_PANEL) {
      at = i + 1;
      plate = true;
    } else if (dropped_item(o, L, &L->draw[i])) {
      dropped++;
      for (size_t j = 0; L->draw[i].tag == NP_FACE_TAG_KEY_FRONT && first_front(L, i) && j < o->count; j++)
        fronts += o->element[j].a.front && o->element[j].a.key == L->draw[i].key;   /* drawn in its place */
    }
  }
  if (!plate) {
    ring_free(name);
    return false;
  }
  for (size_t i = 0; i < o->count; i++)
    vertices += o->element[i].path_count;
  vertices += name->nv + (name->frame >= 0 ? (size_t)L->draw[name->frame].path_count : 0);
  size_t total = L->draw_count - dropped + o->count + fronts + (size_t)name->count;
  np_face_draw *draw = calloc(total ? total : 1, sizeof *draw);
  np_face_path_vertex *memory = calloc(vertices ? vertices : 1, sizeof *memory);
  fit_text *texts = calloc(o->count ? o->count : 1, sizeof *texts);
  if (!draw || !memory || !texts) {
    free(draw); free(memory); free(texts); ring_free(name);
    return false;
  }
  double (*cover)[4] = calloc(L->draw_count ? L->draw_count : 1, sizeof *cover);
  if (!cover) {
    free(draw); free(memory); free(texts); ring_free(name);
    return false;
  }
  size_t covered = covers(L, at, cover);
  size_t out = 0, used = 0, fitted = 0, words = 0;   /* the texts from the front of texts, the outlines from its end */
  if (name->name_path >= 0) {          /* the name's outline and the moved ring, in the layout's memory */
    memcpy(memory + used, name->v, name->nv * sizeof *memory);
    name->item[name->name_path].path = memory + used;
    used += name->nv;
  }
  np_face_path_vertex *ring_v = NULL;
  int ring_n = 0;
  if (name->frame >= 0) {
    size_t n = (size_t)L->draw[name->frame].path_count;
    ring_n = (int)n;
    memcpy(memory + used, name->frame_v, n * sizeof *memory);
    ring_v = memory + used;
    used += n;
  }
  long ring = -1, seg_out = -1;
  size_t name_at = 0;
  double frame[4] = {0, 0, 0, 0};
  for (size_t i = 0; i <= L->draw_count; i++) {
    if (i == at)                      /* the plate's layer, over the plate and under the keys */
      for (size_t j = 0; j < o->count; j++) {
        const ov_element *e = &o->element[j];
        if (e->on_keys || e->a.front || left_out(o, L, e) || !element_draw(e, L, &where, memory, &used, &draw[out]))
          continue;
        if (e->kind == OV_TEXT)
          texts[fitted++] = (fit_text){.draw = out, .e = e,
              .legend = e->align == NP_FACE_ALIGN_CENTER && (e->a.dy < 0 || e->a.dy > 1) && !stacked(o, e)};
        else if (e->kind == OV_PATH)
          texts[o->count - ++words] = (fit_text){.draw = out, .e = e};
        out++;
      }
    if (i == at)                      /* the name in the ring, over the ring and the plate's layer */
      for (int k = 0; k < name->count; k++) {
        if (!k)
          name_at = out;
        draw[out++] = name->item[k];
      }
    if (i == L->draw_count)
      break;
    np_face_draw d = L->draw[i];
    if (dropped_item(o, L, &d)) {
      if (d.tag == NP_FACE_TAG_KEY_FRONT && first_front(L, i))
        for (size_t j = 0; j < o->count; j++)
          if (front_draw(&o->element[j], L, &d, &draw[out]))
            out++;
      continue;
    }
    if ((d.tag == NP_FACE_TAG_PANEL && o->has_plate) || (d.tag == NP_FACE_TAG_FRAME && o->has_edge)) {
      uint32_t c = d.tag == NP_FACE_TAG_PANEL ? o->plate : o->edge;
      if (d.fill || d.gradient) { d.fill = c; d.gradient = false; }
      if (d.stroke) d.stroke = c;
    }
    if ((long)i == name->seg) {       /* the line's stretch after the name, as after the wordmark */
      double right = d.x + d.w;
      d.x = name->seg_x;
      d.w = right - d.x;
      seg_out = (long)out;
    }
    if ((long)i == name->frame) {     /* the ring's opening, its right edge after the name */
      d.path = ring_v;
      d.px = d.py = 0;
      d.psx = d.psy = 1;
    }
    if (d.tag == NP_FACE_TAG_FRAME && d.kind == NP_FACE_PATH && ring < 0)
      ring = (long)out;
    if (d.tag == NP_FACE_TAG_FRAME && d.kind == NP_FACE_RECT) {   /* the box of a ring of rectangles */
      if (frame[2] <= frame[0]) {
        frame[0] = d.x; frame[1] = d.y; frame[2] = d.x + d.w; frame[3] = d.y + d.h;
      } else {
        frame[0] = fmin(frame[0], d.x); frame[1] = fmin(frame[1], d.y);
        frame[2] = fmax(frame[2], d.x + d.w); frame[3] = fmax(frame[3], d.y + d.h);
      }
    }
    draw[out++] = d;
  }
  for (size_t j = 0; j < o->count; j++)            /* the keys' layer, over everything */
    if (o->element[j].on_keys && !o->element[j].a.front && !left_out(o, L, &o->element[j]) &&
        element_draw(&o->element[j], L, &where, memory, &used, &draw[out]))
      out++;
  free(L->draw);
  free(L->overlay_memory);
  L->draw = draw;
  L->draw_count = out;
  L->overlay_memory = memory;
  L->overlay_shown = true;
  for (size_t i = 0; i < L->draw_count; i++) {   /* a legend the face's font lacks a character of: the app's */
    np_face_draw *d = &L->draw[i];
    bool covered;
    if (d->kind == NP_FACE_TEXT && !d->font)
      d->font = text_font(o, face, d->bold, d->text, &covered);
  }
  if (where.fit) {                         /* drawn for the bundled portrait 41: fitted to the other 41 faces */
    const np_face_draw *outline = ring >= 0 ? &L->draw[ring] : NULL;
    fit_plate(face, L, texts, fitted, outline, frame, cover, covered);
    for (size_t k = o->count - words; k < o->count; k++)
      fit_word(L, &L->draw[texts[k].draw], texts[k].e, outline, cover, covered);
    for (int k = 0; k < name->count; k++)
      fit_name(face, L, &L->draw[name_at + (size_t)k], texts, fitted);
  }
  if (seg_out >= 0 || ring_v)
    ring_clear(face, L, texts, fitted, name, seg_out, ring_v, ring_n);
  free(texts);
  free(cover);
  ring_free(name);
  return true;
}

/* The overlay with the colours the face supplies ("color NAME #hex face FACECOLOR") in place of their
   own values; its element array is its own, the rest is o's. */
/* "frame" and "panel" are, on a face without a colour of that name, its ring's and its plate's own
   (the first item it tags so). */
static uint32_t face_colour_of(const np_overlay *o, const np_face *face, const np_face_layout *L, uint32_t v, int ref) {
  uint32_t c;
  if (ref <= 0 || !face)
    return v;
  const char *name = o->colour_face[ref - 1];
  if (np_face_colour(face, name, &c))
    return c;
  int tag = !strcmp(name, "frame") ? NP_FACE_TAG_FRAME : !strcmp(name, "panel") ? NP_FACE_TAG_PANEL : 0;
  for (size_t i = 0; tag && i < L->draw_count; i++)
    if (L->draw[i].tag == tag && (L->draw[i].fill || L->draw[i].stroke))
      return L->draw[i].fill ? L->draw[i].fill : L->draw[i].stroke;
  return v;
}

static bool apply_colors(const np_overlay *o, const np_face *face, np_face_layout *L, bool fit) {
  /* Collapsed keeps the HP-75 overlay choice for the next face with keys. */
  if (o && L && !L->key_count && !strcmp(o->family, "hp75"))
    return true;
  if (!o || !o->face_colours)
    return apply_overlay(o, face, L, fit);
  np_overlay *r = malloc(sizeof *r);
  ov_element *e = malloc((o->count ? o->count : 1) * sizeof *e);
  if (!r || !e) {
    free(r); free(e);
    return false;
  }
  *r = *o;
  if (o->count)
    memcpy(e, o->element, o->count * sizeof *e);
  r->element = e;
  for (size_t i = 0; i < o->count; i++) {
    e[i].fill = face_colour_of(o, face, L, e[i].fill, e[i].fill_ref);
    e[i].stroke = face_colour_of(o, face, L, e[i].stroke, e[i].stroke_ref);
  }
  r->plate = face_colour_of(o, face, L, o->plate, o->plate_ref);
  r->edge = face_colour_of(o, face, L, o->edge, o->edge_ref);
  r->ring_fill = face_colour_of(o, face, L, o->ring_fill, o->ring_ref);
  bool ok = apply_overlay(r, face, L, fit);
  free(e);
  free(r);
  return ok;
}

bool np_overlay_apply(const np_overlay *o, const np_face *face, np_face_layout *L) {
#ifdef NP_LITE_CORE                  /* Lite has no overlays (np_overlay_restore): keeps its pages small */
  (void)face; (void)L;
  return !o;
#else
  return apply_colors(o, face, L, true);
#endif
}

bool np_overlay_apply_unfitted(const np_overlay *o, const np_face *face, np_face_layout *L) {
  return apply_colors(o, face, L, false);
}

bool np_overlay_color(const np_overlay *o, const char *name, uint32_t *argb) {
  int reference;
  return colour(o, name, argb, &reference);
}

bool np_overlay_legend(const np_overlay *o, int line, int *key, double *dx, double *dy) {
  for (size_t i = 0; i < o->count; i++) {
    const ov_element *e = &o->element[i];
    if (e->source_line == line && e->kind == OV_TEXT) {
      *key = e->a.key;
      *dx = e->a.dx;
      *dy = e->a.dy;
      return true;
    }
  }
  return false;
}

bool np_overlay_key_box(const np_face_layout *layout, int key, double x, double y,
                        int *code, double box[4]) {
  const np_face_box *b = key_box(layout, key);
  if (!key) {
    double best = INFINITY;
    for (int i = 0; i < layout->key_count; i++) {
      const np_face_box *candidate = &layout->key[i];
      double distance = hypot(x - candidate->x - candidate->w / 2.,
                              y - candidate->y - key_h(candidate) / 2.);
      if (distance < best) {
        best = distance;
        b = candidate;
        key = layout->key_code[i];
      }
    }
  }
  if (!b || !b->w || !b->h)
    return false;
  *code = key;
  box[0] = b->x; box[1] = b->y; box[2] = b->w; box[3] = key_h(b);
  return true;
}

#ifndef NP_OVERLAY_EMBED
/* ---- The overlay library: overlays/overlays.xml and the files it lists ---- */

typedef struct {
  np_overlay_entry *entry;
  size_t count;
  char *group[OV_MAX_GROUPS];
  size_t groups;
} ov_library;
static ov_library library;

void np_overlay_library_close(void) {
  for (size_t i = 0; i < library.count; i++) {
    free((char *)library.entry[i].id);
    free((char *)library.entry[i].name);
    free((char *)library.entry[i].path);
    free((char *)library.entry[i].family);
    free((char *)library.entry[i].models);
  }
  free(library.entry);
  for (size_t g = 0; g < library.groups; g++)
    free(library.group[g]);
  memset(&library, 0, sizeof library);
}

size_t np_overlay_count(void) { return library.count; }
const np_overlay_entry *np_overlay_entry_at(size_t index) {
  return index < library.count ? &library.entry[index] : NULL;
}
size_t np_overlay_group_count(void) { return library.groups; }
const char *np_overlay_group_name(size_t index) { return index < library.groups ? library.group[index] : ""; }

/* A whole file, NUL-terminated, of at most limit bytes; NULL if it cannot be read. */
static char *read_file(const char *path, size_t limit, size_t *size) {
  FILE *f = fopen(path, "rb");
  if (!f)
    return NULL;
  long n = fseek(f, 0, SEEK_END) ? -1 : ftell(f);
  char *text = n >= 0 && (unsigned long)n <= limit ? malloc((size_t)n + 1) : NULL;
  if (text && (fseek(f, 0, SEEK_SET) || fread(text, 1, (size_t)n, f) != (size_t)n)) {
    free(text);
    text = NULL;
  }
  fclose(f);
  if (text) {
    text[n] = 0;
    *size = (size_t)n;
  }
  return text;
}

/* The menu name of an overlay file: its `name` statement, else its file name. */
static char *entry_name(const char *path, const char *file) {
  size_t size = 0;
  char *text = read_file(path, OV_MAX_BYTES, &size), *name = NULL;
  for (char *line = text; line && *line && !name;) {
    char *end = strchr(line, '\n');
    while (*line == ' ' || *line == '\t')
      line++;
    if (!strncmp(line, "name", 4) && (line[4] == ' ' || line[4] == '\t')) {
      char *open = strchr(line + 4, '"'), *close = open ? strchr(open + 1, '"') : NULL;
      if (close && (!end || close < end) && close > open + 1) {
        *close = 0;
        name = copy(open + 1);
      }
    }
    line = end ? end + 1 : NULL;
  }
  free(text);
  if (!name) {
    const char *leaf = file;
    for (const char *c = file; *c; c++)
      if (np_path_sep(*c))
        leaf = c + 1;
    name = copy(leaf);
  }
  return name;
}

static bool index_fail(char *error, size_t error_size, const char *index_path, const char *why) {
  if (error && error_size)
    snprintf(error, error_size, "%s: %s", index_path, why);
  np_overlay_library_close();
  return false;
}

/* One <overlay file="..." [models="..."]/> of the index, for a family's keyboard, in group
   (NULL: the menu's top level). */
static bool index_entry(xmlNode *n, const char *directory, size_t cut, const char *family, const char *group,
                        char *why, size_t why_size) {
  for (xmlAttr *a = n->properties; a; a = a->next)
    if (xmlStrcmp(a->name, BAD_CAST "file") && xmlStrcmp(a->name, BAD_CAST "models")) {
      snprintf(why, why_size, "an <overlay> has an unknown attribute \"%s\" (line %d)", (const char *)a->name, n->line);
      return false;
    }
  xmlChar *file = xmlGetProp(n, BAD_CAST "file");
  size_t length = file ? strlen((const char *)file) : 0;
  if (!file || !np_path_plain_relative((const char *)file) || length < 5 ||
      strcmp((const char *)file + length - 4, ".nov")) {
    snprintf(why, why_size, "an <overlay> needs file=\"NAME.nov\", a path inside the overlays folder (line %d)", n->line);
    xmlFree(file);
    return false;
  }
  if (library.count == OV_MAX_ENTRIES) {
    xmlFree(file);
    snprintf(why, why_size, "more than %d overlays", OV_MAX_ENTRIES);
    return false;
  }
  char *id = malloc(length - 3), *path = malloc(cut + length + 1);
  if (!id || !path) {
    free(id);
    free(path);
    xmlFree(file);
    snprintf(why, why_size, "out of memory");
    return false;
  }
  for (size_t i = 0; i < length - 4; i++)           /* the state's ID: the path without .nov, with '/' */
    id[i] = file[i] == '\\' ? '/' : (char)file[i];
  id[length - 4] = 0;
  memcpy(path, directory, cut);
  for (size_t i = 0; i <= length; i++)               /* '/' opens on every platform */
    path[cut + i] = file[i] == '\\' ? '/' : (char)file[i];
  for (size_t i = 0; i < library.count; i++)
    if (!strcmp(library.entry[i].id, id)) {
      snprintf(why, why_size, "%s is listed twice (line %d)", (const char *)file, n->line);
      free(id);
      free(path);
      xmlFree(file);
      return false;
    }
  np_overlay_entry *e = &library.entry[library.count++];
  e->id = id;
  e->path = path;
  e->group = group;
  e->family = copy(family);
  xmlChar *models = xmlGetProp(n, BAD_CAST "models");
  e->models = models && *models ? copy((const char *)models) : NULL;
  bool models_ok = !models || !*models || e->models;
  xmlFree(models);
  e->name = entry_name(path, (const char *)file);
  xmlFree(file);
  if (!e->name || !e->family || !models_ok) {
    snprintf(why, why_size, "out of memory");
    return false;
  }
  return true;
}

static bool blank_node(xmlNode *n) {
  if (n->type == XML_COMMENT_NODE)
    return true;
  if (n->type != XML_TEXT_NODE)
    return false;
  for (const xmlChar *c = n->content; c && *c; c++)
    if (!isspace(*c))
      return false;
  return true;
}

bool np_overlay_library_open(const char *index_path, char *error, size_t error_size) {
  if (error && error_size)
    *error = 0;
  np_overlay_library_close();
  if (!index_path)
    return false;
  size_t size = 0;
  char *text = read_file(index_path, OV_MAX_INDEX, &size);
  if (!text)
    return index_fail(error, error_size, index_path, "cannot be read");
  xmlDoc *doc = xmlReadMemory(text, (int)size, index_path, NULL,
                              XML_PARSE_NONET | XML_PARSE_NOERROR | XML_PARSE_NOWARNING);
  free(text);
  xmlNode *root = doc ? xmlDocGetRootElement(doc) : NULL;
  char why[384] = "is not an overlay index";
  bool ok = root && !doc->intSubset && !doc->extSubset && !xmlStrcmp(root->name, BAD_CAST "overlays");
  if (ok) {
    xmlChar *version = xmlGetProp(root, BAD_CAST "version");
    ok = version && !xmlStrcmp(version, BAD_CAST "2");
    if (!ok)
      snprintf(why, sizeof why, "<overlays> needs version=\"2\"");
    xmlFree(version);
  }
  ok = ok && (library.entry = calloc(OV_MAX_ENTRIES, sizeof *library.entry));
  size_t cut = 0;                                    /* the index's folder, separator included */
  for (size_t i = 0; index_path[i]; i++)
    if (np_path_sep(index_path[i]))
      cut = i + 1;
  for (xmlNode *f = ok ? root->children : NULL; ok && f; f = f->next) {
    if (blank_node(f))
      continue;
    xmlChar *family = NULL;
    ok = f->type == XML_ELEMENT_NODE && !xmlStrcmp(f->name, BAD_CAST "family") &&
         (family = xmlGetProp(f, BAD_CAST "name")) &&
         known_family((const char *)family);
    if (!ok)
      snprintf(why, sizeof why, "the index holds family names 41, voyager or hp75 (line %d)", f->line);
    for (xmlNode *n = ok ? f->children : NULL; ok && n; n = n->next) {
      if (blank_node(n))
        continue;
      if (n->type == XML_ELEMENT_NODE && !xmlStrcmp(n->name, BAD_CAST "overlay")) {
        ok = index_entry(n, index_path, cut, (const char *)family, NULL, why, sizeof why);
      } else if (n->type == XML_ELEMENT_NODE && !xmlStrcmp(n->name, BAD_CAST "group")) {
        xmlChar *name = xmlGetProp(n, BAD_CAST "name");
        ok = name && *name && library.groups < OV_MAX_GROUPS;
        if (!ok)
          snprintf(why, sizeof why, "a <group> needs a name (line %d), and there can be %d", n->line, OV_MAX_GROUPS);
        char *group = NULL;
        for (size_t g = 0; ok && g < library.groups && !group; g++)
          if (!strcmp(library.group[g], (const char *)name))
            group = library.group[g];                /* a group named twice is one submenu */
        if (ok && !group) {
          group = library.group[library.groups] = copy((const char *)name);
          ok = group && ++library.groups;
        }
        xmlFree(name);
        for (xmlNode *c = ok ? n->children : NULL; ok && c; c = c->next) {
          if (blank_node(c))
            continue;
          ok = c->type == XML_ELEMENT_NODE && !xmlStrcmp(c->name, BAD_CAST "overlay");
          if (!ok)
            snprintf(why, sizeof why, "a <group> holds only <overlay> elements (line %d)", c->line);
          ok = ok && index_entry(c, index_path, cut, (const char *)family, group, why, sizeof why);
        }
      } else {
        ok = false;
        snprintf(why, sizeof why, "unexpected content (line %d); a <family> holds <overlay> and <group> elements", n->line);
      }
    }
    xmlFree(family);
  }
  xmlFreeDoc(doc);
  if (!ok)
    return index_fail(error, error_size, index_path, why);
  return true;
}

const char *np_overlay_family(const np_app *app) {
  int platform = app && app->sim ? (int)calcdef_get_platform(sim_get_calcdef(app->sim)) : -1;
  switch (platform) {
    case PLATFORM_COCONUT: return "41";
    case PLATFORM_VOYAGER: return "voyager";
    case PLATFORM_KANGAROO: return "hp75";
    default: return NULL;
  }
}

bool np_overlay_available(np_app *app) { return np_overlay_family(app) != NULL; }

/* The KML's model ("15c", "15c-192"), which an entry's models="..." names. */
static const char *app_model(const np_app *app) {
  return app && app->kml && app->kml->model ? app->kml->model : "";
}

bool np_overlay_entry_fits(const np_app *app, size_t index) {
  const np_overlay_entry *e = np_overlay_entry_at(index);
  const char *family = np_overlay_family(app);
  if (!e || !family || strcmp(e->family, family))
    return false;
  if (!e->models)
    return true;
  const char *model = app_model(app);
  size_t length = strlen(model);
  for (const char *m = e->models; *m;) {
    while (*m == ' ')
      m++;
    size_t word = strcspn(m, " ");
    if (word && word == length && !strncmp(m, model, length))
      return true;
    m += word;
  }
  return false;
}

bool np_overlay_group_fits(const np_app *app, size_t group) {
  for (size_t i = 0; group < library.groups && i < library.count; i++)
    if (library.entry[i].group == library.group[group] && np_overlay_entry_fits(app, i))
      return true;
  return false;
}

bool np_overlay_menu_grouped(const np_app *app) {
  enum { flat_limit = 3 };
  unsigned fits = 0;
  for (size_t i = 0; i < library.count; i++)
    if (np_overlay_entry_fits(app, i) && ++fits > flat_limit) return true;
  return false;
}

/* An overlay for another keyboard is refused with a message. */
static bool family_fits(const np_app *app, const np_overlay *overlay, char *error, size_t error_size) {
  const char *family = np_overlay_family(app);
  if (!overlay || (family && !strcmp(family, overlay->family)))
    return true;
  if (error && error_size) {
    const char *name = "Voyager (HP-10C to HP-16C)";
    if (!strcmp(overlay->family, "41"))
      name = "HP-41";
    else if (!strcmp(overlay->family, "hp75"))
      name = "HP-75";
    snprintf(error, error_size, "This overlay is for the %s keyboard, not this calculator's.", name);
  }
  return false;
}

int np_overlay_choice(const np_app *app) {
  return !app || !app->overlay_choice ? -1 : app->overlay_choice < 0 ? -2 : app->overlay_choice - 1;
}

static bool show(np_app *app, np_overlay *overlay, int choice, char *error, size_t error_size) {
  if (!family_fits(app, overlay, error, error_size)) {
    np_overlay_free(overlay);
    return false;
  }
  if (!np_set_overlay(app, overlay, error, error_size))
    return false;
  app->overlay_choice = choice;
  app->overlay_from_module = false;
  return true;
}

bool np_overlay_choose(np_app *app, int index, char *error, size_t error_size) {
  if (error && error_size)
    *error = 0;
  if (!app)
    return false;
  if (index < 0)
    return show(app, NULL, 0, error, error_size);
  const np_overlay_entry *entry = np_overlay_entry_at((size_t)index);
  if (!entry || !np_overlay_entry_fits(app, (size_t)index)) {
    if (error && error_size)
      snprintf(error, error_size, "No such overlay.");
    return false;
  }
  size_t size = 0;
  char *text = read_file(entry->path, OV_MAX_BYTES, &size);
  if (!text) {
    if (error && error_size)
      snprintf(error, error_size, "Cannot read %s (an overlay is at most 8 MB of text).", entry->path);
    return false;
  }
  char why[400] = "";
  np_overlay *overlay = np_overlay_parse(text, size, why, sizeof why);
  free(text);
  if (!overlay && error && error_size)
    snprintf(error, error_size, "%s: %s", entry->path, why);
  return overlay && show(app, overlay, index + 1, error, error_size);
}

bool np_overlay_choose_text(np_app *app, const char *text, size_t length, char *error, size_t error_size) {
  np_overlay *overlay = np_overlay_parse(text, length, error, error_size);
  if (!overlay)
    return false;
  overlay->source = malloc(length + 1);
  if (!overlay->source) {
    np_overlay_free(overlay);
    if (error && error_size)
      snprintf(error, error_size, "Out of memory.");
    return false;
  }
  memcpy(overlay->source, text, length);
  overlay->source[length] = 0;
  return show(app, overlay, -1, error, error_size);
}

static int entry_index(const char *id) {
  if (!id)
    return -1;
  for (size_t i = 0; i < library.count; i++)
    if (!strcmp(id, library.entry[i].id))
      return (int)i;
  return -1;
}

static np_overlay *module_overlay(const char *path) {
  if (!path)
    return NULL;
  const char *ext = strrchr(path, '.');
  size_t stem = ext && !strpbrk(ext, "/\\") ? (size_t)(ext - path) : strlen(path);
  char *sidecar = malloc(stem + sizeof ".nov");
  if (!sidecar)
    return NULL;
  memcpy(sidecar, path, stem);
  memcpy(sidecar + stem, ".nov", sizeof ".nov");
  FILE *f = fopen(sidecar, "rb");
  free(sidecar);
  if (!f)
    return NULL;
  long size = fseek(f, 0, SEEK_END) ? -1 : ftell(f);
  char *text = size > 0 && (unsigned long)size <= OV_MAX_BYTES ? malloc((size_t)size) : NULL;
  np_overlay *overlay = NULL;
  if (text && !fseek(f, 0, SEEK_SET) && fread(text, 1, (size_t)size, f) == (size_t)size)
    overlay = np_overlay_parse(text, (size_t)size, NULL, 0);
  free(text);
  fclose(f);
  return overlay;
}

/* The HP-75 ROMs that have an overlay, by the SHA-256 of the bytes plugged in. An imported ROM's
   filename may differ from the bundled name or refer to a different image. The Data Comm
   overlay has no ROM here. */
static const struct {
  const char *id;
  int kb;
  const char *sha256;
} hp75_overlay_roms[] = {
  { "75/text-formatter", 8, "072f246770f34382bdcff02d2eb330b045f81ec88233d57f6a409337c05c3da8" },
  { "75/visicalc", 32, "0297a90ae29f85aefde9492dea704a2f7837ba3a23c84d139ddc019ef596e76d" },
  { "75/diagnostic", 8, "c2980a2fd19e101917b1fcd66291cbcce2b1a3d9aace7b0a8c74512adcc5d564" },
};

static bool hp75_module_has_hash(const hp75_module_t *module, int kb, const char *hex) {
  if (module->port < 1 || module->type != 'O' || module->kb != kb || !module->data)
    return false;
  uint8_t hash[SIZE_OF_SHA_256_HASH];
  calc_sha_256(hash, module->data, (size_t)module->kb * 1024);
  char text[2 * SIZE_OF_SHA_256_HASH + 1];
  for (int i = 0; i < SIZE_OF_SHA_256_HASH; i++)
    snprintf(text + 2 * i, 3, "%02x", hash[i]);
  return !strcmp(text, hex);
}

/* The overlays of the ROMs plugged into the HP-75, in the order of the table above. */
static size_t hp75_overlays_for_roms(np_app *app, int *out, size_t max) {
  const hp75_t *m = capricorn_machine(app->sim);
  size_t n = 0;
  for (size_t r = 0; m && r < sizeof hp75_overlay_roms / sizeof *hp75_overlay_roms && n < max; r++) {
    bool plugged = false;
    for (int i = 0; i < HP75_MAX_MODULES && !plugged; i++)
      plugged = hp75_module_has_hash(&m->device75[i], hp75_overlay_roms[r].kb, hp75_overlay_roms[r].sha256);
    int index = plugged ? entry_index(hp75_overlay_roms[r].id) : -1;
    if (index >= 0 && np_overlay_entry_fits(app, (size_t)index))
      out[n++] = index;
  }
  return n;
}

size_t np_overlay_module_entries(np_app *app, int *out, size_t max) {
  const char *family = np_overlay_family(app);
  if (!family || !max)
    return 0;
  if (!strcmp(family, "hp75"))
    return hp75_overlays_for_roms(app, out, max);
  if (strcmp(family, "41"))
    return 0;
  size_t n = 0;
  for (int port = 1; port <= 4; port++) {
    plugin_module_t *module = plugin_module_get_by_port(app->sim, port);
    np_port_module header;
    if (!module || !plugin_module_get_path(module) || !np_port_module_read(plugin_module_get_path(module), &header))
      continue;
    int i = np_standard_module_index(&header);
    if (i < 0 || (unsigned)i >= np_module_info_count)
      continue;
    /* "41/application-pacs/math-intg.nov,41/application-pacs/math-trans.nov": each a library ID with ".nov" */
    for (const char *file = np_module_infos[i].overlay_files; file && *file;) {
      const char *end = strchr(file, ',');
      size_t len = end ? (size_t)(end - file) : strlen(file);
      char id[256];
      if (len > 4 && len - 4 < sizeof id && !strncmp(file + len - 4, ".nov", 4)) {
        memcpy(id, file, len - 4);
        id[len - 4] = 0;
        int index = entry_index(id);
        bool listed = false;
        for (size_t k = 0; k < n; k++)
          listed |= out[k] == index;
        if (index >= 0 && !listed && n < max && np_overlay_entry_fits(app, (size_t)index))
          out[n++] = index;
      }
      file = end ? end + 1 : file + len;
    }
  }
  return n;
}

void np_overlay_modules_changed(np_app *app) {
#ifdef NP_LITE_CORE
  (void)app;
#else
  const char *family = np_overlay_family(app);
  if (!app->face || (app->overlay && !app->overlay_from_module) || !family || strcmp(family, "41"))
    return;                          /* module overlays are the HP-41's */
  for (int port = 1; port <= 4; port++) {
    plugin_module_t *module = plugin_module_get_by_port(app->sim, port);
    if (!module)
      continue;
    np_overlay *overlay = module_overlay(plugin_module_get_path(module));
    bool shown = overlay && show(app, overlay, -1, NULL, 0);
    /* HP's Advantage Pac includes the TVM overlay. */
    if (!shown && !strcmp(plugin_module_get_digest(module),
        "c494564ab816fdaeefab3adb3b1fa74f2253b678f9e8272589163e7afe0e0763")) {
      int index = entry_index("41/application-pacs/advantage-tvm");
      shown = index >= 0 && np_overlay_choose(app, index, NULL, 0);
    }
    if (shown) {
      app->overlay_from_module = true;
      return;
    }
  }
  if (app->overlay_from_module)
    np_overlay_choose(app, -1, NULL, 0);
#endif
}

const char *np_overlay_state_id(const np_app *app) {
  if (app->overlay_from_module || app->overlay_choice < 0)
    return NULL;
  if (!app->overlay_choice)
    return "none";
  const np_overlay_entry *entry = np_overlay_entry_at((size_t)app->overlay_choice - 1);
  return entry ? entry->id : NULL;
}

const char *np_overlay_state_text(const np_app *app) {
  return app->overlay && !app->overlay_from_module ? app->overlay->source : NULL;
}

void np_overlay_restore(np_app *app, const char *id, const char *text) {
#ifdef NP_LITE_CORE
  (void)app; (void)id; (void)text;
#else
  if (!app->face || !np_overlay_available(app))
    return;
  if (text && np_overlay_choose_text(app, text, strlen(text), NULL, 0))
    return;
  int index = entry_index(id);
  if (index >= 0 && np_overlay_choose(app, index, NULL, 0))
    return;
  if (app->overlay)
    np_overlay_choose(app, -1, NULL, 0);
  np_overlay_modules_changed(app);
#endif
}
#endif
