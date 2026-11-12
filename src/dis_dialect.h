/*
dis_dialect.h - selectable historical mnemonic standards for Nonpareil
disassemblers

Copyright 2026 Nonpareil native port contributors
SPDX-License-Identifier: GPL-2.0-or-later

Nonpareil is free software; you can redistribute it and/or modify it
under the terms of the GNU General Public License version 2 as
published by the Free Software Foundation.

Nonpareil is distributed in the hope that it will be useful, but
WITHOUT ANY WARRANTY; without even the implied warranty of
MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE.  See the GNU
General Public License for more details.

You should have received a copy of the GNU General Public License
along with this program (in the file "COPYING"); if not, write to the
Free Software Foundation, Inc., 59 Temple Place - Suite 330, Boston,
MA 02111, USA.
*/

#ifndef DIS_DIALECT_H
#define DIS_DIALECT_H

#include <stdbool.h>

#include "arch.h"

/*
 * Selectable microcode mnemonic standards.
 *
 *   NP_DIALECT_NONPAREIL - Eric Smith's Nonpareil/udis style.  Default.
 *                          Byte-identical to the historical disassembler
 *                          output for every family.
 *   NP_DIALECT_HP        - the mnemonics HP used in its own annotated ROM
 *                          listings (Classic and Woodstock ROM listings;
 *                          the Nut-era factory VASM listings, e.g. the
 *                          HP-41C mainframe microcode listing).
 *   NP_DIALECT_JACOBS    - the "Jacobs/De Arras" HP-41 MCODE mnemonics
 *                          developed by the early user community and used
 *                          throughout "MCODE for Beginners" and HEPAX
 *                          documentation (Nut only).
 *   NP_DIALECT_ZENCODE   - the "Zencode" mnemonics of the ZENROM
 *                          disassembler by Zengrange Ltd (Nut only).
 *
 * The Nut tables follow the V41 emulator's three instruction sets
 * (HP41Trace.cpp, Copyright (c) 2001 Zharkoi Oleg, GPL-2.0-or-later),
 * cross-checked against HP's VASM ROM listings, the MCODE Quick
 * Reference and "MCODE for Beginners" appendix F.
 */

typedef enum
{
  NP_DIALECT_NONPAREIL = 0,
  NP_DIALECT_HP,
  NP_DIALECT_JACOBS,
  NP_DIALECT_ZENCODE,
  NP_DIALECT_MAX,  // not a dialect - must be last
} np_dialect_t;

// Number of dialects (NP_DIALECT_MAX).
int np_dialect_count (void);
// Stable short identifier suitable for config/UI state: "nonpareil",
// "hp", "jacobs", "zencode".  Valid for every dialect index.

const char *np_dialect_name (np_dialect_t dialect);

// Human-readable label for menus, e.g. "Nonpareil (default)".
const char *np_dialect_description (np_dialect_t dialect);

// Parse a np_dialect_name() string (case-insensitive).  Returns false
// for NULL, an empty string, or an unknown name.
bool np_dialect_parse (const char *name, np_dialect_t *dialect);

// Whether the dialect has authentic mnemonic tables for the
// architecture.  Unsupported combinations fall back to Nonpareil
// rendering; callers should disable such entries in the UI.
bool np_dialect_supported (arch_t arch, np_dialect_t dialect);

// Select the dialect used by all subsequent sim_disassemble() and
// sim_disassemble_runtime() output (process-global; the emulator core
// is owned by a single thread).  Invalid values are ignored.
void np_dialect_set (np_dialect_t dialect);

np_dialect_t np_dialect_get (void);

#endif // DIS_DIALECT_H
