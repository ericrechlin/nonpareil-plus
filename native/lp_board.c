/* SPDX-License-Identifier: GPL-2.0-or-later */
/* Panamatik Low Power board: the PIC16F1519 (lp_pic16.c) and what the board
   connects to it, following the schematic in the Woodstock Low Power manual
   and the SST25PF040T and PCF2127 data sheets.
     RA0-RA2, RA6, RA7  display row select through two decoders (the
                         firmware's DigitMask); the same rows scan the keys
     RA4                PRGM/RUN switch (high = RUN)
     RB0                INT output of the clock chip
     RB1-RB5            keyboard columns, low while a key is down
     RC0                CLKOUT of the clock chip, 1024 Hz, to Timer1
     RC1, RC2           CCP2 (infrared diode) and CCP1 (buzzer) PWM outputs
     RC7                serial receive line, idle high
     RD0-RD7            display segments a-g and the decimal point
     RE0, RE1, RE2      /CE of the clock and of the flash, GPS power
   The Spice board (HP34SLP110.hex) has the same parts wired differently; the pins
   below were derived from the firmware's own port traffic and checked against the
   connector tables of the Spice Low Power manual (rev. 1.04, appendix B):
     RA2                /CE of the clock
     RA3                PRGM/RUN switch (high = RUN)
     RA6, RA7           enables of two decoders; RD0-RD2 are their address, which selects
                         one of eleven digit lines (the sign digit and ten digits); seven of
                         them are the keyboard rows
     RB1-RB5, RB0       keyboard columns, INT as above
     RA4 = f, RA5 = a, RE0 = b, RE1 = g, RE2 = d, RD4 = e, RD5 = decimal point, RD6 = c,
     RD7 = comma         display segments, each lit while its digit line is selected
     RD3                /CE of the flash */
#include "lp_board.h"
#include <math.h>
#include <stdlib.h>
#include <string.h>

#define F_CYCLES 4000000u /* instruction clock cycles per second */
#define DARK_AFTER 80000u /* cycles without a segment write before the LEDs are dark */
#define IR_GAP 244u       /* cycles of silence that end a carrier burst */

/* Days since 1970 and back (Howard Hinnant's civil calendar). */
static int64_t days_from_civil(int y, unsigned m, unsigned d) {
  y -= m <= 2;
  int64_t era = (y >= 0 ? y : y - 399) / 400;
  unsigned yoe = (unsigned)(y - era * 400);
  unsigned doy = (153 * (m + (m > 2 ? -3 : 9)) + 2) / 5 + d - 1;
  unsigned doe = yoe * 365 + yoe / 4 - yoe / 100 + doy;
  return era * 146097 + (int64_t)doe - 719468;
}

static void civil_from_days(int64_t z, int *year, unsigned *month, unsigned *day) {
  z += 719468;
  int64_t era = (z >= 0 ? z : z - 146096) / 146097;
  unsigned doe = (unsigned)(z - era * 146097);
  unsigned yoe = (doe - doe / 1460 + doe / 36524 - doe / 146096) / 365;
  int y = (int)yoe + (int)era * 400;
  unsigned doy = doe - (365 * yoe + yoe / 4 - yoe / 100);
  unsigned mp = (5 * doy + 2) / 153;
  *day = doy - (153 * mp + 2) / 5 + 1;
  *month = mp + (mp < 10 ? 3 : -9);
  *year = y + (*month <= 2);
}

static unsigned bcd(unsigned v) { return (v / 10 % 10) << 4 | v % 10; }
static unsigned unbcd(unsigned v) { return (v >> 4 & 15) * 10 + (v & 15); }

double lp_rtc_time(const lp_rtc *rtc, double now) { return now + rtc->offset; }

void lp_rtc_set_time(lp_rtc *rtc, double now, double seconds) { rtc->offset = seconds - now; }

typedef struct {
  int year;
  unsigned month, day, hour, minute, second;
} civil;

static civil civil_of(double seconds) {
  double whole = floor(seconds);
  int64_t days = (int64_t)floor(whole / 86400);
  unsigned rest = (unsigned)(whole - (double)days * 86400);
  civil c;
  civil_from_days(days, &c.year, &c.month, &c.day);
  c.hour = rest / 3600;
  c.minute = rest / 60 % 60;
  c.second = rest % 60;
  return c;
}

