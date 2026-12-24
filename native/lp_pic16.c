/* SPDX-License-Identifier: GPL-2.0-or-later */
/* PIC16F1519 instruction set and peripherals for the Panamatik LP board.
   Enhanced mid-range core: fourteen-bit words, BSR banking, two FSRs with
   linear and program-memory addressing, a 31-level stack and one interrupt
   vector. Peripherals the LP firmware drives: Timer0/1/2, CCP1/CCP2 pulse
   width modulation, the MSSP in SPI master mode, the EUSART transmitter, the
   analog converter and interrupt-on-change. Register addresses follow the
   PIC16(L)F1516/7/8/9 data sheet (DS40001639). */
#include "lp_pic16.h"
#include <stddef.h>
#include <string.h>

#define CYCLES_PER_SEC 4000000u /* Fosc/4 at the firmware's 16 MHz */
#define ADC_CYCLES 96          /* acquisition and conversion at Fosc/32 */

/* A banked address to a RAM index. Direct addressing (BSR:offset) reaches the
   twelve core registers through every bank and the sixteen bytes of common RAM
   at every bank's offsets 0x70 to 0x7F; the addresses are the indexes. A
   pointer register (an FSR value below 0x1000) sees the banks as they are:
   no mirror of the core registers, only the common RAM alias. */
static inline unsigned xlate_ind(unsigned a) {
  return (a & 0x7F) >= 0x70 ? 0x70 | (a & 0x0F) : a;
}
static inline unsigned xlate(unsigned a) { return (a & 0x7F) <= 0x0B ? (a & 0x7F) : xlate_ind(a); }
/* Read-modify-write instructions work on the latch of a port. */
static inline unsigned rmw(unsigned a) { return a >= LP_PORTA && a <= LP_PORTE ? LP_LATA + (a - LP_PORTA) : a; }

/* INDF0 and INDF1 are not addresses: reads and writes to them go through FSR0 and FSR1. */
static inline unsigned addr(const lp_pic *p, unsigned f) { return f < 2 ? f : xlate((p->mem[LP_BSR] << 7) | f); }

/* FSR15 selects program memory; FSR<14:0> is the address, two per word. */
static inline uint16_t fsr(const lp_pic *p, int n) {
  return (uint16_t)(p->mem[LP_FSR0L + 2 * n] | (p->mem[LP_FSR0H + 2 * n] << 8));
}

static void set_fsr(lp_pic *p, int n, uint16_t v) {
  p->mem[LP_FSR0L + 2 * n] = (uint8_t)v;
  p->mem[LP_FSR0H + 2 * n] = (uint8_t)(v >> 8);
}

static inline unsigned linear(unsigned f) {
  unsigned bank = (f - 0x2000) / 80;
  return (bank << 7) | ((bank == 1 ? 0xA0 : 0x20) + (f - 0x2000) % 80);
}

static inline unsigned duty_of(const lp_pic *p, int x) {
  return (p->mem[x ? LP_CCPR2L : LP_CCPR1L] << 2) | ((p->mem[x ? LP_CCP2CON : LP_CCP1CON] >> 4) & 3);
}

static void pins_changed(lp_pic *p) {
  if (p->hooks.pins) p->hooks.pins(p);
}

static uint8_t port_read(const lp_pic *p, int n) {
  unsigned lat = p->mem[LP_LATA + n], tris = p->mem[LP_TRISA + n];
  unsigned level = (lat & ~tris) | (p->pins[n] & tris);
  if (n == 2) {
    /* CCP1 drives RC2 and CCP2 drives RC1 while their PWM mode is on. */
    for (int x = 0; x < 2; x++)
      if ((p->mem[x ? LP_CCP2CON : LP_CCP1CON] & 0x0C) == 0x0C && (p->mem[LP_T2CON] & LP_TMR2ON) &&
          !(tris & (4 >> x)))
        level = p->pwm[x] ? level | (4 >> x) : level & ~(4 >> x);
  }
  return (uint8_t)level;
}

static void tx_flags(lp_pic *p) {
  unsigned idle = !p->txreg_full;
  p->mem[LP_PIR1] = (uint8_t)((p->mem[LP_PIR1] & ~LP_TXIF) | (idle ? LP_TXIF : 0));
  p->mem[LP_TXSTA] = (uint8_t)((p->mem[LP_TXSTA] & ~LP_TRMT) | (idle && p->cycle >= p->tx_done ? LP_TRMT : 0));
}

static void sync_ioc(lp_pic *p) {
  p->mem[LP_INTCON] = (uint8_t)((p->mem[LP_INTCON] & ~(unsigned)LP_IOCIF) | (p->mem[LP_IOCBF] ? LP_IOCIF : 0));
}

