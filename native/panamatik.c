/* SPDX-License-Identifier: GPL-2.0-or-later */
/* Panamatik's Low Power board as a Nonpareil chip. The board is a PIC16F1519
   running Bernhard Emese's firmware (third_party/panamatik), which stands in
   for the calculator's ACT: it reads the HP ROM opcodes from an SST25PF040
   flash and executes them, keeps programs and registers in that flash, scans
   the keyboard, drives the display, the buzzer and the infrared diode, and
   keeps time with a PCF2127. native/lp_pic16.c is the microcontroller and
   native/lp_board.c the parts around it. This file connects the board to the
   simulator: every emulated processor cycle lets the microcontroller run for
   the time one word of the calculator's own clock takes, keys and switches go
   to the board, and its display, buzzer and printer output go to the app.
   Nothing of the firmware is adapted: the emulator runs the published image. */
#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>
#include "util.h"
#include "display.h"
#include "keyboard.h"
#include "chip.h"
#include "calcdef.h"
#include "proc.h"
#include "arch.h"
#include "digit_ops.h"
#include "proc_woodstock.h"
#include "proc_int.h"
#include "lp_board.h"
#include "panamatik.h"
#include "sound.h"
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>

/* The firmware's program memory and the flash image as Panamatik ships them,
   generated from third_party/panamatik at build time. */
extern const uint16_t lp_firmware_words[LP_PIC_WORDS];
extern const unsigned char lp_flash_image[];
extern const size_t lp_flash_image_size;
extern const uint16_t lp_spice_firmware_words[LP_PIC_WORDS];
extern const unsigned char lp_spice_flash_image[];
extern const size_t lp_spice_flash_image_size;

/* The two boards: Woodstock (HP25LP111.hex with FlashWLP108) and Spice (HP34SLP110.hex with
   FlashSLP109). Each has its own firmware, flash image and calculator numbering. */
enum { FAMILIES = 2, MODEL_COUNT = 14, FLASH_SPEEDUP = 16 };
enum { HP67E_TYPE = 11, HP55E_TYPE = 14 };
static const struct {
  const uint16_t *firmware;
  const unsigned char *flash;
  const size_t *flash_size;
  lp_wiring wiring;
  unsigned first, types;   /* the firmware's calculator numbers: first to types - 1 */
} families[FAMILIES] = {
#ifdef NP_LITE_CORE
    {0},
#else
    /* The Woodstock firmware runs its Woodstock calculators, the Spice ones and its HP-67E and
       Classic calculators (LP manual pp. 8, 55-57), all in the Woodstock calculator it sits in. */
    {lp_firmware_words, lp_flash_image, &lp_flash_image_size, LP_WOODSTOCK, 0, LP_FIRMWARE_TYPES},
    /* The Spice flash holds the HP-33E and HP-38E ROMs (checked word for word against the
       disassemblies in the kit), so the 33C and 38C faces run them, as the 25C does. */
    {lp_spice_firmware_words, lp_spice_flash_image, &lp_spice_flash_image_size, LP_SPICE, LP_SPICE_FIRST, LP_SPICE_FIRST + LP_SPICE_TYPES},
#endif
};
static const struct {
  const char *model; /* the definition's model name */
  unsigned family;
  unsigned type;     /* the firmware's calculator number */
} models[MODEL_COUNT] = {{"21", 0, 0}, {"22", 0, 1}, {"25", 0, 2}, {"25c", 0, 2}, {"27", 0, 3}, {"29c", 0, 4},
                         {"31e", 1, 5}, {"32e", 1, 6}, {"33e", 1, 7}, {"33c", 1, 7}, {"34c", 1, 8},
                         {"37e", 1, 9}, {"38e", 1, 10}, {"38c", 1, 10}};


typedef struct np_lp {
  sim_t *sim;
  chip_t *chip;
  lp_board board;
  lp_rtc rtc;
  unsigned family;       /* index into families: the board this definition belongs to */
  uint64_t image;        /* identity of the firmware and flash image the session runs */
  bool powered;          /* the power switch */
  unsigned type;         /* the calculator this definition shows */
  uint8_t key_of[256];   /* ACT key code -> keyboard row and column for the board */
  bool sleep_forced;     /* np_lp_set_keep_awake cleared the firmware's Sleep mode flag */
  uint64_t slots;        /* microcontroller cycles owed, in 1/65536 of a cycle */
  double per_cycle;      /* microcontroller cycles per emulated processor cycle, same units */
  uint16_t shown[12];    /* the digits the app was last told about */
  int sound;             /* the buzzer's tone */
  void (*send)(void *, uint8_t); /* the printer behind the infrared diode */
  void *send_ref;
  uint8_t flash[LP_FLASH_SIZE];
} np_lp;

/* A new simulator starts with factory flash and the last clock of its
   family. A live board always owns its storage, even when another board
   is opened before this one closes. */
