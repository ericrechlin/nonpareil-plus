/* SPDX-License-Identifier: GPL-3.0-only */
#ifndef NP_HP65_CARD_H
#define NP_HP65_CARD_H
#include "program_loader.h"

/*
 * Virtual magnetic-card interchange for the HP-65.
 *
 * Cards use the documented PROG text format (Greg Sydney-Smith's HP-65
 * emulator "readable card" interchange; see also his program-code chart):
 * a "PROG <n>" header followed by n program steps in keycode form
 * (single keys like "61" for +, merged keys like "33 04" for STO 4,
 * digits as "00".."09"). Line-number prefixes ("12:") are accepted and
 * ignored, and trailing sections (DATA/CARD/HELP) are ignored, matching
 * the documented HP-65 behavior of loading only PROG sections.
 *
 * Internally the calculator holds 100 six-bit program words (600 card
 * bits); the mapping between keycodes and six-bit codes is the published
 * chart (originally Pierre Fleur's HP-Classic reverse engineering).
 *
 * Reading a card replaces program memory through the controller's public
 * register interface (hp65_program/hp65_length/hp65_flags), rebuilds the
 * controller markers, and raises the completion flag the firmware polls.
 * Writing serializes the current program steps. A functional model only:
 * motor timing and card-head waveform behavior are not emulated.
 */
bool np_hp65_card_lettering(const char *path, np_card_slot *slot);
bool np_hp65_blank_erases(np_app *a, const char *path);
bool np_hp65_snapshot_valid(const char *text);
bool np_hp65_card_read(np_app *a, const char *path);
bool np_hp65_card_write(np_app *a, const char *path);

bool np_hp65_card_text(np_app *a, char **text);
bool np_hp65_import_text(np_app *a,const char *text,char *error,size_t size);

#define NP_HP65_PROGRAM_STEPS 100
int np_hp65_listing_codes(const char *text, int codes[NP_HP65_PROGRAM_STEPS]);
int np_hp65_editor_codes(const char *text, int codes[NP_HP65_PROGRAM_STEPS]);
/* Decode a card into a program without opening or changing a calculator. */
bool np_hp65_card_program(const char *text, np_program *program);

typedef enum {
  NP_HP65_CARD_INCOMPATIBLE,
  NP_HP65_CARD_VERIFIED,
  NP_HP65_CARD_UNVERIFIED,
} np_hp65_card_verdict;

/* Translate to "67" or "97" without using a simulator. Bundled cards must
   have an audit verdict for these exact bytes. A user card is checked by
   the translator and carries a confirmation notice in report->message.
   The text is terminated at length, and may not contain embedded NULs.
   The translated program is returned only on success. */
np_hp65_card_verdict np_hp65_card_preflight(const char *text, size_t length,
                                           bool bundled, const char *target, unsigned entry_keys,
                                           np_program *program, np_prog_report *report);
#define NP_HP65_CODE_COUNT 64
/* Canonical stored keycode, or NULL for markers and display-only aliases. */
const char *np_hp65_card_keycode(unsigned code);

/* Replace an HP-65 program with translated stored words. Preflight all
   codes and the RUN switch before writing, then verify controller memory. */
int np_hp65_load_program(np_app *a, const np_program *p, np_prog_report *report);

/* View all 100 stored words in SST display notation, prefixed with their
   step ordinals. Includes cleared NOPs. Does not advance the calculator or
   change held input. The caller frees the result, or receives NULL on error. */
char *np_hp65_program_view(np_app *a);

/* Frontend card lifecycle, matching np_card_insert/np_card_save shape.
 * insert: in W/PRGM (slide switch position 1) records onto the card by
 * capturing the current program - blank or not - and refuses protected
 * cards; in RUN mode the card is read: a file loads through the
 * validated parser, blank loads an empty program. A protected read
 * keeps the snapshot tagged; save always exports the retained snapshot
 * content (the tag is stripped), never the live program. Successful
 * synchronous inserts increment a->card_completed. */
bool np_hp65_card_insert(np_app *a, const char *path, bool blank,
                         bool protect);
bool np_hp65_card_save(np_app *a, const char *path);
#endif
