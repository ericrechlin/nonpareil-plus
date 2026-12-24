/* SPDX-License-Identifier: GPL-2.0-or-later */
/* The HP-75C's Internal Debugger (src/proc_capricorn.c, src/dis_capricorn.c,
 * native/debug_view.c). Needs the ROMs (roms/hp75) beside the prepared face;
 * skips (77) without them.
 *
 *   np-hp75-debug-test calculators/75c-adaptive/75c.kml
 *
 * 1. Watched or not, the core runs the same instructions: one machine runs a
 *    slice per cycle, the other (with the debugger's record open) spreads
 *    each slice over its cycles, one instruction per cycle. Keys typed while
 *    the HP-75 waits for them, at the same cycles: the CPU, the RAM and the
 *    LCD must match byte for byte, at rest and between two slices of a
 *    running program. (A key that comes while a slice is still running is
 *    taken at the next slice either way, but a watched slice may still be
 *    running when the unwatched one is over: then the two can take it one
 *    slice apart, as a key pressed a few milliseconds sooner or later.)
 * 2. The symbols come from the ROMs' own tables, and a typed BASIC program's
 *    bytes in RAM hold exactly those tokens (FOR, DISP, SQR, NEXT).
 * 3. A breakpoint at a keyword's runtime routine (DISP.) stops there when
 *    DISP runs, before its first instruction.
 * 4. Step Into, from there, through the routine: each instruction changes
 *    the registers and memory as the HP-83/85 Assembler ROM manual says
 *    (its listing row predicts the PC, the pointers, the loaded or stored
 *    bytes, the stacks); Step Over a JSB comes back past it with SP as it
 *    was; Step Out returns to DISP.'s caller.
 * 6. Write watches stop after the instruction that writes a watched RAM
 *    byte or changes a watched register.
 * 5. The views the frontends show (np_debug_report_text): the listing at the
 *    PC with HP's rows and names, the real registers, memory as bytes with
 *    a name's Go To, the R6 stack, and writes only into RAM. */
#include "app.h"
#include "proc_capricorn.h"
#include "debug_record.h"
#include "elapsed_time_us.h"
#include "debug_view.h"
#include "debug_capricorn.h"
#include "trace.h"
#include <unistd.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

static int failures;
#define CHECK(c, ...) do { if (!(c)) { fprintf(stderr, "FAIL %s:%d: ", __FILE__, __LINE__); \
  fprintf(stderr, __VA_ARGS__); fputc('\n', stderr); failures++; } } while (0)

/* 100,000 cycles a second (ncd/75c: 800 kHz / 8) */
#define CPS 100000

static void run2(np_app *a, np_app *b, double seconds) {
  unsigned cycles = (unsigned)(seconds * CPS);
  sim_advance(a->sim, cycles);
  sim_advance(b->sim, cycles);
}
static bool waiting(np_app *a) {
  hp75_t *m = capricorn_machine(a->sim);
  return m->light_sleep && !hp75_key_pending(m);
}
/* until both wait for a key (at most max seconds) */
static void settle2(np_app *a, np_app *b, double max) {
  for (double t = 0; t < max && !(waiting(a) && waiting(b)); t += 0.01)
    run2(a, b, 0.01);
}
static void key2(np_app *a, np_app *b, int k) {
  settle2(a, b, 5);
  np_key(a, k, true); np_key(b, k, true);
  np_key(a, k, false); np_key(b, k, false);
}
static void type2(np_app *a, np_app *b, const char *s) {
  for (; *s; s++)
    key2(a, b, *s == '\n' ? 13 : (unsigned char)*s);
  settle2(a, b, 5);
}
/* to the end of the slice running now (the next cycle starts one) */
static void slice_end2(np_app *a, np_app *b) {
  capricorn_reg_t *x = capricorn_reg(a->sim), *y = capricorn_reg(b->sim);
  for (int n = 0; n < 1000 && (x->slice_left || y->slice_left); n++) {
    sim_advance(a->sim, 1);
    sim_advance(b->sim, 1);
  }
  CHECK(!x->slice_left && !y->slice_left && !y->slice_steps, "slices not aligned");
}
static bool same(np_app *a, np_app *b, const char *when) {
  hp75_t *x = capricorn_machine(a->sim), *y = capricorn_machine(b->sim);
  struct { const char *what; const void *p, *q; size_t n; } parts[] = {
    {"registers", x->regCPU.byt, y->regCPU.byt, sizeof x->regCPU.byt},
    {"RAM", x->ram, y->ram, sizeof x->ram},
    {"LCD", x->regLCD, y->regLCD, sizeof x->regLCD},
  };
  bool ok = true;
  for (size_t i = 0; i < sizeof parts / sizeof parts[0]; i++)
    if (memcmp(parts[i].p, parts[i].q, parts[i].n)) {
      size_t at = 0;
      while (((const uint8_t *)parts[i].p)[at] == ((const uint8_t *)parts[i].q)[at]) at++;
      CHECK(false, "%s: %s differ first at byte %zu", when, parts[i].what, at);
      ok = false;
    }
  CHECK(x->regARP == y->regARP && x->regDRP == y->regDRP && x->regE == y->regE &&
        x->regFlags == y->regFlags && x->regROMslt == y->regROMslt,
        "%s: ARP/DRP/E/flags/slot differ", when);
  CHECK(x->instructions == y->instructions, "%s: %llu instructions, %llu watched", when,
        (unsigned long long)x->instructions, (unsigned long long)y->instructions);
  CHECK(x->light_sleep == y->light_sleep && x->deep_sleep == y->deep_sleep, "%s: sleep differs", when);
  printf("%s: %s (%llu instructions, PC %04X)\n", when, ok ? "same" : "DIFFERENT",
         (unsigned long long)x->instructions, x->regCPU.reg.pc);
  return ok;
}

