/*
Copyright 2004-2023 Eric Smith <spacewar@gmail.com>
SPDX-License-Identifier: GPL-3.0-only

Nonpareil Nut disassembler with selectable historical mnemonic standards.

This program is free software; you can redistribute it and/or modify
it under the terms of the GNU General Public License version 3 as
published by the Free Software Foundation.

Note that permission is NOT granted to redistribute and/or modify
this file under the terms of any other version, earlier or
later, of the GNU General Public License.

This program is distributed in the hope that it will be useful, but
WITHOUT ANY WARRANTY; without even the implied warranty of
MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE.  See the GNU
General Public License version 3 for more details.

You should have received a copy of the GNU General Public License
version 3 along with this program (in the file "gpl-3.0.txt"); if
not, see <https://www.gnu.org/licenses/>.

Mnemonic tables for the HP, Jacobs/De Arras and Zencode dialects are
adapted from the V41 emulator's trace instruction sets (HP41Trace.cpp,
Copyright (c) 2001 Zharkoi Oleg, GPL-2.0-or-later, distributed with
V41 by Warren Furlow). Selected mappings have independent source fixtures
from HP VASM listings, the ZENROM manual and appendix F of "MCODE for
Beginners". See doc/native/nut-dialect-audit.md for exact coverage and
unverified peripheral/extension vocabulary.
*/

#include "lite_features.h"
#include <stdbool.h>
#include <stdint.h>
#include <stdio.h>

#include "arch.h"
#include "platform.h"
#include "util.h"
#include "display.h"
#include "keyboard.h"
#include "chip.h"
#include "calcdef.h"
#include "proc.h"
#include "digit_ops.h"
#include "proc_nut.h"
#include "dis_dialect.h"


#define DIALECTS 4  // nonpareil, hp, jacobs, zencode


static np_dialect_t nut_dialect (void)
{
  np_dialect_t d = np_dialect_get ();
  if (! np_dialect_supported (ARCH_NUT, d))
    return NP_DIALECT_NONPAREIL;
  return d;
}


static int nut_disassemble_selpf (int op1,
				  inst_state_t *inst_state,
				  bool *new_carry_known_clear,
				  char *buf,
				  int len)
{
  if (op1 & 0x001)
  {
    *inst_state = inst_normal;
  }

  if ((op1 & 0x003) == 0x000)
    buf_printf(&buf, &len, "pfchnr 0x%02x", op1 >> 2);
  else if ((op1 & 0x003) == 0x001)
    buf_printf(&buf, &len, "pfchr  0x%02x", op1 >> 2);
  else if ((op1 & 0x03f) == 0x03a)
    buf_printf(&buf, &len, "c=pfnr %d", op1 >> 6);
  else if ((op1 & 0x03f) == 0x03b)
    buf_printf(&buf, &len, "c=pfr  %d", op1 >> 6);
  else if ((op1 & 0x03f) == 0x003)
    buf_printf(&buf, &len, "?pfsft %d", op1 >> 6);
  else
    buf_printf(&buf, &len, "??? 0x%03x", op1);

  return true;
}


static const char *nut_short_branch_mnem [DIALECTS] =
  { "goto %s", "GOTO %s", "JNC %s", "JNC %s" };

static const char *nut_short_branch_cond_mnem [2][DIALECTS] =
{
  { "?c goto %s",  "GOC %s",  "JC %s",  "JC %s"  },  // carry set
  { "?nc goto %s", "GONC %s", "JNC %s", "JNC %s" }   // carry clear
};


static int nut_disassemble_short_branch (rom_word_t op1,
					 bank_t *bank,
					 addr_t *addr,
					 bool *carry_known_clear,
					 flow_type_t *flow_type,
					 bank_t *target_bank,
					 addr_t *target_addr,
					 char *buf,
					 int len)
{
  int offset;
  bool cond_c, uncond = false;
  np_dialect_t d = nut_dialect ();

  offset = (op1 >> 3) & 0x3f;
  if (op1 & 0x200)
    offset -= 64;
  *target_addr = ((*addr) + offset - 1) & 0xffff;
  *target_bank = *bank;

  cond_c = (op1 >> 2) & 1;

  if ((! cond_c) && * carry_known_clear)
    uncond = true;

  *flow_type = uncond ? flow_uncond_branch : flow_cond_branch;

  if (! uncond)
    buf_printf (& buf, & len, "%s",
		nut_short_branch_cond_mnem [cond_c ? 0 : 1] [d]);
  else
    buf_printf (& buf, & len, "%s", nut_short_branch_mnem [d]);

  return true;
}


// Long branch (class 1).  Conditional spellings follow V41; the
// unconditional HP forms GOSUB/GOLONG/GOTO follow HP's VASM listings,
// which print the plain mnemonic when the branch is always taken.
static const char *nut_long_call_mnem [2][DIALECTS] =
{
  { "?c gosub %s",  "GSUBC %s",   "?CXQ %s",  "CXQ %s"  },   // carry set
  { "?nc gosub %s", "GSUBNC %s",  "?NCXQ %s", "NCXQ %s" }    // carry clear
};

static const char *nut_long_call_uncond_mnem [DIALECTS] =
  { "gosub %s", "GOSUB %s", "?NCXQ %s", "NCXQ %s" };

