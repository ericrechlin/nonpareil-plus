/* SPDX-License-Identifier: GPL-2.0-or-later */
/*
 * Architecture-aware debugger reports for the native frontends.
 *
 * All register access goes through the public simulator APIs and the
 * per-architecture chip metadata. Register semantics cited below come from
 * the CPU models in this tree:
 *   src/proc_classic.c   (CTC/ARC: op_c_to_stack, op_stack_to_a,
 *                         op_down_rotate, op_jsb, op_return)
 *   src/proc_woodstock.c (ACT: op_c_to_stack, op_stack_to_a, op_y_to_a,
 *                         op_down_rotate, op_jsb, op_return,
 *                         get_effective_bank)
 *   src/proc_nut.c       (Nut: push_return, return_pop)
 * plus the RPN register-file mappings those instructions implement, and
 * the HP-25 firmware's LAST X convention (ncd/25-25c/25.asm: LAST X in
 * RAM register 8). Anything that cannot be decoded is shown raw.
 */
#include "v41_format.h"
#include "debug.h"

/* app.h -> core.h provides util.h, display.h, keyboard.h, chip.h,
   calcdef.h and proc.h (proc.h has no include guard); arch.h and
   platform.h are included directly. proc_int.h is needed only to check
   whether the architecture installed a disassembler (the classic family
   still ships the FAKE_CLASSIC_DISASSEMBLER stub, whose dispatch slot is
   NULL); the same pattern is used by the upstream GUI debugger. */
#include "arch.h"
#include "platform.h"
#include "proc_int.h"
#include <inttypes.h>
#include <stdarg.h>
#include <stdbool.h>
#include <stdint.h>
#include <stdio.h>
#include <string.h>

static void put(char *out, size_t size, size_t *pos, const char *fmt, ...) {
  if (*pos >= size)
    return;
  va_list ap;
  va_start(ap, fmt);
  int n = vsnprintf(out + *pos, size - *pos, fmt, ap);
  va_end(ap);
  if (n > 0)
    *pos += (size_t)n;
  if (*pos > size)
    *pos = size;
}

static bool read_reg(sim_t *sim, chip_t *chip, const char *name, int index,
                     uint64_t *val) {
  int r = sim_find_register(sim, chip, (char *)name);
  return r >= 0 && sim_read_register(sim, chip, r, index, val);
}

static bool has_reg(sim_t *sim, chip_t *chip, const char *name) {
  return sim_find_register(sim, chip, (char *)name) >= 0;
}

static chip_t *cpu_chip(np_app *a, arch_t arch) {
  for (chip_t *c = sim_get_next_chip(a->sim, NULL); c;
       c = sim_get_next_chip(a->sim, c)) {
    chip_type_t type = sim_get_chip_info(a->sim, c)->type;
    if ((arch == ARCH_CLASSIC &&
         (type == CHIP_CLASSIC_CTC || type == CHIP_CLASSIC_ARC)) ||
        (arch == ARCH_WOODSTOCK &&
         (type == CHIP_WOODSTOCK_ACT || type == CHIP_SPICE_ACT)) ||
        (arch == ARCH_NUT && type == CHIP_NUT_CPU) ||
        (arch == ARCH_CRICKET && type == CHIP_CRICKET_ACT))
      return c;
  }
  return NULL;
}

void np_debug_value(uint64_t value, bool allow_alpha, char out[64]) {
  unsigned digits[14];
  for (unsigned i = 0; i < 14; i++)
    digits[i] = (value >> (4 * i)) & 15;
  if (allow_alpha && (value >> 48) == 0x10) {
    /* HP-41 alpha data: sign digit pair 0x10, six characters in bytes 5..0
       (same decode the RAM view has always used). */
    unsigned n = 0;
    out[n++] = '"';
    for (int i = 5; i >= 0; i--) {
      unsigned c = (value >> (8 * i)) & 255;
      if (c)
        out[n++] = c >= 32 && c < 127 ? (char)c : '?';
    }
    out[n++] = '"';
    out[n] = 0;
    return;
  }
  for (unsigned i = 0; i < 14; i++)
    if (digits[i] > 9)
      goto raw;
  /* 56-bit BCD: digits 0-1 exponent, digit 2 exponent sign (0/9),
     digits 3-12 mantissa, digit 13 mantissa sign (0/9). */
  if ((digits[13] != 0 && digits[13] != 9) ||
      (digits[2] != 0 && digits[2] != 9))
    goto raw;
  int exponent = (int)(digits[1] * 10 + digits[0]) - (digits[2] ? 100 : 0);
  char mantissa[11];
  for (unsigned i = 0; i < 10; i++)
    mantissa[i] = (char)('0' + digits[12 - i]);
  mantissa[10] = 0;
  snprintf(out, 64, "%s%c.%se%+03d", digits[13] ? "-" : "", mantissa[0],
           mantissa + 1, exponent);
  return;
raw:
  snprintf(out, 64, "raw 0x%014" PRIX64, value);
}

