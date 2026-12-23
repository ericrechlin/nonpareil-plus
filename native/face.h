/* SPDX-License-Identifier: GPL-2.0-or-later */
/* Adaptive (parametric vector) calculator faces. See
 * doc/native/adaptive-skins-poc.md.
 *
 * A face description (*.face) is resolved for any target width x height:
 * shapes, keys and spacing normally stretch per axis (sx, sy). Text, corner
 * radii, stroke widths and LCD digit cells scale by s = min(sx, sy).
 * With "stretch-controls", a "stretch-anchor X Y" also sets the origin for
 * uniform scaling of following keys, switches and switch-label hit boxes.
 * Their anchor moves per axis and the geometry, press travel and conditional
 * artwork use s together away from the natural aspect.
 * The result fills an ordinary kml_t (buttons, display, digits, segments,
 * annunciators) plus pixel buffers, so the rest of the core is unchanged.
 *
 * Saturn: the Saturn emulators (Emu71, Emu48, ...) vendor face.c
 * and face_raster.c, compiled with NP_FACE_EMBED, and read a face through
 * np_face_key_count(), np_face_key(), np_face_matrix(), np_face_has_compact()
 * and np_face_set_compact(). A face with a "matrix" has a dot matrix display
 * instead of digits; its annunciators lie where the face puts them, beside or
 * in the glass, numbered as the KML's "Annunciator N" blocks are, from 1, and
 * may be bold; a key may have pressed artwork ("when key CODE 1 ..."),
 * painted by np_face_paint_key(); a gradient may run sideways ("gradient C1
 * C2 horizontal"). "compact X Y W H" names the display and keyboard without
 * the bezel. Everything a face had before reads as before. */
#ifndef NP_FACE_H
#define NP_FACE_H
#include "face_compat.h"
#include <stddef.h>
#ifdef NP_FACE_INT_BOOL
#define bool int
#endif

#define NP_FACE_MAX_KEYS 96
/* Turned text ("angle") and items that move with a pressed key ("cap"). A Nonpareil-Lite page has the faces
 * packed in it only, and none uses them: its engines do without that code. */
#ifdef NP_LITE_CORE
#define NP_FACE_TURNS_AND_CAPS 0
#else
#define NP_FACE_TURNS_AND_CAPS 1
#endif
#define NP_FACE_CAP_KEYS 4        /* the keys one "cap" item can move with: a four-way key */
#define NP_FACE_MAX_ANN 64
#define NP_FACE_MAX_SEGMENTS 17      /* KML_MAX_SEGMENT */
#define NP_FACE_MAX_POINTS 60        /* per segment outline and per hole (the HP-19C roundel is 57; a line holds 62) */
#define NP_FACE_MAX_HOLES 4          /* per segment: "hole" rings, filled even-odd with the outline (the 19C ring: inner circle and two letters) */
#define NP_FACE_MAX_SWITCHES 4       /* KML_MAX_SWITCH */
#define NP_FACE_MAX_POSITIONS 4      /* KML_MAX_SWITCH_POSITION */
#define NP_FACE_MIN_SIZE 64          /* smallest resolved canvas side */
#define NP_FACE_MAX_SIZE 8192        /* largest resolved canvas side */

/* Smallest annunciator text, in pixels, at any render size. */
#define NP_FACE_ANN_MIN_PX 7.0

/* Text weights, and the face's font slot for each (a face may name a
 * regular, a bold and a medium font; a missing weight uses regular). */
/* Book: Regular emboldened a quarter of the way to Bold (the Voyagers' annunciators). */
enum { NP_FACE_REGULAR, NP_FACE_BOLD, NP_FACE_MEDIUM, NP_FACE_BOOK, NP_FACE_WEIGHTS };

typedef struct np_face np_face;

enum { NP_FACE_ALIGN_LEFT, NP_FACE_ALIGN_CENTER, NP_FACE_ALIGN_RIGHT };
/* A face's "tag NAME" marks following items until "tag none". Overlays
 * recolour the frame and panel and replace legends; they drop the wordmark
 * items too (the landscape HP-41's HEWLETT-PACKARD in its ring, which an
 * overlay may cover, and its gap in the ring). A key-legend item is the
 * printing on a key's top (its draw item's key is the code of the key declared
 * last before it): an overlay that relabels that key drops it. A key-front item
 * is the printing on the key's front (a Voyager's blue legend), keyed the same
 * way: "relabel KEY front" drops it. Magnification
 * scales tagged display-frame rectangles together with the display glass. */