static void check_equivalence(const char *kml) {
  np_app *a = np_open(kml), *b = np_open(kml);
  CHECK(a && b, "cannot open twice");
  if (!a || !b) return;
  sim_record_open(b->sim);  /* the debugger's view: spread slices */
  run2(a, b, 3);
  same(a, b, "boot");
  type2(a, b, "12092026120000\n");
  same(a, b, "clock set");
  key2(a, b, 0x1004);  /* F4: EDIT */
  type2(a, b, "10 FOR I=1 TO 40\n20 DISP I;SQR(I)\n30 NEXT I\n");
  same(a, b, "program typed");
  for (const char *s = "RUN\n"; *s; s++)
    key2(a, b, *s == '\n' ? 13 : *s);
  run2(a, b, 0.37);
  slice_end2(a, b);
  CHECK(!waiting(a), "the program is not running");
  same(a, b, "mid-RUN");
  sim_advance(a->sim, 1);
  sim_advance(b->sim, 1);
  CHECK(!capricorn_reg(a->sim)->slice_steps && capricorn_reg(b->sim)->slice_steps == 499,
        "slices: %u and %u steps to run", capricorn_reg(a->sim)->slice_steps,
        capricorn_reg(b->sim)->slice_steps);
  slice_end2(a, b);
  run2(a, b, 1.234);
  slice_end2(a, b);
  same(a, b, "mid-RUN later");
  settle2(a, b, 30);
  same(a, b, "after RUN");
  /* the host's time for ten seconds of a busy HP-75, watched and not */
  type2(a, b, "10 FOR I=1 TO 9999\n");
  for (const char *s = "RUN\n"; *s; s++)
    key2(a, b, *s == '\n' ? 13 : *s);
  uint64_t t0 = get_elapsed_time_us();
  sim_advance(a->sim, 10 * CPS);
  uint64_t t1 = get_elapsed_time_us();
  sim_advance(b->sim, 10 * CPS);
  uint64_t t2 = get_elapsed_time_us();
  CHECK(!waiting(a) && !waiting(b), "not busy");
  printf("10 s of RUN: %.1f ms unwatched, %.1f ms watched\n", (t1 - t0) / 1e3, (t2 - t1) / 1e3);
  np_close(a);
  np_close(b);
}

/* ---- one machine, the debugger's view ---- */
static np_app *app;
static hp75_t *mach(void) { return capricorn_machine(app->sim); }
static bool idle(void) { return mach()->light_sleep && !hp75_key_pending(mach()); }
static void settle(double max) {
  for (double t = 0; t < max && !idle() && sim_running(app->sim); t += 0.01)
    sim_advance(app->sim, CPS / 100);
}
static void type(const char *s) {
  for (; *s; s++) {
    settle(5);
    int k = *s == '\n' ? 13 : (unsigned char)*s;
    np_key(app, k, true);
    np_key(app, k, false);
  }
  settle(5);
}
static uint16_t word(uint16_t a) { return hp75_peek(mach(), a) | hp75_peek(mach(), (uint16_t)(a + 1)) << 8; }

