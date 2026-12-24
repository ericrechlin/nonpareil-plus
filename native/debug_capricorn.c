/* SPDX-License-Identifier: GPL-2.0-or-later
 *
 * The Internal Debugger's views of the HP-75C's Capricorn CPU: its listing,
 * its real registers, its memory as the CPU addresses it, and its R6 stack.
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
 */
#include "debug_capricorn.h"
#include "arch.h"
#include "proc_capricorn.h"

#include <ctype.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

static hp75_t *machine(np_app *app)
{
  capricorn_reg_t *r = app && app->sim ? capricorn_reg(app->sim) : NULL;
  return r && r->rom_ok ? &r->m : NULL;
}

bool np_capricorn(np_app *app)
{
  return app && app->sim && calcdef_get_arch(sim_get_calcdef(app->sim)) == ARCH_CAPRICORN;
}

/* 0x6000-0x7FFF is a window on a ROM page: the slot selected now */
void np_capricorn_location(np_app *app, unsigned addr, char *out, size_t size)
{
  hp75_t *m = machine(app);
  if (m && addr >= 0x6000 && addr < 0x8000)
    snprintf(out, size, "%02X:%04X", m->regROMslt ? m->regROMslt : 0x46, addr);
  else
    snprintf(out, size, "%04X", addr & 0xffff);
}

const char *np_capricorn_symbol(np_app *app, unsigned addr)
{
  hp75_t *m = machine(app);
  const char *s = m ? hp75_symbol(m, (uint16_t)addr) : NULL;
  return s ? s : "";
}

unsigned np_capricorn_code(np_app *app, unsigned at, np_instruction *rows, unsigned capacity)
{
  hp75_t *m = machine(app);
  if (!m)
    return 0;
  /* from the PC with the live pointers; from elsewhere, not knowing them */
  cap_dis_state st = {-1, -1, 0};
  if (at == m->regCPU.reg.pc)
    capricorn_debug_state(app->sim, &st);
  unsigned count = 0;
  for (; count < capacity; count++) {
    cap_dis_row r;
    capricorn_debug_row(app->sim, (uint16_t)at, &st, &r);
    np_instruction *v = &rows[count];
    *v = (np_instruction){.addr = at, .bank = 0, .boundary = true, .next = r.next};
    v->call = r.flow == CAP_FLOW_CALL;
    v->jump = r.has_target;
    v->target = r.target;
    size_t n = 0;
    for (int i = 0; i < r.length && n + 4 < sizeof v->words; i++)
      n += (size_t)snprintf(v->words + n, sizeof v->words - n, i ? " %02X" : "%02X", r.bytes[i]);
    snprintf(v->mnemonic, sizeof v->mnemonic, "%s", r.text);
    if (r.flow == CAP_FLOW_RETURN && at == m->regCPU.reg.pc) {
      /* where this RTN goes */
      char where[16];
      uint16_t to = capricorn_return_address(app->sim, 0);
      np_capricorn_location(app, to, where, sizeof where);
      size_t used = strlen(v->mnemonic);
      snprintf(v->mnemonic + used, sizeof v->mnemonic - used, "  -> %s", where);
    }
    at = (at + (unsigned)r.length) & 0xffff;
  }
  return count;
}

/* The flags, most significant first (HP-83/85 Assembler ROM manual,
   section 3: the status register). */
static const char *const flag_names[8] = {"LSB", "RDZ", "Z", "CY", "DCM", "OVF", "LDZ", "MSB"};

