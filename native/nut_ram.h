/* SPDX-License-Identifier: GPL-2.0-or-later */
#ifndef NP_NUT_RAM_H
#define NP_NUT_RAM_H

/*
 * Nut RAM Editor, after NutEmPC's RAM View ("RAM-tv"):
 * the RAM of an HP-41 or a Voyager as a tree of groups by use, highest
 * address first, each register shown as seven bytes (byte 6 first) with a
 * tag. Runs of empty registers are listed but collapsed.
 *
 * The node list is flat. Depth 0 is a group, depth 1 a register or a run of
 * empty registers, depth 2 a register inside such a run.
 *
 * Below the Nut RAM, each RAM page of a plugged-in module
 * (HEPAX RAM, HEPAX memory modules, a W&W RAMBOX: 10-bit words in the ROM
 * address space) is a group of its own that starts collapsed, in rows of
 * eight words, highest address first. Runs of zero rows fold as empty
 * registers do.
 */
#include "app.h"
#include <stddef.h>
#include <stdint.h>

typedef enum {
  NP_NUT_RAM_GROUP = 'G', NP_NUT_RAM_EMPTY = 'E', NP_NUT_RAM_REGISTER = 'R',
  NP_NUT_RAM_MODULE = 'M', /* a module RAM page: a group that starts collapsed */
  NP_NUT_RAM_WORDS = 'W'   /* eight words of a module RAM page */
} np_nut_ram_kind;
enum { NP_NUT_RAM_ROW_WORDS = 8 };
typedef struct {
  int depth;
  char kind;          /* np_nut_ram_kind */
  unsigned address;   /* registers; word rows: the CPU address of the first word */
  uint64_t value;     /* registers: 56 bits */
  int block;          /* word rows: which module RAM page */
  uint16_t words[NP_NUT_RAM_ROW_WORDS]; /* word rows: 10 bits each */
  char label[192];    /* group or run title, or the register's tag */
} np_nut_ram_node;

/* The HP-41 series and the Voyagers. */
bool np_nut_ram_supported(np_app *app);
/* Address digits in the listing: 3 on the HP-41, 2 on a Voyager. */
int np_nut_ram_digits(np_app *app);
/* The tree; *count nodes, free() the result. NULL when unsupported. */
np_nut_ram_node *np_nut_ram_read(np_app *app, size_t *count);
/* "b6 b5 b4 b3 b2 b1 b0" in upper-case hex: at least 21 bytes. */
void np_nut_ram_bytes(uint64_t value, char *out);
/* 14 hexadecimal digits; spaces anywhere are ignored. */
bool np_nut_ram_parse(const char *text, uint64_t *value, char *message, size_t size);
/* Parse and write one register. On an idle HP-41 an edit of X, ALPHA or the
   flags redraws the display. Nothing is written when it returns false. */
bool np_nut_ram_set(np_app *app, unsigned address, const char *text, char *message, size_t size);
/* The tree as text for the Web and Android: one node per line,
   "depth<TAB>kind<TAB>address<TAB>bytes<TAB>label" (address and bytes are
   "-" on group and run lines). On a word row the address is
   "block:address" ("0:E0F8") and the bytes are the eight words.
   free() the result. */
char *np_nut_ram_text(np_app *app);

/* Module RAM. Eight words as "000 3FF ...": at least 32
   bytes. */
void np_nut_ram_words_text(const uint16_t *words, char *out);
/* Eight words of three hexadecimal digits, 000 to 3FF: spaced, or 24 digits
   run together. */
bool np_nut_ram_parse_words(const char *text, uint16_t *words, char *message, size_t size);
/* The eight words of a row as they are now. */
bool np_nut_ram_row(np_app *app, int block, unsigned address, uint16_t *words);
/* Parse and write a row. A write-protected page is written all the same: the
   protection is the calculator's own. Nothing is written when it returns
   false. */
bool np_nut_ram_set_words(np_app *app, int block, unsigned address, const char *text, char *message,
                          size_t size);

#endif
