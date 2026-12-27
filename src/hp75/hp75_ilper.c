/* SPDX-License-Identifier: GPL-2.0-or-later
 *
 * The HP-75C's HP-IL drives and DOSLINK, ported from ILPer 2.43:
 *   IldevBase.cpp  ILPER 2.41 for Windows
 *                  Copyright (c) 2008-2020  J-F Garnier & Christoph Giesselink
 *   Ildrive.cpp    ILPER 2.4 for Windows
 *                  Copyright (c) 2008-2015  J-F Garnier
 *                  Visual C++ version by Christoph Giesselink 2020
 *   DosLinkDev.cpp ILPER 2.11 for Windows
 *                  Copyright (c) 2008-2015  J-F Garnier
 *                  Visual C++ version by Christoph Giesselink 2016
 * (the archive's headers, as each file has them). ILPer is free software
 * under the GNU General Public License, version 2 or later. Port for
 * Nonpareil+ 2026, the Nonpareil+ authors; see hp75_ilper.h.
 *
 * The frame handling is ILPer's, method for method. What changed:
 *   - C structs for the classes, and stdio for MFC's CFile; the critical
 *     sections are not needed, because the simulator's thread is stopped
 *     while a frontend changes a medium or a file.
 *   - A drive can be write protected: writing and formatting then give
 *     status 29 (ILPer's "write protect", as for a file it cannot open).
 *   - When a medium goes in, a LIF volume's header gives the medium's size
 *     (DDT 6 and DDT 7), as in Emu71+; ILPer sets the size in its settings.
 *   - A medium put in in the middle of a command (the calculator has the
 *     record pointer, or a directory record, of the one before): status 25 and
 *     nothing is written until the calculator is back at its prompt. ILPer
 *     goes on at record 0, over the header and the directory.
 *   - DOSLINK flushes each byte it writes, so the output file can be read
 *     while the device keeps it open.
 */

#include "hp75_ilper.h"

#include <string.h>

/* ------------------------------------------------------------------ */
/* CIldevBase                                                         */
/* ------------------------------------------------------------------ */

static void base_init(hp75_ilper *d, hp75_ilper_kind kind)
{
  memset(d, 0, sizeof *d);
  d->kind = kind;
  d->defaddr = 31;
}

/* CIldrive::OutData, CDosLinkDev::OutData */
static uint16_t out_data(hp75_ilper *d, uint16_t frame);
/* CIldrive::InData, CDosLinkDev::InData */
static void in_data(hp75_ilper *d, uint16_t frame);
/* CIldrive::ClearDevice, CDosLinkDev::ClearDevice */
static void clear_device(hp75_ilper *d);
/* CIldrive::ClassCmdExt (DOSLINK has none) */
static uint16_t class_cmd_ext(hp75_ilper *d, uint16_t frame);

/* CIldevBase::GetILStatus: one byte */
static uint8_t get_il_status(hp75_ilper *d)
{
  if (d->lost)
    d->status = 25; /* record number error, whatever came after it */
  return 1;
}

/* CIldevBase::class_doe */
static uint16_t class_doe(hp75_ilper *d, uint16_t frame)
{
  if ((d->fstate & 0xC0) == 0x40) { /* addressed talker */
    uint16_t talker_error = 0;      /* no talker error */
    if ((d->fstate & 0x03) != 0) {  /* active talker */
      /* compare last talker frame with actual frame without SRQ bit */
      talker_error = (uint16_t)((frame & 0x6FF) != (d->talker_frame & 0x6FF));
      /* data (SDA), status (SST) or accessory ID (SDI) */
      if (!talker_error && (d->fstate & 0x02) != 0) {
        uint16_t srq_bit = frame & 0x100; /* actual SRQ state */
        /* status (SST) or accessory ID (SDI) */
        if ((d->fstate & 0x01) != 0) {
          /* 0x43: active talker (multiple byte status) */
          if (d->ptssi > 0) { /* SST */
            if (--d->ptssi > 0)
              frame = (d->status >> ((d->ptssi - 1) * 8)) & 0xFF;
          }
          if (d->ptsdi > 0) { /* SDI */
            frame = (uint8_t)d->did[d->ptsdi++];
            if (frame == 0) /* end of string */
              d->ptsdi = 0;
          }
          if (d->ptssi == 0 && d->ptsdi == 0)
            frame = 0x540; /* EOT for SST and SDI */
        } else /* 0x42: active talker (data) */
          frame = out_data(d, frame); /* SDA */
        frame |= srq_bit; /* restore SRQ bit */
      } else /* 0x41: active talker (single byte status) */
        frame = 0x540; /* end of SAI, NRD or talker error: EOT */
    }
    if (frame == 0x540) {          /* EOT type */
      frame += talker_error;       /* check for error and set ETO/ETE frame */
      d->fstate &= (uint8_t)~0x03; /* delete active talker */
    }
    d->talker_frame = frame; /* last talker frame */
  }
  if ((d->fstate & 0xC0) == 0x80) /* listener */
    in_data(d, frame);
  return frame;
}

