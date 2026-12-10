/* SPDX-License-Identifier: GPL-2.0-or-later */
/* The Capricorn disassembler (src/dis_capricorn.c) against HP's own listing.
 *
 * The golden listing is HP's KARMA assembly of RY&JSB, "Code for safe
 * ROMJSB" (5/19/1982), printed in "HP-75 Description and Entry Points"
 * (NOMAS volume 2, © HP 1983, appendix B "RAM-based Intercept Handling"):
 * every object byte, address and source line as printed. Its EXT symbols
 * are unlinked (FF FF) there; the JSB =ROMJSB at 002C gets the system
 * ROM's ROMJSB (4694) here, as linking it does, so that its two DEFs are
 * known. The DEF after JSB =EVIL (0013) can't be known without EVIL's
 * address, so the listing is checked in two runs: 0000-0012 and 0015-0046.
 * HP's =(SLOT+1) is an expression on SLOT: without it the address shows.
 *
 * Then every opcode against the HP-83/85 Assembler ROM manual's map
 * (00085-90444 section 4), with the operand forms of each addressing mode. */
#include "dis_capricorn.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

static int failures;
static uint8_t mem[0x10000];

static uint8_t rd(void *ref, uint16_t a) { (void)ref; return mem[a]; }

static const struct { uint16_t addr; const char *name; } globals[] = {
  {0x829D, "ROMFL"}, {0x844C, "ROMNUM"}, {0x854A, "DIRECT"}, {0x4694, "ROMJSB"},
  {0xFFFF, "EXT"},
};
static const char *sym(void *ref, uint16_t a) {
  (void)ref;
  for (size_t i = 0; i < sizeof globals / sizeof globals[0]; i++)
    if (globals[i].addr == a) return globals[i].name;
  return NULL;
}

typedef struct { uint16_t addr; const char *bytes, *text; } golden;

/* bytes as printed; text as printed, but for names the listing can't know */
static const golden ryjsb[] = {
  {0x0000, "9A", "SAD"},
  {0x0001, "40 06 E5", "PUMD R0,+R6"},
  {0x0004, "42 E5", "PUMD R2,+R6"},
  {0x0006, "CE 10 00", "JSB =0010H"},               /* JSB =1F */
  {0x0009, "42 06 E3", "POMD R2,-R6"},
  {0x000C, "40 E3", "POMD R0,-R6"},
  {0x000E, "9F", "PAD"},
  {0x000F, "9E", "RTN"},
  {0x0010, "CE FF FF", "JSB =EXT"},                 /* JSB =EVIL */
  {0, NULL, NULL},
  {0x0015, "63 B1 9D 82", "LDMD R43,=ROMFL"},
  {0x0019, "06 E5", "PUMD R43,+R6"},
  {0x001B, "B1 A2 82", "LDMD R43,=82A2H"},           /* =(SLOT+1) */
  {0x001E, "E5", "PUMD R43,+R6"},
  {0x001F, "66 B1 4C 84", "LDMD R46,=ROMNUM"},
  {0x0023, "E5", "PUMD R46,+R6"},
  {0x0024, "B1 4A 85", "LDMD R46,=DIRECT"},
  {0x0027, "E5", "PUMD R46,+R6"},
  {0x0028, "93", "CLM R46"},
  {0x0029, "B3 4A 85", "STMD R46,=DIRECT"},
  {0x002C, "CE 94 46", "JSB =ROMJSB"},              /* linked: FF FF in the listing */
  {0x002F, "FF FF", "DEF EXT"},                     /* DEF IOISVR */
  {0x0031, "FF FF", "DEF EXT"},                     /* DEF DODO */
  {0x0033, "66 06 E3", "POMD R46,-R6"},
  {0x0036, "B3 4A 85", "STMD R46,=DIRECT"},
  {0x0039, "E3", "POMD R46,-R6"},
  {0x003A, "B3 4C 84", "STMD R46,=ROMNUM"},
  {0x003D, "63 E3", "POMD R43,-R6"},
  {0x003F, "B3 A2 82", "STMD R43,=82A2H"},           /* =(SLOT+1) */
  {0x0042, "E3", "POMD R43,-R6"},
  {0x0043, "B3 9D 82", "STMD R43,=ROMFL"},
  {0x0046, "9E", "RTN"},
  {0, NULL, NULL},
};

