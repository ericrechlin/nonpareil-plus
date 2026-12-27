/* SPDX-License-Identifier: GPL-2.0-or-later */
#ifndef NP_HP41_PROGRAM_H
#define NP_HP41_PROGRAM_H
#include <stdbool.h>
#include <stddef.h>
#include "app.h"

/*
 * RAW user-code classification, complementing the import/export functions
 * declared in native/app.h. The heuristics follow V41 R9O's
 * HP41File.cpp::GetUserCode (Warren Furlow, Christoph Giesselink; see the
 * provenance header in native/hp41_program.c).
 *
 * Foreign files (for example HP42S/Free42 exports with uncalculated or
 * non-native jump offsets) remain importable: the import pass always
 * normalizes offsets, exactly as V41 does after its confirmation prompt.
 * INVALID is reserved for structurally unusable input (unreadable, empty,
 * oversized, or no decodable GLOBAL END); offset irregularities alone are
 * never INVALID, they are precisely what normalization repairs.
 */

typedef enum {
  NP_RAW_NATIVE = 0, /* V41-native HP-41 user code */
  NP_RAW_FOREIGN,    /* decodable, non-native signature; normalization applies */
  NP_RAW_INVALID     /* malformed, truncated or not HP-41 user code at all */
} np_raw_kind;

typedef struct {
  np_raw_kind kind;
  /* Detail flags as tracked by V41, evaluated through the last GLOBAL END. */
  bool hp41_offsets;     /* every calculated offset resolves to its label */
  bool all_offsets_zero; /* no calculated offset present */
  bool null_after_number; /* NULL after every number run (HP42S trait) */
  bool packed_numbers;    /* every NULL sandwiched between numbers */
  size_t program_bytes;   /* bytes through the last GLOBAL END */
  /* Register shortfall for an import into this calculator; -1 unknown
   * (no calculator passed or its RAM layout is not inspectable). */
  int missing_registers;
} np_raw_info;

/* Classifies a .raw file without changing calculator state. Returns false
 * only when out is NULL; unreadable files are reported as NP_RAW_INVALID
 * with program_bytes 0, so callers can always read the verdict from *out. */
bool np_hp41_probe_bytes(np_app *a,const uint8_t *code,size_t len,np_raw_info *out);
bool np_hp41_raw_probe(np_app *a, const char *path, np_raw_info *out);

/* Import a .raw file's programs (one or several) into calculator memory and say what happened
 * in MESSAGE: what it imported, or why nothing changed. Program Memory's Import on every
 * platform. Returns whether the programs were imported. */
bool np_hp41_import_raw_report(np_app *a, const uint8_t *code, size_t len, char *message,
                               size_t size);
bool np_hp41_import_raw_file_report(np_app *a, const char *path, char *message, size_t size);
/* A repeated startup file can already be present in a resumed calculator. */
bool np_hp41_startup_raw(np_app *a, const char *path, bool *changed, char *message, size_t size);
/* Every program in calculator memory as one .raw byte stream (Program Memory's Export All);
 * 0 without programs. */
size_t np_hp41_all_program_bytes(np_app *a, uint8_t *out, size_t capacity);

/* Import a complete, unsigned RAW byte stream through the usual RAM checks. */
bool np_hp41_append_program(np_app *a, const uint8_t *code, size_t len, bool write,
                            char *error, size_t size);
/* The same for a program from a card: as after the 82104A's ROM, its END becomes the
   permanent .END., so nothing follows it in memory. */
bool np_hp41_append_card(np_app *a, const uint8_t *code, size_t len, bool write,
                         char *error, size_t size);
/* Read Card replaces an open, stopped last program. Check before picking a file. */
const char *np_hp41_card_warning(np_app *a);
/* Read Card for a program card dump (.raw), as the 82104A's ROM leaves program memory:
   the program on the card ends at the permanent .END. INFO tells why not when it returns
   false: no program in the file, registers missing, or (neither) no access to the memory. */
bool np_hp41_read_card(np_app *a, const char *path, np_raw_info *info);
bool np_hp41_import_raw_bytes(np_app *a, const uint8_t *code, size_t len);
size_t np_hp41_program_bytes(np_app *a, size_t index, uint8_t *out, size_t capacity);
enum { NP_HP41_ENTRY_LABEL_BYTES = 11 };
void np_hp41_free_label(np_app *a, const char prefix[3], unsigned suffix, char label[8]);
const char *np_hp41_card_entry_keys(const uint8_t *code, size_t length);
void np_hp41_entry_label(const char label[8], uint8_t bytes[NP_HP41_ENTRY_LABEL_BYTES]);

