/* SPDX-License-Identifier: GPL-2.0-or-later */
/* Test-only Virtual HP-IL devices for interoperability against the real
   HP-IL ROM: ILVideo (HP-82163A video interface, Christoph Giesselink
   ILVideo 1.41) and ILDoslink (PC file import/export, ILDoslink 1.06).
   The interface state machine is a faithful port of CIldevBase from
   ILPer 2.43 / ILVideo 1.41 / ILDoslink 1.06 (Copyright 2008-2020
   Jean-Francois Garnier, Copyright 2010-2020 Christoph Giesselink,
   GPL-2.0-or-later), chained through an internal loop like ILPer's
   CIntLoop. See doc/native/hpil-devices.md. */
#ifndef NP_TEST_HPIL_ILDEV_H
#define NP_TEST_HPIL_ILDEV_H
#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>
#include <stdio.h>

/* HP-IL interface state shared by every device (CIldevBase). addr bit 7
   marks a primary address taken from AAD/AEP, addr2nd bit 7 one from AES;
   fstate: 0x80 addressed listen, 0x40 addressed talker, bits 1|0 active
   talker (1 = SST/SDI/SAI single or multi byte, 2 = SDA data). */
typedef struct np_hpil_ildev np_hpil_ildev;
typedef struct {
  uint8_t aid, defaddr, addr, addr2nd, fstate, ptsdi, ptssi, status;
  char did[24];
  uint16_t talker_frame;
  unsigned long sai_replies, sdi_replies;  /* ready frames this device answered */
} np_hpil_ilbase;

struct np_hpil_ildev {
  np_hpil_ilbase il;
  void (*clear)(np_hpil_ildev *d);            /* SDC (addressed) / DCL */
  void (*in_data)(np_hpil_ildev *d, uint16_t frame);   /* listener byte */
  uint16_t (*out_data)(np_hpil_ildev *d, uint16_t frame); /* talker byte */
};

void np_hpil_ildev_init(np_hpil_ildev *d, uint8_t aid, uint8_t defaddr,
                        const char *did);
/* Processes the frame arriving from the loop; returns the frame to send on
   (the ILVideo/ILDoslink devices never open the loop themselves). */
uint16_t np_hpil_ildev_frame(np_hpil_ildev *d, uint16_t frame);

/* ILVideo: HP-82163A video interface, 32x16 visible screen. */
#define NP_ILVIDEO_COLS 32
#define NP_ILVIDEO_ROWS 16
#define NP_ILVIDEO_BUF_ROWS 31
typedef struct {
  np_hpil_ildev dev;
  uint8_t buf[NP_ILVIDEO_BUF_ROWS * NP_ILVIDEO_COLS];
  int buf_line, x, y, esc, cursor_state;
  bool auto_crlf, cursor_show;
  unsigned long bytes_in, clears;
} np_hpil_ilvideo;
void np_hpil_ilvideo_init(np_hpil_ilvideo *v);
/* One visible screen row as NUL-terminated text (row 0 = top line). */
void np_hpil_ilvideo_row(const np_hpil_ilvideo *v, int row,
                         char out[NP_ILVIDEO_COLS + 1]);

/* ILDoslink: binary import (in file) / export (out file). ClearDevice
   closes the export and rewinds the import, exactly like the reference. */
typedef struct {
  np_hpil_ildev dev;
  uint8_t out[4096];
  size_t out_len;
  const uint8_t *in;
  size_t in_len, in_pos;
  bool out_open, in_open;
  unsigned long bytes_out, bytes_in;
} np_hpil_ildoslink;
void np_hpil_ildoslink_init(np_hpil_ildoslink *d, const uint8_t *in,
                            size_t in_len);

/* The two devices in one loop node, video before doslink (ILPer order). */
typedef struct {
  np_hpil_ilvideo video;
  np_hpil_ildoslink doslink;
  unsigned long frames;
  FILE *log;                   /* optional frame log (one line per frame) */
} np_hpil_loop;
void np_hpil_loop_init(np_hpil_loop *l, const uint8_t *doslink_in,
                       size_t doslink_in_len);
uint16_t np_hpil_loop_frame(np_hpil_loop *l, uint16_t frame);
#endif