static const char *nut_long_jump_mnem [2][DIALECTS] =
{
  { "?c golong %s",  "GOLC %s",   "?CGO %s",  "CGO %s"  },   // carry set
  { "?nc golong %s", "GOLNC %s",  "?NCGO %s", "NCGO %s" }    // carry clear
};

static const char *nut_long_jump_uncond_mnem [DIALECTS] =
  { "golong %s", "GOLONG %s", "?NCGO %s", "NCGO %s" };

// Three-word HP-41 relative-call/-jump sequences (targets 0fd9/0fda/
// 0fdd/0fde and 23d0..23ed family).
static const char *nut_long_rel_call_mnem [DIALECTS] =
  { NULL, "GSB41C %s", "?NCXQREL %s", "NCXQREL %s" };

static const char *nut_long_rel_jump_mnem [DIALECTS] =
  { NULL, "GOL41C %s", "?NCGOREL %s", "NCGOREL %s" };


// V41-format presentation (native/v41_format.c): spellings of a two-word
// long branch in the current dialect, without carry analysis (as V41 shows
// them), and of its three-word relative form. op2 bits 1..0 select
// NCXQ/CXQ/NCGO/CGO. Each result is a format with one "%s" for the target;
// *rel is NULL when the dialect has no relative spelling.
void nut_long_branch_spelling (rom_word_t op2, const char **plain,
			       const char **rel)
{
  np_dialect_t d = nut_dialect ();
  bool call = ! (op2 & 2), cond_c = (op2 & 1) != 0;
  if (plain)
    *plain = call ? nut_long_call_mnem [cond_c ? 0 : 1] [d]
		  : nut_long_jump_mnem [cond_c ? 0 : 1] [d];
  if (rel)
    *rel = call ? nut_long_rel_call_mnem [d] : nut_long_rel_jump_mnem [d];
}


static bool nut_disassemble_long_branch (uint32_t flags,
					 rom_word_t op1,
					 rom_word_t op2,
					 rom_word_t op3,
					 addr_t *addr,
					 bank_t *bank,
					 bool *carry_known_clear,
					 flow_type_t *flow_type,
					 bank_t *target_bank,
					 addr_t *target_addr,
					 char *buf,
					 int len)
{
  bool cond_c, call, uncond;
  bool special_41 = false;
  bool set_hex = false;
  bool rel_41 = false;
  int special_page = -1;
  np_dialect_t d = nut_dialect ();

  *target_addr = (op1 >> 2) | ((op2 & 0x3fc) << 6);
  *target_bank = *bank;

  cond_c = op2 & 0x001;
  call = ! (op2 & 0x002);

  uncond = (! cond_c) && (* carry_known_clear);

  if (call && (flags & DIS_FLAG_NUT_41_JUMPS))
    {
      special_41 = true;
      switch (*target_addr)
	{
	case 0x0fd9:
	  set_hex = true;
	  [[fallthrough]];
	case 0x0fda:
	  *target_addr = (*addr & 0xfc00) + op3;
	  rel_41 = true;
	  call = false;
	  break;
	case 0x0fdd:
	  set_hex = true;
	  [[fallthrough]];
	case 0x0fde:
	  *target_addr = (*addr & 0xfc00) + op3;
	  rel_41 = true;
	  call = true;
	  break;
	case 0x23d0:
	  *target_addr = (*addr & 0xf000) + 0x0000 + op3;
	  special_page = 0;
	  call = false;
	  break;
	case 0x23d2:
	  *target_addr = (*addr & 0xf000) + 0x0000 + op3;
	  special_page = 0;
	  call = true;
	  break;
	case 0x23d9:
	  *target_addr = (*addr & 0xf000) + 0x0400 + op3;
	  special_page = 1;
	  call = false;
	  break;
	case 0x23db:
	  *target_addr = (*addr & 0xf000) + 0x0400 + op3;
	  special_page = 1;
	  call = true;
	  break;
	case 0x23e2:
	  *target_addr = (*addr & 0xf000) + 0x0800 + op3;
	  special_page = 2;
	  call = false;
	  break;
	case 0x23e4:
	  *target_addr = (*addr & 0xf000) + 0x0800 + op3;
	  special_page = 2;
	  call = true;
	  break;
	case 0x23eb:
	  *target_addr = (*addr & 0xf000) + 0x0c00 + op3;
	  special_page = 3;
	  call = false;
	  break;
	case 0x23ed:
	  *target_addr = (*addr & 0xf000) + 0x0c00 + op3;
	  special_page = 3;
	  call = true;
	  break;
	default:
	  special_41 = false;
	}
    }

  if (call)
    *flow_type = flow_subroutine_call;
  else
    *flow_type = uncond ? flow_uncond_branch : flow_cond_branch;

  if (d != NP_DIALECT_NONPAREIL)
    {
      // Historical dialects: three-word relative forms use the
      // dedicated V41 names; everything else uses the conditional or
      // (HP only, VASM style) unconditional long-branch spellings.
      if (rel_41)
	buf_printf (& buf, & len, "%s",
		    call ? nut_long_rel_call_mnem [d]
			 : nut_long_rel_jump_mnem [d]);
      else if (call)
	buf_printf (& buf, & len, "%s",
		    uncond ? nut_long_call_uncond_mnem [d]
			   : nut_long_call_mnem [cond_c ? 0 : 1] [d]);
      else
	buf_printf (& buf, & len, "%s",
		    uncond ? nut_long_jump_uncond_mnem [d]
			   : nut_long_jump_mnem [cond_c ? 0 : 1] [d]);
      return true;
    }

  if (special_41)
    {
      if (special_page >= 0)
	buf_printf (& buf, & len, "x%s%d %%s", call ? "gosub" : "golong", special_page);
      else if (set_hex)
        buf_printf (& buf, & len, "x%s %%s", call ? "gosubh" : "golongh");
      else
        buf_printf (& buf, & len, "x%s %%s", call ? "gosub" : "golong");
    }
  else
    {
      if (! uncond)
	buf_printf (& buf, & len, "?%s ", cond_c ? "c " : "nc");
      buf_printf (& buf, & len, "%s %%s", call ? "gosub" : "golong");
    }

  return true;
}


