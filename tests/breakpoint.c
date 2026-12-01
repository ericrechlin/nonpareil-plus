/* SPDX-License-Identifier: GPL-2.0-or-later */
/*
 * Bank-aware breakpoint tests: core entry list (multiple banks at one
 * address + wildcard), effective-bank selection per architecture
 * (Nut active_bank zero-based, Woodstock bank register with page-0 fix
 * and unmapped-bank fallback, Classic group/rom composition), enable
 * flags and master enable, the clear-one vs clear-all distinction,
 * the 100-entry bound, V41 text parsing (strict bank rejection,
 * octal/hex, Nut-only global names), LOD :BREAKPT round-trip, and
 * transactional XML persistence through np_state_save/np_state_restore
 * including failure rollback.
 */
#include "app.h"
#include "arch.h"
#include "breakpoint.h"
#include "state_io.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

static int failures, checks;
static void ok(bool cond, const char *what) {
  checks++;
  if (!cond) {
    printf("FAIL: %s\n", what);
    failures++;
  }
}
static void eq(long got, long want, const char *what) {
  checks++;
  if (got != want) {
    printf("FAIL: %s: got %ld, want %ld\n", what, got, want);
    failures++;
  }
}

static chip_t *cpu(np_app *a) { return sim_get_next_chip(a->sim, NULL); }

static bool set_reg(np_app *a, const char *name, int index, uint64_t value) {
  chip_t *c = cpu(a);
  int r = c ? sim_find_register(a->sim, c, name) : -1;
  return r >= 0 && sim_write_register(a->sim, c, r, index, &value);
}
static bool get_reg(np_app *a, const char *name, int index, uint64_t *value) {
  chip_t *c = cpu(a);
  int r = c ? sim_find_register(a->sim, c, name) : -1;
  return r >= 0 && sim_read_register(a->sim, c, r, index, value);
}

/* count entries at an address across all banks */
static int entries_at(np_app *a, addr_t address) {
  int n = 0;
  for (int i = 0; i < sim_breakpoint_count(a->sim); i++) {
    addr_t ea;
    int eb;
    bool ee;
    sim_breakpoint_get(a->sim, i, &ea, &eb, &ee);
    if (ea == address)
      n++;
  }
  return n;
}

