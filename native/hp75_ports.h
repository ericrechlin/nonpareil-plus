/* SPDX-License-Identifier: GPL-2.0-or-later */
#ifndef NP_HP75_PORTS_H
#define NP_HP75_PORTS_H
/*
 * The HP-75C's plug-in ROM modules, shared by every frontend.
 * The HP-75C has three front ports. A module is changed only while the
 * HP-75 is off, as on the real machine: a change turns it off with its OFF
 * key (SHIFT ATTN), changes the port and turns it on again, so memory is
 * kept. A module is a ROM image of 8, 16, 24 or 32 KB, as Emu75 takes them.
 */
#include <stdbool.h>
#include <stddef.h>
#include "app.h"

#define NP_HP75_PORTS 3

/* The plug-in ROMs that come with the HP-75's own (roms/hp75), in the
   order the lists show them. */
typedef struct { const char *file, *name; } np_hp75_module;
extern const np_hp75_module np_hp75_modules[];
extern const unsigned np_hp75_module_count;

/* The module in port (1..3) as a list names it ("Math ROM", a file's
   name), or "Empty". */
void np_hp75_port_label(np_app *a, int port, char *out, size_t size);
/* Whether bundled module i is present (its file is in the ROM folder). */
bool np_hp75_module_available(np_app *a, unsigned i);
/* Plug file (a bundled module's file name, or a full path) into port, or
   empty the port (file NULL), turning the HP-75 off and on around it. */
bool np_hp75_port_change(np_app *a, int port, const char *file, char *why, size_t size);

/* The 8 KB memory module (HP 82700A), the only RAM module the HP-75C
   takes: it goes in the memory slot, not a front port, and brings the
   HP-75C from 16 KB to 24 KB. Putting it in keeps memory; taking it out
   loses memory, as on the real machine (the HP-75 starts again and asks
   for the time). Both turn the HP-75 off and on around the change. */
bool np_hp75_ram_module(np_app *a);
bool np_hp75_ram_change(np_app *a, bool in, char *why, size_t size);

/* The Expansion Pod (HP 82718A): it takes port 3, as the real one does
   (the right-hand front port), and brings its 16 KB ROM (EXPPOD.BIN: the
   electronic disc, modem and bar code keywords) and 32 or 64 KB of
   electronic disc, the device ":XMEM". np_hp75_pod is its memory in KB, 0
   without a Pod. Attaching one needs port 3 empty; the new Pod's memory is
   blank (INITIALIZE ":XMEM"), and taking it away loses it. The HP-75's own
   memory is kept either way. */
#define NP_HP75_POD_PORT 3
int np_hp75_pod(np_app *a);
bool np_hp75_pod_available(np_app *a);
bool np_hp75_pod_change(np_app *a, int kb, char *why, size_t size);
#endif