typedef struct
{
  char *mnem;
  bool can_set_carry;
  flow_type_t flow_type;
} inst_info_t;


// Class 0 subclass 0: nop / wrrom / enbank / wr pil.
static const char *nut_op00 [DIALECTS][16] =
  {
    {
      /* nonpareil */
      /* 0x000 */ "nop",
      /* 0x040 */ "wrrom",
      /* 0x080 */ NULL,
      /* 0x0c0 */ NULL,
      /* 0x100 */ "enbank 1",
      /* 0x140 */ "enbank 3",
      /* 0x180 */ "enbank 2",
      /* 0x1c0 */ "enbank 4",
      /* 0x200 */ "wr pil0",
      /* 0x240 */ "wr pil1",
      /* 0x280 */ "wr pil2",
      /* 0x2c0 */ "wr pil3",
      /* 0x300 */ "wr pil4",
      /* 0x340 */ "wr pil5",
      /* 0x380 */ "wr pil6",
      /* 0x3c0 */ "wr pil7",
    },
    {
      /* HP (VASM / V41) */
      /* 0x000 */ "NOP",
      /* 0x040 */ "WMLDL",
      /* 0x080 */ "#080",
      /* 0x0c0 */ "#0C0",
      /* 0x100 */ "ENROM1",
      /* 0x140 */ "ENROM3",
      /* 0x180 */ "ENROM2",
      /* 0x1c0 */ "ENROM4",
      /* 0x200 */ "HPIL=C 0",
      /* 0x240 */ "HPIL=C 1",
      /* 0x280 */ "HPIL=C 2",
      /* 0x2c0 */ "HPIL=C 3",
      /* 0x300 */ "HPIL=C 4",
      /* 0x340 */ "HPIL=C 5",
      /* 0x380 */ "HPIL=C 6",
      /* 0x3c0 */ "HPIL=C 7",
    },
    {
      /* Jacobs / De Arras */
      /* 0x000 */ "NOP",
      /* 0x040 */ "WROM",
      /* 0x080 */ "#080",
      /* 0x0c0 */ "#0C0",
      /* 0x100 */ "ENROM1",
      /* 0x140 */ "ENROM3",
      /* 0x180 */ "ENROM2",
      /* 0x1c0 */ "ENROM4",
      /* 0x200 */ "HPIL=C 0",
      /* 0x240 */ "HPIL=C 1",
      /* 0x280 */ "HPIL=C 2",
      /* 0x2c0 */ "HPIL=C 3",
      /* 0x300 */ "HPIL=C 4",
      /* 0x340 */ "HPIL=C 5",
      /* 0x380 */ "HPIL=C 6",
      /* 0x3c0 */ "HPIL=C 7",
    },
    {
      /* Zencode (ZENROM) */
      /* 0x000 */ "NOP",
      /* 0x040 */ "WMLDL",
      /* 0x080 */ "#080",
      /* 0x0c0 */ "#0C0",
      /* 0x100 */ "ENBANK1",
      /* 0x140 */ "ENBANK3",
      /* 0x180 */ "ENBANK2",
      /* 0x1c0 */ "ENBANK4",
      /* 0x200 */ "HPIL=C 0",
      /* 0x240 */ "HPIL=C 1",
      /* 0x280 */ "HPIL=C 2",
      /* 0x2c0 */ "HPIL=C 3",
      /* 0x300 */ "HPIL=C 4",
      /* 0x340 */ "HPIL=C 5",
      /* 0x380 */ "HPIL=C 6",
      /* 0x3c0 */ "HPIL=C 7",
    }
  };