void np_capricorn_registers(np_app *app, np_debug_register_fn visit, void *context)
{
  hp75_t *m = machine(app);
  if (!m)
    return;
  char label[32], value[160], name[8];
  const uint8_t *r = m->regCPU.byt;
  for (int row = 0; row < 8; row++) {
    /* R00, R10, ... R70: eight bytes, as the CPU numbers them, in octal; two
       digits, so the rows line up */
    size_t n = 0;
    for (int i = 0; i < 8; i++)
      n += (size_t)snprintf(value + n, sizeof value - n, i ? " %02X" : "%02X", r[row * 8 + i]);
    snprintf(label, sizeof label, "R%02o", row * 8);
    visit(-1, label, value, context);
  }
  const char *sym = hp75_symbol(m, m->regCPU.reg.pc);
  np_capricorn_location(app, m->regCPU.reg.pc, name, sizeof name);
  snprintf(value, sizeof value, "%s%s%s", name, sym ? "  " : "", sym ? sym : "");
  visit(-1, "PC (R4)", value, context);
  snprintf(value, sizeof value, "%04X", m->regCPU.reg.sp);
  visit(-1, "SP (R6)", value, context);
  int ptrs[2] = {m->regARP & 63, m->regDRP & 63};
  for (int p = 0; p < 2; p++) {
    int reg = ptrs[p], at = reg == 1 ? r[0] & 63 : reg;
    int len = cap_dr_length(at);
    cap_register_name(reg, name);
    size_t n = (size_t)snprintf(value, sizeof value, "%s", name);
    if (reg == 1)
      n += (size_t)snprintf(value + n, sizeof value - n, " = R%o", at);
    n += (size_t)snprintf(value + n, sizeof value - n, "  (");
    for (int i = 0; i < (len ? len : 1) && at + i < 64; i++)
      n += (size_t)snprintf(value + n, sizeof value - n, i ? " %02X" : "%02X", r[at + i]);
    snprintf(value + n, sizeof value - n, ")");
    visit(-1, p ? "DRP" : "ARP", value, context);
  }
  snprintf(value, sizeof value, "%X", m->regE & 15);
  visit(-1, "E", value, context);
  /* the byte, then the names of the flags that are set (the eight
     NAME=v pairs made the row too long) */
  size_t n = (size_t)snprintf(value, sizeof value, "%02X", m->regFlags);
  for (int bit = 7; bit >= 0; bit--)
    if ((m->regFlags >> bit) & 1)
      n += (size_t)snprintf(value + n, sizeof value - n, "%s%s", n == 2 ? "  " : " ", flag_names[bit]);
  visit(-1, "Flags", value, context);
  int slot = m->regROMslt ? m->regROMslt : 0x46;
  snprintf(value, sizeof value, "%02X%s", slot, slot == 0x46 ? "  (system ROM 3)" : slot == 0x4e ? "  (system ROM 4)" : "");
  visit(-1, "ROM slot", value, context);
  snprintf(value, sizeof value, "%s", m->fintr ? "enabled" : "disabled");
  visit(-1, "Interrupts", value, context);
  snprintf(value, sizeof value, "%s", m->deep_sleep ? "off (deep sleep)" : m->light_sleep ? "light sleep (waits for a key or the timer)" : "awake");
  visit(-1, "CPU", value, context);
}

/* The I/O page's addresses, as the HP-75 Service Manual describes them
   (2-144 to 2-175, table 2-3): reading them has effects, so the debugger
   names them instead. */
static const char *io_name(unsigned a)
{
  if (a <= 0xff01) return "global interrupt enable (FF00) / disable (FF01)";
  if (a == 0xff02) return "keyboard";
  if (a >= 0xff08 && a <= 0xff0f) return "card reader";
  if (a >= 0xff10 && a <= 0xff17) return "HP-IL";
  if (a >= 0xff30 && a <= 0xff5f) return "ROM page select (even: in, odd: out)";
  if (a >= 0xff60 && a <= 0xff6f) return "Expansion Pod";
  if (a >= 0xff80 && a <= 0xff81) return "timer and comparator";
  if (a == 0xff82) return "power supply status";
  return NULL;
}