static bool enabled_interrupt(const lp_pic *p) {
  unsigned ic = p->mem[LP_INTCON], en = ic & 0x78;
  if (ic & (en >> 3) & 7) return true;
  return (en & LP_PEIE) && ((p->mem[LP_PIR1] & p->mem[LP_PIE1]) || (p->mem[LP_PIR2] & p->mem[LP_PIE2]));
}

static void wake(lp_pic *p) {
  p->sleeping = false;
  p->mem[LP_STATUS] |= 0x08; /* nPD: the sleep ended */
}

static void push(lp_pic *p, uint16_t v) {
  unsigned ptr = p->mem[LP_STKPTR] & 0x1F;
  if (ptr > 30) ptr = 0;
  p->stack[ptr] = v;
  ptr = ptr == 30 ? 0 : ptr + 1;
  p->mem[LP_STKPTR] = (uint8_t)((p->mem[LP_STKPTR] & 0xE0) | (ptr ? 0 : 0x80) | ptr);
  p->mem[LP_TOSL] = (uint8_t)v;
  p->mem[LP_TOSH] = (uint8_t)((v >> 8) & 0x3F);
}

static uint16_t pop(lp_pic *p) {
  unsigned ptr = p->mem[LP_STKPTR] & 0x1F;
  if (ptr == 0) {
    p->mem[LP_STKPTR] |= 0x40; /* underflow: the last location pushed */
    ptr = 30;
  } else
    ptr--;
  p->mem[LP_STKPTR] = (uint8_t)((p->mem[LP_STKPTR] & 0xE0) | ptr);
  p->mem[LP_TOSL] = (uint8_t)p->stack[ptr];
  p->mem[LP_TOSH] = (uint8_t)((p->stack[ptr] >> 8) & 0x3F);
  return p->stack[ptr];
}

static void accept_interrupt(lp_pic *p) {
  push(p, p->pc);
  /* The hardware saves these registers; RETFIE restores them. */
  p->mem[LP_STATUS_SHAD] = p->mem[LP_STATUS];
  p->mem[LP_WREG_SHAD] = p->mem[LP_WREG];
  p->mem[LP_BSR_SHAD] = p->mem[LP_BSR];
  p->mem[LP_PCLATH_SHAD] = p->mem[LP_PCLATH];
  p->mem[LP_FSR0L_SHAD] = p->mem[LP_FSR0L];
  p->mem[LP_FSR0H_SHAD] = p->mem[LP_FSR0H];
  p->mem[LP_FSR1L_SHAD] = p->mem[LP_FSR1L];
  p->mem[LP_FSR1H_SHAD] = p->mem[LP_FSR1H];
  p->mem[LP_INTCON] &= ~LP_GIE;
  p->pc = 4;
}

static void sfr_write(lp_pic *p, unsigned a, uint8_t v) {
  uint8_t *m = p->mem;
  switch (a) {
    case LP_PCL:
      p->pc = (uint16_t)(((m[LP_PCLATH] & 0x7F) << 8) | v);
      p->pcl_written = true;
      break;
    case LP_INTCON:
      sync_ioc(p); /* IOCIF mirrors IOCBF */
      break;
    case LP_TMR0:
    case LP_OPTION:
      p->t0_presc = 0;
      break;
    case LP_T1CON:
      p->t1_presc = 0;
      break;
    case LP_TMR2:
      p->t2_presc = 0;
      p->t2_postsc = 0;
      break;
    case LP_T2CON:
    case LP_CCP1CON:
    case LP_CCP2CON:
      if (a == LP_T2CON) {
        p->t2_presc = 0;
        p->t2_postsc = 0;
      }
      for (int x = 0; x < 2; x++)
        p->pwm[x] = (m[x ? LP_CCP2CON : LP_CCP1CON] & 0x0C) == 0x0C && (m[LP_T2CON] & LP_TMR2ON) &&
                    m[LP_TMR2] < duty_of(p, x);
      break;
    case LP_SSPBUF:
      /* SPI master mode, Fosc/4, /16 or /64: eight clocks per byte. */
      if ((m[LP_SSPCON1] & LP_SSPEN) && (m[LP_SSPCON1] & 0x0F) <= 2) {
        static const uint8_t clocks[3] = {8, 32, 128};
        if (p->ssp_busy)
          m[LP_SSPCON1] |= 0x80; /* write collision */
        else {
          p->ssp_busy = true;
          m[LP_SSPSTAT] &= (uint8_t)~LP_BF; /* the new reception emptied the buffer */
          p->ssp_tx = v;
          p->ssp_done = p->cycle + clocks[m[LP_SSPCON1] & 3];
        }
      }
      break;
    case LP_TXREG:
      if (m[LP_TXSTA] & LP_TXEN) {
        if (!p->txreg_full && p->cycle >= p->tx_done)
          p->tx_done = p->cycle + p->tx_frame; /* straight into the shift register */
        else {
          p->txreg_full = true;
          p->tx_byte = v;
        }
      }
      break;
    case LP_TXSTA: /* TRMT is read-only */
      /* fall through to the baud rate */
    case LP_SPBRGL:
    case LP_SPBRGH:
    case LP_BAUDCON: {
      /* Ten bit times per character: start, eight data, stop. */
      unsigned baud = m[LP_SPBRGL] | ((m[LP_BAUDCON] & 8 ? m[LP_SPBRGH] : 0) << 8);
      unsigned bit = (m[LP_BAUDCON] & 8 ? 1u : (m[LP_TXSTA] & 4 ? 4u : 16u)) * (baud + 1);
      p->tx_frame = bit * 10;
      break;
    }
    case LP_ADCON0:
      if (!(v & 1))
        p->adc_busy = false;
      else if ((v & 2) && !p->adc_busy) {
        p->adc_busy = true;
        p->adc_channel = (uint8_t)((v >> 2) & 0x1F);
        p->adc_done = p->cycle + ADC_CYCLES;
      }
      break;
    case LP_IOCBF: /* software can only clear the flags */
      sync_ioc(p);
      break;
    default:
      break;
  }
  if ((a >= LP_LATA && a <= LP_LATE) || (a >= LP_TRISA && a <= LP_TRISE) || a == LP_T2CON ||
      a == LP_CCP1CON || a == LP_CCP2CON)
    pins_changed(p);
}

