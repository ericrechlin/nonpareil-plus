/* SPDX-License-Identifier: GPL-2.0-or-later
 *
 * Capricorn (1LF2: HP-75, HP-83/85/86/87) disassembler for Nonpareil+.
 * Copyright (c) 2026 the Nonpareil+ authors.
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
 * The opcode map and the operand syntax are the HP-83/85 Assembler ROM
 * manual's (00085-90444, section 4); they agree with J-F Garnier's Emu75
 * (CAPRIC1.C, DESAS75.C) and with bug400's capasm. NOP3 and NOP1 (D6 and
 * DE, the AN byte forms the CPU lacks) are Everett Kaser's names (Emu85).
 */
#include "dis_capricorn.h"

#include <stdio.h>
#include <string.h>

int cap_dr_length(int drp)
{
  if (drp < 0 || drp == 1 || drp > 63)
    return 0;
  return drp < 32 ? 2 - (drp & 1) : 8 - (drp & 7);
}

void cap_register_name(int r, char out[8])
{
  if (r < 0 || r > 63)
    strcpy(out, "R#");
  else if (r == 1)
    strcpy(out, "R*");
  else
    snprintf(out, 8, "R%o", (unsigned)r);
}

void cap_hex(unsigned value, int digits, char *out, size_t size)
{
  char h[16];
  snprintf(h, sizeof h, "%0*X", digits, value);
  snprintf(out, size, "%s%sH", h[0] > '9' ? "0" : "", h);
}

typedef struct {
  cap_read_fn read;
  cap_symbol_fn symbol;
  void *ref;
} reader;

static uint8_t byte_at(const reader *r, uint16_t addr) { return r->read(r->ref, addr); }

/* an address operand: its name, or hex */
static void address(const reader *r, uint16_t value, char *out, size_t size)
{
  const char *name = r->symbol ? r->symbol(r->ref, value) : NULL;
  if (name && *name)
    snprintf(out, size, "%s", name);
  else
    cap_hex(value, 4, out, size);
}

/* Which pointers an opcode (0x80-0xFF) uses. */
static bool uses_dr(uint8_t op)
{
  if (op < 0x80 || (op >= 0x98 && op <= 0x9f) || op >= 0xf0)
    return false;
  return op != 0xc6 && op != 0xce && op != 0xd6 && op != 0xde;
}

static bool uses_ar(uint8_t op)
{
  if (op < 0x80 || op >= 0xf0)
    return false;
  if (op == 0xc6)
    return true;                      /* JSB X */
  if (op < 0x94)
    return false;                     /* EL ER LL LR IC DC TC NC TS CL */
  if (op <= 0x97)
    return true;                      /* OR XR */
  if (op <= 0x9f)
    return false;                     /* one-byte operations */
  switch (op & 0xf8) {
  case 0xa0:                          /* register immediate and direct */
  case 0xc0:
  case 0xd8:
  case 0xe0:                          /* stacks */
  case 0xe8:
    return op != 0xde;
  case 0xa8:
    return op >= 0xac;                /* register indirect */
  case 0xb0:
    return op >= 0xb4;                /* index direct */
  case 0xb8:
    return op >= 0xbc;                /* index indirect */
  default:
    return false;                     /* literal immediate and direct */
  }
}

static const char *const one_byte[] = {"BIN", "BCD", "SAD", "DCE", "ICE", "CLE", "RTN", "PAD"};
static const char *const jumps[] = {"JMP", "JNO", "JOD", "JEV", "JNG", "JPS", "JNZ", "JZR",
                                    "JEN", "JEZ", "JNC", "JCY", "JLZ", "JLN", "JRZ", "JRN"};
static const char *const single[] = {"EL", "ER", "LL", "LR", "IC", "DC", "TC", "NC", "TS", "CL",
                                     "OR", "XR"};

static void add(cap_dis_row *row, const char *fmt, const char *a, const char *b, const char *c)
{
  size_t n = strlen(row->text);
  snprintf(row->text + n, sizeof row->text - n, fmt, a, b, c);
}

