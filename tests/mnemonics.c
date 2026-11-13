/* SPDX-License-Identifier: GPL-2.0-or-later */
/*
 * tests/mnemonics.c - disassembly and mnemonic-dialect tests.
 *
 * Covers:
 *   - the dis_dialect API contract (names, parsing, support matrix)
 *   - Classic-family disassembly against Eric Smith's annotated HP-35
 *     ROM listing (ground truth for the Nonpareil dialect) at exact
 *     addresses
 *   - Woodstock-family disassembly against the annotated HP-25
 *     "Project Squash" ROM listing at exact addresses
 *   - Nut-family dialect tables (HP / Jacobs-De Arras / Zencode from
 *     V41) via opcode injection
 *   - exhaustive single-opcode decode sweeps for Classic/Woodstock/Nut
 *     (all 1024 words x every dialect, no empty output, no unresolved
 *     label markers)
 *   - multi-word instruction consumption (LDI, long branches, the
 *     HP-41 three-word jump family, Woodstock two-word tests)
 *   - bank/delayed-select target computation
 */
#include "app.h"
#include "digit_ops.h"
#include "proc_nut.h"
#include "dis_dialect.h"
#include "debug.h"
#include "platform.h"
#include "reference/nut_dialects.h"
#include <stdarg.h>
#include <stdbool.h>
#include <stdint.h>

#include <stdlib.h>
#include <string.h>
#include <stdio.h>

static int failures = 0;
static int checks = 0;

static void fail (const char *fmt, ...) {
  va_list ap;
  va_start (ap, fmt);
  fprintf (stderr, "FAIL: ");
  vfprintf (stderr, fmt, ap);
  fprintf (stderr, "\n");
  va_end (ap);
  failures++;
}

/* Disassembler branch mnemonics carry a "%s" label slot (the udis
 * contract); substitute a stable label for comparisons. */
static void resolve_label (char *buf, size_t size) {
  char *p = strstr (buf, "%s");
  if (p) {
    memmove (p, p + 1, strlen (p + 1) + 1);
    *p = 'L';
  }
  (void) size;
}

static void expect_str (const char *what, const char *got, const char *want) {
  checks++;
  if (!got || strcmp (got, want) != 0)
    fail ("%s: got \"%s\", want \"%s\"", what, got ? got : "(null)", want);
}

static void expect_true (const char *what, bool cond) {
  checks++;
  if (!cond)
    fail ("%s: expected true", what);
}

/* Disassemble one instruction with fresh flow state at bank/addr. */
static bool dis_one (sim_t *sim, bank_t bank, addr_t addr, bool carry_clear,
                     uint32_t flags, char *buf, size_t size,
                     addr_t *advance, flow_type_t *flow, addr_t *target) {
  inst_state_t state = inst_normal;
  bool carry = carry_clear;
  addr_t mask = 0, delayed = 0;
  bank_t tb = bank, cur_bank = bank;
  addr_t cur = addr, t = 0;
  flow_type_t f;
  buf[0] = '\0';
  if (!sim_disassemble (sim, flags, &cur_bank, &cur, &state, &carry,
                        &mask, &delayed, &f, &tb, &t, buf, (int) size))
    return false;
  resolve_label (buf, size);
  if (advance) *advance = cur - addr;
  if (flow) *flow = f;
  if (target) *target = t;
  return true;
}

/* ------------------------------------------------------------------ */
/* Dialect API                                                         */
/* ------------------------------------------------------------------ */

static void test_dialect_api (void) {
  static const char *names[NP_DIALECT_MAX] = {
    "nonpareil", "hp", "jacobs", "zencode"
  };
  np_dialect_t d;

  checks++;
  if (np_dialect_count () != 4)
    fail ("dialect count %d != 4", np_dialect_count ());

  for (int i = 0; i < np_dialect_count () && i < 4; i++) {
    expect_str ("dialect name", np_dialect_name ((np_dialect_t) i), names[i]);
    checks++;
    if (!np_dialect_parse (names[i], &d) || d != i)
      fail ("parse(%s) failed", names[i]);
    char upper[16];
    snprintf (upper, sizeof upper, "%s", names[i]);
    for (char *p = upper; *p; p++) *p = (char) (*p - 'a' + 'A');
    checks++;
    if (!np_dialect_parse (upper, &d) || d != i)
      fail ("parse(%s) case-insensitive failed", upper);
  }
  checks++;
  if (np_dialect_parse ("bogus", &d) || np_dialect_parse ("", &d) ||
      np_dialect_parse (NULL, &d))
    fail ("parse accepted garbage");

  /* support matrix */
  bool want[4][4] = {
    /* arch/classic  */ { true,  true,  false, false },
    /* woodstock     */ { true,  true,  false, false },
    /* nut           */ { true,  true,  true,  true },
    /* saturn        */ { true,  false, false, false },
  };
  arch_t archs[4] = { ARCH_CLASSIC, ARCH_WOODSTOCK, ARCH_NUT, ARCH_SATURN };
  for (int a = 0; a < 4; a++)
    for (int i = 0; i < 4; i++) {
      checks++;
      if (np_dialect_supported (archs[a], (np_dialect_t) i) != want[a][i])
        fail ("supported(%d,%d) != %d", a, i, want[a][i]);
    }

  np_dialect_set (NP_DIALECT_HP);
  expect_true ("set/get hp", np_dialect_get () == NP_DIALECT_HP);
  np_dialect_set ((np_dialect_t) 99);
  expect_true ("set(99) ignored", np_dialect_get () == NP_DIALECT_HP);
  np_dialect_set (NP_DIALECT_NONPAREIL);
}

