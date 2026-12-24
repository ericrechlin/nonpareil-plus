/* SPDX-License-Identifier: GPL-2.0-or-later */
#ifndef NP_STACK_Y_H
#define NP_STACK_Y_H
/* The Y register of the open Voyager as its own display would show it: the upper line
 * of the "DM Style" dot matrix (doc/native/dm-style.md).
 * Everything here only reads the calculator: RAM, the CPU's registers and its status
 * bits, through the simulator's own read functions.  The Y register is read and
 * formatted exactly as each model's ROM formats X for its LCD (the rules were found
 * by running the ROMs; tests/stack_y.c checks the formatter against what each one
 * really displays). */
#include "app.h"
#include "dm_display.h"

typedef struct np_stack_y np_stack_y;

typedef enum { NP_Y_MODEL_UNKNOWN = -1, NP_Y_10C, NP_Y_11C, NP_Y_12C, NP_Y_15C, NP_Y_16C,
               NP_Y_MODELS } np_y_model;

typedef enum { NP_Y_FIX, NP_Y_SCI, NP_Y_ENG } np_y_notation;
enum { NP_Y_HEX, NP_Y_DEC, NP_Y_OCT, NP_Y_BIN };
enum { NP_Y_UNSIGNED, NP_Y_ONES, NP_Y_TWOS };

/* What a Voyager is set to, as far as its display shows a number. */
typedef struct {
  np_y_model model;
  np_y_notation notation;
  int places;                   /* FIX, SCI, ENG: the digits after the point (SCI, ENG: after the first digits) */
  bool comma;                   /* the radix mark is a comma, the separator a point */
  unsigned matrix_rows, matrix_cols; /* dimensions of a 15C matrix in Y */
  bool program;                 /* PRGM mode */
  bool integer;                 /* the 16C in an integer mode */
  bool leading_zeros;           /* 16C user flag 3, nondecimal integer displays */
  int base, complement, word_size;   /* then: NP_Y_HEX..NP_Y_BIN, NP_Y_UNSIGNED..NP_Y_TWOS, 1..64 (more: 16C+ ) */
} np_y_state;

/* A real as the Voyagers keep it: -x.d[1..9] * 10^exponent, ten digits. */
typedef struct {
  bool negative;
  unsigned char digit[10];      /* digit[0] is the one before the point */
  int exponent;                 /* -99..99 */
} np_y_real;

/* A register as the simulator returns it (sim_read_ram): 14 digits, the last in the low nibble. */
typedef struct { uint64_t low, high; } np_y_register;

/* Read the display state and Y on a sleeping Voyager. address returns the
 * primary RAM register. The upper word is zero on stock Voyagers. */
bool np_stack_y_read(sim_t *sim, np_y_state *state, np_y_register *y, int *address);

/* The cells of the LCD for a Y register under a state: nothing in them when the
 * calculator would not show a number (PRGM mode; a base or word size not decoded). */
void np_y_line(const np_y_state *state, np_y_register y, np_dm_line *line);

/* The real a register holds in an integer mode of the 16C, and false in a floating one. */
bool np_y_integer(const np_y_state *state, np_y_register y, np_y_register *value, bool *negative);
void np_y_integer_text(const np_y_state *state, np_y_register word, int window, char out[160]);
/* Round a ten-digit mantissa to 1..10 significant digits. */
bool np_y_round(np_y_real *x, int significant_digits);
void np_y_real_from_register(np_y_register y, np_y_real *x);
void np_y_format_real(const np_y_state *state, const np_y_real *x, np_dm_line *line);

/* The hook.  A calculator runs its ROM on its stack registers as it works, so Y is
 * read when the calculator is asleep (idle) and kept until it sleeps again; while it
 * runs, the line shows the Y of the last idle moment. */
np_stack_y *np_stack_y_new(void);
void np_stack_y_free(np_stack_y *y);
void np_stack_y_reset(np_stack_y *y);
/* The Voyager publishes an LCD update when the ROM sleeps, even if X
 * is unchanged. At that point a repaint may be needed for the Y row. */
bool np_stack_y_needs_refresh(np_app *a);
/* False for a calculator other than a Voyager.  `line` is the upper line, `mode` what
 * the dot matrix must know about the calculator. */
bool np_stack_y_line(np_app *a, np_stack_y *y, np_dm_line *line, np_dm_mode *mode);
/* True when the calculator is asleep. */
bool np_stack_y_idle(np_app *a);
#endif