enum {
  NP_FACE_TAG_NONE, NP_FACE_TAG_FRAME, NP_FACE_TAG_PANEL,
  NP_FACE_TAG_LEGEND, NP_FACE_TAG_DISPLAY_FRAME,
  NP_FACE_TAG_OVERLAY_UP, NP_FACE_TAG_OVERLAY_DOWN, NP_FACE_TAG_KEY_LEGEND,
  NP_FACE_TAG_WORDMARK, NP_FACE_TAG_KEY_FRONT
};
/* NP_FACE_TRANSLUCENT_WINDOW: the Qt front end draws into a translucent window, as a web page or a phone's view is. */
#if defined(NP_LITE_CORE) || defined(__EMSCRIPTEN__) || defined(__ANDROID__) || defined(NP_FACE_TRANSLUCENT_WINDOW)
#define NP_FACE_ALPHA_SURROUND
/* A path that removes coverage from the premultiplied face layer. */
#define NP_FACE_CUTOUT 0x00ffffffu
#endif
enum { NP_FACE_RECT = 1, NP_FACE_ELLIPSE, NP_FACE_LINE, NP_FACE_TEXT, NP_FACE_PATH };
/* A filled path's commands ("path"): move, line, quadratic curve (cx, cy the
 * control point). Contours close themselves; nonzero winding. */
enum { NP_FACE_PATH_MOVE = 1, NP_FACE_PATH_LINE, NP_FACE_PATH_QUAD, NP_FACE_PATH_CUBIC };
/* QUAD: control (cx, cy). CUBIC: controls (cx, cy) and (cx1, cy1). */
typedef struct { int type; double x, y, cx, cy, cx1, cy1; } np_face_path_vertex;

typedef struct { int x, y, w, h; } np_face_box;

typedef struct {
  np_face_box tile, cover;
  size_t first, end;       /* drawing items in the moving assembly */
  int ink_x, travel;      /* first dot and horizontal travel in resolved pixels */
  double ink_bottom, pitch;
} np_face_printhead;

typedef struct {
  np_face_printhead geometry;
  uint32_t *back, *head, *front;
  struct np_printer_ink *ink;
} np_face_printer;

/* A fill modifier sampled at absolute target pixel coordinates. */
enum { NP_FACE_TEXTURE_NONE, NP_FACE_TEXTURE_SHEEN, NP_FACE_TEXTURE_BRUSHED,
       NP_FACE_TEXTURE_GRAIN };
typedef struct {
  int kind;
  int strength;           /* maximum RGB channel adjustment, 0..32 */
  int scale;              /* grain footprint/spacing or brush pitch in device pixels, sheen density divisor */
  int density;            /* extra grain centres per cell, 0..12 */
  bool item_phase, signed_sheen;
  int fade_height;        /* signed sheen reaches full strength at this rendered height */
  unsigned speckles;      /* selected samples per 256 pixels at scale 1 */
  int columns, rows;      /* optional lighting samples across the full shape */
  unsigned char *light;   /* immutable after parse, owned by the face item */
  int adaptive_height;    /* adaptive grain: -1 before resolve, then face height in pixels */
  int origin_x, origin_y; /* adaptive grain origin on a letterboxed canvas */
  int nx, ny;             /* brushed direction's normal, in 1/4096 units */
  uint32_t seed;
} np_face_texture;

