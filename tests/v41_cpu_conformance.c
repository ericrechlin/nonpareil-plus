/* SPDX-License-Identifier: GPL-3.0-only */
/* Nut CPU conformance with the CPU fixes in V41 releases 9I-9O.
 * Hand-assembled MCODE runs from a writable QROM page (page C, bank 1) and is
 * single-stepped headlessly. Expected values follow V41 R9O's HP41Kernel.cpp
 * semantics as documented in doc/native/v41-cpu-conformance.md, where every
 * adopted and every deliberately not adopted V41 behaviour is recorded.
 *
 *   np-v41-cpu-conformance-test <41xx.kml>
 */
#include "app.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

static np_app *a;
static int failures;
#define CHECK(c)                                                               \
  do {                                                                         \
    if (!(c)) {                                                                \
      fprintf(stderr, "FAIL %d: %s\n", __LINE__, #c);                          \
      failures++;                                                              \
      return;                                                                  \
    }                                                                          \
  } while (0)
#define REQUIRE(c)                                                             \
  do {                                                                         \
    if (!(c)) {                                                                \
      fprintf(stderr, "SETUP FAIL %d: %s\n", __LINE__, #c);                    \
      exit(1);                                                                 \
    }                                                                          \
  } while (0)

enum { PAGE = 0xC, BASE = 0xC000 };
static chip_t *cpu;

static uint64_t get(const char *name, int index) {
  int r = sim_find_register(a->sim, cpu, (char *)name);
  uint64_t v = 0;
  REQUIRE(r >= 0);
  REQUIRE(sim_read_register(a->sim, cpu, r, index, &v));
  return v;
}
static void set(const char *name, int index, uint64_t v) {
  int r = sim_find_register(a->sim, cpu, (char *)name);
  REQUIRE(r >= 0);
  REQUIRE(sim_write_register(a->sim, cpu, r, index, &v));
}
/* Writes a program at BASE, clears the rest of the test page, and resets the
 * CPU to a known state: awake, PC=BASE, HEX mode, carry clear. */
static void load(const uint16_t *words, unsigned n) {
  for (unsigned i = 0; i < 0x40; i++) {
    rom_word_t w = i < n ? words[i] : 0;
    REQUIRE(sim_write_rom(a->sim, 0, BASE + i, &w));
  }
  set("awake", 0, 1);
  set("inst_state", 0, 0);
  set("pc", 0, BASE);
  set("decimal", 0, 0);
  set("carry", 0, 0);
}
static void step(void) { sim_single_inst(a->sim); }

/* Class 2 arithmetic: ooooo fff 10 */
static uint16_t arith(unsigned op, unsigned field) {
  return (uint16_t)((op << 5) | (field << 2) | 2);
}
enum { F_X = 1, F_W = 3, F_XS = 5, F_S = 7 };

/* ---- 9L: DEC-mode subtraction with a hex nibble result ----------------- */
struct sub_case {
  const char *name;
  unsigned op, field;
  uint64_t a, b, c;
  const char *dest; /* "a", "c" or NULL for a test */
  uint64_t expect;
  unsigned carry;
};
static void dec_sub(const struct sub_case *t) {
  uint16_t prog[] = {arith(t->op, t->field)};
  load(prog, 1);
  set("decimal", 0, 1);
  set("a", 0, t->a);
  set("b", 0, t->b);
  set("c", 0, t->c);
  step();
  uint64_t got = t->dest ? get(t->dest, 0) : 0;
  unsigned carry = (unsigned)get("carry", 0);
  fprintf(stderr, "  %-34s %s=%014llx carry=%u (expect %014llx/%u)\n", t->name,
          t->dest ? t->dest : "-", (unsigned long long)got, carry,
          (unsigned long long)t->expect, t->carry);
  CHECK(!t->dest || got == t->expect);
  CHECK(carry == t->carry);
}
static void test_dec_subtract(void) {
  /* V41 R9O Subtractor(): r = n1-n2-borrow; r<0 -> r+10, borrow;
     otherwise if r>=10 -> r-6 and BASECY, which is OR-ed into the final carry
     for the field's last nibble only. Ordinary BCD vectors are unchanged. */
  static const struct sub_case cases[] = {
    {"A=A-B W, BCD 5-7 (unchanged)", 0x0c, F_W, 0x5, 0x7, 0, "a", 0x99999999999998ULL, 1},
    {"A=A-B W, hex low nibble A-0", 0x0c, F_W, 0xA, 0, 0, "a", 0x4, 0},
    {"A=A-B XS, hex last nibble C-0", 0x0c, F_XS, 0xC00, 0, 0, "a", 0x600, 1},
    {"A=A-1 W, hex low nibble B-1", 0x0d, F_W, 0xB, 0, 0, "a", 0x4, 0},
    {"A=A-C X, hex last nibble F00-100", 0x0e, F_X, 0xF00, 0, 0x100, "a", 0x800, 1},
    {"C=A-C S, hex sign nibble D-1", 0x12, F_S, 0xD0000000000000ULL, 0,
     0x10000000000000ULL, "c", 0x60000000000000ULL, 1},
    {"C=C-1 X, hex last nibble B00-1", 0x13, F_X, 0, 0, 0xB00, "c", 0x499, 1},
    {"?A<C W, hex last nibble B..-0", 0x18, F_W, 0xB0000000000000ULL, 0, 0, NULL, 0, 1},
    {"?A<B W, BCD 3<5 (unchanged)", 0x19, F_W, 0x3, 0x5, 0, NULL, 0, 1},
    {"?A<B W, BCD 5<3 (unchanged)", 0x19, F_W, 0x5, 0x3, 0, NULL, 0, 0},
  };
  for (unsigned i = 0; i < sizeof cases / sizeof *cases; i++)
    dec_sub(&cases[i]);
}

/* ---- Class 1 long jumps (9L, 9O) ----------------------------------------- */
static void long_jump(uint16_t *w, unsigned target, unsigned type) {
  w[0] = (uint16_t)(((target & 0xff) << 2) | 1);
  w[1] = (uint16_t)(((target >> 8) << 2) | type);
}
enum { NCXQ = 0, CXQ = 1, NCGO = 2, CGO = 3 };
static void test_gsub_to_nop(void) {
  /* 9O: GSUBNC/GSUBC to a NOP: the jump is executed and the NOP at the target
     address is then executed as RTN. */
  uint16_t prog[0x20] = {0};
  long_jump(prog, BASE + 0x10, NCXQ); /* target word C010 is 000 */
  prog[2] = 0x2e0;                     /* C002: marker (SETDEC) */
  load(prog, 0x20);
  set("stack", 0, 0x1234);
  step();
  fprintf(stderr, "  GSUBNC->NOP: after call pc=%04llx stack0=%04llx\n",
          (unsigned long long)get("pc", 0), (unsigned long long)get("stack", 0));
  CHECK(get("pc", 0) == BASE + 0x10);
  CHECK(get("stack", 0) == BASE + 2);
  step();
  fprintf(stderr, "  GSUBNC->NOP: after NOP pc=%04llx stack0=%04llx\n",
          (unsigned long long)get("pc", 0), (unsigned long long)get("stack", 0));
  CHECK(get("pc", 0) == BASE + 2);
  CHECK(get("stack", 0) == 0x1234);
  /* GSUBC (taken on carry) behaves the same. */
  long_jump(prog, BASE + 0x10, CXQ);
  load(prog, 0x20);
  set("carry", 0, 1);
  step();
  CHECK(get("pc", 0) == BASE + 0x10);
  step();
  CHECK(get("pc", 0) == BASE + 2);
}
static void test_goto_to_nop(void) {
  /* 9L: a long GOTO (GOLNC/GOLC) to a NOP is an ordinary jump, never RTN. */
  uint16_t prog[0x20] = {0};
  long_jump(prog, BASE + 0x10, NCGO);
  load(prog, 0x20);
  set("stack", 0, 0x1234);
  step();
  CHECK(get("pc", 0) == BASE + 0x10);
  step();
  CHECK(get("pc", 0) == BASE + 0x11);
  CHECK(get("stack", 0) == 0x1234);
  long_jump(prog, BASE + 0x10, CGO);
  load(prog, 0x20);
  set("carry", 0, 1);
  step();
  CHECK(get("pc", 0) == BASE + 0x10);
  step();
  CHECK(get("pc", 0) == BASE + 0x11);
}
static void test_untaken_gsub_then_nop(void) {
  /* Not adopted (see doc): V41 also treats a NOP directly following an
     *untaken* GSUB as RTN. That is an implementation side effect, not the
     documented 9O behaviour, so the NOP stays a NOP here. */
  uint16_t prog[0x20] = {0};
  long_jump(prog, BASE + 0x10, NCXQ);
  load(prog, 0x20); /* C002 is 000 */
  set("carry", 0, 1);
  set("stack", 0, 0x1234);
  step();
  CHECK(get("pc", 0) == BASE + 2);
  step();
  CHECK(get("pc", 0) == BASE + 3);
  CHECK(get("stack", 0) == 0x1234);
}

/* ---- 9O: class 3 relative jump with offset 0 ----------------------------- */
static void test_short_branch_zero(void) {
  /* JNC +0 (0x003) and JC +0 (0x007): a taken jump stays at the same address. */
  uint16_t jnc[] = {0x003}, jc[] = {0x007};
  load(jnc, 1);
  step();
  CHECK(get("pc", 0) == BASE);
  load(jnc, 1);
  set("carry", 0, 1);
  step();
  CHECK(get("pc", 0) == BASE + 1);
  load(jc, 1);
  set("carry", 0, 1);
  step();
  CHECK(get("pc", 0) == BASE);
  load(jc, 1);
  step();
  CHECK(get("pc", 0) == BASE + 1);
}

/* ---- 9I: POWOFF must be followed by NOP to sleep -------------------------- */
static void test_powoff(void) {
  uint16_t sleep_prog[] = {0x060, 0x000};
  load(sleep_prog, 2);
  step();
  fprintf(stderr, "  POWOFF+NOP: awake=%llu pc=%04llx\n",
          (unsigned long long)get("awake", 0), (unsigned long long)get("pc", 0));
  CHECK(get("awake", 0) == 0);
  CHECK(get("pc", 0) == 0);
  /* POWOFF followed by a non-NOP word: V41 consumes the word, does not
     execute it and does not sleep. 0x00e would be A=0 W. */
  uint16_t no_sleep[] = {0x060, arith(0x00, F_W), 0x000};
  load(no_sleep, 3);
  set("a", 0, 0x123);
  step();
  fprintf(stderr, "  POWOFF+A=0: awake=%llu pc=%04llx a=%llx\n",
          (unsigned long long)get("awake", 0), (unsigned long long)get("pc", 0),
          (unsigned long long)get("a", 0));
  CHECK(get("awake", 0) == 1);
  CHECK(get("pc", 0) == BASE + 2);
  CHECK(get("a", 0) == 0x123);
}

/* ---- 9M: reading an absent peripheral returns 0 in C[W] ------------------- */
static void test_absent_peripheral(void) {
  static const unsigned periph[] = {0xFC, 0xFE};
  for (unsigned i = 0; i < 2; i++) {
    /* PFAD=C, DADD=C (RAM 010, absent), C=DATA */
    uint16_t prog[] = {0x3f0, 0x270, 0x038};
    load(prog, 3);
    set("c", 0, periph[i]);
    step();
    CHECK(get("pf_addr", 0) == periph[i]);
    set("c", 0, 0x010);
    step();
    set("c", 0, 0x123456789ABCDULL);
    step();
    fprintf(stderr, "  read PF %02X RAM 010: c=%014llx\n", periph[i],
            (unsigned long long)get("c", 0));
    CHECK(get("c", 0) == 0);
  }
}

int main(int argc, char **argv) {
  if (argc != 2)
    return 2;
  a = np_open(argv[1]);
  REQUIRE(a);
  cpu = sim_get_next_chip(a->sim, NULL);
  bool ram = false;
  if (!sim_get_page_info(a->sim, 0, PAGE, NULL, &ram, NULL))
    REQUIRE(sim_create_page(a->sim, 0, PAGE, true, NULL));
  REQUIRE(sim_get_page_info(a->sim, 0, PAGE, NULL, &ram, NULL) && ram);
  struct {
    const char *name;
    void (*fn)(void);
  } tests[] = {
      {"9L DEC-mode subtract/compare with hex nibbles", test_dec_subtract},
      {"9O GSUBNC/GSUBC to NOP executes NOP as RTN", test_gsub_to_nop},
      {"9L GOLNC/GOLC to NOP is a plain jump", test_goto_to_nop},
      {"(not adopted) NOP after untaken GSUB stays NOP", test_untaken_gsub_then_nop},
      {"9O class 3 offset 0 stays at the same address", test_short_branch_zero},
      {"9I POWOFF sleeps only when followed by NOP", test_powoff},
      {"9M absent peripheral read returns 0", test_absent_peripheral},
  };
  for (unsigned i = 0; i < sizeof tests / sizeof *tests; i++) {
    int before = failures;
    fprintf(stderr, "%s\n", tests[i].name);
    tests[i].fn();
    printf("%s %s\n", failures == before ? "PASS" : "FAIL", tests[i].name);
  }
  np_close(a);
  printf("%d failure(s)\n", failures);
  return failures ? 1 : 0;
}
