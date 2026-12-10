/* SPDX-License-Identifier: GPL-2.0-or-later */
/* The HP-75C Large Screen's fonts (doc/native/hp75.md): the bitmap ones
 * Emu71+ offers, its three scalable ones (subsets compiled in:
 * hp75_screen_font_data.c, third_party/hp75-screen-fonts), and the HP-75's
 * own LCD dots, scaled up. */
#ifndef NP_HP75_SCREEN_FONTS_H
#define NP_HP75_SCREEN_FONTS_H
#include <stdbool.h>
#include <stdint.h>

enum {
  NP_HP75_FONT_SPLEEN,      /* Spleen 8x16, bitmap */
  NP_HP75_FONT_TERMINAL,    /* Terminal 8x16 (from Terminus Font), bitmap */
  NP_HP75_FONT_INCONSOLATA, /* scalable */
  NP_HP75_FONT_JETBRAINS,   /* JetBrains Mono, scalable */
  NP_HP75_FONT_CODE,        /* Nonpareil Terminal Code (from Cascadia Code), scalable */
  NP_HP75_FONT_LCD,         /* the HP-75's LCD dots */
  NP_HP75_FONT_COUNT,
  NP_HP75_FONT_DEFAULT = NP_HP75_FONT_JETBRAINS
};

/* the name a menu shows and a setting stores; NULL past the last */
const char *np_hp75_screen_font_name(int font);
/* the font with that name, or -1 */
int np_hp75_screen_font_find(const char *name);
bool np_hp75_screen_font_scalable(int font);

/* The coverage (0 to 255) of a w x h cell drawn with the character cp in
   the scalable font (intptr_t)ctx, or, when that font lacks cp, in the next
   scalable font that has it. False when none has it: the caller draws its
   bitmap. Thread-safe; the cells are cached. */
bool np_hp75_screen_outline(void *ctx, uint32_t cp, int w, int h, uint8_t *cover);
#endif
