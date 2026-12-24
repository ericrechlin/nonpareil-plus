/* SPDX-License-Identifier: GPL-2.0-or-later */
#ifndef NP_CARD_VECTOR_H
#define NP_CARD_VECTOR_H
/* HP-67/97 magnetic cards drawn as vector art: the card, its
 * code squares, the HP badge, the title, the printed ID and the A-E labels, from a
 * side's entry in pacs/card-vector/<collection>.cards (tools/card_vector.py and
 * pacs/card-vector/README.md). Every frontend paints the same pixels.
 *
 * Geometry is the template measured on 204 HP-67/97 manual card images
 * (README.md there), in fractions of the card's width and of the template's height. */
#include <stdbool.h>
#include <stdint.h>
#include "card_presentation.h"

/* card width / height: the real card, 71 x 11 mm. The drawings' template
 * was measured at 6.19 on the manuals' pictures; card_vector.c takes the difference out of
 * the gap below the boxes along the top edge, so nothing printed changes size. */
#define NP_CARD_VECTOR_ASPECT 6.45
#define NP_CARD_65_PITCH 0.1705
#define NP_CARD_6797_PITCH 0.172
#define NP_CARD_VECTOR_UNIT 10000         /* coordinates: 1/10000 of the card's width */
#define NP_CARD_VECTOR_GRAPHICS 16
#define NP_CARD_VECTOR_LEGENDS 16
/* The white squares along an HP-67/97 card's top edge print the card's code N = 40 pac + card:
 * a start square, then N's units, tens and hundreds digits in BCD, least
 * significant bit first, 13 places in all. Each pac owns 40 numbers: 0 Standard, 1 Statistics,
 * 2 Math, 3 Electrical Engineering, 4 Business Decisions, 5 Mechanical Engineering, 6 Clinical
 * Lab, 7 Surveying, 8 Games, 9 Civil Engineering, 10 Navigation; "card" counts the pac's
 * printed cards from 1, A1 and A2 separately. Measured on 467 manual card images (card units). */
#define NP_CARD_CODE_PLACES 13
#define NP_CARD_CODE_LEFT 897.0       /* the start square's left edge */
#define NP_CARD_CODE_PITCH 427.2
#define NP_CARD_CODE_WIDTH 116.0

/* sRGB midpoint of #0f0f0f and #393836, rounded to the nearest channel value. */
#define NP_CARD_STOCK 0xff242423u
#define NP_CARD_VECTOR_YELLOW 0xffd0bf1b
#define NP_CARD_OUTLINE_POINTS 48
/* The card silhouette, in device pixels. Clipped bits follow the media tabs. */
int np_card_vector_outline(double width, double height, bool hp65, unsigned clipped,
                           double points[NP_CARD_OUTLINE_POINTS][2]);
/* Clip opaque card pixels to the stock outline, compositing with the given
 * background. Partial pixels use straight (unpremultiplied) ARGB. */
bool np_card_vector_clip(uint32_t *pixels, int width, int height, bool hp65,
                         unsigned clipped, uint32_t background);

typedef struct {
  int row;            /* 0 the f (gold) row, 1 the key (white) row, 2 the title */
  int key;            /* 0-4 for A-E, -1 for the title */
  bool gold;
  bool winding;
  char *path;         /* "M x y L x y ... Z ..." in card units */
} np_card_vector_graphic;

typedef struct {
  int x, baseline, cap;   /* in card units, like a graphic */
  int graphic;           /* one-based index of its graphic, or 0 for free text */
  bool gold;
  char text[96];
} np_card_vector_legend;

