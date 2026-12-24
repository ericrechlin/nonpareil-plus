/* SPDX-License-Identifier: GPL-3.0-only */
/*
 * HP-10 extensions to the Woodstock ACT. Hardware behavior follows the
 * x11-calc (Mike Turner, GPL-3) transcription of Tony Nixon's HP-10 replacement firmware; see ncd/10/README.md. Semantics below
 * were taken instruction-for-instruction from x11-calc-cpu.c's HP10 blocks.
 *
 * The firmware drives the built-in printer through opcode slots that Eric
 * Smith's disassembler already guessed were printer-related
 * ("1120..1720 unknown, probably printer"), reads the print-mode switch
 * through the standard "keys -> a" instruction, and fetches key codes from
 * a virtual PIK chip through data address 0xff. The printer is a 20-column
 * buffer of 6-bit glyph codes in CPU state; the frontend renders flushed
 * lines.
 */
#ifdef NP_NATIVE
#include "printer.h"
#include "helios.h"

#define HP10_COLUMNS 20
#define HP10_BLANK 0x3f
#define HP10_KEY_ADDR 0xff

static void hp10_reset (act_reg_t *act_reg) {
  act_reg->s[5] = true; /* x11-calc HP10 reset default; firmware clears it */
  act_reg->hp10_position = HP10_COLUMNS;
  memset (act_reg->hp10_buffer, HP10_BLANK, HP10_COLUMNS);
  act_reg->hp10_lines = 0;
}

/* x11-calc-cpu.c v_fprint_buffer's ASCII approximation of Nixon's six-bit
 * glyphs. Existing 82143A raster glyphs provide readable paper; these are not
 * a claim to reproduce the physical HP-10 printer font/special symbols. */
static const unsigned char hp10_ascii[64] = {
 ' ','Y','=','0','L','M',' ','1','G',' ','>','2','O','H',' ','3',
 'P',' ','*','4','R','F','Z','5','S','?','x','6','T',' ',' ','7',
 '%',' ',' ','8','J','X','>','9','A','#','K','.','B','b','/','-',
 'C','c','/','+','D','d',' ','#','E','e',' ',' ','I','i','x',' '
};
static void hp10_flush (sim_t *sim) {
  act_reg_t *act_reg = get_chip_data(sim->first_chip);
  if (act_reg->hp10_position == HP10_COLUMNS) return;
  printer_line_data_t *line = calloc(1,sizeof(*line)+HP10_COLUMNS*7);
  if (line) {
    line->col_count = HP10_COLUMNS*7;
    for (int i=0;i<HP10_COLUMNS;i++) {
      unsigned char c=hp10_ascii[act_reg->hp10_buffer[i]&63];
      memcpy(&line->columns[i*7+1],helios_chargen[c],5);
    }
    sim_send_chip_msg_to_gui(sim,sim->first_chip,line);
  }
  act_reg->hp10_lines++;
  act_reg->hp10_position = HP10_COLUMNS;
  memset (act_reg->hp10_buffer, HP10_BLANK, HP10_COLUMNS);
}

/* 01120 home, 01220 carriage return: flush the line and report ready. */
static void op_hp10_print_home (sim_t *sim, int opcode UNUSED) {
  act_reg_t *act_reg = get_chip_data (sim->first_chip);
  hp10_flush (sim);
  act_reg->s [3] = true;   /* printer ready */
}

/* 01320: flush, then report whether a key code is pending. */
static void op_hp10_print_check_key (sim_t *sim, int opcode UNUSED) {
  act_reg_t *act_reg = get_chip_data (sim->first_chip);
  hp10_flush (sim);
  if (act_reg->key_flag && act_reg->key_buf > 0)
    act_reg->s [3] = true;
}

/* 01720 print numeric: append the C register nibbles (until 0xf) as glyph
 * codes (nibble << 2) | 3, filling the line from the right. The reference
 * pre-check reads buffer[position] (one past the last write); keep the
 * position in range when the line is empty. */
