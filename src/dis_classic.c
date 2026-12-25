/*
dis_classic.c - disassembler for the HP Classic processor family
(HP-35, HP-45, HP-55, HP-65, HP-80, ...)

Parts from dis_woodstock.c, Copyright 2005-2010 Eric Smith <eric@brouhaha.com>
Copyright 2026 Nonpareil native port contributors
SPDX-License-Identifier: GPL-3.0-only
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

#include <stdbool.h>
#include <stdint.h>

#include "arch.h"
#include "platform.h"
#include "util.h"
#include "display.h"
#include "keyboard.h"
#include "chip.h"
#include "calcdef.h"
#include "proc.h"
#include "digit_ops.h"
#include "proc_classic.h"
#include "proc_int.h"
#include "dis_dialect.h"


/*
 * Opcode decoding mirrors proc_classic.c init_ops() exactly; every
 * opcode the processor implements decodes, everything else renders as
 * "op @%04o".  Instruction semantics (branch target rule, delayed ROM
 * and group select) mirror classic_execute_instruction().
 *
 * Classic addresses are 12 bits: group (bit 11), ROM (bits 10..8) and
 * an 8-bit word address.  goto/jsb targets keep the current group and
 * ROM.  Delayed select modifies the group/ROM of the next branch
 * target, communicated through delayed_select_mask/addr exactly as the
 * Woodstock disassembler does.
 */

#define CLASSIC_ADDR_MASK  0x0fff
#define CLASSIC_GROUP_MASK 0x0800
#define CLASSIC_ROM_MASK   0x0700
#define CLASSIC_PAGE_MASK  0x00ff


typedef struct
{
  const char *mnem [NP_DIALECT_MAX];  // NULL entry: not decoded
  bool can_set_carry;
  bool cond_branch;
} classic_arith_info_t;

/*
 * Type 2 arithmetic instructions (op = opcode >> 5).  The Nonpareil
 * column reproduces the notation of Eric Smith's annotated HP-35 ROM
 * listing and the comments in proc_classic.c; the HP column follows
 * the operand order of HP's own Classic-series ROM listings ("if 0 =
 * s n", "if 0 # c[m]").
 */
static const classic_arith_info_t classic_arith_info [32] =
{
  { { "if b[%s] = 0",   "IF 0 = B[%s]" }, false, true  },  // 0x00
  { { "0 -> b[%s]",     "0 -> B[%s]"   }, false, false },  // 0x01
  { { "if a >= c[%s]",  "IF A >= C[%s]"}, false, true  },  // 0x02
  { { "if c[%s] >= 1",  "IF 0 # C[%s]" }, false, true  },  // 0x03
  { { "b -> c[%s]",     "B -> C[%s]"   }, false, false },  // 0x04
  { { "0 - c -> c[%s]", "0 - C -> C[%s]"}, true, false },  // 0x05
  { { "0 -> c[%s]",     "0 -> C[%s]"   }, false, false },  // 0x06
  { { "0 - c - 1 -> c[%s]", "0 - C - 1 -> C[%s]" }, true, false },  // 0x07
  { { "shift left a[%s]",  "SHIFT LEFT A[%s]"  }, false, false },  // 0x08
  { { "a -> b[%s]",     "A -> B[%s]"   }, false, false },  // 0x09
  { { "a - c -> c[%s]", "A - C -> C[%s]"}, true, false },  // 0x0a
  { { "c - 1 -> c[%s]", "C - 1 -> C[%s]"}, true, false },  // 0x0b
  { { "c -> a[%s]",     "C -> A[%s]"   }, false, false },  // 0x0c
  { { "if c[%s] = 0",   "IF 0 = C[%s]" }, false, true  },  // 0x0d
  { { "a + c -> c[%s]", "A + C -> C[%s]"}, true, false },  // 0x0e
  { { "c + 1 -> c[%s]", "C + 1 -> C[%s]"}, true, false },  // 0x0f
  { { "if a >= b[%s]",  "IF A >= B[%s]"}, false, true  },  // 0x10
  { { "b exchange c[%s]", "B EXCHANGE C[%s]" }, false, false },  // 0x11
  { { "shift right c[%s]", "SHIFT RIGHT C[%s]" }, false, false },  // 0x12
  { { "if a[%s] >= 1",  "IF 0 # A[%s]" }, false, true  },  // 0x13
  { { "shift right b[%s]", "SHIFT RIGHT B[%s]" }, false, false },  // 0x14
  { { "c + c -> c[%s]", "C + C -> C[%s]"}, true, false },  // 0x15
  { { "shift right a[%s]", "SHIFT RIGHT A[%s]" }, false, false },  // 0x16
  { { "0 -> a[%s]",     "0 -> A[%s]"   }, false, false },  // 0x17
  { { "a - b -> a[%s]", "A - B -> A[%s]"}, true, false },  // 0x18
  { { "a exchange b[%s]", "A EXCHANGE B[%s]" }, false, false },  // 0x19
  { { "a - c -> a[%s]", "A - C -> A[%s]"}, true, false },  // 0x1a
  { { "a - 1 -> a[%s]", "A - 1 -> A[%s]"}, true, false },  // 0x1b
  { { "a + b -> a[%s]", "A + B -> A[%s]"}, true, false },  // 0x1c
  { { "a exchange c[%s]", "A EXCHANGE C[%s]" }, false, false },  // 0x1d
  { { "a + c -> a[%s]", "A + C -> A[%s]"}, true, false },  // 0x1e
  { { "a + 1 -> a[%s]", "A + 1 -> A[%s]"}, true, false },  // 0x1f
};