static void hex_bytes(const cap_dis_row *r, char *out) {
  out[0] = 0;
  for (int i = 0; i < r->length; i++)
    sprintf(out + strlen(out), i ? " %02X" : "%02X", r->bytes[i]);
}

static void check_golden(void) {
  memset(mem, 0, sizeof mem);
  /* load every byte, then disassemble each run from its first address */
  for (const golden *g = ryjsb; g < ryjsb + sizeof ryjsb / sizeof ryjsb[0]; g++) {
    if (!g->bytes) continue;
    uint16_t a = g->addr;
    for (const char *p = g->bytes; *p; p += p[2] ? 3 : 2)
      mem[a++] = (uint8_t)strtoul((char[3]){p[0], p[1], 0}, NULL, 16);
  }
  int rows = 0;
  for (const golden *g = ryjsb; g < ryjsb + sizeof ryjsb / sizeof ryjsb[0];) {
    cap_dis_state st = {-1, -1, 0};
    uint16_t at = g->addr;
    for (; g->bytes; g++, rows++) {
      cap_dis_row r;
      char bytes[64];
      cap_disassemble(rd, sym, NULL, at, &st, &r);
      hex_bytes(&r, bytes);
      if (r.addr != g->addr || strcmp(bytes, g->bytes) || strcmp(r.text, g->text)) {
        fprintf(stderr, "FAIL %04X: got %04X %-12s %s, HP has %04X %-12s %s\n", g->addr, r.addr,
                bytes, r.text, g->addr, g->bytes, g->text);
        failures++;
      }
      at = (uint16_t)(at + r.length);
    }
    g++;
  }
  printf("RY&JSB: %d rows checked\n", rows);
}

/* one instruction from given bytes, with ARP and DRP known */
static void expect(int arp, int drp, const char *bytes, const char *text, int length) {
  memset(mem, 0, 16);
  int n = 0;
  for (const char *p = bytes; *p; p += p[2] ? 3 : 2)
    mem[n++] = (uint8_t)strtoul((char[3]){p[0], p[1], 0}, NULL, 16);
  cap_dis_state st = {arp, drp, 0};
  cap_dis_row r;
  cap_disassemble(rd, NULL, NULL, 0, &st, &r);
  if (strcmp(r.text, text) || r.length != length) {
    fprintf(stderr, "FAIL %s: got \"%s\" (%d bytes), want \"%s\" (%d)\n", bytes, r.text,
            r.length, text, length);
    failures++;
  }
}

