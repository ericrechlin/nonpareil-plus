/* SPDX-License-Identifier: GPL-2.0-or-later
 * HP-65 extensions to the Classic core. Hardware behavior investigated using
 * Jacques Laporte's archived 2007-2010 Java simulator and HP-65 ROM listing.
 * See doc/native/hp65.md. Included here to share the Classic register helpers.
 */

static unsigned hp65_pointer(classic_cpu_reg_t *c) {
  unsigned marker = c->hp65_length == 103 ? 57 : 61;
  for (unsigned i = 1; i < c->hp65_length && i < 103; i++)
    if (c->hp65_program[i] == marker) return i;
  return 0;
}

static void hp65_finish(classic_cpu_reg_t *c, unsigned cycles) {
  unsigned p = hp65_pointer(c);
  if (!p) { c->hp65_busy = 0; return; }
  c->hp65_buffer = c->hp65_program[p - 1];
  c->hp65_end = (c->hp65_program[c->hp65_length - 1] != 0) |
                ((p == c->hp65_length - 1) << 1);
  c->hp65_busy = cycles;
}

static void hp65_program_reset(classic_cpu_reg_t *c) {
  memset(c->hp65_program, 0, sizeof(c->hp65_program));
  c->hp65_length = 102;
  c->hp65_program[0] = 63; // end marker
  c->hp65_program[1] = 61; // main program pointer
  hp65_finish(c, 7);
}

static void hp65_insert(classic_cpu_reg_t *c, unsigned p, uint8_t value) {
  if (p >= c->hp65_length || c->hp65_length > 103) return;
  memmove(c->hp65_program + p + 1, c->hp65_program + p,
          c->hp65_length - p - 1);
  c->hp65_program[p] = value;
}

static void hp65_delete(classic_cpu_reg_t *c, unsigned p) {
  if (p >= c->hp65_length || c->hp65_length > 103) return;
  memmove(c->hp65_program + p, c->hp65_program + p + 1,
          c->hp65_length - p - 1);
  c->hp65_program[c->hp65_length - 1] = 0;
}

static unsigned hp65_label(classic_cpu_reg_t *c, unsigned start) {
  for (unsigned pass = 0; pass < 2; pass++) {
    for (unsigned p = pass ? 1 : start; p < c->hp65_length && p < 103; p++)
      if (p && c->hp65_program[p - 1] == 43 &&
          c->hp65_program[p] == c->hp65_buffer) return p;
  }
  return 0;
}

// Inserting a step into full memory pushes the last step out. In a subroutine
// the last word can be the main program pointer: push the step before it out
// instead, since a program without its pointer can no longer run or be saved.
static bool hp65_room(classic_cpu_reg_t *c, unsigned p) {
  unsigned last = c->hp65_length - 1;
  if (c->hp65_length != 103 || c->hp65_program[last] != 61) return true;
  if (p + 1 == last) return false; // both pointers are at the end
  c->hp65_program[last - 1] = 61;
  c->hp65_program[last] = 0;
  return true;
}

static void hp65_storage(sim_t *sim, int op) {
  classic_cpu_reg_t *c = get_chip_data(sim->first_chip);
  unsigned p = hp65_pointer(c);
  switch (op) {
  case 0x040: c->hp65_offset = c->hp65_buffer; break;
  case 0x078:
    c->a[0] = c->hp65_end & 1;
    if (c->hp65_end & 2) c->hp65_flags[2] = true;
    break;
  case 0x080:
    if (p && p + 1 < c->hp65_length && hp65_room(c, p)) {
      hp65_insert(c, p, c->hp65_buffer);
      hp65_finish(c, 10);
    } else c->hp65_busy = 5;
    break;
  case 0x100:
    // "mark and search": a label key executed inside a program (subroutine
    // call). The secondary pointer searches from the top of memory (HP-65
    // Owner's Handbook rev. 7/74, p. 76), unlike 0x280 "search for label"
    // (keyboard A-E, GTO), which searches forward from the current pointer.
    // The firmware issues the two commands from distinct paths (ROM 04102-
    // 04104, 04371-04374). See doc/native/hp65.md.
    if (!p) break;
    if (c->hp65_length == 103) hp65_delete(c, p);
    c->hp65_length = 103;
    p = hp65_label(c, 1);
    if (p) hp65_insert(c, p + 1, 57);
    else c->hp65_length = 102;
    hp65_finish(c, 12);
    break;
  case 0x180:
    // In a subroutine the main pointer can be the word before: keep it and
    // delete the step in front of it.
    if (p > 1 && c->hp65_program[p - 1] == 61) p--;
    if (p > 1) hp65_delete(c, p - 1);
    hp65_finish(c, 10);
    break;
  case 0x280: {
    if (!p) break;
    uint8_t marker = c->hp65_program[p];
    hp65_delete(c, p);
    p = hp65_label(c, p);
    if (!p && c->hp65_length == 103) c->hp65_length = 102;
    else hp65_insert(c, p + 1, marker);
    hp65_finish(c, 12);
    break;
  }
  case 0x300:
    if (!p) break;
    if (p + 1 < c->hp65_length) {
      uint8_t marker = c->hp65_program[p];
      c->hp65_program[p] = c->hp65_program[p + 1];
      c->hp65_program[p + 1] = marker;
    } else hp65_insert(c, 1, c->hp65_program[p]);
    hp65_finish(c, 7);
    break;
  case 0x380: hp65_program_reset(c); break;
  }
}

