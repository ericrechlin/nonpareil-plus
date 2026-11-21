/* SPDX-License-Identifier: GPL-2.0-or-later */
/* Faithful port of the Virtual HP-IL device state machine (CIldevBase),
   ILVideo's HP-82163A terminal (CVid32Dev) and ILDoslink's file transfer
   device (CDosLinkDev) from Christoph Giesselink's ILPer 2.43, ILVideo
   1.41 and ILDoslink 1.06 (Copyright 2008-2020 Jean-Francois Garnier,
   Copyright 2010-2020 Christoph Giesselink, GPL-2.0-or-later), including
   ILPer's CIntLoop chaining. Test peer for doc/native/hpil-devices.md. */
#include "hpil_ildev.h"
#include "hpil_disc.h"
#include <string.h>

void np_hpil_ildev_init(np_hpil_ildev *d, uint8_t aid, uint8_t defaddr,
                        const char *did) {
  memset(&d->il, 0, sizeof d->il);
  d->il.aid = aid;
  d->il.defaddr = defaddr;
  snprintf(d->il.did, sizeof d->il.did, "%s", did);
}

/* class_doe: data frames. */
static uint16_t il_doe(np_hpil_ildev *d, uint16_t frame) {
  np_hpil_ilbase *il = &d->il;
  if ((il->fstate & 0xc0) == 0x40) {          /* addressed talker */
    uint16_t talker_error = 0;
    if (il->fstate & 0x03) {                  /* active talker */
      talker_error = (uint16_t)((frame & 0x6ff) != (il->talker_frame & 0x6ff));
      if (!talker_error && (il->fstate & 0x02)) {
        uint16_t srq = frame & 0x100;
        if (il->fstate & 0x01) {              /* SST or SDI */
          if (il->ptssi > 0) {                /* SST: one zero status byte */
            if (--il->ptssi > 0)
              frame = il->status;
          }
          if (il->ptsdi > 0) {                /* SDI: device ID string */
            if ((size_t)il->ptsdi == strlen(il->did)) {
              frame = 0;                      /* the terminating NUL */
              il->ptsdi = 0;
            } else
              frame = (uint8_t)il->did[il->ptsdi++];
          }
          if (!il->ptssi && !il->ptsdi)
            frame = 0x540;                    /* EOT */
        } else                                /* SDA */
          frame = d->out_data(d, frame);
        frame |= srq;
      } else                                  /* end of SAI or NRD */
        frame = 0x540;                        /* EOT */
    }
    if (frame == 0x540) {
      frame += talker_error;                  /* ETE on talker error */
      il->fstate &= (uint8_t)~0x03;
    }
    il->talker_frame = frame;
  }
  if ((il->fstate & 0xc0) == 0x80)            /* listener */
    d->in_data(d, frame);
  return frame;
}

/* class_cmd: command frames. */
static uint16_t il_cmd(np_hpil_ildev *d, uint16_t frame) {
  np_hpil_ilbase *il = &d->il;
  unsigned n = frame & 0xff;
  switch (n >> 5) {
  case 0:
    if (n == 4) {                             /* SDC */
      if (il->fstate & 0x80)
        d->clear(d);
    } else if (n == 20)                       /* DCL */
      d->clear(d);
    break;
  case 1:                                     /* LAD / UNL */
    n &= 31;
    if (n == 31) {
      if (il->fstate & 0xa0)
        il->fstate &= 0x50;
    } else if (!(il->fstate & 0x80) && n == (il->addr & 31))
      il->fstate = (uint8_t)((il->addr2nd & 0x80) ? 0x20 : 0x80);
    break;
  case 2:                                     /* TAD / UNT */
    n &= 31;
    if (n == (il->addr & 31))
      il->fstate = (uint8_t)((il->addr2nd & 0x80) ? 0x10 : 0x40);
    else if (il->fstate & 0x50)
      il->fstate &= 0xa0;
    break;
  case 3:                                     /* SAD */
    if (il->fstate & 0x30)
      il->fstate = (uint8_t)(((n & 31) == (il->addr2nd & 31))
                                 ? (uint8_t)(il->fstate << 2)
                                 : 0);
    break;
  case 4:
    n &= 31;
    if (n == 16)                              /* IFC */
      il->fstate = 0;
    else if (n == 26) {                       /* AAU */
      il->addr = il->defaddr;
      il->addr2nd = 0;
    }
    break;
  default:
    break;                                    /* no extended commands here */
  }
  return frame;
}

