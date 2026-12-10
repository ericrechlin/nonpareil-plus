/* SPDX-License-Identifier: GPL-2.0-or-later
 *
 * The HP-75 Expansion Pod (HP 82718A), ported from Emu75/DOS 1.34 pod.c
 * ("Expansion POD simulation", Version 1.3, J-F Garnier 2018) and the
 * ENPOD register code of its capric1.c. Copyright (c) 2018-2026
 * J-F Garnier. Port for Nonpareil+ 2026, the Nonpareil+ authors. GPL
 * version 2 or later; see hp75.h.
 *
 * The Pod's memory-management IC (MEMIC) holds four 24-bit pointers A-D
 * into its own memory, read and written through FF60-FF67, and a status
 * register at FF6B that selects the MEMIC and starts block moves. Its ROM
 * finds the MEMICs fitted through FF6F ("HELLO?").
 *
 * Emu75's address map (pod.c):
 *   2xxxx-3xxxx  IMEM, 128 KB (not on the genuine Pod)
 *   4xxxx-5xxxx  XMEM, the electronic disc (MEMIC 2)
 * Emu75 keeps each 32 KB block in its own DOS segment; the segments are
 * contiguous, as pod_mem is here. This port models the genuine Pod, as
 * Emu75's "MEMIC 2 32" and "MEMIC 2 64" do: MEMIC 2 with 32 or 64 KB of
 * XMEM. Emu75's IMEM, its MEMIC 1 with an XMEM file, and the modem (which
 * Emu75 does not emulate either) are left out.
 */

#include <string.h>

#include "hp75.h"

/* The XMEM byte at a MEMIC pointer, or NULL where nothing is fitted:
   Emu75 pod_wrt/pod_rd's RAM branch with only xmem_seg[4..] set. */
static uint8_t *pod_ptr(hp75_t *m, const uint8_t *regptr)
{
  int p = regptr[2];
  if (m->pod_memic != 2 || p < 4 || p > 5)
    return NULL;
  size_t at = ((size_t)(p - 4) << 16) | ((size_t)regptr[1] << 8) | regptr[0];
  return at < (size_t)m->pod_kb * 1024 ? m->pod_mem + at : NULL;
}

/* pod_set: set the register A, B, C, D */
static void pod_set(uint8_t *regptr, const uint8_t *data, int n)
{
  *regptr++ = data[0];
  if (n >= 2) *regptr++ = data[1];
  if (n >= 3) *regptr = data[2];
}

/* pod_get: get the register A, B, C, D, status */
static void pod_get(const uint8_t *regptr, uint8_t *data, int n)
{
  data[0] = *regptr++;
  if (n >= 2) data[1] = *regptr++;
  if (n >= 3) data[2] = *regptr++;
  if (n >= 4) data[3] = *regptr;
}

/* pod_update: step the register A, B, C, D pointer (Emu75's carry, which
   steps the middle byte once, is kept) */
static void pod_update(uint8_t *regptr, int n)
{
  int a = regptr[0] + n;
  regptr[0] = (uint8_t)a;
  if (a > 255) {
    regptr[1]++;
    if (regptr[1] == 0) regptr[2]++;
  }
}

/* pod_wrt: write to Pod memory using a register; like Emu75's pointer
   into its contiguous segments, a write runs on past a block's end */
static void pod_wrt(hp75_t *m, const uint8_t *regptr, const uint8_t *data, int n)
{
  uint8_t *ptr = pod_ptr(m, regptr), *end = m->pod_mem + (size_t)m->pod_kb * 1024;
  if (!ptr) return;
  while (n-- && ptr < end) *ptr++ = *data++;
}

/* pod_rd: read Pod memory using a register (0 where nothing is fitted) */
static void pod_rd(hp75_t *m, const uint8_t *regptr, uint8_t *data, int n)
{
  const uint8_t *ptr = pod_ptr(m, regptr), *end = m->pod_mem + (size_t)m->pod_kb * 1024;
  while (n--) *data++ = ptr && ptr < end ? *ptr++ : 0;
}

/* pod_move: move memory from A to C for D bytes; direction given by
   status bit 2 (1 = up, 0 = down). A move stops where the memory ends, as
   Emu75's stops at a segment that is not there. */