static uint8_t ind_read(lp_pic *p, int n);

static uint8_t rd(lp_pic *p, unsigned a) {
  if (a <= 1) return ind_read(p, (int)a);
  if (a >= LP_PORTA && a <= LP_PORTE) return port_read(p, (int)(a - LP_PORTA));
  if (a == LP_PCL) return (uint8_t)p->pc;
  if (a == LP_PIR1 || a == LP_TXSTA) tx_flags(p);
  if (a == LP_SSPBUF) {
    uint8_t v = p->mem[LP_SSPBUF];
    p->mem[LP_SSPSTAT] &= ~LP_BF; /* the buffer flag clears when it is read */
    return v;
  }
  return p->mem[a];
}

static void ind_write(lp_pic *p, int n, uint8_t v);

static void wr(lp_pic *p, unsigned a, uint8_t v) {
  if (a <= 1) {
    ind_write(p, (int)a, v);
    return;
  }
  if (a >= LP_PORTA && a <= LP_PORTE) a = LP_LATA + (a - LP_PORTA); /* writes reach the latch */
  /* Read-only bits keep their value across a write. */
  switch (a) {
    case LP_STATUS: v = (uint8_t)((p->mem[a] & 0x18) | (v & 0x07)); break; /* nTO, nPD */
    case LP_INTCON: v = (uint8_t)((v & ~(unsigned)LP_IOCIF) | (p->mem[LP_IOCBF] ? LP_IOCIF : 0)); break;
    case LP_PIR1: v &= 0xCF; break; /* TXIF, RCIF */
    case LP_PIR2: v &= 0x97; break;
    case LP_SSPSTAT: v = (uint8_t)((p->mem[a] & LP_BF) | (v & 0xC0)); break; /* BF, UA */
    case LP_TXSTA: v = (uint8_t)((p->mem[a] & LP_TRMT) | (v & ~LP_TRMT)); break;
    case LP_RCSTA: v = (uint8_t)((p->mem[a] & 0x04) | (v & ~0x04)); break; /* FERR */
    case LP_IOCBF: v &= p->mem[a]; break; /* software can only clear the flags */
    default: break;
  }
  p->mem[a] = v;
  sfr_write(p, a, v);
}

/* Beyond the banks, an FSR reaches the 1024 bytes of linear data memory (eighty
   bytes per bank, no common RAM) and, with bit 15 set, program memory. */
#define LINEAR_END (0x2000 + 1024)

static uint8_t ind_read_at(lp_pic *p, unsigned f) {
  if (f == 0 || (f >= 0x1000 && f < 0x2000) || (f >= LINEAR_END && f < 0x8000)) return 0;
  if (f >= 0x8000) { /* program memory: a byte per word, the firmware's tables are RETLW bytes */
    p->pm_indirect = true;
    return (uint8_t)p->prog[f & 0x7FFF];
  }
  if (f >= 0x2000) return p->mem[linear(f)];
  unsigned a = xlate_ind(f);
  return a <= 1 ? 0 : rd(p, a);
}

static void ind_write_at(lp_pic *p, unsigned f, uint8_t v) {
  if (f >= 0x8000) { /* program memory cannot be written through INDF */
    p->pm_indirect = true;
    return;
  }
  unsigned a = f >= 0x2000 ? (f < LINEAR_END ? linear(f) : 0) : xlate_ind(f);
  if (a > 1) wr(p, a, v);
}

