/*
Copyright 1995, 2003-2009, 2022 Eric Smith <spacewar@gmail.com>

Nonpareil is free software; you can redistribute it and/or modify it
under the terms of the GNU General Public License version 3 as
published by the Free Software Foundation.  Note that permission is NOT
granted to redistribute or modify Nonpareil under the terms of any other
version, earlier or later, of the General Public License.

Nonpareil is distributed in the hope that it will be useful, but
WITHOUT ANY WARRANTY; without even the implied warranty of
MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE.  See the GNU
General Public License for more details.

You should have received a copy of the GNU General Public License
along with this program (in the file "COPYING"); if not, write to the
Free Software Foundation, Inc., 59 Temple Place - Suite 330, Boston,
MA 02111, USA.
*/

#ifndef PROC_WOODSTOCK_H
#define PROC_WOODSTOCK_H

#include "proc_woodstock_ext_flags.h"

#define WSIZE 14
#define EXPSIZE 3  // two exponent and one exponent sign digit

typedef digit_t reg_t [WSIZE];


#define SSIZE 16
#define STACK_SIZE 2

#define PAGE_SIZE 1024
#define MAX_PAGE 4
#define MAX_BANK 4   /* banks 0 and 1 as on the HP hardware; banks 2 and 3 only for AV_BANK2 */


typedef uint16_t rom_addr_t;


// Architecture variants:

#define AV_P_WRAP_FUNNY  0x01   // pointer compares funny after wrapping
                                // off for ACT 1820-1396, 1820-1523, 1820-1741
                                // on  for ACT 1820-1596, 1820-1812, 1820-2028,
                                //             1820-2530
                                // unknown for NMOS ACT 5061-0428
                                // unknown for Spice series processors
                                //      1820-2105, 1820-2122, 1820-2162-A

#define AV_BANK_USING_S0 0x02

#define AV_SPICE_14_DIGIT_DISP 0x04

// HP-25C CMOS RAM does not implement the ACT bulk-clear command.
#define AV_CMOS_RAM_NO_BULK_CLEAR 0x08

/* HP-10 (KISS): printer opcodes 01120-01720 and print-mode readback via
 * keys->a; see proc_woodstock_hp10.inc. Bits 0x04 and 0x08 belong to
 * the Spice display and CMOS RAM variants. */
#define AV_HP10               0x10

/* HP-38E: the CPU (1820-2122, as in the 37E) has no bank select of its own;
 * the bank select belongs to the banked ROM at @02000-@03777 and is back at
 * bank 0 whenever code outside that ROM runs. The 38E firmware relies on it:
 * bank-1 routines end by jumping or returning into CPU ROM code, and the next
 * key's dispatch toggles from bank 0 (doc/native/upstream-notes/
 * spice-38e-bank-select.md). The 34C and 38C (1820-2162) keep the bank
 * outside it. */
#define AV_BANK_SELECT_IN_ROM 0x20

/* The reconstructed HP-95C (doc/native/hp95c-spec.md D28, D36): a third and a fourth ROM bank,
 * not HP hardware. The ACT's only bank bit still toggles banks 0 and 1 as on
 * the 67/97. Bank 2 is an overlay that the opcodes 01510 ("bank 2 on") and
 * 01560 ("bank 2 off") switch, both unassigned on every Woodstock/Topcat chip
 * and absent from the 67/97 and 95C ROM sources. While it is on, a page that
 * has a bank 2 reads it, and any other page reads as it would with the overlay
 * off. Models without this bit decode both opcodes as the illegal opcodes they
 * always were. Bank 3 (D36) is a second overlay of the same kind, switched by 00200
 * ("bank 3 on") and 00600 ("bank 3 off"); only one overlay is on at a time: turning
 * one on turns the other off. */
#define AV_BANK2 0x40

/* Panamatik's Low Power board stands in for the ACT (native/panamatik.c): the
 * definition's ROM and RAM stay as they are, the board runs them. */
#define AV_LP 0x80

typedef struct
{
  uint32_t arch_variant;

  reg_t a;
  reg_t b;
  reg_t c;
  reg_t y;
  reg_t z;
  reg_t t;
  reg_t m1;
  reg_t m2;

  digit_t f;

  digit_t p;  // 0 to 13 only
  int p_change [3];  // p inc/dec values for last three cycles
                     // -1, 0, or +1

  bool decimal;

  bool carry, prev_carry;

  bool s [SSIZE];                 // ACT flags (status bits)
  bool ext_flag [EXT_FLAG_SIZE];  // external flags, cause status or CRC
                                     // bits to get set

  uint16_t pc;

  bool del_rom_flag;
  uint8_t del_rom;

  inst_state_t inst_state;

  int sp;  /* stack pointer */
  uint16_t stack [STACK_SIZE];

  int prev_pc;  /* used to store complete five-digit octal address of instruction */

  int crc;

  // ACT keyboard scanner

  bool key_scanner_as_flags;   // true if keyboards scanner is used as flags instead of keyboard (19C, 91, 92, 95C)
  uint8_t key_scanner_inputs;
  uint8_t key_scanner_cond_s0_inputs;

  bool key_flag;      /* true if a key is down */
  int key_buf;        /* most recently pressed key */

  // display

  bool display_enable;
  bool display_14_digit;  // true after RESET TWF instruction

  int left_scan;
  int right_scan;
  int display_scan_position;   /* word index, left_scan down to right_scan */
  int display_digit_position;  /* character index, 0 to MAX_DIGIT_POSITION-1 */

  void (* display_scan_fn) (sim_t *sim);

  void (* op_fcn [1024])(struct sim_t *sim, int opcode);

#ifdef NP_NATIVE
  // HP-10 printer (Tony Nixon firmware; see proc_woodstock_hp10.inc)
  uint8_t hp10_buffer [20];   // 6-bit glyph codes, 0x3f = blank
  int hp10_position;          // next write slot, right-to-left
  unsigned hp10_lines;        // lines flushed since reset
#endif

  // ROM:
  int bank_exists [MAX_PAGE];  // bitmap
  bool bank_using_s0;          // if true, use s0 as bank select rather than bank switch instruction (19C, 95C)
  bool bank;                       // only a single global bank bit
  bool bank2;                      // AV_BANK2: the bank 2 overlay is on (D28)
  bool bank3;                      // AV_BANK2: the bank 3 overlay is on (D36); never with bank2
  rom_word_t *rom;
  bool *rom_exists;
  bool *rom_breakpoint;

  // RAM:
  addr_t max_ram;  // highest existing ram address + 1
  addr_t ram_addr;  /* selected RAM address */
  bool *ram_exists;
  reg_t *ram;

  bool (* ram_rd_fcn [256])(struct sim_t *sim);
  bool (* ram_wr_fcn [256])(struct sim_t *sim);

  // chips:
  chip_t *act_chip;
  chip_t *crc_chip;
  chip_t *pick_chip;
} act_reg_t;


// defined in dis_woodstock.c:
bool woodstock_disassemble (sim_t        *sim,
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

enum
{
  event_flag_out_change = first_arch_event,
};

#endif // PROC_WOODSTOCK_H