static void pod_move(hp75_t *m)
{
  const uint8_t *a = m->pod_reg[0], *c = m->pod_reg[2], *d = m->pod_reg[3];
  if (a[2] == c[2] && a[1] == c[1] && a[0] == c[0]) return; /* nop, used by checksum calc */
  if (a[2] < 2 || c[2] < 2) return;
  long n = ((long)d[2] << 16) | (d[1] << 8) | d[0];
  if (n == 0) return;
  if (a[2] > 5 || c[2] > 5) return;
  uint8_t *src = pod_ptr(m, a), *dest = pod_ptr(m, c);
  if (!src || !dest) return;
  uint8_t *lo = m->pod_mem, *end = m->pod_mem + (size_t)m->pod_kb * 1024;
  if ((m->pod_sts[0] & 4) == 0) {
    /* down */
    while (n--) {
      *dest = *src;
      if (src == lo || dest == lo) return;
      src--;
      dest--;
    }
  } else {
    /* up */
    while (n--) {
      *dest++ = *src++;
      if (src == end || dest == end) return;
    }
  }
}

/* pod_hello: 8 bytes, 2 per MEMIC; MEMIC 2 is always there with the Pod */
static void pod_hello(uint8_t *data, int n)
{
  uint8_t h[8] = {0, 0, 0, 0, 0xe3, 0x1c, 0, 0};
  memcpy(data, h, (size_t)(n < 8 ? n : 8));
}

bool hp75_pod_write(hp75_t *m, uint16_t addr, const uint8_t *data, int n)
{
  if (!m->pod_kb || addr < 0xff60 || addr > 0xff6f)
    return false;
  int r = (addr - 0xff60) >> 1;
  switch (addr) {
  case 0xff60: case 0xff62: case 0xff64: case 0xff66: /* A B C D */
    pod_set(m->pod_reg[r], data, n);
    break;
  case 0xff61: case 0xff63: case 0xff65: case 0xff67: /* (A) (B) (C) (D) */
    pod_wrt(m, m->pod_reg[r], data, n);
    if (m->pod_sts[0] & (0x08 << r)) pod_update(m->pod_reg[r], n);
    break;
  case 0xff6b: /* STATUS register - 4 bytes */
    m->pod_sts[0] = data[0];
    if (n >= 2) m->pod_sts[1] = data[1];
    if (n >= 3) m->pod_sts[2] = data[2];
    m->pod_memic = (m->pod_sts[2] >> 3) & 3; /* selected MEMIC */
    if (m->pod_sts[0] & 2) pod_move(m);     /* block move */
    m->pod_sts[0] &= 0xfd;                   /* reset block move */
    break;
  default:
    /* A+B, (A+B), H, C+D, (C+D), D+H: not used by the Pod ROM; HELLO? is
       read-only */
    break;
  }
  return true;
}

bool hp75_pod_read(hp75_t *m, uint16_t addr, uint8_t *data, int n)
{
  if (!m->pod_kb || addr < 0xff60 || addr > 0xff6f)
    return false;
  int r = (addr - 0xff60) >> 1;
  switch (addr) {
  case 0xff60: case 0xff62: case 0xff64: case 0xff66:
    pod_get(m->pod_reg[r], data, n);
    break;
  case 0xff61: case 0xff63: case 0xff65: case 0xff67:
    pod_rd(m, m->pod_reg[r], data, n);
    if (m->pod_sts[0] & (0x08 << r)) pod_update(m->pod_reg[r], n);
    break;
  case 0xff6b:
    pod_get(m->pod_sts, data, n);
    if (n >= 2) data[1] = 0xc5; /* hardcoded checksum (Emu75) */
    break;
  case 0xff6f: /* HELLO? register */
    pod_hello(data, n);
    break;
  default:
    break; /* not used by the Pod ROM */
  }
  return true;
}

bool hp75_set_pod(hp75_t *m, int kb)
{
  if (kb != 0 && kb != 32 && kb != 64)
    return false;
  m->pod_kb = kb;
  memset(m->pod_reg, 0, sizeof m->pod_reg);
  memset(m->pod_sts, 0, sizeof m->pod_sts);
  m->pod_memic = 0;
  memset(m->pod_mem, 0, sizeof m->pod_mem);
  return true;
}
