/* SPDX-License-Identifier: GPL-2.0-or-later */
/* Test-only HP9114B-style HP-IL LIF disc. The interface state machine and
   the drive's DDL/DDT command set follow ILPER as carried by pyILPER
   (pildevbase.py, pildrive.py; GPL-2.0-or-later). Differences: the image is
   an in-memory sector array of fixed size, and DDL 5 (format) fills that
   array with FF instead of truncating a file to 127 sectors. */
#include "hpil_disc.h"
#include <string.h>

static const char *const classes[8] = {"DAB", "DSR", "END", "ESR", "CMD", "RDY", "IDY", "ISR"};

void np_hpil_mnemonic(uint16_t frame, char out[16]) {
  static const char *const cmd0[32] = {
      "NUL", "GTL", 0, 0, "SDC", "PPD", 0, 0, "GET", 0, 0, 0, 0, 0, 0, "ELN",
      "NOP", "LLO", 0, 0, "DCL", "PPU", 0, 0, "EAR", 0, 0, 0, 0, 0, 0, 0};
  static const char *const cmd9[16] = {"IFC", 0, "REN", "NRE", 0, 0, 0, 0,
                                       0, 0, "AAU", "LPD", 0, 0, 0, 0};
  unsigned n = frame & 0xff;
  snprintf(out, 16, "%s %02X", classes[(frame >> 8) & 7], n);
  if ((frame & 0x700) == 0x400) {
    const char *name = NULL;
    switch (n / 32) {
    case 0: name = cmd0[n & 31]; break;
    case 1: if ((n & 31) == 31) name = "UNL"; else snprintf(out, 16, "LAD %02X", n & 31); break;
    case 2: if ((n & 31) == 31) name = "UNT"; else snprintf(out, 16, "TAD %02X", n & 31); break;
    case 3: snprintf(out, 16, "SAD %02X", n & 31); break;
    case 4: if ((n & 31) < 16) snprintf(out, 16, "PPE %02X", n & 31); else name = cmd9[n & 15]; break;
    case 5: snprintf(out, 16, "DDL %02X", n & 31); break;
    case 6: snprintf(out, 16, "DDT %02X", n & 31); break;
    default: break;
    }
    if (name) snprintf(out, 16, "%s", name);
  } else if ((frame & 0x700) == 0x500) {
    static const struct { unsigned n; const char *s; } rdy[] = {
        {0, "RFC"}, {64, "ETO"}, {65, "ETE"}, {66, "NRD"}, {96, "SDA"},
        {97, "SST"}, {98, "SDI"}, {99, "SAI"}, {100, "TCT"}};
    if (n < 128) {
      for (unsigned i = 0; i < sizeof rdy / sizeof rdy[0]; i++)
        if (rdy[i].n == n) snprintf(out, 16, "%s", rdy[i].s);
    } else {
      static const char *const groups[4] = {"AAD", "AEP", "AES", "AMP"};
      snprintf(out, 16, "%s %02X", groups[(n - 128) / 32], n & 31);
    }
  }
}

void np_hpil_disc_init(np_hpil_disc *d, uint8_t *image, uint32_t tracks,
                       uint32_t surfaces, uint32_t blocks) {
  memset(d, 0, sizeof *d);
  d->aid = 0x10;            /* mass storage */
  d->defaddr = 2;
  snprintf(d->did, sizeof d->did, "HP9114B");
  d->devl = d->devt = 31;
  d->image = image;
  d->tracks = tracks;
  d->surfaces = surfaces;
  d->blocks = blocks;
  d->sectors = tracks * surfaces * blocks;
  uint32_t v[3] = {tracks, surfaces, blocks};
  for (int i = 0; i < 3; i++)
    for (int b = 0; b < 4; b++)
      d->lif[i * 4 + b] = (uint8_t)(v[i] >> (24 - 8 * b));
  d->fix_header = true;
}