/* One register word line: "name[i] = 0x<hex>  comment". */
static void word_line(char *out, size_t size, size_t *pos, sim_t *sim,
                      chip_t *chip, const char *name, int index,
                      const char *comment) {
  uint64_t v = 0;
  if (!read_reg(sim, chip, name, index, &v))
    return;
  put(out, size, pos, "  %s[%d] = 0x%014" PRIX64 "%s\r\n", name, index, v,
      comment);
}

static void scalar_line(char *out, size_t size, size_t *pos, sim_t *sim,
                        chip_t *chip, const char *name, int index, int radix,
                        const char *comment) {
  uint64_t v = 0;
  if (!read_reg(sim, chip, name, index, &v))
    return;
  char number[24];
  if (radix == 8)
    snprintf(number, sizeof number, "%llo", (unsigned long long)v);
  else if (radix == 2)
    snprintf(number, sizeof number, "%llu", (unsigned long long)v);
  else
    snprintf(number, sizeof number, "%llX", (unsigned long long)v);
  put(out, size, pos, "  %s[%d] = %s%s\r\n", name, index, number, comment);
}

/* Boolean flag register (get_bools packs flag i at bit i of one element;
   src/proc.c get_bools). Printed as one bit string, highest index first. */
static void flag_line(char *out, size_t size, size_t *pos, sim_t *sim,
                      chip_t *chip, const char *name, const char *label) {
  int r = sim_find_register(sim, chip, (char *)name);
  if (r < 0)
    return;
  const reg_info_t *info = sim_get_register_info(sim, chip, r);
  int count = info->element_bits;
  uint64_t v = 0;
  if (count <= 0 || count > 64 || !sim_read_register(sim, chip, r, 0, &v))
    return;
  char bits[65];
  for (int i = 0; i < count; i++)
    bits[i] = (v >> (count - 1 - i)) & 1 ? '1' : '0';
  bits[count] = 0;
  put(out, size, pos, "  %s[0] (%s%d..%s0) = %s\r\n", name, label, count - 1,
      label, bits);
}

/* Decoded RPN stack row from a CPU register word or a RAM register. */
static void stack_row(char *out, size_t size, size_t *pos, const char *name,
                      uint64_t value, bool allow_alpha, const char *note) {
  char decoded[64];
  np_debug_value(value, allow_alpha, decoded);
  put(out, size, pos, "  %-7s %s%s\r\n", name, decoded, note);
}

static const char *const inst_state_name[] = {"normal",
                                              "then-goto pending",
                                              "selftest pending",
                                              "long branch pending",
                                              "CX ISA pending",
                                              "LDI pending",
                                              "SELPF pending"};