static void hp65_flag(sim_t *sim, int op) {
  classic_cpu_reg_t *c = get_chip_data(sim->first_chip);
  unsigned flag = op >> 7;
  if ((op & 0x7f) == 0x60) {
    if (c->hp65_flags[flag]) c->s[11] = true;
    c->hp65_flags[flag] = false;
  } else c->hp65_flags[flag] = true;
}

static void hp65_capture(classic_cpu_reg_t *c) {
  if (c->hp65_flags[7]) {
    c->hp65_buffer = c->pc & 63;
    c->hp65_flags[7] = false;
  }
}

static void hp65_control(sim_t *sim, int op) {
  classic_cpu_reg_t *c = get_chip_data(sim->first_chip);
  if ((op & 3) == 1) {
    op_jsb(sim, op);
    hp65_capture(c);
    c->rom = c->del_rom;
  } else if ((op & 3) == 3) {
    if (!c->prev_carry) {
      c->pc = (op >> 2) + c->hp65_offset;
      c->hp65_offset = 0;
      c->rom = c->del_rom;
      c->group = c->del_group;
    }
  } else if ((op & 0x7f) == 0x74) c->del_rom = op >> 7;
  else if ((op & 0x7f) == 0x10) {
    c->rom = c->del_rom = op >> 7;
    c->group = c->del_group;
  } else switch (op) {
    case 0x234: case 0x2b4: c->del_group = (op >> 7) & 1; break;
    case 0x004: op_set_s(sim, op); c->group = c->del_group; break;
    case 0x0a8: op_c_exch_m(sim, op); c->group = c->del_group; break;
    case 0x0d0: op_keys_to_rom_addr(sim, op); hp65_capture(c); break;
    case 0x270: c->ram_addr = c->c[12] * 10 + c->c[11]; break;
  }
}

static void hp65_install_ops(classic_cpu_reg_t *c) {
  for (unsigned i = 0; i < 1024; i += 4) {
    c->op_fcn[i + 1] = hp65_control;
    c->op_fcn[i + 3] = hp65_control;
  }
  for (unsigned i = 0; i < 8; i++) {
    c->op_fcn[(i << 7) | 0x74] = hp65_control;
    c->op_fcn[(i << 7) | 0x10] = hp65_control;
    // The listing names 01740 "0 -> f7" (L00172 and L04313). Laporte's
    // generic op_0f supports flag7 but its dispatch omitted this final slot.
    c->op_fcn[(i << 7) | 0x60] = hp65_flag;
    if (i > 0) c->op_fcn[(i << 7) | 0x20] = hp65_flag;
  }
  const unsigned control[] = {0x234, 0x2b4, 0x004, 0x0a8, 0x0d0, 0x270};
  const unsigned storage[] = {0x040, 0x078, 0x080, 0x100, 0x180, 0x280, 0x300, 0x380};
  for (unsigned i = 0; i < sizeof(control)/sizeof(control[0]); i++)
    c->op_fcn[control[i]] = hp65_control;
  for (unsigned i = 0; i < sizeof(storage)/sizeof(storage[0]); i++)
    c->op_fcn[storage[i]] = hp65_storage;
}

static const chip_detail_t *hp65_chip_detail(void) {
  static const reg_detail_t extra[] = {
    CR("hp65_flags", hp65_flags, 8, 2, get_bools, set_bools, 8),
    CR("hp65_length", hp65_length, 7, 10, NULL, NULL, 0),
    CR("hp65_buffer", hp65_buffer, 6, 8, NULL, NULL, 0),
    CR("hp65_offset", hp65_offset, 6, 8, NULL, NULL, 0),
    CR("hp65_busy", hp65_busy, 4, 10, NULL, NULL, 0),
    CR("hp65_end", hp65_end, 2, 2, NULL, NULL, 0),
    {{"hp65_program", 6, 103, 8}, offsetof(classic_cpu_reg_t, hp65_program),
      1, NULL, NULL, 0}
  };
  static reg_detail_t regs[sizeof(classic_cpu_reg_detail)/sizeof(reg_detail_t)
                           + sizeof(extra)/sizeof(reg_detail_t)];
  static chip_detail_t detail;
  if (!detail.reg_count) {
    memcpy(regs, classic_cpu_reg_detail, sizeof(classic_cpu_reg_detail));
    memcpy((char *)regs + sizeof(classic_cpu_reg_detail), extra, sizeof(extra));
    detail = classic_cpu_chip_detail;
    detail.reg_detail = regs;
    detail.reg_count = sizeof(regs)/sizeof(regs[0]);
  }
  return &detail;
}