// Class 0 subclass 6: G/M/F(ST buffer)/ST moves.
static const char *nut_op18 [DIALECTS][16] =
  {
    { /* nonpareil */
      /* 0x018 */ NULL,   /* 0x058 */ "g=c",  /* 0x098 */ "c=g",
      /* 0x0d8 */ "c<>g", /* 0x118 */ NULL,   /* 0x158 */ "m=c",
      /* 0x198 */ "c=m",  /* 0x1d8 */ "c<>m", /* 0x218 */ NULL,
      /* 0x258 */ "f=sb", /* 0x298 */ "sb=f", /* 0x2d8 */ "f<>sb",
      /* 0x318 */ NULL,   /* 0x358 */ "st=c", /* 0x398 */ "c=st",
      /* 0x3d8 */ "c<>st" },
    { /* HP */
      /* 0x018 */ NULL,   /* 0x058 */ "G=C",  /* 0x098 */ "C=G",
      /* 0x0d8 */ "CGEX", /* 0x118 */ NULL,   /* 0x158 */ "M=C",
      /* 0x198 */ "C=M",  /* 0x1d8 */ "CMEX", /* 0x218 */ NULL,
      /* 0x258 */ "F=SB", /* 0x298 */ "SB=F", /* 0x2d8 */ "FEXSB",
      /* 0x318 */ NULL,   /* 0x358 */ "ST=C", /* 0x398 */ "C=ST",
      /* 0x3d8 */ "CSTEX" },
    { /* Jacobs / De Arras */
      /* 0x018 */ NULL,   /* 0x058 */ "G=C",  /* 0x098 */ "C=G",
      /* 0x0d8 */ "C<>G", /* 0x118 */ NULL,   /* 0x158 */ "M=C",
      /* 0x198 */ "C=M",  /* 0x1d8 */ "C<>M", /* 0x218 */ NULL,
      /* 0x258 */ "T=ST", /* 0x298 */ "ST=T", /* 0x2d8 */ "ST<>T",
      /* 0x318 */ NULL,   /* 0x358 */ "ST=C", /* 0x398 */ "C=ST",
      /* 0x3d8 */ "C<>ST" },
    { /* Zencode */
      /* 0x018 */ NULL,   /* 0x058 */ "G=C",  /* 0x098 */ "C=G",
      /* 0x0d8 */ "C<>G", /* 0x118 */ NULL,   /* 0x158 */ "M=C",
      /* 0x198 */ "C=M",  /* 0x1d8 */ "C<>M", /* 0x218 */ NULL,
      /* 0x258 */ "F=ST", /* 0x298 */ "ST=F", /* 0x2d8 */ "ST<>F",
      /* 0x318 */ NULL,   /* 0x358 */ "ST=C", /* 0x398 */ "C=ST",
      /* 0x3d8 */ "C<>ST" }
  };


static inst_info_t nut_op20_base [16] =
  {
    { /* 0x020 */ "pop stk",     false, flow_no_branch },
    { /* 0x060 */ "powoff",      false, flow_no_branch },
    { /* 0x0a0 */ "sel p",       false, flow_no_branch },
    { /* 0x0e0 */ "sel q",       false, flow_no_branch },
    { /* 0x120 */ "? p=q",       true,  flow_no_branch  },
    { /* 0x160 */ "lld",         true,  flow_no_branch  },
    { /* 0x1a0 */ "clr abc",     false, flow_no_branch },
    { /* 0x1e0 */ "goto c",      false, flow_no_branch },
    { /* 0x220 */ "c=keys",      false, flow_no_branch },
    { /* 0x260 */ "set hex",     false, flow_no_branch },
    { /* 0x2a0 */ "set dec",     false, flow_no_branch },
    { /* 0x2e0 */ "disp off",    false, flow_no_branch },
    { /* 0x320 */ "disp toggle", false, flow_no_branch },
    { /* 0x360 */ "?c rtn",      false, flow_cond_subroutine_return },
    { /* 0x3a0 */ "?nc rtn",     false, flow_cond_subroutine_return },
    { /* 0x3e0 */ "rtn",         false, flow_subroutine_return }
  };

static const char *nut_op20_dialect [DIALECTS][16] =
  {
    { /* nonpareil: nut_op20_base strings */ },
    { /* HP */
      /* 0x020 */ "SPOPND",
      /* 0x060 */ "POWOFF",
      /* 0x0a0 */ "SELP",
      /* 0x0e0 */ "SELQ",
      /* 0x120 */ "?P=Q",
      /* 0x160 */ "?LLD",
      /* 0x1a0 */ "CLRABC",
      /* 0x1e0 */ "GOTOC",
      /* 0x220 */ "C=KEYS",
      /* 0x260 */ "SETHEX",
      /* 0x2a0 */ "SETDEC",
      /* 0x2e0 */ "DISOFF",
      /* 0x320 */ "DISTOG",
      /* 0x360 */ "RTNC",
      /* 0x3a0 */ "RTNNC",
      /* 0x3e0 */ "RTN" },
    { /* Jacobs / De Arras */
      /* 0x020 */ "XQ>GO",
      /* 0x060 */ "POWOFF",
      /* 0x0a0 */ "SLCTP",
      /* 0x0e0 */ "SLCTQ",
      /* 0x120 */ "?P=Q",
      /* 0x160 */ "?LOWBAT",
      /* 0x1a0 */ "A=B=C=0",
      /* 0x1e0 */ "GOTOADR",
      /* 0x220 */ "C=KEY",
      /* 0x260 */ "SETHEX",
      /* 0x2a0 */ "SETDEC",
      /* 0x2e0 */ "DSPOFF",
      /* 0x320 */ "DSPTOG",
      /* 0x360 */ "?CRTN",
      /* 0x3a0 */ "?NCRTN",
      /* 0x3e0 */ "RTN" },
    { /* Zencode */
      /* 0x020 */ "CLRRTN",
      /* 0x060 */ "POWOFF",
      /* 0x0a0 */ "PT=P",
      /* 0x0e0 */ "PT=Q",
      /* 0x120 */ "?P=Q",
      /* 0x160 */ "?BAT",
      /* 0x1a0 */ "ABC=0",
      /* 0x1e0 */ "GTOC",
      /* 0x220 */ "C=KEY",
      /* 0x260 */ "SETHEX",
      /* 0x2a0 */ "SETDEC",
      /* 0x2e0 */ "DISOFF",
      /* 0x320 */ "DISTOG",
      /* 0x360 */ "CRTN",
      /* 0x3a0 */ "NCRTN",
      /* 0x3e0 */ "RTN" }
  };