static void nut_section(char *out, size_t size, size_t *pos, np_app *a,
                        chip_t *cpu) {
  sim_t *sim = a->sim;
  put(out, size, pos, "[CPU Nut]\r\n");
  word_line(out, size, pos, sim, cpu, "a", 0, "  (display/work)");
  word_line(out, size, pos, sim, cpu, "b", 0, "");
  word_line(out, size, pos, sim, cpu, "c", 0, "");
  word_line(out, size, pos, sim, cpu, "m", 0, "");
  word_line(out, size, pos, sim, cpu, "n", 0, "");
  uint64_t g = 0;
  if (read_reg(sim, cpu, "g", 0, &g))
    put(out, size, pos, "  g[0] = 0x%02" PRIX64 "\r\n", g);
  scalar_line(out, size, pos, sim, cpu, "p", 0, 16, "");
  scalar_line(out, size, pos, sim, cpu, "q", 0, 16, "");
  scalar_line(out, size, pos, sim, cpu, "q_sel", 0, 2, "");
  scalar_line(out, size, pos, sim, cpu, "fo", 0, 16, "");
  flag_line(out, size, pos, sim, cpu, "s", "s");
  scalar_line(out, size, pos, sim, cpu, "pc", 0, 16, "");
  put(out, size, pos,
      "  return stack (hardware, 4 levels, most recent first)\r\n");
  for (int i = 0; i < 4; i++)
      scalar_line(out, size, pos, sim, cpu, "stack", i, 16, "");
  scalar_line(out, size, pos, sim, cpu, "decimal", 0, 2, "");
  scalar_line(out, size, pos, sim, cpu, "carry", 0, 2, "");
  scalar_line(out, size, pos, sim, cpu, "awake", 0, 2, "");
  scalar_line(out, size, pos, sim, cpu, "key_down", 0, 2, "");
  scalar_line(out, size, pos, sim, cpu, "kb_state", 0, 16, "");
  scalar_line(out, size, pos, sim, cpu, "key_buf", 0, 16, "");
  scalar_line(out, size, pos, sim, cpu, "selpf", 0, 16, "");
  scalar_line(out, size, pos, sim, cpu, "pf_addr", 0, 16, "");
  scalar_line(out, size, pos, sim, cpu, "ram_addr", 0, 16, "");
  if (has_reg(sim, cpu, "active_bank")) {
    put(out, size, pos, "  active_bank[page]: ");
    for (int page = 0; page < 16; page++) {
      uint64_t bank = 0;
      read_reg(sim, cpu, "active_bank", page, &bank);
      put(out, size, pos, "%x:%" PRIu64 " ", page, bank);
    }
    put(out, size, pos, "\r\n");
  }
  /* V41 MCode Console presentation (R9M): bank switcher and bitfields. */
  char v41[64];
  if (np_v41_bk(a, v41, sizeof v41)) put(out, size, pos, "  %s\r\n", v41);
  if (np_v41_fi(a, v41, sizeof v41)) put(out, size, pos, "  %s\r\n", v41);
  if (np_v41_st(a, v41, sizeof v41)) put(out, size, pos, "  %s\r\n", v41);
  uint64_t state = 0;
  if (read_reg(sim, cpu, "inst_state", 0, &state)) {
    put(out, size, pos, "  inst_state[0] = %" PRIu64 " (%s)\r\n", state,
        state < sizeof inst_state_name / sizeof inst_state_name[0]
            ? inst_state_name[state]
            : "unknown");
    if (state != 0) {
      scalar_line(out, size, pos, sim, cpu, "first_word", 0, 16, "  (mid-instruction)");
      scalar_line(out, size, pos, sim, cpu, "cxisa_addr", 0, 16, "  (mid-instruction)");
    }
  }
}

static void cricket_section(char *out, size_t size, size_t *pos, np_app *a,
                            chip_t *cpu) {
  put(out,size,pos,"[CPU Cricket] (48-bit ACT; algebraic calculator, no RPN stack)\r\n");
  const char *words[]={"a","b","c","d","m","cl","sw","al","dsp"};
  for(unsigned i=0;i<sizeof words/sizeof words[0];i++)
    word_line(out,size,pos,a->sim,cpu,words[i],0,"");
  scalar_line(out,size,pos,a->sim,cpu,"pc",0,8," (octal)");
  scalar_line(out,size,pos,a->sim,cpu,"p",0,10,"");
  scalar_line(out,size,pos,a->sim,cpu,"sp",0,10,"");
  put(out,size,pos,"  return stack (hardware, 2 levels)\r\n");
  for(int i=0;i<2;i++)scalar_line(out,size,pos,a->sim,cpu,"stack",i,8,"");
}

