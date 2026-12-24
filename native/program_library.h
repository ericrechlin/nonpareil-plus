/* SPDX-License-Identifier: GPL-2.0-or-later */
#ifndef NP_PROGRAM_LIBRARY_H
#define NP_PROGRAM_LIBRARY_H
#include <stdbool.h>
#include <stddef.h>
#include "app.h"
#include "program_loader.h"

/*
 * Program Library: HP's application books as program listings for the
 * program loader (native/program_loader.h), browsed book -> program and
 * keyed in through the calculator's own keyboard.
 *
 * The manifest, programs/library.xml beside the calculators, is generated
 * by tools/program_library.py from pacs/programs-teenix; release packagers
 * refuse a missing or stale one. Format (version 1):
 *
 *   <program-library version="1">
 *     <book id title part edition credit source>
 *       <program model title file sha256 [page] [format size modules bytes] [steps] [name]>[<note>text</note>]</program>
 *
 * format is "listing" (the default: a typed listing keyed in through the
 * keyboard), "hp41" (a UTF-8 HP-41 Users' Library listing assembled at import),
 * "raw" (a legacy HP-41 byte stream), or "hp75" (an HP-75 BASIC program,
 * model "75c", typed in as the file name, which its listing's "name:" header repeats). For either HP-41 format, model
 * is "41cv" or "41cx" (the emulated model its example ran on; the library does
 * not consult it: an HP-41 RAW program loads on any HP-41 with the memory);
 * bytes is the program's length; size is the SIZE the program's example sets,
 * before the import ("" when none); modules lists the plug-in modules its
 * ("82143a.mod,TIME.MOD", the Modules window's files), which the user plugs in:
 * the library only names them in the entry's note. A raw program imports into
 * program memory as it stands (CLEAR PRGM is not pressed: the 41 keeps others).
 *
 * file is relative to the manifest's directory (no "..", no absolute path);
 * sha256 is the listing's hash, checked before it is keyed in. page is the
 * book page of the program's worked example; note says how the listing
 * differs from Teenix's transcription (a correction from HP's printed
 * listing, or HP's revised edition). rev (optional, 1-3 letters or digits)
 * is the revision of a program that has several versions: the name then
 * reads "Title (Rev. C)". A title ending in " (as printed by HP)" is HP's
 * listing as printed; the core takes that remark off the name and keeps it
 * as the entry's remark.
 * Every frontend uses the same entries and the same two checks, kept apart.
 * The model check (np_program_library_offers)
 * decides what a calculator is shown: np_program_model_accepts(calculator,
 * entry model), so the 19C sees the 19C listings, the 29C the 29C ones, and
 * the 25 and 25C the HP-25 book; every HP-41 sees the RAW programs. Capacity
 * (np_program_library_capacity) never hides an entry: one too large for the
 * calculator is listed with what it lacks, and loading it is refused before
 * the calculator changes.
 */

typedef struct {
  char id[64];
  char title[160];
  char part[128];
  char edition[256];  /* with a note: a Users' Library Taxes book's obsolete law */
  char credit[160];
  char source[256];   /* the book's archive or scan URL */
} np_program_book;

typedef struct {
  unsigned book;      /* index into the library's books */
  char model[16];     /* the listing's KML model id */
  char title[160];
  char file[256];     /* relative to the manifest */
  char sha256[65];
  char page[16];      /* example page, "" when the book has no example */
  char rev[4];        /* the version's revision, "" when the program has one version */
  bool as_printed;    /* the title carried HP's "(as printed by HP)" remark */
  char format[8];     /* "listing", "hp41", "raw", "hp75" or "hp75raw" */
  char size[8];       /* HP-41: the SIZE the example sets, "" when none */
  char modules[128];  /* HP-41: the modules the program needs, "" when none */
  unsigned bytes;     /* HP-41, HP-75 file: the length in bytes (0: not stated) */
  unsigned steps;     /* listing: the stored step count (shown so
                         the user can see whether it fits; raw: 0, its length is bytes) */
  char name[16];      /* HP-75: the file it is typed in as ("CROUT"); "" otherwise */
  const char *note;   /* "" when the listing is Teenix's dump as is */
} np_program_entry;