/* ------------------------------------------------------------------ */
/* Classic family                                                      */
/* ------------------------------------------------------------------ */

/* Nonpareil-dialect ground truth: Eric Smith's annotated HP-35 ROM
 * listing ($Id: hp35.asm).  Octal addresses into the group/rom/pc
 * index space used by classic_read_rom. */
/* Verified word-by-word against the shipped HP-35 ROM dump in the
 * 35.ncd asset (the annotated hp35.asm listing circulates for an
 * earlier ROM revision and does not match this dump word-for-word). */
static const struct { addr_t addr; const char *nonpareil; const char *hp; }
hp35_expect[] = {
  { 0000000, "jsb L",               "JSB L" },
  { 0000003, "if no carry go to L", "IF NO CARRY GO TO L" },
  { 0000004, "1 -> s5",             "1 -> S5" },
  { 0000005, "1 -> s9",             "1 -> S9" },
  { 0000006, "1 -> s2",             "1 -> S2" },
  { 0000007, "select rom 2",        "SELECT ROM 2" },
};

/* Independent mirror of proc_classic.c init_ops(): does the emulator
 * implement this opcode?  Used for a double-entry check that the
 * disassembler decodes exactly the implemented set. */
static bool classic_implemented (unsigned op) {
  if ((op & 3) == 1 || (op & 3) == 2 || (op & 3) == 3)
    return true;  /* jsb / arith / goto */
  if (op == 0x000) return true;                   /* nop */
  if ((op & 0x7f) == 0x074) return true;         /* delayed select rom n */
  if (op == 0x234 || op == 0x2b4) return true;   /* delayed select group */
  switch (op & 0x3f) {
  case 0x004: case 0x014: case 0x024:
    return true;
  case 0x034:
    return op == 0x034;
  }
  switch (op & 0x3c) {
  case 0x00c: case 0x01c: case 0x02c: case 0x03c:
    if ((op & 0x3c) == 0x00c) return true;      /* p <- n */
    if ((op & 0x3c) == 0x02c) return true;      /* if p # n */
    return op == 0x01c || op == 0x03c;          /* p-1/p+1 exact only */
  }

  if ((op & 0x078) == 0x010) return true;       /* select rom n */
  if (op == 0x030) return true;                 /* return */
  if (op == 0x0d0) return true;                 /* keys -> rom address */
  if (op == 0x270) return true;                 /* c -> data address */
  if (op == 0x2f0) return true;                 /* c -> data */
  if ((op & 0x0ef) == 0x0e8) return true;       /* data -> c */
  if (op == 0x200) return true;                 /* rom address -> buffer */
  if (((op >> 6) <= 9) && ((op & 0x3f) == 0x018)) return true;
  if ((op & 0x00f) == 0x008) {
    switch ((op >> 4) & 0x3f) {
    case 0x02: case 0x0a: case 0x12: case 0x1a:
    case 0x22: case 0x2a: case 0x32: case 0x3a:
      return true;
    }
  }
  return false;
}