/* The time the clock registers describe: one field replaced by value. */
static double composed(const lp_rtc *rtc, double now, int reg, unsigned value) {
  civil c = civil_of(lp_rtc_time(rtc, now));
  switch (reg) {
    case 3: c.second = value; break;
    case 4: c.minute = value; break;
    case 5: c.hour = value; break;
    case 6: c.day = value; break;
    case 8: c.month = value; break;
    case 9: c.year = 2000 + value; break; /* the chip counts years 00 to 99 */
    default: break;
  }
  if (c.month < 1 || c.month > 12 || c.day < 1 || c.day > 31)
    return lp_rtc_time(rtc, now);
  return (double)days_from_civil(c.year, c.month, c.day) * 86400 + c.hour * 3600 + c.minute * 60 + c.second;
}


/* INT is low while an enabled interrupt flag stands. */
static void update_int(lp_board *b) {
  const lp_rtc *r = b->rtc;
  unsigned c1 = r->reg[0], c2 = r->reg[1], c3 = r->reg[2];
  bool on = (c2 & 0x80) || ((c2 & 0x10) && (c2 & 0x02)) || (((c1 & 0x10) || (c2 & 0x20)) && (c2 & 0x04)) ||
            ((c2 & 0x08) && (c2 & 0x01)) || ((c3 & 0x08) && (c3 & 0x02)) || ((c3 & 0x04) && (c3 & 0x01));
  lp_pic_set_pins(&b->pic, 1, on ? 0 : 1, 0x01);
}

static double board_clock(const lp_board *b) { return b->hooks.clock ? b->hooks.clock(b->ref) : 0; }

static void clkout_frequency(lp_board *b) {
  static const unsigned hz[7] = {32768, 16384, 8192, 4096, 2048, 1024, 1};
  unsigned cof = b->rtc->reg[0x0F] & 7;
  b->pic.t1cki_hz = cof < 7 ? hz[cof] : 0;
}

static uint8_t rtc_read(lp_board *b, unsigned a) {
  const lp_rtc *r = b->rtc;
  if (a < 3 || a > 9)
    return a == 0x0F ? (uint8_t)(r->reg[a] & 0xE7) : r->reg[a]; /* CLKOUT bits 4 and 3 do not exist */
  civil c = civil_of(lp_rtc_time(r, board_clock(b)));
  switch (a) {
    case 3: return (uint8_t)(bcd(c.second) | (r->reg[3] & 0x80)); /* OSF */
    case 4: return (uint8_t)bcd(c.minute);
    case 5:
      if (r->reg[0] & 0x04) /* 12-hour mode: bit 5 is PM */
        return (uint8_t)(bcd(c.hour % 12 ? c.hour % 12 : 12) | (c.hour >= 12 ? 0x20 : 0));
      return (uint8_t)bcd(c.hour);
    case 6: return (uint8_t)bcd(c.day);
    case 7: return r->reg[7]; /* the weekday is whatever was set */
    case 8: return (uint8_t)bcd(c.month);
    default: return (uint8_t)bcd((unsigned)(c.year - 2000) % 100);
  }
}

static void rtc_write(lp_board *b, unsigned a, uint8_t v) {
  lp_rtc *r = b->rtc;
  if (a >= 3 && a <= 9) {
    unsigned value = a == 9 ? unbcd(v & 0xFF) : unbcd(v & (a == 5 ? 0x1F : a == 7 ? 0x07 : 0x7F));
    lp_rtc_set_time(r, board_clock(b), composed(r, board_clock(b), (int)a, value));
    if (a == 3)
      r->reg[3] &= 0x7F; /* writing the seconds clears OSF */
    else if (a == 7)
      r->reg[7] = v & 0x07;
    return;
  }
  switch (a) {
    case 0: r->reg[0] = (uint8_t)(v & 0x7F); break; /* EXT_TEST stays off */
    case 1: r->reg[1] = (uint8_t)(v & 0xBF); break; /* WDTF is read-only */
    case 2: r->reg[2] = (uint8_t)((r->reg[2] & 0x0C) | (v & 0xF3)); break; /* BF, BLF are read-only */
    case 0x0F: r->reg[0x0F] = v; clkout_frequency(b); break;
    default: r->reg[a] = v; break;
  }
  update_int(b); /* clearing a flag or an enable bit releases INT */
}

