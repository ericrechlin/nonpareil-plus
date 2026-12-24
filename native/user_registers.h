/* SPDX-License-Identifier: GPL-2.0-or-later */
#ifndef NP_USER_REGISTERS_H
#define NP_USER_REGISTERS_H
#include "app.h"
#include "stack_y.h"
#include <stddef.h>

/* An owned, newline-separated listing. Only simulator reads are performed. */
char *np_user_registers(np_app *app);
/* UI transport: one UTF-8 kind<TAB>label<TAB>value record per line.
   S = stack/display, F = flag (0/1), R = storage, N = explanatory note.
   An HP-15C matrix is one M record, "M<TAB>columns<TAB>title", followed by
   an E record for each element, row by row, labeled "a1,1".
   Display strings and decoded HP-41 alpha values contain no tabs or newlines. */
char *np_register_fields(np_app *app);

/* Editing the Stack and Registers screen.
   Each record's value comes from up to four bit fields: value bits
   [value_bit, value_bit+bits) are bits [field_bit, ...) of a RAM register
   or a CPU register. */
enum { NP_REGISTER_SEGMENTS = 4 };
typedef struct {
  bool ram;
  unsigned address;
  const char *cpu;
  unsigned value_bit, field_bit, bits;
} np_register_segment;
typedef struct {
  char kind;
  char label[32];
  bool value;   /* a number, in the calculator's current mode */
  bool integer; /* an HP-16C integer mode (display.base, complement, word_size) */
  bool flag;    /* one bit, written as "1" or "0" */
  int segments; /* 0: shown only, not changed here */
  np_register_segment segment[NP_REGISTER_SEGMENTS];
  np_y_state display;
} np_register_place;

/* One character per np_register_fields record, in its order: '1' when Set
   can change the record, '0' when it is only shown. Owned. */
char *np_register_writable(np_app *app);
/* Parse text for the record kind/label, as the calculator and its current
   mode allow, and write it to the calculator's memory. Flags take "1" or
   "0". On failure nothing is written and message says why. */
bool np_register_set(np_app *app, char kind, const char *label, const char *text,
                     char *message, size_t size);
/* The stack, flags and registers as labeled text for the clipboard. Owned. */
char *np_register_clipboard(np_app *app);
/* Every row of the report with the RAM or CPU fields behind it (free()). */
np_register_place *np_register_places(np_app *app, size_t *count);
/* Switch an idle HP-41 or Voyager off and on, so it shows X again. */
void np_register_redisplay(np_app *app);

/* The parsers np_register_set uses, for tests.
   A real: [-]digits[.digits][e[-]dd], or the display's form with the
   exponent after spaces. comma swaps the radix mark and the digit-group
   separator. More than ten significant digits round to ten. The result is
   the 14-digit register: sign, ten digits, the exponent's sign and two
   digits (a negative exponent as its complement, 1000-e). */
bool np_register_parse_real(const char *text, bool comma, uint64_t *word,
                            char *message, size_t size);
/* An HP-16C integer in state's base, complement and word size. A trailing
   base letter after a space (" h", " d", " o", " b") must name that base. */
bool np_register_parse_integer(const np_y_state *state, const char *text,
                               np_y_register *value, char *message, size_t size);
#endif