/* Every global label in memory order, including secondary entry points. */
typedef void (*np_hp41_label_fn)(void *user, const uint8_t *bytes, size_t length);
void np_hp41_labels(np_app *a, np_hp41_label_fn visit, void *user);

/* Check every global label, including those after a program's first label. */
bool np_hp41_has_global_label(np_app *a, const char *name);

/* Two programs with the same global label are legal on the HP-41 (it takes both, CAT 1 lists both), but
 * XEQ "NAME" and GTO "NAME" run only one of them: the label search goes from the last program in memory
 * to the first (HP-41C Owner's Handbook, Appendix G, p. 259). Which global labels of the RAW
 * bytes CODE (one or several END-delimited programs) are already global labels in memory: each name once
 * in NAMES (at most MAX of 8 bytes, with the terminator); returns how many there are. */
size_t np_hp41_duplicate_labels(np_app *a, const uint8_t *code, size_t len, char names[][8], size_t max);
/* Take out of memory every program that carries any global label of CODE (what a replacing load does
 * before the new bytes go in). With DRY set nothing changes. *REMOVED is the number of programs, *REGISTERS the
 * registers they free; SAVED (when not NULL, CAPACITY bytes) gets their bytes back as RAW (for np_hp41_import_raw_bytes
 * when the load that follows fails). Returns false with ERROR when a program cannot be removed. */
bool np_hp41_replace_labels(np_app *a, const uint8_t *code, size_t len, bool dry, size_t *removed,
                            int *registers, uint8_t *saved, size_t capacity, size_t *saved_len,
                            char *error, size_t size);

/* ---- Read-only Program Memory listing ---- */

#define NP_HP41_MAX_STEPS 2304  /* covers all 320 program registers at one-byte steps */

typedef struct np_hp41_step {
  int number;          /* 1-based step number within the program */
  int offset;          /* the step's first byte within the program */
  int length;          /* the step's bytes */
  char display[96];    /* the listing text; hex bytes when undecodable */
  /* The characters of a text line or of a quoted label, as the program holds
   * them (display has '?' for those ASCII lacks).  An append mark is not one. */
  uint8_t alpha[15];
  uint8_t alpha_count;
} np_hp41_step;

typedef struct {
  char name[64];       /* global label, or numbered entry for an unnamed program */
  int bytes;           /* the CATALOG's byte count */
  int count;           /* steps listed */
  np_hp41_step step[NP_HP41_MAX_STEPS];
} np_hp41_listing;

/* List program INDEX (0-based, as np_hp41_programs enumerates them) into
 * *out, rendered from the resident bytes including the permanent .END. (see
 * native/hp41_display_table.h and the renderer in hp41_program.c); a digit
 * run is one step, exactly as the ROM's SST display shows it. Reading only
 * walks RAM: every register, the program pointer and the mode are
 * preserved. Returns the step count, or -1 (no calculator, unreadable
 * memory, or no such program). */
int np_hp41_read_program_with_bytes(np_app *a,size_t index,np_hp41_listing *out,uint8_t *bytes,size_t capacity);
int np_hp41_read_program(np_app *a, size_t index, np_hp41_listing *out);

/* ROM program keys encode the active bank and FAT entry address. */
#define NP_HP41_ROM_PROGRAM 0x10000u
typedef void (*np_hp41_rom_entry_fn)(unsigned key, const char *name, void *data);
void np_hp41_rom_catalog(sim_t *sim, np_hp41_rom_entry_fn visit, void *data);
char *np_hp41_rom_listing_codes(sim_t *sim,unsigned key,bool include_codes);
char *np_hp41_rom_listing(sim_t *sim, unsigned key);
unsigned np_hp41_rom_step(sim_t *sim, unsigned *program, bool exact);
unsigned np_hp41_pointer_step(sim_t *sim, unsigned *program, bool exact);
bool np_hp41_single_instruction(const uint8_t *bytes, size_t n);
char *np_hp41_compile_editor_listing(const char *text, int *step_lines, char *error, size_t size);
/* The resident program as an editor listing. A numeric GTO or XEQ is named
 * whatever distance the ROM has compiled into it: Apply never writes one back. */
char *np_hp41_resident_text(np_app *a, size_t index);
char *np_hp41_resident_text_exact(np_app *a, size_t index);
bool np_hp41_edit_program(np_app *a, size_t index, const uint8_t *code, size_t length,
                          char *error, size_t size);
/* Import END-delimited listing programs by their first global labels. */
bool np_hp41_import_listing(np_app *a, uint8_t *code, size_t length, int *index, int *targets,
                            char *error, size_t size);
/* Delete one resident program, preserving the remaining catalog and assignments. */
bool np_hp41_delete_program(np_app *a, size_t index, char *error, size_t size);
#endif