static void test_core_list(np_app *a) {
  eq(sim_breakpoint_count(a->sim), 0, "fresh sim has no breakpoints");
  ok(!sim_breakpoint_matches_current(a->sim), "no match with empty list");

  /* same address: wildcard + two specific banks coexist */
  sim_set_breakpoint(a->sim, 0x0230);                 /* legacy wildcard */
  sim_set_breakpoint_bank(a->sim, 0x0230, 0);         /* bank 1 */
  sim_set_breakpoint_bank(a->sim, 0x0230, 1);         /* bank 2 */
  eq(sim_breakpoint_count(a->sim), 3, "wildcard + two banks at one address");
  sim_set_breakpoint_bank(a->sim, 0x0230, 0);         /* duplicate: no add */
  eq(sim_breakpoint_count(a->sim), 3, "duplicate (address,bank) replaced");

  /* ordering by (address,bank) with wildcard first */
  addr_t ea;
  int eb;
  bool ee;
  ok(sim_breakpoint_get(a->sim, 0, &ea, &eb, &ee), "get entry 0");
  eq(eb, SIM_BP_ANY_BANK, "wildcard sorts first");
  ok(sim_breakpoint_get(a->sim, 1, &ea, &eb, &ee), "get entry 1");
  eq(eb, 0, "bank 1 second");
  ok(sim_breakpoint_get(a->sim, 2, &ea, &eb, &ee), "get entry 2");
  eq(eb, 1, "bank 2 third");
  ok(!sim_breakpoint_get(a->sim, 3, &ea, &eb, &ee), "get past end fails");
  ok(ee, "new entries enabled");

  /* re-setting a cleared entry re-enables it */
  sim_breakpoint_set_enabled(a->sim, 0, false);
  sim_breakpoint_set_enabled(a->sim, 0, false); /* idempotent */
  ok(!sim_breakpoint_get(a->sim, 0, &ea, &eb, &ee) || !ee, "entry disabled");
  sim_set_breakpoint_bank(a->sim, 0x0230, SIM_BP_ANY_BANK);
  ok(sim_breakpoint_get(a->sim, 0, &ea, &eb, &ee) && ee,
     "re-set re-enables wildcard");

  /* clear-one vs clear-all */
  sim_clear_breakpoint_bank(a->sim, 0x0230, SIM_BP_ANY_BANK);
  eq(entries_at(a, 0x0230), 2, "clear wildcard leaves bank-specific rows");
  sim_clear_breakpoint(a->sim, 0x0230); /* legacy: all banks */
  eq(entries_at(a, 0x0230), 0, "legacy clear removes every bank");

  eq(np_breakpoint_cycle(a, 0, 0x0230), 1, "row sets breakpoint");
  sim_set_breakpoint(a->sim, 0x0230);
  eq(np_breakpoint_cycle(a, 0, 0x0230), 2, "row disables the exact bank first");
  ok(sim_breakpoint_get(a->sim, 0, &ea, &eb, &ee) && eb == SIM_BP_ANY_BANK && ee,
     "wildcard keeps its enabled state");
  sim_breakpoints_enable(a->sim, false);
  eq(np_breakpoint_cycle(a, 0, 0x0230), 0, "row clears a disabled bank while master is off");
  eq(np_breakpoint_cycle(a, 0, 0x0230), 2, "row disables the remaining wildcard");
  sim_breakpoints_enable(a->sim, true);
  ok(sim_breakpoint_get(a->sim, 0, &ea, &eb, &ee) && !ee, "master preserves disabled wildcard");
  eq(np_breakpoint_cycle(a, 0, 0x0230), 0, "row clears the wildcard");
  eq(entries_at(a, 0x0230), 0, "cycle leaves no entries");

  /* bound */
  for (int i = 0; i < SIM_BP_MAX + 10; i++)
    sim_set_breakpoint_bank(a->sim, (addr_t)(0x100 + i), SIM_BP_ANY_BANK);
  eq(sim_breakpoint_count(a->sim), SIM_BP_MAX, "bounded at SIM_BP_MAX");

  /* master enable gates matching but not the list */
  sim_breakpoints_enable(a->sim, false);
  ok(!sim_breakpoints_enabled(a->sim), "master off");
  eq(sim_breakpoint_count(a->sim), SIM_BP_MAX, "list kept while disabled");
  sim_breakpoints_enable(a->sim, true);
  ok(sim_breakpoints_enabled(a->sim), "master on");

  sim_breakpoints_enable(a->sim, true);
  for (int i = 0; i < SIM_BP_MAX + 10; i++)
    sim_clear_breakpoint(a->sim, (addr_t)(0x100 + i));
  eq(sim_breakpoint_count(a->sim), 0, "all cleared");
}

