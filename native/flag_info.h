/* SPDX-License-Identifier: GPL-2.0-or-later */
/* What each flag on the Stack and Registers screen is for:
   the tooltip text, whether changing it needs a Yes/No confirmation first,
   and how it is changed. Tables per model follow the owner's handbooks; each
   entry names its pages. */
#ifndef NP_FLAG_INFO_H
#define NP_FLAG_INFO_H
#include "app.h"
#include <stdbool.h>
#include <stddef.h>

typedef enum {
  NP_FLAG_USER = 'U',     /* no predefined use, or none beyond the bit: no confirmation */
  NP_FLAG_EFFECT = 'E',   /* changes a mode, the display or what programs do */
  NP_FLAG_INTERNAL = 'I'  /* the calculator's own; SF/CF cannot change it */
} np_flag_kind;

typedef struct {
  np_flag_kind kind;
  /* Set and clear with the calculator's own g SF n / g CF n keys, because
     the ROM does more than change the bit (the 15C's imaginary stack, a
     blinking display, the 16C's annunciators). */
  bool keys;
  const char *purpose;      /* the tooltip: "User Flag" when the calculator defines no use */
  const char *when_set;     /* what setting it does, for the confirmation; NULL = no question */
  const char *when_cleared; /* likewise for clearing */
  const char *source;       /* handbook and pages */
} np_flag_info;

/* The flag's description on the open calculator, or false when it shows no
   such flag. */
bool np_flag_describe(np_app *app, int flag, np_flag_info *out);
/* The Yes/No question to ask before setting (set) or clearing a flag, or
   false when none is needed. */
bool np_flag_question(np_app *app, int flag, bool set, char *out, size_t size);
/* One line per flag the calculator shows:
   "number\tkind\ttooltip\tquestion if set\tquestion if cleared\n". */
char *np_flag_table(np_app *app);
/* The flag number in a Stack and Registers label ("08", "8", "Flag 08"), or -1. */
int np_flag_number(const char *label);

#endif