/* HP-41 entries use byte capacity and load into the program catalog. */
bool np_program_entry_hp41(const np_program_entry *entry);
/* HP-75 entries (format "hp75", model "75c") are BASIC programs typed in as a
   file (np_hp75_type_file); steps is their line count, and their room is not
   measured (the HP-75's files share its memory). */
bool np_program_entry_hp75(const np_program_entry *entry);
/* HP-75 files (format "hp75raw", model "75c"): the HP-75 file itself (its
   18-byte header, then bytes of it), loaded with Load Program (np_hp75_load)
   as the file name; bytes is its length. np_program_entry_hp75 is true of
   them too. */
bool np_program_entry_hp75_raw(const np_program_entry *entry);


typedef struct np_program_library np_program_library;

/* NULL when the manifest is missing, malformed or over its limits. */
np_program_library *np_program_library_open(const char *manifest_path);
void np_program_library_close(np_program_library *library);

size_t np_program_library_books(const np_program_library *library);
const np_program_book *np_program_library_book(const np_program_library *library, size_t index);
size_t np_program_library_count(const np_program_library *library);
const np_program_entry *np_program_library_entry(const np_program_library *library, size_t index);

/* True when the program library is offered on this calculator model: the
   models the listing loader supports (np_program_model_supported) and the
   HP-41C, 41CV and 41CX (RAW entries). */
bool np_program_library_model_supported(const char *calculator_model);
/* The model check: true when the entry is CALCULATOR_MODEL's own
   (np_firmware_listing_model's name), so the library offers it: a listing the loader
   accepts on that model (np_program_model_accepts), or an HP-41 RAW program on an HP-41C,
   41CV or 41CX. Size is not consulted: see np_program_library_capacity. */
bool np_program_library_offers(const np_program_library *library, size_t index, const char *calculator_model);
bool np_program_library_offers_active(const np_program_library *library, size_t index,
                                      np_app *calculator);
/* Read-only preview for any non-RAW HP-41 library import. Returns whether
   the selected conversion can be appended in the calculator's current state. */
bool np_program_library_hp41_preview(np_app *calculator, const np_program_library *library,
                                     size_t index, char *message, size_t capacity);

/* ---- Capacity ------------------------------------
   Every offered entry is listed, however large. This says whether one fits the
   calculator NOW, in the destination's own unit, and what it lacks:
   - An HP-41 RAW program in bytes. The room is np_hp41_room_for's: what the
     HP-41's memory modules, its current SIZE and the programs already in it
     leave (a 41C or 41CV powers on with 322 bytes for programs, a 41CX
     with 1533). The verdict is
     the import's own (np_hp41_raw_probe agrees register for register). The
     text says what could free what it lacks: a smaller SIZE, and which would
     do, or removing programs, when the memory holds it; when even an empty
     memory at SIZE 000 could not, that, and the 41C's remedy (memory modules).
     size_lacking adds what the example's SIZE would lack once the program is
     in (text then says so; the program still loads).
   - A listing the calculator's own model stores, in steps against a fixed
     program memory (np_program_max_steps: the 25's 49, the 19C's 98 ...).
   Nothing is claimed (unit 0, room and lacking -1, no text) where the room
   cannot be measured: a model whose program memory is shared with its
   registers (34C, 11C, 15C, 16C), a listing translated from another model
   (its step count can change), an entry the calculator is not offered, or
   CALCULATOR NULL. Those load as before. */