typedef struct {
  int hp65;                 /* "template: hp65": the HP-65 card, black ink on white */
  bool source_hp65;        /* HP-65 artwork shown in a different model’s holder */
  bool badge_right;         /* HP-65: the badge at the right end ("badge: right") */
  bool writing_surface;     /* factory-marked stock used for a blank or hand-labelled card */
  bool no_badge;            /* a card printed without the HP badge ("badge: none": the HP-67 Standard Pac's SD-12B) */
  int band_from;            /* where a card band's key columns start, in 1/10000 of the card's height (0 = the template's 0.46): SD-12B prints its title mid-card, so its band starts below it ("band-from: 6200") */
  int col_a, col_pitch;     /* where a card band finds key A's label and the pitch between keys, in 1/10000 of the card's width (0 = the template's): a card printed with its labels offset from the template's key columns (SD-12B) */
  bool rotate180;           /* the card turned upside down ("rotate: 180": the second side of SD-12B, whose sides are independent) */
  bool reversible;          /* opposed function rows with a central title */
  int track;                /* physical side, when the pac identifies the pair */
  bool tab_intact[2];       /* upright artwork: lower-right (1), upper-left (2) */
  bool star;                /* HP-65: the "*" printed left of key A ("star: yes") */
  bool title_gold;          /* a title printed in gold ("title-color: gold") */
  int title_center, id_right;   /* HP-65, measured: card units, 0 = the template's */
  int id_shift, title_shift;    /* HP-65, measured: the printed ID's and title's baseline, in 1/10000 of the card's height, from the template's (0 = the template's) */
  int label_shift;             /* HP-65 key label baselines, in the same units as title_shift */
  int label_room;              /* HP-65 label width limit, in 1/10000 of the card's width */
  bool ee2_lettering;       /* HP-65: Electrical Engineering Pac 2 lettering */
  bool edge_centered;       /* HP-65: center the short name along the right edge */
  char edge[32];            /* HP-65: the short name down the right edge */
  char id[32];
  char title[192];          /* up to two lines, split at "\\\\" (a three-line UL title is 135 bytes) */
  char turned[128];         /* a line printed upside down along the bottom edge ("turned:"): a two-way card's other legend */
  char label[2][5][96];   /* [0] the f row, [1] the key row; markup _{} ^{} \bar{} \vec{} */
  int inserted_scale;  /* faceplate artwork percentage, or 0 for the default */
  int code65;              /* HP-65 printed code ("code:"); 0 for uncoded cards */
  int pac, card;            /* the code squares' pac and card ("pac:", "card:"); card 0: none */
  int graphic_count;
  np_card_vector_graphic graphic[NP_CARD_VECTOR_GRAPHICS];
  int legend_count;
  np_card_vector_legend legend[NP_CARD_VECTOR_LEGENDS];
} np_card_vector;

/* The left edges (card units) of the squares the card's code prints, in order; their count
 * (0 for a card without a code). */
int np_card_vector_code_squares(const np_card_vector *card, double left[NP_CARD_CODE_PLACES]);
/* Read side `side` of a .cards file (NULL: its first side). False when absent
 * or malformed. Free with np_card_vector_free. */
bool np_card_vector_load(const char *cards_path, const char *side, np_card_vector *out);
/* The side staged beside a card's data, <card_path>.vector (one block): a prerecorded card, drawn
 * with its tabs cut (it is always write-protected). */
bool np_card_vector_load_sidecar(const char *card_path, np_card_vector *out);
struct np_app;
/* Populate writable stock with the slot's lettering and tabs (original false), or keep the original
 * printed art as loaded, with its tabs cut (original true); either way, set its inserted scale. */
void np_card_vector_slot(const struct np_app *app, np_card_vector *art, bool original);
void np_card_vector_free(np_card_vector *card);

/* Paint the card filling a width x height rectangle of ARGB pixels (width /
 * height should be NP_CARD_VECTOR_ASPECT). Pixels outside the card (the cut
 * corners) are set to `background`. */
bool np_card_vector_paint(const np_card_vector *card, uint32_t *pixels, int width, int height,
                          uint32_t background);
/* Key A and E centers are in band-local pixels. The handheld window clips
 * the edges; the desktop tray shows the complete card. */
bool np_card_vector_inserted(const np_card_vector *card, uint32_t *pixels,
                             int width, int height, bool handheld, double key_a, double key_e);
/* A holder contour in band-local device pixels. With stock set, the contour
 * masks the full card; otherwise it constrains print placement. A NULL clip
 * uses the legacy raster. */
bool np_card_vector_inserted_in_holder(const np_card_vector *card, uint32_t *pixels,
                                      int width, int height, bool handheld,
                                      double key_a, double key_e, const np_card_clip *clip);
/* Same paint, reporting any non-side print groups that could not be placed. */
typedef struct { unsigned placed, omitted; } np_card_ink_report;
bool np_card_vector_audit_holder(const np_card_vector *card, uint32_t *pixels,
                                 int width, int height, bool handheld,
                                 double key_a, double key_e, const np_card_clip *clip,
                                 np_card_ink_report *report);
/* Key k's (0-4: A-E) column of the card, both label rows, fitted into a
 * width x height cell of ARGB pixels on the card's black: what a card band
 * draws over that key when it shows the drawn card. */
bool np_card_vector_paint_key(const np_card_vector *card, int k, uint32_t *pixels, int width, int height);
/* The card's ground color (ARGB): what a card band paints under the drawn card,
 * behind its key columns and its title strip, so the band has no seams. */
uint32_t np_card_vector_ground(const np_card_vector *card);
/* The title strip of a card band (the card's title and printed ID, from the card's
 * picture), width x height ARGB pixels. key0 is key A's center in those pixels and
 * pitch the key pitch in pixels, so the strip lines up with the band's key columns. */
bool np_card_vector_paint_strip(const np_card_vector *card, int width, int height, int key0, int pitch,
                                uint32_t *pixels);
#endif
