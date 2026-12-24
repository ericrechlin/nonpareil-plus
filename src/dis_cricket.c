/*
dis_cricket.c - cricket (HP-01) disassembler, included from proc_cricket.c

Mnemonic tables follow Eric Smith's cricket definition keyed from
US Patent 4,158,285 (ncd/01/patent/01.def).  Decoding mirrors
proc_cricket.c exactly.
Parts from dis_woodstock.c, Copyright 2005-2010 Eric Smith <eric@brouhaha.com>
Copyright 2026 Nonpareil native port contributors
SPDX-License-Identifier: GPL-2.0-only
*/

static const char *cricket_field_mnem [8] =
  { "p", "m", "x", "w", "wp", "ms", "xs", "s" };

static const char *cricket_arith_mnem [32] =
  {
    "if c[%s] = 0",
    "0 -> c[%s]",
    "c + 1 -> c[%s]",
    "c - 1 -> c[%s]",
    "if c[%s] # 0",
    "c + c -> c[%s]",
    "0 - c -> c[%s]",
    "0 - c - 1 -> c[%s]",
    "a exchange c[%s]",
    "c -> a[%s]",
    "a + c -> a[%s]",
    "a - c -> a[%s]",
    "if a >= c[%s]",
    "if a[%s] # 0",
    "a + c -> c[%s]",
    "a - c -> c[%s]",
    "if a >= b[%s]",
    "0 -> a[%s]",
    "a + 1 -> a[%s]",
    "a - 1 -> a[%s]",
    "a -> b[%s]",
    "a exchange b[%s]",
    "a + b -> a[%s]",
    "a - b -> a[%s]",
    "0 -> b[%s]",
    "if b[%s] = 0",
    "b -> c[%s]",
    "b exchange c[%s]",
    "shift right a[%s]",
    "shift left a[%s]",
    "shift right b[%s]",
    "shift right c[%s]"
  };

static const int cricket_p_set_map [16] =
  { -1, 11, 8, 0, 5, -1, 9, 1, 4, 2, -1, 3, 7, 6, 10, -1 };