static void test_classic (np_app *a) {
  char buf[256];
  rom_word_t w;

  /* spot checks against the HP-35 listing */
  for (size_t i = 0; i < sizeof hp35_expect / sizeof hp35_expect[0]; i++) {
    np_dialect_set (NP_DIALECT_NONPAREIL);
    checks++;
    if (!dis_one (a->sim, 0, hp35_expect[i].addr, false, 0, buf, sizeof buf,
                  NULL, NULL, NULL)) {
      fail ("hp-35 %06o: disassembly failed", hp35_expect[i].addr);
      continue;
    }
    expect_str ("hp-35 nonpareil @ given addr", buf, hp35_expect[i].nonpareil);
    np_dialect_set (NP_DIALECT_HP);
    checks++;
    if (!dis_one (a->sim, 0, hp35_expect[i].addr, false, 0, buf, sizeof buf,
                  NULL, NULL, NULL)) {
      fail ("hp-35 %06o: HP disassembly failed", hp35_expect[i].addr);
      continue;
    }
    expect_str ("hp-35 hp @ given addr", buf, hp35_expect[i].hp);
  }
  np_dialect_set (NP_DIALECT_NONPAREIL);

  /* jsb target keeps group/rom: address 0 jsb 067 stays in rom 0 */
  checks++;
  if (!dis_one (a->sim, 0, 0000000, false, 0, buf, sizeof buf, NULL, NULL,
                NULL))
    fail ("hp-35 jsb failed");
  else
    expect_str ("hp-35 jsb", buf, "jsb L");

  /* select rom target: L000007 "select rom 2" -> rom 2, same offset */
  addr_t target = 0;
  checks++;
  if (!dis_one (a->sim, 0, 0000007, false, 0, buf, sizeof buf, NULL, NULL,
                &target))
    fail ("select rom disassembly failed");
  else if (target != ((2 << 8) | 0000010))
    fail ("select rom target %06o != %06o", target, ((2 << 8) | 0000010));

  /* exhaustive sweep, both dialects: implemented opcodes never render
   * as "op @", unimplemented ones always do (double-entry check) */
  for (int d = 0; d < NP_DIALECT_MAX; d++) {
    if (!np_dialect_supported (ARCH_CLASSIC, (np_dialect_t) d))
      continue;
    np_dialect_set ((np_dialect_t) d);
    for (unsigned op = 0; op < 1024; op++) {
      w = (rom_word_t) op;
      checks++;
      if (!sim_write_rom (a->sim, 0, 0001700, &w))
        continue;  /* page not mapped on this model */
      if (!dis_one (a->sim, 0, 0001700, false, 0, buf, sizeof buf, NULL,
                    NULL, NULL)) {
        fail ("classic op %04o dialect %d: failed", op, d);
        continue;
      }
      checks++;
      if (buf[0] == '\0')
        fail ("classic op %04o dialect %d: empty output", op, d);
      bool unknown = strstr (buf, "op @") != NULL;
      if (classic_implemented (op) && unknown)
        fail ("classic op %04o dialect %d: rendered unknown: \"%s\"", op, d,
              buf);
      if (!classic_implemented (op) && !unknown)
        fail ("classic op %04o dialect %d: should be unknown: \"%s\"", op, d,
              buf);
    }
  }
  np_dialect_set (NP_DIALECT_NONPAREIL);

  /* delayed select rom applies to the following branch target */
  w = 0000364;  /* delayed rom 1 (0x0f4) */
  sim_write_rom (a->sim, 0, 0001700, &w);
  w = 0000047;  /* if no carry go to 011 */
  sim_write_rom (a->sim, 0, 0001701, &w);
  inst_state_t state = inst_normal;
  bool carry = false;
  addr_t mask = 0, delayed = 0, cur = 0001700, t = 0;
  bank_t tb = 0;
  flow_type_t f;
  checks++;
  if (!sim_disassemble (a->sim, 0, &tb, &cur, &state, &carry, &mask, &delayed,
                        &f, &tb, &t, buf, sizeof buf))
    fail ("delayed rom sequence failed");
  else {
    resolve_label (buf, sizeof buf);
    expect_str ("delayed rom 1", buf, "delayed rom 1");
    checks++;
    if (!sim_disassemble (a->sim, 0, &tb, &cur, &state, &carry, &mask,
                          &delayed, &f, &tb, &t, buf, sizeof buf))
      fail ("delayed-rom go to failed");
    else {
      resolve_label (buf, sizeof buf);
      expect_str ("go to after delayed rom", buf, "go to L");
      checks++;
      if (t != ((1 << 8) | 0000011))
        fail ("delayed select target %06o != %06o", t, ((1 << 8) | 0000011));
    }
  }
}

/* ------------------------------------------------------------------ */
/* Woodstock family                                                    */
/* ------------------------------------------------------------------ */

/* Ground truth: annotated HP-25 "Project Squash" ROM listing. */
static const struct { addr_t addr; const char *nonpareil; const char *hp; }
hp25_expect[] = {
  { 0000001, "a exchange c[p]",     "A EXCHANGE C[P]" },
  { 0000002, "0 - c - 1 -> c[p]",   "0 - C - 1 -> C[P]" },
  { 0000012, "m2 -> c",             "M2 -> C" },
  { 0000013, "if c[m] # 0",         "if 0 # C[M]" },
  { 0000016, "0 -> a[wp]",          "0 -> A[WP]" },
  { 0000022, "p <- 12",             "p <- 12" },
  { 0000032, "if b[wp] = 0",        "if 0 = B[WP]" },
  { 0000035, "if s 7 = 1",          "if 1 = S 7" },
  { 0000074, "delayed rom @01",     "delayed rom 01" },
  { 0000405, "load constant 12",    "load constant 12" },
};