/* One resolved drawing operation, in target pixels (floating point). */
typedef struct {
  int kind;
  double x, y, w, h;      /* rect/ellipse bounds; line: (x,y)-(x+w,y+h) */
  double radius;          /* rect corner radius */
  double width;           /* stroke or line width */
  uint32_t fill, fill2;   /* ARGB */
  bool gradient;            /* gradient fill->fill2 */
  bool horizontal;          /* Saturn: the gradient runs along x, not y */
  np_face_texture texture;
  uint32_t stroke;        /* ARGB stroke colour, 0 = none */
  double size;            /* text em size in pixels */
  double yscale;          /* Saturn: vertical text scale, zero means default */
#if NP_FACE_TURNS_AND_CAPS
  double angle;           /* text: degrees about (x, y), clockwise as seen ("angle"); 0 level */
  /* "cap CODE[,CODE...]": the item is part of these keys' caps. While one of them is pressed it is
   * drawn (cap_dx, cap_dy) from its place, that key's travel; cap_count 0: not a cap's item. */
  int cap_count, cap_key[NP_FACE_CAP_KEYS];
  double cap_dx[NP_FACE_CAP_KEYS], cap_dy[NP_FACE_CAP_KEYS];
#endif
  int align;              /* text horizontal alignment at x */
  int bold;               /* text weight: NP_FACE_REGULAR, _BOLD or _MEDIUM */
  const char *text;       /* UTF-8, owned by the face; y is the cap-height centre */
  int baseline;           /* text: y is the baseline instead (back labels) */
  int when;               /* 0: always drawn; N + 1: only while switch N is at */
  int when_position;      /* this position (face statement "when N P ...") */
  int when_key;           /* Saturn: only while key "key" is pressed (key_state 1) or is not (0) */
  int key, key_state;
  int uniform;            /* a shape scaled by s about its anchor ("uniform") */
  bool legend_anchor;     /* text: its own "uniform AX AY" anchor, design units in */
  double anchor_x, anchor_y; /* anchor_x/y; a legend's runs share it (np_face_apply_guise) */
  int tag;                /* NP_FACE_TAG_*: the item's role for an overlay or magnification */
  const unsigned char *font; /* text: a TrueType font of its own (np_face_apply_guise), NULL: the face's */
  const np_face_path_vertex *path; /* Owned by the face or layout. */
  int path_count;         /* target = (px + x * psx, py + y * psy) */
  double px, py, psx, psy;
  int source_line;        /* original editor selection row */
} np_face_draw;

typedef struct {
  int count;              /* points */
  double x[NP_FACE_MAX_POINTS], y[NP_FACE_MAX_POINTS]; /* design cell units */
  int holes;              /* "hole" rings after the outline, filled even-odd: a point inside the */
  int hole_count[NP_FACE_MAX_HOLES];          /* outline and inside an odd number of holes is */
  double hole_x[NP_FACE_MAX_HOLES][NP_FACE_MAX_POINTS], /* unlit (the roundel's counters) */
         hole_y[NP_FACE_MAX_HOLES][NP_FACE_MAX_POINTS];
} np_face_polygon;