static void op_hp10_print_numeric (sim_t *sim, int opcode UNUSED) {
  act_reg_t *act_reg = get_chip_data (sim->first_chip);
  if (act_reg->hp10_position < HP10_COLUMNS &&
      act_reg->hp10_buffer [act_reg->hp10_position] == HP10_BLANK)
    act_reg->hp10_position++;
  for (int i = 0; i < WSIZE; i++) {
    if (act_reg->c [i] == 0xf)
      break;
    if (act_reg->hp10_position == 0)
      break;
    act_reg->hp10_buffer [--act_reg->hp10_position] =
      (act_reg->c [i] << 2) | 0x3;
  }
}

/* 01660 print alpha: append the C register as packed 6-bit glyph codes.
 * The reference consumes even/odd nibble pairs and splits the second pair
 * across two glyphs; it stops when a blank column is produced. */
static void op_hp10_print_alpha (sim_t *sim, int opcode UNUSED) {
  act_reg_t *act_reg = get_chip_data (sim->first_chip);
  int counter = 0;
  for (int i = 0; i < WSIZE - 1; i++) {
    if (act_reg->hp10_position == 0)
      break;
    uint8_t glyph;
    if ((counter & 1) == 0) {
      glyph = act_reg->c [i] |
              ((act_reg->c [i + 1] & 0x3) << 4);
    } else {
      glyph = (act_reg->c [i] >> 2) | (act_reg->c [i + 1] << 2);
      i++;
    }
    counter++;
    act_reg->hp10_buffer [--act_reg->hp10_position] = glyph;
    /* A blank result ends the field (reference sets i = REG_SIZE). */
    if (glyph == HP10_BLANK)
      break;
  }
}

/* 00120 keys -> a, HP-10 variant: A[1] carries the print-mode switch
 * (1 = ALL, 2 = PRINT, 4 = DISPLAY) wired through the KA/KC conditioned
 * external flags, the same mechanism the HP-19C/91/92 definitions use. */
static void op_hp10_keys_to_a (sim_t *sim, int opcode UNUSED) {
  act_reg_t *act_reg = get_chip_data (sim->first_chip);
  act_reg->a [2] = 0;
  act_reg->a [1] = (act_reg->key_scanner_cond_s0_inputs & 1) ? 1 :
                   (act_reg->key_scanner_cond_s0_inputs & 4) ? 2 : 4;
}

/* HP-10 display scan: unlike Woodstock there is no B-register sign or
 * decimal-point overlay; the A nibbles index a display code table
 * (0-9 digits, A=r, B=point cell, C=o, D=minus, E=E, F=blank) directly
 * across twelve digit positions covering A[11:0]. In PRINT mode the
 * reference blanks the display entirely. */
static void hp10_display_scan (sim_t *sim) {
  act_reg_t *act_reg = get_chip_data (sim->first_chip);
  segment_bitmap_t segs = 0;

  if (act_reg->display_enable &&
      ! (act_reg->key_scanner_cond_s0_inputs & 4))  /* not PRT mode */
    segs = sim->display_char_gen [act_reg->a [act_reg->display_scan_position]];

  sim->display_segments [act_reg->display_digit_position] = segs;
  act_reg->display_digit_position++;
  display_scan_advance (sim);
}

/* "register 15 -> c", HP-10 variant of the 0oXX70 series: with the data
 * address held at 0xff by a preceding c -> data address, the virtual PIK
 * chip delivers the pending key code into C[2:1] and consumes it (the
 * reference matches (opcode >> 6) == 0xf with addr == 0xff). Otherwise the
 * stock register-to-c behavior applies. */