static void check_program_bytes(void) {
  hp75_t *m = mach();
  printf("%d symbols\n", hp75_symbol_count(m));
  uint16_t at;
  int slot;
  CHECK(hp75_symbol_find(m, "DISP", &at, &slot) && at == 0xE38A && slot == -1, "DISP. at %04X", at);
  CHECK(hp75_symbol_find(m, "ALARM.", &at, &slot) && at == 0x7430 && slot == 0x46, "ALARM.");
  CHECK(hp75_symbol_find(m, "TIME$", &at, &slot) && at == 0x7C6D && slot == 0x4E, "TIME$.");
  /* the attribute byte before each statement's routine (NOMAS: 241 octal) */
  static const char *const statements[] = {"RUN", "DISP", "BEEP", "LIST", "EDIT", "PRINT"};
  for (unsigned i = 0; i < sizeof statements / sizeof *statements; i++)
    CHECK(hp75_symbol_find(m, statements[i], &at, &slot) && hp75_peek(m, (uint16_t)(at - 1)) == 0xA1,
          "%s.: no statement attribute before %04X", statements[i], at);
  CHECK(hp75_symbol_find(m, "SQR", &at, &slot) && hp75_peek(m, (uint16_t)(at - 1)) == 0x2D, "SQR.");
  type("10 FOR I=1 TO 3\n20 DISP I;SQR(I)\n30 NEXT I\n");
  /* the edit file (EDFILE): a header, then lines of BCD number, length, tokens */
  uint16_t file = word(0x8245), line = file;
  while (line < file + 32 && word(line) != 0x0010) line++;
  struct { unsigned number; const char *keywords[3]; } want[] = {
    {0x10, {"FOR", "TO", NULL}}, {0x20, {"DISP", "SQR", NULL}}, {0x30, {"NEXT", NULL}}};
  for (unsigned i = 0; i < 3; i++) {
    unsigned number = word(line), length = hp75_peek(m, (uint16_t)(line + 2));
    CHECK(number == want[i].number, "line at %04X is %X", line, number);
    char dump[128] = "", seen[160] = "";
    for (unsigned b = 0; b < length; b++) {
      uint8_t t = hp75_peek(m, (uint16_t)(line + 3 + b));
      char k[24];
      sprintf(dump + strlen(dump), " %02X", t);
      if (hp75_keyword(m, t, k, sizeof k) && t >= 0x56 && *k) /* statements and functions */
        snprintf(seen + strlen(seen), sizeof seen - strlen(seen), "[%s]", k);
    }
    printf("%04X line %X:%s  %s\n", line, number, dump, seen);
    for (const char *const *k = want[i].keywords; *k; k++) {
      char tag[24];
      snprintf(tag, sizeof tag, "[%s]", *k);
      CHECK(strstr(seen, tag), "line %X has no %s token", number, *k);
    }
    CHECK(hp75_peek(m, (uint16_t)(line + 2 + length)) == 0x0E, "line %X does not end with 0E", number);
    line = (uint16_t)(line + 3 + length);
  }
}

/* the listing row at the PC, with the live pointers */
static cap_dis_row row_at_pc(void) {
  cap_dis_state st;
  cap_dis_row r;
  capricorn_debug_state(app->sim, &st);
  capricorn_debug_row(app->sim, mach()->regCPU.reg.pc, &st, &r);
  return r;
}

/* the pointers a row sets: its ARP and DRP bytes */
static void row_pointers(const cap_dis_row *r, int *arp, int *drp) {
  hp75_t *m = mach();
  *arp = m->regARP;
  *drp = m->regDRP;
  if (r->length == 1 && r->bytes[0] < 0x80) {  /* ARP or DRP on its own */
    if (r->bytes[0] < 0x40) *arp = r->bytes[0];
    else *drp = r->bytes[0] - 0x40;
    return;
  }
  for (int i = 0; i < r->length - 1 && i < 2 && r->bytes[i] < 0x80 && r->flow != CAP_FLOW_DATA; i++) {
    if (r->bytes[i] < 0x40) *arp = r->bytes[i];
    else *drp = r->bytes[i] - 0x40;
  }
}

static unsigned checked[8];
enum { C_PC, C_POINTERS, C_LOAD, C_STORE, C_PUSH, C_POP, C_CALL, C_RETURN };