static void woodstock_section(char *out, size_t size, size_t *pos, np_app *a,
                              chip_t *cpu) {
  sim_t *sim = a->sim;
  put(out, size, pos, "[CPU ACT]\r\n");
  word_line(out, size, pos, sim, cpu, "a", 0, "  (display/work)");
  word_line(out, size, pos, sim, cpu, "b", 0, "");
  word_line(out, size, pos, sim, cpu, "c", 0, "");
  word_line(out, size, pos, sim, cpu, "y", 0, "");
  word_line(out, size, pos, sim, cpu, "z", 0, "");
  word_line(out, size, pos, sim, cpu, "t", 0, "");
  word_line(out, size, pos, sim, cpu, "m1", 0, "");
  word_line(out, size, pos, sim, cpu, "m2", 0, "");
  scalar_line(out, size, pos, sim, cpu, "p", 0, 16, "");
  scalar_line(out, size, pos, sim, cpu, "f", 0, 16, "  (flags)");
  scalar_line(out, size, pos, sim, cpu, "decimal", 0, 2, "");
  scalar_line(out, size, pos, sim, cpu, "carry", 0, 2, "");
  flag_line(out, size, pos, sim, cpu, "s", "s");
  flag_line(out, size, pos, sim, cpu, "ext_flag", "f");
  scalar_line(out, size, pos, sim, cpu, "bank", 0, 2, "");
  if (has_reg(sim, cpu, "bank2"))
    scalar_line(out, size, pos, sim, cpu, "bank2", 0, 2, "  (95C's third bank, D28)");
  if (has_reg(sim, cpu, "bank3"))
    scalar_line(out, size, pos, sim, cpu, "bank3", 0, 2, "  (95C's fourth bank, D36)");
  scalar_line(out, size, pos, sim, cpu, "pc", 0, 8, " (octal)");
  uint64_t sp = 0;
  if (read_reg(sim, cpu, "sp", 0, &sp)) {
    put(out, size, pos,
        "  return stack (hardware, 2 levels, sp = %" PRIu64 ")\r\n", sp);
    for (int i = 0; i < 2; i++)
          scalar_line(out, size, pos, sim, cpu, "stack", i, 8, "");
  }
  scalar_line(out, size, pos, sim, cpu, "del_rom_flag", 0, 2, "");
  scalar_line(out, size, pos, sim, cpu, "del_rom", 0, 8, "");
  scalar_line(out, size, pos, sim, cpu, "display_enable", 0, 2, "");
  scalar_line(out, size, pos, sim, cpu, "display_14_digit", 0, 2, "");
  scalar_line(out, size, pos, sim, cpu, "key_flag", 0, 2, "");
  scalar_line(out, size, pos, sim, cpu, "key_buf", 0, 16, "");
  scalar_line(out, size, pos, sim, cpu, "crc", 0, 16, "");
  scalar_line(out, size, pos, sim, cpu, "ram_addr", 0, 16, "");
  if (calcdef_get_platform(sim_get_calcdef(sim)) == PLATFORM_KISS) {
    put(out,size,pos,"[HP-10 PIK printer] (raw six-bit glyphs)\r\n");
    scalar_line(out,size,pos,sim,cpu,"hp10_position",0,10,"");
    scalar_line(out,size,pos,sim,cpu,"hp10_lines",0,10,"");
    for (int i=0;i<20;i++) scalar_line(out,size,pos,sim,cpu,"hp10_buffer",i,16,"");
  }
  uint64_t state = 0;
  if (read_reg(sim, cpu, "inst_state", 0, &state) && state != 0)
    put(out, size, pos, "  inst_state[0] = %" PRIu64 " (%s)\r\n", state,
        state < sizeof inst_state_name / sizeof inst_state_name[0]
            ? inst_state_name[state]
            : "unknown");
}

static void classic_section(char *out, size_t size, size_t *pos, np_app *a,
                            chip_t *cpu) {
  sim_t *sim = a->sim;
  put(out, size, pos, "[CPU CTC/ARC]\r\n");
  word_line(out, size, pos, sim, cpu, "a", 0, "  (display/work)");
  word_line(out, size, pos, sim, cpu, "b", 0, "");
  word_line(out, size, pos, sim, cpu, "c", 0, "");
  word_line(out, size, pos, sim, cpu, "d", 0, "");
  word_line(out, size, pos, sim, cpu, "e", 0, "");
  word_line(out, size, pos, sim, cpu, "f", 0, "");
  word_line(out, size, pos, sim, cpu, "m", 0, "");
  scalar_line(out, size, pos, sim, cpu, "p", 0, 16, "");
  scalar_line(out, size, pos, sim, cpu, "carry", 0, 2, "");
  flag_line(out, size, pos, sim, cpu, "s", "s");
  flag_line(out, size, pos, sim, cpu, "ext_flag", "f");
  uint64_t group = 0, rom = 0, pc = 0;
  read_reg(sim, cpu, "group", 0, &group);
  read_reg(sim, cpu, "rom", 0, &rom);
  read_reg(sim, cpu, "pc", 0, &pc);
  put(out, size, pos,
      "  pc[0] = %llo (octal; group %llu, rom %llo, pc %03llo)\r\n",
      (unsigned long long)((group << 12) + (rom << 9) + pc),
      (unsigned long long)group, (unsigned long long)rom,
      (unsigned long long)pc);
  scalar_line(out, size, pos, sim, cpu, "ret_pc", 0, 8, " (single-level return address)");
  scalar_line(out, size, pos, sim, cpu, "del_group_flag", 0, 2, "");
  scalar_line(out, size, pos, sim, cpu, "del_group", 0, 2, "");
  scalar_line(out, size, pos, sim, cpu, "del_rom_flag", 0, 2, "");
  scalar_line(out, size, pos, sim, cpu, "del_rom", 0, 8, "");
  scalar_line(out, size, pos, sim, cpu, "display_enable", 0, 2, "");
}

/* Display-format decode: Voyager display registers pad unused mantissa
   digits with 0xF (blank); src/voyager_lcd.c maps 0xF to a blank segment
   pattern. F digits terminate the mantissa instead of failing the decode.
   F in the sign or exponent digits is not a number: keep it raw. */