static const char *classic_field_mnem [NP_DIALECT_MAX][8] =
{
  // Classic field select order differs from Woodstock: p m x w wp ms xs s
  { "p", "m", "x", "w", "wp", "ms", "xs", "s" },
  { "P", "M", "X", "W", "WP", "MS", "XS", "S" },
};


static const char *dialect_text (const char *const *text)
{
  np_dialect_t d = np_dialect_get ();
  if (! np_dialect_supported (ARCH_CLASSIC, d))
    d = NP_DIALECT_NONPAREIL;
  return text [d];
}


// Set a status bit, clear it, or branch if it is zero.
static void disassemble_s_op (rom_word_t op1,
			      char *buf,
			      int len)
{
  int arg = op1 >> 6;

  switch (op1 & 0x03c)
    {
    case 0x004:
      buf_printf (& buf, & len, dialect_text ((const char *const [NP_DIALECT_MAX])
		  { "1 -> s%d", "1 -> S%d" }), arg);
      break;
    case 0x014:
      buf_printf (& buf, & len, dialect_text ((const char *const [NP_DIALECT_MAX])
		  { "if s%d = 0", "IF 0 = S%d" }), arg);
      break;
    case 0x024:
      buf_printf (& buf, & len, dialect_text ((const char *const [NP_DIALECT_MAX])
		  { "0 -> s%d", "0 -> S%d" }), arg);
      break;
    default:
      buf_printf (& buf, & len, "op @%04o", op1);
      break;
    }
}


static void disassemble_p_op (rom_word_t op1,
			      char *buf,
			      int len)
{
  int arg = op1 >> 6;

  switch (op1 & 0x03c)
    {
    case 0x00c:
      buf_printf (& buf, & len, dialect_text ((const char *const [NP_DIALECT_MAX])
		  { "%d -> p", "%d -> P" }), arg);
      break;
    case 0x01c:
      /* the emulator implements p-1 only at this exact encoding */
      if (op1 != 0x01c)
	{
	  buf_printf (& buf, & len, "op @%04o", op1);
	  break;
	}
      buf_printf (& buf, & len, "%s", dialect_text ((const char *const [NP_DIALECT_MAX])
		  { "p - 1 -> p", "P - 1 -> P" }));
      break;
    case 0x02c:
      // carry set (branch skipped) when p equals the argument
      buf_printf (& buf, & len, dialect_text ((const char *const [NP_DIALECT_MAX])
		  { "if p # %d", "IF P # %d" }), arg);
      break;
    case 0x03c:
      /* the emulator implements p+1 only at this exact encoding */
      if (op1 != 0x03c)
	{
	  buf_printf (& buf, & len, "op @%04o", op1);
	  break;
	}
      buf_printf (& buf, & len, "%s", dialect_text ((const char *const [NP_DIALECT_MAX])
		  { "p + 1 -> p", "P + 1 -> P" }));
      break;
    default:
      buf_printf (& buf, & len, "op @%04o", op1);
      break;
    }
}