// Class 0 subclass C. Opcode 0x030 means display blink on Voyager,
// ROMBLK on HEPAX. Select its Voyager fallback using the model platform,
// not the selected vocabulary. Other unverified Voyager names retain
// Nonpareil spelling. See doc/native/nut-dialect-audit.md.
static const char *nut_op30 [DIALECTS][16] =
  {
    { /* nonpareil */
      /* 0x030 */ "disp blink",  // voyager only, HEPAX uses it to relocate ROM
      /* 0x070 */ "n=c",
      /* 0x0b0 */ "c=n",
      /* 0x0f0 */ "c<>n",
      /* 0x130 */ "ldi",  /* handled elsewhere */
      /* 0x170 */ "stk=c",
      /* 0x1b0 */ "c=stk",
      /* 0x1f0 */ "wptog",  // HEPAX write protect toggle
      /* 0x230 */ "goto keys",
      /* 0x270 */ "sel ram",
      /* 0x2b0 */ "clr regs",
      /* 0x2f0 */ "data=c",
      /* 0x330 */ "cxisa",
      /* 0x370 */ "c=c|a",
      /* 0x3b0 */ "c=c&a",
      /* 0x3f0 */ "sel pfad" },
    { /* HP */
      /* 0x030 */ "ROMBLK",
      /* 0x070 */ "N=C",
      /* 0x0b0 */ "C=N",
      /* 0x0f0 */ "CNEX",
      /* 0x130 */ "LDI",  /* handled elsewhere */
      /* 0x170 */ "STK=C",
      /* 0x1b0 */ "C=STK",
      /* 0x1f0 */ "WPTOG",
      /* 0x230 */ "GOKEYS",
      /* 0x270 */ "DADD=C",
      /* 0x2b0 */ "clr regs",  // voyager only; no HP-41 vocabulary
      /* 0x2f0 */ "DATA=C",
      /* 0x330 */ "CXISA",
      /* 0x370 */ "C=CORA",
      /* 0x3b0 */ "C=C&A",
      /* 0x3f0 */ "PFAD=C" },
    { /* Jacobs / De Arras */
      /* 0x030 */ "ROMBLK",
      /* 0x070 */ "N=C",
      /* 0x0b0 */ "C=N",
      /* 0x0f0 */ "C<>N",
      /* 0x130 */ "LDIS&X",  /* handled elsewhere */
      /* 0x170 */ "PUSHADR",
      /* 0x1b0 */ "POPADR",
      /* 0x1f0 */ "WPTOG",
      /* 0x230 */ "GTOKEY",
      /* 0x270 */ "RAMSLCT",
      /* 0x2b0 */ "clr regs",  // voyager only; no MCODE vocabulary
      /* 0x2f0 */ "WRITDATA",
      /* 0x330 */ "FETCHS&X",
      /* 0x370 */ "C=CORA",
      /* 0x3b0 */ "C=CANDA",
      /* 0x3f0 */ "PRPHSLCT" },
    { /* Zencode */
      /* 0x030 */ "ROMBLK",
      /* 0x070 */ "N=C",
      /* 0x0b0 */ "C=N",
      /* 0x0f0 */ "C<>N",
      /* 0x130 */ "LDI",  /* handled elsewhere */
      /* 0x170 */ "STK=C",
      /* 0x1b0 */ "C=STK",
      /* 0x1f0 */ "WPTOG",
      /* 0x230 */ "GTOKEY",
      /* 0x270 */ "RAMSLCT",
      /* 0x2b0 */ "clr regs",  // voyager only; no Zencode vocabulary
      /* 0x2f0 */ "WDATA",
      /* 0x330 */ "RDROM",
      /* 0x370 */ "C=CORA",
      /* 0x3b0 */ "C=CANDA",
      /* 0x3f0 */ "PERSLCT" }
  };


// Status bit / pointer operations; the argument is TypeA/tmap
// scrambled exactly as the processor decodes it. HP status forms follow
// the VASM listing (S7=0 / S7=1 / ?S7=1), not V41's ST=0 / ST=1 / ST=1?.
static const char *nut_s0_mnem [DIALECTS] =
  { "s=0 %d",  "S%d=0",  "CLRF %d", "CF %d" };

static const char *nut_s1_mnem [DIALECTS] =
  { "s=1 %d",  "S%d=1",  "SETF %d", "SF %d" };

static const char *nut_s1q_mnem [DIALECTS] =
  { "? s=1 %d", "?S%d=1", "?FSET %d", "?FS %d" };

static const char *nut_lc_mnem [DIALECTS] =
  { "lc %d", "LC %d", "LD@R %X", "LC %X" };

static const char *nut_ptq_mnem [DIALECTS] =
  { "? pt= %d", "?PT= %d", "?R= %d", "?PT= %d" };

static const char *nut_pt_mnem [DIALECTS] =
  { "pt= %d", "PT= %d", "R= %d", "PT= %d" };

static const char *nut_selpf_mnem [DIALECTS] =
  { "selpf %d", "SELPF %d", "SELPF %X", "PERTCT %X" };

static const char *nut_regc_mnem [DIALECTS] =
  { "reg=c %d", "REGN=C %d", "WRIT %d", "REG=C %d" };