static void display_value(uint64_t value, char out[64]) {
  unsigned digits[14];
  for (unsigned i = 0; i < 14; i++)
    digits[i] = (value >> (4 * i)) & 15;
  if ((digits[13] != 0 && digits[13] != 9) ||
      (digits[2] != 0 && digits[2] != 9))
    goto raw;
  char mantissa[12];
  unsigned n = 0;
  for (int i = 12; i >= 3; i--) {
    if (digits[i] == 0xf)
      break;
    if (digits[i] > 9)
      goto raw;
    mantissa[n++] = (char)('0' + digits[i]);
  }
  if (n == 0)
    goto raw;
  int exponent = (int)(digits[1] * 10 + digits[0]) - (digits[2] ? 100 : 0);
  mantissa[n] = 0;
  snprintf(out, 64, "%s%c.%se%+03d", digits[13] ? "-" : "", mantissa[0],
           mantissa + 1, exponent);
  return;
raw:
  snprintf(out, 64, "raw 0x%014" PRIX64, value);
}

/* One RAM-register stack row with per-register decode choice. */
static void ram_row(char *out, size_t size, size_t *pos, const char *name,
                    sim_t *sim, addr_t address, bool alpha, bool display,
                    bool raw_hex) {
  uint64_t v = 0;
  if (!sim_read_ram(sim, address, &v))
    return;
  char decoded[64];
  if (raw_hex)
    snprintf(decoded, sizeof decoded, "raw 0x%014" PRIX64, v);
  else if (display)
    display_value(v, decoded);
  else
    np_debug_value(v, alpha, decoded);
  char note[40];
  snprintf(note, sizeof note, "  (register 0x%03X)", address);
  put(out, size, pos, "  %-7s %s%s\r\n", name, decoded, note);
}

/* A is multiplexed display data, not a normalized numeric register. In
   particular the Classic ROM can leave 999 in its masked exponent digits.
   Show the actual rounded display for X instead of inventing an exponent. */
static void display_stack_row(char *out, size_t size, size_t *pos, np_app *a) {
  static const unsigned glyphs[] = {0x3f, 6, 0x5b, 0x4f, 0x66, 0x6d, 0x7d, 7, 0x7f, 0x6f};
  char text[32]; unsigned n = 0;
  for (int i = 0; i < a->kml->display_digits && i < 15; i++) {
    unsigned seg = a->display[i] & 127;
    char ch = seg == 0 ? ' ' : seg == 0x40 ? '-' : '?';
    for (unsigned d = 0; d < 10; d++) if (seg == glyphs[d]) ch = '0' + d;
    bool point = a->display[i] & (128 | SEGMENT_DARK_POINT);
    if (seg || !point) text[n++] = ch;
    if (point) text[n++] = '.';
  }
  while (n && text[n - 1] == ' ') n--;
  text[n] = 0;
  char *start = text; while (*start == ' ') start++;
  put(out,size,pos,"  X       \"%s\"  (display, rounded)\r\n",start);
}

/* Register addresses at a settled key boundary, checked against the running
   ROMs by tests/debugger.c. On the 16C these are the low words of the
   numeric values; extended integer modes carry additional bits elsewhere. */
typedef struct { const char *model; unsigned y, last, display; bool integer; } voyager_map;
static const voyager_map *voyager_layout(sim_t *sim) {
  const char *model = calcdef_get_model_name(sim_get_calcdef(sim));
  static const voyager_map maps[] = {
    {"10C", 0xfc, 0xff, 1}, {"11C", 0, 3, 4},
    {"12C", 0, 0xea, 4}, {"12C-improved", 0, 0xea, 4},
    {"15C", 0, 0x13, 4}, {"15C-CE", 0, 0x13, 4}, {"15C-192", 0, 0x13, 4},
    {"16C", 0, 3, 4, true}, {"16C-extended", 0, 3, 4, true}, {"16C-plus", 0, 3, 4, true}
  };
  for (size_t i = 0; i < sizeof maps / sizeof maps[0]; i++)
    if (!strcmp(maps[i].model, model)) return &maps[i];
  return NULL;
}