enum { NP_LIB_UNMEASURED = 0, NP_LIB_BYTES = 1, NP_LIB_STEPS = 2 };
typedef struct {
  int unit;          /* NP_LIB_BYTES or NP_LIB_STEPS (NP_LIB_UNMEASURED: nothing known) */
  int need;          /* the program's size: manifest steps or bytes (0 when not stated) */
  int room;          /* what the calculator has for it now; -1 when not measured */
  int lacking;       /* how much more it needs: 0 when it fits, -1 when not measured */
  int size_lacking;  /* HP-41 RAW: registers the example's SIZE lacks once the program is in */
  char row[48];      /* the list line's tag, "needs 94 more bytes"; "" when it fits or is not measured */
  char text[256];    /* the reason in full, for the details and the refusal; "" when there is
                       nothing to say. A too-large RAW program's starts "Not enough program
                       memory:", the message np_program_library_load refuses it with. */
} np_program_capacity;
void np_program_library_capacity(const np_program_library *library, size_t index, np_app *calculator,
                                 np_program_capacity *out);

/* The entry's name for a list: the title, with " (Rev. C)" after it when the
   program has a revision. Returns the length; 0 when it does not fit SIZE. */
size_t np_program_entry_name(const np_program_entry *entry, char *out, size_t size);

/* Path of the entry's listing (manifest directory + file). */
bool np_program_library_path(const np_program_library *library, size_t index, char *out, size_t size);

/* Resolve a foreign keystroke listing through the same maps as Library Load. */
bool np_program_library_translate(np_program *listing, const char *target, bool clear,
                                  bool *legacy_conversion, np_prog_report *report);

/* Read the entry's listing, check its SHA-256 against the manifest, parse it
   and key it in (np_program_load; clear = CLEAR PRGM first). For a foreign
   listing, resolve every instruction through a verified model-pair map before
   touching the calculator. Returns NP_PROG_MODEL_MISMATCH for a failed
   translation, with incompatible steps in the report when known. An entry too
   large for the calculator as it is (np_program_library_capacity: lacking > 0)
   is refused with its reason before anything changes. */
int np_program_library_load(np_app *a, const np_program_library *library, size_t index,
                            bool clear, np_prog_report *report);

/* An HP-41 program may carry a global label that is already in program memory (the same program
   loaded twice, or two programs with one name). The HP-41 allows it, but XEQ "NAME" then runs only the
   program nearest the end of memory. What a front end asks before loading an HP-41 entry:
   np_program_library_duplicates says which of the entry's global labels are already there (names as
   "A", "B"; the count, 0 when none or when the entry is not an HP-41 program), and the load then goes
   one of two ways. NP_DUP_KEEP_BOTH is np_program_library_load: the new program is added next to the
   old. NP_DUP_REPLACE takes every program that carries one of those labels out first (the replaced
   programs' count is in the message), puts the new one in at the end, and if the load then fails puts
   the old programs back. An entry without duplicates loads the same either way. */
typedef enum { NP_DUP_KEEP_BOTH = 0, NP_DUP_REPLACE = 1 } np_dup_policy;
size_t np_program_library_duplicates(np_app *a, const np_program_library *library, size_t index,
                                     char *names, size_t size);
int np_program_library_load_dup(np_app *a, const np_program_library *library, size_t index, bool clear,
                                np_dup_policy duplicates, np_prog_report *report);

/* The entries CALCULATOR is offered (every entry when EVERY_MODEL: "show
   programs for all models"), for the web and Android bridges, as a malloc'd
   JSON object (caller frees; CALCULATOR may be NULL: then only EVERY_MODEL lists anything):
     {"model":"19c","books":[{"id","title","part","edition","credit","source",
       "programs":[{"index","title","model","page","remark","note",
                    "format","size","modules","name","steps","bytes","room","lacking","row","capacity"}]}]}
   title is the entry's name (np_program_entry_name); remark is "As printed by
   HP" or ""; room, lacking, row and capacity are np_program_library_capacity's
   for CALCULATOR (unmeasured entries carry -1 and ""). Books without a listed
   entry are left out. NULL on allocation failure. */
char *np_program_library_json(const np_program_library *library, np_app *calculator, bool every_model);

#endif
