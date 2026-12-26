/* SPDX-License-Identifier: GPL-2.0-or-later
 *
 * HP-75C machine emulation for Nonpareil+, ported from Emu75/DOS 1.34.
 * Copyright (c) 2010-2026 J-F Garnier (Emu75).
 * Port to a portable C core for Nonpareil+: 2026, the Nonpareil+ authors.
 *
 * This program is free software; you can redistribute it and/or
 * modify it under the terms of the GNU General Public License
 * as published by the Free Software Foundation; either version 2
 * of the License, or (at your option) any later version.
 *
 * This program is distributed in the hope that it will be useful,
 * but WITHOUT ANY WARRANTY; without even the implied warranty of
 * MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE.  See the
 * GNU General Public License for more details.
 *
 * Emu75 keeps its state in globals and runs on 16-bit DOS. Here the state
 * lives in hp75_t, and the ported code reaches it through macros with
 * Emu75's names, so the emulation logic reads as in Emu75. Borland's
 * 16-bit `int` and 32-bit `long` became explicit widths where it matters
 * (addresses are uint16_t, the timer is uint32_t).
 */
#ifndef NP_HP75_H
#define NP_HP75_H

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

#ifdef __cplusplus
extern "C" {
#endif

/* Capricorn CPU registers (Emu75 capricor.h). */
union hp75_regcapr {
  uint8_t byt[72]; /* 8 extra bytes, to secure STM R60,R77 (Emu75 1.1) */
  struct {
    uint16_t ind; /* R0-1 */
    uint16_t idx; /* R2-3 */
    uint16_t pc;  /* R4-5 */
    uint16_t sp;  /* R6-7 */
    uint16_t r[32];
  } reg;
};

#define HP75_RAM_KB 24          /* 0x8000-0xDFFF, as in Emu75 */
/* Nonpareil+: the HP-75C has 16 KB of its own (0x8000-0xBFFF); the 8 KB
   memory module (HP 82700A) adds 0xC000-0xDFFF. Emu75 always has 24 KB. */
#define HP75_BASE_RAM_KB 16
#define HP75_RAM_MODULE_KB 8
#define HP75_MAX_BANKS 20       /* banked 8 KB ROM pages in 0x6000-0x7FFF */
#define HP75_LCD_CHARS 32
#define HP75_LINE_CHARS 96      /* LCDBUF */
#define HP75_KEYQ 64
/* The Expansion Pod (HP 82718A), Emu75 pod.c: its electronic disc is 32 or
   64 KB (Options 032 and 064), the memory Emu75's MEMIC 2 models. */
#define HP75_POD_MAX_KB 64

/* An 8 KB page that can be selected into 0x6000-0x7FFF. */
typedef struct {
  int sltaddr;      /* slot address (low byte of the 0xFF3x-0xFF5x select) */
  uint8_t *page;    /* 8 KB */
  int fwrit;        /* writable (PMS RAM) */
} hp75_bank_t;

/* A plug-in module: ROM, or PMS RAM in ROM space ("A" in emu75.ini). */
typedef struct {
  int port;         /* 0 = internal (ALT/MEL/DIA), 1-3 = front ports */
  char type;        /* 'O' ROM, 'A' RAM (PMS) */
  int kb;           /* size in KB, multiple of 8 */
  int sltaddr;      /* first slot address */
  uint8_t *data;
  char name[64];
} hp75_module_t;

#define HP75_MAX_MODULES 18

/* HP-IL: a device on the loop takes a frame and returns the frame it
   passes on, or -1 when the loop is broken (Emu75 hpil_transmit). */
typedef int (*hp75_hpil_device_fn)(void *ref, int frame);

/* External loop (TCP/PIL-Box). send() starts a frame round the external
   loop; the frame comes back later through hp75_hpil_external_return(). */
typedef bool (*hp75_hpil_send_fn)(void *ref, uint16_t frame);

typedef struct {
  hp75_hpil_device_fn fn;
  void *ref;
} hp75_hpil_dev_t;

#define HP75_HPIL_MAX_DEVICES 8

/* The Internal Debugger's names (hp75_symbols.c): an address, and for
   0x6000-0x7FFF the ROM page it is in. */
#define HP75_SYMBOL_CHARS 24
#define HP75_MAX_SYMBOLS 640
typedef struct {
  uint16_t addr;
  const uint8_t *page;
  char name[HP75_SYMBOL_CHARS];
} hp75_symbol_t;
typedef struct {
  unsigned epoch;  /* modules_epoch + 1 when built */
  int count;
  hp75_symbol_t sym[HP75_MAX_SYMBOLS];
} hp75_symtab;

typedef struct hp75 {
  /* CPU */
  union hp75_regcapr regCPU;
  uint8_t regARP, regDRP, regE, regFlags, regROMslt;
  int lenDR;
  int timerstat, compstat;
  uint32_t timer;
  int timer_l;
  uint32_t tcomp;
  int tcomp_l;
  bool timer_due;             /* passed an armed comparator before timer wrap */
  int fintr;
  int fwrom;
  uint8_t regLCD[34];
  int regKey;

  /* fetch1() cache (Emu75 kept it in function statics) */
  const uint8_t *fetch_ptr;
  unsigned fetch_last;

  /* memory: eight 8 KB pages; NULL = nothing there (reads 0xFF) */
  uint8_t *tab_seg[8];
  uint8_t sysrom[0x8000];     /* 0000-5FFF and E000-FFFF; FF00-FFFF is I/O */
  uint8_t ram[HP75_RAM_KB * 1024];
  bool ram_module;            /* the 8 KB memory module is in */
  hp75_bank_t rombank[HP75_MAX_BANKS];
  hp75_module_t device75[HP75_MAX_MODULES];
  int fdiag;                  /* Diagnostic ROM present (Emu75 1.1) */
  bool rom_loaded;

  /* power */
  bool deep_sleep;            /* the HP-75 is off */
  bool light_sleep;           /* waiting for a key or the timer */

  /* keyboard (Emu75 pushes keys into the ROM's key buffer) */
  int keyq[HP75_KEYQ];
  int keyq_head, keyq_tail;
  /* Each queued key's gap: the time from the key before it as they were
     typed, in cycles (0: none known). It goes to the ROM no sooner after
     that key, so a slow host pushes no keys together that were typed apart
     (the ROM drops one that comes while it works on a line). And the host
     key a repeat comes from (0: a press of its own). */
  uint32_t keyq_gap[HP75_KEYQ];
  int keyq_repeat[HP75_KEYQ];
  uint32_t key_gap;           /* both for the next key queued */
  int key_repeat;
  uint64_t key_now, key_last; /* the host's cycle count: now, and as the last
                                 key was handed over */
  bool key_wait_known;        /* the system ROM has the key wait loop we know */

  /* timer (HP-75 counts 2^-14 s units) */
  double timer_frac;
  /* Optional observer of RTC reads and comparator writes, before they
     complete. The observer leaves the CPU and RTC state alone. */
  void (*rtc_access)(void *ref, uint16_t address, uint8_t value);
  void *rtc_access_ref;

  /* HP-IL 1LB3 (Emu75 hpil.c) */
  uint8_t hpil_reg[10];
  hp75_hpil_dev_t hpil_first[HP75_HPIL_MAX_DEVICES];
  int hpil_nfirst;
  hp75_hpil_dev_t hpil_last[HP75_HPIL_MAX_DEVICES];
  int hpil_nlast;
  hp75_hpil_send_fn hpil_send;
  void *hpil_send_ref;
  bool hpil_waiting;          /* a frame is round the external loop */
  int hpil_sent;              /* the frame that went out */
  uint32_t hpil_wait_instr;   /* instructions since it went out */
  int hpil_retransmit_guard;

  /* the Expansion Pod (Emu75 pod.c, "ENPOD"): pod_kb 0 when there is none */
  int pod_kb;
  uint8_t pod_reg[4][4];      /* its MEMIC's pointers A, B, C, D (Emu75 podregA-D) */
  uint8_t pod_sts[4];         /* its status register (podsts) */
  int pod_memic;              /* the MEMIC the ROM selected (podmemic) */
  uint8_t pod_mem[HP75_POD_MAX_KB * 1024]; /* the electronic disc, XMEM 40000- */
  /* statistics */
  uint64_t instructions;
  /* the debugger's names, built again when the ROMs change */
  unsigned modules_epoch;
  hp75_symtab symtab;
  /* the debugger's write watches (native/debug_capricorn.c): up to
     HP75_WATCHES ranges of RAM bytes, which the CPU's stores check, and the
     register bytes (bit n is R(n), octal-numbered), which the debugger
     compares around each instruction. Not saved with the state. */
  uint8_t watch_count;
  uint16_t watch_lo[4], watch_hi[4];
  bool watch_hit;
  uint16_t watch_addr;
  uint8_t watch_value;
  uint64_t reg_watch;
} hp75_t;

#define HP75_WATCHES 4

/* Symbols (hp75_symbols.c): the name of an address as the CPU sees it now
   (0x6000-0x7FFF: in the selected ROM page), or NULL; an address from a
   name (RUN finds RUN.), with the slot of its ROM page or -1. */
const char *hp75_symbol(hp75_t *m, uint16_t addr);
bool hp75_symbol_find(hp75_t *m, const char *name, uint16_t *addr, int *slot);
int hp75_symbol_count(hp75_t *m);
const hp75_symbol_t *hp75_symbol_at(hp75_t *m, int index);
/* A system BASIC token's keyword, as the system's keyword table has it. */
bool hp75_keyword(hp75_t *m, int token, char *out, size_t size);

/* Lifecycle */
hp75_t *hp75_new(void);
void hp75_free(hp75_t *m);
/* For an hp75_t inside another structure: */
void hp75_init(hp75_t *m);
void hp75_release(hp75_t *m); /* frees module images, not m */

/* ROMs. Returns false and leaves a message in err on failure. */
bool hp75_load_sysrom(hp75_t *m, const uint8_t *data, size_t len,
                      const uint8_t *basrom, size_t baslen, char *err,
                      size_t errlen);
/* Plug a module image. type 'O' ROM, 'A' RAM. name decides the internal
   ALT/MEL/DIA slots, as in Emu75. Call hp75_map_modules() afterwards. */
bool hp75_add_module(hp75_t *m, int port, char type, const char *name,
                     const uint8_t *data, size_t len, char *err, size_t errlen);
void hp75_remove_module(hp75_t *m, int index);
void hp75_map_modules(hp75_t *m);
#define HP75_DIAGNOSTIC_ROM "DIAG75.BIN"
bool hp75_is_diagnostic_rom(const char *name);
/* The 8 KB memory module (HP 82700A): in or out. Either way its 8 KB
   start blank, as a module that was out has lost its contents. The
   HP-75 counts its memory when it starts again (hp75_wake). */
void hp75_set_ram_module(hp75_t *m, bool in);
/* Map 0xC000-0xDFFF as ram_module says, keeping its contents (after
   ram_module was restored with the other registers). */
void hp75_map_ram(hp75_t *m);
/* The Expansion Pod: attach one with kb (32 or 64) KB of electronic disc,
   or take it away (0). Its memory and registers start blank. Its ROM
   (EXPPOD.BIN) is a module in port 3, which the caller plugs in. */
bool hp75_set_pod(hp75_t *m, int kb);
/* The Pod's registers FF60-FF6F (hp75_pod.c); false when there is no Pod. */
bool hp75_pod_write(hp75_t *m, uint16_t addr, const uint8_t *data, int n);
bool hp75_pod_read(hp75_t *m, uint16_t addr, uint8_t *data, int n);
/* The top of RAM + 1: 0xC000, or 0xE000 with the memory module. */
#define HP75_RAM_TOP(m) ((m)->ram_module ? 0xe000u : 0xc000u)

/* Select the page at a slot address into 6000-7FFF (0: the default). */
void hp75_select_slot(hp75_t *m, int slot);

/* Power-on reset with blank RAM (Emu75 init_ram + init_register). */
void hp75_cold_start(hp75_t *m);
/* Wake from deep sleep with RAM kept (Emu75 restart: init_register then
   load_state's power status fix-up). */
void hp75_wake(hp75_t *m);
/* Set the real-time clock from a time (Emu75 maj_date). */
void hp75_set_clock(hp75_t *m, int year, int month, int day, int hour,
                    int min, int sec);

/* Run up to n instructions. Returns Emu75's executeCapricorn codes:
   0 OK, -1 invalid opcode, -2 breakpoint, 1 light sleep, 2 deep sleep. */
int hp75_execute(hp75_t *m, int n);
/* Advance the HP-75 timer by real time and raise its interrupt. */
void hp75_advance_time(hp75_t *m, double seconds);
/* Set the clock back (TMBASE), the timer left as it is. */
void hp75_clock_back(hp75_t *m, double seconds);
/* How far the clock is behind a time (negative: ahead), in seconds. */
double hp75_clock_behind(hp75_t *m, int year, int month, int day, int hour,
                         int min, int sec);
/* One slice of Emu75's simulator() loop: run for `instr` instructions,
   advancing the timer by `seconds`. Handles light sleep (returns at once
   while asleep and nothing is pending). Returns true while running. */
bool hp75_run_slice(hp75_t *m, int instr, double seconds);
/* The same slice in two parts, so a host can run its instructions one at a
   time (the Internal Debugger sees each one) with the same instruction
   stream: hp75_slice_begin advances the timer and takes the slice's one
   interrupt (or the light-sleep wake-up); false when no instructions run
   this slice (off, no ROM, or still asleep). hp75_slice_step runs one
   instruction; false when the slice ends early (sleep, an invalid opcode,
   a frame out on an external HP-IL loop), as Emu75's loop stops then. */
bool hp75_slice_begin(hp75_t *m, double seconds);
bool hp75_slice_step(hp75_t *m);

/* Keyboard: HP-75 key-buffer codes (ASCII, 0x80.. function keys). */
void hp75_key(hp75_t *m, int code);
bool hp75_key_pending(const hp75_t *m);
/* Host key `source` went up: its repeats still queued go, its press stays. */
void hp75_key_drop_repeats(hp75_t *m, int source);
/* For the slices of an HP-75 that is off. Keys typed for a time after it
   went off are dropped, as it would not have seen them; ATTN among them turns
   it on (true), and the keys after it stay. */
bool hp75_keys_while_off(hp75_t *m);
/* Neither off nor waiting in the line editor: a program, a command, or TIME and APPT mode. */
bool hp75_busy(hp75_t *m);
/* A physical key (matrix code from keymap.md, 0x00-0x7F) with the SHIFT
   and CTL lines: goes through the ROM's own keyboard interrupt routine
   (KEYSRV, vector 0x0004), which translates it as the HP-75 does. */
void hp75_phys_key(hp75_t *m, int phys, bool shift, bool ctl);
#define HP75_KEY_SHIFT 0x80   /* face codes of the modifiers (keymap.md) */
#define HP75_KEY_CTL 0x81
#define HP75_KEY_SHIFT_R 0x83
#define HP75_KEY_LOCK 0x48    /* a matrix key: SHIFT LOCK locks the letters in
                                 capitals, LOCK alone unlocks them (the ROM) */

/* Display */
typedef struct {
  char line[HP75_LINE_CHARS + 1]; /* LCDBUF */
  int window;                     /* first character shown on the LCD */
  char lcd[HP75_LCD_CHARS + 1];   /* the 32 characters on the LCD */
  int cursor;                     /* cursor column on the LCD, -1 none */
  int cursor_type;                /* 0 replace, 1 insert */
  uint8_t annunciators;           /* ANNFLG: 8 BATT 4 ERROR 2 PRGM 1 APPT */
  bool running;
} hp75_display_t;
void hp75_get_display(hp75_t *m, hp75_display_t *d);
/* Emu75's own wide view: the window Emu75/DOS shows (up to 78 columns). */
void hp75_get_wide_line(hp75_t *m, char *buf, size_t len, int *cursor);

/* Memory access for tools and tests */
uint8_t hp75_peek(hp75_t *m, uint16_t addr);
void hp75_poke(hp75_t *m, uint16_t addr, uint8_t v);

/* ROM checksums as the HP-75 tests them (Emu75 checkrom): each 8 KB
   chunk must sum (end-around carry) to 0xFF. Returns the number of bad
   chunks and writes a report. */
int hp75_check_roms(hp75_t *m, char *report, size_t len);

/* HP-IL */
void hp75_hpil_init(hp75_t *m);
void hp75_hpil_add_device(hp75_t *m, bool before_external,
                          hp75_hpil_device_fn fn, void *ref);
void hp75_hpil_clear_devices(hp75_t *m);
void hp75_hpil_set_external(hp75_t *m, hp75_hpil_send_fn send, void *ref);
void hp75_hpil_external_return(hp75_t *m, uint16_t frame);
void hp75_hpil_wr(hp75_t *m, int reg, int n);
int hp75_hpil_rd(hp75_t *m, int reg);

/* State: a flat little-endian blob of everything needed to resume. */
size_t hp75_state_size(const hp75_t *m);
size_t hp75_state_save(const hp75_t *m, uint8_t *buf, size_t len);
bool hp75_state_load(hp75_t *m, const uint8_t *buf, size_t len);

#ifdef __cplusplus
}
#endif
#endif
