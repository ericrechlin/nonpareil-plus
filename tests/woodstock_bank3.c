/* SPDX-License-Identifier: GPL-2.0-or-later
 * The Woodstock ROM bank 3 (arch_variant 64, the reconstructed HP-95C's fourth
 * bank, a second overlay; doc/native/hp95c-spec.md D36), on a bare ACT:
 *   - 00200 "bank 3 on" and 00600 "bank 3 off" overlay bank 3 on the pages that
 *     have it, like D28's bank 2, whichever of banks 0 and 1 the bank bit selects,
 *     and leave the bank bit alone;
 *   - only one overlay is on at a time: turning one on turns the other off, and
 *     turning one off leaves the other alone;
 *   - a page without a bank 3 reads as it would with the overlay off (bank 2
 *     included, if its overlay is the one on, which it is not);
 *   - a bank 3 routine can call a 97-style routine on a page bank 3 does not
 *     cover and come back into bank 3;
 *   - the overlay survives a state save and load, and reset clears it;
 *   - without the variant the two opcodes are the illegal opcodes they always were;
 *   - a calcdef puts banks 2 and 3 on page 1 or above only, and only with the
 *     variant; there is no bank 4.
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
#define CHECK(x) do { checks++; if (!(x)) { fprintf(stderr, "woodstock_bank3 line %d: %s (%s)\n", __LINE__, #x, calcdef_last_error()); exit(1); } } while (0)

static const unsigned pmap[16] = { 14, 4, 7, 8, 11, 2, 10, 12, 1, 3, 13, 6, 0, 9, 5, 14 };
#define P(e)        ((rom_word_t)(((e) << 6) | 0074))   /* p <- e */
#define PV(e)       ((uint64_t)pmap[e])
#define BANK_TOGGLE 01060
#define BANK2_ON    01510
#define BANK2_OFF   01560
#define BANK3_ON    00200
#define BANK3_OFF   00600
#define RETURN      01020
#define DELAYED(n)  ((rom_word_t)(((n) << 6) | 0064))   /* delayed rom @n */
#define JSB(a)      ((rom_word_t)(((a) << 2) | 1))       /* jsb a (8 bits) */
#define NOP         00000