/* class_rdy: ready frames. */
static uint16_t il_rdy(np_hpil_ildev *d, uint16_t frame) {
  np_hpil_ilbase *il = &d->il;
  unsigned n = frame & 0xff;
  if (n <= 127) {
    if (!(il->fstate & 0x40))                 /* only when addressed talker */
      return frame;
    if (n == 66) {                            /* NRD */
      il->ptsdi = il->ptssi = 0;
      il->fstate = 0x41;
    } else if (n == 96) {                     /* SDA */
      frame = d->out_data(d, frame);
      if (frame != 0x560) {
        il->fstate = 0x42;
        il->talker_frame = frame;
      }
    } else if (n == 97) {                     /* SST: one status byte */
      il->ptssi = 1;                          /* CIldevBase::GetILStatus */
      frame = il->status;
      il->fstate = 0x43;
      il->talker_frame = frame;
    } else if (n == 98) {                     /* SDI */
      if (il->did[0]) {
        frame = (uint8_t)il->did[0];
        il->ptsdi = 1;
        il->fstate = 0x43;
        il->talker_frame = frame;
        il->sdi_replies++;
      }
    } else if (n == 99) {                     /* SAI */
      frame = il->aid;
      il->fstate = 0x41;
      il->talker_frame = frame;
      il->sai_replies++;
    }
  } else if (n < 0x80 + 31) {                 /* AAD */
    if (!(il->addr & 0x80) && il->addr2nd == 0) {
      il->addr = (uint8_t)n;
      frame++;
    }
  }
  /* AEP/AES (auto extended addressing) are not used by these devices. */
  return frame;
}

uint16_t np_hpil_ildev_frame(np_hpil_ildev *d, uint16_t frame) {
  if (!(frame & 0x400))
    frame = il_doe(d, frame);
  else if ((frame & 0x700) == 0x400)
    frame = il_cmd(d, frame);
  else if ((frame & 0x700) == 0x500)
    frame = il_rdy(d, frame);
  return frame;
}

/* ILVideo: HP-82163A video interface terminal (CVid32Dev). */

static uint8_t *chr_at(np_hpil_ilvideo *v, int x, int y) {
  return &v->buf[((v->buf_line + y) % NP_ILVIDEO_BUF_ROWS) * NP_ILVIDEO_COLS +
                 x];
}
static void cursor_left(np_hpil_ilvideo *v) {
  if (v->x-- == 0) {
    v->x = NP_ILVIDEO_COLS - 1;
    if (v->y-- == 0)
      v->x = v->y = 0;
  }
}
static void cursor_right(np_hpil_ilvideo *v) {
  if (v->x++ == NP_ILVIDEO_COLS - 1) {
    v->x = 0;
    if (v->y++ == NP_ILVIDEO_ROWS - 1)
      v->y = 0;
  }
}
static void eval_lf(np_hpil_ilvideo *v) {
  if (++v->y == NP_ILVIDEO_ROWS) {
    v->y = NP_ILVIDEO_ROWS - 1;
    v->buf_line = (v->buf_line + 1) % NP_ILVIDEO_BUF_ROWS;
    memset(chr_at(v, 0, v->y), ' ', NP_ILVIDEO_COLS);
  }
}
static void ilvideo_clear(np_hpil_ildev *d) {
  np_hpil_ilvideo *v = (np_hpil_ilvideo *)d;
  memset(v->buf, ' ', sizeof v->buf);
  v->buf_line = 0;
  v->cursor_show = true;
  v->cursor_state = 0;
  v->x = v->y = 0;
  v->clears++;
}
static void ilvideo_in_data(np_hpil_ildev *d, uint16_t frame) {
  np_hpil_ilvideo *v = (np_hpil_ilvideo *)d;
  uint8_t data = (uint8_t)frame;
  v->bytes_in++;
  if (v->esc > 0) {
    --v->esc;
    switch (v->esc) {
    case 0:
      switch (data) {
      case 'A': if (v->y-- == 0) v->y = 0; break;
      case 'B': if (v->y++ == NP_ILVIDEO_ROWS - 1) v->y = NP_ILVIDEO_ROWS - 1; break;
      case 'C': cursor_right(v); break;
      case 'D': cursor_left(v); break;
      case 'E': ilvideo_clear(d); break;
      case 'H': v->x = v->y = 0; break;
      case 'J':
        for (int j = v->y; j < NP_ILVIDEO_ROWS; j++) {
          int i = (j == v->y) ? v->x : 0;
          for (; i < NP_ILVIDEO_COLS; i++)
            *chr_at(v, i, j) = ' ';
        }
        break;
      case 'Q': v->cursor_state = 1; break;
      case 'R': v->cursor_state = 0; break;
      case 'S':
        if (++v->buf_line == NP_ILVIDEO_BUF_ROWS)
          v->buf_line = 0;
        break;
      case 'T':
        if (v->buf_line-- == 0)
          v->buf_line = NP_ILVIDEO_BUF_ROWS - 1;
        break;
      case '<': v->cursor_show = false; break;
      case '>': v->cursor_show = true; break;
      case '%': v->esc = 3; break;
      default: break;
      }
      break;
    case 2:
      v->x = data % NP_ILVIDEO_COLS;
      v->esc = 2;
      break;
    case 1:
      v->y = data % NP_ILVIDEO_ROWS;
      v->esc = 0;
      break;
    default:
      break;
    }
    v->auto_crlf = false;
  } else {
    switch (data) {
    case 8: cursor_left(v); v->auto_crlf = false; break;    /* BS */
    case 10:
      if (!v->auto_crlf)
        eval_lf(v);
      v->auto_crlf = false;
      break;                                                /* LF */
    case 13: v->x = 0; break;                               /* CR */
    case 27: v->esc = 1; break;                             /* ESC */
    default:
      if ((data & 0x7f) >= 32 && (data & 0x7f) <= 126) {
        v->auto_crlf = false;
        *chr_at(v, v->x, v->y) = data;
        if (++v->x == NP_ILVIDEO_COLS) {
          v->x = 0;
          eval_lf(v);
          v->auto_crlf = true;
        }
      }
      break;
    }
  }
}
void np_hpil_ilvideo_init(np_hpil_ilvideo *v) {
  memset(v, 0, sizeof *v);
  np_hpil_ildev_init(&v->dev, 48, 31, "");    /* AID video, no device ID */
  v->dev.clear = ilvideo_clear;
  v->dev.in_data = ilvideo_in_data;
  ilvideo_clear(&v->dev);
  v->clears = 0;                              /* the constructor is not SDC */
}
void np_hpil_ilvideo_row(const np_hpil_ilvideo *v, int row,
                         char out[NP_ILVIDEO_COLS + 1]) {
  for (int i = 0; i < NP_ILVIDEO_COLS; i++)
    out[i] = (char)*chr_at((np_hpil_ilvideo *)v, i, row);
  out[NP_ILVIDEO_COLS] = 0;
}