static void op_hp10_register_to_c (sim_t *sim, int opcode) {
  act_reg_t *act_reg = get_chip_data (sim->first_chip);
  if (act_reg->ram_addr == HP10_KEY_ADDR) {
    if (act_reg->key_buf >= 0) {
      act_reg->c [2] = act_reg->key_buf >> 4;
      act_reg->c [1] = act_reg->key_buf & 0x0f;
    } else {
      act_reg->c [2] = 0;
      act_reg->c [1] = 0;
    }
    act_reg->c [0] = 0;
    act_reg->key_buf = -1;  /* consumed: not read twice while held */
    return;
  }
  op_register_to_c (sim, opcode);
}

/* 01460 ROM checksum, HP-10 variant: the reference clears the self-test
 * status unconditionally and returns, because the firmware image is a
 * reimplementation whose CRC need not match any original HP value. The
 * stock op fails the test (s5 = 1) and the firmware then refuses to
 * accumulate. */
static void op_hp10_rom_selftest (sim_t *sim, int opcode UNUSED) {
  act_reg_t *act_reg = get_chip_data (sim->first_chip);
  act_reg->s [5] = false;
  op_return (sim, 0);
}

static void hp10_install_ops (act_reg_t *act_reg, unsigned arch_variant) {
  if (! (arch_variant & AV_HP10))
    return;
  act_reg->op_fcn [00120] = op_hp10_keys_to_a;
  act_reg->op_fcn [01120] = op_hp10_print_home;
  act_reg->op_fcn [01220] = op_hp10_print_home;       /* carriage return */
  act_reg->op_fcn [01320] = op_hp10_print_check_key;
  act_reg->op_fcn [01460] = op_hp10_rom_selftest;
  act_reg->op_fcn [01660] = op_hp10_print_alpha;
  act_reg->op_fcn [01720] = op_hp10_print_numeric;
  act_reg->op_fcn [01770] = op_hp10_register_to_c;  /* register 15 -> c */
  act_reg->display_scan_fn = hp10_display_scan;
  act_reg->display_scan_position = 11;
  act_reg->left_scan = 11;
  act_reg->right_scan = 0;
  hp10_reset (act_reg);
}

/* Bounds are checked before writes through debugger or XML restore. */
static bool hp10_set_bounded(sim_t *sim, chip_t *chip, void *data,
                              size_t size, uint64_t *value, int maximum) {
  return *value <= (unsigned)maximum && set_reg(sim,chip,data,size,value,0);
}

/* Register metadata additions for debugger and frontend access. */
static const reg_detail_t hp10_reg_detail[] = {
  {{"hp10_buffer", 6, HP10_COLUMNS, 16},
   offsetof (act_reg_t, hp10_buffer[0]), 1, NULL, hp10_set_bounded, 63},
  {{"hp10_position", 5, 1, 10}, offsetof (act_reg_t, hp10_position),
   sizeof (((act_reg_t *)0)->hp10_position), NULL, hp10_set_bounded, HP10_COLUMNS},
  {{"hp10_lines", 32, 1, 10}, offsetof (act_reg_t, hp10_lines),
   sizeof (((act_reg_t *)0)->hp10_lines), NULL, NULL, 0},
};

/* Chip detail with the printer registers appended (HP-65 pattern from
 * proc_classic_hp65.inc: static merged table, built once). */
static const chip_detail_t *hp10_chip_detail (void) {
  /* The base registers only: the last two woodstock_cpu_reg_detail entries
   * (bank2, bank3) belong to the AV_BANK2 chip alone. */
  enum { base = sizeof (woodstock_cpu_reg_detail) / sizeof (reg_detail_t) - 2 };
  static reg_detail_t regs[base +
                           sizeof (hp10_reg_detail) / sizeof (reg_detail_t)];
  static chip_detail_t detail;
  if (!detail.reg_count) {
    memcpy (regs, woodstock_cpu_reg_detail, base * sizeof (reg_detail_t));
    memcpy (regs + base, hp10_reg_detail, sizeof (hp10_reg_detail));
    detail = woodstock_cpu_chip_detail;
    detail.reg_detail = regs;
    detail.reg_count = sizeof (regs) / sizeof (regs[0]);
  }
  return &detail;
}

#endif /* NP_NATIVE */