static void file(const char *path, const char *text) {
  FILE *f = fopen(path, "wb"); CHECK(f);
  CHECK(fwrite(text, 1, strlen(text), f) == strlen(text)); CHECK(!fclose(f));
}
static sim_t *open_act(const char *path, bool variant) {
  char text[640];
  snprintf(text, sizeof text,
           "<calcdef version='1.0' arch='Woodstock' platform='Topcat' model='b3'%s>"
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
  char path[128]; snprintf(path, sizeof path, "woodstock-bank3-%ld.ncd", (long)getpid());
  sim_t *s = open_act(path, true);
  CHECK(sim_get_max_rom_bank(s) == 4);
  /* Page 1 (@2000-@3777) in banks 0, 1, 2 and 3; page 3 (@6000-@7777) in banks 0 and 3
     and bank 2 on page 2 only (@4000): page 3 has no bank 2, page 2 has no bank 3. */
  put(s, 0, 02000, BANK3_ON);   put(s, 0, 02001, P(1));
  put(s, 3, 02001, P(7));       put(s, 3, 02002, BANK3_OFF);
  put(s, 0, 02003, P(5));       put(s, 1, 02003, P(11));
  put(s, 2, 02001, P(3));       /* bank 2's @2001 (the other overlay) */
  put(s, 0, 02004, BANK_TOGGLE);
  put(s, 1, 02005, BANK3_ON);   put(s, 3, 02006, P(9));  put(s, 3, 02007, BANK3_OFF);
  put(s, 0, 02010, P(2));       put(s, 1, 02010, P(13));
  put(s, 1, 02011, BANK_TOGGLE); put(s, 0, 02012, P(4));
  put(s, 0, 04000, P(6));       put(s, 1, 04000, P(12)); put(s, 2, 04000, P(8)); /* page 2: no bank 3 */
  CHECK(sim_get_page_info(s, 3, 1, NULL, NULL, NULL));
  CHECK(!sim_get_page_info(s, 3, 0, NULL, NULL, NULL));
  CHECK(!sim_get_page_info(s, 3, 2, NULL, NULL, NULL));

  /* From bank 0: on, a bank 3 word, off, bank 0 again. */
  set(s, "bank", 0); set(s, "bank2", 0); set(s, "bank3", 0); set(s, "pc", 02000);
  sim_single_inst(s);
  CHECK(reg(s, "bank3") == 1 && reg(s, "bank2") == 0 && reg(s, "bank") == 0 && reg(s, "pc") == 02001);
  sim_single_inst(s); CHECK(reg(s, "p") == PV(7));
  sim_single_inst(s); CHECK(reg(s, "bank3") == 0 && reg(s, "bank") == 0 && reg(s, "pc") == 02003);
  sim_single_inst(s); CHECK(reg(s, "p") == PV(5));
  /* From bank 1: the bank bit stays 1 through the overlay. */
  set(s, "bank", 0); set(s, "pc", 02004);
  sim_single_inst(s);                                   /* bank toggle: 0 -> 1 as ever */
  CHECK(reg(s, "bank") == 1 && reg(s, "pc") == 02005);
  sim_single_inst(s); CHECK(reg(s, "bank3") == 1 && reg(s, "bank") == 1);
  sim_single_inst(s); CHECK(reg(s, "p") == PV(9));
  sim_single_inst(s); CHECK(reg(s, "bank3") == 0 && reg(s, "pc") == 02010);
  sim_single_inst(s); CHECK(reg(s, "p") == PV(13));

  /* One overlay at a time: each turns the other off; turning one off leaves the other. */
  put(s, 0, 00100, BANK2_ON); put(s, 0, 00101, BANK3_ON); put(s, 0, 00102, BANK2_OFF);
  put(s, 0, 00103, BANK2_ON); put(s, 0, 00104, BANK3_OFF);
  set(s, "bank", 0); set(s, "bank2", 0); set(s, "bank3", 0); set(s, "pc", 00100);
  sim_single_inst(s); CHECK(reg(s, "bank2") == 1 && reg(s, "bank3") == 0);
  sim_single_inst(s); CHECK(reg(s, "bank3") == 1 && reg(s, "bank2") == 0);
  sim_single_inst(s); CHECK(reg(s, "bank3") == 1 && reg(s, "bank2") == 0);   /* bank 2 off: no effect */
  sim_single_inst(s); CHECK(reg(s, "bank2") == 1 && reg(s, "bank3") == 0);
  sim_single_inst(s); CHECK(reg(s, "bank2") == 1 && reg(s, "bank3") == 0);   /* bank 3 off: no effect */

  /* A page with no bank 3 reads as with the overlay off. */
  set(s, "bank", 1); set(s, "bank2", 0); set(s, "bank3", 1); set(s, "pc", 04000);
  sim_single_inst(s); CHECK(reg(s, "p") == PV(12));
  set(s, "bank", 0); set(s, "pc", 04000);
  sim_single_inst(s); CHECK(reg(s, "p") == PV(6));
  /* ... and with bank 2 on instead, page 2 is bank 2's */
  set(s, "bank3", 0); set(s, "bank2", 1); set(s, "pc", 04000);
  sim_single_inst(s); CHECK(reg(s, "p") == PV(8));

  /* A bank 3 routine calls a routine on a page bank 3 does not cover (here page 2, in bank 0,
     as a stand-in for the 97's math package on page 1) and comes back into bank 3. */
  put(s, 0, 06000, BANK3_ON);
  put(s, 3, 06001, DELAYED(010));        /* page 2 block @10 = @4000 */
  put(s, 3, 06002, JSB(0));              /* jsb @4000 (bank 0, bank bit 0) */
  put(s, 3, 06003, P(10));               /* back in bank 3 */
  put(s, 3, 06004, BANK3_OFF);
  put(s, 0, 06005, P(1));                /* bank 0 */
  put(s, 0, 04000, P(15));               /* the routine on page 2 (bank 0) ... */
  put(s, 0, 04001, RETURN);
  put(s, 1, 04000, NOP); put(s, 2, 04000, NOP);
  set(s, "bank", 0); set(s, "bank2", 0); set(s, "bank3", 0); set(s, "pc", 06000); set(s, "sp", 0);
  sim_single_inst(s);                    /* bank 3 on */
  sim_single_inst(s); sim_single_inst(s); /* delayed rom; jsb */
  CHECK(reg(s, "pc") == 04000 && reg(s, "bank3") == 1);
  sim_single_inst(s); CHECK(reg(s, "p") == PV(15));   /* the routine ran (page 2 has no bank 3) */
  sim_single_inst(s); CHECK(reg(s, "pc") == 06003 && reg(s, "bank3") == 1);   /* returned into bank 3 */
  sim_single_inst(s); CHECK(reg(s, "p") == PV(10));
  sim_single_inst(s); CHECK(reg(s, "bank3") == 0 && reg(s, "pc") == 06005);

  /* Disassembly names the two opcodes. */
  {
    bank_t bank = 3; addr_t addr = 02002; inst_state_t st = inst_normal; bool carry = true;
    addr_t dmask = 0, daddr = 0, target = 0; bank_t tbank = 0; flow_type_t flow; char buf[80];
    CHECK(sim_disassemble(s, 0, &bank, &addr, &st, &carry, &dmask, &daddr, &flow, &tbank, &target, buf, sizeof buf));
    CHECK(!strcmp(buf, "bank 3 off"));
    bank = 0; addr = 02000; carry = true;
    CHECK(sim_disassemble(s, 0, &bank, &addr, &st, &carry, &dmask, &daddr, &flow, &tbank, &target, buf, sizeof buf));
    CHECK(!strcmp(buf, "bank 3 on"));
  }

  /* The overlay survives a state save and load; reset clears it. */
  set(s, "bank", 1); set(s, "bank2", 0); set(s, "bank3", 1); set(s, "pc", 02001);
  char state[128]; snprintf(state, sizeof state, "woodstock-bank3-%ld.nst", (long)getpid());
  state_write_xml(s, state);
  sim_t *t = open_act(path, true);
  state_read_xml(t, state);
  CHECK(reg(t, "bank") == 1 && reg(t, "bank3") == 1 && reg(t, "bank2") == 0 && reg(t, "pc") == 02001);
  remove(state);
  sim_reset(s);
  CHECK(reg(s, "bank3") == 0 && reg(s, "bank2") == 0);

  /* Without the variant: illegal opcodes, no registers. */
  sim_t *u = open_act(path, false);
  CHECK(sim_get_max_rom_bank(u) == 2);
  CHECK(sim_find_register(u, sim_get_next_chip(u, NULL), "bank3") < 0);
  put(u, 0, 02000, BANK3_ON);
  set(u, "pc", 02000);
  sim_single_inst(u);
  CHECK(reg(u, "pc") == 02001);

  /* The calcdef rules. */
  {
    const char *head = "<calcdef version='1.0' arch='Woodstock' platform='Topcat' model='b3'%s>"
                       "<chip id='act' type='woodstock_act'><inst_clock osc_type='LC' freq='185000'/>"
                       "<memory addr_space='inst' banks='%s' base_addr='%s' size='01000'>"
                       "</memory></chip>"
                       "<chip id='rom_0_anode_driver' type='woodstock_rom_anode_driver'>"
                       "<chargen type='segment' count='8'><char id='0x00'>abcdef..</char></chargen></chip></calcdef>";
    struct { const char *variant, *banks, *base; bool ok; } cases[] = {
      { " arch_variant='64'", "3",  "02000", true  },
      { " arch_variant='64'", "23", "06000", true  },
      { " arch_variant='64'", "3",  "00000", false },   /* page 0 */
      { "",                   "3",  "02000", false },   /* no variant */
      { " arch_variant='64'", "4",  "02000", false },   /* no bank 4 */
    };
    for (size_t i = 0; i < sizeof cases / sizeof cases[0]; i++) {
      char text[900]; snprintf(text, sizeof text, head, cases[i].variant, cases[i].banks, cases[i].base);
      file(path, text);
      sim_t *x = sim_init((char *)path, NULL, NULL);
      if (cases[i].ok) CHECK(x); else CHECK(!x);
    }
  }
  remove(path);
  printf("woodstock_bank3: %d checks\n", checks);
  return 0;
}
