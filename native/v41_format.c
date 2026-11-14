/* SPDX-License-Identifier: GPL-3.0-only */
/* V41 R9O debugger presentation formats; see v41_format.h and
   doc/native/v41-debugger-presentation.md. */
#include "v41_format.h"
#include "breakpoint.h"
#include "arch.h"
#include "proc_int.h"
#include "digit_ops.h"
#include "proc_nut.h"
#include <stdio.h>
#include <string.h>

static nut_reg_t *nut(np_app *a) {
  if (!a || !a->sim || calcdef_get_arch(sim_get_calcdef(a->sim)) != ARCH_NUT)
    return NULL;
  return get_chip_data(sim_get_next_chip(a->sim, NULL));
}

void np_v41_bits(unsigned value, int hi, int lo, char *out) {
  for (int bit = hi; bit >= lo; bit--)
    *out++ = (value >> bit) & 1 ? "0123456789ABCDEF"[bit & 15] : '-';
  *out = 0;
}

bool np_v41_bk(np_app *a, char *out, size_t len) {
  nut_reg_t *n = nut(a);
  if (!n || len < 22) return false;
  char *p = out + sprintf(out, "BK: ");
  for (int page = 0; page < 16; page++) {
    if (page == 8) *p++ = ' ';                  /* separator between pages 7 and 8 */
    *p++ = (char)('1' + n->active_bank[page]);
  }
  *p = 0;
  return true;
}

bool np_v41_fi(np_app *a, char *out, size_t len) {
  nut_reg_t *n = nut(a);
  if (!n || len < 19) return false;
  unsigned fi = 0;
  for (int i = 0; i < 14 && i < EXT_FLAG_SIZE; i++)
    if (n->ext_flag[i]) fi |= 1u << i;
  strcpy(out, "FI: ");
  np_v41_bits(fi, 13, 0, out + 4);
  return true;
}

bool np_v41_st(np_app *a, char *out, size_t len) {
  nut_reg_t *n = nut(a);
  if (!n || len < 20) return false;
  unsigned st = 0;
  for (int i = 0; i < SSIZE; i++)
    if (n->s[i]) st |= 1u << i;
  strcpy(out, "ST: ");
  np_v41_bits(st, 13, 8, out + 4);              /* V41 XST_REG */
  out[10] = ' ';
  np_v41_bits(st, 7, 0, out + 11);              /* V41 ST_REG */
  return true;
}

static rom_word_t word(np_app *a, int bank, addr_t pc) {
  rom_word_t w = 0;
  /* V41 reads following words inside the same 4K page image. */
  if (!sim_read_rom(a->sim, (bank_t)bank, pc, &w)) w = 0;
  return w & 0x3ff;
}

static void address(char *out, size_t len, addr_t value, bool octal) {
  snprintf(out, len, octal ? "%06o" : "%04X", (unsigned)value);
}

/* "[NAME] " when the target has a global label, as V41 trace_class1/3. */
static void target_label(addr_t target, char *out, size_t len) {
  const char *name;
  if (np_breakpoint_label(target, &name)) snprintf(out, len, "[%s] ", name);
  else out[0] = 0;
}

/* Mnemonic part of a "%s" format: everything before " %s". */
static void mnemonic(const char *fmt, char *out, size_t len) {
  const char *end = strstr(fmt, " %s");
  size_t n = end ? (size_t)(end - fmt) : strlen(fmt);
  if (n >= len) n = len - 1;
  memcpy(out, fmt, n);
  out[n] = 0;
}

