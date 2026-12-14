/* SPDX-License-Identifier: GPL-2.0-or-later
 *
 * HP-75C emulation internals: Emu75's global names mapped onto hp75_t.
 * Copyright (c) 2010-2026 J-F Garnier (Emu75); port 2026 the Nonpareil+
 * authors. See hp75.h for the license notice.
 *
 * Only the ported Emu75 files include this header. Every public entry
 * point in hp75.c sets hp75_cur before it runs Emu75 code.
 */
#ifndef NP_HP75_INT_H
#define NP_HP75_INT_H

#include "hp75.h"

extern hp75_t *hp75_cur;

#define regCPU (hp75_cur->regCPU)
#define regARP (hp75_cur->regARP)
#define regDRP (hp75_cur->regDRP)
#define regE (hp75_cur->regE)
#define regFlags (hp75_cur->regFlags)
#define regROMslt (hp75_cur->regROMslt)
#define lenDR (hp75_cur->lenDR)
#define timerstat (hp75_cur->timerstat)
#define compstat (hp75_cur->compstat)
#define timer (hp75_cur->timer)
#define timer_l (hp75_cur->timer_l)
#define tcomp (hp75_cur->tcomp)
#define tcomp_l (hp75_cur->tcomp_l)
#define fintr (hp75_cur->fintr)
#define fwrom (hp75_cur->fwrom)
#define regLCD (hp75_cur->regLCD)
#define regKey (hp75_cur->regKey)
#define tab_seg (hp75_cur->tab_seg)
#define rombank (hp75_cur->rombank)
#define device75 (hp75_cur->device75)
#define fdiag (hp75_cur->fdiag)
#define hpil_reg (hp75_cur->hpil_reg)

/* Emu75 built far pointers from 8 KB segments; here a segment is a
   pointer to its 8 KB page. */
#define MK_FP(seg, off) ((seg) + (off))
#define MK_FP75(a) MK_FP(tab_seg[(a) >> 13], (unsigned)((a) & 0x1fff))

/* flags (Emu75 capricor.h; more or less in the order of SAD/PAD) */
#define m_MSB (1 << 7)
#define m_LDZ (1 << 6)
#define m_OVF (1 << 5)
#define m_DCM (1 << 4)
#define m_CY (1 << 3)
#define m_Z (1 << 2)
#define m_RDZ (1 << 1)
#define m_LSB (1 << 0)

/* capricorn.c */
int executeCapricorn(int nb_instr);
void do_intr(int vector);
int lit2(uint16_t adr);
void hp75_fetch_invalidate(void);

/* hp75.c */
void selectbank(int slot);

/* hp75_hpil.c */
bool hp75_hpil_irq_pending(void);
void hpil_wr(int reg, int n);
int hpil_rd(int reg);

#endif
