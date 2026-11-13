/* SPDX-License-Identifier: GPL-3.0-only */
/* Published application fixtures; see doc/native/v41-examples.md. */
#include "app.h"
#include "hp41_program.h"
#include <stdlib.h>
#include <string.h>
#define CHECK(c)                                                               \
  do {                                                                         \
    if (!(c)) {                                                                \
      fprintf(stderr, "FAIL %d: %s; display=%s\n", __LINE__, #c,               \
              np_display_text(a));                                             \
      np_close(a);                                                             \
      exit(1);                                                                 \
    }                                                                          \
  } while (0)
static void key(np_app *a, int k) {
  sim_key(a->sim, k, true);
  sim_advance(a->sim, 1000);
  sim_key(a->sim, k, false);
  sim_advance(a->sim, 5000);
}
static void text(np_app *a, const char *s) {
  for (; *s; s++) {
    np_key(a, *s, true);
    sim_advance(a->sim, 1000);
    np_key(a, *s, false);
    sim_advance(a->sim, 5000);
  }
}
static void alpha(np_app *a, const char *s) {
  key(a, 4);
  text(a, s);
  key(a, 4);
}
static void xeq(np_app *a, const char *s) {
  key(a, 32);
  alpha(a, s);
  sim_advance(a->sim, 100000);
  fprintf(stderr, "XEQ %s: %s\n", s, np_display_text(a));
}
static void number(np_app *a, const char *s) { text(a, s); }
static void expect_x(np_app *a, uint64_t expected) {
  uint64_t x;
  CHECK(sim_read_ram(a->sim, 3, &x));
  fprintf(stderr, "X=%014llx expected=%014llx\n", (unsigned long long)x,
          (unsigned long long)expected);
  CHECK(x == expected);
}
static uint64_t reg(np_app *a, const char *chip, const char *name, int index) {
  chip_t *c = sim_find_chip(a->sim, (char *)chip, 0);
  CHECK(c);
  int r = sim_find_register(a->sim, c, (char *)name);
  uint64_t v;
  CHECK(r >= 0);
  CHECK(sim_read_register(a->sim, c, r, index, &v));
  return v;
}
static uint64_t awake(np_app *a) {
  chip_t *cpu = sim_get_next_chip(a->sim, NULL);
  int r = sim_find_register(a->sim, cpu, "awake");
  uint64_t v;
  CHECK(r >= 0);
  CHECK(sim_read_register(a->sim, cpu, r, 0, &v));
  return v;
}
static unsigned hits[5][16], qrom_hits;
static void instruction(sim_t *sim, void *unused) {
  (void)unused;
  chip_t *c = sim_get_next_chip(sim, NULL);
  uint64_t pc = 0;
  int r = sim_find_register(sim, c, "pc");
  sim_read_register(sim, c, r, 0, &pc);
  unsigned bank = sim_effective_rom_bank(sim, pc);
  if (bank < 5 && pc < 65536)
    hits[bank][pc >> 12]++;
  /* User programs are interpreted: observe CXISA reads, not CPU instruction
     fetches. Counts include FAT/name lookup as well as program bytes. */
  rom_word_t word = 0;
  if (sim_read_rom(sim, bank, pc, &word) && word == 0x330) {
    uint64_t value = 0;
    int cr = sim_find_register(sim, c, "c");
    sim_read_register(sim, c, cr, 0, &value);
    unsigned address = (value >> 12) & 65535;
    bool ram = false;
    if (sim_get_page_info(sim, sim_effective_rom_bank(sim, address),
                          address >> 12, NULL, &ram, NULL) &&
        ram)
      qrom_hits++;
  }
}
static void alpha_result(np_app *a) {
  uint64_t v;
  CHECK(sim_read_ram(a->sim, 5, &v));
  CHECK(v == 0x4e204845504158ULL);
  CHECK(sim_read_ram(a->sim, 6, &v));
  CHECK(v == 0x00005052472049ULL);
  CHECK(sim_read_ram(a->sim, 7, &v));
  CHECK(v == 0);
  CHECK(sim_read_ram(a->sim, 8, &v));
  CHECK(v == 0);
  CHECK(!strcmp(np_display_text(a), "PRG IN HEPAX"));
  puts("ALPHA RAM and display = PRG IN HEPAX");
}
static uint64_t decimal(uint64_t bcd) {
  uint64_t n = 0, m = 1;
  for (int i = 0; i < 14; i++, m *= 10) {
    n += (bcd & 15) * m;
    bcd >>= 4;
  }
  return n;
}
int main(int argc, char **argv) {
  if (argc != 4)
    return 2;
  np_app *a = np_open(argv[1]);
  CHECK(a);
  if (strcmp(argv[3], "builtin"))
    CHECK(np_module_load(a, argv[3]));
  sim_advance(a->sim, 200000);
  key(a, 44);
  sim_set_instruction_hook(a->sim, instruction, NULL);
  if (!strcmp(argv[2], "time")) {
    xeq(a, "MDY");
    number(a, "5.211927");
    key(a, 41);
    number(a, "10.041958");
    xeq(a, "DDAYS");
    expect_x(a, 0x01145900000004ULL);
    number(a, "7.311981");
    xeq(a, "DOW");
    expect_x(a, 0x05000000000000ULL);
    CHECK(!strcmp(np_display_text(a), "FRI         "));
    key(a, 44);
    xeq(a, "STOPSW");
    number(a, "1.234567");
    xeq(a, "SETSW");
    xeq(a, "RCLSW");
    expect_x(a, 0x01234567000000ULL);
    xeq(a, "RUNSW");
    key(a, 1); /* actual OFF, timer remains enabled */
    CHECK(awake(a) == 0);
    uint64_t before = reg(a, "Phineas clock", "clock", 1);
    CHECK(np_state_save(a, "published-timer.xml"));
    np_app *b = np_open(argv[1]);
    CHECK(b);
    CHECK(np_state_restore(b, "published-timer.xml"));
    CHECK(awake(b) == 0);
    CHECK(reg(b, "Phineas clock", "clock", 1) == before);
    CHECK(reg(a, "Phineas clock", "update_counter", 0) ==
          reg(b, "Phineas clock", "update_counter", 0));
    sim_advance(a->sim, 67000);
    sim_advance(b->sim, 67000);
    uint64_t after = reg(a, "Phineas clock", "clock", 1);
    fprintf(stderr, "sleep stopwatch before=%014llx after=%014llx\n",
            (unsigned long long)before, (unsigned long long)after);
    CHECK(decimal(after) - decimal(before) == 1000);
    CHECK(reg(b, "Phineas clock", "clock", 1) == after);
    key(a, 1);
    key(b, 1);
    xeq(a, "STOPSW");
    xeq(b, "STOPSW");
    xeq(a, "RCLSW");
    xeq(b, "RCLSW");
    uint64_t x, y;
    CHECK(sim_read_ram(a->sim, 3, &x));
    CHECK(sim_read_ram(b->sim, 3, &y));
    CHECK(x == y);
    np_close(b);
    remove("published-timer.xml");
  } else if (!strcmp(argv[2], "advantage")) {
    xeq(a, "HEXIN");
    text(a, "FA407");
    key(a, 41);
    expect_x(a, 0x01025031000006ULL);
    number(a, "6");
    xeq(a, "ROTXY");
    expect_x(a, 0x04697780640008ULL);
    xeq(a, "BININ");
    number(a, "100100");
    key(a, 61);
    expect_x(a, 0x04697781000008ULL);
    number(a, "25");
    xeq(a, "AND");
    expect_x(a, 0x01600000000001ULL);
    /* Assert actual firmware text as well as independently expected X RAM. */
    xeq(a, "OCTVIEW");
    CHECK(!strcmp(np_display_text(a), "        20 O"));
    expect_x(a, 0x01600000000001ULL);
    CHECK(hits[1][9] > 0);
  } else if (!strcmp(argv[2], "hepax")) {
    key(a, 1);
    key(a, 1);
    sim_advance(a->sim, 200000);
    /* Manual Vol.1 pp23-24: LBL "TST", "PRG IN HEPAX", AVIEW, END.
       RAW is merely the input transport; expected ALPHA words are independent.
     */
    const unsigned char raw[] = {0xc0, 0,   0xf4, 0,   'T',  'S',  'T', 0xfc,
                                 'P',  'R', 'G',  ' ', 'I',  'N',  ' ', 'H',
                                 'E',  'P', 'A',  'X', 0x7e, 0xc0, 0,   0x0d};
    FILE *f = fopen("published-tst.raw", "wb");
    CHECK(f);
    CHECK(fwrite(raw, 1, sizeof raw, f) == sizeof raw);
    CHECK(!fclose(f));
    CHECK(np_hp41_import_raw(a, "published-tst.raw"));
    alpha(a, "TST");
    xeq(a, "HSAVEP");
    xeq(a, "CLP");
    alpha(a, "TST");
    sim_advance(a->sim, 100000);
    np_program_info programs[8];
    CHECK(np_hp41_programs(a, programs, 8) == 0);
    xeq(a, "CLA");
    qrom_hits = 0;
    xeq(a, "TST");
    alpha_result(a);
    CHECK(qrom_hits > 0);
    printf("TST QROM CXISA reads=%u\n", qrom_hits);
    unsigned bank2 = 0, bank3 = 0;
    for (int p = 0; p < 16; p++) {
      bank2 += hits[1][p];
      bank3 += hits[2][p];
    }
    CHECK(bank2 && bank3);
    CHECK(np_state_save(a, "published-hepax.xml"));
    np_app *b = np_open(argv[1]);
    CHECK(b);
    CHECK(np_state_restore(b, "published-hepax.xml"));
    CHECK(np_hp41_programs(b, programs, 8) == 0);
    xeq(b, "CLA");
    sim_set_instruction_hook(b->sim, instruction, NULL);
    qrom_hits = 0;
    xeq(b, "TST");
    alpha_result(b);
    CHECK(qrom_hits > 0);
    printf("restored TST QROM CXISA reads=%u\n", qrom_hits);
    sim_set_instruction_hook(b->sim, NULL, NULL);
    np_close(b);
    remove("published-hepax.xml");
    /* Vol.1 pp24-25: replace TST with the published edited program.
       RAW supplies the edited source; keyboard editor interaction is not
       tested. */
    unsigned char edited[64];
    memcpy(edited, raw, sizeof raw - 3);
    const unsigned char tail[] = {0x89, 0xfa, 'E',  'D', 'I', 'T',
                                  'E',  'D',  ' ',  'P', 'R', 'G',
                                  0x7e, 0x86, 0xc0, 0,   0x0d};
    memcpy(edited + sizeof raw - 3, tail, sizeof tail);
    f = fopen("published-tst.raw", "wb");
    CHECK(f);
    CHECK(fwrite(edited, 1, sizeof raw - 3 + sizeof tail, f) ==
          sizeof raw - 3 + sizeof tail);
    CHECK(!fclose(f));
    CHECK(np_hp41_import_raw(a, "published-tst.raw"));
    alpha(a, "TST");
    xeq(a, "HSAVEP");
    xeq(a, "CLP");
    alpha(a, "TST");
    sim_advance(a->sim, 100000);
    CHECK(np_hp41_programs(a, programs, 8) == 0);
    xeq(a, "CLA");
    xeq(a, "TST");
    uint64_t v;
    CHECK(sim_read_ram(a->sim, 5, &v));
    CHECK(v == 0x54454420505247ULL);
    CHECK(sim_read_ram(a->sim, 6, &v));
    CHECK(v == 0x00000000454449ULL);
    CHECK(!strcmp(np_display_text(a), "EDITED PRG  "));
    alpha(a, "TST");
    xeq(a, "PRIVATE");
    xeq(a, "COPY");
    alpha(a, "TST");
    sim_advance(a->sim, 100000);
    fprintf(stderr, "private COPY: %s\n", np_display_text(a));
    CHECK(!strcmp(np_display_text(a), "PRIVATE     "));
    CHECK(np_hp41_programs(a, programs, 8) == 0);
    key(a, 44);
    xeq(a, "CLA");
    xeq(a, "TST");
    CHECK(sim_read_ram(a->sim, 5, &v));
    CHECK(v == 0x54454420505247ULL);
    CHECK(!strcmp(np_display_text(a), "EDITED PRG  "));
    alpha(a, "TST");
    xeq(a, "HPURFL");
    xeq(a, "CLA");
    xeq(a, "TST");
    CHECK(!strcmp(np_display_text(a), "NONEXISTENT "));
    remove("published-tst.raw");
  } else
    return 2;
  for (unsigned bank = 0; bank < 5; bank++)
    for (unsigned page = 0; page < 16; page++)
      if (hits[bank][page])
        printf("EXEC bank=%u page=%X instructions=%u\n", bank + 1, page,
               hits[bank][page]);
  sim_set_instruction_hook(a->sim, NULL, NULL);
  np_close(a);
  puts("Published example PASS");
  return 0;
}
