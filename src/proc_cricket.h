/* Parts from proc_woodstock.h, Copyright 1995, 2003-2009, 2022 Eric Smith <spacewar@gmail.com>
Copyright 2026 Nonpareil native port contributors
SPDX-License-Identifier: GPL-3.0-only

Cricket processor (HP-01 LED wristwatch calculator).

Behavior reimplementation for the Nonpareil native port. The
instruction semantics follow Eric Smith's cricket architecture
definition keyed from US Patent 4,158,285 (ncd/01/patent/01.def, GPL),
cross-checked against the publicly distributed panamatik HP-01
emulator (HP01-Linux.zip, sha256 4abb1af5...); no emulator code is
copied. See doc/native/hp01-sources.md for provenance of the release
and patent microcode listings staged under roms/hp01/.

Nonpareil is free software; you can redistribute it and/or modify it
under the terms of the GNU General Public License version 3 as
published by the Free Software Foundation.  Note that permission is NOT
granted to redistribute or modify Nonpareil under the terms of any other
version, earlier or later, of the General Public License.

This program is distributed in the hope that it will be useful, but
WITHOUT ANY WARRANTY; without even the implied warranty of
MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE.  See the GNU
General Public License version 3 for more details.

You should have received a copy of the GNU General Public License
version 3 along with this program; if not, see
<https://www.gnu.org/licenses/>.
*/

#ifndef PROC_CRICKET_H
#define PROC_CRICKET_H

#include <stdbool.h>
#include <stdint.h>

#include "arch.h"

/* The remaining types (sim_t, bank_t, addr_t, inst_state_t,
 * flow_type_t, reg_detail_t, ...) arrive via the ordered include
 * stack in proc_cricket.c, which includes this header last, following
 * the unguarded-header convention of the other processor files. */

/* The HP-01 word is 12 digits (48 bits).  Register arrays carry two
 * guard positions (16) so a transiently invalid pointer cannot walk
 * off the storage. */
#define CRICKET_WSIZE   12
#define CRICKET_GUARD   16
#define CRICKET_EXPSIZE 3

#define CRICKET_SSIZE 16
#define CRICKET_STACK_SIZE 2

#define CRICKET_PAGE_SIZE 256
#define CRICKET_MAX_PAGE  16
#define CRICKET_MAX_BANK  1
#define CRICKET_ROM_SIZE  (CRICKET_MAX_PAGE * CRICKET_PAGE_SIZE)

/* Instructions per second of the HP-01 ACT. */
#define CRICKET_IPS 3200

/* LED duty: the hardware blanks the display after this many seconds
 * of no key activity (3 s when the last key was TIME). */
#define CRICKET_DISPLAY_TIMEOUT      6.5
#define CRICKET_DISPLAY_TIMEOUT_TIME 3.0

/* Key codes with dedicated hardware roles. */
#define CRICKET_KEY_TIME       51
#define CRICKET_KEY_DATE       52
#define CRICKET_KEY_STOPWATCH  60
#define CRICKET_KEY_READ       62
#define CRICKET_WAKEUP_KEY     63

/* Display cell codes beyond the digits: point, minus, colon,
 * minus-with-point, two blanks. */
#define CRICKET_CELL_POINT   0x0a
#define CRICKET_CELL_MINUS   0x0b
#define CRICKET_CELL_COLON   0x0c
#define CRICKET_CELL_BLANK1  0x0d
#define CRICKET_CELL_MPOINTS 0x0e
#define CRICKET_CELL_BLANK2  0x0f

#define CRICKET_DISPLAY_CELLS 9   /* dsp[11] .. dsp[3] */

typedef digit_t cricket_reg_t [CRICKET_GUARD];

typedef struct
{
  /* unpacked arithmetic registers */
  cricket_reg_t a, b, c, d, m;
  /* hardware registers: display, clock, stopwatch, alarm */
  cricket_reg_t dsp, cl, sw, al;

  /* status, pointer, flag */
  uint16_t s;
  int p;
  uint8_t f;

  /* ROM addressing */
  uint16_t pc;
  uint8_t rom_page;
  uint8_t del_rom;
  int sp;
  uint16_t stack [CRICKET_STACK_SIZE];

  /* carry/branch state */
  bool carry, prev_carry;

  /* keys */
  uint8_t key_buf;
  bool key_down;

  /* display state */
  bool display_on, blink;

  /* power management */
  bool sleeping;
  bool scwp;               /* wakeup every second when armed */

  /* stopwatch control latches */
  bool sw_started, sw_decrement;
  bool alarm_active;

  /* current instruction decode */
  rom_word_t opcode;
  int op6;
  int first, last;
  uint16_t prev_pc;

  /* deterministic test clock: when frozen, watch time advances at
     CRICKET_IPS per executed instruction from frozen_base_seconds,
     independent of the host clock */
  bool frozen_time;
  double frozen_base_seconds;
  uint64_t frozen_base_cycle;
  /* serialized image of the frozen-clock origin (integer microseconds,
   * so the XML state path never stores raw double bits); rebuilt into
   * frozen_base_seconds on restore */
  int64_t frozen_start_us;
  /* observed audio events (alarm, countdown expiry) for tests */
  uint32_t beep_count;

  /* host-time model (see cricket_update_hardware):
     watch time = host wall-clock seconds + clock_offset_us/1e6 */
  int64_t clock_offset_us;
  int64_t last_second;     /* watch time (s) last seen by the hardware */
  int64_t last_hour;       /* days*24+hours at last_second */
  bool wakeup_pending;
  /* stopwatch: value (1/100 s) at anchor, anchor (watch seconds),
     -1 when stopped */
  int64_t sw_base;
  int64_t sw_saved_at_us; /* watch timestamp at state save; zero for older states */
  double sw_anchor;        /* fractional watch seconds, < 0 = stopped */
  /* LED duty */
  double display_until;    /* host monotonic seconds */
  bool stopwatch_keeps_display;

  /* ROM image */
  rom_word_t rom [CRICKET_ROM_SIZE];
  bool rom_exists [CRICKET_ROM_SIZE];

  /* patent (prototype) microcode semantics: s0 follows the key state */
  bool patent_rom;

  /* whether the firmware has ever written the clock (first power-on) */
  bool clock_initialized;

  void (*op_fcn [1024]) (sim_t *sim, int opcode);
} cricket_cpu_reg_t;

/* Pin the watch to a deterministic virtual clock starting at the given
   seconds (days since 1970); time then advances only as instructions
   execute.  Passing a negative value returns to the host clock. */
void cricket_set_frozen_clock (sim_t *sim, double seconds);

/* defined in dis_cricket.c */
bool cricket_disassemble (sim_t        *sim,
			  uint32_t     flags,
			  // input and output:
			  bank_t       *bank,
			  addr_t       *addr,
			  inst_state_t *inst_state,
			  bool         *carry_known_clear,
			  addr_t       *delayed_select_mask,
			  addr_t       *delayed_select_addr,
			  // output:
			  flow_type_t  *flow_type,
			  bank_t       *target_bank,
			  addr_t       *target_addr,
			  char         *buf,
			  int          len);

#endif /* PROC_CRICKET_H */