/* CIldevBase::class_cmd */
static uint16_t class_cmd(hp75_ilper *d, uint16_t frame)
{
  uint16_t n = frame & 0xFF;
  switch (n >> 5) {
  case 0:
    switch (n) {
    case 4: /* SDC */
      if ((d->fstate & 0x80) != 0) /* listener */
        clear_device(d);
      break;
    case 20: /* DCL */
      clear_device(d);
      break;
    }
    break;
  case 1: /* LAD */
    n &= 31;
    if (n == 31) { /* UNL */
      if ((d->fstate & 0xA0) != 0) /* listener */
        d->fstate &= 0x50;
    } else if ((d->fstate & 0x80) == 0 && n == (d->addr & 31)) {
      /* else, if MLA go to listen state */
      d->fstate = (d->addr2nd & 0x80) == 0 ? 0x80 /* addressed listen */
                                           : 0x20; /* in secondary address mode */
    }
    break;
  case 2: /* TAD */
    n &= 31;
    if (n == (d->addr & 31)) {
      /* if MTA go to talker state */
      d->fstate = (d->addr2nd & 0x80) == 0 ? 0x40 /* addressed talker */
                                           : 0x10; /* in secondary address mode */
    } else if ((d->fstate & 0x50) != 0) /* UNT: if talker, go to idle state */
      d->fstate &= 0xA0;
    break;
  case 3: /* SAD */
    if ((d->fstate & 0x30) != 0) { /* LAD or TAD address matched */
      n &= 31;
      if (n == (d->addr2nd & 31)) /* secondary address match */
        d->fstate = (uint8_t)(d->fstate << 2); /* addressed listen/talker */
      else
        d->fstate = 0; /* no match, go to idle state */
    }
    /* ClassCmdSadExt: none */
    break;
  case 4:
    n &= 31;
    switch (n) {
    case 16: /* IFC */
      d->fstate = 0;
      break;
    case 26: /* AAU */
      d->addr = d->defaddr;
      d->addr2nd = 0;
      break;
    }
    break;
  default:
    frame = class_cmd_ext(d, frame); /* extra commands */
  }
  return frame;
}

/* CIldevBase::class_rdy */
static uint16_t class_rdy(hp75_ilper *d, uint16_t frame)
{
  uint16_t n = frame & 0xFF;
  if (n <= 127) {
    /* SOT */
    if ((d->fstate & 0xC0) == 0x40) { /* addressed as talker */
      if (n == 66) {                  /* NRD */
        d->ptsdi = 0;                 /* abort transfer */
        d->ptssi = 0;
        d->fstate = 0x41; /* (single byte status) for EOT */
      } else if (n == 96) { /* SDA */
        frame = out_data(d, frame);
        if (frame != 0x560) { /* not SDA, received data */
          d->fstate = 0x42;   /* active talker (data) */
          d->talker_frame = frame;
        }
      } else if (n == 97) { /* SST */
        /* update IL status and return no. of status bytes */
        d->ptssi = get_il_status(d);
        if (d->ptssi > 0) { /* response to status request */
          frame = (d->status >> ((d->ptssi - 1) * 8)) & 0xFF;
          d->fstate = 0x43; /* active talker (multiple byte status) */
          d->talker_frame = frame;
        }
      } else if (n == 98) { /* SDI */
        if (d->did[0]) {    /* have a Device ID */
          frame = (uint8_t)d->did[0];
          d->ptsdi = 1;
          d->fstate = 0x43; /* active talker (multiple byte status) */
          d->talker_frame = frame;
        }
      } else if (n == 99) { /* SAI */
        frame = d->aid;
        d->fstate = 0x41; /* active talker (single byte status) */
        d->talker_frame = frame;
      }
    }
  } else if (n < 0x80 + 31) { /* AAD */
    /* if not already an assigned address, take it */
    if ((d->addr & 0x80) == 0 && d->addr2nd == 0) {
      d->addr = (uint8_t)n;
      frame++;
    }
  } else if (d->auto_ext_addr && n >= 0xA0 && n < 0xA0 + 31) { /* AEP */
    if ((d->addr & 0x80) == 0 && (d->addr2nd & 0x80) != 0)
      d->addr = (uint8_t)(n & 0x9F);
  } else if (d->auto_ext_addr && n >= 0xC0 && n < 0xC0 + 31) { /* AES */
    if ((d->addr & 0x80) == 0) {
      d->addr2nd = (uint8_t)(n & 0x9F);
      frame++;
    }
  }
  return frame;
}