typedef struct {
  int width, height;      /* target canvas */
  double sx, sy, s;       /* per-axis scales after aspect limits; s = min */
  double ox, oy;          /* letterbox offset when the aspect limits apply */
  uint32_t background;    /* canvas/letterbox fill */
  int key_count;
  int key_code[NP_FACE_MAX_KEYS];
  np_face_box key[NP_FACE_MAX_KEYS];
  np_face_box key_cover[NP_FACE_MAX_KEYS];  /* optional press shading beyond the rounded hit box */
  np_face_box display;    /* display glass, absolute */
  np_face_box dm_matrix;  /* dot matrix, absolute, when enabled */
  np_face_box magnified_glass; /* optional alternate display glass */
  uint32_t lcd_bg, lcd_fg;
  int digit_count;
  np_face_box digits;     /* x,y absolute origin of digit 0; w,h one cell */
  int digit_span;         /* first to last digit origin, for evenly spread cells */

  int digit_pitch;        /* x advance per digit; 0 = digits.w (magnified
                           * layouts may pack the cells closer than the cell
                           * width, the gap being inside the cell design) */
  double cell_w, cell_h;  /* design cell size */
  double cell_x0, cell_y0; /* design origin the cell maps from: 0 0, or the
                            * ink box's corner when Magnify Display crops the
                            * cell to the glyphs */
  int ann_count;
  int ann_index[NP_FACE_MAX_ANN];      /* KML annunciator number = digit 0..15; a dot matrix face: the
                                        * number of the KML's "Annunciator N" block, from 1 */
  bool ann_bold[NP_FACE_MAX_ANN];      /* Saturn: the text is in the bold font */
  int ann_weight[NP_FACE_MAX_ANN];     /* the text's weight (NP_FACE_REGULAR, ...): "annunciator N ... book" */
  np_face_box ann[NP_FACE_MAX_ANN];    /* relative to the display origin */
  double ann_size[NP_FACE_MAX_ANN];
  double ann_yscale[NP_FACE_MAX_ANN];
  const char *ann_text[NP_FACE_MAX_ANN];
  const np_face_polygon *segment[NP_FACE_MAX_SEGMENTS]; /* by KML bit */
  int sign_segment;                    /* "sign LETTER": 1 + the bit the leftmost cell draws for its g; 0 none */
  /* Slide switches ("switch N X Y W H POSITIONS DEFAULT [area X Y W H]"):
   * the box (hit area) and the area repainted per position (the box unless
   * given) resolve like keys. position[N] is what np_face_paint draws switch
   * N at: its default after resolve. */
  int switch_count;
  int switch_number[NP_FACE_MAX_SWITCHES];
  np_face_box switch_box[NP_FACE_MAX_SWITCHES];
  np_face_box switch_area[NP_FACE_MAX_SWITCHES]; /* repainted per position */
  int switch_positions[NP_FACE_MAX_SWITCHES], switch_default[NP_FACE_MAX_SWITCHES];
  int position[NP_FACE_MAX_SWITCHES];  /* by switch number */
  /* Each position's printed label rectangle, resolved like
   * the switch box; a tap there selects that position. */
  bool switch_has_label[NP_FACE_MAX_SWITCHES][NP_FACE_MAX_POSITIONS];
  np_face_box switch_label[NP_FACE_MAX_SWITCHES][NP_FACE_MAX_POSITIONS];
  /* Printer paper ("paper X Y W H", the HP-10): the
   * rectangle np_render prints into, resolved like a key. */
  bool has_paper, paper_after_print;
  np_face_box paper;
  np_face_printhead printhead;
  /* Control beside the roll, resolved like a key. Topcats wire it to PICK. */
  bool has_paper_button;
  np_face_box paper_button;
  int paper_button_key;  /* index + 1 in key[], or 0 for a static button */
  size_t draw_count;
  np_face_draw *draw;     /* allocated by np_face_resolve */
  void *stretch_path_memory; /* adjusted vertices for paths with point anchors */
  double overlay_scale;   /* output pixels per overlay design pixel */
  bool overlay_shown;     /* selects overlay-up or overlay-down artwork */
  /* A keyboard overlay's button (a board's, native/overlay.h) has this key's box: its pressed look
   * is the overlay's ("when key" items), painted as a key's pressed artwork (np_face_press_art). */
  bool key_overlay[NP_FACE_MAX_KEYS];
  double editor_overlay_board[4];  /* origin and scales of board coordinates */
  double editor_overlay_wordmark[4]; /* bounds of the reference's wordmark */
  double editor_overlay_legend[NP_FACE_MAX_KEYS]; /* reference legend baseline by key */
  void *overlay_memory;   /* path vertices of an applied overlay (np_overlay_apply) */
  void *guise_memory;     /* path vertices of another face's keys (np_face_apply_guise) */
  void *keymap_memory;    /* the computer keys' names (np_face_apply_keymap) */
  bool artwork;           /* an artwork-only face: its background keeps its alpha */
  int compact;            /* Saturn: the "compact" rectangle was resolved */
  np_face_box compact_clip; /* target viewport of the compact crop */
  int seam_x, seam_y;     /* compact artwork is spliced at these raster edges */
  double cut_x, cut_y;    /* scroll the source artwork by these amounts past the seams */
} np_face_layout;

#if NP_FACE_TURNS_AND_CAPS
/* The box (x0, y0, x1, y1) that holds the box given after it is turned "angle" degrees about (ax, ay). */
void np_face_turn_box(double ax, double ay, double angle, double *x0, double *y0, double *x1, double *y1);
#endif
/* Parse a face file. On failure returns NULL and writes a message. */
np_face *np_face_load(const char *path, char *error, size_t error_size);
np_face *np_face_load_checked(const char *path, const char *bytes, size_t size,
                              char *error, size_t error_size, int *bad_statement);
np_face *np_face_load_bytes(const char *path, const char *bytes, size_t size,
                            char *error, size_t error_size);
/* An artwork-only face (a printer plate or case component) needs no display,
   keys or font, and its lettering is outlined. */
