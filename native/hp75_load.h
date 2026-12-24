/* SPDX-License-Identifier: GPL-2.0-or-later
 *
 * Load Program for the HP-75C (doc/native/hp75.md): the
 * files a user chooses, read into a set the HP-75 can take. A LIF image
 * gives its HP-75 files; a raw HP-75 file is one file; a BASIC listing
 * (numbered lines of text) is typed in. The HP-75's own COPY brings the
 * files in from a temporary drive (np_hp75_load in app.c), from the image
 * np_hp75_load_image writes. Copyright (c) 2026 the Nonpareil+ authors.
 */
#ifndef NP_HP75_LOAD_H
#define NP_HP75_LOAD_H

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

/* An HP-75 file as it is on LIF: the 18 bytes of its directory entry
   (NOMAS vol. 2: DR.LOC, DR.SIZ, DR.TYP, DR.TNM, DR.DAT, DR.NAM), then
   its DR.SIZ bytes. */
#define NP_HP75_FILE_HEADER 18

typedef struct {
  char name[9];          /* the name it gets in the HP-75 (1-8 characters) */
  char kind;             /* its type letter (DR.TNM: B, L, T ...); 'I' for LIF1 text;
                            0 for a BASIC listing */
  unsigned bytes;        /* its size in the HP-75 (DR.SIZ), or the listing's lines */
  uint16_t lif_type;     /* the LIF type it goes on the loader's image with */
  uint8_t date[6], impl[6];   /* its LIF directory entry's date and volume/implementation bytes */
  uint8_t *data;         /* the LIF data (header and body); NULL for a listing */
  size_t size;
  char **lines;          /* a BASIC listing's lines */
  char *comments;        /* a BASIC listing's title, sources and comments */
  size_t line_count;
  bool loadable;         /* an HP-75 file, or a listing (a LIF image's other files are not) */
  char note[80];         /* why it is not loadable, or that its name was shortened */
} np_hp75_load_file;

typedef struct {
  np_hp75_load_file *files;
  size_t count;
  char source[32];       /* "LIF image LABEL", "HP-75 file", "BASIC listing" */
} np_hp75_load_set;

/* Reads what the user chose (BYTES, SIZE, its file name for a listing's
   name): false, and why, when it is none of the three. */
bool np_hp75_load_read(const uint8_t *bytes, size_t size, const char *file_name,
                       np_hp75_load_set *set, char *why, size_t why_size);
bool np_hp75_load_read_file(const char *path, np_hp75_load_set *set, char *why, size_t why_size);
void np_hp75_load_free(np_hp75_load_set *set);
/* Write a numbered BASIC listing from the text loader. The caller owns it. */
char *np_hp75_basic_listing(const np_hp75_load_file *file);
/* Writes PATH, a LIF cassette image holding the chosen HP-75 files (CHOSEN[i],
   or every loadable one when CHOSEN is NULL; listings are not on it):
   false, and why, when it cannot. */
bool np_hp75_load_image(const np_hp75_load_set *set, const bool *chosen, const char *path,
                        char *why, size_t why_size);
/* "BASIC", "LEX", "text" ... for a type letter */
const char *np_hp75_kind_name(char kind);
/* The type letter for a LIF type the HP-75 uses (0 if none), and back. */
char np_hp75_kind_of_lif(uint16_t lif_type);
uint16_t np_hp75_lif_of_kind(char kind);

#endif