/* CIldevBase::Device */
int hp75_ilper_frame(hp75_ilper *d, int frame)
{
  uint16_t f = (uint16_t)frame;
  if ((f & 0x700) != 0x600 && (d->fstate & 0xC0) != 0) /* not IDY */
    d->used = true;
  if ((f & 0x400) == 0) f = class_doe(d, f);           /* DOE */
  else if ((f & 0x700) == 0x400) f = class_cmd(d, f);  /* CMD */
  else if ((f & 0x700) == 0x500) f = class_rdy(d, f);  /* RDY */
  return f;
}

/* ------------------------------------------------------------------ */
/* CIldrive                                                           */
/* ------------------------------------------------------------------ */

/* CIldrive::SetDWORD, GetDWORD: big endian */
static void set_dword(uint8_t *p, uint32_t v)
{
  p[3] = (uint8_t)(v >> 0);
  p[2] = (uint8_t)(v >> 8);
  p[1] = (uint8_t)(v >> 16);
  p[0] = (uint8_t)(v >> 24);
}
static uint32_t get_dword(const uint8_t *p)
{
  return (uint32_t)p[0] << 24 | (uint32_t)p[1] << 16 | (uint32_t)p[2] << 8 | p[3];
}

/* CIldrive::SetPhysicalParameters */
static void set_physical_parameters(hp75_ilper *d, uint32_t tracks, uint32_t sides,
                                    uint32_t sectors)
{
  set_dword(&d->lif[0], tracks);
  set_dword(&d->lif[4], sides);
  set_dword(&d->lif[8], sectors);
  d->nbe = (uint16_t)(tracks * sides * sectors); /* number of 256-byte sectors */
}

/* CIldrive::FixLifHeader: a header written by an HP-82160A or an HP-82401A
   rev 1A module */
static void fix_lif_header(hp75_ilper *d)
{
  uint8_t *b = d->buf0;
  if (b[0x00] != 0x80 || b[0x01] != 0x00) /* LIF identifier */
    return;
  bool zero = true;
  for (int i = 0x14; i < 0x16; i++) zero = zero && b[i] == 0;  /* LIF version */
  for (int i = 0x18; i < 0x24; i++) zero = zero && b[i] == 0;  /* tracks, sides, sectors */
  if (zero) {
    /* formatted with an HP-82160A module */
    b[0x15] = 0x01; /* LIF version 1 */
    memcpy(&b[0x18], d->lif, sizeof d->lif);
  } else if (b[0x14] == 0x00 && b[0x15] == 0x01) { /* LIF version 1 */
    /* check for wrong numbers inside physical medium attributes */
    uint32_t wrong = ((uint32_t)(uint16_t)(d->nbe - 1) << 16) | (uint16_t)(d->nbe - 1);
    bool equal = true;
    for (int i = 0x18; equal && i < 0x24; i += 4)
      equal = get_dword(&b[i]) == wrong;
    if (equal) { /* an HP-82401A rev 1A module */
      if ((b[0x12] & 0x40) != 0) /* default directory size */
        b[0x12] &= (uint8_t)~0x40; /* fix length of directory in blocks */
      memcpy(&b[0x18], d->lif, sizeof d->lif);
    }
  }
}

/* CIldrive::CheckFilename: the path names a file */
static bool check_filename(const char *path)
{
  const char *name = path;
  for (const char *p = path; *p; p++)
    if (*p == '/' || *p == '\\' || *p == ':')
      name = p + 1;
  return *name != 0;
}

/* CIldrive::rrec: read one sector pe (256 bytes) into buf0 */
static void rrec(hp75_ilper *d)
{
  if (d->lost) {
    memset(d->buf0, 0xFF, sizeof d->buf0);
    d->status = 25; /* record number error */
    return;
  }
  FILE *f = d->valid_filename ? fopen(d->path, "rb") : NULL;
  if (f) {
    bool seek = fseek(f, (long)d->pe * 256, SEEK_SET) == 0;
    size_t count = seek ? fread(d->buf0, 1, sizeof d->buf0, f) : 0;
    /* A compact LIF image may omit padding even within its last sector. */
    memset(d->buf0 + count, 0xFF, sizeof d->buf0 - count);
    d->status = !seek || ferror(f) ? 25 : 0;
    fclose(f);
  } else
    d->status = d->valid_filename ? 24 /* blank, a foreign or unformatted medium */
                                  : 20; /* no media */
}