static const char *cricket_hardware_mnem [16] =
  {
    "cl -> a",      "a -> cl (rs)", "a -> cl",      "cl -> dsp",
    "a -> al",      "sw -> a",      "a -> sw",      "sw -> dsp",
    "sw dec",       "al -> dsp",    "sw inc",       "a -> dsp",
    "al -> a",      "sw start",     "sw stop",      "al toggle"
  };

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
			  int          len)
{
  cricket_cpu_reg_t *cpu_reg = get_chip_data (sim->first_chip);
  rom_word_t opcode;
  addr_t base_addr = *addr;

  if (*inst_state != inst_normal)
    return false;

  if (! cricket_read_rom (sim, *bank, *addr, & opcode))
    return false;

  if (flags & DIS_FLAG_LISTING)
    buf_printf (& buf, & len, "%04o: %04o  ", *addr, opcode);

  if (flags & DIS_FLAG_LABEL)
    buf_printf (& buf, & len, "<label>  ");

  (*addr) = ((*addr) + 1) & (CRICKET_ROM_SIZE - 1);
  *flow_type = flow_no_branch;
  *target_bank = *bank;
  *target_addr = 0;
  (void) delayed_select_mask;
  (void) delayed_select_addr;
  (void) cpu_reg;

  int row = opcode >> 6;
  switch (opcode & 3)
    {
    case 0:  /* special */
      switch ((opcode >> 2) & 15)
	{
	case 0:
	  buf_printf (& buf, & len, "nop");
	  break;
	case 1:
	  buf_printf (& buf, & len, "1 -> s %d", row);
	  break;
	case 3:
	  if (cricket_p_set_map [row] >= 0)
	    buf_printf (& buf, & len, "%d -> p", cricket_p_set_map [row]);
	  else
	    buf_printf (& buf, & len, "op @%04o", opcode);
	  break;
	case 4:
	  switch (row)
	    {
	    case 0: buf_printf (& buf, & len, "clear s 0-7"); break;
	    case 1: buf_printf (& buf, & len, "clear s 8-15"); break;
	    case 2: buf_printf (& buf, & len, "keys -> rom address");
	      *flow_type = flow_uncond_branch_keycode;
	      break;
	    case 3: buf_printf (& buf, & len, "p + 1 -> p"); break;
	    case 4: buf_printf (& buf, & len, "p - 1 -> p"); break;
	    case 5: buf_printf (& buf, & len, "return");
	      *flow_type = flow_subroutine_return;
	      break;
	    case 6: buf_printf (& buf, & len, "sleep"); break;
	    default: buf_printf (& buf, & len, "op @%04o", opcode); break;
	    }
	  break;
	case 5:
	  buf_printf (& buf, & len, "if s %d = 0", row);
	  *flow_type = flow_cond_branch;
	  break;
	case 6:
	  if (row <= 9)
	    buf_printf (& buf, & len, "load constant %d", row);
	  else
	    buf_printf (& buf, & len, "op @%04o", opcode);
	  break;
	case 7:
	  switch (row)
	    {
	    case 0:  buf_printf (& buf, & len, "clear registers"); break;
	    case 1:  buf_printf (& buf, & len, "c exchange d"); break;
	    case 2:  buf_printf (& buf, & len, "m -> c"); break;
	    case 3:  buf_printf (& buf, & len, "d -> c"); break;
	    case 4:  buf_printf (& buf, & len, "c -> m"); break;
	    case 7:  buf_printf (& buf, & len, "display on"); break;
	    case 8:  buf_printf (& buf, & len, "display off"); break;
	    case 9:  buf_printf (& buf, & len, "display blink"); break;
	    case 10: buf_printf (& buf, & len, "f -> a[p]"); break;
	    case 11: buf_printf (& buf, & len, "a[p] -> f"); break;
	    case 12: buf_printf (& buf, & len, "wakeup every second"); break;
	    case 13: buf_printf (& buf, & len, "wakeup off"); break;
	    case 15: buf_printf (& buf, & len, "dsp -> a"); break;
	    default: buf_printf (& buf, & len, "op @%04o", opcode); break;
	    }
	  break;
	case 8:
	  if (row < CRICKET_MAX_PAGE)
	    buf_printf (& buf, & len, "select rom %d", row);
	  else
	    buf_printf (& buf, & len, "op @%04o", opcode);
	  break;
	case 9:
	  buf_printf (& buf, & len, "0 -> s %d", row);
	  break;
	case 11:
	  buf_printf (& buf, & len, "if p # %d", row);
	  *flow_type = flow_cond_branch;
	  break;
	case 13:
	  buf_printf (& buf, & len, "delayed rom %d", row);
	  break;
	case 15:
	  buf_printf (& buf, & len, "%s", cricket_hardware_mnem [row]);
	  break;
	default:
	  buf_printf (& buf, & len, "op @%04o", opcode);
	  break;
	}
      break;

    case 1:  /* jsb */
      buf_printf (& buf, & len, "jsb %%s");
      *target_addr = (addr_t) (((base_addr >> 8) << 8) | (opcode >> 2));
      *flow_type = flow_subroutine_call;
      break;

    case 2:  /* arithmetic */
      buf_printf (& buf, & len, cricket_arith_mnem [opcode >> 5],
		  cricket_field_mnem [(opcode >> 2) & 7]);
      break;

    default: /* if n/c go to */
      if (*carry_known_clear)
	{
	  buf_printf (& buf, & len, "go to %%s");
	  *flow_type = flow_uncond_branch;
	}
      else
	{
	  buf_printf (& buf, & len, "if no carry go to %%s");
	  *flow_type = flow_cond_branch;
	}
      *target_addr = (addr_t) (((base_addr >> 8) << 8) | (opcode >> 2));
      break;
    }

  *carry_known_clear = false;
  return true;
}