/*
 * HP-65 variant (arch_flags bit 2): the program-memory controller and
 * extra flag ops installed by hp65_install_ops().  Names follow the
 * Classic opcode table in Eric Smith's instruction-set notes; the
 * HP-65-only flag ops use the Woodstock-era "sf"/"fs?c" notation.
 */
static bool classic_disassemble_hp65 (rom_word_t op1, char *buf, int len)
{
  if (((op1 & 0x7f) == 0x20) && (op1 > 0x20))
    {
      buf_printf (& buf, & len, dialect_text ((const char *const [NP_DIALECT_MAX])
		  { "1 -> f %d", "1 -> F %d" }), op1 >> 7);
      return true;
    }
  if ((op1 & 0x7f) == 0x60)
    {
      buf_printf (& buf, & len, dialect_text ((const char *const [NP_DIALECT_MAX])
		  { "fs?c %d", "FS?C %d" }), op1 >> 7);
      return true;
    }
  switch (op1)
    {
    case 0x040:
      buf_printf (& buf, & len, "%s", dialect_text ((const char *const [NP_DIALECT_MAX])
		  { "buffer -> rom address", "BUFFER -> ROM ADDRESS" }));
      return true;
    case 0x078:
      buf_printf (& buf, & len, "%s", dialect_text ((const char *const [NP_DIALECT_MAX])
		  { "end -> a", "END -> A" }));
      return true;
    case 0x080:
      buf_printf (& buf, & len, "%s", dialect_text ((const char *const [NP_DIALECT_MAX])
		  { "memory insert", "MEMORY INSERT" }));
      return true;
    case 0x100:
      buf_printf (& buf, & len, "%s", dialect_text ((const char *const [NP_DIALECT_MAX])
		  { "mark and search", "MARK AND SEARCH" }));
      return true;
    case 0x180:
      buf_printf (& buf, & len, "%s", dialect_text ((const char *const [NP_DIALECT_MAX])
		  { "memory delete", "MEMORY DELETE" }));
      return true;
    case 0x280:
      buf_printf (& buf, & len, "%s", dialect_text ((const char *const [NP_DIALECT_MAX])
		  { "search for label", "SEARCH FOR LABEL" }));
      return true;
    case 0x300:
      buf_printf (& buf, & len, "%s", dialect_text ((const char *const [NP_DIALECT_MAX])
		  { "pointer advance", "POINTER ADVANCE" }));
      return true;
    case 0x380:
      buf_printf (& buf, & len, "%s", dialect_text ((const char *const [NP_DIALECT_MAX])
		  { "memory initialize", "MEMORY INITIALIZE" }));
      return true;
    default:
      return false;
    }
}
static void disassemble_misc (sim_t *sim,
			      rom_word_t op1,
			      addr_t addr,
			      flow_type_t *flow_type,
			      bank_t *target_bank,
			      addr_t *target_addr,
			      char *buf,
			      int len,
			      addr_t *new_delayed_select_mask,
			      addr_t *new_delayed_select_addr)
{
  int rom = op1 >> 7;

  if ((sim->arch_flags & 2) && classic_disassemble_hp65 (op1, buf, len))
    return;
  if (op1 == 0x000)
    buf_printf (& buf, & len, "%s", dialect_text ((const char *const [NP_DIALECT_MAX])
		{ "nop", "NO OPERATION" }));
  else if (op1 == 0x034)
    buf_printf (& buf, & len, "%s", dialect_text ((const char *const [NP_DIALECT_MAX])
		{ "clear status", "CLEAR STATUS" }));
  else if ((op1 & 0x7f) == 0x074)
    {
      // delayed select rom n (HP-55 and later Classic ROMs)
      buf_printf (& buf, & len, dialect_text ((const char *const [NP_DIALECT_MAX])
		  { "delayed rom %d", "DELAYED ROM %d" }), rom);
      *new_delayed_select_mask = CLASSIC_ROM_MASK;
      *new_delayed_select_addr = rom << 8;
    }
  else if ((op1 == 0x234) || (op1 == 0x2b4))
    {
      // delayed select group 0 / 1
      buf_printf (& buf, & len, dialect_text ((const char *const [NP_DIALECT_MAX])
		  { "delayed group %d", "DELAYED GROUP %d" }),
		  (op1 >> 7) & 1);
      *new_delayed_select_mask = CLASSIC_GROUP_MASK;
      *new_delayed_select_addr = ((op1 >> 7) & 1) << 11;
    }
  else if ((op1 & 0x078) == 0x010)
    {
      // select rom n: next fetch comes from the new ROM at the same
      // word address (group unchanged)
      buf_printf (& buf, & len, dialect_text ((const char *const [NP_DIALECT_MAX])
		  { "select rom %d", "SELECT ROM %d" }), rom);
      *flow_type = flow_uncond_branch;
      *target_bank = 0;
      *target_addr = (addr & CLASSIC_GROUP_MASK) | (rom << 8) | (addr & CLASSIC_PAGE_MASK);  // addr is post-increment
    }
  else if (op1 == 0x030)
    {
      buf_printf (& buf, & len, "%s", dialect_text ((const char *const [NP_DIALECT_MAX])
		  { "return", "RETURN" }));
      *flow_type = flow_subroutine_return;
    }
  else if (op1 == 0x0d0)
    {
      buf_printf (& buf, & len, "%s", dialect_text ((const char *const [NP_DIALECT_MAX])
		  { "keys -> rom address", "KEYS -> ROM ADDRESS" }));
      *flow_type = flow_uncond_branch_keycode;
    }
  else if (op1 == 0x270)
    {
      buf_printf (& buf, & len, "%s", dialect_text ((const char *const [NP_DIALECT_MAX])
		  { "c -> data address", "C -> DATA ADDRESS" }));
    }
  else if (op1 == 0x2f0)
    {
      buf_printf (& buf, & len, "%s", dialect_text ((const char *const [NP_DIALECT_MAX])
		  { "c -> data", "C -> DATA" }));
    }
  else if (op1 == 0x200)
    {
      buf_printf (& buf, & len, "%s", dialect_text ((const char *const [NP_DIALECT_MAX])
		  { "rom address -> buffer", "ROM ADDRESS -> BUFFER" }));
    }
  else if ((op1 & 0x0ef) == 0x0e8)
    {
      buf_printf (& buf, & len, "%s", dialect_text ((const char *const [NP_DIALECT_MAX])
		  { "data -> c", "DATA -> C" }));
    }
  else if (((op1 >> 6) <= 9) && ((op1 & 0x03f) == 0x018))
    {
      buf_printf (& buf, & len, dialect_text ((const char *const [NP_DIALECT_MAX])
		  { "load constant %d", "LOAD CONSTANT %d" }), op1 >> 6);
    }
  else if ((op1 & 0x00f) == 0x008)
    {
      // type 5 instructions: the eight base ops of init_ops(), with
      // bits 9..8 and bit 4 as don't-cares exactly as assigned there
      switch ((op1 >> 4) & 0x3f)
	{
	case 0x02:
	  buf_printf (& buf, & len, "%s", dialect_text ((const char *const [NP_DIALECT_MAX])
		      { "display toggle", "DISPLAY TOGGLE" }));
	  break;
	case 0x0a:
	  buf_printf (& buf, & len, "%s", dialect_text ((const char *const [NP_DIALECT_MAX])
		      { "c exchange m", "C EXCHANGE M" }));
	  break;
	case 0x12:
	  buf_printf (& buf, & len, "%s", dialect_text ((const char *const [NP_DIALECT_MAX])
		      { "c -> stack", "C -> STACK" }));
	  break;
	case 0x1a:
	  buf_printf (& buf, & len, "%s", dialect_text ((const char *const [NP_DIALECT_MAX])
		      { "stack -> a", "STACK -> A" }));
	  break;
	case 0x22:
	  buf_printf (& buf, & len, "%s", dialect_text ((const char *const [NP_DIALECT_MAX])
		      { "display off", "DISPLAY OFF" }));
	  break;
	case 0x2a:
	  buf_printf (& buf, & len, "%s", dialect_text ((const char *const [NP_DIALECT_MAX])
		      { "m -> c", "M -> C" }));
	  break;
	case 0x32:
	  buf_printf (& buf, & len, "%s", dialect_text ((const char *const [NP_DIALECT_MAX])
		      { "down rotate", "DOWN ROTATE" }));
	  break;
	case 0x3a:
	  buf_printf (& buf, & len, "%s", dialect_text ((const char *const [NP_DIALECT_MAX])
		      { "clear registers", "CLEAR REGISTERS" }));
	  break;
	default:
	  buf_printf (& buf, & len, "op @%04o", op1);
	  break;
	}
    }
  else if ((op1 & 0x03c) == 0x004 ||
	   (op1 & 0x03c) == 0x014 ||
	   (op1 & 0x03c) == 0x024)
    {
      disassemble_s_op (op1, buf, len);
      if ((op1 & 0x03c) == 0x014)
	*flow_type = flow_cond_branch;
    }
  else if ((op1 & 0x03c) == 0x00c ||
	   (op1 & 0x03c) == 0x01c ||
	   (op1 & 0x03c) == 0x02c ||
	   (op1 & 0x03c) == 0x03c)
    {
      disassemble_p_op (op1, buf, len);
      if ((op1 & 0x03c) == 0x02c)
	*flow_type = flow_cond_branch;
    }
  else
    buf_printf (& buf, & len, "op @%04o", op1);
}


