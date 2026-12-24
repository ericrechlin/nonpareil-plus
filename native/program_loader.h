/* SPDX-License-Identifier: GPL-2.0-or-later */
/* Program listing loader for programmable models without cards or modules
   (doc/native/program-loader.md).

   A legacy keyboard listing is UTF-8 text in this format:
     model: 25                      required, KML model id
     title: ...                     optional
     source: ...                    optional, repeatable, kept verbatim
     # comment
     01  ENTER       31             step number (optional, checked), mnemonic
     02  3           03             (informational), keycodes as printed in
     03  f y^x       14 03          the handbook (authoritative); a trailing
     08  STO + 1     23 51 01       "# ..." comment is ignored.
   The keycodes are the last whitespace/comma separated tokens of the line
   that look like keycodes: one or two digits, ".n", or a hex digit A-F.

   Loading keys the program in through the calculator's own keyboard: PRGM
   mode, optional CLEAR PRGM, each step's keys, then every step is read back
   from the calculator's program display (step number and codes) and compared
   with the listing. Success is reported only when every step matches. */
#ifndef NP_PROGRAM_LOADER_H
#define NP_PROGRAM_LOADER_H
#include "app.h"
#include "debug_record.h"
#include <stdbool.h>
#include <stddef.h>

#define NP_PROG_MAX_STEPS 512
#define NP_PROG_MAX_CODES 6
#define NP_PROG_MAX_SOURCES 16
#define NP_PROG_DIRECT_REGISTERS 26

typedef struct {
  int line;                                 /* listing line, 1-based */
  int number;                               /* printed step number, -1 if absent */
  char program;                             /* HP-95C: the program letter the step's
                                               number is in ("A-001"), 'A'-'D' or 0 */
  int count;                                /* number of keycode tokens */
  char code[NP_PROG_MAX_CODES][4];          /* tokens as printed: "14", "03", ".1" */
  char mnemonic[64];
  bool user;                                /* HP-15C: keyed in USER mode ("44 15 u": STO E
                                               with the matrix indices auto-incrementing), shown
                                               with a raised u after the step number */
} np_prog_step;

typedef struct {
  char model[32];
  char title[160];
  char source[NP_PROG_MAX_SOURCES][256];
  int sources;
  char warning[256];
  int count;
  bool keyboard_statistics;                 /* keyboard Σ+ uses the model's statistics registers */
  unsigned indirect_index_max;              /* documented positive one-digit HP-19C/29C selectors */
  unsigned hp65_entry_hints;                 /* entry keys and starting mode from the card manifest */
  bool translated;                         /* check working registers after key-in */
  bool counter_in_index;                   /* the source's R0 is the target's I */
  char register_redirect[NP_PROG_DIRECT_REGISTERS][4]; /* changed keyboard register operands */
  unsigned source_flags_known, source_flags; /* recorded initial state, one bit per source flag */
  unsigned data_card_registers;             /* numbered registers named in the source's data-card setup */
  char initial_flag_register[3][4];          /* target register to initialize from a source flag */
  char software_flag_register[4][4];         /* target registers representing flags in the listing */
  char software_flag_scratch[4];            /* saves X during a flag change */
  char slot_label[4][4];                    /* translated HP-95C entry labels, A through D */
  struct { int step; char label[4], source_label[4]; } entry_labels[30];
  np_prog_step step[NP_PROG_MAX_STEPS];
} np_program;

/* Read a trusted catalog listing. Historical code columns are authoritative.
   The versioned and exchange envelopes use the shared checked reader. */
bool np_program_parse(const char *text, np_program *out, char *error, size_t size);
/* Read optional translation instructions from a listing's header comment. */
void np_program_translation_comment(np_program *program, const char *comment);
/* An empty, model-tagged editor draft represents cleared memory. */
bool np_program_parse_draft(const char *text, np_program *out, char *error, size_t size);
/* A draft may omit its model header and use the current calculator's format. */
bool np_program_parse_draft_for(const char *text, const char *model, np_program *out,
                               char *error, size_t size);
/* Import text using the selected calculator when the file has no model header. */
bool np_program_read_listing(const char *text, const char *selected, bool draft,
                             np_program *out, char *error, size_t size);
bool np_program_read_file(const char *path, const char *model, np_program *out, char *error, size_t size);
bool np_program_parse_file(const char *path, np_program *out, char *error, size_t size);

/* Program Library command catalog model IDs, including the HP-65 card
   target and distinct extended firmware IDs. Returns
   the total, writing up to capacity names. Pass NULL and 0 to get the count. */
size_t np_program_list_models(char (*models)[32], size_t capacity);

/* True when the loader supports this model (KML model id). */
bool np_program_model_supported(const char *model);
/* True when a listing for model LISTING loads on CALCULATOR: the same model,
   or one the loader treats as the same keyboard and program memory (an HP-25
   listing on the 25C, a 33E listing on the 33C). np_program_load applies
   exactly this rule. */
bool np_program_model_accepts(const char *calculator, const char *listing);
/* True when this model's branch operands are step numbers typed digit by
   digit (GTO/GSB nn), so edits must renumber them; the label-branching
   models (19C, 29C, 34C, Voyagers, 67, 97, 55) never need it. */
bool np_program_step_targets(const char *model);
/* Program memory in steps on this model; 0 when program memory is shared
   with the storage registers (the readback catches an overflow). */
