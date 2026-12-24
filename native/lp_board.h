/* SPDX-License-Identifier: GPL-2.0-or-later */
#ifndef LP_BOARD_H
#define LP_BOARD_H
/* The Panamatik Low Power board around its PIC16F1519: the SST25PF040
   flash that holds Panamatik's calculator ROMs, key tables, texts and the
   user's programs, the PCF2127 real-time clock with its timestamp input on
   the power switch, the keyboard matrix, the multiplexed LED display, the
   infrared printing diode and the buzzer. The firmware in the PIC is
   Bernhard Emese's, unmodified (third_party/panamatik). */
#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>
#include "lp_pic16.h"

/* The Woodstock and the Spice board carry the same parts (PIC16F1519, SST25PF040T flash,
   PCF2127 clock); they differ in how the display, the keyboard and the chip enables are
   wired to the microcontroller, and in the firmware (third_party/panamatik). */
typedef enum { LP_WOODSTOCK = 0, LP_SPICE = 1 } lp_wiring;

enum { LP_FLASH_SIZE = 0x80000 }; /* SST25PF040T: eight 64K pages */
enum { LP_RTC_REGS = 0x20 };      /* PCF2127 registers 00h to 1Fh */
/* The firmware notes the calculator it runs in its workspace (flash page 6,
   0xF003); a switch from its menu writes the new one there. */
enum { LP_TYPE_ADDRESS = 6 * 0x10000 + 0xF003, LP_TYPE_SECTOR = LP_TYPE_ADDRESS / 0x1000,
       LP_SPICE_FIRST = 5, LP_SPICE_TYPES = 6, /* the Spice firmware's calculators 5 to 10: HP-31E, 32E, 33, 34, 37E, 38 */
       LP_FIRMWARE_TYPES = 17 /* the Woodstock firmware's calculator numbers: 0-4 Woodstock, 5-10 Spice, 11-16 */ };

/* The firmware's user flags (LP manual p. 31) in the microcontroller's RAM: bit 0 is Sleep mode
   (automatic sleep after one or five minutes without a key). Both firmwares keep them there. */
enum { LP_USER_FLAGS = 0x4D0, LP_SLEEP_MODE = 0x01 };
/* The calculator the firmware runs (DefaultTypeNr, in the microcontroller's RAM in both
   firmwares): it changes at once on the model menu; the workspace copy (LP_TYPE_ADDRESS)
   follows when the firmware saves its settings. */
enum { LP_RUNNING = 0x4D3 };
/* The firmware's model list (FLASHINFO, flash 0x4000: one BCD byte per calculator number,
   21 22 25 27 29 31 ... 80) and its logo text (text 29 at TEXTPAGE 3, FTEXTADDR 0x7C00, twelve
   characters: "  HP-00E LP " or " HP-00E SLP "), which ShowLogo fills with the number. */
enum { LP_MODEL_LIST = 0x4000, LP_LOGO_TEXT = 3 * 0x10000 + 0x7C00 + 29 * 12, LP_TEXT_SIZE = 12 };

/* The real-time clock keeps its registers here; the time itself is the host
   clock plus an offset, so it keeps running while nothing is emulated. */
typedef struct lp_rtc {
  uint8_t reg[LP_RTC_REGS];
  double offset; /* clock seconds = host seconds + offset */
} lp_rtc;

typedef struct lp_board lp_board;

typedef struct lp_board_hooks {
  /* Seconds since 1970 on the host. */
  double (*clock)(void *ref);
  /* One printed line without its line feed. */
  void (*printed)(void *ref, const uint8_t *line, size_t length);
  /* Every byte the infrared diode sent, for a printer on the network. */
  void (*infrared)(void *ref, uint8_t byte);
  /* The buzzer turned on at a frequency or off. */
  void (*sound)(void *ref, bool on, unsigned hz);
  /* The firmware has just set the whole clock (it does at every start: 1 January 2000,
     midnight, as on a board whose battery was changed). */
  void (*clock_init)(void *ref);
} lp_board_hooks;