/* CIldrive::wrec: write buf0 to one sector pe (256 bytes) */
static void wrec(hp75_ilper *d)
{
  d->may_have_written = true; /* includes DDL8, which writes the buffer directly */
  if (d->lost) {
    d->status = 25; /* record number error */
    return;
  }
  if (d->pe == 0) /* LIF header record */
    fix_lif_header(d);
  FILE *f = d->valid_filename && !d->read_only ? fopen(d->path, "r+b") : NULL;
  if (f) {
    if (fseek(f, (long)d->pe * 256, SEEK_SET) == 0 &&
        fwrite(d->buf0, 1, sizeof d->buf0, f) == sizeof d->buf0)
      d->status = 0; /* writing successful, clear disk status */
    else
      d->status = 25; /* record number error */
    if (fclose(f) != 0)
      d->status = 25;
  } else
    d->status = 29; /* write protect */
}

/* CIldrive::format_disc: "format" a LIF image file */
static void format_disc(hp75_ilper *d)
{
  if (d->lost)
    return;
  d->status = 0;
  FILE *f = d->valid_filename && !d->read_only ? fopen(d->path, "wb") : NULL;
  if (f) {
    uint8_t buf[256];
    memset(buf, 0xFF, sizeof buf); /* fill sector */
    for (int i = 0; i < 128; ++i)
      if (fwrite(buf, 1, 256, f) != 256)
        d->status = 25; /* record number error */
    if (fclose(f) != 0)
      d->status = 25;
  } else
    d->status = d->valid_filename ? 29  /* write protect */
                                  : 20; /* no media */
}

/* CIldrive::LastSectorNo: read last sector no. from LIF header */
static uint16_t last_sector_no(hp75_ilper *d)
{
  uint32_t last = (uint32_t)d->nbe - 1; /* last sector no. of selected medium */
  FILE *f = d->valid_filename ? fopen(d->path, "rb") : NULL;
  if (f) {
    uint8_t data[0x24];
    d->status = 0;
    if (fread(data, 1, sizeof data, f) == sizeof data) {
      /* BIOS Parameter Block ([00] jmp, [02] nop) */
      if (data[0x00] == 0xEB && data[0x02] == 0x90)
        last = 0xFFFF; /* no sector limitation */
      else if (data[0x00] == 0x80 && data[0x01] == 0x00) { /* LIF identifier */
        /* default last sector no. for 80 tracks, 2 sides, 16 sect/track disc */
        last = 80 * 2 * 16 - 1;
        if (data[0x14] == 0x00 && data[0x15] == 0x01) { /* LIF version 1 */
          uint64_t sectors = 1;
          for (int i = 0x18; i < 0x24; i += 4) /* tracks, sides, sectors/track */
            sectors *= get_dword(&data[i]);
          if (sectors > 0 && sectors <= 0x10000)
            last = (uint32_t)sectors - 1; /* valid sector information */
          else
            d->status = 28; /* size error */
        }
      }
    }
    fclose(f);
  } else
    d->status = d->valid_filename ? 24 : 20;
  return (uint16_t)last;
}

/* CIldrive::copybuf: copy buffer 0 to buffer 1 */
static void copybuf(hp75_ilper *d)
{
  d->oc = 0;
  memcpy(d->buf1, d->buf0, sizeof d->buf1);
}

/* CIldrive::exchbuf: exchange buffers 0 and 1 */
static void exchbuf(hp75_ilper *d)
{
  uint8_t t[256];
  d->oc = 0;
  memcpy(t, d->buf1, sizeof t);
  memcpy(d->buf1, d->buf0, sizeof t);
  memcpy(d->buf0, t, sizeof t);
}

/* CIldrive::InData: receive data to disc according to DDL cmd */
static void drive_in_data(hp75_ilper *d, uint16_t frame)
{
  switch (d->devl) {
  case 0:
  case 2:
  case 6:
    d->may_have_written = true; /* even before the first full record */
    d->buf0[d->oc] = frame & 255;
    d->oc++;
    if (d->oc > 255) {
      d->oc = 0;
      wrec(d);
      d->pe++;
      if (d->flpwr != 0)
        rrec(d);
    } else if ((frame & 0x200) != 0) { /* END */
      wrec(d);
      if (d->flpwr == 0) d->pe++;
    }
    break;
  case 1:
    d->buf1[d->oc] = frame & 255;
    d->oc++;
    if (d->oc > 255)
      d->oc = 0;
    break;
  case 3:
    d->oc = frame & 255;
    break;
  case 4:
    frame &= 255;
    if (d->fpt) {
      d->pe0 = (uint16_t)((d->pe0 & 0xFF00) | frame);
      if (d->pe0 <= last_sector_no(d))
        d->pe = d->pe0;
      else
        d->status = 28; /* size error */
      d->fpt = false;
    } else {
      d->pe0 = (uint16_t)((d->pe0 & 255) | (frame << 8));
      d->fpt = true;
    }
    break;
  }
}

