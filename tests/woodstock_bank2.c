/* SPDX-License-Identifier: GPL-2.0-or-later
 * The Woodstock ROM bank 2 (arch_variant 64, the reconstructed HP-95C's third
 * bank; doc/native/hp95c-spec.md D28), on a bare ACT:
 *   - "bank toggle" keeps its exact 0 <-> 1 behaviour (bank 2 is not a third
 *     step of it);
 *   - "bank2 on" (01510) and "bank2 off" (01560) overlay bank 2 on the pages
 *     that have it, whichever of banks 0 and 1 the bank bit selects, and leave
 *     the bank bit alone;
 *   - a page without a bank 2 reads as it would with the overlay off;
 *   - on a chip without the variant the same two opcodes are the illegal
 *     opcodes they always were, and the chip has no bank2 register;
 *   - the overlay survives a state save and load (the ROM itself is the
 *     calcdef's: mainframe ROM is not part of a state file);
 *   - a calcdef puts bank 2 on page 1 or above only, and only with the variant.
 */
#include "app.h"
#include "calcdef.h"
#include "state_io.h"
#include "arch.h"
#include "digit_ops.h"
#include "proc_int.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#ifdef _WIN32
#include <process.h>
#define getpid _getpid
#else
#include <unistd.h>
#endif

static int checks;
#define CHECK(x) do { checks++; if (!(x)) { fprintf(stderr, "woodstock_bank2 line %d: %s (%s)\n", __LINE__, #x, calcdef_last_error()); exit(1); } } while (0)

/* p <- e: the operand encoding e loads p = pmap[e] (the ACT's own mapping). */
static const unsigned pmap[16] = { 14, 4, 7, 8, 11, 2, 10, 12, 1, 3, 13, 6, 0, 9, 5, 14 };
#define P(e)        ((rom_word_t)(((e) << 6) | 0074))
#define PV(e)       ((uint64_t)pmap[e])
#define BANK_TOGGLE 01060
#define BANK2_ON    01510
#define BANK2_OFF   01560
#define NOP         00000

static void file(const char *path, const char *text) {
  FILE *f = fopen(path, "wb"); CHECK(f);
  CHECK(fwrite(text, 1, strlen(text), f) == strlen(text)); CHECK(!fclose(f));
}
static sim_t *open_act(const char *path, bool variant) {
  char text[512];
  snprintf(text, sizeof text,
           "<calcdef version='1.0' arch='Woodstock' platform='Topcat' model='b2'%s>"
           "<chip id='act' type='woodstock_act'><inst_clock osc_type='LC' freq='185000'/></chip>"
           "<chip id='rom_0_anode_driver' type='woodstock_rom_anode_driver'>"
           "<chargen type='segment' count='8'><char id='0x00'>abcdef..</char></chargen></chip></calcdef>",
           variant ? " arch_variant='64'" : "");
  file(path, text);
  sim_t *s = sim_init((char *)path, NULL, NULL);
  CHECK(s);
  return s;
}
static void put(sim_t *s, int bank, unsigned addr, rom_word_t w) { CHECK(sim_write_rom(s, bank, addr, &w)); }
static uint64_t reg(sim_t *s, const char *name) {
  chip_t *c = sim_get_next_chip(s, NULL); int r = sim_find_register(s, c, (char *)name);
  uint64_t v = 99; CHECK(r >= 0); CHECK(sim_read_register(s, c, r, 0, &v)); return v;
}
static void set(sim_t *s, const char *name, uint64_t v) {
  chip_t *c = sim_get_next_chip(s, NULL); int r = sim_find_register(s, c, (char *)name);
  CHECK(r >= 0); CHECK(sim_write_register(s, c, r, 0, &v));
}