static void rpn_section(char *out, size_t size, size_t *pos, np_app *a,
                        arch_t arch, chip_t *cpu) {
  sim_t *sim = a->sim;
  int platform = calcdef_get_platform(sim_get_calcdef(sim));
  const char *model = a->kml->model;
  if (arch == ARCH_NUT) {
    if (platform == PLATFORM_COCONUT) {
      put(out, size, pos,
          "[RPN stack] (RAM registers 0..4 = T, Z, Y, X, Last X)\r\n");
      const char *names[5] = {"T", "Z", "Y", "X", "Last X"};
      for (int i = 0; i < 5; i++)
        ram_row(out, size, pos, names[i], sim, (addr_t)i, i >= 3, false,
                false);
      return;
    }
    const voyager_map *map = voyager_layout(sim);
    if (!map) return;
    put(out, size, pos, "[RPN stack] (settled values; RAM display copy shown separately)\r\n");
    const char *levels[] = {"Y", "Z", "T"};
    for (unsigned i = 0; i < 3; i++)
      ram_row(out, size, pos, levels[i], sim, map->y + i, false, false, map->integer);
    ram_row(out, size, pos, "Last X", sim, map->last, false, false, map->integer);
    uint64_t v;
    if (read_reg(sim, cpu, "n", 0, &v)) {
      if (map->integer)
        put(out, size, pos, "  X       raw 0x%014" PRIX64 "  (n, low word)\r\n", v);
      else
        stack_row(out, size, pos, "X", v, false, "  (n)");
    }
    ram_row(out, size, pos, "X display", sim, map->display, false, true, map->integer);
    return;
  }
  if (arch == ARCH_CLASSIC) {
    put(out, size, pos,
        "[RPN stack] (X=C, Y=D, Z=E, T=F per the CTC stack ops; A is the "
        "display copy of X - the HP-55 keeps a finished entry in A only)\r\n");
    const char *names[4] = {"T", "Z", "Y", "C work"};
    const char *regs[4] = {"f", "e", "d", "c"};
    for (int i = 0; i < 4; i++) {
      uint64_t v = 0;
      if (!read_reg(sim, cpu, regs[i], 0, &v))
        return;
      char note[24];
      snprintf(note, sizeof note, i == 3 ? "  (%s, working)" : "  (%s)", regs[i]);
      stack_row(out, size, pos, names[i], v, false, note);
    }
    display_stack_row(out,size,pos,a);
    if (!strcmp(model,"65"))
      ram_row(out,size,pos,"Last X",sim,0,false,false,false);
    return;
  }
  if (arch == ARCH_WOODSTOCK) {
    if (calcdef_get_platform(sim_get_calcdef(sim)) == PLATFORM_KISS) {
      put(out,size,pos,"[Algebraic working registers]\r\n"
          "  Display: %s\r\n"
          "  HP-10 has no user RPN stack. Raw ACT y/z/t and return stack appear above.\r\n",
          np_display_text(a));
      return;
    }
    const char *model = a->kml->model;
    bool m25 = !strcmp(model, "25") || !strcmp(model, "25c");
    bool m27 = !strcmp(model, "27");
    bool hp6797 = !strcmp(model, "67") || !strcmp(model, "97");
    put(out, size, pos,
        "[RPN stack] (Y=y, Z=z, T=t per the ACT stack ops; a is the display "
        "copy of X, c the working X on most models; the Topcat printers keep "
        "the working X in m1; LAST X varies by firmware)\r\n");
    const char *names[3] = {"T", "Z", "Y"};
    const char *regs[3] = {"t", "z", "y"};
    for (int i = 0; i < 3; i++) {
      uint64_t v = 0;
      if (!read_reg(sim, cpu, regs[i], 0, &v))
        return;
      char note[24];
      snprintf(note, sizeof note, "  (%s)", regs[i]);
      stack_row(out, size, pos, names[i], v, false, note);
    }
    uint64_t v = 0;
    display_stack_row(out,size,pos,a);
    if (read_reg(sim, cpu, "c", 0, &v))
      stack_row(out, size, pos, "C work", v, false, "  (c, working)");
    /* LAST X, at the location each firmware actually uses (verified in
       the ROM sources and live): HP-25 RAM register 8 (25.asm:1148),
       HP-27 RAM register 15 (27.asm:38), HP-67/97 m2 (6797.asm
       save_lastx). Other Woodstock-family models have no verified slot
       and show none. */
    if (m25 && sim_get_max_ram_addr(sim) > 8)
      ram_row(out, size, pos, "Last X", sim, 8, false, false, false);
    else if (m27 && sim_get_max_ram_addr(sim) > 15)
      ram_row(out, size, pos, "Last X", sim, 15, false, false, false);
    else if (hp6797 && read_reg(sim, cpu, "m2", 0, &v))
      stack_row(out, size, pos, "Last X", v, false, "  (m2)");
  }
}