np_face *np_face_load_artwork(const char *path, const char *bytes, size_t size,
                              char *error, size_t error_size);
void np_face_free(np_face *face);
/* Load the face a KML names (a plain file name beside the KML). */
np_face *np_face_load_beside(const char *kml_path, const char *face_name,
                             char *error, size_t error_size);
int np_face_design_width(const np_face *face);
int np_face_design_height(const np_face *face);
/* The whole face's design size, compact or not (the size
 * 1x is measured on, so a zoom keeps its key size in Compact mode). */
int np_face_whole_width(const np_face *face);
int np_face_whole_height(const np_face *face);
/* The design size: what np_face_resolve maps onto a canvas, the whole face
 * or, after np_face_set_compact(face, true), its compact rectangle. */
const char *np_face_font(const np_face *face, int bold); /* path or NULL */
/* Font bytes of a weight (a missing weight falls back to regular). */
const unsigned char *np_face_font_data(const np_face *face, int bold, size_t *size);
/* Entry i of the face's strings: drawing items ("" for non-text), then
 * annunciators; NULL past the end. Used to validate glyph coverage. */
const char *np_face_text(const np_face *face, size_t i, int *bold);

/* Resolve for width x height. Returns false for out-of-range sizes or
 * allocation failure, leaving *out zeroed. Free with np_face_layout_free. */
bool np_face_resolve(const np_face *face, int width, int height,
                     np_face_layout *out);
bool np_face_resolve_preview(const np_face *face, double width, double height, np_face_layout *layout);
void np_face_layout_free(np_face_layout *layout);

/* Panamatik: a calculator's default face dressed as the calculator its board
 * runs. Each key the guest face also has gets the guest's artwork from its cover (cap, colours,
 * legends; the guest's fonts), fitted to this key; the items between the bottom key row and the
 * nameplate (the Continuous Memory emblem) give way to the label, which is drawn there in
 * label_font. With no room under the keys: beside the display, in the column a landscape
 * Woodstock face keeps for the Continuous Memory script (which gives way), on two lines; else
 * under the slide switches, or above them. A slide switch and its labels stay. The layout
 * keeps pointers into the guest face: it must outlive the layout. A NULL guest changes only the
 * label. The label stays clear of the legends under the bottom key row. False, with the layout
 * unchanged, when the faces do not fit together or on allocation failure. */
typedef struct {
  const np_face *guest;
  const char *label;
  const unsigned char *label_font;
  /* The guest key a host key takes: the one whose code is the host's + 10 x row_shift (0: the
   * same code). With a shift (the HP-67E on a Woodstock face: 1, its top row is not on the
   * Woodstock), a legend of the guest's under a key goes with that key, and top_letters, when
   * not NULL, puts a letter above each key of the host's top row (from its first column), in the
   * style of the guest's legends under its own top row (the 67's a-e: its regular font and
   * shift-legend gold). */
  int row_shift;
  const char *top_letters;
} np_face_guise;
bool np_face_apply_guise(const np_face_guise *guise, np_face_layout *layout);
/* Help > Show Keyboard Mappings: the computer keys that press each key, printed on
 * it in a box, as on a computer's key, over its own legends, faded. label[i][0] is the key with
 * code[i]'s first (the one shown alone when two do not fit), label[i][1] its second or "". */
#define NP_FACE_KEYMAP_LABELS 2
#define NP_FACE_KEYMAP_TEXT 16
typedef struct {
  int count;
  int code[NP_FACE_MAX_KEYS];
  char label[NP_FACE_MAX_KEYS][NP_FACE_KEYMAP_LABELS][NP_FACE_KEYMAP_TEXT];
  const unsigned char *font;  /* TrueType for the names */
  size_t font_size;
} np_face_keymap;
/* The legend's opacity under the names, of 255, and the colours of the boxes. */
#define NP_FACE_KEYMAP_FADE 80u
#define NP_FACE_KEYMAP_BOX 0xfffffffeu
#define NP_FACE_KEYMAP_INK 0xff101010u
bool np_face_apply_keymap(const np_face_keymap *map, np_face_layout *layout);
/* The ARGB value of the face's named colour (its "color NAME #hex" statement). */
bool np_face_colour(const np_face *face, const char *name, uint32_t *out);
/* ---- Saturn emulators ---------------------------------------- */
/* The keys in file order: how many, and key k's code and whether "when key"
 * items draw it pressed (np_face_paint_key). */
