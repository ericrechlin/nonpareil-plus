/* SPDX-License-Identifier: GPL-2.0-or-later
 * The HP-92198 on HP-IL: ilvideo.h. The device engine is ILPer 2.43's
 * CIldevBase (Copyright (c) 2008-2020 J-F Garnier & Christoph Giesselink),
 * the device Emu71+'s ilvideo/Vid80Dev.cpp (from ILVideo80 1.31), both
 * GPL-2.0-or-later, rewritten in C with the same logic.
 */
#include <stddef.h>
#include <string.h>
#include "ilvideo.h"

static const char did[] = "MC00701A\r\n"; /* device ID */

void np_ilvideo_reset_address(np_ilvideo *v)
{
  v->addr = v->addr2nd = 0;
  v->fstate = 0;
  v->ptsdi = v->ptssi = 0;
  v->talker_frame = 0;
}

void np_ilvideo_init(np_ilvideo *v, int cols, int rows)
{
  memset(v, 0, sizeof *v);
  v->aid = 50;
  v->defaddr = 31;
  v->auto_ext_addr = true;
  np_ilvideo_reset_address(v);
  TerminalInit(&v->screen, cols, rows);
  v->host_cols = v->screen.cols;
  v->host_rows = v->screen.rows;
}

void np_ilvideo_resize(np_ilvideo *v, int cols, int rows)
{
  TerminalResize(&v->screen, cols, rows);
  v->host_cols = v->screen.cols;
  v->host_rows = v->screen.rows;
}

/* The HP-92198's hooks (Vid80Dev.cpp) */
static uint8_t il_status(np_ilvideo *v)
{
  const Terminal *s = &v->screen;
  v->status = 0x8000 | (s->insert ? 0x10 : 0) | (!s->cursorOn ? 0x08 : 0) |
              (s->pal ? 0x04 : 0) | (s->roman8 ? 0x02 : 0) |
              (s->cols == 40 ? 0x01 : 0);
  return 2;
}

static void clear_device(np_ilvideo *v)
{
  /* Clear and reset the video switches at the current host grid size. */
  TerminalResize(&v->screen, v->host_cols, v->host_rows);
  v->screen.pal = v->screen.roman8 = v->screen.monitor = v->screen.insertMode = 0;
  TerminalClear(&v->screen);
}

static void in_data(np_ilvideo *v, uint16_t frame)
{
  TerminalChar(&v->screen, (uint8_t)frame);
}

/* the video interface is not a talker of data */
static uint16_t out_data(np_ilvideo *v, uint16_t frame)
{
  (void)v;
  return frame;
}

/* CIldevBase::class_doe: data frames */
static uint16_t class_doe(np_ilvideo *v, uint16_t frame)
{
  if ((v->fstate & 0xC0) == 0x40) { /* addressed talker */
    uint16_t talker_error = 0;
    if ((v->fstate & 0x03) != 0) { /* active talker */
      /* compare last talker frame with actual frame without SRQ bit */
      talker_error = (frame & 0x6FF) != (v->talker_frame & 0x6FF);
      if (!talker_error && (v->fstate & 0x02) != 0) {
        uint16_t srq = frame & 0x100;
        if ((v->fstate & 0x01) != 0) {
          /* 0x43: active talker (multiple byte status) */
          if (v->ptssi > 0 && --v->ptssi > 0) /* SST */
            frame = (v->status >> ((v->ptssi - 1) * 8)) & 0xFF;
          if (v->ptsdi > 0) { /* SDI */
            frame = (uint8_t)did[v->ptsdi++];
            if (frame == 0)
              v->ptsdi = 0;
          }
          if (v->ptssi == 0 && v->ptsdi == 0)
            frame = 0x540; /* EOT for SST and SDI */
        } else /* 0x42: active talker (data) */
          frame = out_data(v, frame);
        frame |= srq;
      } else /* 0x41: end of SAI, NRD or talker error */
        frame = 0x540;
    }
    if (frame == 0x540) { /* EOT type */
      frame += talker_error; /* ETO or ETE */
      v->fstate &= ~0x03;
    }
    v->talker_frame = frame;
  }
  if ((v->fstate & 0xC0) == 0x80) /* listener */
    in_data(v, frame);
  return frame;
}

/* CIldevBase::class_cmd: command frames */
static uint16_t class_cmd(np_ilvideo *v, uint16_t frame)
{
  uint16_t n = frame & 0xFF;
  switch (n >> 5) {
  case 0:
    if (n == 4) { /* SDC */
      if ((v->fstate & 0x80) != 0)
        clear_device(v);
    } else if (n == 20) /* DCL */
      clear_device(v);
    break;
  case 1: /* LAD */
    n &= 31;
    if (n == 31) { /* UNL */
      if ((v->fstate & 0xA0) != 0)
        v->fstate &= 0x50;
    } else if ((v->fstate & 0x80) == 0 && n == (v->addr & 31))
      v->fstate = (v->addr2nd & 0x80) == 0 ? 0x80 : 0x20;
    break;
  case 2: /* TAD */
    n &= 31;
    if (n == (v->addr & 31))
      v->fstate = (v->addr2nd & 0x80) == 0 ? 0x40 : 0x10;
    else if ((v->fstate & 0x50) != 0) /* UNT */
      v->fstate &= 0xA0;
    break;
  case 3: /* SAD */
    if ((v->fstate & 0x30) != 0) {
      if ((n & 31) == (v->addr2nd & 31))
        v->fstate <<= 2;
      else
        v->fstate = 0;
    }
    break;
  case 4:
    n &= 31;
    if (n == 16) /* IFC */
      v->fstate = 0;
    else if (n == 26) { /* AAU */
      v->addr = v->defaddr;
      v->addr2nd = 0;
    }
    break;
  }
  return frame;
}