/* One Step Into, checked against what the instruction must do. */
static bool step_checked(void) {
  hp75_t *m = mach();
  capricorn_reg_t *cr = capricorn_reg(app->sim);
  cap_dis_row r = row_at_pc();
  bool mid_slice = cr->slice_steps > 0;  /* no interrupt can come before it */
  int arp, drp;
  row_pointers(&r, &arp, &drp);
  int ar = arp == 1 ? m->regCPU.byt[0] & 63 : arp, dr = drp == 1 ? m->regCPU.byt[0] & 63 : drp;
  uint8_t op = r.bytes[r.length - 1];
  for (int i = 0; i < r.length; i++)
    if (r.bytes[i] >= 0x80) { op = r.bytes[i]; break; }
  int n = (op & 1) ? cap_dr_length(dr) : 1;
  union hp75_regcapr before = m->regCPU;
  uint16_t pc = m->regCPU.reg.pc, sp = m->regCPU.reg.sp;
  uint16_t arval = (uint16_t)(before.byt[ar] | before.byt[(ar + 1) & 63] << 8);
  uint8_t mem[16];
  uint16_t lit = r.length >= 3 ? (uint16_t)(r.bytes[r.length - 2] | r.bytes[r.length - 1] << 8) : 0;
  if ((op & 0xfc) == 0xb0) for (int i = 0; i < 8; i++) mem[i] = hp75_peek(m, (uint16_t)(lit + i));
  if (!np_debug_action(app, false, NP_DB_INTO, 0, -1)) {
    CHECK(false, "Step Into refused at %04X", pc);
    return false;
  }
  if (!mid_slice || m->light_sleep) return true;
  char where[160];
  snprintf(where, sizeof where, "%04X %s", pc, r.text);
  uint16_t npc = m->regCPU.reg.pc;
  /* the PC */
  if (r.flow == CAP_FLOW_NONE) {
    CHECK(npc == (uint16_t)(pc + r.length), "%s: PC %04X", where, npc);
    checked[C_PC]++;
  } else if (r.flow == CAP_FLOW_JUMP || r.flow == CAP_FLOW_BRANCH) {
    bool z = m->regFlags & 4, cy = m->regFlags & 8;
    bool taken = npc == r.target;
    CHECK(taken || (r.flow == CAP_FLOW_BRANCH && npc == (uint16_t)(pc + r.length)), "%s: PC %04X", where, npc);
    if (op == 0xf7 || op == 0xf6) CHECK(taken == ((op == 0xf7) == z), "%s: Z %d", where, z);
    if (op == 0xfb || op == 0xfa) CHECK(taken == ((op == 0xfb) == cy), "%s: CY %d", where, cy);
    checked[C_PC]++;
  } else if (r.flow == CAP_FLOW_CALL) {
    uint16_t ret = (uint16_t)(pc + r.length);
    CHECK(m->regCPU.reg.sp == (uint16_t)(sp + 2) && word(sp) == ret, "%s: SP %04X, return %04X",
          where, m->regCPU.reg.sp, word(sp));
    if (r.has_target) CHECK(npc == r.target, "%s: PC %04X", where, npc);
    checked[C_CALL]++;
  } else if (r.flow == CAP_FLOW_RETURN) {
    CHECK(m->regCPU.reg.sp == (uint16_t)(sp - 2) && npc == word((uint16_t)(sp - 2)), "%s: SP %04X PC %04X",
          where, m->regCPU.reg.sp, npc);
    checked[C_RETURN]++;
  }
  /* the pointers (PAD takes them back from the R6 stack: ARP, then DRP) */
  if (op == 0x9f) {
    CHECK(m->regARP == (hp75_peek(m, (uint16_t)(sp - 3)) & 63) && m->regDRP == (hp75_peek(m, (uint16_t)(sp - 2)) & 63),
          "%s: ARP %o DRP %o", where, m->regARP, m->regDRP);
    checked[C_POINTERS]++;
  } else if (r.flow != CAP_FLOW_DATA) {
    CHECK(m->regARP == arp && m->regDRP == drp, "%s: ARP %o DRP %o", where, m->regARP, m->regDRP);
    checked[C_POINTERS]++;
  }
  if (!n || dr < 8 || ar < 8) return true;  /* R0-R7 are the CPU's own: the PC and SP checks cover them */
  /* the data */
  if (op == 0xa8 || op == 0xa9) {  /* LDB/LDM literal immediate */
    CHECK(!memcmp(m->regCPU.byt + dr, r.bytes + r.length - n, (size_t)n), "%s: DR", where);
    checked[C_LOAD]++;
  } else if ((op & 0xfe) == 0xb0) {  /* LDBD/LDMD literal direct */
    CHECK(!memcmp(m->regCPU.byt + dr, mem, (size_t)n), "%s: DR", where);
    checked[C_LOAD]++;
  } else if ((op & 0xfe) == 0xb2) {  /* STBD/STMD literal direct */
    for (int i = 0; i < n; i++)
      CHECK(hp75_peek(m, (uint16_t)(lit + i)) == before.byt[dr + i], "%s: byte %d", where, i);
    checked[C_STORE]++;
  } else if ((op & 0xfe) == 0xa0) {  /* LDB/LDM register immediate */
    CHECK(!memcmp(m->regCPU.byt + dr, before.byt + ar, (size_t)n), "%s: DR", where);
    checked[C_LOAD]++;
  } else if ((op & 0xfe) == 0xe4) {  /* PUBD/PUMD DR,+AR */
    uint16_t nar = (uint16_t)(m->regCPU.byt[ar] | m->regCPU.byt[(ar + 1) & 63] << 8);
    CHECK(nar == (uint16_t)(arval + n), "%s: AR %04X", where, nar);
    for (int i = 0; i < n; i++)
      CHECK(hp75_peek(m, (uint16_t)(arval + i)) == before.byt[dr + i], "%s: pushed byte %d", where, i);
    checked[C_PUSH]++;
  } else if ((op & 0xfe) == 0xe2) {  /* POBD/POMD DR,-AR */
    uint16_t nar = (uint16_t)(m->regCPU.byt[ar] | m->regCPU.byt[(ar + 1) & 63] << 8);
    CHECK(nar == (uint16_t)(arval - n), "%s: AR %04X", where, nar);
    for (int i = 0; i < n; i++)
      CHECK(m->regCPU.byt[dr + i] == hp75_peek(m, (uint16_t)(nar + i)), "%s: popped byte %d", where, i);
    checked[C_POP]++;
  }
  return true;
}