static const char *nut_extq_mnem [DIALECTS] =
  { "? ext %d", "?F%d=1", "?FI= %d", NULL };

static const char *nut_extq_zen [16] =
  {
    /* modifier  0 */ "?PF 3",
    /* modifier  1 */ "?PF 4",
    /* modifier  2 */ "?EDAV",
    /* modifier  3 */ "?ORAV",
    /* modifier  4 */ "?FRAV",
    /* modifier  5 */ "?IFCR",
    /* modifier  6 */ "?TFAIL",
    /* modifier  7 */ NULL,     // not used
    /* modifier  8 */ "?WNDB",
    /* modifier  9 */ "?FRNS",
    /* modifier 10 */ "?SRQR",
    /* modifier 11 */ "?SERV",
    /* modifier 12 */ "?CRDR",
    /* modifier 13 */ "?ALM",
    /* modifier 14 */ "?PBSY",
    /* modifier 15 */ NULL      // not used
  };

static const char *nut_cdata_mnem [DIALECTS] =
  { "c=data", "C=DATA", "READDATA", "RDATA" };

static const char *nut_creg_mnem [DIALECTS] =
  { "c=reg %d", "C=REGN %d", "READ %d", "C=REG %d" };

static const char *nut_rcr_mnem [DIALECTS] =
  { "rcr %d", "RCR %d", "RCR %d", "RCR %d" };

static const char *nut_ldi_mnem [DIALECTS] =
  { "ldi %04o", "LDI %03X", "LDIS&X %03X", "LDI %03X" };


// map from high opcode bits to register index
static int tmap [16] =
{ 3, 4, 5, 10, 8, 6, 11, -1, 2, 9, 7, 13, 1, 12, 0, -1 };


static int nut_disassemble_misc (sim_t *sim,
                                 int op1,
				 int op2,
				 inst_state_t *inst_state,
				 bool *new_carry_known_clear,
				 flow_type_t *flow_type,
				 char *buf,
				 int len)
{
  int arg = op1 >> 6;
  np_dialect_t d = nut_dialect ();

  switch (op1 & 0x03c)
    {
    case 0x000:
      if (nut_op00 [d] [op1 >> 6])
	buf_printf (& buf, & len, "%s", nut_op00 [d] [op1 >> 6]);
      else
	buf_printf (& buf, & len, "con $%03x", op1);
      break;
    case 0x004:
      if (op1 == 0x3c4)
	buf_printf (& buf, & len, "%s",
		    (const char *[]) { "clr s", "CLRST", "ST=0", "ST=0" } [d]);
      else
	buf_printf (& buf, & len, nut_s0_mnem [d], tmap [arg]);
      break;
    case 0x008:
      if (op1 == 0x3c8)
	buf_printf (& buf, & len, "%s",
		    (const char *[]) { "clr kb", "RSTKB", "CLRKEY", "CLRKEY" } [d]);
      else
	buf_printf (& buf, & len, nut_s1_mnem [d], tmap [arg]);
      break;
    case 0x00c:
      if (op1 == 0x3cc)
	buf_printf (& buf, & len, "%s",
		    (const char *[]) { "? kb", "CHKKB", "?KEY", "?KEY" } [d]);
      else
	buf_printf (& buf, & len, nut_s1q_mnem [d], tmap [arg]);
      *new_carry_known_clear = false;
      break;
    case 0x010:
      buf_printf (& buf, & len, nut_lc_mnem [d], arg);
      break;
    case 0x014:
      if (op1 == 0x3d4)
	buf_printf (& buf, & len, "%s",
		    (const char *[]) { "dec pt", "DECPT", "R=R-1", "-PT" } [d]);
      else
	{
	  buf_printf (& buf, & len, nut_ptq_mnem [d], tmap [arg]);
	  *new_carry_known_clear = false;
	}
      break;
    case 0x018:
      if (nut_op18 [d] [op1 >> 6])
	buf_printf (& buf, & len, "%s", nut_op18 [d] [op1 >> 6]);
      else
	buf_printf (& buf, & len, "con $%03x", op1);
      break;
    case 0x01c:
      if (op1 == 0x3dc)
	buf_printf (& buf, & len, "%s",
		    (const char *[]) { "inc pt", "INCPT", "R=R+1", "+PT" } [d]);
      else
	{
	  buf_printf (& buf, & len, nut_pt_mnem [d], tmap [arg]);
	  *new_carry_known_clear = true;
	}
      break;
    case 0x020:
      if (d == NP_DIALECT_NONPAREIL)
	buf_printf (& buf, & len, "%s", nut_op20_base [op1 >> 6].mnem);
      else
	buf_printf (& buf, & len, "%s", nut_op20_dialect [d] [op1 >> 6]);
      if (nut_op20_base [op1 >> 6].can_set_carry)
	*new_carry_known_clear = false;
      *flow_type = nut_op20_base [op1 >> 6].flow_type;
      break;
    case 0x024:
      buf_printf (& buf, & len, nut_selpf_mnem [d], arg);
      *inst_state = inst_nut_selpf;
      break;
    case 0x028:
      buf_printf (& buf, & len, nut_regc_mnem [d], arg);
      break;
    case 0x02c:
      if ((d == NP_DIALECT_ZENCODE) && nut_extq_zen [arg])
	buf_printf (& buf, & len, "%s", nut_extq_zen [arg]);
      else if (d == NP_DIALECT_NONPAREIL || d == NP_DIALECT_ZENCODE)
	buf_printf (& buf, & len, "? ext %d", tmap [arg]);
      else
	buf_printf (& buf, & len, nut_extq_mnem [d], tmap [arg]);
      *new_carry_known_clear = false;
      break;
    case 0x030:
      if (op1 == 0x130)
	buf_printf (& buf, & len, nut_ldi_mnem [d], op2);
      else if (op1 == 0x030 &&
               calcdef_get_platform (sim_get_calcdef (sim)) == PLATFORM_VOYAGER)
        buf_printf (& buf, & len, "disp blink");
      else if (op1 == 0x030 && d == NP_DIALECT_NONPAREIL)
        buf_printf (& buf, & len, "romblk");
      else
	buf_printf (& buf, & len, "%s", nut_op30 [d] [op1 >> 6]);
      break;
    case 0x034:
      buf_printf (& buf, & len, "con $%03x", op1);
      break;
    case 0x038:
      if (arg == 0)
        buf_printf (& buf, & len, "%s", nut_cdata_mnem [d]);
      else
        buf_printf (& buf, & len, nut_creg_mnem [d], arg);
      break;
    case 0x03c:
      if (op1 == 0x3fc)
	buf_printf (& buf, & len, "disp compensation");
      else
	buf_printf (& buf, & len, nut_rcr_mnem [d], tmap [arg]);
      break;
    }

  return true;
}


