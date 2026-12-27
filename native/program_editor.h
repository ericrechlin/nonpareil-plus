/* SPDX-License-Identifier: GPL-2.0-or-later */
#ifndef NP_PROGRAM_EDITOR_H
#define NP_PROGRAM_EDITOR_H
#include "program_memory.h"
#include "program_listing.h"

typedef struct {
  char *codes, *mnemonic;
} np_editor_row;

typedef struct np_editor_draft {
  np_editor_row *row;
  int count, capacity;
  char *other_slots;
  np_listing_notes notes;
  char last_slot;
  struct np_editor_draft *prev, *next;
  char action[48];
  char slot;
  bool new_program;
  bool import_by_name;
  bool padded; /* the calculator filled the rest of its memory after the program */
  bool display_only; /* HP-65 words that share a printed key code */
} np_editor_draft;

/* One owner per open editor. All strings/rows are UTF-8 and owned by the
   session. Undo and redo only move between drafts. Apply is the only write. */
typedef struct {
  np_app *app;
  char model[32];
  int index;
  np_progmem_catalog_kind kind;
  np_editor_draft *draft;
  np_editor_draft choices;
  char *baseline;
  char *slot_baseline[4];
  bool baseline_is_view, snapshot_retained;
  char new_name[29];
  char message[320];
  char unread[320]; /* why the last np_editor_open could not read the program */
  char *errors;
} np_program_editor;

void np_editor_close(np_program_editor *e);
bool np_editor_open(np_program_editor *e, np_app *app, int index);
/* The steps of the program without that padding: a last run of filler steps with no
   comment. Every row of the draft stays in the list. */
int np_editor_steps(const np_program_editor *e);
/* The number of a 0-based row as the listing writes it. */
void np_editor_step_number(const np_program_editor *e, int row, char *out, size_t size);
int np_editor_draft_index(const np_program_editor *e);
bool np_editor_edit(np_program_editor *e, const char *action, int row, const char *value);
const char *np_editor_new_name(const np_program_editor *e);
bool np_editor_new_program(np_program_editor *e, const char *name);
bool np_editor_import(np_program_editor *e, const char *text);
char *np_editor_export(const np_program_editor *e);
char *np_editor_export_file(const np_program_editor *e);
/* The program in one of np_program_formats' layouts. NULL sets the message. */
char *np_editor_export_as(np_program_editor *e, const char *format);
/* The same for text typed in Edit as Text, which may differ from the steps. */
char *np_editor_export_edited_as(np_program_editor *e, const char *format, const char *text);
/* Every error of the last listing that failed to import or convert, one
 * "Line N: message" per line. "" unless there are at least two: a single error
 * is complete in the message. */
const char *np_editor_errors(const np_program_editor *e);
/* What to say when np_editor_export_file or np_editor_text has nothing to give. */
const char *np_editor_unread_message(const np_program_editor *e);
char *np_editor_text(const np_program_editor *e);
char *np_editor_export_edited_text(np_program_editor *e, const char *text);
bool np_editor_import_text(np_program_editor *e, const char *text);
void np_editor_remember_library(np_app *app, const char *text, const np_program *listing, int index);
/* A failed Apply's message starts with "Error: ", once. Convert Text to Steps
 * puts the typed text into the steps, so its failures are marked too. */
void np_editor_mark_error(np_program_editor *e);
bool np_editor_convert(np_program_editor *e, const char *text);
bool np_editor_apply(np_program_editor *e, const char *snapshot);
/* Load a Program Memory Import file into calculator memory. HP-41 .raw is
   imported as user code; every other accepted listing is imported and applied.
   MESSAGE says what happened or why nothing changed. */
bool np_program_file_load(np_app *a, const char *path, bool *changed, char *message, size_t size);
bool np_editor_has_edits(const np_program_editor *e);
bool np_editor_history(np_program_editor *e, bool redo);
const char *np_editor_action(const np_program_editor *e, bool redo);
/* Text bridge for Java and JavaScript. A failed command returns NULL;
   message, undo-label and redo-label are available after any command. */
char *np_editor_command(np_program_editor *e, np_app *app, const char *command, int at,
                        const char *value);
#endif
