/* SPDX-License-Identifier: GPL-2.0-or-later */
#ifndef NP_HP41_WAND_H
#define NP_HP41_WAND_H
#include "app.h"

/* A scan, excluding the start and stop bars. A zero count means invalid input.
   The ROM accepts these through sim_wand_scan, including its own checksums. */
typedef struct {
  uint8_t bytes[SIM_WAND_MAX];
  unsigned count;
} np_wand_row;

enum { NP_WAND_FUNCTION = 0, NP_WAND_CHAR = 1, NP_WAND_IND = 2, NP_WAND_NONPROG = 4 };
np_wand_row np_wand_digit(unsigned value); /* 0..9, decimal, EEX, CHS, backspace */
np_wand_row np_wand_key(unsigned group, unsigned value);
np_wand_row np_wand_xrom(unsigned id, unsigned function);
np_wand_row np_wand_direct(unsigned opcode, const uint8_t *arguments, size_t length);
np_wand_row np_wand_number(const char *number);
np_wand_row np_wand_text(const uint8_t *text, size_t length, bool append);
np_wand_row np_wand_alpha(const char *utf8, bool append);

/* Caller frees the filtered tree: depth, name, detail and action separated
   by tabs, one line per node. "-" means a branch, "!" a disabled leaf.
   Other leaf actions are opaque and must be rechecked on activation. */
char *np_wand_tree(np_app *a, const char *search);
/* A font without superscript digits and minus can use the table's ASCII spelling. */
char *np_wand_tree_for_font(np_app *a, const char *search, bool superscripts);
/* A leaf action or "number", "text", "append" with the entry field as data.
   Success is an empty string. The ROM handles scan errors on the calculator. */
const char *np_wand_send(np_app *a, const char *action, const char *data);
#endif