bool np_v41_instruction(np_app *a, int bank, addr_t pc, bool octal,
                        char *out, size_t len) {
  if (!nut(a) || !out || len < 64 || bank < 0 || bank > 3) return false;
  addr_t page = pc & 0xf000;
  rom_word_t w1 = word(a, bank, pc);
  rom_word_t w2 = word(a, bank, page | ((pc + 1) & 0xfff));
  rom_word_t w3 = word(a, bank, page | ((pc + 2) & 0xfff));
  /* Label column: global names are only valid for bank 1 (V41 trace()). */
  char label[24] = "";
  const char *name;
  if (bank == 0 && np_breakpoint_label(pc, &name)) snprintf(label, sizeof label, "[%s]", name);
  if (strlen(label) < 8) strcat(label, "\t");
  char opcode[16];
  bool two = (w1 & 3) == 1 || w1 == 0x060 || w1 == 0x130;   /* long jump, POWOFF, LDI */
  if (two) snprintf(opcode, sizeof opcode, "%03X%03X", w1, w2);
  else snprintf(opcode, sizeof opcode, "%03X", w1);

  char text[128] = "";
  bank_t b = (bank_t)bank;
  addr_t p = pc, mask = 0, delayed = 0, target = 0;
  inst_state_t state = inst_normal;
  bool carry_known_clear = false;                 /* V41 does no carry analysis */
  flow_type_t flow;
  bank_t target_bank = 0;
  if (!sim_disassemble(a->sim, 0, &b, &p, &state, &carry_known_clear, &mask,
                       &delayed, &flow, &target_bank, &target, text, sizeof text))
    snprintf(text, sizeof text, "???");

  char mn[64], where[16], lbl[24];
  if ((w1 & 3) == 1) {                            /* long jump: V41 trace_class1 */
    addr_t jmp = (addr_t)(((w2 & 0x3fc) << 6) | ((w1 & 0x3fc) >> 2));
    const char *plain = NULL, *rel = NULL;
    nut_long_branch_spelling(w2, &plain, NULL);
    mnemonic(plain ? plain : text, mn, sizeof mn);
    char remark[48] = "";
    static const addr_t quad[] = {0x23d2, 0x23db, 0x23e4, 0x23ed, 0x0fde,   /* NCXQREL */
                                  0x23d0, 0x23d9, 0x23e2, 0x23eb, 0x0fda};  /* NCGOREL */
    if ((w2 & 3) == 0)
      for (unsigned i = 0; i < 10; i++)
        if (jmp == quad[i]) {
          unsigned q = i % 5;
          if (q == 4) q = (pc >> 10) & 3;         /* same quad */
          addr_t rel_target = (addr_t)(page | (q * 0x400) | w3);
          nut_long_branch_spelling(i < 5 ? 0 : 2, NULL, &rel);
          char relname[24];
          mnemonic(rel ? rel : (i < 5 ? "xgosub %s" : "xgolong %s"), relname, sizeof relname);
          address(where, sizeof where, rel_target, octal);
          snprintf(remark, sizeof remark, "\t;%s %s", relname, where);
          break;
        }
    target_label(jmp, lbl, sizeof lbl);
    address(where, sizeof where, jmp, octal);
    snprintf(out, len, "%s\t%s\t%s\t%s%s%s", opcode, label, mn, lbl, where, remark);
    return true;
  }
  if ((w1 & 3) == 3) {                            /* short jump: V41 trace_class3 */
    int disp = (int)((w1 & 0x1f8) >> 3);
    if (w1 & 0x200) disp -= 64;
    addr_t jmp = (addr_t)((pc + disp) & 0xffff);
    mnemonic(text, mn, sizeof mn);
    target_label(jmp, lbl, sizeof lbl);
    address(where, sizeof where, jmp, octal);
    snprintf(out, len, "%s\t%s\t%s\t%+d\t%s%s", opcode, label, mn, disp, lbl, where);
    return true;
  }
  /* Other instructions: the dialect's text, its mnemonic padding as V41's tab. */
  char *pad = strstr(text, "  ");
  if (pad) {
    char *rest = pad;
    while (*rest == ' ') rest++;
    *pad = 0;
    snprintf(out, len, "%s\t%s\t%s\t%s", opcode, label, text, rest);
  } else
    snprintf(out, len, "%s\t%s\t%s", opcode, label, text);
  return true;
}

static void tabs_to_spaces(char *s) { for (; *s; s++) if (*s == '\t') *s = ' '; }

bool np_v41_breakpoint_line(np_app *a, int bank, addr_t pc, bool octal,
                            char *out, size_t len) {
  char inst[160];
  if (!np_v41_instruction(a, bank, pc, octal, inst, sizeof inst)) return false;
  tabs_to_spaces(inst);
  char prefix[4] = "";
  if (bank) snprintf(prefix, sizeof prefix, "%c#", '1' + bank);
  int n = snprintf(out, len, octal ? "%s%07o: %s" : "%s%04X: %s", prefix, (unsigned)pc, inst);
  return n > 0 && (size_t)n < len;
}

void np_v41_trace_compose(const char *trace_out, unsigned address_length,
                          bool octal, bool opcode, char *out, size_t len) {
  char s[256];
  snprintf(s, sizeof s, "%s", trace_out);
  size_t start = 0;
  if (!opcode) {                                  /* V41 TraceOut: remove numeric opcode */
    char *pos = strchr(s, '\t');                  /* end of opcode */
    if (pos) {
      ++pos;
      start = (size_t)(pos - s);
      pos = strchr(pos, '\t');                    /* end of label */
      if (pos) {
        unsigned end = ((unsigned)(pos - s) - (unsigned)start + address_length + 7) & ~7u;
        if (pos[1] == '\t') end += 8;
        if (end > (octal ? 24u : 16u))            /* behind the mnemonic tab position */
          memmove(pos, pos + 1, strlen(pos + 1) + 1);
      }
    }
  }
  snprintf(out, len, "%s", s + start);
}

bool np_v41_trace_line(np_app *a, int bank, addr_t pc, bool octal, bool opcode,
                       char *out, size_t len) {
  char inst[160], addr[16], body[200];
  if (!np_v41_instruction(a, bank, pc, octal, inst, sizeof inst)) return false;
  int alen = snprintf(addr, sizeof addr, octal ? "%06o  " : "%04X  ", (unsigned)pc);
  np_v41_trace_compose(inst, (unsigned)alen, octal, opcode, body, sizeof body);
  int n = snprintf(out, len, "%s%s", addr, body);
  return n > 0 && (size_t)n < len;
}