static uint8_t ind_read(lp_pic *p, int n) { return ind_read_at(p, fsr(p, n)); }

static void ind_write(lp_pic *p, int n, uint8_t v) { ind_write_at(p, fsr(p, n), v); }

static inline void flag_z(lp_pic *p, unsigned r);

/* MOVIW and MOVWI with the four FSR addressing modes (0x0010-0x001F) and the
   indexed forms k[FSRn] (0x3F00-0x3FFF, six-bit signed offset). */
static void movi(lp_pic *p, unsigned op) {
  int n, k;
  if (op >= 0x100) { /* indexed */
    n = (int)((op >> 6) & 1);
    k = op & 0x3F;
    if (k >= 32) k -= 64;
  } else {
    n = (int)((op >> 2) & 1);
    unsigned mode = op & 3;
    if (mode < 2) set_fsr(p, n, (uint16_t)(fsr(p, n) + (mode ? -1 : 1)));
    k = 0;
  }
  unsigned at = (uint16_t)(fsr(p, n) + k);
  if (op & (op >= 0x100 ? 0x80u : 8u)) ind_write_at(p, at, p->mem[LP_WREG]);
  else {
    p->mem[LP_WREG] = ind_read_at(p, at);
    flag_z(p, p->mem[LP_WREG]);
  }
  if (op < 0x100 && (op & 3) >= 2) set_fsr(p, n, (uint16_t)(fsr(p, n) + ((op & 3) == 3 ? -1 : 1)));
}

static inline void flag_z(lp_pic *p, unsigned r) {
  p->mem[LP_STATUS] = (uint8_t)((p->mem[LP_STATUS] & ~4u) | (r ? 0 : 4));
}

static inline unsigned add(unsigned x, unsigned y, unsigned carry, uint8_t *status) {
  unsigned sum = x + y + carry;
  *status = (uint8_t)((*status & ~3u) | (sum >> 8) | ((((x & 0xF) + (y & 0xF) + carry) >> 4) << 1));
  return sum & 0xFF;
}

static inline unsigned sub(unsigned x, unsigned y, unsigned borrow, uint8_t *status) {
  return add(x, ~y & 0xFF, borrow ? 0u : 1u, status); /* x - y - borrow */
}

/* kind 0: RRF, 1: RLF, 2: LSLF, 3: LSRF, 4: ASRF */
static inline unsigned shift(lp_pic *p, unsigned x, int kind) {
  unsigned carry = p->mem[LP_STATUS] & 1, out, c = 0;
  switch (kind) {
    case 0: c = x & 1; out = (x >> 1) | (carry << 7); break;
    case 1: c = x >> 7; out = (x << 1) | carry; break;
    case 2: c = x >> 7; out = x << 1; break;
    case 3: c = x & 1; out = x >> 1; break;
    default: c = x & 1; out = (x >> 1) | (x & 0x80); break;
  }
  p->mem[LP_STATUS] = (uint8_t)((p->mem[LP_STATUS] & ~1u) | c);
  return out & 0xFF;
}

/* A skipped instruction is a NOP; skipping a GOTO, CALL, return or branch
   takes the cycle that instruction would have needed. */
static bool skip(lp_pic *p) {
  uint16_t n = p->prog[p->pc];
  p->pc = (uint16_t)((p->pc + 1) & 0x7FFF);
  if (n < 0x1000) return n == 8 || n == 9 || n == 0x0A || n == 0x0B;
  return (n >> 11) == 4 || (n >> 11) == 5 || (n >> 9) == 0x19 || (n >> 8) == 0x34;
}

static inline uint8_t finish(lp_pic *p, bool two) {
  if (p->pcl_written) {
    p->pcl_written = false;
    two = true;
  }
  if (p->pm_indirect) { /* an INDF access with FSR bit 15 set reaches program memory and takes a second cycle */
    p->pm_indirect = false;
    two = true;
  }
  return (uint8_t)(two ? 2 : 1);
}