static void clear_device(np_hpil_disc *d) {
  d->fpt = false;
  d->pe = d->oc = 0;
  memset(d->buf0, 0, sizeof d->buf0);   /* the HP-41 uses buffer 1 as a directory cache */
  memset(d->buf1, 0, sizeof d->buf1);
}
static void read_sector(np_hpil_disc *d) {
  if (d->pe >= 0 && (uint32_t)d->pe < d->sectors)
    memcpy(d->buf0, d->image + (size_t)d->pe * 256, 256);
  else
    memset(d->buf0, 0, 256);
  d->sector_reads++;
  d->status = 0;
}
static uint32_t lif_int(const uint8_t *p) {
  return (uint32_t)p[0] << 24 | (uint32_t)p[1] << 16 | (uint32_t)p[2] << 8 | p[3];
}
static void put_lif_int(uint8_t *p, uint32_t v) {
  for (int b = 0; b < 4; b++) p[b] = (uint8_t)(v >> (24 - 8 * b));
}
/* ILPER's record-0 fixes for media initialized by HP-41 firmware. */
static void fix_header(np_hpil_disc *d) {
  uint8_t *b = d->buf0;
  if (b[0] != 0x80 || b[1] != 0)
    return;
  if (lif_int(b + 24) == lif_int(b + 28) && lif_int(b + 28) == lif_int(b + 32)) {
    put_lif_int(b + 24, d->tracks);
    put_lif_int(b + 28, d->surfaces);
    put_lif_int(b + 32, d->blocks);
    d->header_fixes |= 1;
  }
  if (b[0x14] != 0 || b[0x15] != 1) {
    b[0x14] = 0;
    b[0x15] = 1;
    d->header_fixes |= 2;
  }
  if (b[2] != 0x20 && (b[2] < 0x41 || b[2] > 0x5a)) {
    memset(b + 2, 0x20, 6);
    d->header_fixes |= 4;
    if (b[0x12] & 0x40) {
      b[0x12] &= ~0x40;
      d->header_fixes |= 8;
    }
  }
}
static void write_sector(np_hpil_disc *d) {
  if (d->pe < 0 || (uint32_t)d->pe >= d->sectors) {
    d->status = 29;                       /* as ILPER for a failed write */
    return;
  }
  if (d->pe == 0) {
    memcpy(d->header_as_sent, d->buf0, 256);
    d->header_seen = true;
    if (d->fix_header) fix_header(d);
  }
  memcpy(d->image + (size_t)d->pe * 256, d->buf0, 256);
  d->sector_writes++;
  d->status = 0;
}