/* Seconds that passed in (before, after]: the second interrupt and a daily
   alarm whose time lies in the interval. */
static void clock_tick(lp_board *b, double before, double after) {
  lp_rtc *r = b->rtc;
  double t0 = lp_rtc_time(r, before), t1 = lp_rtc_time(r, after);
  if (t1 <= t0 || floor(t1) == floor(t0))
    return;
  civil c = civil_of(t1);
  if ((r->reg[0] & 0x03) == 0x01 || ((r->reg[0] & 0x02) && c.second == 0))
    r->reg[1] |= 0x80; /* MSF */
  update_int(b);
  if (!(r->reg[1] & 0x02)) /* AIE */
    return;
  /* An alarm field with its enable bit set matches any value. */
  unsigned hour = r->reg[0x0C] & 0x80 ? c.hour : unbcd(r->reg[0x0C] & 0x7F);
  unsigned minute = r->reg[0x0B] & 0x80 ? c.minute : unbcd(r->reg[0x0B] & 0x7F);
  unsigned second = r->reg[0x0A] & 0x80 ? c.second : unbcd(r->reg[0x0A] & 0x7F);
  if (hour > 23 || minute > 59 || second > 59)
    return;
  double day = floor(t1 / 86400) * 86400;
  for (int back = 0; back < 2; back++) {
    double instant = day - back * 86400 + hour * 3600 + minute * 60 + second;
    if (instant > t0 && instant <= t1)
      r->reg[1] |= 0x10; /* AF */
  }
  update_int(b);
}

static uint8_t rtc_byte(lp_board *b, uint8_t out) {
  if (b->clk.pos == 1) { /* the first byte: read/write and the register */
    b->clk.read = out & 0x80;
    b->clk.address = out & 0x1F;
    return 0;
  }
  uint8_t in = b->clk.read ? rtc_read(b, b->clk.address) : 0;
  if (!b->clk.read) {
    rtc_write(b, b->clk.address, out);
    /* One write from register 0 through the year: the firmware set the whole clock. */
    if (b->clk.address == 9 && b->clk.pos == 11 && b->hooks.clock_init)
      b->hooks.clock_init(b->ref);
  }
  b->clk.address = (b->clk.address + 1) & 0x1F;
  return in;
}

/* ---- SST25PF040T -------------------------------------------------------- */

#define SST_BUSY 0x01
#define SST_WEL 0x02

static bool sst_busy(const lp_board *b) { return b->pic.cycle < b->sst.busy_until; }

/* The block protection bits BP3-BP0 select one of the protected ranges in
   the data sheet (BPL clear). */
static bool sst_protected(const lp_board *b, uint32_t address) {
  static const uint32_t from[16] = {0x80000, 0x70000, 0x60000, 0x40000, 0x00000, 0x00000, 0x00000, 0x00000,
                                    0x70000, 0x60000, 0x40000, 0x00000, 0x00000, 0x80000, 0x80000, 0x80000};
  static const uint32_t to[16] = {0x00000, 0x80000, 0x80000, 0x80000, 0x10000, 0x20000, 0x40000, 0x80000,
                                  0x80000, 0x80000, 0x80000, 0x20000, 0x10000, 0x00000, 0x00000, 0x00000};
  unsigned bp = (b->sst.status >> 2) & 15;
  return from[bp] < to[bp] && address >= from[bp] && address < to[bp];
}