static inst_info_t nut_arith_info_base [32] =
  {
    { "a=0",     false, flow_no_branch },
    { "b=0",     false, flow_no_branch },
    { "c=0",     false, flow_no_branch },
    { "ab ex",   false, flow_no_branch },
    { "b=a",     false, flow_no_branch },
    { "ac ex",   false, flow_no_branch },
    { "c=b",     false, flow_no_branch },
    { "bc ex",   false, flow_no_branch },
    { "a=c",     false, flow_no_branch },
    { "a=a+b",   true,  flow_no_branch },
    { "a=a+c",   true,  flow_no_branch },
    { "a=a+1",   true,  flow_no_branch },
    { "a=a-b",   true,  flow_no_branch },
    { "a=a-1",   true,  flow_no_branch },
    { "a=a-c",   true,  flow_no_branch },
    { "c=c+c",   true,  flow_no_branch },
    { "c=a+c",   true,  flow_no_branch },
    { "c=c+1",   true,  flow_no_branch },
    { "c=a-c",   true,  flow_no_branch },
    { "c=c-1",   true,  flow_no_branch },
    { "c=-c",    true,  flow_no_branch },
    { "c=-c-1",  true,  flow_no_branch },
    { "? b<>0",  true,  flow_no_branch },
    { "? c#0",   true,  flow_no_branch },
    { "? a<c",   true,  flow_no_branch },
    { "? a<b",   true,  flow_no_branch },
    { "? a#0",   true,  flow_no_branch },
    { "? a#c",   true,  flow_no_branch },
    { "a sr",    false, flow_no_branch },
    { "b sr",    false, flow_no_branch },
    { "c sr",    false, flow_no_branch },
    { "a sl",    false, flow_no_branch }
  };

// V41 class-2 spellings, same opcode order as nut_arith_info_base.
static const char *nut_arith_dialect [DIALECTS][32] =
  {
    { /* nonpareil: base strings */ },
    { /* HP */
      "A=0", "B=0", "C=0", "ABEX", "B=A", "ACEX", "C=B", "BCEX",
      "A=C", "A=A+B", "A=A+C", "A=A+1", "A=A-B", "A=A-1", "A=A-C",
      "C=C+C", "C=A+C", "C=C+1", "C=A-C", "C=C-1", "C=-C", "C=-C-1",
      "?B#0", "?C#0", "?A<C", "?A<B", "?A#0", "?A#C",
      "ASR", "BSR", "CSR", "ASL" },
    { /* Jacobs / De Arras */
      "A=0", "B=0", "C=0", "A<>B", "B=A", "A<>C", "C=B", "B<>C",
      "A=C", "A=A+B", "A=A+C", "A=A+1", "A=A-B", "A=A-1", "A=A-C",
      "C=C+C", "C=A+C", "C=C+1", "C=A-C", "C=C-1", "C=0-C", "C=-C-1",
      "?B#0", "?C#0", "?A<C", "?A<B", "?A#0", "?A#C",
      "RSHFA", "RSHFB", "RSHFC", "LSHFA" },
    { /* Zencode */
      "A=0", "B=0", "C=0", "A<>B", "B=A", "A<>C", "C=B", "B<>C",
      "A=C", "A=A+B", "A=A+C", "A=A+1", "A=A-B", "A=A-1", "A=A-C",
      "C=C+C", "C=A+C", "C=C+1", "C=A-C", "C=C-1", "C=-C", "C=-C-1",
      "?B#0", "?C#0", "?A<C", "?A<B", "?A#0", "?A#C",
      "ASR", "BSR", "CSR", "ASL" }
  };


static const char *nut_field_mnem [DIALECTS][8] =
  {
    { "p",  "x",   "wp",  "w",   "pq",  "xs", "m", "s"   },  // nonpareil
    { "PT", "X",   "WPT", "W",   "PQ",  "XS", "M", "S"   },  // HP
    { "@R", "S&X", "R<",  "ALL", "P-Q", "XS", "M", "MS"  },  // Jacobs
    { "PT", "X",   "WPT", "ALL", "PQ",  "XS", "M", "S"   }   // Zencode
  };