static struct {
  lp_rtc *live;
  lp_rtc saved;
} app_clock[FAMILIES];

/* App-wide settings: keep every board awake, and what the boards measure. */
static bool keep_awake;
static double host_volts = 3.0, host_celsius = 20.0;

static uint8_t factory_image[FAMILIES][LP_FLASH_SIZE];
static uint64_t factory_id[FAMILIES];
static bool factory_ready[FAMILIES];
static lp_board reference[FAMILIES]; /* a board just powered on, for what a state file leaves out */
static bool reference_ready[FAMILIES];

static void factory(unsigned family) {
  if (factory_ready[family])
    return;
  memset(factory_image[family], 0xFF, sizeof factory_image[family]);
  memcpy(factory_image[family], families[family].flash, *families[family].flash_size);
  /* FNV-1a over both images: a state file names what it was taken from. */
  uint64_t h = 1469598103934665603ull;
  const uint8_t *fw = (const uint8_t *)families[family].firmware;
  for (size_t i = 0; i < LP_PIC_WORDS * sizeof(uint16_t); i++) {
    h ^= fw[i];
    h *= 1099511628211ull;
  }
  for (size_t i = 0; i < *families[family].flash_size; i++) {
    h ^= families[family].flash[i];
    h *= 1099511628211ull;
  }
  factory_id[family] = h;
  factory_ready[family] = true;
}

static double wall_clock(void *ref) {
  (void)ref;
  struct timespec ts;
  clock_gettime(CLOCK_REALTIME, &ts);
  return (double)ts.tv_sec + ts.tv_nsec * 1e-9;
}

/* Days since 1970 (Howard Hinnant's civil calendar). */
static int64_t days_from_civil(int y, unsigned m, unsigned d) {
  y -= m <= 2;
  int64_t era = (y >= 0 ? y : y - 399) / 400;
  unsigned yoe = (unsigned)(y - era * 400);
  unsigned doe = yoe * 365 + yoe / 4 - yoe / 100 + (153 * (m + (m > 2 ? -3 : 9)) + 2) / 5 + d - 1;
  return era * 146097 + (int64_t)doe - 719468;
}

/* The board's clock shows the host's local time, to the second and on the host's second
   boundaries. It is set so whenever the board is used: opened, restored, woken, and when the
   firmware sets the whole clock at its start (lp_board_hooks.clock_init). */
static void clock_sync(lp_rtc *rtc) {
  time_t now = time(NULL);
  struct tm *tm = localtime(&now);
  if (!tm)
    return;
  int64_t days = days_from_civil(tm->tm_year + 1900, (unsigned)tm->tm_mon + 1, (unsigned)tm->tm_mday);
  int64_t local = days * 86400 + tm->tm_hour * 3600 + tm->tm_min * 60 + tm->tm_sec;
  rtc->offset = (double)(local - (int64_t)now);
  rtc->reg[7] = (uint8_t)(tm->tm_wday & 7);
  rtc->reg[3] &= 0x7F; /* the oscillator has not stopped */
}

/* A new board's clock. */
static void clock_start(lp_rtc *rtc) {
  memset(rtc, 0, sizeof *rtc);
  clock_sync(rtc);
}

/* ---- board hooks -------------------------------------------------------- */

static void clock_init(void *ref) {
  np_lp *p = ref;
  clock_sync(&p->rtc);
}

static void infrared(void *ref, uint8_t byte) {
  np_lp *p = ref;
  if (p->send)
    p->send(p->send_ref, byte);
}

static void sound(void *ref, bool on, unsigned hz) {
  np_lp *p = ref;
  stop_sound(p->sound);
  p->sound = on && hz ? synth_sound((float)hz, 0.1, 0.0, squarewave_waveform_table, squarewave_waveform_table_length) : -1;
}

/* Whether the board's firmware has calculator `type` in its menu. Any of them runs on the face
   that is open, as on the real board: the face never changes with the firmware's calculator. */
static bool firmware_has(unsigned family, unsigned type) {
  return type >= families[family].first && type < families[family].types;
}

/* ---- registers ---------------------------------------------------------- */

/* The accessors get the address of one element of a register whose storage
   is not a plain field: with offset 0 and element size 1 that address is the
   chip record plus the element's index. */
static np_lp *record_of(chip_t *chip) { return get_chip_data(chip); }
static int index_of(chip_t *chip, const void *data) {
  return (int)((const uint8_t *)data - (const uint8_t *)get_chip_data(chip));
}