/* One instruction; returns the instruction clock cycles it took. */
static uint8_t step(lp_pic *p) {
  uint16_t op = p->prog[p->pc];
  uint8_t *m = p->mem;
  unsigned f = op & 0x7F, d = !(op & 0x80), a, r; /* d: the result goes to W (d = 0 in the encoding) */
  bool two = false;
  p->pc = (uint16_t)((p->pc + 1) & 0x7FFF);
  if (op >= 0x1000) {
    switch (op >> 11) {
      case 0:
      case 1:
      case 2:
      case 3: { /* BCF, BSF, BTFSC, BTFSS */
        unsigned kind = (op >> 10) & 3, bit = 1u << ((op >> 7) & 7);
        a = addr(p, f);
        if (kind < 2) a = rmw(a); /* the tests read the pins; the writes reach the latch */
        r = rd(p, a);
        if (kind < 2)
          wr(p, a, (uint8_t)(kind ? r | bit : r & ~bit));
        else if (kind == 2 ? !(r & bit) : (r & bit)) /* BTFSC skips on clear, BTFSS on set */
          two = skip(p);
        break;
      }
      case 4: /* CALL */
        push(p, p->pc);
        two = true;
        /* fall through */
      case 5: /* GOTO and CALL: PCLATH<6:3> pick the 2K page */
        two = true;
        p->pc = (uint16_t)((((m[LP_PCLATH] >> 3) & 0xF) << 11) | (op & 0x7FF));
        break;
      default: /* 6 and 7: operations on W and a literal */
        switch (op >> 8) {
          case 0x30: m[LP_WREG] = (uint8_t)op; break; /* MOVLW */
          case 0x31:
            if (op & 0x80)
              m[LP_PCLATH] = (uint8_t)(op & 0x7F); /* MOVLP */
            else { /* ADDFSR */
              int n = (op >> 6) & 1, k = op & 0x3F;
              set_fsr(p, n, (uint16_t)(fsr(p, n) + (k & 0x20 ? k - 64 : k)));
            }
            break;
          case 0x32:
          case 0x33: { /* BRA: signed nine-bit offset */
            int n = op & 0x1FF;
            p->pc = (uint16_t)((p->pc + (n & 0x100 ? n - 0x200 : n)) & 0x7FFF);
            two = true;
            break;
          }
          case 0x34: m[LP_WREG] = (uint8_t)op; p->pc = pop(p); two = true; break; /* RETLW */
          case 0x35:
          case 0x36:
          case 0x37: /* LSLF, LSRF, ASRF: carry only */
            a = addr(p, f);
            if (!d) a = rmw(a); /* only a write to the file reaches the latch */
            r = shift(p, rd(p, a), (int)((op >> 8) - 0x35 + 2));
            if (d) m[LP_WREG] = (uint8_t)r; else wr(p, a, (uint8_t)r);
            break;
          case 0x38: m[LP_WREG] |= (uint8_t)op; flag_z(p, m[LP_WREG]); break; /* IORLW */
          case 0x39: m[LP_WREG] &= (uint8_t)op; flag_z(p, m[LP_WREG]); break; /* ANDLW */
          case 0x3A: m[LP_WREG] ^= (uint8_t)op; flag_z(p, m[LP_WREG]); break; /* XORLW */
          case 0x3B:
          case 0x3D: { /* SUBWFB, ADDWFC */
            a = addr(p, f);
            if (!d) a = rmw(a);
            r = (op >> 8) == 0x3B ? sub(rd(p, a), m[LP_WREG], m[LP_STATUS] & 1 ? 0u : 1u, &m[LP_STATUS])
                                  : add(rd(p, a), m[LP_WREG], m[LP_STATUS] & 1, &m[LP_STATUS]);
            flag_z(p, r);
            if (d) m[LP_WREG] = (uint8_t)r; else wr(p, a, (uint8_t)r);
            break;
          }
          case 0x3C: /* SUBLW */
            r = sub(op & 0xFF, m[LP_WREG], 0, &m[LP_STATUS]);
            m[LP_WREG] = (uint8_t)r;
            flag_z(p, r);
            break;
          case 0x3E: /* ADDLW */
            r = add(m[LP_WREG], op & 0xFF, 0, &m[LP_STATUS]);
            m[LP_WREG] = (uint8_t)r;
            flag_z(p, r);
            break;
          default: /* 0x3F: MOVIW k[FSRn], MOVWI k[FSRn] */
            movi(p, op);
            break;
        }
        break;
    }
    return finish(p, two);
  }
  switch (op >> 8) {
    unsigned kind;
    case 0x00:
      if (op & 0x80) { /* MOVWF */
        wr(p, addr(p, f), m[LP_WREG]);
        break;
      }
      switch (op) {
        case 0x0001: lp_pic_reset(p); break; /* RESET keeps RAM and program memory */
        case 0x0008: p->pc = pop(p); two = true; break; /* RETURN */
        case 0x0009: /* RETFIE */
          p->pc = pop(p);
          m[LP_STATUS] = m[LP_STATUS_SHAD];
          m[LP_WREG] = m[LP_WREG_SHAD];
          m[LP_BSR] = m[LP_BSR_SHAD];
          m[LP_PCLATH] = m[LP_PCLATH_SHAD];
          m[LP_FSR0L] = m[LP_FSR0L_SHAD];
          m[LP_FSR0H] = m[LP_FSR0H_SHAD];
          m[LP_FSR1L] = m[LP_FSR1L_SHAD];
          m[LP_FSR1H] = m[LP_FSR1H_SHAD];
          m[LP_INTCON] |= LP_GIE;
          two = true;
          break;
        case 0x000A: /* CALLW: the computed address comes from W */
          push(p, p->pc);
          p->pc = (uint16_t)(((m[LP_PCLATH] & 0x7F) << 8) | m[LP_WREG]);
          two = true;
          break;
        case 0x000B: /* BRW */
          p->pc = (uint16_t)((p->pc + (int8_t)m[LP_WREG]) & 0x7FFF);
          two = true;
          break;
        case 0x0062: m[LP_OPTION] = m[LP_WREG]; p->t0_presc = 0; break; /* OPTION */
        case 0x0063: /* SLEEP */
          if (enabled_interrupt(p)) m[LP_STATUS] |= 0x18; /* a pending interrupt makes it a NOP */
          else {
            p->sleeping = true;
            m[LP_STATUS] = (uint8_t)((m[LP_STATUS] | 0x10) & ~0x08);
          }
          break;
        case 0x0064: m[LP_STATUS] |= 0x10; break; /* CLRWDT */
        default:
          if ((op & 0xF0) == 0x10)
            movi(p, op);
          else if ((op & 0xE0) == 0x20)
            m[LP_BSR] = (uint8_t)(op & 0x1F); /* MOVLB */
          else if ((op & 0xF8) == 0x60) { /* TRIS f */
            static const unsigned tris[3] = {LP_TRISA, LP_TRISB, LP_TRISC};
            if ((op & 7) < 3) wr(p, tris[op & 7], m[LP_WREG]);
          }
          break; /* the remaining words are NOP */
      }
      break;
    case 0x01: /* CLRF */
      if (op & 0x80) {
        wr(p, addr(p, f), 0);
        m[LP_STATUS] |= 4;
      }
      break;
    default:
#define STORE(d, a, r)                                                                                       \
  if (d) m[LP_WREG] = (uint8_t)(r);                                                                          \
  else wr(p, a, (uint8_t)(r))
      a = addr(p, f);
      if (!d) a = rmw(a);
      r = rd(p, a);
      kind = (op >> 8) - 2;
      switch (kind) {
        case 0: r = sub(r, m[LP_WREG], 0, &m[LP_STATUS]); flag_z(p, r); STORE(d, a, r); break; /* SUBWF */
        case 1: r = (r - 1) & 0xFF; flag_z(p, r); STORE(d, a, r); break; /* DECF */
        case 2: r |= m[LP_WREG]; flag_z(p, r); STORE(d, a, r); break; /* IORWF */
        case 3: r &= m[LP_WREG]; flag_z(p, r); STORE(d, a, r); break; /* ANDWF */
        case 4: r ^= m[LP_WREG]; flag_z(p, r); STORE(d, a, r); break; /* XORWF */
        case 5: r = add(r, m[LP_WREG], 0, &m[LP_STATUS]); flag_z(p, r); STORE(d, a, r); break; /* ADDWF */
        case 6: flag_z(p, r); if (d) m[LP_WREG] = (uint8_t)r; break; /* MOVF */
        case 7: r = ~r & 0xFF; flag_z(p, r); STORE(d, a, r); break; /* COMF */
        case 8: r = (r + 1) & 0xFF; flag_z(p, r); STORE(d, a, r); break; /* INCF */
        case 9: /* DECFSZ */
        case 13: /* INCFSZ */
          r = (r + (kind == 9 ? -1 : 1)) & 0xFF;
          STORE(d, a, r);
          if (!r) two = skip(p);
          break;
        case 10: r = shift(p, r, 0); STORE(d, a, r); break; /* RRF */
        case 11: r = shift(p, r, 1); STORE(d, a, r); break; /* RLF */
        case 12: r = (r >> 4) | (r << 4); STORE(d, a, r); break; /* SWAPF: no flags */
        default: break;
      }
#undef STORE
      break;
  }
  return finish(p, two);
}