int np_face_key_count(const np_face *face);
bool np_face_key(const np_face *face, int k, int *code, bool *has_down);
/* "matrix COLS ROWS": the dot matrix filling the display rectangle, each dot
 * W / COLS x H / ROWS design pixels. False without one (a face with digits). */
bool np_face_matrix(const np_face *face, int *cols, int *rows);
#ifndef NP_FACE_EMBED
struct np_app;
/* The digit segments in cells of another size, w x h pixels, from the laid-out face
 * of an open app (the DM Style HP-41's smaller lines); NULL without one. */
struct np_segment_coverage *np_face_segment_coverage(struct np_app *a, int w, int h);
/* The HP-75C: lit annunciator N of a dot matrix face drawn onto the frame. */
bool np_face_matrix_annunciator(struct np_app *a, int n, uint32_t fg);
#endif
/* The annunciators of a dot matrix face, "annunciator N X Y W H SIZE [bold]
 * "TEXT"", are numbered as the KML's "Annunciator N" blocks: from 1
 * (np_face_layout.ann_index). A face with digits keeps its numbers from 0. */
/* "compact X Y W H": the display and the keyboard without the bezel. */
bool np_face_has_compact(const np_face *face);
/* Enable or disable the compact layout. Resolving it applies the crop,
 * group edits and band removal. A face without "compact" stays full. */
void np_face_set_compact(np_face *face, bool on);
/* Record the natural source canvas after KML FacePixels rounding, before zoom.
 * Changing the Compact setting clears this optional reference size. */
void np_face_set_source_size(np_face *face, int width, int height);

/* Faces a KML may name together (a landscape and a portrait arrangement of
 * one calculator) must agree on everything the rest of the
 * core sees by number: key codes, annunciator indices, segment bits and the
 * digit count. False with a message otherwise. */
bool np_face_compatible(const np_face *a, const np_face *b, char *error,
                        size_t error_size);
/* The face to show at width x height, current or other (other may be NULL):
 * the portrait face when the window is taller than square, the landscape face
 * when it is wider, and current when it is exactly square
 * (one adaptive skin per model). A face is landscape when its design is at
 * least as wide as tall. */
const np_face *np_face_pick(const np_face *current, const np_face *other,
                            int width, int height);

/* View > Magnify Display:
 * grow the digits of an already-resolved layout inside the display glass.
 * display is the glass, glyph the ink box of digit 0 (the lit segments'
 * bounds, not the cell), pitch the x advance from one digit to the next, of
 * digit_count digits; anns[N] are the annunciator keep-outs (relative to the
 * display origin). All in target pixels.
 *
 * The glyphs grow by one factor in both axes, as far as the glass (less a
 * margin) and the annunciators allow; the gap between glyphs may shrink
 * relative to the glyph, to 0.45 of its width (or the plain face's own ratio
 * if that is smaller), but the row never gets narrower than the plain one
 * and the digits never get smaller. When the width alone stops them short
 * of 1.75 times their height, the digits grow taller still, up to 1.75 times
 * (at most 1.75 times taller than wide relative to the plain glyph). The row
 * stays centered where the plain row was, moved only as far as needed to
 * stay inside the glass.
 *
 * out receives the new origin of digit 0's ink box, the glyph's scale in
 * each axis and the new pitch; false (nothing changes) when the digits
 * cannot grow. */
typedef struct {
  double x, y, sx, sy, pitch;
} np_face_magnified;
bool np_face_magnify_layout(const np_face_box *display, const np_face_box *glyph,
                            double pitch, int digit_count, const np_face_box *anns,
                            int ann_count, np_face_magnified *out);

/* DM Style: re-lay the resolved glass of a Voyager for
 * the Voyager dot matrix, which takes the left of it (L->dm_matrix), and its
 * annunciators in three rows on the right, a place per text: f g C
 * PRGM / GRAD USER / D.MY BEGIN (G and RAD touch). The annunciators keep
 * their numbers. */
void np_face_layout_dm_display(const np_face *face, np_face_layout *layout, bool magnify);

struct np_app;
/* Open-time hook: the KML named a face (and perhaps a second one). Loads
 * them, resolves the first at its design size and fills the kml_t and image
 * buffers. */