static bool stopped(double max) {
  for (double t = 0; t < max && sim_running(app->sim); t += 0.001)
    sim_advance(app->sim, CPS / 1000);
  return !sim_running(app->sim);
}

static char *report(int kind, unsigned scope) {
  char *t = np_debug_report_text(app, false, kind, scope, -1, true);
  CHECK(t, "report %d", kind);
  return t ? t : calloc(1, 1);
}

/* at the breakpoint at DISP. */
static void check_views(uint16_t disp) {
  hp75_t *m = mach();
  char *rows = report(NP_DB_ROWS, 0);
  printf("listing at the PC:\n%.*s", 700, rows);
  char want[64];
  snprintf(want, sizeof want, "%u\tE38A\tLDB R40,=01H DISP.\t60 A8 01\t1", disp);
  CHECK(!strncmp(rows, want, strlen(want)), "first row: %.60s", rows);
  free(rows);
  char *regs = np_debug_report_text(app, false, NP_DB_REGISTERS, 0, -1, false);
  CHECK(regs, "registers report");
  if (!regs) return;
  printf("%s", regs);
  CHECK(strstr(regs, "\tPC (R4)\tE38A  DISP.\n") && strstr(regs, "\tSP (R6)\t800C\n") &&
        strstr(regs, "\tR00\t") && strstr(regs, "\tR40\t") && strstr(regs, "\tFlags\t") &&
        strstr(regs, "\tInterrupts\t"), "registers");
  /* The flags as the byte and the names of those set */
  char flags[64] = "", *f = strstr(regs, "\tFlags\t");
  if (f) sscanf(f + 7, "%63[^\n]", flags);
  char expect[64];
  int e = snprintf(expect, sizeof expect, "%02X", m->regFlags);
  static const char *const names[8] = {"LSB", "RDZ", "Z", "CY", "DCM", "OVF", "LDZ", "MSB"};
  for (int bit = 7; bit >= 0; bit--)
    if ((m->regFlags >> bit) & 1)
      e += snprintf(expect + e, sizeof expect - (size_t)e, "%s%s", e == 2 ? "  " : " ", names[bit]);
  CHECK(!strcmp(flags, expect) && !strchr(flags, '='), "Flags row [%s], want [%s]", flags, expect);
  free(regs);
  unsigned at;
  CHECK(np_debug_resolve(app, "edfile", &at) && at == 0x8245, "Go To EDFILE");
  CHECK(np_debug_resolve(app, "DISP", &at) && at == disp, "Go To DISP");
  CHECK(np_debug_resolve(app, "82A2H", &at) && at == 0x82A2, "Go To 82A2H");
  CHECK(!np_debug_resolve(app, "NOSUCH", &at), "Go To an unknown name");
  uint16_t file = word(0x8245);
  char *mem = report(NP_DB_MEMORY, file);
  printf("memory at EDFILE (%04X):\n%.*s", file, 4 * 75, mem);
  char row[96];
  snprintf(row, sizeof row, "%04X ", file & 0xfff0);
  CHECK(!strncmp(mem, row, strlen(row)), "memory starts %.20s", mem);
  free(mem);
  mem = report(NP_DB_MEMORY, 0xff00);
  CHECK(strstr(mem, "I/O, not read here: global interrupt"), "I/O page: %.60s", mem);
  free(mem);
  mem = report(NP_DB_MEMORY, 0xC000);
  CHECK(m->ram_module || strstr(mem, "(nothing here)"), "no 8K module: %.70s", mem);
  free(mem);
  char *ret = report(NP_DB_RETURNS, 0);
  printf("%.*s", 120, ret);
  snprintf(row, sizeof row, "800A  %04X", word(0x800A));
  CHECK(strstr(ret, row), "R6 stack");
  free(ret);
  /* writes: RAM only, and only while stopped */
  uint8_t keep = hp75_peek(m, 0x8800);
  CHECK(np_debug_write_ram(app, 0x8800, "5A A5") && hp75_peek(m, 0x8800) == 0x5A &&
        hp75_peek(m, 0x8801) == 0xA5, "write RAM");
  hp75_poke(m, 0x8800, keep);
  CHECK(!np_debug_write_ram(app, 0xE38A, "00"), "wrote ROM");
  CHECK(!np_debug_write_ram(app, 0xFF00, "00"), "wrote I/O");
  CHECK(m->ram_module || !np_debug_write_ram(app, 0xC000, "00"), "wrote missing RAM");
  CHECK(!np_debug_write_ram(app, 0x8800, "1FF"), "wrote a non-byte");
}