void cap_disassemble(cap_read_fn read, cap_symbol_fn symbol, void *ref, uint16_t addr,
                     cap_dis_state *st, cap_dis_row *row)
{
  reader r = {read, symbol, ref};
  char dr[8], ar[8], operand[64], name[64];
  memset(row, 0, sizeof *row);
  row->addr = addr;
  int len = 0;
#define TAKE(a) (row->bytes[len] = byte_at(&r, (uint16_t)(a)), row->bytes[len++])
#define TAKE2(a) (TAKE(a), TAKE((a) + 1), (uint16_t)(row->bytes[len - 2] | row->bytes[len - 1] << 8))

  if (st->defs > 0) {
    uint16_t v = TAKE2(addr);
    address(&r, v, operand, sizeof operand);
    snprintf(row->text, sizeof row->text, "DEF %s", operand);
    row->flow = CAP_FLOW_DATA;
    st->defs--;
    goto done;
  }

  /* ARP and DRP bytes in front of the instruction that uses them */
  uint16_t p = addr;
  int arp = -1, drp = -1;
  for (int i = 0; i < 2; i++) {
    uint8_t b = byte_at(&r, p);
    if (b < 0x40 && arp < 0)
      arp = b;
    else if (b >= 0x40 && b < 0x80 && drp < 0)
      drp = b - 0x40;
    else
      break;
    p++;
  }
  uint8_t op = byte_at(&r, p);
  if (p != addr && (op < 0x80 || (arp >= 0 && !uses_ar(op)) || (drp >= 0 && !uses_dr(op)))) {
    /* a pointer byte on its own */
    uint8_t b = TAKE(addr);
    if (b < 0x40) {
      st->arp = b;
      cap_register_name(b, dr);
      snprintf(row->text, sizeof row->text, "ARP %s", dr);
    } else {
      st->drp = b - 0x40;
      cap_register_name(b - 0x40, dr);
      snprintf(row->text, sizeof row->text, "DRP %s", dr);
    }
    goto done;
  }
  for (uint16_t a = addr; a != p; a++)
    TAKE(a);
  if (arp >= 0)
    st->arp = arp;
  if (drp >= 0)
    st->drp = drp;
  TAKE(p);
  cap_register_name(st->drp, dr);
  cap_register_name(st->arp, ar);
  bool m = op & 1;
  const char *bm = m ? "M" : "B";

  if (op >= 0xf0) {
    int8_t off = (int8_t)TAKE(p + 1);
    row->target = (uint16_t)(p + 2 + off);
    row->has_target = true;
    row->flow = op == 0xf0 ? CAP_FLOW_JUMP : CAP_FLOW_BRANCH;
    address(&r, row->target, operand, sizeof operand);
    add(row, "%s %s", jumps[op - 0xf0], operand, NULL);
  } else if (op >= 0x98 && op <= 0x9f) {
    add(row, "%s", one_byte[op - 0x98], NULL, NULL);
    if (op == 0x9e)
      row->flow = CAP_FLOW_RETURN;
  } else if (op < 0x98) {
    add(row, "%s%s %s", single[(op - 0x80) / 2], bm, dr);
    if (op >= 0x94)
      add(row, ",%s", ar, NULL, NULL);
  } else if (op == 0xce || op == 0xc6) {
    uint16_t v = TAKE2(p + 1);
    address(&r, v, operand, sizeof operand);
    row->flow = CAP_FLOW_CALL;
    if (op == 0xce) {
      row->target = v;
      row->has_target = true;
      add(row, "JSB =%s", operand, NULL, NULL);
      st->defs = v == CAP_HP75_ROMJSB ? 2 : v == CAP_HP75_MELJSB || v == CAP_HP75_SYSJSB ? 1 : 0;
    } else {
      snprintf(name, sizeof name, "X%s", ar + 1);
      add(row, "JSB %s,%s", name, operand, NULL);
    }
  } else if (op == 0xd6) {
    TAKE(p + 1);
    TAKE(p + 2);
    add(row, "NOP3", NULL, NULL, NULL);
  } else if (op == 0xde) {
    add(row, "NOP1", NULL, NULL, NULL);
  } else if (op == 0xaa || op == 0xab) {
    cap_hex(op, 2, operand, sizeof operand);
    add(row, "BYT %s", operand, NULL, NULL);
    row->flow = CAP_FLOW_DATA;
  } else {
    /* LD ST (A0-BF), CM AD SB AN (C0-DF), PO PU (E0-EF) */
    static const char *const ops[] = {"LD", "ST", "CM", "AD", "SB", "AN", "PO", "PU"};
    const char *base;
    int mode = (op >> 2) & 7;  /* within each group of 32: 8 modes of 4 opcodes */
    char mnem[8];
    if (op < 0xc0)
      base = ops[(op >> 1) & 1];
    else if (op < 0xe0)
      base = ops[2 + ((op >> 1) & 3)];
    else
      base = ops[6 + ((op >> 2) & 1)];
    /* operand kinds: reg, lit (immediate), adr (=address), idx (X,address) */
    enum { REG, LIT, ADR, IDX, STACK } kind;
    const char *suffix = "";
    if (op < 0xc0) {
      static const int k[] = {REG, REG, LIT, REG, ADR, IDX, ADR, IDX};
      static const char *const s[] = {"", "D", "", "I", "D", "D", "I", "I"};
      kind = k[mode];
      suffix = s[mode];
    } else if (op < 0xe0) {
      static const int k[] = {REG, REG, LIT, LIT, ADR, ADR, REG, REG};
      static const char *const s[] = {"", "", "", "", "D", "D", "D", "D"};
      kind = k[mode];
      suffix = s[mode];
    } else {
      kind = STACK;
      suffix = op < 0xe8 ? "D" : "I";
    }
    snprintf(mnem, sizeof mnem, "%s%s%s", base, bm, suffix);
    if (kind == REG) {
      add(row, "%s %s,%s", mnem, dr, ar);
    } else if (kind == STACK) {
      /* PO + and PU - , PO - and PU + by bit 1 */
      add(row, "%s %s,%s", mnem, dr, (op & 2) ? "-" : "+");
      add(row, "%s", ar, NULL, NULL);
    } else if (kind == LIT) {
      int n = m ? cap_dr_length(st->drp) : 1;
      if (!n) {
        add(row, "%s %s,=", mnem, dr, NULL);
        add(row, "%s", "... (its length is set by DRP)", NULL, NULL);
        row->uncertain = true;
      } else if (op == 0xa9 && st->drp == 4) {
        uint16_t v = TAKE2(p + 1);
        row->target = (uint16_t)(v + 1);
        row->has_target = true;
        row->flow = CAP_FLOW_JUMP;
        address(&r, row->target, operand, sizeof operand);
        snprintf(row->text, sizeof row->text, "GTO %s", operand);
      } else {
        for (int i = 0; i < n; i++)
          TAKE(p + 1 + i);
        uint16_t v = (uint16_t)(row->bytes[len - n] | (n > 1 ? row->bytes[len - n + 1] << 8 : 0));
        const char *sym = n == 2 && symbol ? symbol(ref, v) : NULL;
        add(row, "%s %s,=", mnem, dr, NULL);
        if (sym && *sym)
          add(row, "%s", sym, NULL, NULL);
        else
          for (int i = 0; i < n; i++) {
            cap_hex(row->bytes[len - n + i], 2, operand, sizeof operand);
            add(row, i ? ",%s" : "%s", operand, NULL, NULL);
          }
      }
    } else {
      uint16_t v = TAKE2(p + 1);
      address(&r, v, operand, sizeof operand);
      if (kind == ADR)
        add(row, "%s %s,=%s", mnem, dr, operand);
      else {
        snprintf(name, sizeof name, "X%s", ar + 1);
        add(row, "%s %s,", mnem, dr, NULL);
        add(row, "%s,%s", name, operand, NULL);
      }
    }
  }
  /* What follows a jump, a return or a call may be reached with any
     pointers: the listing no longer knows them. */
  if (row->flow == CAP_FLOW_JUMP || row->flow == CAP_FLOW_RETURN || row->flow == CAP_FLOW_CALL)
    st->arp = st->drp = -1;
done:
  row->length = len;
  row->next = (uint16_t)(addr + len + 2 * st->defs);
#undef TAKE
#undef TAKE2
}
