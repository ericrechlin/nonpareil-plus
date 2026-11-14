/* SPDX-License-Identifier: GPL-2.0-or-later */
/* Test-only HP-IL mass-storage peer: an HP9114B-style LIF disc drive that
   processes one HP-IL frame at a time and returns the frame to forward.
   Behaviour follows the ILPER drive (J-F Garnier, Christoph Giesselink) as
   carried by pyILPER pildrive.py/pildevbase.py (Joachim Siebold,
   GPL-2.0-or-later); see doc/native/v41-hpil-mass-storage.md. */
#ifndef NP_TEST_HPIL_DISC_H
#define NP_TEST_HPIL_DISC_H
#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>
#include <stdio.h>

typedef struct {
  /* HP-IL interface state */
  uint8_t aid, defaddr, addr, addr2nd, ilstate, status;
  char did[16];
  uint16_t talker_frame;
  int ptsdi, ptssi;
  /* drive state */
  int devl, devt, oc, pe, pe0, flpwr, ptout;
  bool fpt;
  uint32_t tracks, surfaces, blocks, sectors;
  uint8_t lif[12], buf0[256], buf1[256];
  uint8_t *image;              /* sectors * 256 bytes, owned by the caller */
  bool fix_header;             /* ILPER/pyILPER record-0 fixes for HP-41 media */
  /* statistics for tests */
  unsigned long frames, ddl[32], ddt[32], sector_reads, sector_writes, formats;
  unsigned header_fixes;       /* bit 0 size, 1 version, 2 label, 3 dir length */
  uint8_t header_as_sent[256]; /* last record 0 exactly as the controller sent it */
  bool header_seen;
  FILE *log;                   /* optional frame log (one line per frame) */
} np_hpil_disc;

/* HP9114B: 77 tracks, 2 surfaces, 16 blocks (2464 sectors). */
void np_hpil_disc_init(np_hpil_disc *d, uint8_t *image, uint32_t tracks,
                       uint32_t surfaces, uint32_t blocks);
/* Processes the frame arriving from the loop; returns the frame to send on. */
uint16_t np_hpil_disc_frame(np_hpil_disc *d, uint16_t frame);
/* ILPer mnemonic of an 11-bit frame ("CMD"/"LAD 01"/"DDL 07"/"DAB 41"...). */
void np_hpil_mnemonic(uint16_t frame, char out[16]);
#endif
