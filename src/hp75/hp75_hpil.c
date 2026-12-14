/* SPDX-License-Identifier: GPL-2.0-or-later
 *
 * HP-75C HP-IL interface (1LB3), ported from Emu75/DOS 1.34 hpil.c
 * ("HPIL module emulation", Version 1.33, J-F Garnier 1997-2022, based on
 * Emu41 hpil code plus bug fixes). Copyright (c) 1997-2026 J-F Garnier.
 * Port for Nonpareil+ 2026, the Nonpareil+ authors. GPL version 2 or
 * later; see hp75.h.
 *
 * Emu75 passes each frame synchronously through its virtual devices. Here
 * the loop is: the internal devices placed before the external loop, then
 * the external loop (Nonpareil+'s HP-IL TCP/IP and PIL-Box transports,
 * which return the frame later), then the internal devices placed after
 * it. Without an external loop the frame goes straight round, as in Emu75.
 * The flag logic applied to the returned frame is Emu75's.
 */

#include <string.h>

#include "hp75_int.h"

/* Without a key or an external loop, an unanswered DOE frame would go
   round forever (Emu75 retransmits until a PC key is hit). */
#define HPIL_MAX_RETRANSMIT 2000

bool hp75_hpil_irq_pending(void)
{
  /* R1R holds the five interrupt flags and R1W their enables. */
  return (hpil_reg[1] & hpil_reg[8] & 0x1f) != 0;
}

void hp75_hpil_init(hp75_t *m)
{
  int i;
  hp75_cur = m;

  for (i = 0; i < 10; i++)
    hpil_reg[i] = 0;
  hpil_reg[0] = 0x81; /* SC=1 MCL=1 */
  hpil_reg[1] = 1;    /* ORAV */
  m->hpil_waiting = false;
}

void hp75_hpil_add_device(hp75_t *m, bool before_external,
                          hp75_hpil_device_fn fn, void *ref)
{
  hp75_hpil_dev_t *list = before_external ? m->hpil_first : m->hpil_last;
  int *n = before_external ? &m->hpil_nfirst : &m->hpil_nlast;
  if (*n < HP75_HPIL_MAX_DEVICES) {
    list[*n].fn = fn;
    list[*n].ref = ref;
    (*n)++;
  }
}

void hp75_hpil_clear_devices(hp75_t *m)
{
  m->hpil_nfirst = m->hpil_nlast = 0;
}

void hp75_hpil_set_external(hp75_t *m, hp75_hpil_send_fn send, void *ref)
{
  m->hpil_send = send;
  m->hpil_send_ref = ref;
  m->hpil_waiting = false;
}

/* Emu75 hpil_transmit, for one part of the loop */
static int transmit(const hp75_hpil_dev_t *list, int count, int n)
{
  for (int i = 0; i < count; i++) {
    if (n < 0)
      break; /* if loop broken, breaks */
    n = list[i].fn(list[i].ref, n);
  }
  return n;
}

static void returned(int n, int n1);

/* Send frame n round the loop. Returns when the frame has come back, or
   once it is out on the external loop. */
static void xfer(int n)
{
  hp75_t *m = hp75_cur;
  int n1 = transmit(m->hpil_first, m->hpil_nfirst, n);

  hpil_reg[1] &= 0xf8; /* FRAV=FRNS=ORAV=0 (bug fix, thanks C.G. v1.31 ) */
  if (n1 < 0)
    return; /* in case frame didn't return */
  if (m->hpil_send) {
    m->hpil_waiting = true;
    m->hpil_sent = n;
    if (m->hpil_send(m->hpil_send_ref, (uint16_t)n1))
      return;
    m->hpil_waiting = false; /* the external loop is gone: close it here */
  }
  n1 = transmit(m->hpil_last, m->hpil_nlast, n1);
  if (n1 < 0)
    return;
  returned(n, n1);
}

void hp75_hpil_external_return(hp75_t *m, uint16_t frame)
{
  hp75_cur = m;
  if (!m->hpil_waiting)
    return;
  m->hpil_waiting = false;
  int n1 = transmit(m->hpil_last, m->hpil_nlast, frame & 0x7ff);
  if (n1 < 0)
    return;
  returned(m->hpil_sent, n1);
}

/* adjust flags according to received frame and state (Emu75 hpil_wr,
   case 2, after hpil_transmit) */