static void check_breakpoint_and_steps(void) {
  hp75_t *m = mach();
  uint16_t disp;
  int slot;
  CHECK(hp75_symbol_find(m, "DISP.", &disp, &slot), "no DISP.");
  sim_record_open(app->sim);
  sim_set_breakpoint(app->sim, disp);
  sim_breakpoints_enable(app->sim, true);
  for (const char *s = "DISP 7*6\n"; *s; s++) {
    settle(5);
    np_key(app, *s == '\n' ? 13 : *s, true);
    np_key(app, *s == '\n' ? 13 : *s, false);
  }
  CHECK(stopped(5), "no stop at DISP.");
  addr_t pc = 0;
  CHECK(sim_current_pc(app->sim, &pc) && pc == disp, "stopped at %04X, not DISP. (%04X)", pc, disp);
  CHECK(sim_breakpoint_matches_current(app->sim), "not at the breakpoint");
  cap_dis_row first = row_at_pc();
  printf("break at %04X %s (SP %04X)\n", pc, first.text, m->regCPU.reg.sp);
  check_views(disp);
  sim_clear_breakpoint(app->sim, disp);
  /* DISP. returns to the interpreter: where to, the R6 stack says */
  uint16_t sp0 = m->regCPU.reg.sp, caller = word((uint16_t)(sp0 - 2));
  /* Step Into: through DISP. and what it calls; Step Over the first JSB seen */
  bool over = false;
  for (int i = 0; i < 400; i++) {
    cap_dis_row r = row_at_pc();
    uint16_t at = m->regCPU.reg.pc, sp = m->regCPU.reg.sp;
    if (!over && r.flow == CAP_FLOW_CALL && capricorn_reg(app->sim)->slice_steps > 0 && sp == sp0) {
      over = true;
      CHECK(np_debug_action(app, false, NP_DB_OVER, 0, -1), "Step Over refused");
      CHECK(stopped(5), "Step Over did not come back");
      printf("Step Over %04X %s: back at %04X, SP %04X (was %04X)\n", at, r.text, m->regCPU.reg.pc,
             m->regCPU.reg.sp, sp);
      CHECK(m->regCPU.reg.pc == r.next && m->regCPU.reg.sp == sp, "Step Over ended at %04X SP %04X",
            m->regCPU.reg.pc, m->regCPU.reg.sp);
      continue;
    }
    if (!step_checked()) break;
  }
  printf("Step Into checked: %u PC, %u pointers, %u loads, %u stores, %u pushes, %u pops, %u calls, %u returns\n",
         checked[C_PC], checked[C_POINTERS], checked[C_LOAD], checked[C_STORE], checked[C_PUSH], checked[C_POP],
         checked[C_CALL], checked[C_RETURN]);
  CHECK(over, "no JSB to step over");
  CHECK(checked[C_PC] > 100 && checked[C_LOAD] && checked[C_CALL] && checked[C_RETURN], "too few steps checked");
  /* Step Out of whatever routine is running now, until DISP.'s frame is left */
  for (int i = 0; i < 20 && m->regCPU.reg.sp >= sp0; i++) {
    uint16_t sp = m->regCPU.reg.sp;
    CHECK(np_debug_action(app, false, NP_DB_OUT, 0, -1), "Step Out refused");
    CHECK(stopped(5), "Step Out did not stop");
    CHECK(m->regCPU.reg.sp < sp, "Step Out: SP %04X, was %04X", m->regCPU.reg.sp, sp);
  }
  printf("Step Out: at %04X, SP %04X; DISP. was called from %04X\n", m->regCPU.reg.pc, m->regCPU.reg.sp, caller);
  CHECK(m->regCPU.reg.sp == (uint16_t)(sp0 - 2) && m->regCPU.reg.pc == caller, "Step Out did not reach the caller");
  /* and on: DISP shows 42 */
  CHECK(np_debug_action(app, false, NP_DB_RUN, 0, -1), "Run refused");
  settle(5);
  hp75_display_t d;
  capricorn_display(app->sim, &d);
  printf("LCD [%.32s]\n", d.lcd);
  CHECK(strstr(d.lcd, "42"), "DISP 7*6 shows no 42");
}