static void timer1_tick(lp_pic *p) {
  unsigned t = (p->mem[LP_TMR1L] | (p->mem[LP_TMR1H] << 8)) + 1;
  if (t & 0x10000) p->mem[LP_PIR1] |= LP_TMR1IF;
  p->mem[LP_TMR1L] = (uint8_t)t;
  p->mem[LP_TMR1H] = (uint8_t)(t >> 8);
}

static void timer1_edges(lp_pic *p, uint32_t edges) {
  unsigned presc = 1u << ((p->mem[LP_T1CON] >> 4) & 3);
  while (edges--) {
    if (++p->t1_presc >= presc) {
      p->t1_presc = 0;
      timer1_tick(p);
    }
  }
}

static bool timer1_runs_in_sleep(const lp_pic *p) {
  /* Only an unsynchronized external clock keeps Timer1 running in sleep. */
  return p->t1cki_hz && (p->mem[LP_T1CON] & LP_TMR1ON) && (p->mem[LP_T1CON] >> 6) == 2 && (p->mem[LP_T1CON] & 4);
}

static void timer0_clock(lp_pic *p, uint32_t dt) {
  unsigned option = p->mem[LP_OPTION];
  if (option & 0x20) return; /* T0CKI: the LP board does not drive it */
  if (option & 0x08) { /* prescaler assigned to the watchdog */
    while (dt--)
      if (++p->mem[LP_TMR0] == 0) p->mem[LP_INTCON] |= LP_TMR0IF;
    return;
  }
  unsigned ratio = (option & 7) ? 2u << (option & 7) : 256;
  p->t0_presc += dt;
  while (p->t0_presc >= ratio) {
    p->t0_presc -= ratio;
    if (++p->mem[LP_TMR0] == 0) p->mem[LP_INTCON] |= LP_TMR0IF;
  }
}

