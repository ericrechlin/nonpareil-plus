/* SPDX-License-Identifier: GPL-2.0-or-later */
#ifndef NP_CARD_PRESENTATION_H
#define NP_CARD_PRESENTATION_H
#include <stdbool.h>
#include <stdint.h>
typedef struct { int x,y,w,h; } np_card_rect;
#define NP_CARD_CLIP_MAX_POINTS 32
typedef struct {
  int count;
  bool stock; /* the band is the full stock, including areas behind the bezel */
  struct { double x, y; } point[NP_CARD_CLIP_MAX_POINTS];
} np_card_clip;
typedef struct {
  np_card_rect band,title,label[5];
  int insets[4]; /* clockwise from top left, in skin pixels */
  np_card_clip clip; /* optional holder contour in resolved skin pixels */
} np_card_geometry;
/* Coordinates belong to the loaded skin, not the window or stock model.
 * Requires one ordered, equally spaced A-E bank and enough empty space above.
 * Unknown/incompatible geometry returns false; never invent a top strip. */
bool np_card_geometry_make(const char *model,int width,int height,
                          const np_card_rect keys[5],np_card_geometry *out);
struct np_face;
struct np_app;
/* Use the photographed holder when the bitmap KML declares one. */
bool np_card_geometry_make_skin(const struct np_app *app,
                                const np_card_rect keys[5],np_card_geometry *out);
/* The same, for a caller that asks every frame. Resolving the face takes hundreds of milliseconds, so
 * the last answer is kept until the layout changes (np_app.layout_serial), the face, the KML or the
 * size does. np_card_geometry_computes counts the resolutions, for tests. */
bool np_card_geometry_make_skin_cached(struct np_app *app,
                                       const np_card_rect keys[5],np_card_geometry *out);
unsigned np_card_geometry_computes(const struct np_app *app);
void np_card_band_cache_free(struct np_app *app);
bool np_card_rect_overlap(np_card_rect a,np_card_rect b);
/* 8-bit coverage of a band-local polygon, using the nonzero winding rule. */
bool np_card_clip_mask(const np_card_clip *clip, int width, int height, uint8_t *mask);
/* The band from the stretched face: as np_card_geometry_make,
 * but the band's top is pushed below any display or switch of the face that
 * lies above the A-E keys and overlaps the band, shrinking its height only.
 * face may be NULL (then the key-only band). False if no band fits. */
bool np_card_geometry_make_face(const char *model,int width,int height,const struct np_face *face,
                                const np_card_rect keys[5],np_card_geometry *out);
#endif
