/* SPDX-License-Identifier: GPL-2.0-or-later */
/* The Internal Debugger's views of the HP-75C's Capricorn CPU
   (native/debug_capricorn.c), for native/debug_view.c and the frontends. */
#ifndef NP_DEBUG_CAPRICORN_H
#define NP_DEBUG_CAPRICORN_H

#include "debug_view.h"

bool np_capricorn(np_app *app);
/* "E38A", or "46:6123" in the ROM window (its slot) */
void np_capricorn_location(np_app *app, unsigned addr, char *out, size_t size);
const char *np_capricorn_symbol(np_app *app, unsigned addr);
unsigned np_capricorn_code(np_app *app, unsigned at, np_instruction *rows, unsigned capacity);
void np_capricorn_registers(np_app *app, np_debug_register_fn visit, void *context);
/* the R6 stack's top words, as visit(index, its address, the word) */
void np_capricorn_returns(np_app *app, np_debug_register_fn visit, void *context);
/* 16 bytes from at (rounded down to 16), with their ASCII and names */
void np_capricorn_memory_row(np_app *app, unsigned at, char *out, size_t size);
/* installed RAM, which the debugger may change */
bool np_capricorn_writable(np_app *app, unsigned address);
/* hex bytes ("3D 00 12") into installed RAM while stopped */
bool np_capricorn_write(np_app *app, unsigned address, const char *text);
/* a hex address (8257, 8257H) or a name (TOS, DISP, DISP.) */
bool np_capricorn_resolve(np_app *app, const char *text, unsigned *address);

/* Write watches: "82CE", "EDFILE+2", "8245-8246", "R52" (its section) or
   "R40-R47". A watched write stops a run after the instruction that made
   it, with the address, the value and the instruction in the reason. */
bool np_capricorn_watch(np_app *app, const char *text, char *msg, size_t size);
void np_capricorn_watch_clear(np_app *app);
void np_capricorn_watches(np_app *app, char *out, size_t size);

#endif