static void sst_commit(lp_board *b) {
  bool wel = b->sst.status & SST_WEL, idle = !sst_busy(b);
  if (b->sst.command == 0x02 || b->sst.command == 0x20)
    b->sst.active_until = b->pic.cycle + F_CYCLES / 50;
  uint32_t a = b->sst.address & (LP_FLASH_SIZE - 1);
  switch (b->sst.command) {
    case 0x06: /* write enable */
      if (idle) b->sst.status |= SST_WEL;
      break;
    case 0x04: /* write disable */
      b->sst.status &= ~SST_WEL;
      break;
    case 0x01: /* write status: the protection bits, once the write ended */
      if (wel && idle) {
        b->sst.status = (uint8_t)((b->sst.status & (SST_BUSY | SST_WEL)) | (b->sst.data[0] & 0xFC));
        b->sst.busy_until = b->pic.cycle + F_CYCLES / 200;
        b->sst.status &= ~SST_WEL;
      }
      break;
    case 0x20: /* sector erase, 4K */
      if (wel && idle && !sst_protected(b, a & ~0xFFFu)) {
        memset(b->flash + (a & ~0xFFFu), 0xFF, 0x1000);
        b->sst.busy_until = b->pic.cycle + (uint64_t)F_CYCLES * 45 / 1000;
        b->writes++;
      }
      b->sst.status &= ~SST_WEL;
      break;
    case 0x02: /* page program: 1 to 256 bytes inside one 256-byte page */
      if (wel && idle && b->sst.count && !sst_protected(b, a)) {
        bool types = a / 0x1000 == LP_TYPE_SECTOR;
        for (unsigned i = 0; i < b->sst.count; i++) {
          uint32_t at = (a & ~0xFFu) | ((a + i) & 0xFF);
          /* The firmware records the calculator it runs in the workspace; a
             switch from its menu writes the new one there when it next saves
             its settings (at sleep). */
          if (types && at == LP_TYPE_ADDRESS) {
            uint8_t wanted = b->flash[at] & b->sst.data[i];
            if (b->wiring == LP_SPICE ? wanted >= LP_SPICE_FIRST && wanted < LP_SPICE_FIRST + LP_SPICE_TYPES
                                      : wanted < LP_FIRMWARE_TYPES)
              b->type = wanted;
          }
          b->flash[at] &= b->sst.data[i];
        }
        b->sst.busy_until = b->pic.cycle + (uint64_t)F_CYCLES * 3 / 2000;
        b->writes++;
      }
      b->sst.status &= ~SST_WEL;
      break;
    default:
      break;
  }
}

/* The processor context the firmware keeps for each calculator in its workspace (flash page 6
   from 0xD000, 128 bytes each), from which it resumes a calculator its menu switches to. The
   firmware takes an erased context (0xFF: its own Reset erases the area, HP25LP.c 1.10) as a
   calculator never run and starts it afresh, in RUN mode. The published flash image has zeros
   there instead, which the firmware resumes as they are: the HP-67E comes up in W/PRGM and the
   HP-35E to HP-80E with a blank display that no key recovers. The board reads a context that
   was never written (all of it zero) as erased, as on a board after that Reset. */
enum { CONTEXTS = 6 * 0x10000 + 0xD000, CONTEXT_SIZE = 128, CONTEXT_COUNT = 20 };
static bool context_unwritten(const lp_board *b, uint32_t a) {
  if (a < CONTEXTS || a >= CONTEXTS + CONTEXT_SIZE * CONTEXT_COUNT)
    return false;
  const uint8_t *context = b->flash + (a & ~(uint32_t)(CONTEXT_SIZE - 1));
  for (unsigned i = 0; i < CONTEXT_SIZE; i++)
    if (context[i])
      return false;
  return true;
}

static uint8_t sst_byte(lp_board *b, uint8_t out) {
  uint32_t a;
  switch (b->sst.pos) {
    case 1:
      b->sst.command = out;
      b->sst.address = 0;
      b->sst.count = 0;
      break;
    default:
      if (b->sst.command == 0x05) /* read status: repeats until enable goes high */
        return (uint8_t)(b->sst.status | (sst_busy(b) ? SST_BUSY : 0));
      if (b->sst.command == 0x01) { /* write status */
        if (b->sst.pos == 2) b->sst.data[0] = out;
        return 0;
      }
      if (b->sst.pos <= 4) { /* the 24-bit address */
        if (b->sst.command == 0x03 || b->sst.command == 0x02 || b->sst.command == 0x20)
          b->sst.address = b->sst.address << 8 | out;
      } else if (b->sst.command == 0x03) {
        a = b->sst.address++ & (LP_FLASH_SIZE - 1);
        return sst_busy(b) || context_unwritten(b, a) ? 0xFF : b->flash[a];
      } else if (b->sst.command == 0x02 && b->sst.count < sizeof b->sst.data)
        b->sst.data[b->sst.count++] = out;
      break;
  }
  return 0;
}

static uint8_t spi_byte(lp_pic *pic, uint8_t out) {
  lp_board *b = pic->owner;
  uint8_t in = 0xFF;
  if (b->sst.selected) {
    in = sst_byte(b, out);
    b->sst.pos++;
  } else if (b->clk.selected) {
    in = rtc_byte(b, out);
    b->clk.pos++;
  }
  return in;
}