static void in_data(np_hpil_disc *d, uint16_t frame) {
  uint8_t n = frame & 255;
  switch (d->devl) {
  case 0: case 2: case 6:
    d->buf0[d->oc++] = n;
    if (d->oc > 255) {
      d->oc = 0;
      write_sector(d);
      d->pe++;
      if (d->flpwr)
        read_sector(d);
    } else if (frame & 0x200) {             /* END frame */
      write_sector(d);
      if (!d->flpwr)
        d->pe++;
    }
    break;
  case 1:
    d->buf1[d->oc++] = n;
    if (d->oc > 255) d->oc = 0;
    break;
  case 3:
    d->oc = n;
    break;
  case 4:                                   /* seek: two address bytes */
    if (d->fpt) {
      d->pe0 = (d->pe0 & 0xff00) | n;
      if ((uint32_t)d->pe0 < d->sectors) { d->pe = d->pe0; d->status = 0; }
      else d->status = 28;
      d->fpt = false;
    } else {
      d->pe0 = (d->pe0 & 0xff) | (n << 8);
      d->fpt = true;
    }
    break;
  default:
    break;
  }
}
static uint16_t out_data(np_hpil_disc *d, uint16_t frame) {
  if (frame == 0x560) d->ptout = 0;         /* initial SDA */
  switch (d->devt) {
  case 0: case 2:                           /* buffer 0, sequential read */
    frame = d->buf0[d->oc++];
    if (d->oc > 255) { d->oc = 0; read_sector(d); d->pe++; }
    return frame;
  case 1:                                   /* buffer 1 */
    frame = d->buf1[d->oc++];
    if (d->oc > 255) { d->oc = 0; d->devt = 15; }
    return frame;
  case 3:                                   /* position */
    switch (d->ptout++) {
    case 0: return (uint16_t)(d->pe >> 8);
    case 1: return (uint16_t)(d->pe & 255);
    case 2: return (uint16_t)(d->oc & 255);
    default: return 0x540;
    }
  case 6:                                   /* implementation (medium layout) */
    return d->ptout < 12 ? d->lif[d->ptout++] : 0x540;
  case 7:                                   /* maximum sector address */
    switch (d->ptout++) {
    case 0: return (uint16_t)((d->sectors - 1) >> 8);
    case 1: return (uint16_t)((d->sectors - 1) & 255);
    default: return 0x540;
    }
  default:
    return 0x540;
  }
}
static void exchange(np_hpil_disc *d) {
  uint8_t t[256];
  d->oc = 0;
  memcpy(t, d->buf1, 256); memcpy(d->buf1, d->buf0, 256); memcpy(d->buf0, t, 256);
}
static void device_command(np_hpil_disc *d, uint16_t frame) {
  unsigned n = frame & 0xff, t = n >> 5;
  n &= 31;
  if (t == 5) {                             /* DDL */
    d->ddl[n]++;
    if ((d->ilstate & 0xc0) != 0x80) return;
    d->devl = (int)n;
    switch (n) {
    case 1: d->flpwr = 0; break;
    case 2: d->oc = 0; d->flpwr = 0; break;
    case 4: d->flpwr = 0; d->fpt = false; break;
    case 5: memset(d->image, 0xff, (size_t)d->sectors * 256); d->formats++; d->status = 0; break;
    case 6: d->flpwr = 0x80; read_sector(d); break;
    case 7: d->fpt = false; d->pe = 0; d->oc = 0; break;
    case 8: write_sector(d); if (!d->flpwr) d->pe++; break;
    case 9: d->oc = 0; memcpy(d->buf1, d->buf0, 256); break;
    case 10: exchange(d); break;
    default: break;
    }
  } else if (t == 6) {                      /* DDT */
    d->ddt[n]++;
    if (!(d->ilstate & 0x40)) return;
    d->devt = (int)n;
    if (n == 0) d->flpwr = 0;
    else if (n == 2) { read_sector(d); d->oc = 0; d->flpwr = 0; d->pe++; }
    else if (n == 4) exchange(d);
  }
}