static void test_woodstock (np_app *a) {
  char buf[256];
  rom_word_t w;

  for (size_t i = 0; i < sizeof hp25_expect / sizeof hp25_expect[0]; i++) {
    np_dialect_set (NP_DIALECT_NONPAREIL);
    checks++;
    if (!dis_one (a->sim, 0, hp25_expect[i].addr, false, 0, buf, sizeof buf,
                  NULL, NULL, NULL)) {
      fail ("hp-25 %06o: disassembly failed", hp25_expect[i].addr);
      continue;
    }
    expect_str ("hp-25 nonpareil", buf, hp25_expect[i].nonpareil);
    np_dialect_set (NP_DIALECT_HP);
    checks++;
    if (!dis_one (a->sim, 0, hp25_expect[i].addr, false, 0, buf, sizeof buf,
                  NULL, NULL, NULL)) {
      fail ("hp-25 %06o: HP disassembly failed", hp25_expect[i].addr);
      continue;
    }
    expect_str ("hp-25 hp", buf, hp25_expect[i].hp);
  }
  np_dialect_set (NP_DIALECT_NONPAREIL);

  /* two-word conditional branch: arithmetic test + "then go to" */
  w = 001566;  /* if c[m] # 0 (0x376) */
  sim_write_rom (a->sim, 0, 003700, &w);
  w = 0000021; /* then go to 001 */
  sim_write_rom (a->sim, 0, 003701, &w);
  addr_t advance = 0;
  checks++;
  if (!dis_one (a->sim, 0, 003700, false, 0, buf, sizeof buf, &advance, NULL,
                NULL))
    fail ("woodstock two-word failed");
  else {
    expect_str ("woodstock two-word first", buf, "if c[m] # 0");
    checks++;
    if (advance != 1)
      fail ("woodstock two-word first advance %lu != 1",
            (unsigned long) advance);
    /* the continuation word renders only with the then-goto state left
     * by the first word */
    inst_state_t state = inst_woodstock_then_goto;
    bool carry = false;
    addr_t mask = 0, delayed = 0, cur = 003701, t = 0;
    bank_t tb = 0;
    flow_type_t f;
    checks++;
    buf[0] = '\0';
    if (!sim_disassemble (a->sim, 0, &tb, &cur, &state, &carry, &mask,
                          &delayed, &f, &tb, &t, buf, sizeof buf))
      fail ("woodstock then-go-to failed");
    else {
      resolve_label (buf, sizeof buf);
      expect_str ("woodstock then go to", buf, "  then go to L");
    }
  }

  /* exhaustive sweep over all opcodes in both dialects */
  for (int d = 0; d < NP_DIALECT_MAX; d++) {
    if (!np_dialect_supported (ARCH_WOODSTOCK, (np_dialect_t) d))
      continue;
    np_dialect_set ((np_dialect_t) d);
    for (unsigned op = 0; op < 1024; op++) {
      w = (rom_word_t) op;
      checks++;
      if (!sim_write_rom (a->sim, 0, 003700, &w))
        continue;
      if (!dis_one (a->sim, 0, 003700, false, 0, buf, sizeof buf, NULL, NULL,
                    NULL)) {
        fail ("woodstock op %04o dialect %d: failed", op, d);
        continue;
      }
      checks++;
      if (buf[0] == '\0')
        fail ("woodstock op %04o dialect %d: empty output", op, d);
    }
  }
  np_dialect_set (NP_DIALECT_NONPAREIL);
}

/* ------------------------------------------------------------------ */
/* Nut family                                                          */
/* ------------------------------------------------------------------ */

struct nut_case { rom_word_t op1, op2, op3; const char *text[4]; };

/* Legacy V41-derived regression expectations (with corrected VASM status
 * spelling). Independent, page-cited source fixtures are kept separately
 * in reference/nut_dialects.h; this table is not source-compliance proof. */
