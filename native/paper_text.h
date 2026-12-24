/* SPDX-License-Identifier: GPL-2.0-or-later */
#ifndef NP_PAPER_TEXT_H
#define NP_PAPER_TEXT_H
/* Recover the printed characters of a paper line so a frontend can draw
   them with the bundled HP printer font (HPprinter.ttf) instead of dots.

   The printers only hand the frontend dot columns. Each character occupies
   a fixed 7-column cell, so every cell is matched exactly against the
   model's own character generator (PICK: HP-97/19C/91/92/95C; the HP-10's
   82143A-pattern glyphs). The HP-41's 82143A places 7-column characters
   after column skips, so its lines are parsed as glyph windows. Anything
   that does not decode exactly falls back to the ROM dots: a cell with an
   unknown pattern, a code the font has no glyph for, or a line with ink
   outside the cell grid.

   Decoding and the font are two things. The 82143A's tape decodes to text
   because the program loader reads it to check a script's printouts
   (native/program_loader.c), and the 82240A/B, which have no on-screen
   tape, never print in the font. On the HP-41's
   82143A it is
   an option, off by default. np_paper_font_applies says which
   printers the setting is for (NP_CAP_PAPER_TEXT is the same answer in
   np_capabilities), np_paper_font_optional which of them take it only when
   chosen, and np_paper_font_draw what a frontend draws. */
#include "app.h"
#include <stdbool.h>
#include <stdint.h>
#define NP_PAPER_TEXT_CELLS 24
typedef struct {
  int column;        /* first data column of the 5-column glyph */
  int code;          /* printer character code, -1 if the pattern is unknown */
  uint32_t glyph;    /* font code point; ' ' = blank cell; 0 = draw the dots */
} np_paper_cell;
typedef enum { NP_PAPER_TEXT_NONE, NP_PAPER_TEXT_PICK, NP_PAPER_TEXT_HP10, NP_PAPER_TEXT_HELIOS } np_paper_text_kind;
/* Which decoder applies to the loaded model (NONE: no printer to decode). */
np_paper_text_kind np_paper_text_kind_of(const np_app *a);
/* Whether the HP printer font paper style applies to the loaded model: the
   built-in PICK printers and the HP-10, and the HP-41's thermal 82143A (as
   an option). A frontend offers the setting, and hands decoded text to the
   font, only while this is true. */
bool np_paper_font_applies(const np_app *a);
/* Whether the font is only an option on the loaded model (the HP-41's
   thermal 82143A): drawn only when the user chose it for
   the HP-41. */
bool np_paper_font_optional(const np_app *a);
/* Whether a frontend draws the HP printer font for the loaded model, given
   the stored choices: font is the built-in printers' paper style (true
   unless dot matrix was chosen) and font_hp41 the
   HP-41's own (true only when the font was chosen there). */
bool np_paper_font_draw(const np_app *a, bool font, bool font_hp41);
/* Decode tape line `line` (0 = oldest retained). Returns the number of
   cells, or -1 when the line cannot be read as text at all. */
int np_paper_line_cells(const np_app *a, unsigned line, np_paper_cell *cells,
                        int max);
/* The tape as plain text (Copy as Text and Save as Text...; the conversion
   and its tables are in doc/native/printer-text.md): every retained line,
   oldest first, each printed character as its Unicode text at its printed
   position (one 7-column step each), U+FFFD for a glyph the printer's set
   does not name, U+2591 for each position of dots that are no character
   (graphics). Lines end in eol ("\n", or "\r\n" on Windows), trailing blanks
   trimmed; a line with nothing printed is empty. NULL when the loaded model
   has no printer to decode, or the tape is empty; otherwise malloc'd and
   NUL-terminated, *length (if given) its bytes without the NUL. */
char *np_paper_text(const np_app *a, const char *eol, size_t *length);
/* Bytes one line of that text needs at most, its NUL included. */
#define NP_PAPER_TEXT_LINE 160
/* Line `line` of that text, without eol: its length, or -1. */
int np_paper_line_text(const np_app *a, unsigned line, char *out, size_t size);
/* The text of printer code `code` on the loaded model (NULL: no such code). */
const char *np_paper_code_text(const np_app *a, int code);
const char *np_hp41_alpha_glyph(unsigned code);
/* Human-readable name of a printer code for logs ("PICK 25 (superscript x)"),
   from the loaded model's own code assignment. */
const char *np_paper_code_name(const np_app *a, int code);
#endif
