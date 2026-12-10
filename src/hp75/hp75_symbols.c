/* SPDX-License-Identifier: GPL-2.0-or-later
 *
 * HP-75 symbols for the Internal Debugger (src/dis_capricorn.c's names).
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
 * Only names with a documented source, nothing guessed:
 *
 * - every BASIC keyword's runtime routine, read from the ROMs' own tables
 *   ("HP-75 Description and Entry Points", NOMAS volume 2, chapter J: a
 *   ROM or LEX file's header at 6014 holds its runtime, keyword and parse
 *   table addresses; keyword k, its last character's top bit set, runs the
 *   routine in word k+1 of the runtime table; FF ends the keywords). The
 *   system's own header is at E014; its keyword table is system ROM 3's
 *   (6069), and its first keyword is token 25H (NOMAS's token table:
 *   ON ERROR is 41H). A runtime routine is named after its keyword with a
 *   period, as HP names them (DISP.): the attribute byte before each is the
 *   token table's (A1H for a statement, 2DH a numeric function, 2EH a
 *   string function);
 * - the system's MELJSB, SYSJSB and ROMJSB (J-F Garnier's Emu75);
 * - RAM globals with the addresses HP printed: ROMFL, SLOT, ROMNUM and
 *   DIRECT from the object code of HP's RY&JSB listing (NOMAS appendix B),
 *   the others from the decompiler's globals table (NOMAS, "The
 *   Decompiler" 1.2) and the parser's (INPBUF).
 */
#include "hp75.h"

#include <ctype.h>
#include <stdio.h>
#include <string.h>

static const struct {
  uint16_t addr;
  const char *name;
} fixed[] = {
    {0x4661, "MELJSB"}, {0x466D, "SYSJSB"}, {0x4694, "ROMJSB"},
    {0x8180, "INPBUF"}, {0x8243, "PRFILE"}, {0x8245, "EDFILE"}, {0x8253, "NXTMEM"},
    {0x8257, "TOS"},    {0x825B, "LAVAIL"}, {0x829D, "ROMFL"},  {0x82A1, "SLOT"},
    {0x82A3, "ROMPTR"}, {0x82A5, "ROMOFF"}, {0x82C8, "DCOVFL"}, {0x8364, "PRECNT"},
    {0x837F, "DCMLEN"}, {0x83D3, "ONFLG"},  {0x844C, "ROMNUM"}, {0x854A, "DIRECT"},
};

/* the mainframe's first keyword token (NOMAS token table) */
#define MAINFRAME_FIRST_TOKEN 0x25

static const uint8_t *page_of(hp75_t *m, int slot)
{
  for (int i = 0; i < HP75_MAX_BANKS; i++)
    if (m->rombank[i].page && m->rombank[i].sltaddr == slot)
      return m->rombank[i].page;
  return NULL;
}

/* a byte of the system ROM, or of the 6000-7FFF page given */
static int byte_in(hp75_t *m, const uint8_t *page, uint16_t a)
{
  if (a >= 0x6000 && a < 0x8000)
    return page ? page[a - 0x6000] : -1;
  if (a < 0x6000)
    return m->sysrom[a];
  if (a >= 0xe000)
    return m->sysrom[0x6000 + (a - 0xe000)];
  return -1;
}

static int word_in(hp75_t *m, const uint8_t *page, uint16_t a)
{
  int lo = byte_in(m, page, a), hi = byte_in(m, page, (uint16_t)(a + 1));
  return lo < 0 || hi < 0 ? -1 : lo | hi << 8;
}

static void add(hp75_symtab *t, uint16_t addr, const uint8_t *page, const char *name)
{
  if (t->count >= HP75_MAX_SYMBOLS)
    return;
  for (int i = 0; i < t->count; i++)
    if (t->sym[i].addr == addr && t->sym[i].page == page)
      return; /* the first name stays (the system's before a ROM's) */
  hp75_symbol_t *s = &t->sym[t->count++];
  s->addr = addr;
  s->page = page;
  snprintf(s->name, sizeof s->name, "%s", name);
}

/* The keywords of one header: kw_page holds the keyword table when it is in
   6000-7FFF, page the routines there. */