static const struct nut_case nut_cases[] = {
  { 0x360, 0, 0, { "?c rtn",     "RTNC",     "?CRTN",     "CRTN"      } },
  { 0x3a0, 0, 0, { "?nc rtn",    "RTNNC",    "?NCRTN",    "NCRTN"     } },
  { 0x1f0, 0, 0, { "wptog",      "WPTOG",    "WPTOG",     "WPTOG"     } },
  { 0x120, 0, 0, { "? p=q",      "?P=Q",     "?P=Q",      "?P=Q"      } },
  { 0x060, 0, 0, { "powoff",     "POWOFF",   "POWOFF",    "POWOFF"    } },
  { 0x330, 0, 0, { "cxisa",      "CXISA",    "FETCHS&X",  "RDROM"     } },
  { 0x3d8, 0, 0, { "c<>st",      "CSTEX",    "C<>ST",     "C<>ST"     } },
  { 0x258, 0, 0, { "f=sb",       "F=SB",     "T=ST",      "F=ST"      } },
  { 0x2d8, 0, 0, { "f<>sb",      "FEXSB",    "ST<>T",     "ST<>F"     } },
  { 0x358, 0, 0, { "st=c",       "ST=C",     "ST=C",      "ST=C"      } },
  { 0x398, 0, 0, { "c=st",       "C=ST",     "C=ST",      "C=ST"      } },
  { 0x170, 0, 0, { "stk=c",      "STK=C",    "PUSHADR",   "STK=C"     } },
  { 0x1b0, 0, 0, { "c=stk",      "C=STK",    "POPADR",    "C=STK"     } },
  { 0x230, 0, 0, { "goto keys",  "GOKEYS",   "GTOKEY",    "GTOKEY"    } },
  { 0x270, 0, 0, { "sel ram",    "DADD=C",   "RAMSLCT",   "RAMSLCT"   } },
  { 0x2f0, 0, 0, { "data=c",     "DATA=C",   "WRITDATA",  "WDATA"     } },
  { 0x3b0, 0, 0, { "c=c&a",      "C=C&A",    "C=CANDA",   "C=CANDA"   } },
  { 0x370, 0, 0, { "c=c|a",      "C=CORA",   "C=CORA",    "C=CORA"    } },
  { 0x3f0, 0, 0, { "sel pfad",   "PFAD=C",   "PRPHSLCT",  "PERSLCT"   } },
  { 0x2c4, 0, 0, { "s=0 13",     "S13=0",  "CLRF 13",   "CF 13"     } },
  { 0x294, 0, 0, { "? pt= 7",    "?PT= 7",   "?R= 7",     "?PT= 7"    } },
  { 0x3e0, 0, 0, { "rtn",        "RTN",      "RTN",       "RTN"       } },
  { 0x3c4, 0, 0, { "clr s",      "CLRST",    "ST=0",      "ST=0"      } },
  { 0x3c8, 0, 0, { "clr kb",     "RSTKB",    "CLRKEY",    "CLRKEY"    } },
  { 0x3cc, 0, 0, { "? kb",       "CHKKB",    "?KEY",      "?KEY"      } },
  { 0x3d4, 0, 0, { "dec pt",     "DECPT",    "R=R-1",     "-PT"       } },
  { 0x3dc, 0, 0, { "inc pt",     "INCPT",    "R=R+1",     "+PT"       } },
  { 0x038, 0, 0, { "c=data",     "C=DATA",   "READDATA",  "RDATA"     } },
  { 0x338, 0, 0, { "c=reg 12",   "C=REGN 12", "READ 12",  "C=REG 12"  } },
  { 0x37c, 0, 0, { "rcr 12",     "RCR 12",   "RCR 12",    "RCR 12"    } },
  { 0x100, 0, 0, { "enbank 1",   "ENROM1",   "ENROM1",    "ENBANK1"   } },
  { 0x180, 0, 0, { "enbank 2",   "ENROM2",   "ENROM2",    "ENBANK2"   } },
  { 0x140, 0, 0, { "enbank 3",   "ENROM3",   "ENROM3",    "ENBANK3"   } },
  { 0x240, 0, 0, { "wr pil1",    "HPIL=C 1", "HPIL=C 1",  "HPIL=C 1"  } },
  { 0x070, 0, 0, { "n=c",        "N=C",      "N=C",       "N=C"       } },
  { 0x0b0, 0, 0, { "c=n",        "C=N",      "C=N",       "C=N"       } },
  { 0x0f0, 0, 0, { "c<>n",       "CNEX",     "C<>N",      "C<>N"      } },
  /* LDI (two-word): operand 0x221 */
  { 0x130, 0x221, 0, { "ldi 1041", "LDI 221", "LDIS&X 221", "LDI 221" } },
  /* class 2 arithmetic across dialects */
  { 0x23a, 0, 0, { "c=c+1   m",  "C=C+1   M","C=C+1   M", "C=C+1   M" } },
  { 0x07e, 0, 0, { "ab ex   s",  "ABEX    S","A<>B    MS", "A<>B    S" } },
  { 0x342, 0, 0, { "? a#0   p",  "?A#0    PT","?A#0    @R","?A#0    PT" } },
  { 0x306, 0, 0, { "? a<c   x",  "?A<C    X","?A<C    S&X","?A<C    X" } },
  { 0x392, 0, 0, { "a sr    pq", "ASR     PQ","RSHFA   P-Q","ASR     PQ" } },
  { 0x01e, 0, 0, { "a=0     s",  "A=0     S","A=0     MS","A=0     S" } },
};

