/* SPDX-License-Identifier: GPL-2.0-or-later */
#ifndef NP_DISPLAY_VALUE_H
#define NP_DISPLAY_VALUE_H
#include "app.h"
#define NP_VALUE_CAPACITY 128
#define NP_PASTE_MAX_KEYS 1024
#define NP_PASTE_MAX_TEXT 4096
/* No allocation or simulator mutation. Errors clear output; no partial values. */
typedef enum { NP_VALUE_ERROR=-1, NP_VALUE_EMPTY=0, NP_VALUE_NUMBER=1,
               NP_VALUE_TEXT=2 } np_value_kind;
/* Strict decimal/grouped number, optional signed E exponent. Display mode also
   permits a final entry cursor and a space-separated exponent display field.
   Output uses '.' and E, independent of locale. Not a floating-point conversion. */
bool np_value_number(const char *text, char radix, bool display,
                     char *out, size_t size);
np_value_kind np_display_value(np_app *app, char *out, size_t size);
typedef struct {
  sim_t *sim; /* caller must cancel on any model/state/mode transition */
  size_t count, values;
  size_t lead; /* the first keys, which end a number still being keyed in */
  bool alpha, text;
  int keys[NP_PASTE_MAX_KEYS]; /* physical key taps, or HP-75C text characters */
  bool ends[NP_PASTE_MAX_KEYS]; /* this key is the last one of a number, which the display then shows */
  char typed[NP_PASTE_MAX_KEYS + 1]; /* these numbers, each with its 0 */
} np_paste_keys;
/* Numeric stack entries use ENTER only between values. A number still being
   keyed in is ended first and stays in Y. HP-75C text is one
   editable line without RETURN. Alpha mode does not toggle ALPHA. The entire
   input is validated before returning any keys.
   Caller owns paced ordinary key down/up replay, releases, generation/lifecycle
   cancellation, and stops immediately on pause/breakpoint. Never execute a
   whole plan synchronously or call sim_start to defeat a debugger pause. */
bool np_paste_plan(np_app *app, const char *text, np_paste_keys *out,
                   char *error, size_t error_size);
/* Whether the display shows the number just keyed in; true too when it shows no number at all. */
bool np_paste_shown(np_app *app, const char *typed);
/* The HP-75C ROM has finished the previous key and is ready to edit its line. */
bool np_paste_text_ready(np_app *app);
#endif