static uint16_t do_doe(np_hpil_disc *d, uint16_t frame) {
  bool talker_error = false;
  if ((d->ilstate & 0xc0) == 0x40) {        /* addressed talker */
    if (d->ilstate & 3) {                   /* active talker */
      talker_error = (frame & 0x6ff) != (d->talker_frame & 0x6ff);
      if (!talker_error && (d->ilstate & 2)) {
        uint16_t srq = frame & 0x100;
        if (d->ilstate & 1) {               /* SST / SDI */
          if (d->ptssi > 0) {
            d->ptssi--;
            if (d->ptssi > 0) frame = d->status;    /* one status byte only */
          }
          if (d->ptsdi > 0) {
            if ((size_t)d->ptsdi == strlen(d->did)) { frame = 0; d->ptsdi = 0; }
            else frame = (uint8_t)d->did[d->ptsdi++];
          }
          if (!d->ptssi && !d->ptsdi) frame = 0x540;
        } else
          frame = out_data(d, frame);       /* SDA */
        frame |= srq;
      } else
        frame = 0x540;                      /* end of SAI/NRD or talker error */
    }
    if (frame == 0x540) {
      if (talker_error) frame = 0x541;      /* ETE */
      d->ilstate &= ~3;
    }
    d->talker_frame = frame;
  }
  if ((d->ilstate & 0xc0) == 0x80)          /* listener */
    in_data(d, frame);
  return frame;
}
static uint16_t do_cmd(np_hpil_disc *d, uint16_t frame) {
  unsigned n = frame & 0xff, t = n >> 5;
  if (t == 0) {
    if (n == 4 && (d->ilstate & 0x80)) clear_device(d);      /* SDC */
    else if (n == 20) clear_device(d);                         /* DCL */
  } else if (t == 1) {                      /* LAD / UNL */
    n &= 31;
    if (n == 31) {
      if (d->ilstate & 0xa0) d->ilstate &= 0x50;
    } else if (!(d->ilstate & 0x80) && n == (d->addr & 31u))
      d->ilstate = (d->addr2nd & 0x80) ? 0x20 : 0x80;
  } else if (t == 2) {                      /* TAD / UNT */
    n &= 31;
    if (n == (d->addr & 31u))
      d->ilstate = (d->addr2nd & 0x80) ? 0x10 : 0x40;
    else if (d->ilstate & 0x50)
      d->ilstate &= 0xa0;
  } else if (t == 3) {                      /* SAD */
    if (d->ilstate & 0x30)
      d->ilstate = (n & 31) == (d->addr2nd & 31u) ? (uint8_t)(d->ilstate << 2) : 0;
  } else if (t == 4) {
    n &= 31;
    if (n == 16) d->ilstate = 0;            /* IFC */
    else if (n == 26) { d->addr = d->defaddr; d->addr2nd = 0; }  /* AAU */
  } else
    device_command(d, frame);
  return frame;
}
static uint16_t do_rdy(np_hpil_disc *d, uint16_t frame) {
  unsigned n = frame & 0xff;
  if (n <= 127) {
    if (!(d->ilstate & 0x40)) return frame;
    if (n == 66) {                          /* NRD */
      d->ptsdi = d->ptssi = 0;
      d->ilstate = 0x41;
    } else if (n == 96) {                   /* SDA */
      frame = out_data(d, frame);
      if (frame != 0x560) { d->ilstate = 0x42; d->talker_frame = frame; }
    } else if (n == 97) {                   /* SST: one status byte */
      d->status &= ~0x40;
      d->ptssi = 1;
      frame = d->status;
      d->ilstate = 0x43;
      d->talker_frame = frame;
    } else if (n == 98) {                   /* SDI */
      if (d->did[0]) {
        frame = (uint8_t)d->did[0];
        d->ptsdi = 1;
        d->ilstate = 0x43;
        d->talker_frame = frame;
      }
    } else if (n == 99) {                   /* SAI */
      frame = d->aid;
      d->ilstate = 0x41;
      d->talker_frame = frame;
    }
  } else if (n < 0x80 + 31) {               /* AAD */
    if (!(d->addr & 0x80) && !d->addr2nd) { d->addr = (uint8_t)n; frame++; }
  } else if (n >= 0xa0 && n < 0xa0 + 31) {  /* AEP */
    if (!(d->addr & 0x80) && (d->addr2nd & 0x80)) d->addr = (uint8_t)(n & 0x9f);
  } else if (n >= 0xc0 && n < 0xc0 + 31) {  /* AES */
    if (!(d->addr & 0x80)) { d->addr2nd = (uint8_t)(n & 0x9f); frame++; }
  }
  return frame;
}

uint16_t np_hpil_disc_frame(np_hpil_disc *d, uint16_t frame) {
  uint16_t in = frame;
  d->frames++;
  if (!(frame & 0x400)) frame = do_doe(d, frame);
  else if ((frame & 0x700) == 0x400) frame = do_cmd(d, frame);
  else if ((frame & 0x700) == 0x500) frame = do_rdy(d, frame);
  if (d->status & 0x40) {                   /* service request */
    unsigned c = frame & 0x700;
    if (c == 0x000 || c == 0x200 || c == 0x600) frame |= 0x100;
  }
  if (d->log) {
    char a[16], b[16];
    np_hpil_mnemonic(in, a);
    np_hpil_mnemonic(frame, b);
    fprintf(d->log, "%03X %-7s -> %03X %-7s st=%02X pe=%d oc=%d\n", in, a, frame, b,
            d->ilstate, d->pe, d->oc);
  }
  return frame;
}