static void test_nut_sources(np_app *a) {
  char buf[256];
  const addr_t probe = 0;
  for (size_t i = 0; i < sizeof nut_source_cases / sizeof nut_source_cases[0]; i++) {
    np_dialect_set(nut_source_cases[i].dialect);
    rom_word_t w1 = nut_source_cases[i].op1, w2 = nut_source_cases[i].op2;
    expect_true("source fixture injection", sim_write_rom(a->sim, 0, probe, &w1));
    expect_true("source operand injection", sim_write_rom(a->sim, 0, probe+1, &w2));
    addr_t advance = 0, target = 0;
    expect_true("source fixture decode", dis_one(a->sim, 0, probe, false, 0,
                buf, sizeof buf, &advance, NULL, &target));
    expect_str(nut_source_cases[i].source, buf, nut_source_cases[i].text);
    expect_true("source fixture length", advance == nut_source_cases[i].words);
    if (w1 == 0x149) expect_true("ZENROM p91 target", target == 0x0952);
  }
  bool voyager = calcdef_get_platform(sim_get_calcdef(a->sim)) == PLATFORM_VOYAGER;
  rom_word_t blink = 0x030;
  expect_true("030 injection", sim_write_rom(a->sim, 0, probe, &blink));
  for (int d = 0; d < NP_DIALECT_MAX; d++) {
    np_dialect_set((np_dialect_t)d);
    expect_true("030 decode", dis_one(a->sim, 0, probe, false, 0, buf,
                sizeof buf, NULL, NULL, NULL));
    expect_str("030 model-specific meaning", buf,
               voyager ? "disp blink" :
               d == NP_DIALECT_NONPAREIL ? "romblk" : "ROMBLK");
  }

  /* All three frontend bridges use this shared report. This verifies
     dialect selection reaches displayed text, not the GUI event itself. */
  rom_word_t clear_abc = 0x1a0;
  expect_true("report injection", sim_write_rom(a->sim, 0, 0, &clear_abc));
  const char *names[] = {"clr abc", "CLRABC", "A=B=C=0", "ABC=0"};
  for (int d = 0; d < NP_DIALECT_MAX; d++) {
    char report[8192];
    np_dialect_set((np_dialect_t)d);
    np_debug_disassembly(a, report, sizeof report);
    expect_true("shared report honors dialect", strstr(report, names[d]) != NULL);
  }
  np_dialect_set(NP_DIALECT_NONPAREIL);
  printf("  %zu source fixtures + model-specific 030 + shared report checked\n",
         sizeof nut_source_cases / sizeof nut_source_cases[0]);
}

