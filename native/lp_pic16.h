/* SPDX-License-Identifier: GPL-2.0-or-later */
#ifndef LP_PIC16_H
#define LP_PIC16_H
/* PIC16F1519 instruction set and the on-chip peripherals that the Panamatik
   LP firmware (third_party/panamatik, HP25LP111.hex) uses. The board in
   panamatik.c supplies the pins, the SPI bus and the analog inputs through
   the hooks below. Everything a reset keeps is in lp_pic, so the structure
   is a complete snapshot of the microcontroller. */
#include <stdbool.h>
#include <stdint.h>

enum { LP_PIC_WORDS = 0x8000 }; /* 32K fourteen-bit program words */
enum { LP_PIC_RAM = 0x1000 };   /* banked data space: banks 0-14 at 0x000, bank 31 at 0xF80 */

/* Special function registers at their banked addresses. */
enum {
  LP_INDF0 = 0x000, LP_INDF1 = 0x001, LP_PCL = 0x002, LP_STATUS = 0x003,
  LP_FSR0L = 0x004, LP_FSR0H = 0x005, LP_FSR1L = 0x006, LP_FSR1H = 0x007,
  LP_BSR = 0x008, LP_WREG = 0x009, LP_PCLATH = 0x00A, LP_INTCON = 0x00B,
  LP_PORTA = 0x00C, LP_PORTB = 0x00D, LP_PORTC = 0x00E, LP_PORTD = 0x00F, LP_PORTE = 0x010,
  LP_PIR1 = 0x011, LP_PIR2 = 0x012, LP_TMR0 = 0x015, LP_TMR1L = 0x016, LP_TMR1H = 0x017,
  LP_T1CON = 0x018, LP_TMR2 = 0x01A, LP_PR2 = 0x01B, LP_T2CON = 0x01C,
  LP_TRISA = 0x08C, LP_TRISB = 0x08D, LP_TRISC = 0x08E, LP_TRISD = 0x08F, LP_TRISE = 0x090,
  LP_PIE1 = 0x091, LP_PIE2 = 0x092, LP_OPTION = 0x095, LP_PCON = 0x096, LP_OSCCON = 0x099,
  LP_ADRESL = 0x09B, LP_ADRESH = 0x09C, LP_ADCON0 = 0x09D, LP_ADCON1 = 0x09E,
  LP_LATA = 0x10C, LP_LATB = 0x10D, LP_LATC = 0x10E, LP_LATD = 0x10F, LP_LATE = 0x110,
  LP_RCREG = 0x199, LP_TXREG = 0x19A, LP_SPBRGL = 0x19B, LP_SPBRGH = 0x19C,
  LP_RCSTA = 0x19D, LP_TXSTA = 0x19E, LP_BAUDCON = 0x19F,
  LP_SSPBUF = 0x211, LP_SSPSTAT = 0x214, LP_SSPCON1 = 0x215,
  LP_CCPR1L = 0x291, LP_CCPR1H = 0x292, LP_CCP1CON = 0x293,
  LP_CCPR2L = 0x298, LP_CCPR2H = 0x299, LP_CCP2CON = 0x29A,
  LP_IOCBP = 0x394, LP_IOCBN = 0x395, LP_IOCBF = 0x396,
  LP_STATUS_SHAD = 0xFE4, LP_WREG_SHAD = 0xFE5, LP_BSR_SHAD = 0xFE6, LP_PCLATH_SHAD = 0xFE7,
  LP_FSR0L_SHAD = 0xFE8, LP_FSR0H_SHAD = 0xFE9, LP_FSR1L_SHAD = 0xFEA, LP_FSR1H_SHAD = 0xFEB,
  LP_STKPTR = 0xFED, LP_TOSL = 0xFEE, LP_TOSH = 0xFEF
};

/* Interrupt enable and flag positions. */
#define LP_IOCIF 0x01
#define LP_INTF 0x02
#define LP_TMR0IF 0x04
#define LP_IOCIE 0x08
#define LP_INTE 0x10
#define LP_TMR0IE 0x20
#define LP_PEIE 0x40
#define LP_GIE 0x80
#define LP_TMR1IF 0x01
#define LP_TMR2IF 0x02
#define LP_SSPIF 0x08
#define LP_TXIF 0x10
#define LP_ADIF 0x40
#define LP_TMR1IE 0x01
#define LP_TMR2IE 0x02
#define LP_TMR1ON 0x01
#define LP_TMR2ON 0x04
#define LP_SSPEN 0x20
#define LP_BF 0x01
#define LP_TXEN 0x20
#define LP_TRMT 0x02

typedef struct lp_pic lp_pic;

typedef struct lp_pic_hooks {
  /* A port latch, a timer or a PWM pin changed: observe the display
     multiplexing, the chip enables, the buzzer and the infrared LED. */
  void (*pins)(lp_pic *pic);
  /* One byte shifted on the SPI bus; returns the byte the selected device
     (the SST25 flash or the PCF2127 clock) sent back. */
  uint8_t (*spi)(lp_pic *pic, uint8_t out);
  /* Result of an analog conversion, 10 bits, when it completes. */
  uint16_t (*adc)(lp_pic *pic, unsigned channel);
  /* A byte left the serial transmitter. */
  void (*serial)(lp_pic *pic, uint8_t byte);
  /* Optional instruction trace (PC before the instruction). */
  void (*trace)(lp_pic *pic, uint16_t pc);
} lp_pic_hooks;

struct lp_pic {
  uint16_t prog[LP_PIC_WORDS];
  uint8_t mem[LP_PIC_RAM];
  lp_pic_hooks hooks;
  void *owner;            /* the board, for the hooks */
  uint16_t pc;
  uint64_t cycle;         /* instruction clock cycles since reset */
  uint8_t pins[5];        /* levels the board drives onto PORTA..PORTE inputs */
  uint8_t pwm[2];         /* CCP1 (RC2) and CCP2 (RC1) output levels */
  uint16_t stack[31];
  bool sleeping, pcl_written, pm_indirect;
  bool ssp_busy, adc_busy, txreg_full;
  uint8_t ssp_tx, adc_channel, tx_byte;
  uint64_t ssp_done, adc_done, tx_done;
  uint32_t tx_frame;      /* cycles of one serial character */
  uint32_t t0_presc, t1_presc;
  uint8_t t2_presc, t2_postsc;
  uint16_t duty[2];       /* PWM duty latched at the start of each period */
  uint32_t t1cki_hz;      /* Timer1 external clock frequency on T1CKI */
  uint64_t t1cki_phase;   /* 1/4000000 cycle units of that clock */
  int64_t balance;        /* instruction clock cycles owed to the next run */
};

/* Power-on reset: registers at their reset values, RAM zero, PC at 0.
   Load the program words before the first run. */
void lp_pic_init(lp_pic *pic);
/* MCLR: the registers return to their reset values; RAM and program stay. */
void lp_pic_reset(lp_pic *pic);

/* Run for the given number of instruction clock cycles (Fosc/4). Sleep
   consumes the time without executing instructions. A budget smaller than
   one instruction is carried over to the next call. */
void lp_pic_run(lp_pic *pic, uint32_t cycles);

/* The board changes the level of input pins of a port (mask selects the
   bits). Interrupt-on-change and the INT edge are detected here and an
   enabled interrupt ends a sleep. */
void lp_pic_set_pins(lp_pic *pic, int port, uint8_t level, uint8_t mask);

#endif