static void returned(int n, int n1)
{
  hp75_t *m = hp75_cur;

  if ((n1 & 0x400) == 0) { /* DOE : 0xx */
    if (hpil_reg[0] & 0x10) { /* LA */
      hpil_reg[1] |= 5;       /* FRAV=ORAV=1 */
    } else if (hpil_reg[0] & 0x20) { /* TA */
      if ((n & 0xff) != (n1 & 0xff))
        hpil_reg[1] |= 3; /* FRNS=ORAV=1 */
      else
        hpil_reg[1] |= 1; /* ORAV=1 */
    } else {
      n = n1; /* case LA=TA=0, 10/02/03 */
      /* retransmit DOE frames ! (Emu75 stops when a key is hit) */
      if (!hp75_key_pending(m) &&
          (m->hpil_send ||
           ++m->hpil_retransmit_guard < HPIL_MAX_RETRANSMIT)) {
        xfer(n);
        m->hpil_retransmit_guard = 0;
        return;
      }
      m->hpil_retransmit_guard = 0;
    }
    if ((n1 & 0x100) != 0)
      hpil_reg[1] |= 8; /* SRQR=1 */
    else
      hpil_reg[1] &= ~8; /* SRQR=0 */
  }

  else if ((n1 & 0x200) != 0) { /* IDY : 11x */
    if ((hpil_reg[0] & 0x30) == 0x30) /* TA=LA=1 (scope mode) */
      hpil_reg[1] |= 5;               /* FRAV=ORAV=1 */
    else
      hpil_reg[1] |= 1; /* ORAV=1 */
    if ((n1 & 0x100) != 0)
      hpil_reg[1] |= 8; /* SRQR=1 */
    else
      hpil_reg[1] &= ~8; /* SRQR=0 */
  }

  else if ((n1 & 0x100) == 0) { /* CMD : 100 */
    if ((hpil_reg[0] & 0x30) == 0x30) /* TA=LA=1 (scope mode) */
      hpil_reg[1] |= 5;               /* FRAV=ORAV=1 */
    else if (n == n1)
      hpil_reg[1] |= 1; /* ORAV=1 */
    else
      hpil_reg[1] |= 3; /* FRNS=ORAV=1 */
    if (n1 == 0x490)    /* IFC */
      hpil_reg[1] |= 16; /* IFCR=1 */
  }

  else { /* RDY : 101 */
    if ((hpil_reg[0] & 0x30) == 0x30) /* TA=LA=1 (scope mode) */
      hpil_reg[1] |= 5;               /* FRAV=ORAV=1 */
    else if ((n1 & 0xc0) == 0x40)     /* ARG */
      hpil_reg[1] |= 5;               /* FRAV=ORAV=1 */
    else {
      if (n == n1)
        hpil_reg[1] |= 1; /* ORAV=1 */
      else
        hpil_reg[1] |= 3; /* FRNS=ORAV=1 */
    }
  }

  if (hpil_reg[1] & 6) {
    /* if FRNS or FRAV, returned frame in R1R/R2R ( moved here v1.32) */
    hpil_reg[2] = n1;
    hpil_reg[1] &= 0x1f;
    hpil_reg[1] |= (n1 & 0x700) >> 3; /* save received bits 8-10 to R1R */
  }
}

/* write to a HPIL chip register (1LB3 simulation) */
void hpil_wr(int reg, int n)
{
  n &= 255;

  switch (reg) {

  case 0: /* status reg. */
    if (n & 1) {
      /* MCL */
      hpil_reg[0] |= 0x80; /* SC=1 */
      hpil_reg[1] &= 0xe1; /* IFCR=SRQR=FRNS=FRAV=0 */
      hpil_reg[1] |= 1;    /* ORAV=1 */
      hpil_reg[8] &= 0xe0; /* disable intr (v1.32) */
    }
    if (n & 2) {
      /* CLIFCR */
      hpil_reg[1] &= 0xef; /* IFCR=0 */
    }
    hpil_reg[0] = n & 0xfd; /* CLIFCR is self clearing */
    break;

  case 1:              /* control reg. */
    hpil_reg[8] = n;   /* write to R1W */
    break;

  case 2:              /* data reg. */
    /* this is the core of the 1LB3 simulation */
    hpil_reg[9] = n; /* write to R2W (v1.31) */
    /* build frame */
    n |= (hpil_reg[8] & 0xe0) << 3; /* get bits 8-10 from R1W */
    xfer(n);
    break;

  default:
    hpil_reg[reg] = n;
  }
}

/* read from a HPIL chip register (1LB3 simulation) */
int hpil_rd(int reg)
{
  int n;

  switch (reg) {
  case 2:
    n = hpil_reg[1] & 6; /* FRAV & FRNS */
    hpil_reg[1] &= 0xf9; /* FRAV=FRNS=0 */
    if (n) {
      /* Copy the received frame type for retransmission. R1W's low bits
         enable interrupts, so reading the data must keep them. */
      hpil_reg[8] = (hpil_reg[8] & 0x1f) | (hpil_reg[1] & 0xe0);
    }
    break;
  }

  return (hpil_reg[reg]);
}

void hp75_hpil_wr(hp75_t *m, int reg, int n)
{
  hp75_cur = m;
  hpil_wr(reg, n);
}

int hp75_hpil_rd(hp75_t *m, int reg)
{
  hp75_cur = m;
  return hpil_rd(reg);
}
