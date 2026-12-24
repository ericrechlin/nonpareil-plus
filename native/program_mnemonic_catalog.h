/* SPDX-License-Identifier: GPL-2.0-or-later */
#ifndef NP_PROGRAM_MNEMONIC_CATALOG_H
#define NP_PROGRAM_MNEMONIC_CATALOG_H

#include "program_memory.h"

/* Number of ROM-verified picker choices, or zero when no catalog is
   available. Accepts face model names and supported Voyager firmware IDs. */
size_t np_progmem_mnemonic_catalog_count(const char *model);

/* Read a zero-based picker choice. The step has the ROM's displayed codes,
   a separate USER flag and a UTF-8 mnemonic. The caller sets its number
   when inserting it into a program. An invalid index leaves step intact. */
bool np_progmem_mnemonic_catalog_step(const char *model, size_t index,
                                      np_progmem_step *step);

/* Find a displayed instruction by key codes and USER flag. The index
   is left intact when the instruction is absent from this model's catalog. */
bool np_progmem_mnemonic_catalog_find(const char *model, const np_progmem_step *step,
                                      size_t *index);

/* Format the mnemonic column for a step already in Program Memory. Uses
   the same labels as the picker when available and the existing mnemonic
   decoder elsewhere. Returns false and an empty out on failure. */
bool np_progmem_mnemonic_label(const char *model, const np_progmem_step *step,
                               char *out, size_t size);

/* HP-55 shift keys occupy their own stored step. Format a branch or a
   label modified by the immediately preceding step's displayed codes.
   Return false when the caller should retain the ordinary key label. */
bool np_progmem_hp55_shift_label(const char *code, const char *previous,
                                 char *out, size_t size);

#endif
