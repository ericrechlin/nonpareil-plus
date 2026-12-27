/* SPDX-License-Identifier: GPL-2.0-or-later */
#ifndef NP_FIRMWARE_H
#define NP_FIRMWARE_H
/* Firmware choice (the Q2, 0.16): a model can run more than one ROM, each
   an NCD beside the model's own in every prepared folder of the model
   (tools/prepare_models.py FIRMWARE), so any skin or face of the model runs
   any of its firmware:

     12C: 12c.ncd      the original 12C
          12c-improved.ncd  CLx as backspace and the 15C-style number entry display
                       (ncd/12c/12c-improved.asm)
     15C: 15c.ncd      the original 15C (64 registers)
          15c-ce.ncd   the 15C CE's default mode (99 registers; HP's words,
                       ncd/15c/15c-ce.patch)
          15c-192.ncd  the CE's 15.2 mode (195 registers; the 15C-192
                       memory patch, ncd/15c/15c-192.patch)
     16C: 16c.ncd      the original 16C
          16c-extended.ncd  16C Extended Memory (the B7B7 firmware)
          16c-plus.ncd  the 16C+, word size 1-128
                        (ncd/16c/16c-plus.patch)
     01: 01.ncd      the production HP-01 microcode (the model's own)
         01-patent.ncd  the prototype microcode of US Patent 4,158,285
                       (roms/hp01/HP01p.obj through
                       tools/import_hp01.py --patent, whose keyboard maps the
                       skin's C key to the prototype's C: the prototype had
                       C where the production watch has %, and an a key
                       where it has C)
     35: 35.ncd       the later HP-35 microcode (the model's own)
          35-early.ncd  the early HP-35 microcode (the
                        first, "red dot" HP-35's ROM)
     45: 45.ncd       the later HP-45 microcode
          45-early.ncd  the early HP-45 microcode
     80: 80.ncd       the patent listing used in version 1.0
         80-regular.ncd  Teenix's regular version

   A firmware is named by its NCD's file name without ".ncd". Only the
   firmware whose NCD is in the open skin's folder is offered, so a folder
   with one NCD offers none to choose. */
#include "app.h"
#include <stdbool.h>

/* Only a fresh HP-80 without an explicit skin preference uses this default.
   A state always runs its own firmware. Each Lite page offers just one. */
#define NP_HP80_DEFAULT "80"

/* Desktop firmware beside the original calculator or an external KML. */
void np_firmware_skin(np_app *a, const char *kml);
void np_firmware_free(np_app *a);
bool np_firmware_compatible(np_app *a, sim_t *next);

/* Number of firmware the open calculator can switch between (0 or 1: none to
   choose), and the i-th one's name and the label the user sees. */
/* Select a skin's preferred NCD when that firmware is available. */
void np_firmware_default_for_skin(np_app *a);
/* Refresh the menu. Extra names stay valid until the next refresh. */
int np_firmware_count(np_app *a);
const char *np_firmware_name(np_app *a, int i);
const char *np_firmware_label(np_app *a, int i);
/* The running firmware's name (its NCD's file name without ".ncd"). */
const char *np_firmware_current(np_app *a);
/* The label for a firmware name, or the name itself when it has none. */
const char *np_firmware_label_of(const char *name);
/* Switch to the named firmware and cold-start it (memory cleared, as a
   battery change: the firmware lay memory out differently). False, with the
   calculator unchanged, when the name is not offered or does not load. */
bool np_firmware_select(np_app *a, const char *name);
/* The firmware a state file names (its "ncd" without folder and ".ncd"), whatever calculator is open. */
bool np_firmware_named_by_state(const char *state_path, char *named, size_t size);
/* Return 1 and fill path to switch, 0 for normal restore, -1 if a
   required firmware is unavailable (see np_state_notice). */
int np_firmware_of_state(np_app *a, const char *state_path, char *path, size_t size);
/* The active model, including the extended-memory variants whose listings
   are distinguished from the stock 15C and 16C. */
const char *np_firmware_listing_model(np_app *a);
#endif
