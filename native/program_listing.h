/* SPDX-License-Identifier: GPL-2.0-or-later */
#ifndef NP_PROGRAM_LISTING_H
#define NP_PROGRAM_LISTING_H

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

/* The old first line is ignored on import and omitted from retained comments. */
#define NP_LISTING_MARKER "# Nonpareil program listing 1"

typedef struct {
  char *s;
  size_t used, cap;
} np_listing_text;

typedef struct np_listing_note {
  struct np_listing_note *next;
  int step;
  char slot;
  char *before, *inline_text;
} np_listing_note;

typedef struct {
  char *header, *tail;
  np_listing_note *steps;
} np_listing_notes;

struct np_app;
void np_listing_notes_free(np_listing_notes *notes);
bool np_listing_notes_read(np_listing_notes *notes, const char *text, char *error, size_t size);
bool np_listing_notes_map(np_listing_notes *output, np_listing_notes *source, int line, char slot, int step);
bool np_listing_notes_finish(np_listing_notes *output, np_listing_notes *source);
bool np_listing_notes_edit(np_listing_notes *output, const np_listing_notes *source, char slot,
                           int step, int delta, bool changed);
bool np_listing_notes_equal(const np_listing_notes *left, const np_listing_notes *right);
const np_listing_note *np_listing_note_at(const np_listing_notes *notes, char slot, int step);
bool np_listing_note_write(np_listing_text *text, const np_listing_notes *notes, char slot, int step,
                           bool inline_note);
void np_listing_notes_save(struct np_app *app, const char *model, int index, const char *resident,
                           const np_listing_notes *notes, char slot, int first, int count,
                           bool header, bool tail);
bool np_listing_notes_open(struct np_app *app, const char *model, int index, const char *resident,
                           np_listing_notes *notes, char slot);

/* A step's number as the listing writes it, such as 07, 007 or A-007. TOTAL is the
   number of steps in the program. Every window that lists steps uses it. */
void np_listing_step_number(char *out, size_t size, const char *model, char slot, int step, int total);
bool np_listing_append(np_listing_text *text, const char *format, ...);
/* Identify the shared text format by its model field before the program. */
bool np_listing_has_model_header(const char *text);
bool np_listing_hash_comment(const char *line);
const char *np_listing_first_code(const char *text);
/* Convert BOM-marked Unicode text to UTF-8 with LF line endings. */
char *np_listing_decode(const void *bytes, size_t length, char *error, size_t size);
/* Read one JSON string with its escapes and advance to the following character. */
bool np_listing_json_string(const char **input, np_listing_text *value);
bool np_listing_json_field(np_listing_text *text, const char *field, const char *value);
/* Validate one HP-65 card comment, consuming duplicate tracking. A writer
   can pass a buffer to rewrite JSON strings with literal UTF-8 characters. */
bool np_listing_card_field(np_listing_text *text, const char *line, uint32_t *fields);
bool np_listing_hp65_legacy_notes(const char *input, np_listing_text *out, char *warning, size_t size);
bool np_listing_header(np_listing_text *text, const char *model);
bool np_listing_field(np_listing_text *text, const char *field, const char *value);
/* The value is bounded by line_length and need not be NUL-terminated. */
const char *np_listing_field_value(const char *line, size_t line_length, const char *field,
                                   size_t *value_length);

int np_listing_code_width(const char *model);
bool np_listing_name(const char *model, const char *name, char *out, size_t size);
bool np_listing_ascii_name(const char *name, char *out, size_t size);
bool np_listing_hp41_name(const char *name, bool writing, char *out, size_t size);
/* Codes use single spaces internally, with a separate trailing " u" marker.
   HP-41 passes NULL for codes and supplies the assembler's lossless text. */
bool np_listing_step(np_listing_text *text, const char *model, char slot, int step, int total,
                     const char *codes, const char *name);

#endif