/* CIldrive::OutData: send data from disc according to DDT cmd */
static uint16_t drive_out_data(hp75_ilper *d, uint16_t frame)
{
  if (frame == 0x560) /* initial SDA */
    d->ptout = 0;
  switch (d->devt) {
  case 0:
  case 2:
    frame = d->buf0[d->oc];
    d->oc++;
    if (d->oc > 255) {
      d->oc = 0;
      rrec(d);
      d->pe++;
    }
    break;
  case 1:
    frame = d->buf1[d->oc];
    d->oc++;
    if (d->oc > 255) {
      d->oc = 0;
      d->devt = 15; /* send EOT on the next SDA */
    }
    break;
  case 3:
    switch (d->ptout) {
    case 0: frame = d->pe >> 8; d->ptout++; break;
    case 1: frame = d->pe & 255; d->ptout++; break;
    case 2: frame = (uint16_t)(d->oc & 255); d->ptout++; break;
    default: frame = 0x540; break; /* EOT */
    }
    break;
  case 6:
    if (d->ptout < 12)
      frame = d->lif[d->ptout++];
    else
      frame = 0x540; /* EOT */
    break;
  case 7:
    switch (d->ptout) {
    case 0: frame = (uint16_t)((d->nbe - 1) >> 8) & 255; d->ptout++; break;
    case 1: frame = (uint16_t)(d->nbe - 1) & 255; d->ptout++; break;
    default: frame = 0x540; /* EOT */
    }
    break;
  default:
    frame = 0x540; /* EOT */
  }
  return frame;
}

/* CIldrive::ClearDevice: clear drive, reset internal pointers */
static void drive_clear_device(hp75_ilper *d)
{
  d->fpt = false; /* reset DDL4 partial sequence */
  d->pe = 0;      /* record pointer = 0 */
  d->oc = 0;      /* byte pointer = 0 */
  memset(d->buf0, 0xFF, sizeof d->buf0); /* invalidate sector buffers */
  memset(d->buf1, 0xFF, sizeof d->buf1);
}

/* CIldrive::ClassCmdExt: the DDL and DDT commands */
static uint16_t class_cmd_ext(hp75_ilper *d, uint16_t frame)
{
  uint16_t n = frame & 0xFF;
  if (d->kind != HP75_ILPER_DRIVE)
    return frame;
  switch (n >> 5) {
  case 5: /* DDL */
    n &= 31;
    if ((d->fstate & 0xC0) == 0x80) {
      d->devl = (uint8_t)n;
      switch (n) {
      case 1: d->flpwr = 0; break;
      case 2: d->oc = 0; d->flpwr = 0; break;
      case 4: d->flpwr = 0; d->fpt = false; break;
      case 5: format_disc(d); break;
      case 6: d->flpwr = 0x80; rrec(d); break;
      case 7: d->fpt = false; d->pe = 0; d->oc = 0; break;
      case 8: wrec(d); if (d->flpwr == 0) d->pe++; break;
      case 9: copybuf(d); break;
      case 10: exchbuf(d); break;
      }
    }
    break;
  case 6: /* DDT */
    n &= 31;
    if ((d->fstate & 0x40) == 0x40) {
      d->devt = (uint8_t)n;
      switch (n) {
      case 0: d->flpwr = 0; break;
      case 2: rrec(d); d->oc = 0; d->flpwr = 0; d->pe++; break;
      case 4: exchbuf(d); break;
      }
    }
    break;
  }
  return frame;
}

static void set_image(hp75_ilper *d, const char *path, bool read_only);

/* CIldrive::CIldrive */
void hp75_ilper_drive_init(hp75_ilper *d, const char *did, unsigned tracks,
                           unsigned sides, unsigned sectors)
{
  base_init(d, HP75_ILPER_DRIVE);
  d->aid = 16;    /* Accessory ID = mass storage */
  d->defaddr = 2; /* default address after AAU */
  snprintf(d->did, sizeof d->did, "%s", did ? did : "");
  set_physical_parameters(d, tracks, sides, sectors);
  memcpy(d->lif_default, d->lif, sizeof d->lif);
  hp75_ilper_set_hdisc(d, NULL, false, false);
}

static void medium_changed(hp75_ilper *d, bool busy)
{
  drive_clear_device(d); /* clear drive, reset internal pointers */
  d->status = 0;         /* clear disk status to remove no media error */
  d->lost = busy && d->valid_filename;
}