static void timer2_clock(lp_pic *p, uint32_t dt) {
  static const unsigned presc[4] = {1, 4, 16, 64};
  uint8_t *m = p->mem;
  if (!(m[LP_T2CON] & LP_TMR2ON)) return;
  unsigned ratio = presc[m[LP_T2CON] & 3];
  p->t2_presc += dt;
  while (p->t2_presc >= ratio) {
    p->t2_presc -= ratio;
    unsigned char was = (unsigned char)(p->pwm[0] | p->pwm[1] << 1);
    if (m[LP_TMR2] >= m[LP_PR2]) { /* the period ends on the next increment */
      m[LP_TMR2] = 0;
      if (++p->t2_postsc > ((m[LP_T2CON] >> 3) & 15)) {
        p->t2_postsc = 0;
        m[LP_PIR1] |= LP_TMR2IF;
      }
      for (int x = 0; x < 2; x++) { /* duty latches; the output goes high */
        p->duty[x] = (uint16_t)duty_of(p, x);
        p->pwm[x] = (m[x ? LP_CCP2CON : LP_CCP1CON] & 0x0C) == 0x0C && p->duty[x] != 0;
      }
    } else
      m[LP_TMR2]++;
    for (int x = 0; x < 2; x++)
      if (p->pwm[x] && m[LP_TMR2] == p->duty[x]) p->pwm[x] = 0; /* compare match */
    if (was != (unsigned char)(p->pwm[0] | p->pwm[1] << 1)) pins_changed(p);
  }
}

static void tick(lp_pic *p, uint32_t dt) {
  uint8_t *m = p->mem;
  p->cycle += dt;
  timer0_clock(p, dt);
  timer2_clock(p, dt);
  unsigned t1 = m[LP_T1CON];
  if (p->t1cki_hz) { /* T1CKI keeps its own time; CLKOUT from the clock chip */
    p->t1cki_phase += (uint64_t)dt * p->t1cki_hz;
    uint64_t edges = p->t1cki_phase / CYCLES_PER_SEC;
    p->t1cki_phase -= edges * CYCLES_PER_SEC;
    if (edges && (t1 & LP_TMR1ON) && (t1 >> 6) == 2) timer1_edges(p, (uint32_t)edges);
  }
  if ((t1 & LP_TMR1ON) && !(t1 >> 6)) { /* instruction clock */
    unsigned presc = 1u << ((t1 >> 4) & 3);
    p->t1_presc += dt;
    while (p->t1_presc >= presc) {
      p->t1_presc -= presc;
      timer1_tick(p);
    }
  }
  if (p->ssp_busy && p->cycle >= p->ssp_done) {
    p->ssp_busy = false;
    p->mem[LP_SSPBUF] = p->hooks.spi ? p->hooks.spi(p, p->ssp_tx) : 0xFF;
    p->mem[LP_SSPSTAT] |= LP_BF;
    p->mem[LP_PIR1] |= LP_SSPIF;
  }
  if (p->adc_busy && p->cycle >= p->adc_done) {
    p->adc_busy = false;
    unsigned result = p->hooks.adc ? p->hooks.adc(p, p->adc_channel) & 0x3FF : 0;
    p->mem[LP_ADRESL] = (uint8_t)result;
    p->mem[LP_ADRESH] = (uint8_t)(result >> 8);
    p->mem[LP_ADCON0] &= ~0x02;
    p->mem[LP_PIR1] |= LP_ADIF;
  }
  if (p->txreg_full && p->cycle >= p->tx_done) { /* the shift register took the waiting byte */
    p->txreg_full = false;
    p->tx_done = p->cycle + p->tx_frame;
    if (p->hooks.serial) p->hooks.serial(p, p->tx_byte);
  }
}

/* Time passes while the microcontroller sleeps. Timer1's external clock is
   the only source that can end the sleep from inside the chip. */
