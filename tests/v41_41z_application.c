/* SPDX-License-Identifier: GPL-3.0-only */
/* Author's 41Z manual p26; numerical assertions independent of LCD text. */
#include "app.h"
#include "module_info.h"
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
  for (; *s; ++s) {
    if (*s == ' ') key(a, 82);
    else if (*s == '-') { key(a, 31); key(a, 51); }
    else if (*s == '*') { key(a, 31); key(a, 71); }
    else if (*s == '^') { key(a, 31); key(a, 41); }
    else {
      if (*s >= '0' && *s <= '9') key(a, 31);
      char one[2] = {*s, 0};
      text(a, one);
    }
  }
  key(a, 4);
}
static void xeq(np_app *a, const char *s) {
  key(a, 32);
  alpha(a, s);
  sim_advance(a->sim, 100000);
  fprintf(stderr, "XEQ %s: %s\n", s, np_display_text(a));
}
static void number(np_app *a, const char *s) { text(a, s); }

static void expect_xy(np_app *a, uint64_t real, uint64_t imag) {
  uint64_t x, y;
  CHECK(sim_read_ram(a->sim, 3, &x));
  CHECK(sim_read_ram(a->sim, 2, &y));
  printf("X=%014llx Y=%014llx expected=%014llx/%014llx\n",
         (unsigned long long)x, (unsigned long long)y,
         (unsigned long long)real, (unsigned long long)imag);
  CHECK(x == real);
  CHECK(y == imag);
}
static unsigned polls[2][7], init_hits;
static FILE *poll_log;
static const char *phase = "boot";
static unsigned trace_count, clear_count;
static uint64_t read_index(np_app *a, const char *chip, const char *name, int index) {
  chip_t *c = sim_find_chip(a->sim, (char *)chip, 0);
  CHECK(c);
  int r = sim_find_register(a->sim, c, (char *)name);
  uint64_t value;
  CHECK(r >= 0 && sim_read_register(a->sim, c, r, index, &value));
  return value;
}
static uint64_t read_reg(np_app *a, const char *chip, const char *name) {
  return read_index(a, chip, name, 0);
}
static void observe(sim_t *sim, void *ref) {
  np_app *a = ref;
  unsigned pc = (unsigned)read_reg(a, "Nut", "pc");
  rom_word_t current_word;
  CHECK(sim_read_rom(sim, sim_effective_rom_bank(sim, pc), pc, &current_word));
  if (current_word == 0x3c8) ++clear_count;
  if (!strncmp(phase,"on",2) && (pc == 0x184 || pc == 0x185 || current_word == 0x3c8)) {
    fprintf(poll_log, "KEY %s pc=%04x clr_count=%u min_clr=%llu held_on=%llu key_down=%llu kb_state=%llu carry=%llu\n",
        phase, pc, clear_count,
        (unsigned long long)read_reg(a,"Nut","min_clrkey"),
        (unsigned long long)read_index(a,"Nut","held_keys",24),
        (unsigned long long)read_reg(a,"Nut","key_down"),
        (unsigned long long)read_reg(a,"Nut","kb_state"),
        (unsigned long long)read_reg(a,"Nut","carry"));
  }
  if (getenv("NP_41Z_TRACE") && !strncmp(phase, "on", 2) && trace_count++ < 30000) {
    char decoded[256];
    sim_disassemble_runtime(sim, 0, sim_effective_rom_bank(sim, pc), pc,
        read_reg(a,"Nut","inst_state"), read_reg(a,"Nut","carry"), 0, 0,
        decoded, sizeof decoded);
    fprintf(poll_log, "I %04x c=%014llx s=%04llx ret=%04llx %s\n", pc,
            (unsigned long long)read_reg(a,"Nut","c"),
            (unsigned long long)read_reg(a,"Nut","s"),
            (unsigned long long)read_index(a,"Nut","stack",0), decoded);
  }
  if (pc == 0x89c0) ++init_hits;
  unsigned page = pc >> 12, offset = pc & 0xfff;
  if ((page == 8 || page == 9) && offset >= 0xff4 && offset <= 0xffa) {
    ++polls[page-8][offset-0xff4];
    rom_word_t opcode;
    CHECK(sim_read_rom(sim, sim_effective_rom_bank(sim, pc), pc, &opcode));
    fprintf(poll_log, "%s pc=%04x word=%03x carry=%llu\n", phase, pc,
            opcode, (unsigned long long)read_reg(a, "Nut", "carry"));
  }
}
static void stage(np_app *a, const char *name) {
  phase = name;
  printf("STAGE %s awake=%llu lcd=%llu carry=%llu key_down=%llu held_on=%llu "
         "kb_state=%llu key_buf=%llu deep_poll=%u off_poll=%u cold_poll=%u init=%u text=[%s]\n",
         name, (unsigned long long)read_reg(a,"Nut","awake"),
         (unsigned long long)read_reg(a,"Coconut LCD","enable"),
         (unsigned long long)read_reg(a,"Nut","carry"),
         (unsigned long long)read_reg(a,"Nut","key_down"),
         (unsigned long long)read_index(a,"Nut","held_keys",24),
         (unsigned long long)read_reg(a,"Nut","kb_state"),
         (unsigned long long)read_reg(a,"Nut","key_buf"),
         polls[0][5], polls[1][3], polls[1][6], init_hits, np_display_text(a));
  fflush(stdout);
}
static void powerkey(np_app *a, unsigned hold, const char *name) {
  phase = name;
  clear_count = 0;
  sim_key(a->sim, 1, true);
  stage(a, name);
  sim_advance(a->sim, hold);
  sim_key(a->sim, 1, false);
  sim_advance(a->sim, 200000);
  stage(a, name);
}
int main(int argc, char **argv) {
  if ((argc != 4 && argc != 5) || (strcmp(argv[3], "cycle") && strcmp(argv[3], "cycle-again") && strcmp(argv[3], "cycle-retry") && strcmp(argv[3], "cycle-initialized") && strcmp(argv[3], "reciprocal") &&
                    strcmp(argv[3], "cubic") && strcmp(argv[3], "automatic")))
    return 2;
  np_app *a = np_open(argv[1]);
  CHECK(a);
  if (strcmp(argv[2], "missing")) CHECK(np_module_load(a, argv[2]));
  size_t size = np_module_report(a, NULL, 0) + 1;
  char *report = malloc(size);
  CHECK(report);
  np_module_report(a, report, size);
  FILE *f = fopen("module-report.txt", "w");
  CHECK(f);
  CHECK(fputs(report, f) >= 0);
  CHECK(!fclose(f));
  free(report);
  poll_log = fopen("poll-trace.txt", "w");
  CHECK(poll_log);
  sim_set_instruction_hook(a->sim, observe, a);
  sim_advance(a->sim, 200000);
  stage(a, "boot-settled");
  key(a, 44);
  stage(a, "cleared");
  if (!strncmp(argv[3], "cycle", 5)) {
    if (!strcmp(argv[3], "cycle-initialized")) xeq(a, "-HP 41Z");
    unsigned hold = argc == 5 ? (unsigned)strtoul(argv[4], NULL, 10) : 600;
    CHECK(hold > 0 && hold <= 10000);
    powerkey(a, hold, "off");
    powerkey(a, hold, "on");
    if (!strcmp(argv[3], "cycle-again") ||
        (!strcmp(argv[3], "cycle-retry") && !read_reg(a,"Coconut LCD","enable")))
      powerkey(a, hold, "on-again");
  }
  /* Manual p74: explicit recovery of the complex stack buffer. */
  if (strcmp(argv[3], "automatic") && strncmp(argv[3], "cycle", 5)) xeq(a, "-HP 41Z");
  stage(a, "application-start");
  if (!strncmp(argv[3], "cycle", 5)) {
    CHECK(read_reg(a,"Coconut LCD","enable") == 1);
    if (!strcmp(argv[2], "missing")) {
      number(a, "1"); key(a, 41); number(a, "2"); key(a, 61);
      expect_xy(a, 0x03000000000000ULL, 0);
      puts("PASS stock powercycle and arithmetic control");
      sim_set_instruction_hook(a->sim, NULL, NULL);
      fclose(poll_log);
      np_close(a);
      return 0;
    }
  }
  CHECK(np_state_save(a, "after-init.xml"));
  if (!strcmp(argv[3], "cubic")) {
    /* Manual p29: (1+2i)^3 = -11-2i. Keep the exact gate: do not hide
       the observed finite-precision residual by fitting a tolerance to it. */
    number(a, "2");
    key(a, 41);
    number(a, "1");
    xeq(a, "ZENTER^");
    number(a, "3");
    xeq(a, "Z^X");
    expect_xy(a, 0x91100000000001ULL, 0x92000000000000ULL);
    puts("PASS exact published cubic result");
    np_close(a);
    return 0;
  }
  number(a, "1"); key(a, 41); number(a, "0");
  xeq(a, "ZINV");
  expect_xy(a, 0, 0x91000000000000ULL);
  xeq(a, "LASTZ");
  expect_xy(a, 0, 0x01000000000000ULL);
  CHECK(np_state_save(a, "before-multiply.xml"));
  np_app *b = np_open(argv[1]);
  CHECK(b);
  CHECK(np_state_restore(b, "before-multiply.xml"));
  xeq(b, "Z*");
  expect_xy(b, 0x01000000000000ULL, 0);
  np_close(b);
  xeq(a, "Z*");
  expect_xy(a, 0x01000000000000ULL, 0);
  puts("PASS published reciprocal/LastZ/multiply/snapshot application");
  sim_set_instruction_hook(a->sim, NULL, NULL);
  fclose(poll_log);
  np_close(a);
  return 0;
}