static void test_nut_banks(np_app *a) {
  /* page 5, bank selection driven by the zero-based active_bank reg */
  ok(set_reg(a, "pc", 0, 0x5100), "set pc to page 5");
  ok(set_reg(a, "active_bank", 5, 0), "active_bank[5]=0 (bank 1)");
  eq((long)sim_effective_rom_bank(a->sim, 0x5100), 0, "nut bank 0 effective");

  sim_set_breakpoint_bank(a->sim, 0x5100, 0);
  ok(sim_breakpoint_matches_current(a->sim), "bank-1 bp matches bank 1");
  sim_clear_breakpoint_bank(a->sim, 0x5100, 0);

  sim_set_breakpoint_bank(a->sim, 0x5100, 1);
  ok(!sim_breakpoint_matches_current(a->sim), "bank-2 bp does not match");
  sim_clear_breakpoint_bank(a->sim, 0x5100, 1);

  sim_set_breakpoint(a->sim, 0x5100); /* wildcard */
  ok(sim_breakpoint_matches_current(a->sim), "wildcard matches bank 1");

  ok(set_reg(a, "active_bank", 5, 1), "active_bank[5]=1 (bank 2)");
  eq((long)sim_effective_rom_bank(a->sim, 0x5100), 1, "nut bank 1 effective");
  ok(sim_breakpoint_matches_current(a->sim), "wildcard matches bank 2");
  sim_clear_breakpoint(a->sim, 0x5100);

  sim_set_breakpoint_bank(a->sim, 0x5100, 0);
  ok(!sim_breakpoint_matches_current(a->sim), "bank-1 bp misses bank 2");
  sim_set_breakpoint_bank(a->sim, 0x5100, 1);
  ok(sim_breakpoint_matches_current(a->sim), "bank-2 bp matches bank 2");
  sim_clear_breakpoint(a->sim, 0x5100);

  /* disabled entries never match */
  sim_set_breakpoint_bank(a->sim, 0x5100, 1);
  sim_breakpoint_set_enabled(a->sim, sim_breakpoint_count(a->sim) - 1,
                             false);
  ok(!sim_breakpoint_matches_current(a->sim), "disabled entry never matches");
  sim_breakpoints_enable(a->sim, false);
  ok(!sim_breakpoint_matches_current(a->sim), "master disable gates match");
  sim_breakpoints_enable(a->sim, true);
  sim_clear_breakpoint(a->sim, 0x5100);

  /* mid-instruction (multiword second word) is not a boundary */
  sim_set_breakpoint(a->sim, 0x5100);
  ok(set_reg(a, "inst_state", 0, inst_nut_ldi), "enter mid-instruction");
  ok(!sim_breakpoint_matches_current(a->sim), "no match mid-instruction");
  ok(set_reg(a, "inst_state", 0, inst_normal), "back to boundary");
  ok(sim_breakpoint_matches_current(a->sim), "match at boundary");
  sim_clear_breakpoint(a->sim, 0x5100);
}

static void test_woodstock_banks(np_app *a) {
  ok(set_reg(a, "pc", 0, 0x0500), "pc in page 1");
  /* page 1 bank selection: whatever the bank register maps, with the
   * unmapped-page fallback to bank 0 */
  uint64_t bank = 0;
  ok(get_reg(a, "bank", 0, &bank), "bank register exists");
  for (unsigned selected = 0; selected < 2; selected++) {
    set_reg(a, "bank", 0, selected);
    bank_t effective = sim_effective_rom_bank(a->sim, 0x0500);
    bool mapped = sim_get_page_info(a->sim, (bank_t)selected, 1, NULL, NULL,
                                    NULL);
    ok(effective == (mapped ? (bank_t)selected : (bank_t)0),
       "woodstock page-1 effective bank follows mapping");
  }
  set_reg(a, "bank", 0, 0);
  eq((long)sim_effective_rom_bank(a->sim, 0x0100), 0,
     "woodstock page 0 fixed bank 0");

  /* matching through the effective bank */
  ok(set_reg(a, "pc", 0, 0x0500), "pc page 1");
  bank_t effective = sim_effective_rom_bank(a->sim, 0x0500);
  sim_set_breakpoint_bank(a->sim, 0x0500, effective == 0 ? 1 : 0);
  ok(!sim_breakpoint_matches_current(a->sim),
     "other-bank bp does not match woodstock page");
  sim_clear_breakpoint(a->sim, 0x0500);
  sim_set_breakpoint_bank(a->sim, 0x0500, (int)effective);
  ok(sim_breakpoint_matches_current(a->sim),
     "effective-bank bp matches woodstock page");
  sim_clear_breakpoint(a->sim, 0x0500);
}

static void test_classic_compose(np_app *a) {
  /* classic pc is the 8-bit word address; group and rom compose the
   * full address exactly as the debugger does */
  ok(set_reg(a, "pc", 0, 0123), "pc word address");
  ok(set_reg(a, "group", 0, 1), "group 1");
  ok(set_reg(a, "rom", 0, 2), "rom 2");
  const addr_t composed = (1u << 11) | (2u << 8) | 0123;
  sim_set_breakpoint(a->sim, composed);
  ok(sim_breakpoint_matches_current(a->sim), "composed classic address");
  sim_clear_breakpoint(a->sim, composed);
  sim_set_breakpoint(a->sim, 0123); /* bare word address, wrong page */
  ok(!sim_breakpoint_matches_current(a->sim), "page-0 address does not match");
  sim_clear_breakpoint(a->sim, 0123);
  eq((long)sim_effective_rom_bank(a->sim, composed), 0,
     "classic has a single bank");
}