static bool get_flash(sim_t *sim, chip_t *chip, void *data, size_t size, uint64_t *val, int arg) {
  (void)sim; (void)size; (void)arg;
  *val = record_of(chip)->flash[index_of(chip, data)];
  return true;
}
static bool set_flash(sim_t *sim, chip_t *chip, void *data, size_t size, uint64_t *val, int arg) {
  (void)sim; (void)size; (void)arg;
  record_of(chip)->flash[index_of(chip, data)] = (uint8_t)*val;
  return true;
}
static bool get_rtc(sim_t *sim, chip_t *chip, void *data, size_t size, uint64_t *val, int arg) {
  (void)sim; (void)size; (void)arg;
  *val = record_of(chip)->rtc.reg[index_of(chip, data)];
  return true;
}
static bool set_rtc(sim_t *sim, chip_t *chip, void *data, size_t size, uint64_t *val, int arg) {
  (void)sim; (void)size; (void)arg;
  record_of(chip)->rtc.reg[index_of(chip, data)] = (uint8_t)*val;
  return true;
}
/* The clock's offset from the host clock, in microseconds. */
static bool get_offset(sim_t *sim, chip_t *chip, void *data, size_t size, uint64_t *val, int arg) {
  (void)sim; (void)data; (void)size; (void)arg;
  *val = (uint64_t)(int64_t)llround(record_of(chip)->rtc.offset * 1000000.0);
  return true;
}
static bool set_offset(sim_t *sim, chip_t *chip, void *data, size_t size, uint64_t *val, int arg) {
  (void)sim; (void)data; (void)size; (void)arg;
  record_of(chip)->rtc.offset = (double)(int64_t)*val / 1000000.0;
  return true;
}
/* The microcontroller's one-bit states travel as one number. */
enum { F_SLEEPING = 1, F_SSP_BUSY = 2, F_ADC_BUSY = 4, F_TX_FULL = 8 };
static bool get_flags(sim_t *sim, chip_t *chip, void *data, size_t size, uint64_t *val, int arg) {
  const lp_pic *p = &record_of(chip)->board.pic;
  (void)sim; (void)data; (void)size; (void)arg;
  *val = (p->sleeping ? F_SLEEPING : 0) | (p->ssp_busy ? F_SSP_BUSY : 0) | (p->adc_busy ? F_ADC_BUSY : 0) |
         (p->txreg_full ? F_TX_FULL : 0);
  return true;
}
static bool set_flags(sim_t *sim, chip_t *chip, void *data, size_t size, uint64_t *val, int arg) {
  lp_pic *p = &record_of(chip)->board.pic;
  (void)sim; (void)data; (void)size; (void)arg;
  p->sleeping = (*val & F_SLEEPING) != 0;
  p->ssp_busy = (*val & F_SSP_BUSY) != 0;
  p->adc_busy = (*val & F_ADC_BUSY) != 0;
  p->txreg_full = (*val & F_TX_FULL) != 0;
  return true;
}