/* CIldrive::SetHdisc: set new file name for disk change */
void hp75_ilper_set_hdisc(hp75_ilper *d, const char *path, bool read_only, bool busy)
{
  set_image(d, path, read_only);
  medium_changed(d, busy);
}

void hp75_ilper_update_hdisc(hp75_ilper *d, const char *path, bool read_only, bool busy)
{
  bool changed = d->read_only != read_only || strcmp(d->path, path ? path : "");
  uint8_t previous[sizeof d->lif];
  memcpy(previous, d->lif, sizeof previous);
  set_image(d, path, read_only);
  if (changed || memcmp(previous, d->lif, sizeof previous))
    medium_changed(d, busy);
}

void hp75_ilper_rest(hp75_ilper *d)
{
  d->may_have_written = false;
  if (!d->lost)
    return;
  drive_clear_device(d);
  d->status = 0;
  d->lost = false;
}

/* A sum over one sector of the image, going on from sum. */
static uint32_t sector_sum(FILE *f, uint32_t record, uint32_t sum)
{
  uint8_t b[256];
  size_t n = fseek(f, (long)record * 256, SEEK_SET) == 0 ? fread(b, 1, sizeof b, f) : 0;
  for (size_t i = 0; i < n; i++)
    sum = (sum ^ b[i]) * 0x01000193u;
  return (sum ^ (uint32_t)n) * 0x01000193u;
}

/* What tells the medium and its contents apart at this point of a transfer:
   the header, the directory, and the records at the record pointer, the last
   one written among them. 0: no medium, or no record pointer on it. */
static uint32_t medium_sum(const hp75_ilper *d)
{
  FILE *f = d->valid_filename && !d->lost ? fopen(d->path, "rb") : NULL;
  if (!f)
    return 0;
  uint8_t h[0x14] = {0};
  uint32_t sum = 0x811C9DC5u, first = 0, count = 0;
  if (fread(h, 1, sizeof h, f) == sizeof h && h[0] == 0x80 && h[1] == 0x00) {
    first = get_dword(&h[0x08]);  /* directory start and length, in records */
    count = get_dword(&h[0x10]);
    if (first > 0xFFFF) count = 0;
    if (count > 256) count = 256;
  }
  sum = sector_sum(f, 0, sum);
  for (uint32_t i = 0; i < count; i++)
    sum = sector_sum(f, first + i, sum);
  for (int i = -1; i <= 1; i++)
    if ((int)d->pe + i > 0)
      sum = sector_sum(f, (uint32_t)((int)d->pe + i), sum);
  fclose(f);
  return sum ? sum : 1;
}

void hp75_ilper_medium_back(hp75_ilper *d, const char *path, bool read_only, bool busy)
{
  const uint32_t medium = d->medium;
  set_image(d, path, read_only);
  if (medium == 0 || medium_sum(d) != medium)
    hp75_ilper_set_hdisc(d, path, read_only, busy);
}

bool hp75_ilper_write_interrupted(const hp75_ilper *d, const hp75_ilper *other)
{
  /* A drive-to-drive copy needs both media, even if just the source changed. */
  if ((!d->lost && !other->lost) || d->saved_idle || !d->valid_filename)
    return false;
  /* Setting the offset and reporting the position also happen on a read. */
  if (!d->may_have_written)
    return false;
  if ((d->fstate & 0xC0) == 0x80 && (d->devl == 0 || d->devl == 2 || d->devl == 6))
    return true;  /* the listener is receiving data for wrec (drive_in_data) */
  /* Between writing the directory and receiving file data the destination
     has set the offset and reported its position. It may be the talker
     itself, or be waiting for the source drive to finish talking. */
  return d->devl == 3 && d->devt == 3;
}

/* The image, and the medium's size. */
static void set_image(hp75_ilper *d, const char *path, bool read_only)
{
  snprintf(d->path, sizeof d->path, "%s", path ? path : "");
  d->read_only = read_only;
  d->valid_filename = check_filename(d->path); /* file name exists */
  /* the medium's size from its LIF header (an adaptation, see above) */
  set_physical_parameters(d, get_dword(&d->lif_default[0]), get_dword(&d->lif_default[4]),
                          get_dword(&d->lif_default[8]));
  FILE *f = d->valid_filename ? fopen(d->path, "rb") : NULL;
  if (f) {
    uint8_t h[0x24];
    if (fread(h, 1, sizeof h, f) == sizeof h && h[0] == 0x80 && h[1] == 0x00 &&
        h[0x14] == 0x00 && h[0x15] == 0x01) {
      uint32_t t = get_dword(&h[0x18]), s = get_dword(&h[0x1C]), b = get_dword(&h[0x20]);
      uint64_t n = (uint64_t)t * s * b;
      if (n >= 4 && n <= 0xFFFF)
        set_physical_parameters(d, t, s, b);
    }
    fclose(f);
  }
}