bool np_face_open(struct np_app *a, const char *kml_path);
/* Re-resolve an adaptive face for a new canvas, switching to the KML's other
 * face when np_face_pick prefers it (the face not shown is kept for the next
 * resize). Calculator state, keys held, paper and peripherals are untouched;
 * geometry and pixels are rebuilt, and buttons keep their kml_t records (they
 * are matched by key code). A failure leaves the previous face and size in
 * place. No-op false for bitmap skins. */
/* Halve the HP-10 cell, keep it vertically centered, and return the
 * first-to-last origin distance that preserves the original row width. */
int np_hp10_compact_digits(np_face_box *cell, int count);
/* Fit the orientation selected for the available area at its design aspect. */
bool np_set_render_size_fitted(struct np_app *a, int width, int height);
bool np_set_render_size(struct np_app *a, int width, int height);
/* Whether np_set_render_size(a, width, height) would take the faceplate kept
 * from the size shown before (a phone rotated back): a layout without painting, so a frontend
 * need not announce it as a long one. 0: no; 1: yes; 2: one being painted ahead (np_paint_ahead),
 * which the resize waits for. */
int np_render_size_kept(struct np_app *a, int width, int height);
/* Paint, on a background thread at the lowest priority, the faceplate a later
 * np_set_render_size(a, width, height) would show (the other orientation, on a phone just opened),
 * which that resize then takes, waiting for the rest if it is still being painted; and
 * np_render_size_kept says 2 meanwhile, 1 once it is painted. False when there is nothing to
 * paint (shown or kept already, a bitmap face, or no background threads on this platform).
 * The faceplate kept before is dropped: one extra faceplate at most. Opening a face, an overlay,
 * Magnify Display or np_close stop it. */
bool np_paint_ahead(struct np_app *a, int width, int height);
/* np_paint_ahead at the caller's priority, for a faceplate wanted now but painted
 * off the caller's thread (a zoom step on Android, which shows the old one scaled meanwhile). */
bool np_paint_soon(struct np_app *a, int width, int height);
/* Drop the kept faceplate, stopping a paint ahead (np_close: before the face is freed). */
void np_face_kept_drop(struct np_app *a);
/* The rectangle {x, y, w, h} the face shown at
 * width x height takes in that raster, by np_face_resolve's arithmetic alone
 * (nothing is resolved or painted), and in rect[4] which face that is ('L'
 * or 'P'), chosen as np_set_render_size would choose it. A frontend that
 * stretches a raster it already holds onto a new canvas maps the old
 * rectangle onto the new one, and lays out again only when the face would
 * change. False for a bitmap skin or a size np_face_resolve refuses. */
bool np_face_rect(struct np_app *a, int width, int height, int rect[5]);
/* "Lock orientation". 0 lets the window's shape choose the
 * face; 'L' or 'P' keeps the landscape or the portrait face whatever the
 * shape (it letterboxes). The menu item locks the orientation shown
 * (np_shown_orientation); a frontend's Rotate moves the lock to the
 * other orientation. Applies at the next
 * np_set_render_size. No effect on a skin with one face. */
void np_set_orientation_lock(struct np_app *a, char lock);
char np_orientation_lock(const struct np_app *a);
/* With a lock set: show the locked face at its design size (switching face if
 * needed), so a frontend that sizes its window or canvas from the design size
 * opens in the locked orientation. False when nothing changed. */
bool np_show_locked_face(struct np_app *a);
/* Show the face of ORIENTATION ('L' or 'P') at its design size without locking it, so a frontend
 * can reopen a calculator in the orientation it was last shown in (the window's shape, or Rotate,
 * chose it) and size its window or canvas from the design size. False when nothing changed: a
 * skin with one face, or another letter. */
bool np_show_orientation(struct np_app *a, char orientation);
/* 'L' or 'P': the orientation of the KML's first face, the model's standard
 * one (landscape for the Voyagers, portrait for the upright models); 0 for a
 * bitmap skin. */