int main(void) {
  char path[128]; snprintf(path, sizeof path, "woodstock-bank2-%ld.ncd", (long)getpid());

  sim_t *s = open_act(path, true);
  CHECK(sim_get_max_rom_bank(s) == 4);
  /* Page 1 (@2000-@3777) is in all three banks, page 2 (@4000-@5777) in banks 0
     and 1 only. The value "p <- n" loads shows which bank a word came from. */
  put(s, 0, 02000, BANK2_ON);   /* bank 0 */
  put(s, 0, 02001, P(1));
  put(s, 2, 02001, P(7));       /* bank 2's @2001 */
  put(s, 2, 02002, BANK2_OFF);
  put(s, 0, 02003, P(5));       /* bank 0's @2003 */
  put(s, 1, 02003, P(11));      /* bank 1's */
  put(s, 0, 02004, BANK_TOGGLE);
  put(s, 1, 02005, BANK2_ON);   /* bank 1: the toggle continued here */
  put(s, 2, 02006, P(9));
  put(s, 2, 02007, BANK2_OFF);
  put(s, 0, 02010, P(2));
  put(s, 1, 02010, P(13));      /* bank 1: where the overlay leaves us */
  put(s, 1, 02011, BANK_TOGGLE);
  put(s, 0, 02012, P(4));       /* bank 0 again */
  put(s, 0, 04000, P(6));       /* page 2: banks 0 and 1 only */
  put(s, 1, 04000, P(12));
  put(s, 0, 00100, P(8));       /* page 0 */
  CHECK(!sim_get_page_info(s, 2, 0, NULL, NULL, NULL));
  CHECK(sim_get_page_info(s, 2, 1, NULL, NULL, NULL));
  CHECK(!sim_get_page_info(s, 2, 2, NULL, NULL, NULL));

  /* From bank 0: on, a bank 2 word, off, and bank 0 again. */
  set(s, "bank", 0); set(s, "bank2", 0); set(s, "pc", 02000);
  sim_single_inst(s);
  CHECK(reg(s, "bank2") == 1 && reg(s, "bank") == 0 && reg(s, "pc") == 02001);
  sim_single_inst(s);
  CHECK(reg(s, "p") == PV(7));
  sim_single_inst(s);
  CHECK(reg(s, "bank2") == 0 && reg(s, "bank") == 0 && reg(s, "pc") == 02003);
  sim_single_inst(s);
  CHECK(reg(s, "p") == PV(5));

  /* From bank 1: the bank bit stays 1 through the overlay and bank 1 is back after it. */
  set(s, "bank", 0); set(s, "bank2", 0); set(s, "pc", 02004);
  sim_single_inst(s);                    /* bank toggle: 0 -> 1, exactly as ever */
  CHECK(reg(s, "bank") == 1 && reg(s, "bank2") == 0 && reg(s, "pc") == 02005);
  sim_single_inst(s);
  CHECK(reg(s, "bank2") == 1 && reg(s, "bank") == 1);
  sim_single_inst(s);
  CHECK(reg(s, "p") == PV(9));
  sim_single_inst(s);
  CHECK(reg(s, "bank2") == 0 && reg(s, "bank") == 1 && reg(s, "pc") == 02010);
  sim_single_inst(s);
  CHECK(reg(s, "p") == PV(13));
  sim_single_inst(s);                    /* bank toggle: 1 -> 0 */
  CHECK(reg(s, "bank") == 0 && reg(s, "pc") == 02012);
  sim_single_inst(s);
  CHECK(reg(s, "p") == PV(4));

  /* With the overlay on, a page that has no bank 2 reads as it would with it off. */
  set(s, "bank", 1); set(s, "bank2", 1); set(s, "pc", 04000);
  sim_single_inst(s);
  CHECK(reg(s, "p") == PV(12));              /* bank 1's, the bank bit's */
  set(s, "bank", 0); set(s, "pc", 04000);
  sim_single_inst(s);
  CHECK(reg(s, "p") == PV(6));

  /* Page 0 is never bank 2, and the implicit bank reset there is unchanged. */
  set(s, "bank", 1); set(s, "bank2", 1); set(s, "pc", 00100);
  sim_single_inst(s);
  CHECK(reg(s, "p") == PV(8) && reg(s, "bank") == 0 && reg(s, "bank2") == 1);

  /* Disassembly names the two opcodes. */
  {
    bank_t bank = 2; addr_t addr = 02002; inst_state_t st = inst_normal; bool carry = true;
    addr_t dmask = 0, daddr = 0, target = 0; bank_t tbank = 0; flow_type_t flow;
    char buf[80];
    CHECK(sim_disassemble(s, 0, &bank, &addr, &st, &carry, &dmask, &daddr, &flow, &tbank, &target, buf, sizeof buf));
    CHECK(!strcmp(buf, "bank 2 off"));
    bank = 0; addr = 02000; carry = true;
    CHECK(sim_disassemble(s, 0, &bank, &addr, &st, &carry, &dmask, &daddr, &flow, &tbank, &target, buf, sizeof buf));
    CHECK(!strcmp(buf, "bank 2 on"));
  }

  /* The overlay survives a state save and load. */
  set(s, "bank", 1); set(s, "bank2", 1); set(s, "pc", 02001);
  char state[128]; snprintf(state, sizeof state, "woodstock-bank2-%ld.nst", (long)getpid());
  state_write_xml(s, state);
  sim_t *t = open_act(path, true);
  state_read_xml(t, state);
  CHECK(reg(t, "bank") == 1 && reg(t, "bank2") == 1 && reg(t, "pc") == 02001);
  remove(state);

  /* Reset clears the overlay. */
  sim_reset(s);
  CHECK(reg(s, "bank2") == 0);

  /* A chip without the variant: the two opcodes change nothing, the bank
     toggle is unchanged, and there is no bank2 register. */
  sim_t *u = open_act(path, false);
  CHECK(sim_get_max_rom_bank(u) == 2);
  CHECK(sim_find_register(u, sim_get_next_chip(u, NULL), "bank2") < 0);
  put(u, 0, 02000, BANK2_ON);
  put(u, 0, 02001, BANK_TOGGLE);
  put(u, 1, 02002, NOP);
  set(u, "pc", 02000);
  sim_single_inst(u);
  CHECK(reg(u, "pc") == 02001);   /* (the simulator reports "illegal opcode 1510 at 02000") */
  sim_single_inst(u);
  CHECK(reg(u, "bank") == 1 && reg(u, "pc") == 02002);

  /* The calcdef rules: bank 2 above page 0, and only with the variant. */
  {
    const char *head = "<calcdef version='1.0' arch='Woodstock' platform='Topcat' model='b2'%s>"
                       "<chip id='act' type='woodstock_act'><inst_clock osc_type='LC' freq='185000'/>"
                       "<memory addr_space='inst' banks='%s' base_addr='%s' size='01000'>"
                       "</memory></chip>"
                       "<chip id='rom_0_anode_driver' type='woodstock_rom_anode_driver'>"
                       "<chargen type='segment' count='8'><char id='0x00'>abcdef..</char></chargen></chip></calcdef>";
    struct { const char *variant, *banks, *base; bool ok; } cases[] = {
      { " arch_variant='64'", "2",  "02000", true  },
      { " arch_variant='64'", "2",  "06000", true  },
      { " arch_variant='64'", "12", "02000", true  },
      { " arch_variant='64'", "2",  "00000", false },   /* page 0 */
      { "",                   "2",  "02000", false },   /* no variant */
      { " arch_variant='64'", "3",  "02000", false },   /* no fourth bank */
    };
    for (size_t i = 0; i < sizeof cases / sizeof cases[0]; i++) {
      char text[800]; snprintf(text, sizeof text, head, cases[i].variant, cases[i].banks, cases[i].base);
      file(path, text);
      sim_t *x = sim_init((char *)path, NULL, NULL);
      if (cases[i].ok) CHECK(x); else CHECK(!x);
    }
  }
  remove(path);
  printf("woodstock_bank2: %d checks\n", checks);
  return 0;
}