/* ------------------------------------------------------------------ */
/* CDosLinkDev                                                        */
/* ------------------------------------------------------------------ */

/* CDosLinkDev::CDosLinkDev */
void hp75_ilper_doslink_init(hp75_ilper *d)
{
  base_init(d, HP75_ILPER_DOSLINK);
  d->aid = 78;     /* Accessory ID = general interface */
  d->defaddr = 29; /* default address after AAU */
  snprintf(d->did, sizeof d->did, "DOSLINK");
}

/* Leave the host warning pending even if BASIC clears the device before
   the next display update. A new transfer starts with a clean status. */
static void doslink_close_output(hp75_ilper *d)
{
  if (d->fpcout)
    d->resume_output = true;
  if (d->fpcout && fclose(d->fpcout) != 0 && !d->status) {
    d->output_error = true;
    d->status = 29;
  } else
    d->status = 0;
  d->fpcout = NULL;
}

static void doslink_reset_output(hp75_ilper *d)
{
  d->resume_output = false;
  d->output_size = d->output_sum = 0;
}

/* CDosLinkDev::SetOutFile */
void hp75_ilper_set_out_file(hp75_ilper *d, const char *path)
{
  /* The host supplies the first path after loading the device. Choosing
     another file later starts a fresh transfer. */
  if (!d->resume_output || d->out_path[0]) {
    doslink_close_output(d);
    doslink_reset_output(d);
  }
  snprintf(d->out_path, sizeof d->out_path, "%s", path ? path : "");
}

/* CDosLinkDev::SetInFile */
void hp75_ilper_set_in_file(hp75_ilper *d, const char *path)
{
  if (d->fpcin != NULL) { /* close current infile */
    fclose(d->fpcin);
    d->fpcin = NULL;
  }
  snprintf(d->in_path, sizeof d->in_path, "%s", path ? path : "");
}

/* A file held by another window takes DOSLINK off the loop. Keep the
   output check for the next time the same file becomes available. */
void hp75_ilper_doslink_pause(hp75_ilper *d)
{
  if (d->fpcin != NULL) {
    fclose(d->fpcin);
    d->fpcin = NULL;
  }
  doslink_close_output(d);
}

/* CDosLinkDev::ClearDevice: start the next transfer from the beginning. */
static void doslink_clear_device(hp75_ilper *d)
{
  hp75_ilper_doslink_pause(d);
  doslink_reset_output(d);
}

/* A saved calculator can be older than its file. Never replace or add to
   a different printout. In 1.0 the saved length was always zero. */
static FILE *doslink_resume(const hp75_ilper *d)
{
  FILE *f = fopen(d->out_path, d->output_size ? "r+b" : "a+b");
  if (!f) return NULL;
  long size;
  if (!fseek(f, 0, SEEK_END) && (size = ftell(f)) >= 0 && (unsigned long)size == d->output_size &&
      !fseek(f, 0, SEEK_SET)) {
    uint32_t sum = 0, count = 0;
    int ch;
    while (count < d->output_size && (ch = fgetc(f)) != EOF) {
      sum = (sum ^ (uint8_t)ch) * 0x01000193u;
      count++;
    }
    if (count == d->output_size && sum == d->output_sum && !fseek(f, 0, SEEK_END))
      return f;
  }
  fclose(f);
  return NULL;
}

/* CDosLinkDev::InData: write an incoming character to the DOS file */
static void doslink_in_data(hp75_ilper *d, uint16_t frame)
{
  if (d->status) /* never restart with just the tail of a failed transfer */
    return;
  if (!d->fpcout && d->out_path[0])
    d->fpcout = d->resume_output ? doslink_resume(d) : fopen(d->out_path, "wb");
  if (!d->fpcout || d->output_size == UINT32_MAX || fputc(frame & 255, d->fpcout) == EOF || fflush(d->fpcout) != 0) {
    d->status = 29; /* cannot write */
    d->output_error = true;
  } else {
    d->resume_output = false;
    d->output_size++;
    d->output_sum = (d->output_sum ^ (uint8_t)frame) * 0x01000193u;
  }
}

/* CDosLinkDev::OutData: a character read from the DOS file */
static uint16_t doslink_out_data(hp75_ilper *d, uint16_t frame)
{
  int data = EOF;
  if (d->fpcin == NULL && d->in_path[0])
    d->fpcin = fopen(d->in_path, "rb");
  if (d->fpcin != NULL)
    data = fgetc(d->fpcin);
  (void)frame;
  return data != EOF ? (uint16_t)data /* data frame */
                     : 0x540;         /* EOT */
}

