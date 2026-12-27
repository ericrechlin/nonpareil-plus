/* SPDX-License-Identifier: GPL-2.0-or-later
 *
 * The HP-75C's HP-IL drives and DOSLINK: a C port of ILPer 2.43
 * (https://hp.giesselink.com/HPIL/ilper2.43.zip, SHA-256
 * 91bfdc020f3c790812ee0802f894df10a0581502b45efb9ae6b6864c43a73b01):
 *   - src/IldevBase.cpp, the HP-IL device (CIldevBase),
 *     Copyright (c) 2008-2020 J-F Garnier & Christoph Giesselink;
 *   - src/Ildrive.cpp, the LIF drive (CIldrive),
 *     Copyright (c) 2008-2015 J-F Garnier, Visual C++ version by Christoph
 *     Giesselink 2020;
 *   - src/DosLinkDev.cpp, DOSLINK (CDosLinkDev),
 *     Copyright (c) 2008-2015 J-F Garnier, Visual C++ version by Christoph
 *     Giesselink 2016.
 * ILPer is distributed under the GNU General Public License, version 2 or
 * later (its COPYING.txt is the GPL version 2). Port for Nonpareil+ 2026,
 * the Nonpareil+ authors, under the same license.
 *
 * Each C++ class is a struct and each method a function with the method's
 * name in its comment, so the port can be compared with ILPer line by line.
 * The adaptations are listed in hp75_ilper.c.
 */
#ifndef HP75_ILPER_H
#define HP75_ILPER_H

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>
#include <stdio.h>

typedef enum { HP75_ILPER_DRIVE = 1, HP75_ILPER_DOSLINK = 2 } hp75_ilper_kind;

typedef struct {
  hp75_ilper_kind kind;
  /* CIldevBase */
  uint8_t aid;           /* m_byAID: Accessory ID */
  uint8_t defaddr;       /* m_byDEFADDR: default address after AAU */
  char did[16];          /* m_strDID: Device ID */
  uint16_t status;       /* m_wStatus: HP-IL status */
  uint8_t addr;          /* m_byAddr: primary address, bit 7 = taken */
  uint8_t addr2nd;       /* m_byAddr2nd: secondary address */
  uint8_t fstate;        /* m_byFstate: the state machine's flags */
  uint8_t ptsdi;         /* m_byPtsdi: output pointer for the device ID */
  uint8_t ptssi;         /* m_byPtssi: output pointer for the status */
  bool auto_ext_addr;    /* m_bAutoExtAddr (off, as ILPer's default) */
  uint16_t talker_frame; /* m_wTalkerFrame: last talker frame */
  /* CIldrive */
  char path[1024];       /* m_lpszHdiscfile: the image ("" = no medium) */
  bool valid_filename;   /* m_bValidFilename */
  bool read_only;        /* the image is write protected (an adaptation) */
  uint8_t devl, devt;    /* m_byDevl, m_byDevt: DDL and DDT */
  int32_t oc;            /* m_lOc: byte pointer */
  uint16_t pe, pe0;      /* m_wPe, m_wPe0: record pointer */
  bool fpt;              /* m_bFpt: flag pointer */
  uint8_t flpwr;         /* m_byFlpwr: flag partial write */
  uint8_t ptout;         /* m_byPtout: pointer out */
  uint8_t lif[12];       /* m_byLif: tracks, sides, sectors/track (big-endian) */
  uint16_t nbe;          /* m_wNbe: number of 256-byte sectors */
  uint8_t lif_default[12]; /* the medium without a LIF header (an adaptation) */
  bool lost;             /* another medium in the middle of a command (an adaptation) */
  bool used;             /* a frame came while the device was addressed; whoever looks clears it */
  uint32_t medium;       /* the medium a restored state was saved with, 0: unknown */
  bool saved_idle;       /* the state says the drive was idle, even if a program was running */
  bool may_have_written; /* write data since the last prompt, or an older state that cannot tell */
  uint8_t buf0[256], buf1[256];
  /* CDosLinkDev */
  char in_path[1024], out_path[1024]; /* m_strInFile, m_strOutFile */
  FILE *fpcin, *fpcout;
  uint32_t output_size, output_sum;
  bool resume_output;
  bool output_error; /* pending warning for the host, independent of SST */
} hp75_ilper;

/* CIldrive::CIldrive: a drive with this Device ID, its medium tracks x
   sides x sectors (SetPhysicalParameters), for an image without a LIF
   header, and no medium. */
void hp75_ilper_drive_init(hp75_ilper *d, const char *did, unsigned tracks,
                           unsigned sides, unsigned sectors);
/* CIldrive::SetHdisc: a new medium; path "" or NULL takes it out. A LIF
   image's own size (its header's tracks, sides and sectors) becomes the
   medium's. busy: the calculator is in the middle of a command. It may hold
   a record of the medium before, so the drive answers with status 25 and
   writes nothing until hp75_ilper_rest. */
void hp75_ilper_set_hdisc(hp75_ilper *d, const char *path, bool read_only, bool busy);
/* Reapplying device settings preserves a transfer unless the path, write
   protection or medium geometry changed (New can replace the same file). */
void hp75_ilper_update_hdisc(hp75_ilper *d, const char *path, bool read_only, bool busy);
/* The calculator is back at its prompt: the drive takes the medium put in. */
void hp75_ilper_rest(hp75_ilper *d);
/* The medium of a drive whose state was just restored (a state does not name
   the image). A transfer that was under way goes on when the medium is the
   one the state was saved with, as it was then; otherwise it is a new one. */
void hp75_ilper_medium_back(hp75_ilper *d, const char *path, bool read_only, bool busy);
bool hp75_ilper_write_interrupted(const hp75_ilper *d, const hp75_ilper *other);
/* CDosLinkDev::CDosLinkDev */
void hp75_ilper_doslink_init(hp75_ilper *d);
/* CDosLinkDev::SetInFile and SetOutFile; NULL or "" for none */
void hp75_ilper_set_in_file(hp75_ilper *d, const char *path);
void hp75_ilper_set_out_file(hp75_ilper *d, const char *path);
/* Take DOSLINK off the loop without forgetting the output already sent. */
void hp75_ilper_doslink_pause(hp75_ilper *d);
/* ClearDevice: DOSLINK closes its files (ILPer's "C" button) */
void hp75_ilper_clear(hp75_ilper *d);
/* CIldevBase::Device: a frame through the device, and the one it passes on */
int hp75_ilper_frame(hp75_ilper *d, int frame);

/* The device's HP-IL and drive state, for the calculator's state file. */
#define HP75_ILPER_STATE_BYTES (4 + 24 + 512)
void hp75_ilper_save(const hp75_ilper *d, uint8_t out[HP75_ILPER_STATE_BYTES], bool idle, bool pending);
/* false (and nothing changed) when the bytes are not this kind's */
bool hp75_ilper_load(hp75_ilper *d, const uint8_t in[HP75_ILPER_STATE_BYTES]);

#endif