void np_debug(np_app *a, char *out, size_t size) {
  size_t pos = 0;
  if (!a || !a->sim || size == 0) {
    if (out && size)
      snprintf(out, size, "no calculator\r\n");
    return;
  }
  sim_t *sim = a->sim;
  arch_t arch = (arch_t)calcdef_get_arch(sim_get_calcdef(sim));
  put(out, size, &pos, "%s (%s, %s architecture)\r\n",
      calcdef_get_model_name(sim_get_calcdef(sim)),
      platform_name[calcdef_get_platform(sim_get_calcdef(sim))],
      get_arch_info(arch)->name);
  chip_t *cpu = cpu_chip(a, arch);
  if (cpu) {
    if (arch == ARCH_NUT)
      nut_section(out, size, &pos, a, cpu);
    else if (arch == ARCH_WOODSTOCK)
      woodstock_section(out, size, &pos, a, cpu);
    else if (arch == ARCH_CRICKET)
      cricket_section(out, size, &pos, a, cpu);
    else if (arch == ARCH_CLASSIC)
      classic_section(out, size, &pos, a, cpu);
    else
      put(out, size, &pos, "[CPU] (unsupported architecture)\r\n");
    rpn_section(out, size, &pos, a, arch, cpu);
  } else
    put(out, size, &pos, "[CPU] (not recognized)\r\n");
  /* Complete register dump, metadata-driven: every exposed register of
     every chip (including the CPU) in "name[index]" addressing. This
     guarantees coverage of fields the curated sections do not decode,
     and tracks the core as it exposes more registers. */
  put(out, size, &pos,
      "[All registers] (complete metadata-driven dump)\r\n");
  for (chip_t *chip = sim_get_next_chip(sim, NULL); chip;
       chip = sim_get_next_chip(sim, chip)) {
    put(out, size, &pos, "[%s]\r\n", sim_get_chip_info(sim, chip)->name);
    for (int r = 0; r < sim_get_reg_count(sim, chip); r++) {
      const reg_info_t *info = sim_get_register_info(sim, chip, r);
      for (int i = 0; i < info->array_element_count; i++) {
        uint64_t value = 0;
        if (!sim_read_register(sim, chip, r, i, &value))
          continue;
        char number[80];
        if (info->display_radix == 8)
          snprintf(number, sizeof number, "%llo",
                   (unsigned long long)value);
        else if (info->display_radix == 2 && info->element_bits > 1) {
          for (int b = info->element_bits - 1; b >= 0; b--)
            number[info->element_bits - 1 - b] =
                (value >> b) & 1 ? '1' : '0';
          number[info->element_bits] = 0;
        } else
          snprintf(number, sizeof number, "%0*llX",
                   (info->element_bits + 3) / 4, (unsigned long long)value);
        put(out, size, &pos, "  %s[%d] = %s\r\n", info->name, i, number);
      }
    }
  }
}

void np_debug_disassembly(np_app *a, char *out, size_t size) {
  size_t pos = 0;
  if (!a || !a->sim || size == 0) {
    if (out && size)
      snprintf(out, size, "no calculator\r\n");
    return;
  }
  sim_t *sim = a->sim;
  arch_t arch = (arch_t)calcdef_get_arch(sim_get_calcdef(sim));
  chip_t *cpu = cpu_chip(a, arch);
  if (!cpu) {
    snprintf(out, size, "no CPU\r\n");
    return;
  }
  uint64_t pc = 0, group = 0, rom = 0;
  read_reg(sim, cpu, "pc", 0, &pc);
  addr_t addr = (addr_t)pc;
  bank_t bank_id = 0;
  const char *bank_note = "";
  if (arch == ARCH_NUT) {
    uint64_t active = 0;
    read_reg(sim, cpu, "active_bank", (int)((addr >> 12) & 15), &active);
    bank_id = (bank_t)active;
    bank_note = " (bank per active_bank)";
  } else if (arch == ARCH_WOODSTOCK) {
    bank_id = sim_effective_rom_bank(sim, addr);
    bank_note = " (bank selected by ACT)";
  } else if (arch == ARCH_CLASSIC) {
    read_reg(sim, cpu, "group", 0, &group);
    read_reg(sim, cpu, "rom", 0, &rom);
    addr = (addr_t)((group << 11) | (rom << 8) | pc);
    bank_note = " (group/rom/pc composed)";
  }
  put(out, size, &pos, "[Disassembly] from pc[0] = 0x%04X%s\r\n", addr,
      bank_note);
  uint64_t state = 0, carry = 0;
  read_reg(sim, cpu, "inst_state", 0, &state);
  read_reg(sim, cpu, "carry", 0, &carry);
  inst_state_t inst_state =
      state <= (uint64_t)inst_nut_selpf ? (inst_state_t)state : inst_normal;
  bool carry_known_clear = carry == 0;
  bank_t cur_bank = bank_id;
  addr_t cur = addr, mask = 0, delayed = 0, target = 0;
  bank_t target_bank = 0;
  flow_type_t flow;
  bool have_disassembler =
      arch < ARCH_MAX && sim_processor_dispatch(arch) != NULL &&
      sim_processor_dispatch(arch)->disassemble != NULL;
  if (!have_disassembler)
    put(out, size, &pos,
        "(no disassembler for this architecture; raw words)\r\n");
  for (int i = 0; i < NP_DEBUG_DIS_LINES && pos < size; i++) {
    char line[256], done[300];
    addr_t start = cur;
    bank_t start_bank = cur_bank;
    if (!have_disassembler ||
        !sim_disassemble(sim, DIS_FLAG_LISTING, &cur_bank, &cur, &inst_state,
                         &carry_known_clear, &mask, &delayed, &flow,
                         &target_bank, &target, line, sizeof line)) {
      rom_word_t word = 0;
      if (!sim_read_rom(sim, start_bank, start, &word)) {
        put(out, size, &pos, "%s 0x%04X  (unmapped address)\r\n",
            i ? "  " : "=>", start);
        break;
      }
      put(out, size, &pos, "%s 0x%04X  word 0o%06o (not disassembled)\r\n",
          i ? "  " : "=>", start, word);
      cur = start + 1;
      continue;
    }
    /* Branch instructions leave a %s for the target; fill it the same way
       sim_disassemble_runtime does (bank-addr in octal). */
    if (flow_type_info[flow].has_target) {
      char target_str[16];
      snprintf(target_str, sizeof target_str, "%o-%04o", target_bank,
               target);
      snprintf(done, sizeof done, line, target_str);
    } else
      snprintf(done, sizeof done, "%s", line);
    put(out, size, &pos, "%s 0x%04X  %s\r\n", i ? "  " : "=>", start, done);
  }
}