/* Section 4's opcode map: every mode of the manual's own examples */
static void check_modes(void) {
  int ar = 032, d = 036;  /* AR R32, DR R36 (two-byte section: M is 2 bytes) */
  /* pointers */
  expect(-1, -1, "1E", "ARP R36", 1);
  expect(-1, -1, "01", "ARP R*", 1);
  expect(-1, -1, "60", "DRP R40", 1);
  expect(-1, -1, "41", "DRP R*", 1);
  /* load/store, the eight modes */
  expect(ar, d, "A0", "LDB R36,R32", 1);
  expect(ar, d, "A5", "LDMD R36,R32", 1);
  expect(ar, d, "A8 3D", "LDB R36,=3DH", 2);
  expect(ar, d, "A9 34 12", "LDM R36,=34H,12H", 3);
  expect(ar, 040, "A9 01 02 03 04 05 06 07 08", "LDM R40,=01H,02H,03H,04H,05H,06H,07H,08H", 9);
  expect(ar, 045, "A9 01 02 03", "LDM R45,=01H,02H,03H", 4);
  expect(ar, d, "AE", "STBI R36,R32", 1);
  expect(ar, d, "B1 4A 85", "LDMD R36,=854AH", 3);
  expect(ar, d, "B4 00 E0", "LDBD R36,X32,0E000H", 3);
  expect(ar, d, "BA 00 80", "STBI R36,=8000H", 3);
  expect(ar, d, "BF 10 00", "STMI R36,X32,0010H", 3);
  expect(-1, -1, "AA", "BYT 0AAH", 1);
  /* arithmetic */
  expect(ar, d, "C0", "CMB R36,R32", 1);
  expect(ar, d, "C3", "ADM R36,R32", 1);
  expect(ar, d, "C7", "ANM R36,R32", 1);
  expect(ar, d, "C8 07", "CMB R36,=07H", 2);
  expect(ar, d, "CD 00 01", "SBM R36,=00H,01H", 3);
  expect(ar, d, "D0 00 80", "CMBD R36,=8000H", 3);
  expect(ar, d, "D7 00 80", "ANMD R36,=8000H", 3);
  expect(ar, d, "DA", "ADBD R36,R32", 1);
  /* single-register, OR/XR */
  expect(ar, d, "80", "ELB R36", 1);
  expect(ar, d, "87", "LRM R36", 1);
  expect(ar, d, "8F", "NCM R36", 1);
  expect(ar, d, "93", "CLM R36", 1);
  expect(ar, d, "94", "ORB R36,R32", 1);
  expect(ar, d, "97", "XRM R36,R32", 1);
  /* stacks: increasing PU +, PO -; decreasing PU -, PO + */
  expect(6, 010, "E5", "PUMD R10,+R6", 1);
  expect(6, 010, "E3", "POMD R10,-R6", 1);
  expect(6, 010, "E2", "POBD R10,-R6", 1);
  expect(014, 036, "EC", "PUBI R36,+R14", 1);
  expect(014, 036, "E9", "POMI R36,+R14", 1);
  /* one-byte */
  expect(-1, -1, "98", "BIN", 1);
  expect(-1, -1, "99", "BCD", 1);
  expect(-1, -1, "9A", "SAD", 1);
  expect(-1, -1, "9E", "RTN", 1);
  expect(-1, -1, "9F", "PAD", 1);
  /* jumps: relative to the next instruction */
  expect(-1, -1, "F0 FE", "JMP 0000H", 2);
  expect(-1, -1, "F7 10", "JZR 0012H", 2);
  expect(-1, -1, "FF 80", "JRN 0FF82H", 2);
  /* subroutines, GTO, NOPs */
  expect(-1, -1, "CE 61 46", "JSB =4661H", 3);
  expect(032, -1, "C6 00 E0", "JSB X32,0E000H", 3);
  expect(-1, 4, "A9 FF 1F", "GTO 2000H", 3);
  expect(-1, -1, "44 A9 FF 1F", "GTO 2000H", 4);
  expect(-1, -1, "D6 00 00", "NOP3", 3);
  expect(-1, -1, "DE", "NOP1", 1);
  /* what the listing can't know */
  expect(-1, -1, "A0", "LDB R#,R#", 1);
  expect(-1, -1, "A9 01 02", "LDM R#,=... (its length is set by DRP)", 1);
  expect(-1, 1, "A9 01 02", "LDM R*,=... (its length is set by DRP)", 1);
  /* pointer bytes the next instruction doesn't use stay on their own line */
  expect(-1, -1, "60 9E", "DRP R40", 1);
  expect(-1, -1, "06 93", "ARP R6", 1);
  expect(-1, -1, "06 66 E5", "PUMD R46,+R6", 3);
  printf("addressing modes checked\n");
}

/* the DEFs after MELJSB, SYSJSB and ROMJSB */
static void check_defs(void) {
  static const uint8_t code[] = {0xCE, 0x6D, 0x46, 0x34, 0x12, 0x9E};
  memset(mem, 0, sizeof mem);
  memcpy(mem + 0x100, code, sizeof code);
  cap_dis_state st = {-1, -1, 0};
  cap_dis_row r;
  cap_disassemble(rd, NULL, NULL, 0x100, &st, &r);
  if (r.flow != CAP_FLOW_CALL || r.next != 0x105 || st.defs != 1) {
    fprintf(stderr, "FAIL JSB =SYSJSB: next %04X, %d DEFs\n", r.next, st.defs);
    failures++;
  }
  cap_disassemble(rd, NULL, NULL, 0x103, &st, &r);
  if (strcmp(r.text, "DEF 1234H") || r.length != 2) {
    fprintf(stderr, "FAIL DEF: \"%s\"\n", r.text);
    failures++;
  }
  cap_disassemble(rd, NULL, NULL, 0x105, &st, &r);
  if (strcmp(r.text, "RTN")) {
    fprintf(stderr, "FAIL after DEF: \"%s\"\n", r.text);
    failures++;
  }
}

int main(void) {
  check_golden();
  check_modes();
  check_defs();
  printf(failures ? "%d failure(s)\n" : "OK\n", failures);
  return failures ? 1 : 0;
}
