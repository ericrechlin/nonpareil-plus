/* SPDX-License-Identifier: GPL-2.0-or-later
 *
 * The HP-75C's HP-IL printer interface, ported from Emu75/DOS 1.34:
 * ilcentro.c (the parallel printer interface, version 2.5, J-F Garnier
 * 1997-2007, based on his ILPER work). Copyright (c) 1986-2026 J-F Garnier.
 * Port for Nonpareil+ 2026, the Nonpareil+ authors. GPL version 2 or
 * later; see hp75.h and hp75_ildev.h.
 *
 * The frame handling is his, function for function. What changed: the
 * file-scope variables are a struct, and the characters go to a sink
 * instead of the PC's LPT1 (its BIOS status is "selected, ready", 0x10).
 * The drives and DOSLINK are ILPer's (hp75_ilper.c).
 */

#include "hp75_ildev.h"

#include <string.h>

#define LPT_AID 64    /* Accessory ID = interface */
#define LPT_DEFADDR 4 /* default address after AAU */
static const char lpt_did[] = "LPRTER1";
#define LPT_READY 0x10 /* LPT1's BIOS status: selected, ready */

/* the data frames */
static int traite_doe(hp75_ildev *d, int frame)
{
  if (!(d->fetat & 0x80))
    return frame;
  /* addressed */
  if (d->fetat & 0x40) {
    /* talker */
    if (d->ptsdi != 0) {
      char c = lpt_did[d->ptsdi];
      frame = c;
      if (c == 0) d->ptsdi = 0; else d->ptsdi++;
    }
    if (d->ptsdi == 0) {
      frame = 0x540; /* EOT */
      d->fetat = 0x40;
    }
  } else if (d->print)
    /* listener */
    d->print(d->print_ref, frame & 255);
  return frame;
}

/* the command frames */
static int traite_cmd(hp75_ildev *d, int frame)
{
  int n = frame & 255;
  switch (n >> 5) {
  case 0:
    /* SDC, DCL: the printer's buffer, its characters went straight to the
       sink */
    break;
  case 1: /* LAD */
    n &= 31;
    if (n == 31) {
      /* UNL, if not talker then go to idle state */
      if ((d->fetat & 0x40) == 0) d->fetat = 0;
    } else if (n == (d->adr & 31))
      /* else, if MLA go to listen state */
      d->fetat = 0x80;
    break;
  case 2: /* TAD */
    n &= 31;
    if (n == (d->adr & 31))
      /* if MTA go to talker state */
      d->fetat = 0x40;
    else if ((d->fetat & 0x40) != 0)
      /* else if addressed talker, go to idle state */
      d->fetat = 0;
    break;
  case 4:
    n &= 31;
    switch (n) {
    case 16: /* IFC */
      d->fetat = 0;
      break;
    case 26: /* AAU */
      d->adr = LPT_DEFADDR;
      break;
    }
    break;
  }
  return frame;
}

/* the ready frames */
static int traite_rdy(hp75_ildev *d, int frame)
{
  int n = frame & 255;
  if (n <= 127) {
    /* SOT, if addressed talker */
    if (!(d->fetat & 0x40))
      return frame;
    if (n == 66)        /* NRD */
      d->ptsdi = 0;     /* abort transfer */
    else if (n == 97) { /* SST */
      d->status = LPT_READY;
      frame = d->status;
      d->fetat = 0xc0;  /* active talker */
    } else if (n == 98) { /* SDI */
      frame = lpt_did[0];
      d->ptsdi = 1;
      d->fetat = 0xc0;
    } else if (n == 99) { /* SAI */
      frame = LPT_AID;
      d->fetat = 0xc0;
    }
    /* SDA: no response */
  } else if (n < 0x9e) {
    /* AAD, if not already an assigned address, take it */
    if ((d->adr & 0x80) == 0) {
      d->adr = n;
      frame++;
    }
  }
  return frame;
}

int hp75_ildev_frame(void *ref, int frame)
{
  hp75_ildev *d = ref;
  if ((frame & 0x400) == 0) frame = traite_doe(d, frame);
  else if ((frame & 0x700) == 0x400) frame = traite_cmd(d, frame);
  else if ((frame & 0x700) == 0x500) frame = traite_rdy(d, frame);
  return frame;
}

void hp75_ildev_init(hp75_ildev *d, hp75_ildev_print_fn print, void *print_ref)
{
  memset(d, 0, sizeof *d);
  d->print = print;
  d->print_ref = print_ref;
}

/* ------------------------------------------------------------------ */
/* state                                                              */
/* ------------------------------------------------------------------ */

void hp75_ildev_save(const hp75_ildev *d, uint8_t out[HP75_ILDEV_STATE_BYTES])
{
  uint8_t *p = out;
  memset(out, 0, HP75_ILDEV_STATE_BYTES);
  *p++ = 'I'; *p++ = 'L'; *p++ = 2; *p++ = 'P';
  *p++ = (uint8_t)d->status; *p++ = (uint8_t)d->adr; *p++ = (uint8_t)d->fetat;
  *p++ = (uint8_t)d->ptsdi;
}

bool hp75_ildev_load(hp75_ildev *d, const uint8_t in[HP75_ILDEV_STATE_BYTES])
{
  if (in[0] != 'I' || in[1] != 'L' || in[2] != 2 || in[3] != 'P' ||
      in[7] >= sizeof lpt_did)
    return false;
  d->status = in[4]; d->adr = in[5]; d->fetat = in[6]; d->ptsdi = in[7];
  return true;
}