int np_program_max_steps(const char *model);
/* Stock HP-15C after power-on, with its default data partition. */
enum { NP_HP15C_FRESH_PROGRAM_BYTES = 322 };
int np_program_15c_bytes(const np_program *program);
/* For steps whose branch operand is a step number typed digit by digit
   (GTO/GSB nn on the 25, 33E, 38E, 10C and 12C): the operand's token range
   within the step's displayed codes (FIRST..FIRST+TOKENS-1), tokens
   comparing by value as np_program_load's key translation does.  False for
   label-branching models and steps without such an operand. */
bool np_program_step_target(const char *model, const char *const *codes,
                            int count, int *first, int *tokens);

typedef struct {
  bool clear;          /* replace program memory, including unused steps */
  unsigned hold;       /* cycles each key is held; 0 = the model's measured value */
  unsigned gap;        /* cycles after each key; 0 = the model's measured value */
  bool recover;        /* restore the initial calculator memory if key-in fails */
  char replace_slot;        /* 95C editor: replace named slots including this A-D slot */
  bool clear_empty_slot;      /* row editor deleted the last step of the selected slot */
} np_prog_options;

enum { NP_PROG_OK = 0, NP_PROG_UNSUPPORTED, NP_PROG_MODEL_MISMATCH,
       NP_PROG_NOT_RUNNING, NP_PROG_TOO_LONG, NP_PROG_BAD_CODE,
       NP_PROG_MODE, NP_PROG_MISMATCH, NP_PROG_SNAPSHOT };

typedef struct {
  int status;               /* NP_PROG_* */
  char message[256];        /* plain-language result */
  char register_warning[128];
  int steps_loaded;         /* steps keyed in */
  int steps_verified;       /* steps that read back identically */
  int first_bad_step;       /* listing index of the first mismatch, -1 if none */
  bool requires_clear;      /* translation introduces labels or a program boundary */
  bool staged;              /* translated through the HP-67 */
  unsigned keys;            /* keys pressed, including mode/clear/navigation */
  unsigned long long cycles;/* emulated cycles used */
  char readback[NP_PROG_MAX_STEPS * 24]; /* "nn  codes" per step, as displayed */
} np_prog_report;

/* Key the program in and verify it. The calculator must be running (not
   paused). Runs synchronously and leaves the calculator in RUN mode at the
   top of program memory. */
int np_program_load(np_app *a, const np_program *p, const np_prog_options *o,
                    np_prog_report *r);
void np_program_entry_notice(const np_program *p, np_prog_report *r);

/* Read the first `steps` steps of whatever is in program memory back through
   the program display, as "nn  codes" lines (the readback notation above).
   Reads slot A on the HP-95C. Leaves RUN mode at the top. Returns the
   steps read (fewer when the display shows no further step), or -1 when
   PRGM step 0 cannot be reached or the calculator stops while reading.
   With steps = 0, powers it on. */
int np_program_readback(np_app *a, int steps, char *out, size_t size);

/* Read the program display in a separate simulator without advancing the live one. */
int np_program_snapshot_readback(np_app *a, unsigned limit, char *out, size_t size);

/* Read a live RAM snapshot in a separate simulator. Caller frees the listing. */
char *np_program_debug_readback(np_app *a, unsigned limit);
bool np_program_debug_key(np_app *a, int key);
bool np_program_debug_execute(np_app *a, sim_program_command command, sim_program_position target);
void np_program_debug_continue(np_app *a);

/* Read HP-95C slot A–D as "A-001  codes" lines. Works while paused and
   preserves the live calculator state and held keys. Returns the step
   count (0 for an empty slot), or -1 on failure. */
int np_hp95c_read_program(np_app *a, char slot, char *out, size_t size);

/* Keystroke scripts for checking published examples:
     model: 25
     keys: 30 ENTER 35 R/S          => 8312.13
   Each "keys:" line presses its keys in RUN mode; "=> text" compares the
   trimmed display afterwards. Keys are numbers (typed digit by digit, "."
   and "-" included: "-" is CHS), keycodes as "#nn", or key legends from the
   shared keyboard map (ENTER, R/S, CHS, f, g, A ...). "=> text" passes
   when the display shows text unchanged for 1.5 s (within 30 s), so a
   PAUSE or mid-run value does not match; runs of spaces count as one. "print: text" compares the next
   non-blank printed line (trimmed, spaces collapsed, printer symbols as
   Unicode); "switch: S P" sets a switch (19C print mode); on the HP-41, "xeq: NAME"
   keys XEQ ALPHA NAME ALPHA and "alpha: TEXT" keys ALPHA TEXT ALPHA (each may end
   in "=> text"); "stop: [KEY]" holds KEY
   (R/S) until a running program stops. "wait: s" lets a
   running program go on for s seconds of emulated time. */
typedef struct {
  int status;               /* NP_PROG_OK or NP_PROG_MISMATCH / NP_PROG_BAD_CODE */
  int checks, passed;
  char message[256];
  char log[65536];          /* one line per check: keys, expected, shown (long book scripts) */
} np_script_report;
int np_script_run(np_app *a, const char *text, np_script_report *r);

/* Step coverage (tools/step_coverage.c): while FN is set, np_script_run and np_program_load advance the
   calculator in slices of SLICE cycles (default 4) and call FN(app, ctx) after each, so the caller can sample
   the program pointer. FN NULL removes it. */
typedef void (*np_loader_sampler_fn)(np_app *a, void *ctx);
void np_loader_set_sampler(np_loader_sampler_fn fn, void *ctx, unsigned slice);
/* Observe keyboard input during an audit replay, before a key is pressed. */
typedef void (*np_loader_key_observer_fn)(int code, void *ctx);
void np_loader_set_key_observer(np_loader_key_observer_fn fn, void *ctx);
#endif