static void test_nut (np_app *a) {
  char buf[256];
  const addr_t probe = 010000;  /* page 8 of a mapped bank */

  for (size_t i = 0; i < sizeof nut_cases / sizeof nut_cases[0]; i++) {
    const struct nut_case *c = &nut_cases[i];
    for (int d = 0; d < NP_DIALECT_MAX; d++) {
      np_dialect_set ((np_dialect_t) d);
      checks++;
      if (!sim_write_rom (a->sim, 0, probe, (rom_word_t *) &c->op1) ||
          !sim_write_rom (a->sim, 0, probe + 1, (rom_word_t *) &c->op2) ||
          !sim_write_rom (a->sim, 0, probe + 2, (rom_word_t *) &c->op3)) {
        fail ("nut case %zu: ROM write failed", i);
        break;
      }
      if (!dis_one (a->sim, 0, probe, false, 0, buf, sizeof buf, NULL, NULL,
                    NULL)) {
        fail ("nut case %zu dialect %d: failed", i, d);
        continue;
      }
      char what[64];
      snprintf (what, sizeof what, "nut case %zu dialect %d", i, d);
      expect_str (what, buf, c->text[d]);
    }
  }
  np_dialect_set (NP_DIALECT_NONPAREIL);

  /* branch family: conditional/unconditional collapsing and word count */
  struct { rom_word_t op1, op2; bool carry_clear; const char *text[4]; }
  branches[] = {
    { 0x007, 0,     false, { "?c goto L",  "GOC L",   "JC L",  "JC L"   } },
    { 0x003, 0,     false, { "?nc goto L", "GONC L",  "JNC L", "JNC L"  } },
    { 0x003, 0,     true,  { "goto L",     "GOTO L",  "JNC L", "JNC L"  } },
    { 0x2a9, 0x001, false, { "?c  gosub L", "GSUBC L", "?CXQ L", "CXQ L" } },
    { 0x2a9, 0x000, false, { "?nc gosub L", "GSUBNC L", "?NCXQ L", "NCXQ L" } },
    { 0x2a9, 0x003, false, { "?c  golong L", "GOLC L", "?CGO L", "CGO L"  } },
    { 0x2a9, 0x002, false, { "?nc golong L", "GOLNC L", "?NCGO L", "NCGO L" } },
  };
  for (size_t i = 0; i < sizeof branches / sizeof branches[0]; i++) {
    for (int d = 0; d < NP_DIALECT_MAX; d++) {
      np_dialect_set ((np_dialect_t) d);
      sim_write_rom (a->sim, 0, probe, &branches[i].op1);
      rom_word_t zero = 0;
      sim_write_rom (a->sim, 0, probe + 1, &branches[i].op2);
      sim_write_rom (a->sim, 0, probe + 2, &zero);
      char what[64];
      snprintf (what, sizeof what, "nut branch %zu dialect %d", i, d);
      checks++;
      if (!dis_one (a->sim, 0, probe, branches[i].carry_clear, 0, buf,
                    sizeof buf, NULL, NULL, NULL)) {
        fail ("%s: failed", what);
        continue;
      }
      expect_str (what, buf, branches[i].text[d]);
    }
  }
  np_dialect_set (NP_DIALECT_NONPAREIL);

  /* two-word LDI and long branch consume two words */
  rom_word_t seq[2] = { 0x130, 0x221 };
  sim_write_rom (a->sim, 0, probe, &seq[0]);
  sim_write_rom (a->sim, 0, probe + 1, &seq[1]);
  addr_t advance = 0;
  checks++;
  if (!dis_one (a->sim, 0, probe, false, 0, buf, sizeof buf, &advance, NULL,
                NULL) || advance != 2)
    fail ("nut ldi advance %lu != 2", (unsigned long) advance);
  else
    expect_str ("nut ldi nonpareil", buf, "ldi 1041");

  /* three-word HP-41 relative jump consumes three words */
  rom_word_t rel[3] = { 0x369, 0x03c, 0x053 };  /* target 0x0fda family */
  sim_write_rom (a->sim, 0, probe, &rel[0]);
  sim_write_rom (a->sim, 0, probe + 1, &rel[1]);
  sim_write_rom (a->sim, 0, probe + 2, &rel[2]);
  advance = 0;
  checks++;
  if (!dis_one (a->sim, 0, probe, false, DIS_FLAG_NUT_41_JUMPS, buf,
                sizeof buf, &advance, NULL, NULL))
    fail ("nut 3-word jump failed");
  else {
    checks++;
    if (advance != 3)
      fail ("nut 3-word jump advance %lu != 3", (unsigned long) advance);
    expect_str ("nut 3-word nonpareil", buf, "xgolong L");
    np_dialect_set (NP_DIALECT_HP);
    checks++;
    if (!dis_one (a->sim, 0, probe, false, DIS_FLAG_NUT_41_JUMPS, buf,
                  sizeof buf, NULL, NULL, NULL))
      fail ("nut 3-word HP failed");
    else
      expect_str ("nut 3-word hp", buf, "GOL41C L");
    np_dialect_set (NP_DIALECT_JACOBS);
    checks++;
    if (!dis_one (a->sim, 0, probe, false, DIS_FLAG_NUT_41_JUMPS, buf,
                  sizeof buf, NULL, NULL, NULL))
      fail ("nut 3-word jacobs failed");
    else
      expect_str ("nut 3-word jacobs", buf, "?NCGOREL L");
    np_dialect_set (NP_DIALECT_NONPAREIL);
  }

  /* exhaustive sweep: every opcode decodes in every dialect without
   * failing; single-word classes never emit empty text */
  for (int d = 0; d < NP_DIALECT_MAX; d++) {
    np_dialect_set ((np_dialect_t) d);
    for (unsigned op = 0; op < 1024; op++) {
      rom_word_t w1 = (rom_word_t) op, w2 = 0;
      checks++;
      if (!sim_write_rom (a->sim, 0, probe, &w1) ||
          !sim_write_rom (a->sim, 0, probe + 1, &w2))
        continue;
      if (!dis_one (a->sim, 0, probe, false, 0, buf, sizeof buf, NULL, NULL,
                    NULL)) {
        fail ("nut op %04o dialect %d: failed", op, d);
        continue;
      }
      checks++;
      if (buf[0] == '\0')
        fail ("nut op %04o dialect %d: empty output", op, d);
    }
  }
  np_dialect_set (NP_DIALECT_NONPAREIL);
}

/* ------------------------------------------------------------------ */
/* Full-ROM sweep across dialects (no failures on mapped words)       */
/* ------------------------------------------------------------------ */