bool classic_disassemble (sim_t        *sim,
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
			  int          len)
{
  bool new_carry_known_clear = true;
  addr_t new_delayed_select_mask = 0;
  addr_t new_delayed_select_addr = 0;
  rom_word_t op1;

  if (*inst_state != inst_normal)
    return false;

  if (! sim_read_rom (sim, *bank, *addr, & op1))
    return false;

  if (flags & DIS_FLAG_LISTING)
    buf_printf (& buf, & len, "%05o: %04o  ", *addr, op1);

  if (flags & DIS_FLAG_LABEL)
    buf_printf (& buf, & len, "<label>  ");

  addr_t next_addr = (*addr + 1) & CLASSIC_ADDR_MASK;
  *addr = next_addr;
  *flow_type = flow_no_branch;
  *target_bank = *bank;
  *target_addr = 0;

  switch (op1 & 3)
    {
    case 0:  // misc
      disassemble_misc (sim, op1, next_addr,
			flow_type, target_bank, target_addr, buf, len,
			& new_delayed_select_mask, & new_delayed_select_addr);
      break;

    case 1:  // jsb
      buf_printf (& buf, & len, "%s %%s",
		  dialect_text ((const char *const [NP_DIALECT_MAX])
		      { "jsb", "JSB" }));
      *target_addr = ((next_addr - 1) & (CLASSIC_GROUP_MASK | CLASSIC_ROM_MASK))
	| (op1 >> 2);
      *flow_type = flow_subroutine_call;
      break;

    case 2:  // arithmetic
      {
	const classic_arith_info_t *info =
	  & classic_arith_info [op1 >> 5];
	const char *field =
	  classic_field_mnem [np_dialect_supported (ARCH_CLASSIC, np_dialect_get ())
			      ? np_dialect_get () : NP_DIALECT_NONPAREIL]
			     [(op1 >> 2) & 7];
	buf_printf (& buf, & len, dialect_text (info->mnem), field);
	if (info->can_set_carry)
	  new_carry_known_clear = false;
	if (info->cond_branch)
	  *flow_type = flow_cond_branch;
      }
      break;

    case 3:  // if no carry go to
      if (*carry_known_clear)
	{
	  *flow_type = flow_uncond_branch;
	  buf_printf (& buf, & len, "%s %%s",
		      dialect_text ((const char *const [NP_DIALECT_MAX])
			  { "go to", "GO TO" }));
	}
      else
	{
	  *flow_type = flow_cond_branch;
	  buf_printf (& buf, & len, "%s %%s",
		      dialect_text ((const char *const [NP_DIALECT_MAX])
			  { "if no carry go to", "IF NO CARRY GO TO" }));
	}
      *target_addr = ((next_addr - 1) & (CLASSIC_GROUP_MASK | CLASSIC_ROM_MASK))
	| (op1 >> 2);
      break;
    }

  // A pending delayed ROM/group select applies to this instruction's
  // branch target, exactly as classic_execute_instruction() applies
  // del_rom/del_group to the next PC.
  if (*delayed_select_mask)
    {
      if (*flow_type == flow_no_branch)
	{
	  warning ("delayed select precedes non-branch instruction!\n");
	  *flow_type = flow_uncond_branch;
	}
      *target_addr = (*target_addr & ~ *delayed_select_mask) |
	(*delayed_select_mask & *delayed_select_addr);
    }

  *carry_known_clear = new_carry_known_clear;
  *delayed_select_mask = new_delayed_select_mask;
  *delayed_select_addr = new_delayed_select_addr;

  return true;
}