static void keywords(hp75_t *m, hp75_symtab *t, const uint8_t *page, const uint8_t *kw_page,
                     uint16_t header, int first_word)
{
  int run = word_in(m, page, (uint16_t)(header + 2)), kw = word_in(m, page, (uint16_t)(header + 4));
  if (run < 0 || kw < 0)
    return;
  uint16_t a = (uint16_t)kw;
  for (int k = 0; k < 256; k++) {
    char name[HP75_SYMBOL_CHARS], word[HP75_SYMBOL_CHARS];
    int n = 0, c;
    if ((c = byte_in(m, kw_page, a)) < 0 || c == 0xff)
      return;
    do {
      c = byte_in(m, kw_page, a++);
      if (c < 0)
        return;
      if (n < (int)sizeof word - 2)
        word[n++] = (char)(c & 0x7f);
    } while (!(c & 0x80));
    word[n] = 0;
    /* trim the spaces of " AND " and the like */
    char *w = word;
    while (*w == ' ')
      w++;
    for (char *e = w + strlen(w); e > w && e[-1] == ' ';)
      *--e = 0;
    if (!isupper((unsigned char)*w))
      continue; /* operators, and the table's empty entries */
    int target = word_in(m, page, (uint16_t)(run + 2 * (first_word + k)));
    if (target < 0)
      continue;
    snprintf(name, sizeof name, "%s.", w);
    add(t, (uint16_t)target, target >= 0x6000 && target < 0x8000 ? page : NULL, name);
  }
}

static void build(hp75_t *m, hp75_symtab *t)
{
  t->count = 0;
  for (size_t i = 0; i < sizeof fixed / sizeof fixed[0]; i++)
    add(t, fixed[i].addr, NULL, fixed[i].name);
  if (!m->rom_loaded)
    return;
  /* the system: its header in the system ROM, its keywords in ROM 3 */
  const uint8_t *rom3 = page_of(m, 0x46);
  keywords(m, t, rom3, rom3, 0xe016, MAINFRAME_FIRST_TOKEN);
  /* each ROM page with a header: system ROM 3 and MELROM, then the ports */
  for (int i = 0; i < HP75_MAX_BANKS; i++) {
    const uint8_t *page = m->rombank[i].page;
    if (!page)
      continue;
    bool first = true;  /* only a module's first page carries the header */
    for (int j = 0; j < i; j++)
      if (m->rombank[j].page && page == m->rombank[j].page + 0x2000)
        first = false;
    int kw = word_in(m, page, 0x601a);
    if (first && kw >= 0x6000 && kw < 0x8000)
      keywords(m, t, page, page, 0x6016, 1);
  }
}

static hp75_symtab *table(hp75_t *m)
{
  if (m->symtab.epoch != m->modules_epoch + 1) {
    build(m, &m->symtab);
    m->symtab.epoch = m->modules_epoch + 1;
  }
  return &m->symtab;
}

const char *hp75_symbol(hp75_t *m, uint16_t addr)
{
  hp75_symtab *t = table(m);
  const uint8_t *page = addr >= 0x6000 && addr < 0x8000 ? m->tab_seg[3] : NULL;
  for (int i = 0; i < t->count; i++)
    if (t->sym[i].addr == addr && t->sym[i].page == page)
      return t->sym[i].name;
  return NULL;
}

bool hp75_symbol_find(hp75_t *m, const char *name, uint16_t *addr, int *slot)
{
  hp75_symtab *t = table(m);
  char want[HP75_SYMBOL_CHARS + 1];
  size_t n = 0;
  for (; name[n] && n < sizeof want - 2; n++)
    want[n] = (char)toupper((unsigned char)name[n]);
  want[n] = 0;
  for (int pass = 0; pass < 2; pass++) {
    for (int i = 0; i < t->count; i++) {
      /* RUN finds RUN. too */
      const char *s = t->sym[i].name;
      size_t len = strlen(s);
      bool match = pass == 0 ? !strcmp(s, want)
                             : len == n + 1 && s[n] == '.' && !strncmp(s, want, n);
      if (!match)
        continue;
      *addr = t->sym[i].addr;
      *slot = -1;
      for (int b = 0; t->sym[i].page && b < HP75_MAX_BANKS; b++)
        if (m->rombank[b].page == t->sym[i].page)
          *slot = m->rombank[b].sltaddr;
      return true;
    }
  }
  return false;
}

int hp75_symbol_count(hp75_t *m) { return table(m)->count; }

const hp75_symbol_t *hp75_symbol_at(hp75_t *m, int index)
{
  hp75_symtab *t = table(m);
  return index >= 0 && index < t->count ? &t->sym[index] : NULL;
}

bool hp75_keyword(hp75_t *m, int token, char *out, size_t size)
{
  const uint8_t *rom3 = page_of(m, 0x46);
  int kw = word_in(m, rom3, 0xe01a);
  if (!m->rom_loaded || kw < 0 || token < MAINFRAME_FIRST_TOKEN || token > 0xff)
    return false;
  uint16_t a = (uint16_t)kw;
  for (int t = MAINFRAME_FIRST_TOKEN;; t++) {
    int c = byte_in(m, rom3, a);
    if (c < 0 || c == 0xff)
      return false;
    size_t n = 0;
    do {
      c = byte_in(m, rom3, a++);
      if (c < 0)
        return false;
      if (t == token && n + 1 < size)
        out[n++] = (char)(c & 0x7f);
    } while (!(c & 0x80));
    if (t == token) {
      out[n] = 0;
      return true;
    }
  }
}