/* CIldevBase::class_rdy: ready frames */
static uint16_t class_rdy(np_ilvideo *v, uint16_t frame)
{
  uint16_t n = frame & 0xFF;
  if (n <= 127) { /* SOT */
    if ((v->fstate & 0xC0) != 0x40)
      return frame;
    if (n == 66) { /* NRD */
      v->ptsdi = v->ptssi = 0;
      v->fstate = 0x41;
    } else if (n == 96) { /* SDA */
      frame = out_data(v, frame);
      if (frame != 0x560) {
        v->fstate = 0x42;
        v->talker_frame = frame;
      }
    } else if (n == 97) { /* SST */
      v->ptsdi = 0;
      v->ptssi = il_status(v);
      if (v->ptssi > 0) {
        frame = (v->status >> ((v->ptssi - 1) * 8)) & 0xFF;
        v->fstate = 0x43;
        v->talker_frame = frame;
      }
    } else if (n == 98) { /* SDI */
      frame = (uint8_t)did[0];
      v->ptssi = 0;
      v->ptsdi = 1;
      v->fstate = 0x43;
      v->talker_frame = frame;
    } else if (n == 99) { /* SAI */
      frame = v->aid;
      v->fstate = 0x41;
      v->talker_frame = frame;
    }
  } else if (n < 0x80 + 31) { /* AAD */
    if ((v->addr & 0x80) == 0 && v->addr2nd == 0) {
      v->addr = (uint8_t)n;
      frame++;
    }
  } else if (v->auto_ext_addr && n >= 0xA0 && n < 0xA0 + 31) { /* AEP */
    if ((v->addr & 0x80) == 0 && (v->addr2nd & 0x80) != 0)
      v->addr = (uint8_t)(n & 0x9F);
  } else if (v->auto_ext_addr && n >= 0xC0 && n < 0xC0 + 31) { /* AES */
    if ((v->addr & 0x80) == 0) {
      v->addr2nd = (uint8_t)(n & 0x9F);
      frame++;
    }
  }
  return frame;
}

uint16_t np_ilvideo_frame(np_ilvideo *v, uint16_t frame)
{
  /* Vid80Dev.cpp: listener bytes go straight to the screen */
  if (frame < 0x400 && (v->fstate & 0xc0) == 0x80) {
    in_data(v, frame);
    return frame;
  }
  if ((frame & 0x400) == 0)
    return class_doe(v, frame);
  if ((frame & 0x700) == 0x400)
    return class_cmd(v, frame);
  if ((frame & 0x700) == 0x500)
    return class_rdy(v, frame);
  return frame;
}

/* The device's own state, then the screen (TerminalSaveState). */
enum { DEVICE_BYTES = 16, DEVICE_VERSION = 1 };

size_t np_ilvideo_save(const np_ilvideo *v, uint8_t *out, size_t size)
{
  if (size < DEVICE_BYTES)
    return 0;
  memset(out, 0, DEVICE_BYTES);
  out[0] = DEVICE_VERSION;
  out[1] = v->addr;
  out[2] = v->addr2nd;
  out[3] = v->fstate;
  out[4] = v->ptsdi;
  out[5] = v->ptssi;
  out[6] = (uint8_t)v->talker_frame;
  out[7] = (uint8_t)(v->talker_frame >> 8);
  out[8] = (uint8_t)v->status;
  out[9] = (uint8_t)(v->status >> 8);
  out[10] = (uint8_t)v->host_cols;
  out[11] = (uint8_t)v->host_rows;
  size_t n = TerminalSaveState(&v->screen, out + DEVICE_BYTES, size - DEVICE_BYTES);
  return n ? DEVICE_BYTES + n : 0;
}

bool np_ilvideo_load(np_ilvideo *v, const uint8_t *in, size_t size)
{
  if (size < DEVICE_BYTES || in[0] != DEVICE_VERSION || in[4] >= sizeof did ||
      in[10] < 1 || in[10] > TERMINAL_MAX_COLS || in[11] < 1 || in[11] > TERMINAL_MAX_ROWS)
    return false;
  if (!TerminalLoadState(&v->screen, in + DEVICE_BYTES, size - DEVICE_BYTES))
    return false;
  v->addr = in[1];
  v->addr2nd = in[2];
  v->fstate = in[3];
  v->ptsdi = in[4];
  v->ptssi = in[5];
  v->talker_frame = (uint16_t)(in[6] | in[7] << 8);
  v->status = (uint16_t)(in[8] | in[9] << 8);
  v->host_cols = in[10];
  v->host_rows = in[11];
  return true;
}