#define FIELD(k, b) {{#k, b, 1, 16}, offsetof(np_lp, k), sizeof(((np_lp *)0)->k)}
#define MEMBER(s, k, b) \
  {{#k, b, 1, 16}, offsetof(np_lp, s) + offsetof(typeof(((np_lp *)0)->s), k), sizeof(((np_lp *)0)->s.k)}
/* A member under a name of its own: the sst and clk records share field names. */
#define MEMBERN(n, s, k, b) \
  {{n, b, 1, 16}, offsetof(np_lp, s) + offsetof(typeof(((np_lp *)0)->s), k), sizeof(((np_lp *)0)->s.k)}
#define ARRAYN(n, s, k, b, c) \
  {{n, b, c, 16}, offsetof(np_lp, s) + offsetof(typeof(((np_lp *)0)->s), k), sizeof(((np_lp *)0)->s.k[0])}
#define ARRAY(s, k, b, n) \
  {{#k, b, n, 16}, offsetof(np_lp, s) + offsetof(typeof(((np_lp *)0)->s), k), sizeof(((np_lp *)0)->s.k[0])}
#define EXTERNAL(name, b, n, get, set) {{name, b, n, 16}, 0, 1, get, set, 0}

/* Everything the board remembers, in the units the state file carries: the
   flash, the clock and the microcontroller with the board logic around it. */
static const reg_detail_t fields[] = {
    EXTERNAL("flash", 8, LP_FLASH_SIZE, get_flash, set_flash),
    EXTERNAL("rtc", 8, LP_RTC_REGS, get_rtc, set_rtc),
    EXTERNAL("rtc_offset", 64, 1, get_offset, set_offset),
    FIELD(image, 64),
    MEMBER(board, writes, 64),
    MEMBER(board, type, 8),
    FIELD(sleep_forced, 1),
    ARRAY(board, keys, 8, 13),
    MEMBER(board, ts, 2),
    MEMBER(board, run, 1),
    ARRAY(board.pic, mem, 8, LP_PIC_RAM),
    MEMBER(board.pic, pc, 15),
    ARRAY(board.pic, stack, 16, 31),
    MEMBER(board.pic, cycle, 64),
    MEMBER(board.pic, balance, 64),
    ARRAY(board.pic, pins, 8, 5),
    ARRAY(board.pic, pwm, 8, 2),
    EXTERNAL("pic_flags", 4, 1, get_flags, set_flags),
    MEMBER(board.pic, ssp_tx, 8),
    MEMBER(board.pic, adc_channel, 5),
    MEMBER(board.pic, tx_byte, 8),
    MEMBER(board.pic, ssp_done, 64),
    MEMBER(board.pic, adc_done, 64),
    MEMBER(board.pic, tx_done, 64),
    MEMBER(board.pic, tx_frame, 32),
    MEMBER(board.pic, t0_presc, 32),
    MEMBER(board.pic, t1_presc, 32),
    MEMBER(board.pic, t2_presc, 8),
    MEMBER(board.pic, t2_postsc, 8),
    ARRAY(board.pic, duty, 16, 2),
    MEMBER(board.pic, t1cki_hz, 32),
    MEMBER(board.pic, t1cki_phase, 64),
    MEMBERN("sst_selected", board.sst, selected, 1),
    MEMBERN("sst_pos", board.sst, pos, 16),
    MEMBERN("sst_command", board.sst, command, 8),
    MEMBERN("sst_status", board.sst, status, 8),
    MEMBERN("sst_count", board.sst, count, 16),
    MEMBERN("sst_address", board.sst, address, 24),
    ARRAYN("sst_data", board.sst, data, 8, 256),
    MEMBERN("sst_busy_until", board.sst, busy_until, 64),
    MEMBERN("clk_selected", board.clk, selected, 1),
    MEMBERN("clk_read", board.clk, read, 1),
    MEMBERN("clk_pos", board.clk, pos, 16),
    MEMBERN("clk_address", board.clk, address, 5),
    ARRAYN("segments", board.display, segments, 8, 12),
    MEMBERN("comma", board.display, comma, 16),
    MEMBERN("slot", board.display, slot, 4),
    MEMBERN("pattern", board.display, pattern, 9),
    MEMBERN("since", board.display, since, 64),
    MEMBERN("row", board.display, row, 8),
    MEMBERN("lata", board.display, lata, 8),
    MEMBERN("latd", board.display, latd, 8),
    MEMBERN("fresh", board.display, fresh, 1),
    MEMBERN("driven", board.display, driven, 64),
    MEMBERN("ir_active", board.ir, active, 1),
    MEMBERN("ir_buzzer", board.ir, buzzer, 1),
    MEMBERN("ir_level", board.ir, level, 1),
    MEMBERN("ir_start", board.ir, start, 64),
    MEMBERN("ir_edge", board.ir, edge, 64),
    MEMBERN("ir_slots", board.ir, slots, 32),
    ARRAYN("ir_line", board.ir, line, 8, 48),
    MEMBERN("ir_length", board.ir, length, 16),
};

/* ---- the board's life cycle --------------------------------------------- */

/* The firmware's key table for a calculator: the ACT key code of each column
   of each of the seven keyboard rows, five to a row (flash page 0, 128 bytes per calculator,
   the first row unused). The Spice calculators' tables follow the five Woodstock ones.

   The Spice firmware does not index its table with the column it reads: it first adjusts
   the column (program words 0x35B2 to 0x35C6). The first two rows are wired one column
   over, with the last column wrapping to the first; in the third row the wide ENTER key
   takes two table entries and the columns after the first move by one. The board has to
   present each key where that code expects it. */
static void build_keys(np_lp *p) {
  const uint8_t *table = p->flash + p->type * 128;
  memset(p->key_of, 0, sizeof p->key_of);
  for (unsigned i = 5; i < 40; i++) {
    unsigned row = i / 5, column = i % 5 + 1;
    if (p->family) {
      if (row <= 2)
        column = column == 1 ? 5 : column - 1;
      else if (row == 3)
        column = column <= 2 ? 1 : column - 1;
    }
    if (table[i] && table[i] != 0xFF)
      p->key_of[table[i]] = (uint8_t)(0x10 * row + column);
  }
}

static void power_on(np_lp *p) {
  lp_board_hooks hooks = p->board.hooks;
  lp_board_init(&p->board, p->flash, &p->rtc, hooks, p, families[p->family].wiring);
  for (unsigned i = 0; i < LP_PIC_WORDS; i++)
    p->board.pic.prog[i] = families[p->family].firmware[i];
  p->board.type = p->type;
  p->board.run = true;
  p->board.ts = p->powered ? 0 : 1;
  p->slots = 0;
  stop_sound(p->sound);
  p->sound = -1;
}

static void erase_flash(np_lp *p) {
  memcpy(p->flash, factory_image[p->family], LP_FLASH_SIZE);
  /* The firmware starts into the calculator it used last: this face's. */
  p->flash[LP_TYPE_ADDRESS] = (uint8_t)p->type;
}

static void lp_chip_event(sim_t *sim, chip_t *chip, event_id_t event, int arg1, int arg2, void *data) {
  np_lp *p = get_chip_data(chip);
  (void)arg1;
  (void)arg2;
  (void)data;
  switch (event) {
    case event_reset:
      /* MCLR: the firmware starts over; the flash and the clock keep their contents. */
      lp_board_reset(&p->board);
      p->slots = 0;
      break;
    case event_clear_memory:
      erase_flash(p);
      power_on(p);
      break;
    case event_restore_starting:
      /* Whatever a state file does not list keeps the factory state. */
      erase_flash(p);
      clock_start(&p->rtc);
      power_on(p);
      break;
    case event_restore_completed:
      clock_sync(&p->rtc);
      build_keys(p);
      sim_send_display_update_to_gui(sim);
      break;
    default:
      break;
  }
}

static const chip_detail_t board_detail = {{"Panamatik LP", CHIP_PANAMATIK, false},
                                           (int)(sizeof fields / sizeof fields[0]), fields, lp_chip_event};

/* One word of the calculator's own clock: the microcontroller runs for the
   same time. False while the firmware sleeps; the clock goes on. */
static bool lp_execute_cycle(sim_t *sim) {
  np_lp *p = sim->lp;
  /* Copying the flash takes the board many seconds of its own; the emulation
     runs it ahead of the clock. */
  p->slots += (uint64_t)llround(p->per_cycle) * (lp_board_flash_active(&p->board) ? FLASH_SPEEDUP : 1);
  p->board.volts = host_volts;
  p->board.celsius = host_celsius;
  /* Keep awake: the firmware's own Sleep mode flag stays off (LP manual p. 20: the display
     stays on until switched off). Turning the setting off gives the flag back. */
  uint8_t *flags = &p->board.pic.mem[LP_USER_FLAGS];
  if (keep_awake) {
    *flags &= (uint8_t)~LP_SLEEP_MODE;
    p->sleep_forced = true;
  } else if (p->sleep_forced) {
    *flags |= LP_SLEEP_MODE;
    p->sleep_forced = false;
  }
  lp_board_run(&p->board, (uint32_t)(p->slots >> 16));
  p->slots &= 0xFFFF;
  /* The app repaints when the lit digits changed. */
  uint16_t now[12];
  lp_board_display(&p->board, now);
  if (memcmp(now, p->shown, sizeof now)) {
    memcpy(p->shown, now, sizeof now);
    sim_send_display_update_to_gui(sim);
  }
  if (p->board.pic.sleeping)
    return false;
  sim->cycle_count++;
  return true;
}

/* The firmware's calculator is not stepped or breakpointed at the ROM level. */
static bool never(sim_t *sim) {
  (void)sim;
  return false;
}
static void nothing(sim_t *sim, addr_t pc) {
  (void)sim;
  (void)pc;
}
static bool no_target(sim_t *sim, rom_word_t opcode, addr_t *target) {
  (void)sim;
  (void)opcode;
  (void)target;
  return false;
}
extern processor_dispatch_t woodstock_processor;
static processor_dispatch_t lp_processor;
static void (*woodstock_free)(sim_t *);
static void lp_free_processor(sim_t *sim) {
  np_lp *p = sim->lp;
  chip_t *chip = p ? p->chip : NULL;
  if (woodstock_free)
    woodstock_free(sim);
  sim->lp = NULL;
  if (!p)
    return;
  stop_sound(p->sound);
  if (app_clock[p->family].live == &p->rtc) {
    app_clock[p->family].saved = p->rtc;
    app_clock[p->family].live = NULL;
  }
  remove_chip(chip); /* its data record is gone; the simulator's own loop must not free it again */
  free(p);
}

static processor_dispatch_t lp_processor;

static void lp_dispatch(void) {
  if (lp_processor.execute_cycle)
    return;
  lp_processor = woodstock_processor;
  woodstock_free = woodstock_processor.free_processor;
  lp_processor.execute_cycle = lp_execute_cycle;
  lp_processor.execute_instruction = lp_execute_cycle;
  lp_processor.free_processor = lp_free_processor;
  lp_processor.debug_boundary = never;
  lp_processor.debug_set_pc = nothing;
  lp_processor.debug_target = no_target;
}

/* A definition names its model in either case ("29C", "25c"). */
static bool same_model(const char *a, const char *b) {
  for (; *a && *b; a++, b++)
    if ((*a | 0x20) != (*b | 0x20))
      return false;
  return !*a && !*b;
}

bool np_lp_install(sim_t *sim) {
#ifdef NP_LITE_CORE
  return false;
#else
  const char *name = calcdef_get_model_name(sim->calcdef);
  unsigned m = 0;
  while (m < MODEL_COUNT && !same_model(name, models[m].model))
    m++;
  if (m == MODEL_COUNT)
    return false;
  unsigned family = models[m].family;
  factory(family);
  np_lp *p = calloc(1, sizeof *p);
  if (!p)
    return false;
  p->sim = sim;
  p->family = family;
  p->type = models[m].type;
  p->image = factory_id[family];
  p->sound = -1;
  p->powered = true;
  p->rtc = app_clock[family].live ? *app_clock[family].live : app_clock[family].saved;
  clock_sync(&p->rtc);
  erase_flash(p);
  p->board.hooks = (lp_board_hooks){wall_clock, NULL, infrared, sound, clock_init};
  power_on(p);
  build_keys(p);
  double words_per_second = calcdef_get_clock_frequency(sim->calcdef) / get_arch_info(sim->arch)->word_length;
  p->per_cycle = 4000000.0 / words_per_second * 65536.0;
  lp_dispatch();
  sim->lp = p;
  sim->proc = &lp_processor;
  p->chip = install_chip(sim, NULL, &board_detail, p);
  if (p->chip)
    return true;
  sim->lp = NULL;
  free(p);
  return false;
#endif
}

bool np_lp_present(sim_t *sim) { return sim && sim->lp; }

void np_lp_publish(sim_t *sim) {
  np_lp *p = sim ? sim->lp : NULL;
  if (p)
    app_clock[p->family].live = &p->rtc;
}

void np_lp_factory_reset(sim_t *sim) {
  np_lp *p = sim ? sim->lp : NULL;
  if (!p)
    return;
  erase_flash(p);
  power_on(p);
}

bool np_lp_state_valid(sim_t *sim) {
  np_lp *p = sim ? sim->lp : NULL;
  return p && p->image == factory_id[p->family] && firmware_has(p->family, p->board.type);
}

bool np_lp_type_valid(sim_t *sim, uint64_t type) {
#ifdef NP_LITE_CORE
  return false;
#else
  np_lp *p = sim ? sim->lp : NULL;
  unsigned family = p ? p->family : 0;
  return firmware_has(family, (unsigned)type);
#endif
}

int np_lp_running(sim_t *sim) {
  np_lp *p = sim ? sim->lp : NULL;
  if (!p)
    return -1;
  const uint8_t *mem = p->board.pic.mem;
  /* Startup loads the flash selection before enabling peripheral interrupts.
     The saved selection is available even before the first emulated tick. */
  unsigned type = mem[LP_INTCON] & LP_PEIE ? mem[LP_RUNNING] : p->board.type;
  return firmware_has(p->family, type) ? (int)type : -1;
}

int np_lp_own_type(sim_t *sim) {
  np_lp *p = sim ? sim->lp : NULL;
  return p ? (int)p->type : -1;
}

const char *np_lp_active_model(sim_t *sim) {
  static const char *const classic[] = {"67", "35", "45", "55", "70", "80"};
  int type = np_lp_running(sim);
  if (type < 0)
    return "";
  if (type >= HP67E_TYPE)
    return classic[type - HP67E_TYPE];
  return np_lp_face_model((unsigned)type);
}

bool np_lp_hp55_without_ram(sim_t *sim) { return np_lp_running(sim) == HP55E_TYPE; }

unsigned np_lp_model_keys(sim_t *sim, int code, int keys[2]) {
  int type = np_lp_running(sim);
  if (type < 0 || code <= 0)
    return 0;
  if (type < HP67E_TYPE) {
    keys[0] = code;
    return 1;
  }
  if (code >= 21) {
    keys[0] = code - 10;
    return 1;
  }
  if (code < 11 || code > 15)
    return 0;
  keys[0] = code;
  if (type != HP67E_TYPE)
    return 1; /* The first row uses a long press on the Classics. */
  keys[0] = 21; /* Held f and a top-row key select A–E. */
  keys[1] = code;
  return 2;
}

bool np_lp_program_mode(sim_t *sim) {
  /* act_flags.AF_RUNMODE in the firmware's ACT context. */
  return (sim->lp->board.pic.mem[0x5d] & 1) == 0;
}

void np_lp_run_slide(sim_t *sim, bool run) { lp_board_set_run(&sim->lp->board, run); }
bool np_lp_run_slide_right(sim_t *sim) { return sim->lp->board.run; }

const char *np_lp_face_model(unsigned type) {
  for (unsigned m = 0; m < MODEL_COUNT; m++)
    if (models[m].type == type)
      return models[m].model;
  return NULL;
}

const char *np_lp_guise_face(sim_t *sim, unsigned type, int *row_shift, const char **top_letters) {
  np_lp *p = sim ? sim->lp : NULL;
  *row_shift = 0;
  *top_letters = NULL;
  /* The Woodstock board's HP-67E: a Woodstock key gives the 67 key one row down (its short
     press), the 67's top row A-E is the long press or the held f (LP manual p. 57). */
  if (p && p->family == 0 && type == HP67E_TYPE) {
    *row_shift = 1;
    *top_letters = "ABCDE";
    return "67";
  }
  return np_lp_face_model(type);
}

bool np_lp_model_name(sim_t *sim, unsigned type, char *name, size_t size) {
  np_lp *p = sim ? sim->lp : NULL;
  if (!p || !name || size < LP_TEXT_SIZE + 1 || type >= LP_FIRMWARE_TYPES)
    return false;
  unsigned bcd = p->flash[LP_MODEL_LIST + type];
  char text[LP_TEXT_SIZE + 1];
  memcpy(text, p->flash + LP_LOGO_TEXT, LP_TEXT_SIZE);
  text[LP_TEXT_SIZE] = 0;
  char *digits = strstr(text, "00");
  if (!digits || (bcd >> 4) > 9 || (bcd & 15) > 9)
    return false;
  digits[0] = (char)('0' + (bcd >> 4)); /* as ShowLogo does with DispHPType */
  digits[1] = (char)('0' + (bcd & 15));
  const char *start = text;
  while (*start == ' ')
    start++;
  size_t n = strlen(start);
  while (n && start[n - 1] == ' ')
    n--;
  for (size_t i = 0; i < n; i++)
    if (start[i] < ' ' || start[i] > '~')
      return false;
  snprintf(name, size, "%.*s", (int)n, start);
  return n > 0;
}

void np_lp_set_keep_awake(bool on) { keep_awake = on; }
bool np_lp_keep_awake(void) { return keep_awake; }

void np_lp_set_host_sensors(double volts, double celsius) {
  host_volts = volts == volts && volts >= 2.1 && volts <= 5.5 ? volts : 3.0;
  host_celsius = celsius == celsius && celsius > -60 && celsius < 150 ? celsius : 20.0;
}

/* ---- keyboard and switches ---------------------------------------------- */

bool np_lp_asleep(sim_t *sim) {
  return sim->lp && lp_board_asleep(&sim->lp->board);
}

bool np_lp_powered(sim_t *sim) {
  return sim->lp && sim->lp->powered;
}

bool np_lp_key(sim_t *sim, int key, bool down) {
  np_lp *p = sim->lp;
  hw_keycode_t hw;
  chip_t *chip, *extra;
  int line, extra_line;
  if (!p || !calcdef_get_key(sim->calcdef, key, &hw, &chip, &line, &extra, &extra_line))
    return false;
  unsigned at = p->key_of[hw];
  if (!at)
    return false;
  if (down && lp_board_asleep(&p->board))
    clock_sync(&p->rtc);
  lp_board_key(&p->board, (int)(at >> 4), (int)(at & 15), down);
  return true;
}

bool np_lp_switch(sim_t *sim, unsigned sw, unsigned position) {
  np_lp *p = sim->lp;
  if (!p)
    return false;
  if (sw == 0) {
    p->powered = position != 0;
    if (p->powered)
      clock_sync(&p->rtc);
    lp_board_set_power(&p->board, p->powered);
    return true;
  }
  /* The board has one slide input: the right-most position of the switch is
     the RUN (or grad) end. */
  unsigned last = 0;
  for (unsigned i = 0; i < MAX_SWITCH_POSITION; i++) {
    chip_t *chip;
    int flag;
    int value;
    if (calcdef_get_switch_position_flag(sim->calcdef, (int)sw, (int)i, 0, &chip, &flag, &value))
      last = i;
  }
  if (!last)
    return false;
  lp_board_set_run(&p->board, position == last);
  return true;
}

/* ---- display and printer ------------------------------------------------ */

bool np_lp_display(sim_t *sim, segment_bitmap_t *frame) {
  np_lp *p = sim ? sim->lp : NULL;
  uint16_t segments[12];
  memset(frame, 0, MAX_DIGIT_POSITION * sizeof *frame);
  if (!p)
    return false;
  lp_board_display(&p->board, segments);
  for (unsigned i = 0; i < 12; i++)
    frame[i] = segments[i]; /* bit 0 = a ... bit 6 = g, bit 7 = the decimal point, bit 8 = the comma */
  /* On the Spice board the first digit line is the sign, which has no segments of its own:
     the face shows the minus sign when it is lit. */
  if (p->family)
    frame[0] = segments[0] ? 0x40 : 0;
  return true;
}

bool np_lp_copy_for_readback(sim_t *dest, sim_t *source) {
  np_lp *to = dest->lp, *from = source->lp;
  if (!to || !from || to->family != from->family || to->type != from->type)
    return false;
  to->board = from->board;
  to->rtc = from->rtc;
  to->powered = from->powered;
  to->sleep_forced = from->sleep_forced;
  to->slots = from->slots;
  memcpy(to->flash, from->flash, sizeof to->flash);
  to->board.flash = to->flash;
  to->board.rtc = &to->rtc;
  to->board.pic.owner = &to->board;
  to->board.pic.hooks.trace = NULL;
  to->board.ref = to;
  to->board.hooks = (lp_board_hooks){.clock = wall_clock};
  memset(to->board.keys, 0, sizeof to->board.keys);
  return true;
}

/* act.h and getrampt in the firmware kit: M1 and M2 are packed bytes,
   and the ACT's 64 words occupy PIC linear addresses 0x20a0 onward.
   Each bank contributes 80 contiguous bytes to that linear window. */
static uint64_t act_word(const uint8_t *mem, unsigned offset, unsigned base) {
  uint64_t word = 0;
  for (unsigned i = 0; i < 7; i++, offset++)
    word |= (uint64_t)mem[base + offset / 80 * 128 + offset % 80] << (8 * i);
  return word;
}

uint64_t np_lp_act_ram(sim_t *sim, unsigned reg) {
  return sim->lp && reg < 64 ? act_word(sim->lp->board.pic.mem, reg * 7, 0x120) : 0;
}

uint64_t np_lp_act_m(sim_t *sim, bool second) {
  return sim->lp ? act_word(sim->lp->board.pic.mem, 0, second ? 0xdf : 0xe6) : 0;
}

uint64_t np_lp_act_register(sim_t *sim, const char *name) {
  const uint8_t *mem = sim->lp->board.pic.mem;
  if (!strcmp(name, "f")) return mem[0x68];
  if (!strcmp(name, "m")) return np_lp_act_m(sim, false);
  if (!strcmp(name, "s")) return mem[0x66] | ((uint64_t)mem[0x67] << 8);
  if (!strcmp(name, "m1")) return np_lp_act_m(sim, false);
  if (!strcmp(name, "m2")) return np_lp_act_m(sim, true);
  if (!strcmp(name, "y")) return act_word(mem, 0, 0xca);
  if (!strcmp(name, "z")) return act_word(mem, 0, 0xd1);
  if (!strcmp(name, "t")) return act_word(mem, 0, 0xd8);
  /* A, B and C in act.h have one nibble per byte. */
  unsigned base = !strcmp(name, "a") ? 0xa0 : !strcmp(name, "b") ? 0xae :
                  !strcmp(name, "c") ? 0xbc : 0;
  uint64_t word = 0;
  if (base)
    for (unsigned i = 0; i < 14; i++)
      word |= (uint64_t)(mem[base + i] & 15) << (4 * i);
  return word;
}

void np_lp_transport(chip_t *chip, void (*send)(void *, uint8_t), void *ref) {
  np_lp *p = get_chip_data(chip);
  p->send = send;
  p->send_ref = ref;
}

uint8_t *np_lp_flash(sim_t *sim) { return sim && sim->lp ? sim->lp->flash : NULL; }

lp_board *np_lp_board(sim_t *sim) { return sim && sim->lp ? &sim->lp->board : NULL; }

uint64_t np_lp_image_id(sim_t *sim) {
#ifdef NP_LITE_CORE
  return 0;
#else
  np_lp *p = sim ? sim->lp : NULL;
  unsigned family = p ? p->family : 0;
  factory(family);
  return factory_id[family];
#endif
}

/* ---- state files -------------------------------------------------------- */

bool np_lp_factory_value(sim_t *sim, chip_t *chip, int reg, int index, uint64_t value) {
#ifdef NP_LITE_CORE
  return false;
#else
  const reg_info_t *info = sim_get_register_info(sim, chip, reg);
  if (!info)
    return false;
  unsigned family = sim && sim->lp ? sim->lp->family : 0;
  factory(family);
  if (!strcmp(info->name, "flash"))
    return value == factory_image[family][index];
  /* The arrays of a board that has just been powered on: the microcontroller's
     registers start at their reset values, everything else at zero. */
  if (!reference_ready[family]) {
    static lp_rtc idle_clock;
    lp_board_init(&reference[family], factory_image[family], &idle_clock, (lp_board_hooks){0}, NULL,
                  families[family].wiring);
    reference_ready[family] = true;
  }
  if (!strcmp(info->name, "mem"))
    return value == reference[family].pic.mem[index];
  if (!strcmp(info->name, "stack"))
    return value == reference[family].pic.stack[index];
  static const char *const zeroed[] = {"sleep_forced", "keys", "pwm", "sst_data", "segments", "ir_line", "comma", "slot", "pattern", "since"};
  for (size_t i = 0; i < sizeof zeroed / sizeof zeroed[0]; i++)
    if (!strcmp(info->name, zeroed[i]))
      return value == 0;
  return false;
#endif
}
