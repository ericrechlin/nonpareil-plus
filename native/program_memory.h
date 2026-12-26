/* SPDX-License-Identifier: GPL-2.0-or-later */
#ifndef NP_PROGRAM_MEMORY_H
#define NP_PROGRAM_MEMORY_H

/* Program memory viewer/editor core: the shared
   step model behind the Win32/Android Tools > Program Memory window and the
   web Programs tab.  Steps are read back through the calculator's own
   program display (np_program_readback: the same thing a user checks by
   hand, whatever put the bytes into memory) and applied as keystrokes
   (np_program_load: CLEAR PRGM, key in, read back and verify), so merged
   instructions and branch encoding are the firmware's, never ours.  An apply
   that fails at any point restores a state snapshot: the calculator keeps
   running its old program.

   Mnemonics come from the documented keyboard tables generated into
   progmem_tables.h; they are informational, exactly as in program listings:
   the key codes are authoritative. */
#include "app.h"
#include "program_loader.h"
#include <stddef.h>

typedef struct {
  int number;                              /* 1-based step number */
  int count;                               /* keycode tokens as displayed */
  char code[NP_PROG_MAX_CODES][8];         /* "23", "51", "01", "-21", ".1" */
  char mnemonic[72];                       /* "" when unknown (codes shown) */
  bool user;                               /* HP-15C USER-mode step */
  int source_line;                         /* physical line in imported text */
} np_progmem_step;

typedef struct {
  char model[32];
  int count;
  np_progmem_step step[NP_PROG_MAX_STEPS];
} np_progmem_program;

typedef struct {
  int status;                    /* NP_PROG_*; NP_PROG_OK only when verified */
  char message[320];
  char readback[16384];          /* on mismatch: the loader's "nn codes" text */
  int first_bad_step;            /* 0-based; -1 */
  bool restored;                 /* an apply failed and the snapshot went back */
  bool snapshot_retained;        /* restoration failed and the snapshot is still on disk */
  int steps_loaded, steps_verified;
  unsigned keys;
  unsigned long long cycles;
} np_progmem_report;

/* What this model supports.  supported means the readback/keystroke path
   above; the HP-41 (RAW user code), the HP-65 (magnetic cards) and the 95C
   keep their own program tools and are reported unsupported here. */
typedef struct {
  bool supported;
  const char *family;            /* keyboard layout name (progmem_tables.h) */
  int max_steps;                 /* 0 = shared with storage registers */
  bool merged;                   /* false: every keystroke is one step (55) */
  const char *branches;          /* "labels" or "absolute step numbers" */
  const char *note;              /* model-specific edit caveat, or "" */
} np_progmem_caps;
bool np_progmem_caps_for(const char *model, np_progmem_caps *out);

/* The step a cleared calculator fills its program memory with, as the key codes the
   editor shows, and its name in *NAME. NULL when the model keeps only real steps. */
const char *np_progmem_filler(const char *model, const char **name);

/* The plain-English mnemonic of one step's displayed codes on MODEL, from
   the generated tables.  False (with an empty out) when the model has no
   table; unknown codes leave the fallback key legends. */
bool np_progmem_mnemonic(const char *model, const char *const *codes,
                         int count, char *out, size_t size);

/* Read-only Program Memory catalog. */
typedef enum {
  NP_PROGMEM_NO_CATALOG,
  NP_PROGMEM_HP41_CATALOG,
  NP_PROGMEM_HP95C_SLOTS,
  NP_PROGMEM_HP65_MEMORY,
} np_progmem_catalog_kind;
np_progmem_catalog_kind np_progmem_catalog_for(const np_app *a);

/* Return the catalog size, filling up to capacity items if supplied.
   HP-95C slots A–D and the HP-65 memory entry have a byte count of zero. */
size_t np_progmem_catalog(np_app *a, np_program_info *items, size_t capacity);

/* Return the selected program as numbered display lines, in a newly allocated
   string that the caller frees. The HP-41 uses Latin-1 calculator characters.
   An empty slot returns an empty string and a failed read returns NULL.
   Neither catalog operation changes the live calculator, even while paused. */
char *np_progmem_view(np_app *a, size_t index);

/* One ROM-verified displayed key-code sequence from an editable catalog. Returns
   NULL past the end or when no exact editable picker catalog is available. */
const char *np_progmem_exact_picker_code(const char *model, size_t index);

/* Read every program step through the program display.  The calculator
   must be running (as np_program_load requires); it is left in RUN mode at
   the top of program memory.  Returns the step count, or -1 with *r filled
   (no calculator, unsupported model, paused, or PRGM step 0 unreachable). */
/* Said when program memory cannot be read. */
#define NP_PROGMEM_UNREAD \
  "Could not read any program (the calculator paused, or PRGM step 0 was unreachable)."
int np_progmem_read(np_app *a, np_progmem_program *out, np_progmem_report *r);

/* Apply P as the whole program: snapshot the state to SNAPSHOT_PATH, then
   CLEAR PRGM, key P in and verify it (np_program_load). A snapshot failure
   stops before loading. A load failure restores the snapshot or retains it
   on disk if restoration also fails. Returns r->status. */
int np_progmem_apply(np_app *a, const np_progmem_program *p,
                     const char *snapshot_path, np_progmem_report *r);

/* After editing: steps were inserted at (or removed from) 1-based position
   AT, a net DELTA steps.  Rewrite the absolute branch operands the edit
   moved (the models whose GTO/GSB target is a step number: 25, 33E, 38E,
   10C, 12C; label-branching models need nothing).  Returns false when a
   target no longer exists or leaves program memory - nothing is written
   then and MESSAGE says the step. */
bool np_progmem_shift_branches(const char *model, np_progmem_step *steps,
                               int count, int at, int delta,
                               char *message, size_t size);

/* The listing text (loader notation: "NN  mnemonic  codes", round-trips
   through np_program_parse).  Required text bytes excluding the NUL. */
size_t np_progmem_listing(const np_progmem_program *p, char *out, size_t size);

/* The compact bridge form, one line per step: "NN\tcodes\tmnemonic" with a
   trailing "\tu" on a USER step (mnemonic may be empty). */
size_t np_progmem_rows(const np_progmem_program *p, char *out, size_t size);

/* Parse the bridge form back into a program.  Codes are authoritative;
   step numbers must run 1..n (they are renumbered when absent). */
bool np_progmem_parse_rows(const char *model, const char *text,
                           np_progmem_program *out, char *error, size_t size);

bool np_progmem_import_listing(const char *model, const char *text, np_progmem_program *draft,
                               char *error, size_t size);
char *np_progmem_export_text(np_app *a, int index, const np_progmem_program *draft);
bool np_progmem_apply_slots(np_app *a, int index, const char *text, bool clear_empty, char *error,
                            size_t size);
bool np_progmem_import_catalog(np_app *a, int index, const char *text, char *error, size_t size);

#endif /* NP_PROGRAM_MEMORY_H */
