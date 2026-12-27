/* SPDX-License-Identifier: GPL-2.0-or-later */
#ifndef NP_MODULE_INFO_H
#define NP_MODULE_INFO_H
#include <stdbool.h>
#include <stddef.h>
#include "app.h"

/*
 * Text reports over the installed HP-41 module pages, following V41 R9O's
 * Page View dialog and Module Info report. Both write a NUL-terminated
 * report into out/size; call them with out==NULL to measure the needed
 * size (the return value is the length excluding the terminator).
 *
 * page/bank/RAM/write-protection and the active bank come from the live
 * simulator; per-page ROM name, declared ROM ID and file write-protect flag
 * come from the module's MOD1/MOD2 file, addressed through the simulator's
 * retained source-page index (stable even after RAM edits). Checksums are
 * reported as stored versus computed without claiming correctness for
 * values that do not verify.
 */

/* Page-occupancy view: one line per page in the active bank,
 * "NN: <CAT2 name> [<part number title>]". */
size_t np_module_pages(np_app *a, char *out, size_t size);

/* Full report: every installed (page, bank) with module and file data,
 * FAT function entries with decoded names (MCODE and user-code labels),
 * ROM checksum, 41CL YCRC and the interrupt vectors. */
size_t np_module_report(np_app *a, char *out, size_t size);

bool np_module_resolve(np_app *a, const char *name, int *bank, addr_t *address);
bool np_module_symbol(np_app *a, bank_t bank, addr_t addr, char *out, size_t size);

/* Active CAT 2 pages. A heading (function -1) precedes each page's entries. */
typedef struct {
  unsigned page, bank, id, first_page;
  const char *file, *digest;
} np_function_page;
typedef void (*np_module_function_fn)(void *user, const np_function_page *page,
                                      int function, const char *name);
void np_module_functions(np_app *a, np_module_function_fn visit, void *user);

/* Does the active module table resolve this MCODE XROM to the given name? */
bool np_module_xrom_named(np_app *a, unsigned id, unsigned function, const char *name);

#endif
