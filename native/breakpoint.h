/* SPDX-License-Identifier: GPL-2.0-or-later */
#ifndef NP_BREAKPOINT_H
#define NP_BREAKPOINT_H

#include "app.h"

/*
 * Debugger breakpoint text handling on top of the simulator's
 * bank-aware breakpoint core (proc.h SIM_BP_*).  The simulator owns the
 * entries; this module only parses user text, formats entries and
 * converts V41 LOD ":BREAKPT" records.
 *
 * Address text grammar (V41-compatible, one deliberate difference):
 *   [bank#]address        bank 1..4 strictly; an out-of-range or
 *                         malformed bank is rejected outright instead
 *                         of V41's silent reparse-as-address retry
 *   address: 1..4 hex digits, or octal with a trailing 'o'
 *   name:    a mainframe global label (DATE, ASIN, ...); HP-41 (Nut)
 *            models only; resolves to a wildcard-bank breakpoint
 * A plain address becomes a wildcard (any bank) breakpoint; bank text
 * 1..4 maps to simulator banks 0..3.
 */
bool np_breakpoint_parse (np_app *a, const char *text, int *bank,
                          addr_t *address);
/* Full fetch address, including Classic group and ROM selectors. */
bool np_debug_pc (np_app *a, addr_t *address);
/* "" adds a breakpoint at the current PC in its effective bank. */
int np_breakpoint_cycle(np_app *a, bank_t bank, addr_t address);
bool np_breakpoint_set (np_app *a, const char *text);
/* Canonical text for an entry: "2#5100" (bank 2) or "5100" (wildcard),
 * with " [NAME]" appended when a global label matches (Nut only). */
bool np_breakpoint_format (np_app *a, int index, char *buf, size_t len);
/* Global label lookup (HP-41 mainframe table); false if unknown. */
bool np_breakpoint_lookup_name (const char *name, addr_t *address);
/* Mainframe global label at an address (V41 FindGlobalName table). */
bool np_breakpoint_label (addr_t address, const char **name);

/* V41 LOD record conversion: val is (bank << 16) | address.
 * Import maps LOD banks 0..3 to simulator banks 0..3. */
bool np_breakpoint_lod_import (np_app *a, unsigned enabled, unsigned val);
/* Appends ":BREAKPT <enabled> <val>" lines (V41 text format); returns
 * the used length, or SIZE_MAX if the result cannot fit the buffer or
 * V41's 100-entry limit. Wildcards expand to all four banks; overlapping
 * entries combine enabled state. A disabled master exports disabled rows. */
size_t np_breakpoint_lod_export (np_app *a, char *buf, size_t len);

#endif /* NP_BREAKPOINT_H */
