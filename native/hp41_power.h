/* SPDX-License-Identifier: GPL-2.0-or-later */
#ifndef NP_HP41_POWER_H
#define NP_HP41_POWER_H
/*
 * HP-41 module changes with the power off (0.16; doc/native/hp41-module-memory.md).
 *
 * HP's instructions are to turn the calculator off, change modules and turn
 * it on again; Continuous Memory survives except what lived in a module that
 * was taken out:
 *  - "The Continuous Memory of the HP-41C maintains its contents—including
 *    that of plugged-in memory modules—even while the calculator is turned
 *    off" (HP-41C/41CV Operating Manual 00041-90328, p. 17);
 *  - "When any memory module is removed from the calculator, the information
 *    previously stored in it is lost. Furthermore, if any memory module
 *    contains the movable memory partition, removing it will cause all of
 *    Continuous Memory to be cleared—a condition signified by the display
 *    MEMORY LOST" (p. 23; 82106A guide 82106-90006);
 *  - removing an 82181A loses what is in it; removing the 82180A loses all
 *    extended memory (82181A instructions 82181-90001, p. 1; 82180A manual
 *    pp. 8, 20);
 *  - removing the 82182A resets its clock and settings (82182A manual p. 7).
 *
 * The rebuild does exactly that: it presses ON in the running calculator so
 * the ROM turns it off, builds the new configuration, carries over the
 * mainframe RAM and chips and those of every module that stays in its port
 * (same file, same port), leaves the RAM of modules that were removed, moved
 * or replaced blank, and presses ON so the ROM's own power-on decides SIZE
 * and MEMORY LOST.
 */
#include <stdbool.h>
#include <stddef.h>
#include "app.h"

/* Deep sleep. A key held before ON can select a startup function. */
bool np_hp41_is_off(sim_t *sim);

/* Rebuilds a (an HP-41) with these modules (path[i] in port[i], installed in
   order), keeping memory as described above. False leaves a unchanged. */
bool np_hp41_rebuild_powered_off(np_app *a, const char *const *path, const int *port, unsigned count);

typedef enum { NP_MODULE_INSTALL, NP_MODULE_REMOVE, NP_MODULE_MOVE } np_module_op;
/* What the change (install path in port, remove port, or move port to to)
   loses, worded for a confirmation: false with the refusal when the port
   rules do not allow it; otherwise true, with what is lost or "Nothing in
   memory is lost." in text. */
bool np_module_change_preview(np_app *a, np_module_op op, int port, int to, const char *path,
                              char *text, size_t size);
/* np_module_remove after the port rules (82106A highest port first). */
bool np_module_remove_checked(np_app *a, int port, char *why, size_t size);
#endif