/* The microcontroller measures its supply against the 2.048 V reference (channel 31) and its
   temperature with its diode sensor (channel 30), whose output is the supply less two diode
   drops (Microchip AN1333). The firmware works the readings out as
     volts = 52429 / (reference / 4) hundredths of a volt,
     degrees = calibration - (1023 - sensor) * 2048 / reference * 128 / 338, in eight bits,
   the calibration being 0 until the user changes it. The sensor's diodes drop
   (512 - degrees) * 338/256 mV each: about 0.65 V at 20 degrees Celsius, falling by 1.32 mV a
   degree, which comes out at the set temperature with that calibration. The codes are the ones
   a ten-bit converter reads, so the display shows what it would at the set values; the supply
   comes out to the nearest of the steps the firmware's division can show (2.99 or 3.01 for 3.00). */
/* The sensor code nearest the set temperature for a reference code, and how far off it is. */
static unsigned sensor_code(const lp_board *b, unsigned reference, long *off) {
  long want = 512 - lround(b->celsius); /* the reading before the calibration is applied */
  unsigned best = 0;
  long best_error = -1;
  for (unsigned code = 0; code <= 1023; code++) {
    long reading = (long)((uint32_t)(1023 - code) * 2048u / reference * 128u / 338u), error = labs(reading - want);
    if (best_error < 0 || error < best_error) {
      best = code;
      best_error = error;
    }
  }
  *off = best_error;
  return best;
}
/* The reference code: the supply nearest the set one, then the temperature nearest, then the
   code nearest the exact reading. */
static unsigned reference_code(const lp_board *b) {
  double volts = b->volts < 2.1 ? 2.1 : b->volts > 5.5 ? 5.5 : b->volts;
  double ideal = 2048.0 * 1023.0 / (volts * 1000.0);
  long want = lround(volts * 100.0);
  unsigned best = (unsigned)lround(ideal);
  long best_error = -1, best_off = -1;
  for (long code = lround(ideal) - 8; code <= lround(ideal) + 8; code++) {
    if (code < 8 || code > 1023)
      continue;
    long error = labs(52429 / (code >> 2) - want), off;
    sensor_code(b, (unsigned)code, &off);
    if (best_error < 0 || error < best_error || (error == best_error && off < best_off) ||
        (error == best_error && off == best_off && fabs((double)code - ideal) < fabs((double)best - ideal))) {
      best = (unsigned)code;
      best_error = error;
      best_off = off;
    }
  }
  return best;
}
static uint16_t adc_read(lp_pic *pic, unsigned channel) {
  const lp_board *b = pic->owner;
  unsigned reference = reference_code(b);
  if (channel == 31) return (uint16_t)reference;
  long off;
  if (channel == 30) return (uint16_t)sensor_code(b, reference, &off);
  return 0;
}

void lp_board_set_sensors(lp_board *b, double volts, double celsius) {
  if (volts == volts && volts > 0)
    b->volts = volts;
  if (celsius == celsius && celsius > -60 && celsius < 150)
    b->celsius = celsius;
}

static void serial_sent(lp_pic *pic, uint8_t byte) {
  (void)pic;
  (void)byte; /* the remote-control protocol has no partner in the emulator */
}

/* ---- pins --------------------------------------------------------------- */

/* The two decoders behind RA0-RA2 and the RA6/RA7 enables select one of the
   twelve digit rows, 1 at the left end of the display; the first seven of them
   are the keyboard rows, counted from the top key row. */
static unsigned row_of(uint8_t lata) {
  static const uint8_t first[8] = {3, 4, 5, 2, 1, 12, 0, 0};
  static const uint8_t second[8] = {0, 0, 6, 7, 11, 10, 9, 8};
  if (lata & 0x80) return first[lata & 7];
  if (lata & 0x40) return second[lata & 7];
  return 0;
}

/* Spice wiring. The eleven digit lines, in display order (the sign digit, then the
   ten digits from the left end): enable bit of RA7 or RA6, and the address on RD0-RD2.
   The firmware keeps this order in a table (program word 0x3C37). At digit line n (n = 1 to 7)
   its scan reads the keyboard row 8 - n (program word 0x3586: SUBLW 8). */
