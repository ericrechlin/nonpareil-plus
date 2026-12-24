/* SPDX-License-Identifier: GPL-2.0-or-later */
#ifndef NP_CARD_TEXT_H
#define NP_CARD_TEXT_H
#include <stdbool.h>
#define NP_CARD_TEXT_BYTES 256
#define NP_CARD_TEXT_LINES 8
typedef struct { double x,y,w,h; } np_card_text_box;
/* Baseline-relative ink: [ink_left,ink_right] x [-ascent,descent].
 * Conservative font/glyph bounds are allowed. line_height is baseline spacing.
 * All values finite; advance/ascent/descent nonnegative, line_height positive.
 * Callback must measure the requested UTF-8 string at the exact integer font_px. */
typedef struct { double advance,ink_left,ink_right,ascent,descent,line_height; } np_card_text_metrics;
typedef bool (*np_card_text_measure)(void *context,const char *text,int font_px,np_card_text_metrics *out);
typedef enum { NP_CARD_TEXT_LEFT,NP_CARD_TEXT_CENTER,NP_CARD_TEXT_RIGHT } np_card_text_align;
typedef struct {
  char text[NP_CARD_TEXT_BYTES];
  double x,baseline;
  np_card_text_box ink,box; /* actual/conservative ink and allocated line box */
  bool gold;                /* a shifted function (np_card_text_fit_shifted): printed in gold */
} np_card_text_run;
typedef struct {
  int font_px; unsigned count; bool ellipsized;
  np_card_text_run runs[NP_CARD_TEXT_LINES];
} np_card_text_layout;
typedef struct { int font_px; np_card_text_layout name,id; } np_card_text_heading_layout;
/* UTF-8 <=255 bytes; LF/CRLF preserved, TAB normalized to space. No spans.
 * Lines break only between words: at whitespace (not after a word ending in
 * ':', so "f: clear" stays together), after ;,/- inside a word, or at LF.
 * Never inside a word. Shrinks desired..minimum (1..128px) until every word
 * fits whole; only at minimum may a too-wide word end in an ellipsis
 * ("Concentrat…", layout continues) and overflowing text ellipsize the last
 * line at a word end.
 * Every returned advance/ink box is contained. False leaves output unchanged.
 * Empty/whitespace text succeeds with zero runs. No allocation or rendering. */
bool np_card_text_fit(const char *text,np_card_text_box box,int desired_px,int minimum_px,
                     unsigned max_lines,np_card_text_align align,np_card_text_measure measure,
                     void *context,np_card_text_layout *out);
/* Full ID is mandatory and never ellipsized. Only name may ellipsize.
 * Reserve ID on right, then fit name at the same font on remaining left. */
/* A 67/97 label, "UPPER; f: LOWER": LOWER (the shifted function) first, in gold, then
 * UPPER, with no "f:". Other labels fit as np_card_text_fit. */
bool np_card_text_fit_shifted(const char *label,np_card_text_box box,int desired_px,int minimum_px,
                             unsigned max_lines,np_card_text_align align,np_card_text_measure measure,
                             void *context,np_card_text_layout *out);
bool np_card_text_heading(const char *name,const char *id,np_card_text_box box,
                         int desired_px,int minimum_px,np_card_text_measure measure,
                         void *context,np_card_text_heading_layout *out);
#endif