static int nut_disassemble_arith (int op1,
				  bool *new_carry_known_clear,
				  char *buf,
				  int len)
{
  int op = op1 >> 5;
  int field = (op1 >> 2) & 7;
  np_dialect_t d = nut_dialect ();
  const char *mnem = (d == NP_DIALECT_NONPAREIL) ?
    nut_arith_info_base [op].mnem : nut_arith_dialect [d] [op];

  buf_printf (& buf, & len, "%-8s%s", mnem, nut_field_mnem [d] [field]);
  if (nut_arith_info_base [op].can_set_carry)
    *new_carry_known_clear = false;
  return true;
}


static bool nut_two_word_instruction (rom_word_t op1)
{
  bool two_word = false;

  switch (op1 & 3)
    {
    case 0:  // misc
      two_word = (op1 == 0x130);       // ldi
      break;
    case 1:  two_word = true; break;   // long branch
    case 2:  two_word = false; break;  // arith
    case 3:  two_word = false; break;  // short branch
    }

  return two_word;
}


static bool nut_three_word_instruction (rom_word_t op1, rom_word_t op2)
{
  addr_t target;

  if ((op1 & 3) != 1)
    return false;
  if ((op2 & 2) != 0)
    return false;
  target = (op1 >> 2) | ((op2 & 0x3fc) << 6);
  switch (target)
    {
    case 0x0fd9:
    case 0x0fda:
    case 0x0fdd:
    case 0x0fde:
    case 0x23d0:
    case 0x23d2:
    case 0x23d9:
    case 0x23db:
    case 0x23e2:
    case 0x23e4:
    case 0x23eb:
    case 0x23ed:
      return true;
    }
  return false;
}


bool nut_disassemble (sim_t        *sim,
		      uint32_t     flags,
		      // input and output:
		      bank_t       *bank,
		      addr_t       *addr,
		      inst_state_t *inst_state,
		      bool         *carry_known_clear,
		      addr_t       *delayed_select_mask UNUSED,
		      addr_t       *delayed_select_addr UNUSED,
		      // output:
		      flow_type_t  *flow_type,
		      bank_t       *target_bank,
		      addr_t       *target_addr,
		      char         *buf,
		      int          len)
{
#ifdef NP_LITE_CORE
  if (!np_lite_nut) return false;
#endif
  bool new_carry_known_clear = true;
  bool status;
  bool two_word = false;
  bool three_word = false;
  rom_word_t op1;
  rom_word_t op2 = 0;
  rom_word_t op3 = 0;
  addr_t base_addr = *addr;

  if (((*inst_state) != inst_normal) &&
      ((*inst_state) != inst_nut_selpf))
    return false;

  *flow_type = flow_no_branch;

  if (! sim_read_rom (sim, *bank, *addr, & op1))
    return false;
  (*addr) = ((*addr) + 1) & 0xffff;

  if (*inst_state == inst_normal)
  {
    two_word = nut_two_word_instruction (op1);
    if (two_word)
    {
      if (! sim_read_rom (sim, *bank, *addr, & op2))
	return false;
      (*addr) = ((*addr) + 1) & 0xffff;
    }

    three_word = (two_word && (flags & DIS_FLAG_NUT_41_JUMPS) && nut_three_word_instruction (op1, op2));
    if (three_word)
    {
      if (! sim_read_rom (sim, *bank, *addr, & op3))
	return false;
      (*addr) = ((*addr) + 1) & 0xffff;
    }
  }

  if (flags & DIS_FLAG_LISTING)
    {
      buf_printf (& buf, & len, "%04x: ", base_addr);
      if (three_word)
	buf_printf (& buf, & len, "%03x %03x %03x  ", op1, op2, op3);
      else if (two_word)
	buf_printf (& buf, & len, "%03x %03x      ", op1, op2);
      else
	buf_printf (& buf, & len, "%03x          ", op1);
    }

  if (flags & DIS_FLAG_LABEL)
    {
      buf_printf (& buf, & len, "<label>  ");
    }

  if (*inst_state == inst_nut_selpf)
  {
    status = nut_disassemble_selpf(op1,
				   inst_state,
				   & new_carry_known_clear,
				   buf,
				   len);
  }
  else
  {
    switch (op1 & 3)
    {
    case 0:
      status = nut_disassemble_misc (sim,
                                     op1,
				     op2,
				     inst_state,
				     & new_carry_known_clear,
				     flow_type,
				     buf,
				     len);
      break;
    case 1:
      status = nut_disassemble_long_branch (flags,
					    op1,
					    op2,
					    op3,
					    addr,
					    bank,
					    carry_known_clear,
					    flow_type,
					    target_bank,
					    target_addr,
					    buf,
					    len);
      break;
    case 2:
      status = nut_disassemble_arith (op1,
				      & new_carry_known_clear,
				      buf,
				      len);
      break;
    case 3:
      status = nut_disassemble_short_branch (op1,
					     bank,
					     addr,
					     carry_known_clear,
					     flow_type,
					     target_bank,
					     target_addr,
					     buf,
					     len);
      break;
    }
  }

  *carry_known_clear = new_carry_known_clear;

  return status;
}