void np_capricorn_memory_row(np_app *app, unsigned at, char *out, size_t size)
{
  hp75_t *m = machine(app);
  at &= 0xfff0;
  char where[16];
  np_capricorn_location(app, at, where, sizeof where);
  if (!m) {
    snprintf(out, size, "%s  ROMs missing", where);
    return;
  }
  if (at >= 0xff00) {
    const char *first = NULL;
    for (unsigned a = at; a < at + 16 && !first; a++)
      first = io_name(a);
    snprintf(out, size, "%-7s  I/O, not read here%s%s", where, first ? ": " : "", first ? first : "");
    return;
  }
  size_t n = (size_t)snprintf(out, size, "%-7s ", where);
  bool present = m->tab_seg[at >> 13] != NULL;
  char ascii[17];
  for (unsigned i = 0; i < 16; i++) {
    uint8_t b = hp75_peek(m, (uint16_t)(at + i));
    if (present)
      n += (size_t)snprintf(out + n, size > n ? size - n : 0, "%s%02X", i == 8 ? "  " : " ", b);
    else
      n += (size_t)snprintf(out + n, size > n ? size - n : 0, "%s--", i == 8 ? "  " : " ");
    ascii[i] = present && (b & 0x7f) >= 32 && (b & 0x7f) < 127 ? (char)(b & 0x7f) : '.';
  }
  ascii[16] = 0;
  n += (size_t)snprintf(out + n, size > n ? size - n : 0, "  %s", present ? ascii : "(nothing here)");
  /* the names in this row */
  for (unsigned i = 0; i < 16 && present; i++) {
    const char *s = hp75_symbol(m, (uint16_t)(at + i));
    if (s)
      n += (size_t)snprintf(out + n, size > n ? size - n : 0, "  %X:%s", (at + i) & 15, s);
  }
}

bool np_capricorn_writable(np_app *app, unsigned address)
{
  hp75_t *m = machine(app);
  /* installed RAM: 8000-BFFF, and C000-DFFF with the 8K module */
  return m && address >= 0x8000 && address < (m->ram_module ? 0xe000u : 0xc000u);
}

bool np_capricorn_write(np_app *app, unsigned address, const char *text)
{
  hp75_t *m = machine(app);
  if (!m || sim_running(app->sim) || !np_capricorn_writable(app, address))
    return false;
  unsigned top = m->ram_module ? 0xe000 : 0xc000;
  uint8_t bytes[64];
  int n = 0;
  for (const char *p = text; *p;) {
    while (*p == ' ' || *p == ',')
      p++;
    if (!*p)
      break;
    char *end;
    unsigned long v = strtoul(p, &end, 16);
    if (end == p || v > 0xff || n >= (int)sizeof bytes || (*end && *end != ' ' && *end != ','))
      return false;
    bytes[n++] = (uint8_t)v;
    p = end;
  }
  if (!n || address + (unsigned)n > top)
    return false;
  for (int i = 0; i < n; i++)
    hp75_poke(m, (uint16_t)(address + i), bytes[i]);
  return true;
}

void np_capricorn_returns(np_app *app, np_debug_register_fn visit, void *context)
{
  hp75_t *m = machine(app);
  if (!m)
    return;
  /* The R6 stack holds return addresses and whatever was pushed on it:
     its words as they are, the top first. */
  for (int i = 0; i < 8; i++) {
    uint16_t at = (uint16_t)(m->regCPU.reg.sp - 2 - 2 * i);
    if (at < 0x8000)
      break;
    uint16_t w = capricorn_return_address(app->sim, i);
    const char *s = hp75_symbol(m, w);
    char label[24], value[64];
    snprintf(label, sizeof label, "%04X", at);
    snprintf(value, sizeof value, "%04X%s%s", w, s ? "  " : "", s ? s : "");
    visit(i, label, value, context);
  }
}

bool np_capricorn_resolve(np_app *app, const char *text, unsigned *address)
{
  hp75_t *m = machine(app);
  while (*text == ' ')
    text++;
  char *end;
  unsigned long v = strtoul(text, &end, 16);
  if (end != text && v <= 0xffff) {
    while (*end == ' ' || *end == 'H' || *end == 'h')
      end++;
    if (!*end) {
      *address = (unsigned)v;
      return true;
    }
  }
  char name[HP75_SYMBOL_CHARS + 1];
  snprintf(name, sizeof name, "%s", text);
  for (char *e = name + strlen(name); e > name && e[-1] == ' ';)
    *--e = 0;
  uint16_t at;
  int slot;
  if (m && hp75_symbol_find(m, name, &at, &slot)) {
    *address = at;
    return true;
  }
  return false;
}

/* ---- write watches ------------------------------------------------- */

/* R52 (its section, as DRP would take it: R52-R57), or R40-R47 */
static bool register_range(const char *text, int *lo, int *hi)
{
  if (toupper((unsigned char)text[0]) != 'R' || !isdigit((unsigned char)text[1]))
    return false;
  char *end;
  long a = strtol(text + 1, &end, 8);
  if (a < 0 || a > 077)
    return false;
  long b = a + cap_dr_length((int)a) - 1;
  if (*end == '-') {
    const char *p = end + 1;
    if (toupper((unsigned char)*p) == 'R')
      p++;
    b = strtol(p, &end, 8);
  }
  while (*end == ' ')
    end++;
  if (*end || b < a || b > 077)
    return false;
  *lo = (int)a;
  *hi = (int)b;
  return true;
}