static const struct {
  uint8_t enable, address;
} spice_lines[11] = {{0x80, 0}, {0x40, 6}, {0x40, 4}, {0x40, 1}, {0x40, 0}, {0x80, 6},
                     {0x80, 5}, {0x80, 4}, {0x80, 3}, {0x80, 2}, {0x80, 1}};
enum { SPICE_LIT = 30 }; /* cycles a digit line stays selected before its segments count */

static int spice_slot(uint8_t lata, uint8_t latd) {
  unsigned enable = lata & 0xC0u;
  if (enable != 0x80 && enable != 0x40)
    return -1;
  for (int i = 0; i < 11; i++)
    if (spice_lines[i].enable == enable && spice_lines[i].address == (latd & 7))
      return i;
  return -1;
}

static uint16_t spice_pattern(uint8_t lata, uint8_t latd, uint8_t late) {
  return (uint16_t)((lata & 0x20 ? 0x01 : 0) | (late & 0x01 ? 0x02 : 0) | (latd & 0x40 ? 0x04 : 0) |
                    (late & 0x04 ? 0x08 : 0) | (latd & 0x10 ? 0x10 : 0) | (lata & 0x10 ? 0x20 : 0) |
                    (late & 0x02 ? 0x40 : 0) | (latd & 0x20 ? 0x80 : 0) | (latd & 0x80 ? 0x100 : 0));
}

/* The columns of the selected row, and INT, on PORTB. */
static void refresh_portb(lp_board *b) {
  uint8_t level = 0x3E;
  unsigned row = b->display.row;
  if (row && row < 13)
    for (unsigned col = 1; col <= 5; col++)
      if (b->keys[row] & (1u << col)) level &= (uint8_t)~(2u << (col - 1));
  level |= (uint8_t)(b->pic.pins[1] & 1);
  lp_pic_set_pins(&b->pic, 1, level, 0x3E);
}

static uint64_t ir_half_bit(const lp_board *b) {
  static const unsigned presc[4] = {1, 4, 16, 64};
  return 14u * (b->pic.mem[LP_PR2] + 1u) * presc[b->pic.mem[LP_T2CON] & 3];
}

/* A burst started after silence: a new frame, or the next half-bit of one. */
static void ir_flush(lp_board *b) {
  if (!b->ir.active)
    return;
  b->ir.active = false;
  uint32_t slots = b->ir.slots;
  if ((slots & 7) != 7)
    return; /* three start half-bits */
  unsigned word = 0;
  for (unsigned i = 0; i < 12; i++) { /* a 1 is burst then silence, a 0 the reverse */
    unsigned burst = slots >> (3 + 2 * i) & 1, silence = slots >> (4 + 2 * i) & 1;
    if (burst == silence)
      return;
    word = word << 1 | burst;
  }
  uint8_t byte = (uint8_t)word; /* the first four bits are the printer's error check */
  if (b->hooks.infrared)
    b->hooks.infrared(b->ref, byte);
  if (byte == 0x0A) {
    if (b->hooks.printed && b->ir.length)
      b->hooks.printed(b->ref, b->ir.line, b->ir.length);
    b->ir.length = 0;
  } else if (b->ir.length < sizeof b->ir.line)
    b->ir.line[b->ir.length++] = byte;
}

static void ir_mark(lp_board *b, uint64_t t) {
  uint64_t half = ir_half_bit(b);
  if (!half)
    return;
  if (!b->ir.active || (t - b->ir.start) * 2 >= half * 55) {
    ir_flush(b);
    b->ir.active = true;
    b->ir.start = t;
    b->ir.slots = 1;
  } else {
    uint64_t slot = (t - b->ir.start + half / 2) / half;
    if (slot < 30)
      b->ir.slots |= 1u << slot;
  }
}

/* The Spice firmware writes a digit as: blank everything, enable a decoder, write the
   address and some segments, then the other segments. A digit's segments are the pins at
   the moment its selection ends. */