static void test_parser_nut(np_app *a) {
  int bank;
  addr_t addr;
  ok(np_breakpoint_parse(a, "0230", &bank, &addr), "hex parses");
  eq(bank, SIM_BP_ANY_BANK, "plain hex is wildcard");
  eq(addr, 0x230, "hex value");

  ok(np_breakpoint_parse(a, "50400o", &bank, &addr), "octal parses");
  eq(addr, 0x5100, "octal value 50400o -> 5100");

  ok(np_breakpoint_parse(a, "2#5100", &bank, &addr), "bank hex parses");
  eq(bank, 1, "bank 2 text -> core bank 1");
  eq(addr, 0x5100, "bank address");

  ok(np_breakpoint_parse(a, "2#50400o", &bank, &addr), "bank octal parses");
  eq(bank, 1, "bank 2 octal");
  eq(addr, 0x5100, "bank octal value");

  ok(!np_breakpoint_parse(a, "9#5100", &bank, &addr),
     "invalid bank rejected (no silent retry)");
  ok(!np_breakpoint_parse(a, "0#5100", &bank, &addr), "bank 0 rejected");
  ok(!np_breakpoint_parse(a, "5#5100", &bank, &addr), "bank 5 rejected");
  ok(!np_breakpoint_parse(a, "x#5100", &bank, &addr), "non-numeric bank");
  ok(!np_breakpoint_parse(a, "", &bank, &addr), "empty rejected by parse");
  ok(!np_breakpoint_parse(a, "12x4", &bank, &addr), "garbage hex");
  ok(!np_breakpoint_parse(a, "5040q", &bank, &addr), "bad octal suffix");
  ok(!np_breakpoint_parse(a, "50400x", &bank, &addr), "bad suffix letter");

  ok(np_breakpoint_parse(a, "DATE", &bank, &addr), "global name parses");
  eq(addr, 0x5100, "DATE -> 5100");
  eq(bank, SIM_BP_ANY_BANK, "name is wildcard bank");
  ok(np_breakpoint_parse(a, "date", &bank, &addr), "name case-insensitive");
  ok(!np_breakpoint_parse(a, "NOTAGLOBAL", &bank, &addr), "unknown name");

  /* bare digits are hex, but a value beyond the 16-bit address space
   * (and the model's ROM size) is rejected */
  ok(!np_breakpoint_parse(a, "50400", &bank, &addr),
     "bare hex beyond 16 bits rejected");
}

static void test_parser_classic(np_app *a) {
  int bank;
  addr_t addr;
  ok(np_breakpoint_parse(a, "0346", &bank, &addr), "classic hex parses");
  eq(addr, 0x346, "0346 hex value");
  ok(np_breakpoint_parse(a, "346", &bank, &addr), "classic digits hex");
  eq(addr, 0x346, "346 hex value");
  ok(!np_breakpoint_parse(a, "DATE", &bank, &addr),
     "global names are Nut-only");
}

static void test_format(np_app *a) {
  char buf[64];
  sim_set_breakpoint(a->sim, 0x5100);
  sim_set_breakpoint_bank(a->sim, 0x0530, 1);
  int wildcard = -1, banked = -1;
  for (int i = 0; i < sim_breakpoint_count(a->sim); i++) {
    addr_t ea;
    int eb;
    bool ee;
    sim_breakpoint_get(a->sim, i, &ea, &eb, &ee);
    if (ea == 0x5100)
      wildcard = i;
    if (ea == 0x530)
      banked = i;
  }
  ok(wildcard >= 0 && banked >= 0, "entries found");
  /* the core list is sorted by (address, bank): 0530 sorts first */
  eq(banked, 0, "0530 entry is index 0");
  eq(wildcard, 1, "5100 entry is index 1");
  ok(np_breakpoint_format(a, wildcard, buf, sizeof buf), "format wildcard");
  /* HP-41: V41 list lines (see tests/v41_format.c for exact Help strings) */
  ok(strncmp(buf, "5100: ", 6) == 0 && strstr(buf, " [DATE]  ") &&
     strstr(buf, " (all banks)"), "wildcard formats as V41 line with name");
  ok(np_breakpoint_format(a, banked, buf, sizeof buf), "format banked");
  ok(strncmp(buf, "2#0530: ", 8) == 0 && !strstr(buf, "all banks"),
     "banked formats as V41 2#0530 line");
  sim_breakpoint_set_enabled(a->sim, banked, false);
  ok(np_breakpoint_format(a, banked, buf, sizeof buf), "format disabled");
  ok(strstr(buf, "disabled") != NULL, "disabled noted");
  sim_clear_breakpoint(a->sim, 0x5100);
  sim_clear_breakpoint(a->sim, 0x0530);
}