/* Write watches: a store into a watched RAM range, or a change of a watched
   register, stops the run after the instruction that made it. */
static void check_watches(void) {
  hp75_t *m = mach();
  char msg[160], list[160];
  CHECK(!np_debug_watch(app, "E380", msg, sizeof msg), "watched ROM");
  printf("watch E380: %s\n", msg);
  CHECK(!np_debug_watch(app, "FF00+2", msg, sizeof msg), "watched I/O");
  CHECK(!np_debug_watch(app, "8245+0", msg, sizeof msg), "watched no bytes");
  CHECK(np_debug_watch(app, "82CE+2", msg, sizeof msg), "watch 82CE+2: %s", msg);
  printf("%s\n", msg);
  CHECK(np_debug_watch(app, "EDFILE-8246", msg, sizeof msg), "watch EDFILE-8246: %s", msg);
  np_debug_watch_list(app, list, sizeof list);
  printf("watches: %s\n", list);
  CHECK(!strcmp(list, "82CE-82CF, 8245-8246"), "watch list %s", list);
  /* EDFILE changes as the line is entered: watch only DISP.'s 82CE */
  np_debug_watch_clear(app);
  CHECK(np_debug_watch(app, "82CE+2", msg, sizeof msg), "watch 82CE+2 again");
  sim_breakpoints_enable(app->sim, true);
  for (const char *s = "DISP 7*6\n"; *s; s++) {
    settle(5);
    np_key(app, *s == '\n' ? 13 : *s, true);
    np_key(app, *s == '\n' ? 13 : *s, false);
  }
  CHECK(stopped(5), "no stop on the write to 82CE");
  char *state = np_debug_report_text(app, false, NP_DB_STATE, 0, -1, true);
  printf("memory watch: PC %04X; state %s\n", m->regCPU.reg.pc, state ? state : "");
  CHECK(state && strstr(state, "Wrote D5 to 82CE, by the instruction at E3A3"), "reason");
  CHECK(m->regCPU.reg.pc == 0xE3A6, "stopped at %04X, not after STMD at E3A3", m->regCPU.reg.pc);
  free(state);
  /* the next instruction is CLB R50; R50 holds 99 */
  np_debug_watch_clear(app);
  CHECK(np_debug_watch(app, "R50-R50", msg, sizeof msg), "watch R50: %s", msg);
  CHECK(np_debug_watch(app, "r52", msg, sizeof msg) && !strcmp(msg, "Watching writes to R52-R57"), "R52: %s", msg);
  np_debug_watch_list(app, list, sizeof list);
  CHECK(!strcmp(list, "R50, R52-R57"), "register watch list %s", list);
  np_debug_watch_clear(app);
  /* R50 alone (R50 names the section R50-R57, as DRP takes it) */
  CHECK(np_debug_watch(app, "R50", msg, sizeof msg) && !strcmp(msg, "Watching writes to R50-R57"), "R50: %s", msg);
  np_debug_watch_clear(app);
  CHECK(np_debug_watch(app, "R50-R50", msg, sizeof msg), "R50-R50: %s", msg);
  /* CLB R50 changes it unless it is 00 already; then ICB R50 (E3AB) does */
  bool clb = m->regCPU.byt[050] != 0;
  CHECK(np_debug_action(app, false, NP_DB_RUN, 0, -1), "Run refused");
  CHECK(stopped(5), "no stop on R50");
  state = np_debug_report_text(app, false, NP_DB_STATE, 0, -1, true);
  printf("register watch: PC %04X; state %s\n", m->regCPU.reg.pc, state ? state : "");
  CHECK(state && strstr(state, clb ? "Changed R50 to 00, by the instruction at E3A6" :
                                     "Changed R50 to 01, by the instruction at E3AB"), "register reason");
  CHECK(m->regCPU.reg.pc == (clb ? 0xE3A8 : 0xE3AC), "stopped at %04X", m->regCPU.reg.pc);
  free(state);
  np_debug_watch_clear(app);
  np_debug_watch_list(app, list, sizeof list);
  CHECK(!strcmp(list, "none"), "cleared: %s", list);
  CHECK(np_debug_action(app, false, NP_DB_RUN, 0, -1), "Run refused");
  settle(5);
  hp75_display_t d;
  capricorn_display(app->sim, &d);
  CHECK(strstr(d.lcd, "42"), "after the watches, no 42: [%.32s]", d.lcd);
}