bool np_capricorn_watch(np_app *app, const char *text, char *msg, size_t size)
{
  hp75_t *m = machine(app);
  if (!m) {
    snprintf(msg, size, "The HP-75's ROMs are missing");
    return false;
  }
  while (*text == ' ')
    text++;
  int rlo, rhi;
  if (register_range(text, &rlo, &rhi)) {
    for (int i = rlo; i <= rhi; i++)
      m->reg_watch |= 1ull << i;
    snprintf(msg, size, "Watching writes to R%o-R%o", rlo, rhi);
    return true;
  }
  /* an address or a name, then +count (decimal) or -last (hex or a name) */
  char first[HP75_SYMBOL_CHARS + 8], *split = NULL;
  snprintf(first, sizeof first, "%s", text);
  for (char *p = first + 1; *p; p++)
    if (*p == '+' || *p == '-')
      split = p;
  unsigned lo, hi;
  char op = split ? *split : 0;
  if (split)
    *split = 0;
  if (!np_capricorn_resolve(app, first, &lo)) {
    snprintf(msg, size, "Enter a hex address, a name or a register (R52), with +count or -last");
    return false;
  }
  hi = lo;
  if (op == '+') {
    char *end;
    long n = strtol(split + 1, &end, 10);
    if (n < 1 || n > 256 || *end) {
      snprintf(msg, size, "The count after + is decimal, 1 to 256");
      return false;
    }
    hi = lo + (unsigned)n - 1;
  } else if (op == '-' && !np_capricorn_resolve(app, split + 1, &hi)) {
    snprintf(msg, size, "Enter the last address after -");
    return false;
  }
  if (hi < lo || !np_capricorn_writable(app, lo) || !np_capricorn_writable(app, hi)) {
    snprintf(msg, size, "Write watches are on installed RAM (8000 up)");
    return false;
  }
  if (m->watch_count >= HP75_WATCHES) {
    snprintf(msg, size, "%d address ranges are watched already: clear them first", HP75_WATCHES);
    return false;
  }
  m->watch_lo[m->watch_count] = (uint16_t)lo;
  m->watch_hi[m->watch_count] = (uint16_t)hi;
  m->watch_count++;
  const char *name = hp75_symbol(m, (uint16_t)lo);
  if (lo == hi)
    snprintf(msg, size, "Watching writes to %04X%s%s", lo, name ? " " : "", name ? name : "");
  else
    snprintf(msg, size, "Watching writes to %04X-%04X%s%s", lo, hi, name ? " " : "", name ? name : "");
  return true;
}

void np_capricorn_watch_clear(np_app *app)
{
  hp75_t *m = machine(app);
  if (m) {
    m->watch_count = 0;
    m->watch_hit = false;
    m->reg_watch = 0;
  }
}

void np_capricorn_watches(np_app *app, char *out, size_t size)
{
  hp75_t *m = machine(app);
  size_t n = 0;
  out[0] = 0;
  for (int k = 0; m && k < m->watch_count; k++) {
    n += (size_t)snprintf(out + n, size > n ? size - n : 0, k ? ", %04X" : "%04X", m->watch_lo[k]);
    if (m->watch_hi[k] != m->watch_lo[k])
      n += (size_t)snprintf(out + n, size > n ? size - n : 0, "-%04X", m->watch_hi[k]);
  }
  for (int i = 0; m && i < 64; i++) {
    if (!(m->reg_watch >> i & 1) || (i && (m->reg_watch >> (i - 1) & 1)))
      continue;
    int j = i;
    while (j < 63 && (m->reg_watch >> (j + 1) & 1))
      j++;
    n += (size_t)snprintf(out + n, size > n ? size - n : 0, n ? ", R%o" : "R%o", i);
    if (j > i)
      n += (size_t)snprintf(out + n, size > n ? size - n : 0, "-R%o", j);
  }
  if (!out[0])
    snprintf(out, size, "none");
}