/* ILDoslink: DOSLINK import/export device (CDosLinkDev). */

static void doslink_clear(np_hpil_ildev *d) {
  np_hpil_ildoslink *l = (np_hpil_ildoslink *)d;
  l->out_open = l->in_open = false;
}
static void doslink_in_data(np_hpil_ildev *d, uint16_t frame) {
  np_hpil_ildoslink *l = (np_hpil_ildoslink *)d;
  if (!l->out_open) {                         /* next write overwrites */
    l->out_open = true;
    l->out_len = 0;
  }
  if (l->out_len < sizeof l->out)
    l->out[l->out_len++] = (uint8_t)frame;
  l->bytes_out++;
}
static uint16_t doslink_out_data(np_hpil_ildev *d, uint16_t frame) {
  np_hpil_ildoslink *l = (np_hpil_ildoslink *)d;
  if (!l->in_open) {                          /* open rewinds to the start */
    l->in_open = true;
    l->in_pos = 0;
  }
  l->bytes_in++;
  return l->in_pos < l->in_len ? (uint16_t)l->in[l->in_pos++] : 0x540;
}
void np_hpil_ildoslink_init(np_hpil_ildoslink *l, const uint8_t *in,
                            size_t in_len) {
  memset(l, 0, sizeof *l);
  np_hpil_ildev_init(&l->dev, 78, 29, "DOSLINK");
  l->dev.clear = doslink_clear;
  l->dev.in_data = doslink_in_data;
  l->dev.out_data = doslink_out_data;
  l->in = in;
  l->in_len = in_len;
}

/* ILPer's CIntLoop: the frame crosses the video device first, then the
   doslink device, before it is sent on to the next loop node. */
void np_hpil_loop_init(np_hpil_loop *l, const uint8_t *doslink_in,
                       size_t doslink_in_len) {
  memset(l, 0, sizeof *l);
  np_hpil_ilvideo_init(&l->video);
  np_hpil_ildoslink_init(&l->doslink, doslink_in, doslink_in_len);
}
uint16_t np_hpil_loop_frame(np_hpil_loop *l, uint16_t frame) {
  uint16_t in = frame;
  l->frames++;
  frame = np_hpil_ildev_frame(&l->video.dev, frame);
  frame = np_hpil_ildev_frame(&l->doslink.dev, frame);
  if (l->log) {
    char a[16], b[16];
    np_hpil_mnemonic(in, a);
    np_hpil_mnemonic(frame, b);
    fprintf(l->log, "%03X %-7s -> %03X %-7s vid st=%02X addr=%02X; dl st=%02X addr=%02X\n",
            in, a, frame, b, l->video.dev.il.fstate, l->video.dev.il.addr,
            l->doslink.dev.il.fstate, l->doslink.dev.il.addr);
  }
  return frame;
}
