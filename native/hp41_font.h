/* SPDX-License-Identifier: GPL-2.0-or-later */
/* The HP-41's display in conventional lettering: a choice for every HP-41 face.
 * The display's own segments are the default.  Characters that are the HP-41's
 * own, such as the geese and the hangman figures, keep their segments too.  The other fonts are the HP-75C
 * Large Screen's scalable ones; a character they lack keeps its segments, and
 * the annunciators are the face's in every case. */
#ifndef NP_HP41_FONT_H
#define NP_HP41_FONT_H

#include <stdbool.h>
#include <stdint.h>

struct np_app;
struct np_segment_coverage;

/* the name a menu shows and a setting stores; NULL past the last.  0 is HP-41. */
const char *np_hp41_font_name(int font);
/* the font with that name, or -1 */
int np_hp41_font_find(const char *name);
/* The font, the same for every window; a, if not NULL, is painted again. */
int np_hp41_font(void);
void np_hp41_set_font(struct np_app *a, int font);
/* True for an open HP-41: a menu offers the choice. */
bool np_hp41_font_applies(const struct np_app *a);
/* Draw one display cell of an HP-41 from (x, y), in the chosen lettering: its
 * capitals stand as tall as the digits `ink` draws there, and its punctuation
 * follows the character.  `code` is the display's character code, or -1 if it is
 * not known: some characters have the same segments as others, and only the code
 * tells them apart.  `pitch` is the distance to the next cell.  False when
 * the caller draws the segments: another calculator, the HP-41 font, or a
 * character there is no lettering for. */
bool np_hp41_font_cell(struct np_app *a, const struct np_segment_coverage *ink, uint32_t segments,
                       int code, int x, int y, int pitch, uint32_t fg);
/* The character code the calculator's display holds in cell d, or -1. */
int np_hp41_live_code(const struct np_app *a, int d);

#endif