static void clear_all_bounded(np_app *a, const char *what) {
  /* remove by the first entry's own address; bounded so a bug can
   * never spin forever */
  for (int guard = 0; guard < SIM_BP_MAX + 1 && sim_breakpoint_count(a->sim);
       guard++) {
    addr_t ea;
    int eb;
    bool ee;
    ok(sim_breakpoint_get(a->sim, 0, &ea, &eb, &ee), what);
    if (!sim_breakpoint_get(a->sim, 0, &ea, &eb, &ee))
      break;
    sim_clear_breakpoint(a->sim, ea);
  }
  eq(sim_breakpoint_count(a->sim), 0, what);
}

static void test_lod(np_app *a) {
  char buf[512];
  sim_set_breakpoint(a->sim, 0x5100);          /* wildcard */
  sim_set_breakpoint_bank(a->sim, 0x0530, 1);  /* UI bank 2 = core bank 1 */
  size_t n = np_breakpoint_lod_export(a, buf, sizeof buf);
  ok(n > 0, "lod export produced text");
  /* V41 formatter: ":BREAKPT <en> <%05X of (bank<<16)|addr>" */
  ok(strstr(buf, ":BREAKPT 1 05100") != NULL,
     "wildcard includes V41 bank 1 (05100)");
  ok(strstr(buf, ":BREAKPT 1 10530") != NULL,
     "core bank 1 + 0530 exports as 10530");
  ok(strstr(buf, ":BREAKPT 1 35100") != NULL, "wildcard includes bank 4");
  sim_breakpoints_enable(a->sim, false);
  ok(np_breakpoint_lod_export(a, buf, sizeof buf) > 0 &&
     strstr(buf, ":BREAKPT 1 ") == NULL, "LOD honors disabled master");
  sim_breakpoints_enable(a->sim, true);
  ok(np_breakpoint_lod_export(a, buf, 5) == SIZE_MAX, "LOD rejects short output buffer");
  eq(sim_breakpoint_count(a->sim), 2, "entries before import");

  /* round-trip into a cleared list */
  clear_all_bounded(a, "cleared for import");
  ok(np_breakpoint_lod_import(a, 1, 0x05100), "import wildcard record");
  ok(np_breakpoint_lod_import(a, 1, 0x10530), "import bank-2 record");
  eq(sim_breakpoint_count(a->sim), 2, "two entries after import");
  ok(np_breakpoint_lod_import(a, 0, 0x10530), "duplicate disabled record");
  eq(sim_breakpoint_count(a->sim), 2,
     "duplicate import updates instead of adding");
  addr_t ea;
  int eb;
  bool ee;
  ok(sim_breakpoint_get(a->sim, 0, &ea, &eb, &ee), "entry 0");
  eq(ea, 0x530, "imported banked address sorts first");
  eq(eb, 1, "imported core bank 1 on index 0");
  ok(!ee, "duplicate disabled record disabled index 0");
  ok(sim_breakpoint_get(a->sim, 1, &ea, &eb, &ee), "entry 1");
  eq(ea, 0x5100, "imported wildcard address");
  eq(eb, 0, "wildcard narrowed to bank 1");
  ok(ee, "enabled record stays enabled");
  ok(!np_breakpoint_lod_import(a, 1, 0x40000), "out-of-range LOD rejected");
  clear_all_bounded(a, "lod cleanup");
}

