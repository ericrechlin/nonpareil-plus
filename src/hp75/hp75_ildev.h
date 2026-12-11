/* SPDX-License-Identifier: GPL-2.0-or-later
 *
 * The HP-75C's HP-IL printer interface on the loop, ported from Emu75/DOS
 * 1.34 (J-F Garnier's HP-IL device emulation, "used in Emu41/Emu71/ILper"):
 * ilcentro.c, version 2.5, 1997-2007, the parallel printer interface
 * LPRTER1, whose characters go to a sink here instead of LPT1.
 * Copyright (c) 1986-2026 J-F Garnier. Port for Nonpareil+ 2026, the
 * Nonpareil+ authors. GPL version 2 or later; see hp75.h.
 *
 * The drives and DOSLINK are ILPer 2.43's: hp75_ilper.h.
 */
#ifndef HP75_ILDEV_H
#define HP75_ILDEV_H

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>
#include <stdio.h>

/* the printer's characters, as LPT1 would get them */
typedef void (*hp75_ildev_print_fn)(void *ref, int ch);

typedef struct {
  int status;   /* HP-IL status */
  int adr;      /* bits 0-5 = HP-IL address, bit 7 = auto address taken */
  int fetat;    /* state: bit 7 listener, bit 6 talker */
  int ptsdi;    /* output pointer for the device ID */
  hp75_ildev_print_fn print;
  void *print_ref;
} hp75_ildev;

void hp75_ildev_init(hp75_ildev *d, hp75_ildev_print_fn print, void *print_ref);
/* a frame through the printer: the frame it passes on (Emu75 ilcentro) */
int hp75_ildev_frame(void *ref, int frame);

/* The printer's HP-IL state, for the calculator's state file. */
#define HP75_ILDEV_STATE_BYTES 16
void hp75_ildev_save(const hp75_ildev *d, uint8_t out[HP75_ILDEV_STATE_BYTES]);
/* false (and nothing changed) when the bytes are not a printer's */
bool hp75_ildev_load(hp75_ildev *d, const uint8_t in[HP75_ILDEV_STATE_BYTES]);

#endif