struct lp_board {
  lp_pic pic;
  uint8_t *flash; /* LP_FLASH_SIZE bytes */
  lp_rtc *rtc;
  lp_board_hooks hooks;
  void *ref;
  lp_wiring wiring;
  /* The serial bus: each device counts the bytes of its own transaction,
     which runs from its chip enable going low to going high. */
  /* SST25PF040 */
  struct {
    bool selected;
    unsigned pos;
    uint8_t command, status;
    unsigned count;
    uint32_t address;
    uint8_t data[256];
    uint64_t busy_until;
    uint64_t active_until; /* a program or erase command ran lately */
  } sst;
  /* PCF2127 */
  struct {
    bool selected, read;
    unsigned pos, address;
  } clk;
  /* what the calculator case wires to the board */
  uint8_t keys[13]; /* bit 1 << column while that key is down; rows 1-12, columns 1-5 */
  unsigned ts;      /* TS pin: 0 = ON (ground), 1 = OFF (mid level), 2 = supply */
  bool run;         /* RA4: the PRGM/RUN or trigonometric switch, 1 = right */
  /* the display, as the interrupt multiplexes it */
  struct {
    uint8_t segments[12], row, lata, latd;
    bool fresh;      /* a row was selected since the last segment write */
    uint64_t driven; /* cycle of the last segment write */
    /* Spice wiring: the firmware lights one digit at a time with the segments spread over
       three ports; a digit counts when its selection ends. */
    uint8_t slot;      /* the digit now selected, 1 + its position, 0 for none */
    uint16_t pattern;  /* segments a-g, dp, comma (bit 8) of that digit as the pins show them */
    uint16_t comma;    /* bit p: the comma of position p is lit */
    uint64_t since;    /* cycle that digit was selected */
  } display;
  /* the infrared diode and the buzzer */
  struct {
    bool active, buzzer, level;
    uint64_t start, edge; /* frame start, last carrier edge */
    uint32_t slots;       /* half-bits that carried a burst */
    uint8_t line[48];
    unsigned length;
  } ir;
  /* The calculator the firmware last recorded in its workspace (lp_board_running is the
     one it runs now). The Woodstock firmware numbers them 0 = HP-21, 1 = HP-22, 2 = HP-25
     and 25C, 3 = HP-27, 4 = HP-29C, 5 to 10 the Spice calculators (as the Spice firmware
     does: 5 = HP-31E, 6 = HP-32E, 7 = HP-33, 8 = HP-34C, 9 = HP-37E, 10 = HP-38), and
     11 = HP-67E, 12 = HP-35E, 13 = HP-45E, 14 = HP-55E, 15 = HP-70E, 16 = HP-80E. */
  unsigned type;
  uint64_t writes; /* finished flash programs and erases */
  /* What the microcontroller measures (lp_board_set_sensors): the supply in volts and the
     chip's temperature in degrees Celsius. */
  double volts, celsius;
  double clock_seen; /* host time of the last lp_board_run, 0 before the first */
};

/* Zeroes the board. The flash and the clock are shared objects the caller
   owns (one flash and one clock serve every LP session of the app). */
void lp_board_init(lp_board *b, uint8_t *flash, lp_rtc *rtc, lp_board_hooks hooks, void *ref, lp_wiring wiring);
/* Power-on or MCLR: the bootloader and firmware start from the reset vector. */
void lp_board_reset(lp_board *b);
/* Runs the microcontroller for a number of instruction clock cycles and
   services the clock, the buzzer and the infrared receiver. */
void lp_board_run(lp_board *b, uint32_t cycles);
/* True while the firmware is writing the flash (copying programs and
   calculator workspaces): the emulation may run it faster than the board. */
bool lp_board_flash_active(const lp_board *b);
/* True while the firmware sleeps (the power switch is off or it idled). */
bool lp_board_asleep(const lp_board *b);
/* The lit digits, left to right (bit 0 = a ... bit 6 = g, bit 7 = decimal point,
   bit 8 = comma). The Woodstock board has twelve digits; the Spice board has the sign
   digit first, then ten digits. False and all dark when the multiplexing stopped. */
bool lp_board_display(const lp_board *b, uint16_t segments[12]);
/* A key of the matrix (rows 1-7 are used, columns 1-5). */
void lp_board_key(lp_board *b, int row, int column, bool down);
void lp_board_set_run(lp_board *b, bool run);
/* The power switch: on grounds TS, off leaves it at the mid level. */
void lp_board_set_power(lp_board *b, bool on);

/* The supply voltage and the temperature the microcontroller measures. Each board starts
   with 3.00 V and 20 degrees Celsius. */
void lp_board_set_sensors(lp_board *b, double volts, double celsius);

/* Clock time for a host time. */
double lp_rtc_time(const lp_rtc *rtc, double now);
void lp_rtc_set_time(lp_rtc *rtc, double now, double seconds);

#endif