/* The instruction trace writes the listing's rows, once each. */
static void check_trace(void) {
  char path[] = "/tmp/np-hp75-trace-XXXXXX";
  int fd = mkstemp(path);
  CHECK(fd >= 0, "mkstemp");
  if (fd < 0) return;
  close(fd);
  CHECK(np_trace_start_filtered(app, path, false, NP_TRACE_LABELS, 1u << 20, SIM_BP_ANY_BANK, 0xE38A, 0xE3B6),
        "trace refused");
  for (const char *s = "DISP 7*6\n"; *s; s++) {
    settle(5);
    np_key(app, *s == '\n' ? 13 : *s, true);
    np_key(app, *s == '\n' ? 13 : *s, false);
  }
  settle(5);
  np_trace_stop(app);
  FILE *f = fopen(path, "r");
  char line[512], text[8192] = "";
  size_t n = 0;
  while (f && fgets(line, sizeof line, f) && n + strlen(line) < sizeof text)
    if (line[0] != '#') {
      /* drop the cycle count */
      const char *p = strchr(line, ' ');
      n += (size_t)snprintf(text + n, sizeof text - n, "%s", p ? p + 1 : line);
    }
  if (f) fclose(f);
  unlink(path);
  printf("trace of DISP.:\n%s", text);
  CHECK(!strncmp(text, "E38A 60 A8 01 ", 14) && strstr(text, " LDB R40,=01H\t;DISP.\n"), "first trace row");
  CHECK(strstr(text, "E38D 6A A9 D5 82 CA 82 CB 82 LDM R52,=0D5H,82H,0CAH,82H,0CBH,82H\n"), "LDM row");
  CHECK(!strstr(text, "E38B ") && !strstr(text, "E38E "), "a folded byte traced alone");
  CHECK(strstr(text, "E3B3 CE 38 5E"), "the JSB row");
}

int main(int argc, char **argv) {
  if (argc < 2) return 2;
  setvbuf(stdout, NULL, _IONBF, 0);
  np_app *a = np_open(argv[1]);
  if (!a) { fprintf(stderr, "Cannot open %s: %s\n", argv[1], np_open_error()); return 1; }
  capricorn_reg_t *r = capricorn_reg(a->sim);
  bool roms = r && r->rom_ok;
  np_close(a);
  if (!roms) { printf("no HP-75 ROMs: skipped\n"); return 77; }
  check_equivalence(argv[1]);
  app = np_open(argv[1]);
  sim_advance(app->sim, 3 * CPS);
  type("12092026120000\n");
  np_key(app, 0x1004, true);  /* F4: EDIT */
  np_key(app, 0x1004, false);
  settle(5);
  check_program_bytes();
  check_breakpoint_and_steps();
  check_watches();
  check_trace();
  np_close(app);
  printf(failures ? "%d failure(s)\n" : "OK\n", failures);
  return failures ? 1 : 0;
}