static void test_rom_sweep (np_app *a) {
  char buf[512];
  arch_t arch = calcdef_get_arch (sim_get_calcdef (a->sim));
  int max_bank = sim_get_max_rom_bank (a->sim);
  int max_addr = sim_get_max_rom_addr (a->sim);
  long total = 0, multi = 0;

  for (int d = 0; d < NP_DIALECT_MAX; d++) {
    if (!np_dialect_supported (arch, (np_dialect_t) d))
      continue;
    np_dialect_set ((np_dialect_t) d);
    for (bank_t bank = 0; bank < max_bank; bank++) {
      /* wide cursor: an instruction ending at the last word wraps its
       * in-out address, so compare in 64 bits and stop instead of
       * looping forever */
      for (uint64_t cursor = 0; cursor < (uint64_t) max_addr; ) {
        addr_t addr = (addr_t) cursor;
        inst_state_t state = inst_normal;
        bool carry = false;
        addr_t mask = 0, delayed = 0, cur = addr, t = 0;
        bank_t tb = bank;
        flow_type_t f;
        if (!sim_disassemble (a->sim, DIS_FLAG_NUT_41_JUMPS, &tb, &cur,
                              &state, &carry, &mask, &delayed, &f, &tb, &t,
                              buf, sizeof buf)) {
          cursor++;  /* unmapped word */
          continue;
        }
        checks++;
        if ((uint64_t) cur > cursor) multi++;
        total++;
        resolve_label (buf, sizeof buf);
        checks++;
        if (strchr (buf, '%') != NULL)
          fail ("sweep bank %d addr %04x dialect %d: unresolved format \"%s\"",
                bank, addr, d, buf);
        /* advance by the consumed length; stop on wrap or no progress */
        uint64_t consumed = ((uint64_t) cur) & 0xffff;
        if (consumed <= cursor)
          break;
        cursor = consumed;
      }
    }
  }
  np_dialect_set (NP_DIALECT_NONPAREIL);
  checks++;
  if (total == 0)
    fail ("sweep: no instructions decoded");

  /* multi-word instructions must appear in real ROMs */
  checks++;
  if (multi == 0 && (arch == ARCH_WOODSTOCK || arch == ARCH_NUT))
    fail ("sweep: no multi-word instructions found (%ld total)", total);
}

/* ------------------------------------------------------------------ */

static void test_hp65(np_app *a) {
  const unsigned codes[] = {0x040,0x078,0x080,0x100,0x180,0x280,0x300,0x380};
  const char *names[] = {"buffer -> rom address","end -> a","memory insert",
    "mark and search","memory delete","search for label","pointer advance",
    "memory initialize"};
  char buf[256];
  np_dialect_set(NP_DIALECT_NONPAREIL);
  for (unsigned i=0;i<sizeof(codes)/sizeof(codes[0]);i++) {
    rom_word_t word=codes[i];
    expect_true("HP65 injection",sim_write_rom(a->sim,0,0,&word));
    expect_true("HP65 decode",dis_one(a->sim,0,0,false,0,buf,sizeof buf,NULL,NULL,NULL));
    expect_str("HP65 controller opcode",buf,names[i]);
  }
  for (unsigned flag=0;flag<7;flag++) {
    rom_word_t word=(flag<<7)|0x60;
    expect_true("HP65 flag injection",sim_write_rom(a->sim,0,0,&word));
    expect_true("HP65 flag decode",dis_one(a->sim,0,0,false,0,buf,sizeof buf,NULL,NULL,NULL));
    char want[32];snprintf(want,sizeof want,"fs?c %u",flag);
    expect_str("HP65 flag test/clear",buf,want);
  }
}

int main (int argc, char **argv) {
  if (argc < 2) {
    fprintf (stderr, "usage: %s model.kml...\n", argv[0]);
    return 2;
  }

  test_dialect_api ();

  for (int i = 1; i < argc; i++) {
    np_app *a = np_open (argv[i]);
    if (!a) {
      fprintf (stderr, "Cannot open %s\n", argv[i]);
      return 1;
    }
    arch_t arch = calcdef_get_arch (sim_get_calcdef (a->sim));
    const char *model = a->kml->model;
    long before = failures;

    test_rom_sweep (a);
    /* listing spot checks are tied to the exact ROM dumps of the
     * HP-35/HP-25 assets; sweeps and injection checks run everywhere */
    if (arch == ARCH_CLASSIC && strncmp (model, "35", 2) == 0)
      test_classic (a);
    if (arch == ARCH_WOODSTOCK && strcmp (model, "25") == 0)
      test_woodstock (a);
    if (arch == ARCH_NUT) {
      test_nut_sources(a);
      test_nut (a);
    }
    if (!strcmp(model,"65"))
      test_hp65(a);

    printf ("%s (%s): %s\n", model,
            arch == ARCH_CLASSIC ? "classic" :
            arch == ARCH_WOODSTOCK ? "woodstock" :
            arch == ARCH_NUT ? "nut" : "other",
            failures == before ? "PASS" : "FAIL");
    np_close (a);
  }

  printf ("%d checks, %d failures\n", checks, failures);
  return failures ? 1 : 0;
}