/* ------------------------------------------------------------------ */
/* the virtual methods                                                */
/* ------------------------------------------------------------------ */

static uint16_t out_data(hp75_ilper *d, uint16_t frame)
{
  return d->kind == HP75_ILPER_DRIVE ? drive_out_data(d, frame) : doslink_out_data(d, frame);
}
static void in_data(hp75_ilper *d, uint16_t frame)
{
  if (d->kind == HP75_ILPER_DRIVE) drive_in_data(d, frame);
  else doslink_in_data(d, frame);
}
static void clear_device(hp75_ilper *d)
{
  if (d->kind == HP75_ILPER_DRIVE) drive_clear_device(d);
  else doslink_clear_device(d);
}
void hp75_ilper_clear(hp75_ilper *d)
{
  clear_device(d);
}

/* ------------------------------------------------------------------ */
/* state                                                              */
/* ------------------------------------------------------------------ */

void hp75_ilper_save(const hp75_ilper *d, uint8_t out[HP75_ILPER_STATE_BYTES], bool idle, bool pending)
{
  uint8_t *p = out;
  memset(out, 0, HP75_ILPER_STATE_BYTES);
  *p++ = 'I'; *p++ = 'P'; *p++ = 1; *p++ = (uint8_t)d->kind;
  *p++ = (uint8_t)(d->status >> 8); *p++ = (uint8_t)d->status;
  *p++ = d->addr; *p++ = d->addr2nd; *p++ = d->fstate; *p++ = d->ptsdi; *p++ = d->ptssi;
  *p++ = (uint8_t)(d->talker_frame >> 8); *p++ = (uint8_t)d->talker_frame;
  *p++ = d->devl; *p++ = d->devt; *p++ = (uint8_t)d->oc;
  *p++ = (uint8_t)(d->pe >> 8); *p++ = (uint8_t)d->pe;
  *p++ = (uint8_t)(d->pe0 >> 8); *p++ = (uint8_t)d->pe0;
  *p++ = d->fpt; *p++ = d->flpwr; *p++ = d->ptout;
  if (d->kind == HP75_ILPER_DRIVE) {   /* zero in version 1.0, which ignores these five bytes */
    set_dword(p, pending ? d->medium : medium_sum(d));
    /* 0 includes older states, 1 alone means idle. A read in progress (2)
       needs the same protection against a changed disc as a write. */
    if ((pending ? d->saved_idle : idle) && !d->lost && !d->used)
      p[4] = 1;
    else if (!d->may_have_written)
      p[4] = 2;
  }
  p = out + 4 + 24;
  if (d->kind == HP75_ILPER_DOSLINK) { /* DOSLINK has no sector buffers. */
    set_dword(p, d->output_size);
    set_dword(p + 4, d->output_sum);
    return;
  }
  memcpy(p, d->buf0, 256);
  memcpy(p + 256, d->buf1, 256);
}

bool hp75_ilper_load(hp75_ilper *d, const uint8_t in[HP75_ILPER_STATE_BYTES])
{
  if (in[0] != 'I' || in[1] != 'P' || in[2] != 1 || in[3] != (uint8_t)d->kind)
    return false;
  const uint8_t *p = in + 4;
  if (p[5] >= sizeof d->did || p[6] > 1) /* ptsdi indexes the Device ID, ptssi one byte */
    return false;
  d->status = (uint16_t)(p[0] << 8 | p[1]);
  d->addr = p[2]; d->addr2nd = p[3]; d->fstate = p[4]; d->ptsdi = p[5]; d->ptssi = p[6];
  d->talker_frame = (uint16_t)(p[7] << 8 | p[8]);
  d->devl = p[9]; d->devt = p[10]; d->oc = p[11];
  d->pe = (uint16_t)(p[12] << 8 | p[13]);
  d->pe0 = (uint16_t)(p[14] << 8 | p[15]);
  d->fpt = p[16] != 0; d->flpwr = p[17]; d->ptout = p[18];
  d->medium = get_dword(p + 19);
  d->saved_idle = p[23] == 1;
  d->may_have_written = !d->saved_idle && p[23] != 2;
  d->used = false;
  d->lost = false;
  memcpy(d->buf0, in + 4 + 24, 256);
  memcpy(d->buf1, in + 4 + 24 + 256, 256);
  if (d->kind == HP75_ILPER_DOSLINK) {
    doslink_clear_device(d);
    d->output_size = get_dword(d->buf0);
    d->output_sum = get_dword(d->buf0 + 4);
    d->resume_output = true;
  }
  return true;
}
