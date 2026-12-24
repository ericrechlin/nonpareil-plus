/* SPDX-License-Identifier: GPL-2.0-or-later */
#ifndef NP_PROGRAM_FORMATS_H
#define NP_PROGRAM_FORMATS_H

#include "program_editor.h"

/* Program files other calculator programs read. Ours is always first. */
typedef struct {
  const char *id;        /* stable identifier passed back to the writer */
  const char *label;     /* shown in file dialogs */
  const char *extension; /* without the dot */
  bool utf16;            /* stored as UTF-16LE with a byte order mark */
} np_program_format;

enum { NP_PROGRAM_FORMATS = 5 };

/* The formats that have this listing model. Returns their number. */
int np_program_formats(const char *model, np_program_format out[NP_PROGRAM_FORMATS]);

/* The file text of these steps in another program's format, or NULL with the
   reason. The first step that the format cannot hold is named. */
char *np_format_listing(const char *format, const char *model, const np_editor_row *row,
                        int count, const char *title, char *error, size_t size);

/* A command's name as the Panamatik emulators' program files spell it. */
bool np_format_panamatik_name(const char *model, const char *name, char *out, size_t size);

#endif