/* Label lookup for the RAM view, using the verified stack layouts:
   returns the label and how to decode the value for this address. */
static const char *ram_label(np_app *a, addr_t address, bool *alpha,
                             bool *display, bool *raw_hex) {
  *alpha = *display = *raw_hex = false;
  sim_t *sim = a->sim;
  arch_t arch = (arch_t)calcdef_get_arch(sim_get_calcdef(sim));
  if (arch != ARCH_NUT && arch != ARCH_WOODSTOCK)
    return NULL;
  const char *model = calcdef_get_model_name(sim_get_calcdef(sim));
  if (arch == ARCH_WOODSTOCK) {
    /* Verified firmware conventions only: HP-25 RAM 8, HP-27 RAM 15. */
    if (!strcmp(model, "25") || !strcmp(model, "25c"))
      return address == 8 ? "Last X" : NULL;
    if (!strcmp(model, "27"))
      return address == 15 ? "Last X" : NULL;
    return NULL;
  }
  if (calcdef_get_platform(sim_get_calcdef(sim)) == PLATFORM_COCONUT) {
    static const char *names[5] = {"T", "Z", "Y", "X", "Last X"};
    if (address >= 5)
      return NULL;
    *alpha = address >= 3;
    return names[address];
  }
  const voyager_map *map = voyager_layout(sim);
  if (!map) return NULL;
  *raw_hex = map->integer;
  if (address == map->display) {
    *display = true;
    return "X display";
  }
  if (address == map->last)
    return map->integer ? "Last X (low)" : "Last X";
  if (address >= map->y && address < map->y + 3) {
    static const char *levels[] = {"Y", "Z", "T"};
    static const char *low[] = {"Y (low)", "Z (low)", "T (low)"};
    return (map->integer ? low : levels)[address - map->y];
  }
  return NULL;
}

const char *np_debug_ram_label(np_app *a, addr_t address) {
  bool alpha, display, raw;
  return ram_label(a,address,&alpha,&display,&raw);
}

void np_memory_debug(np_app *a, char *out, size_t size) {
  size_t pos = 0;
  int n;
  n = snprintf(out, size, "RAM registers (packed hexadecimal digits)\r\n");
  if (n > 0)
    pos = (size_t)n;
  if (!a || !a->sim)
    return;
  sim_t *sim = a->sim;
  for (addr_t address = 0; address < sim_get_max_ram_addr(sim) && pos < size;
       address++) {
    uint64_t value;
    if (!sim_read_ram(sim, address, &value)) {
      if (sim->proc->ram_installed)
        put(out, size, &pos, "%03X  not installed\r\n", address);
      continue;
    }
    bool alpha, display, raw_hex;
    const char *label = ram_label(a, address, &alpha, &display, &raw_hex);
    char decoded[64] = "";
    if (label) {
      if (raw_hex)
        snprintf(decoded, sizeof decoded, "raw 0x%014" PRIX64, value);
      else if (display)
        display_value(value, decoded);
      else
        np_debug_value(value, alpha, decoded);
    }
    n = snprintf(out + pos, size - pos, "%03X  %014llX%s%s  %s\r\n", address,
                 (unsigned long long)value, label ? "  " : "",
                 label ? label : "", decoded);
    if (n > 0)
      pos += n;
  }
  for (plugin_module_t *m = sim_get_next_module(sim, NULL); m && pos < size;
       m = sim_get_next_module(sim, m)) {
    n = snprintf(out + pos, size - pos, "Port %d: %s\r\n",
                 plugin_module_get_port(m), plugin_module_get_name(m));
    if (n > 0)
      pos += n;
  }
}