static void spice_display(lp_board *b, uint8_t lata, uint8_t latd, uint8_t late) {
  lp_pic *pic = &b->pic;
  int slot = spice_slot(lata, latd);
  unsigned now = slot >= 0 ? (unsigned)slot + 1 : 0;
  if (now != b->display.slot) {
    if (b->display.slot && pic->cycle - b->display.since >= SPICE_LIT) {
      unsigned at = b->display.slot - 1;
      b->display.segments[at] = (uint8_t)b->display.pattern;
      b->display.comma = (uint16_t)((b->display.comma & ~(1u << at)) | ((b->display.pattern >> 8 & 1u) << at));
      b->display.driven = pic->cycle;
    }
    b->display.slot = (uint8_t)now;
    b->display.since = pic->cycle;
    unsigned row = slot >= 1 && slot <= 7 ? (unsigned)(8 - slot) : 0; /* the firmware reads row 8 - n at digit n */
    if (row != b->display.row) {
      b->display.row = (uint8_t)row;
      refresh_portb(b);
    }
  }
  b->display.pattern = now ? spice_pattern(lata, latd, late) : 0;
  b->display.lata = lata;
  b->display.latd = latd;
}

/* Called whenever a latch, a timer or a PWM pin changed. */
static void pins_hook(lp_pic *pic) {
  lp_board *b = pic->owner;
  uint8_t lata = pic->mem[LP_LATA], latd = pic->mem[LP_LATD], late = pic->mem[LP_LATE];
  bool flash, clock;
  if (b->wiring == LP_SPICE) {
    spice_display(b, lata, latd, late);
    /* an enable is asserted when its pin is an output driven low */
    flash = !(pic->mem[LP_TRISD] & 8) && !(latd & 8);
    clock = !(pic->mem[LP_TRISA] & 4) && !(lata & 4);
  } else {
    if (lata != b->display.lata) {
      /* The interrupt blanks, selects the row, then lights it. The dark moment between is
         too short to see, so the row keeps its last digit until it is lit. A blank digit
         never rewrites LATD: a row that was not lit in its turn goes blank as the turn ends. */
      if (b->display.fresh && b->display.row)
        b->display.segments[b->display.row - 1] = b->display.latd;
      b->display.lata = lata;
      b->display.row = (uint8_t)row_of(lata);
      b->display.fresh = b->display.row != 0;
      refresh_portb(b);
    }
    if (latd != b->display.latd) {
      b->display.latd = latd;
      if (b->display.fresh) { /* the interrupt blanks, selects the row, then lights it */
        b->display.fresh = false;
        if (b->display.row)
          b->display.segments[b->display.row - 1] = latd;
        b->display.driven = pic->cycle;
      }
    }
    flash = !(late & 2);
    clock = !(late & 1);
  }
  if (flash && !b->sst.selected) {
    b->sst.pos = 1; /* the command byte is the first one */
    b->sst.selected = true;
    b->sst.command = b->sst.count = 0;
    b->sst.address = 0;
  } else if (!flash && b->sst.selected) {
    sst_commit(b);
    b->sst.selected = false;
  }
  if (clock && !b->clk.selected)
    b->clk.pos = 1;
  b->clk.selected = clock;
  unsigned ir = (pic->mem[LP_CCP2CON] & 0x0C) == 0x0C && (pic->mem[LP_T2CON] & LP_TMR2ON)
                    ? pic->pwm[1]
                    : pic->mem[LP_LATC] >> 1 & 1;
  if (ir && !b->ir.level && pic->cycle - b->ir.edge >= IR_GAP)
    ir_mark(b, pic->cycle);
  if (ir)
    b->ir.edge = pic->cycle;
  b->ir.level = ir != 0;
}

static void service(lp_board *b) {
  static const unsigned presc[4] = {1, 4, 16, 64};
  if (b->ir.active && b->pic.cycle - b->ir.edge > ir_half_bit(b) * 4)
    ir_flush(b);
  unsigned ccp = b->pic.mem[LP_CCP1CON];
  bool buzz = (ccp & 0x0C) == 0x0C && (b->pic.mem[LP_T2CON] & LP_TMR2ON) && (b->pic.mem[LP_CCPR1L] || ccp & 0x30);
  if (buzz != b->ir.buzzer) {
    b->ir.buzzer = buzz;
    if (b->hooks.sound)
      b->hooks.sound(b->ref, buzz, F_CYCLES / (presc[b->pic.mem[LP_T2CON] & 3] * (b->pic.mem[LP_PR2] + 1u)));
  }
}

