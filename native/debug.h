/* SPDX-License-Identifier: GPL-2.0-or-later */
#ifndef NP_DEBUG_H
#define NP_DEBUG_H
#include "app.h"

/*
 * Architecture-aware debugger reports for the native frontends,
 * complementing np_debug() and np_memory_debug() from native/app.h
 * (whose signatures are unchanged; both are implemented here).
 *
 * Every function writes a NUL-terminated report into out/size. Values are
 * read through the public simulator register/RAM APIs on the caller
 * (owning UI) thread; reports are meaningful while the simulator is
 * stopped and are refreshed by the frontend after stepping.
 *
 * Registers are named and indexed exactly as the per-architecture chip
 * metadata addresses them ("name[index]", src/proc_classic.c,
 * src/proc_woodstock.c, src/proc_nut.c reg_detail tables), so text views
 * and register editors share one addressing scheme:
 *  - Classic CTC/ARC: op_c_to_stack/op_stack_to_a/op_down_rotate keep the
 *    RPN stack as Y=D, Z=E, T=F; C may hold X or scratch data. X is
 *    reported from the display and labeled rounded. A is formatted
 *    display/working data; ret_pc is the single hardware return address.
 *  - Woodstock ACT: Y=y, Z=z, T=t; C may hold X or scratch data, so X
 *    is likewise reported from the display. Hardware returns use a
 *    two-level stack. LAST X locations are model-specific and only
 *    labeled for models whose mappings have been verified.
 *  - Nut: four-level hardware return stack (most recent at stack[0]).
 *    HP-41 stores T,Z,Y,X,Last X in RAM 0..4. Voyager layouts differ,
 *    with a separate HP-10C mapping; the HP-16C integer stack is raw.
 * Values that are not decodable are shown raw and labeled, never guessed.
 */

/* Disassembly listing around the current PC, honoring active ROM banks:
   Nut active_bank per page, the Woodstock page/bank rule, and the Classic
   group/rom/pc composition. The PC line is prefixed with "=>". */
void np_debug_disassembly(np_app *a, char *out, size_t size);

/* Number of listing lines np_debug_disassembly produces. */
#define NP_DEBUG_DIS_LINES 16

/* Firmware role of a RAM word on this model; NULL when unknown. */
const char *np_debug_ram_label(np_app *a, addr_t address);

/* Shared 56-bit register value decode for stack displays: numeric BCD
   rendering, or an HP-41 alpha rendering when allow_alpha and the sign
   digit pair marks alpha data; otherwise "raw 0x...". */
void np_debug_value(uint64_t value, bool allow_alpha, char out[64]);

#endif
