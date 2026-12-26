/* SPDX-License-Identifier: GPL-2.0-or-later */
#ifndef NP_HP41_PORTS_H
#define NP_HP41_PORTS_H
/*
 * HP-41 port rules and the bundled standard modules, shared by every
 * frontend. A module is identified by the HP part
 * number in its MOD header (82104A, 82106A, ...), so the rules hold for any
 * MOD image of that module, bundled or chosen from a file.
 *
 * Rules (the list):
 *  - the 82104A Card Reader goes in port 4 only;
 *  - at most one 82170A Quad Memory Module;
 *  - no 82106A Memory Module together with an 82170A (several 82106A are
 *    fine otherwise);
 *  - at most two 82181A Extended Memory Modules, not one above the other
 *    (82181-90001 pp. 1, 15; 82180A manual pp. 8, 20; this corrects the 0.14
 *    list, which had it reversed);
 *  - 82106A Memory Modules fill ports 1, 2, 3, 4 in order with no gap
 *    (82106-90006; 00041-90328 p. 20);
 *  - the HP-41CV and CX refuse the 82106A and 82170A (full memory built in);
 *  - the HP-41CX also refuses the 82180A and 82182A (built in);
 *  - only one of the 82143A printer, 82160A HP-IL and 82242A infrared printer;
 *  - no module twice, except the memory modules (82106A, 82181A).
 * Physical layout (HP-41C Owner's Handbook, p. 5a "Input/Output Port
 * Locations"): ports 1 and 2 above ports 3 and 4.
 */
#include <stdbool.h>
#include <stddef.h>
#include "app.h"

typedef enum { NP_HP41_UNKNOWN, NP_HP41_C, NP_HP41_CV, NP_HP41_CX } np_hp41_model;
/* "41c", "41cv", "41cx" (KML model ids), else NP_HP41_UNKNOWN. */
np_hp41_model np_hp41_model_of(const char *model);

typedef struct {
  bool present;
  char part[21];   /* MOD PartNumber, e.g. "82104A"; may be empty */
  char title[51];  /* MOD Title */
  unsigned hardware, mem, xmem, pages;
  unsigned fixed_port;  /* 1..4 when a ROM page is fixed in a port's pages (8-F), else 0 */
  char file[64];   /* the file's name without its folder, as np_port_module_read read it; may be empty */
} np_port_module;
/* Reads a MOD1/MOD2 header. false (and *out cleared) when not a MOD. */
bool np_port_module_read(const char *path, np_port_module *out);
/* The same header from a cache that keeps it until the file's size or
   modification time changes, for the lists that read every bundled module:
   false, like np_port_module_read, when the file
   is missing or not a MOD. Calls must be serialized. */
bool np_port_module_cached(const char *path, np_port_module *out);
/* The display name: a bundled module (np_standard_modules) as the module
   lists name it, found as np_same_module finds a module (part number, else
   title); any other module by its MOD header, "82104A Card Reader" or the
   title alone without a part (HP's own modules carry
   "HP " before the part number; dropped since
   0.15). */
void np_port_module_label(const np_port_module *m, char *out, size_t size);
/* Whether a and b are the same module, as the "no module twice" rule and the
   drop-downs tell it: by part number when either header has one, else by
   MOD title (third-party headers often give no part number). */
bool np_same_module(const np_port_module *a, const np_port_module *b);

/* ports[0..3] are ports 1..4. Returns false with the first problem, worded
   for the user, in why. */
bool np_ports_valid(np_hp41_model model, const np_port_module ports[4], char *why, size_t size);
/* The port of the first conflicting printer or HP-IL module, or 0.
   replacing skips that port (1..4); use 0 when adding another module. */
int np_ports_peripheral_conflict(const np_port_module ports[4], const np_port_module *candidate,
                                  int replacing, char *why, size_t size);
/* Whether candidate may go into port (1..4), replacing what is there now. */
bool np_port_accepts(np_hp41_model model, const np_port_module ports[4], int port,
                     const np_port_module *candidate, char *why, size_t size);
/* The installed configuration of a running HP-41 (headers from the module
   files, cached until one changes (np_port_module_cached); unreadable files
   keep the simulator's name and hardware). */
bool np_ports_current(np_app *a, np_port_module ports[4]);
/* Whether a fixed ROM page (04-07) of the module file path is one this
   calculator already uses: true with that page named in why (a module in a
   port, or the calculator's own ROM). A page the module is documented with
   for a calculator that uses its own is the one checked (Forth-41's second
   page, 07 on the HP-41CX). np_module_install words its
   refusal with it. */
bool np_port_module_fixed_page_in_use(np_app *a, const char *path, char *why, size_t size);

/* The modules bundled in calculators/modules, in the order every
   frontend lists them (tests/hp41_ports.c checks it): HP's first, named
   "HP " + part + name, the 82xxx part numbers by part number, then the
   application pacs by name; then third-party modules by name.
   name is the display name, so a frontend can name
   a bundled module before reading its file (the Web); tools/prepare_models.py
   stages the files from this table. title is the MOD Title of a module whose
   header gives no part number (how it is recognized), else "". */
typedef struct { const char *part, *file, *name, *title; } np_standard_module;
extern const np_standard_module np_standard_modules[];
extern const unsigned np_standard_module_count;
/* The bundled module whose file is named file (its last path element,
   compared without regard to case), or NULL. */
const np_standard_module *np_standard_module_by_file(const char *file);
/* The bundled module a header belongs to, or NULL: by part number, else by
   MOD title. Where bundled files share them (OS/X for page 6 and for page 7,
   the two 41Z ROMs, ...), the one with the header's file name. */
const np_standard_module *np_standard_module_of(const np_port_module *m);

/* V41 R9O configurations give module RAM the next free blocks in
   installation order. For modules in that
   order with their saved ports (1..4), finds ports where port addressing
   gives each module the same blocks, moving as few as possible: returns the
   number moved with ports filled, or -1 when no placement does. mainframe
   is sim_hp41_ram_present of the calculator without modules. */
int np_ports_for_count_layout(const np_port_module *modules, const int *saved, unsigned count,
                              unsigned mainframe, int *ports);

/* Load path into port (1..4) after checking the rules. Like every module
   change since 0.16, the calculator is turned off, changed and turned on
   again, keeping Continuous Memory as the hardware does (hp41_power.h). */
bool np_module_install(np_app *a, const char *path, int port, char *why, size_t size);
/* At startup only, into an empty port without cycling the power. */
bool np_module_install_startup(np_app *a, const char *path, int port, char *why, size_t size);
/* Move the module in port from to port to, swapping with any module there,
   as above (a moved memory module comes back blank). Checks the rules first. */
bool np_module_move_to(np_app *a, int from, int to, char *why, size_t size);
#endif