char np_standard_orientation(const struct np_app *a);
/* True when the skin has a landscape and a portrait face to choose from. */
bool np_has_two_orientations(const struct np_app *a);
bool np_is_adaptive(const struct np_app *a);
/* View > Magnify Display. True makes every later build
 * of the open calculator draw its digits grown inside the glass (adaptive
 * faces re-resolve now; a bitmap skin's digit geometry, segment coverage
 * and masks are rebuilt). Calculator state is untouched; the setting is
 * the frontend's to persist.
 *
 * The choice is kept per orientation. np_set_magnify and
 * np_magnify act on the orientation shown (np_shown_orientation); a resize
 * that switches to the other face shows it with that orientation's choice.
 * np_set_magnify_orientation sets either one (a frontend restoring its
 * saved choices at open), rebuilding only if it is the one shown. */
void np_set_magnify(struct np_app *a, bool on);
bool np_magnify(const struct np_app *a);
void np_set_magnify_orientation(struct np_app *a, char orientation, bool on);
bool np_magnify_orientation(const struct np_app *a, char orientation);
/* Compact mode: np_has_compact is true when the open
 * calculator's face (and its other orientation's, if any) has a "compact"
 * rectangle: the display, keys, switches and legends without the case,
 * nameplate and margins. A bitmap skin has none. np_set_compact shows that
 * rectangle in place of the whole face, or the whole face again, and
 * rebuilds at the size shown; np_face_design_width and _height give the new
 * design size, so the frontend sizes its window or view from them after.
 * Calculator state is untouched; the setting is the frontend's to persist. */
bool np_has_compact(const struct np_app *a);
bool np_compact(const struct np_app *a);
void np_set_compact(struct np_app *a, bool on);
/* Help > Show Keyboard Mappings on a default face (np_face_apply_keymap); grayed
 * for the other faceplates and bitmap skins. np_keymap_labels_refresh lays the names out again
 * after the keyboard scheme changed (np_set_keymap_scheme). */
bool np_has_keymap_labels(const struct np_app *a);
/* The names Show Keyboard Mappings prints on key `code`: its bindings (np_key_bindings) by
   name, the first first, two that print alike once. Returns how many (0 to 2). */
unsigned np_key_names(const struct np_app *a, int code, char names[NP_FACE_KEYMAP_LABELS][NP_FACE_KEYMAP_TEXT]);
bool np_keymap_labels(const struct np_app *a);
void np_set_keymap_labels(struct np_app *a, bool on);
void np_keymap_labels_refresh(struct np_app *a);
/* 'L' or 'P': the orientation of the face shown (a bitmap skin's by its
 * design size: landscape when at least as wide as tall); 0 with no skin. */
char np_shown_orientation(const struct np_app *a);
/* After a skin switch: show the new skin with the saved choice of the
 * orientation it shows (and its overlay), rebuilding as needed. */
void np_magnify_refresh(struct np_app *a);

struct np_overlay;
/* Show an HP-41 keyboard overlay (native/overlay.h) on the adaptive face, at
 * the current size, or the plain faceplate for NULL. Takes ownership of the
 * overlay (it is freed with the app, or when replaced) whatever the result.
 * False, with a message, when the skin is a bitmap one, or the overlay's text
 * is not in the face's fonts (the plate is then left as it was). */
bool np_set_overlay(struct np_app *a, struct np_overlay *overlay, char *error, size_t error_size);

/* Panamatik, app-wide and on by default: a default face whose board runs
 * another calculator (from the firmware's model menu) shows that calculator's keys and the
 * firmware's name for it, "Panamatik HP-27E LP", under the bottom key row
 * (np_face_apply_guise). Call np_lp_guise_update after running the calculator and after
 * changing the setting: true when the face was laid out again (repaint all of it).
 * np_lp_guise_missing names a model whose default face folder was not there (the web
 * stages it, then calls np_lp_guise_retry). */
void np_set_lp_guise(bool on);
bool np_lp_guise(void);
bool np_lp_guise_update(struct np_app *a);
const char *np_lp_guise_missing(const struct np_app *a);
void np_lp_guise_retry(struct np_app *a);
const struct np_overlay *np_overlay_shown(const struct np_app *a);
/* The colour the face paints outside its faceplate (the rounded corners and
 * any letterbox bars): its "background", black when it names none. False for
 * bitmap skins. The window outline of Windows follows what this leaves. */
bool np_face_background(const struct np_app *a, uint32_t *colour);
#ifdef NP_FACE_INT_BOOL
#undef bool
#endif
#endif