static void test_persistence(np_app *a, const char *model) {
  char path[256];
  /* relative to the test working directory: no /tmp dependency so the
   * suite also runs on Windows and Android hosts */
  snprintf(path, sizeof path, "np-bp-%s.nst", model);
  remove(path);

  sim_set_breakpoint(a->sim, 0x0230);              /* wildcard */
  sim_set_breakpoint_bank(a->sim, 0x0230, 1);      /* bank 2 */
  sim_set_breakpoint_bank(a->sim, 0x0530, 0);      /* bank 1 */
  sim_breakpoint_set_enabled(a->sim, 2, false);
  eq(sim_breakpoint_count(a->sim), 3, "three before save");

  ok(np_state_save(a, path), "state save with breakpoints");

  /* clear and restore through the real transactional path */
  sim_clear_breakpoint(a->sim, 0x0230);
  sim_clear_breakpoint(a->sim, 0x0530);
  eq(sim_breakpoint_count(a->sim), 0, "cleared before restore");
  ok(np_state_restore(a, path), "state restore");
  eq(sim_breakpoint_count(a->sim), 3, "breakpoints restored");

  addr_t ea;
  int eb;
  bool ee;
  ok(sim_breakpoint_get(a->sim, 0, &ea, &eb, &ee), "restored entry 0");
  eq(ea, 0x230, "restored address 0");
  eq(eb, SIM_BP_ANY_BANK, "restored wildcard");
  ok(sim_breakpoint_get(a->sim, 1, &ea, &eb, &ee), "restored entry 1");
  eq(eb, 1, "restored bank 2");
  ok(sim_breakpoint_get(a->sim, 2, &ea, &eb, &ee), "restored entry 2");
  eq(eb, 0, "restored bank 1");
  ok(!ee, "restored disabled flag");

  /* failure rollback: a corrupt file must leave the list untouched */
  FILE *f = fopen(path, "r+b");
  ok(f != NULL, "open state for corruption");
  if (f) {
    fseek(f, 40, SEEK_SET);
    fputs("BROKEN", f);
    fclose(f);
  }
  int before = sim_breakpoint_count(a->sim);
  ok(!np_state_restore(a, path), "corrupt state rejected");
  eq(sim_breakpoint_count(a->sim), before, "rollback keeps breakpoints");
  remove(path);

  /* master-enable persistence */
  sim_breakpoints_enable(a->sim, false);
  snprintf(path, sizeof path, "np-bp-%s-2.nst", model);
  ok(np_state_save(a, path), "save with master disabled");
  sim_breakpoints_enable(a->sim, true);
  ok(np_state_restore(a, path), "restore master-disabled state");
  ok(!sim_breakpoints_enabled(a->sim), "master enable restored");
  sim_breakpoints_enable(a->sim, true);
  remove(path);

  clear_all_bounded(a, "persistence cleanup");
}

int main(int argc, char **argv) {
  if (argc < 2) {
    fprintf(stderr, "usage: %s model.kml [model.kml ...]\n", argv[0]);
    return 2;
  }
  for (int i = 1; i < argc; i++) {
    np_app *a = np_open(argv[i]);
    if (!a) {
      printf("FAIL: cannot open %s\n", argv[i]);
      return 1;
    }
    arch_t arch = calcdef_get_arch(sim_get_calcdef(a->sim));
    const char *model = a->kml->model; /* independent of host path separators */
    long before = failures;

    test_core_list(a);
    if (arch == ARCH_NUT) {
      test_nut_banks(a);
      test_parser_nut(a);
      test_format(a);
      test_lod(a);
    }
    if (arch == ARCH_WOODSTOCK)
      test_woodstock_banks(a);
    if (arch == ARCH_WOODSTOCK || arch == ARCH_CLASSIC)
      test_parser_classic(a);
    if (arch == ARCH_CLASSIC)
      test_classic_compose(a);
    test_persistence(a, model);

    printf("%s (%s): %s\n", model,
           arch == ARCH_CLASSIC     ? "classic"
           : arch == ARCH_WOODSTOCK ? "woodstock"
                                    : "nut",
           failures == before ? "PASS" : "FAIL");
    np_close(a);
  }
  printf("%d checks, %d failures\n", checks, failures);
  return failures ? 1 : 0;
}