/* The PRGM/RUN switch is RA4 on the Woodstock board and RA3 on the Spice board. */
static uint8_t run_pin(const lp_board *b) { return b->wiring == LP_SPICE ? 0x08 : 0x10; }

/* ---- board -------------------------------------------------------------- */

void lp_board_init(lp_board *b, uint8_t *flash, lp_rtc *rtc, lp_board_hooks hooks, void *ref, lp_wiring wiring) {
  memset(b, 0, sizeof *b);
  b->wiring = wiring;
  b->flash = flash;
  b->rtc = rtc;
  b->hooks = hooks;
  b->ref = ref;
  lp_pic_init(&b->pic);
  b->pic.owner = b;
  b->pic.hooks.pins = pins_hook;
  b->pic.hooks.spi = spi_byte;
  b->pic.hooks.adc = adc_read;
  b->pic.hooks.serial = serial_sent;
  b->pic.pins[2] = 0x80; /* the serial receive line idles high */
  b->volts = 3.0;
  b->celsius = 20.0;
  lp_board_reset(b);
}

void lp_board_reset(lp_board *b) {
  lp_pic_reset(&b->pic);
  b->sst.selected = false;
  b->sst.status = b->sst.command = b->sst.count = 0;
  b->sst.address = 0;
  b->sst.busy_until = 0;
  b->clk.selected = b->clk.read = false;
  b->sst.pos = b->clk.pos = 1;
  memset(&b->display, 0, sizeof b->display);
  memset(&b->ir, 0, sizeof b->ir);
  clkout_frequency(b);
  refresh_portb(b);
  lp_pic_set_pins(&b->pic, 0, b->run ? run_pin(b) : 0, run_pin(b));
  update_int(b);
}

void lp_board_run(lp_board *b, uint32_t cycles) {
  lp_pic_run(&b->pic, cycles);
  service(b);
  /* The clock runs between the calls too (the app paces the emulation and waits between
     frames): its seconds and alarm count from the last call. */
  double now = board_clock(b);
  if (b->clock_seen > 0)
    clock_tick(b, b->clock_seen, now);
  b->clock_seen = now;
}

bool lp_board_asleep(const lp_board *b) { return b->pic.sleeping; }

bool lp_board_flash_active(const lp_board *b) { return b->pic.cycle < b->sst.active_until; }

bool lp_board_display(const lp_board *b, uint16_t segments[12]) {
  bool dark = b->pic.sleeping || b->pic.cycle - b->display.driven > DARK_AFTER;
  for (unsigned i = 0; i < 12; i++)
    segments[i] = dark ? 0 : (uint16_t)(b->display.segments[i] | (b->display.comma >> i & 1u) << 8);
  return !dark;
}

void lp_board_key(lp_board *b, int row, int column, bool down) {
  if (row < 1 || row > 12 || column < 1 || column > 5)
    return;
  if (down)
    b->keys[row] |= (uint8_t)(1u << column);
  else
    b->keys[row] &= (uint8_t)~(1u << column);
  refresh_portb(b);
}

void lp_board_set_run(lp_board *b, bool run) {
  b->run = run;
  lp_pic_set_pins(&b->pic, 0, run ? run_pin(b) : 0, run_pin(b));
}

void lp_board_set_power(lp_board *b, bool on) {
  lp_rtc *r = b->rtc;
  unsigned was = b->ts;
  if (on) {
    if (was == 1)
      r->reg[0] |= 0x10; /* TSF1: the switch passed the mid level */
    if (was != 0)
      r->reg[1] |= 0x20; /* TSF2: the switch grounds TS */
    b->ts = 0;
  } else {
    if (was == 0)
      r->reg[0] |= 0x10;
    b->ts = 1;
  }
  if (was != b->ts) { /* the chip stamps the event */
    civil c = civil_of(lp_rtc_time(r, board_clock(b)));
    r->reg[0x13] = (uint8_t)bcd(c.second);
    r->reg[0x14] = (uint8_t)bcd(c.minute);
    r->reg[0x15] = (uint8_t)bcd(c.hour);
    r->reg[0x16] = (uint8_t)bcd(c.day);
    r->reg[0x17] = (uint8_t)bcd(c.month);
    r->reg[0x18] = (uint8_t)bcd((unsigned)(c.year - 2000) % 100);
  }
  update_int(b);
}
