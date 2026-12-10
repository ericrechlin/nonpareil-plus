/* SPDX-License-Identifier: GPL-2.0-or-later
 * The HP-75C LCD character set (hp75_lcd_font.c). */
#ifndef HP75_LCD_FONT_H
#define HP75_LCD_FONT_H
#include <stdint.h>

/* An apparent 5 x 9 matrix: rows 0-6 are the character, row 7 the
   descenders, row 8 the underline row (codes 128-255); bit 4 is the left dot. */
#define HP75_LCD_ROWS 9
#define HP75_LCD_UNDERLINE_ROW 8
extern const uint8_t hp75_lcd_font[128][HP75_LCD_ROWS];

#endif
