/* SPDX-License-Identifier: GPL-2.0-or-later
 *
 * Capricorn (1LF2: HP-75, HP-83/85/86/87) disassembler for Nonpareil+.
 * Copyright (c) 2026 the Nonpareil+ authors.
 *
 * The syntax is the HP-83/85 Assembler ROM's (manual 00085-90444, sections
 * 3 and 4), as HP's own KARMA listings of the HP-75 print it: an ARP or DRP
 * byte is shown with the instruction that uses it (63 B1 9D 82 is
 * LDMD R43,=ROMFL), registers are octal (R* is the one R0 names, R# one the
 * listing cannot know), and numbers are hex with the H suffix.
 */
#ifndef DIS_CAPRICORN_H
#define DIS_CAPRICORN_H

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

/* What the listing knows of the CPU before an instruction: ARP and DRP
   (0-63, or -1 when unknown), and how many DEF words follow a JSB to one of
   the HP-75's MELJSB, SYSJSB and ROMJSB. */
typedef struct {
  int arp, drp;
  int defs;
} cap_dis_state;

enum cap_flow {
  CAP_FLOW_NONE,
  CAP_FLOW_JUMP,     /* JMP, GTO: always */
  CAP_FLOW_BRANCH,   /* a conditional jump */
  CAP_FLOW_CALL,     /* JSB */
  CAP_FLOW_RETURN,   /* RTN */
  CAP_FLOW_DATA      /* DEF, or an opcode the CPU does not have */
};

#define CAP_DIS_MAX_BYTES 11  /* ARP, DRP, opcode and 8 literal bytes */

typedef struct {
  uint16_t addr;
  int length;
  uint8_t bytes[CAP_DIS_MAX_BYTES];
  char text[120];
  enum cap_flow flow;
  bool has_target;  /* target is known without running */
  uint16_t target;
  uint16_t next;    /* where execution continues after a call (past its DEFs) */
  bool uncertain;   /* the length depends on a DRP the listing does not know */
} cap_dis_row;

typedef uint8_t (*cap_read_fn)(void *ref, uint16_t addr);
/* A name for an address, or NULL. */
typedef const char *(*cap_symbol_fn)(void *ref, uint16_t addr);

/* One listing row at addr; st is updated past it. */
void cap_disassemble(cap_read_fn read, cap_symbol_fn symbol, void *ref, uint16_t addr,
                     cap_dis_state *st, cap_dis_row *row);

/* The HP-75 entry points whose callers put DEF words after the JSB
   (J-F Garnier's Emu75 DESAS75.C). */
#define CAP_HP75_MELJSB 0x4661
#define CAP_HP75_SYSJSB 0x466D
#define CAP_HP75_ROMJSB 0x4694

/* A multi-byte operation's length from DRP (manual section 3: up to the
   next register boundary); 0 for R* or unknown. */
int cap_dr_length(int drp);
/* "R36", "R*" or "R#". */
void cap_register_name(int r, char out[8]);
/* A number as the assembler writes hex: 0FF82H, 3DH. */
void cap_hex(unsigned value, int digits, char *out, size_t size);

#endif
