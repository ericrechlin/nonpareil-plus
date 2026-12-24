/* SPDX-License-Identifier: GPL-3.0-only */
#ifndef NP_HP41_ROM_H
#define NP_HP41_ROM_H
/*
 * HP-41 ROM images (.ROM) loaded as modules: the HP-41 Modules
 * window's "From file..." takes a .ROM as the HP-41CL does. A .ROM is one or
 * more 4K pages, each 4096 ten-bit words stored as big-endian 16-bit numbers
 * (8192 bytes a page). It is turned into a MOD1 file (src/mod1_file.h) by the
 * rules of tools/hp41_rom2mod.py, the tool that converts the bundled modules:
 * every page ROM, not write-protected; FAT 1 when the page starts with an
 * XROM number (0-31) and a function count (1-64); the page ID is the four
 * LCD characters at 0xFFE..0xFFB; Original 1, category 5 (custom
 * peripheral); the words are copied unchanged. The header names no one: the
 * Title and each page's Name are the file's stem, the other text is empty.
 * The converted file is written into a folder the frontend keeps for them and
 * installed by its path like any MOD, so ports, restore, recents and labels
 * need nothing new (doc/native/hp41-third-party-modules.md).
 *
 * Layout (np_hp41_rom_plan):
 *  - one page: any port page (0x1F);
 *  - two pages: a lower and an upper page of one port (0x2F, 0x3F), unless
 *    they are evidently two banks of one page;
 *  - more: banks of one page (up to 4) or of a lower and an upper page (up
 *    to 4 each, lower banks first, as 41Z_BS_2X2.MOD and SMATH44_4x4.MOD
 *    order them) when that is evident, else pages in file order (0x6F).
 * Evident banks: two pages with function tables of the same XROM number,
 * which cannot both be visible at once. The pages are banks of one page when
 * every function table has the one XROM number, of a lower and an upper
 * page when each half of the file has its own. Ambiguous: no such pair, a
 * bank layout fits, the first page has a function table and a later page
 * starts with two zero words (no XROM, no table), as the second bank of
 * IR-PRINT.MOD does; the frontend then asks "separate pages" or "banks" and
 * converts again with that answer as the hint.
 */
#include <stdbool.h>
#include <stddef.h>

#define NP_HP41_ROM_PAGE_BYTES 8192u
#define NP_HP41_ROM_MAX_PAGES 8u   /* the four ports' pages 8 to F, or 4 banks of a lower and an upper page */

typedef enum {
  NP_ROM_HINT_AUTO = 0,   /* infer; ask when ambiguous */
  NP_ROM_HINT_PAGES = 1,  /* separate pages */
  NP_ROM_HINT_BANKS = 2,  /* banks */
} np_rom_hint;
typedef enum {
  NP_ROM_ONE_PAGE,     /* 0x1F */
  NP_ROM_PAGE_PAIR,    /* 0x2F, 0x3F, PageGroup 1 */
  NP_ROM_ORDERED,      /* 0x6F each, PageGroup 1 */
  NP_ROM_BANKED_PAGE,  /* 0x1F, banks 1.. of BankGroup 1 */
  NP_ROM_BANKED_PAIR,  /* 0x2F banks 1..n then 0x3F banks 1..n, PageGroup 1, BankGroup 1 */
} np_rom_layout;

typedef struct {
  unsigned pages;
  np_rom_layout layout;   /* the layout used (inferred, or the hint's) */
  bool ask;               /* ambiguous and no hint given: layout is the separate pages */
  np_rom_layout banks;    /* with ask: the banks the other answer means */
  char question[400];     /* with ask: the question, and the two answers */
  char pages_answer[48], banks_answer[48];
} np_rom_plan;

/* Whether name ends in .rom (any case). */
bool np_hp41_rom_named(const char *name);
/* The layout of the .ROM image data. false, with why worded for the user,
   when it is not a whole number of 8192-byte pages, has more than
   NP_HP41_ROM_MAX_PAGES pages, holds a word above 0x3FF, or the hint asks
   for banks the pages cannot be. */
bool np_hp41_rom_plan(const unsigned char *data, size_t size, np_rom_hint hint, np_rom_plan *plan,
                      char *why, size_t why_size);
/* The MOD1 bytes of data laid out as layout (malloc'd, *out_size set), or
   NULL when data is not a valid .ROM image or the layout does not fit it.
   title is the header's Title and each page's Name (cut to fit). */
unsigned char *np_hp41_rom_to_mod(const unsigned char *data, size_t size, np_rom_layout layout,
                                  const char *title, size_t *out_size);

enum { NP_ROM_FAILED = 0, NP_ROM_CONVERTED = 1, NP_ROM_ASK = 2 };
/* Converts the .ROM file rom_path (name: the name the user picked, for the
   stem, or NULL for rom_path's own) into dir/<stem>.MOD, creating dir (one
   level) when it is missing, and leaves that path in out. The same image
   converted the same way gives the same file; a different file already
   there is never overwritten: the next free <stem>-2.MOD, <stem>-3.MOD, ...
   is used (one of them holding these bytes is reused). Returns
   NP_ROM_CONVERTED; NP_ROM_ASK with *plan's question when the layout is
   ambiguous (nothing written: call again with the answer's hint); or
   NP_ROM_FAILED with why, nothing written. plan may be NULL. */
int np_hp41_rom_convert_file(const char *rom_path, const char *name, const char *dir, np_rom_hint hint,
                             char *out, size_t out_size, np_rom_plan *plan, char *why, size_t why_size);
#endif