static uint32_t sleep_advance(lp_pic *p, uint32_t budget) {
  if (!timer1_runs_in_sleep(p)) {
    p->cycle += budget;
    return budget;
  }
  uint32_t used = 0;
  while (used < budget && p->sleeping) {
    uint64_t to_edge = (CYCLES_PER_SEC - p->t1cki_phase + p->t1cki_hz - 1) / p->t1cki_hz;
    uint32_t chunk = to_edge > budget - used ? budget - used : (uint32_t)to_edge;
    used += chunk;
    p->cycle += chunk;
    p->t1cki_phase += (uint64_t)chunk * p->t1cki_hz;
    if (p->t1cki_phase >= CYCLES_PER_SEC) {
      p->t1cki_phase -= CYCLES_PER_SEC;
      timer1_edges(p, 1);
      if ((p->mem[LP_INTCON] & LP_PEIE) && (p->mem[LP_PIE1] & LP_TMR1IE) && (p->mem[LP_PIR1] & LP_TMR1IF))
        wake(p);
    }
  }
  return used;
}

void lp_pic_run(lp_pic *p, uint32_t cycles) {
  p->balance += cycles;
  while (p->balance > 0) {
    if (p->sleeping) {
      p->balance -= sleep_advance(p, p->balance > 0x7FFFFFFF ? 0x7FFFFFFFu : (uint32_t)p->balance);
      continue;
    }
    uint8_t cost;
    if ((p->mem[LP_INTCON] & LP_GIE) && enabled_interrupt(p)) {
      accept_interrupt(p);
      cost = 2;
    } else {
      if (p->hooks.trace) p->hooks.trace(p, p->pc);
      cost = step(p);
    }
    tick(p, cost);
    p->balance -= cost;
  }
}

void lp_pic_set_pins(lp_pic *pic, int port, uint8_t level, uint8_t mask) {
  if (port < 0 || port > 4) return;
  unsigned old = pic->pins[port];
  unsigned now = (old & ~(unsigned)mask) | (level & mask);
  pic->pins[port] = (uint8_t)now;
  if (port != 1 || now == old) return;
  unsigned changed = old ^ now, rising = changed & now, falling = changed & old;
  unsigned flags = (rising & pic->mem[LP_IOCBP]) | (falling & pic->mem[LP_IOCBN]);
  if (flags) {
    pic->mem[LP_IOCBF] |= (uint8_t)flags;
    sync_ioc(pic);
  }
  unsigned edge = (pic->mem[LP_OPTION] & 0x40) ? rising : falling; /* INTEDG */
  if (edge & 1) pic->mem[LP_INTCON] |= LP_INTF;
  if (pic->sleeping && enabled_interrupt(pic)) wake(pic);
}

/* The RESET instruction and MCLR leave the general-purpose registers alone;
   only the special function registers start over. */
static bool is_gpr(unsigned a) {
  static const unsigned sfr[][2] = {{0x000, 0x01F}, {0x08C, 0x09F}, {0x10C, 0x11F}, {0x18C, 0x19F}, {0x20D, 0x217},
                                    {0x291, 0x29A}, {0x394, 0x396}, {0xFE4, 0xFEF}};
  for (unsigned i = 0; i < sizeof sfr / sizeof sfr[0]; i++)
    if (a >= sfr[i][0] && a <= sfr[i][1]) return false;
  return true;
}

void lp_pic_reset(lp_pic *p) {
  lp_pic_hooks hooks = p->hooks;
  void *owner = p->owner;
  uint32_t hz = p->t1cki_hz;
  int64_t balance = p->balance;
  uint8_t pins[5];
  static uint8_t ram[LP_PIC_RAM];
  memcpy(pins, p->pins, sizeof pins);
  for (unsigned a = 0; a < LP_PIC_RAM; a++) ram[a] = is_gpr(a) ? p->mem[a] : 0;
  memset(p->mem, 0, sizeof *p - offsetof(lp_pic, mem));
  memcpy(p->mem, ram, LP_PIC_RAM);
  memcpy(p->pins, pins, sizeof pins);
  p->hooks = hooks;
  p->owner = owner;
  p->t1cki_hz = hz;
  p->balance = balance;
  p->mem[LP_STATUS] = 0x18; /* nTO and nPD */
  p->mem[LP_TRISA] = p->mem[LP_TRISB] = p->mem[LP_TRISC] = p->mem[LP_TRISD] = p->mem[LP_TRISE] = 0xFF;
  p->mem[LP_OPTION] = 0xFF;
  p->mem[LP_PIR1] = LP_TXIF; /* the transmitter is empty */
  p->mem[LP_TXSTA] = LP_TRMT;
}

void lp_pic_init(lp_pic *pic) {
  memset(pic, 0, sizeof *pic);
  lp_pic_reset(pic);
}
