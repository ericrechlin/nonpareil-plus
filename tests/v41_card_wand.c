/* SPDX-License-Identifier: GPL-3.0-only */
/* 82104A card reader and 82153A wand with the original ROMs. See doc/native/v41-card-wand.md.
 *
 *   np-v41-card-wand-test <41xx.kml> <CARD-RDR.MOD> <WAND.MOD>
 *   np-v41-card-wand-test hepmem <41xx.kml> <HEPAX.MOD> <HEP-MEM.MOD> <HEP-2MEM.MOD>
 */
#include "app.h"
#include "hp41_power.h"
#include "hp41_ports.h"
#include "hp41_program.h"
#include "hp41_wand.h"
#include "memory_edit.h"
#include "module_info.h"
#include "paper_text.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <strings.h>
#include <unistd.h>

static np_app *cur;
#define CHECK(c)                                                               \
  do {                                                                         \
    if (!(c)) {                                                                \
      fprintf(stderr, "FAIL %d: %s; display=%s\n", __LINE__, #c,               \
              cur ? np_display_text(cur) : "-");                               \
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
/* In ALPHA mode HP-41 digit keys enter letters; a digit needs the gold shift. */
static void alpha_text(np_app *a, const char *s) {
  for (; *s; s++) {
    if (*s >= '0' && *s <= '9')
      key(a, 31);
    char one[2] = {*s, 0};
    text(a, one);
  }
}
static void xeq(np_app *a, const char *s) {
  key(a, 32); /* XEQ */
  key(a, 4);  /* ALPHA */
  alpha_text(a, s);
  key(a, 4);
  sim_advance(a->sim, 100000);
  fprintf(stderr, "XEQ %s: \"%s\"\n", s, np_display_text(a));
}
static uint64_t x_reg(np_app *a) {
  uint64_t x;
  CHECK(sim_read_ram(a->sim, 3, &x));
  return x;
}
static uint64_t cpu_value(np_app *a, const char *name) {
  chip_t *cpu = sim_get_next_chip(a->sim, NULL);
  int r = sim_find_register(a->sim, cpu, (char *)name);
  uint64_t v;
  CHECK(r >= 0);
  CHECK(sim_read_register(a->sim, cpu, r, 0, &v));
  return v;
}
static uint64_t awake(np_app *a) { return cpu_value(a, "awake"); }
static char *report(np_app *a) {
  size_t n = np_module_report(a, NULL, 0);
  char *b = malloc(n + 1);
  CHECK(b);
  np_module_report(a, b, n + 1);
  return b;
}
static void expect_modules(np_app *a) {
  char *r = report(a);
  CHECK(strstr(r, "[page E bank 1] * module: Card Reader"));
  CHECK(strstr(r, "30,11 E161 7CLREG"));
  CHECK(strstr(r, "30,02 E204 RDTA"));
  CHECK(strstr(r, "[page 8 bank 1] * module: Barcode Wand"));
  CHECK(strstr(r, "27,01 8C10 WNDDTA"));
  free(r);
}
/* Arithmetic through the keyboard proves the calculator is responsive. */
static void expect_responsive(np_app *a) {
  key(a, 44);
  text(a, "2");
  key(a, 41); /* ENTER */
  text(a, "3");
  key(a, 61); /* + */
  sim_advance(a->sim, 50000);
  CHECK(x_reg(a) == 0x05000000000000ULL);
}
/* A hardware-waiting ROM function (RDTA shows CARD, WNDDTA waits for a scan)
 * keeps the Nut polling, exactly as V41's empty 0xFC/0xFE handlers would. The
 * acceptance is that the wait is bounded: it is observed for a fixed cycle
 * budget, it must not stop the keyboard, and backarrow must return control. */
static void bounded(np_app *a, const char *fn) {
  xeq(a, fn);
  char prompt[64];
  snprintf(prompt, sizeof prompt, "%s", np_display_text(a));
  unsigned long long cycles = 0, self_end = 0;
  for (; cycles < 20000000ULL; cycles += 500000) {
    sim_advance(a->sim, 500000);
    if (awake(a) != 1 && !self_end)
      self_end = cycles + 500000;
  }
  fprintf(stderr, "%s prompt \"%s\"; busy polling ended by cycle %llu (0 = never); after 20M cycles awake=%llu display=\"%s\"\n",
          fn, prompt, self_end,
          (unsigned long long)awake(a), np_display_text(a));
  if (awake(a) == 0) /* powered off by the ROM's own timeout: switch on again */
    key(a, 1);
  key(a, 44);
  sim_advance(a->sim, 200000);
  expect_responsive(a);
  printf("PASS %s bounded: prompt \"%.12s\", %s within 20M cycles, keyboard returns control\n",
         fn, prompt, self_end ? "self-terminated" : "still polling");
}
static void card_functions(np_app *a) {
  /* 7CLREG: HP-67 CL REG equivalent through the actual card-reader ROM. */
  key(a, 44);
  text(a, "5");
  key(a, 33); /* STO */
  text(a, "00");
  key(a, 34); /* RCL */
  text(a, "00");
  CHECK(x_reg(a) == 0x05000000000000ULL);
  xeq(a, "7CLREG");
  key(a, 34);
  text(a, "00");
  CHECK(x_reg(a) == 0);
  printf("PASS 7CLREG cleared R00 (5 -> 0)\n");
  xeq(a, "7DSP2");
  key(a, 44);
  text(a, "1.23456");
  key(a, 41);
  sim_advance(a->sim, 50000);
  CHECK(!strncmp(np_display_text(a), " 1.23 ", 6)); /* sign column, two decimals */
  printf("PASS 7DSP2 display \"%s\"\n", np_display_text(a));
}

static uint64_t wand_flag(np_app *a) {
  return (cpu_value(a, "ext_flag") >> 2) & 1;
}

static void scan(np_app *a, np_wand_row row) {
  CHECK(sim_wand_scan(a->sim, row.bytes, row.count));
  CHECK(awake(a) && wand_flag(a));
  sim_advance(a->sim, 60000);
  CHECK(!wand_flag(a));
}

static void row_is(np_wand_row row, const char *bytes, unsigned count) {
  CHECK(row.count == count && !memcmp(row.bytes, bytes, count));
}

static void encoder(void) {
  row_is(np_wand_digit(1), "\x81", 1);
  row_is(np_wand_digit(13), "\xbd", 1);
  row_is(np_wand_key(NP_WAND_FUNCTION, 0x91), "\xa0\x91", 2);
  row_is(np_wand_key(NP_WAND_CHAR, 'A'), "\xa1\x81", 2);
  row_is(np_wand_key(NP_WAND_IND, 0), "\xa2\x80", 2);
  row_is(np_wand_xrom(27, 1), "\xce\xc1", 2);
  row_is(np_wand_direct(0x1e, (const uint8_t *)"FOO", 3), "\x43\x40\x1e" "FOO", 6);
  row_is(np_wand_number("3"), "\x0e\x63\xaa", 3);
  row_is(np_wand_number("12"), "\x8b\x61\x2a", 3);
  row_is(np_wand_text((const uint8_t *)"ABC", 3, false), "\x3a\x73" "ABC", 5);
  for (unsigned c = 0; c < 128; c++) {
    np_wand_row typed = np_wand_alpha(np_hp41_alpha_glyph(c), false);
    CHECK(typed.count == 3 && typed.bytes[2] == (c == 10 ? 0 : c));
    np_wand_row key = np_wand_key(NP_WAND_CHAR, c);
    CHECK(key.count == 2 && key.bytes[1] == (c & 15) + (c >> 4) * 32);
  }
  row_is(np_wand_alpha("xx̄", true), "\xfc\x82\x78\x02", 4);
  CHECK(np_wand_number("12345678901234567890123456789").count == SIM_WAND_MAX);
  CHECK(!np_wand_number("123456789012345678901234567890").count);
  CHECK(!np_wand_number("X").count && !np_wand_number("").count);
  const char *invalid[] = {"+", "-", ".", "E", "1e", "1e+", "1.2.3", "--1", "1+2", "1E2E3",
                           "1e100", "10E99", ".1e-99", "3 4", "1,234", "  "};
  for (size_t i = 0; i < sizeof invalid / sizeof invalid[0]; i++)
    CHECK(!np_wand_number(invalid[i]).count);
  CHECK(np_wand_number("0").count && np_wand_number("+.5").count && np_wand_number("3.").count);
  CHECK(np_wand_number("-2.25e-3").count && np_wand_number("10E98").count);
  row_is(np_wand_number("  12 \t"), "\x8b\x61\x2a", 3);
  np_wand_row spaced = np_wand_alpha(" 12 ", false);
  CHECK(spaced.count == 6 && !memcmp(spaced.bytes + 2, " 12 ", 4));
  CHECK(!np_wand_text((const uint8_t *)"123456789012345", 15, true).count);
  CHECK(!np_wand_digit(14).count && !np_wand_xrom(32, 0).count && !np_wand_xrom(1, 64).count);
}

/* A pending row belongs to the wand. Saving neither consumes it nor
   rearms it when the state is opened. The ROM and stack survive. */
static void pending(np_app *a, const char *state) {
  scan(a, np_wand_number("123"));
  uint64_t x = x_reg(a);
  np_wand_row row = np_wand_number("45678");
  CHECK(sim_wand_scan(a->sim, row.bytes, row.count));
  /* WAND 1F at page 8 has just read the first byte with C=DATA at 8A2D. */
  for (int i = 0; i < 10000 && cpu_value(a, "pc") != 0x8a2e; i++) sim_advance(a->sim, 1);
  CHECK(cpu_value(a, "pc") == 0x8a2e && wand_flag(a));
  CHECK(!sim_wand_scan(a->sim, row.bytes, row.count));
  CHECK(np_state_save(a, state) && wand_flag(a));
  sim_advance(a->sim, 60000);
  CHECK(!wand_flag(a) && x_reg(a) == 0x04567800000004ULL);
  CHECK(np_state_restore(a, state) && !wand_flag(a) && sim_wand_present(a->sim));
  CHECK(cpu_value(a, "pc") == 0x8a2e);
  sim_advance(a->sim, 60000);
  CHECK(!wand_flag(a) && x_reg(a) == x);
  puts("PASS save after byte one of four, live X=45678, restored X=123, no pending data");
}

/* Convert the decimal text shown to the user to a packed X register,
   independently of the encoder, the ROM and the display settings. */
static uint64_t expected_x(const char *s) {
  bool negative = *s == '-';
  s += negative;
  int point = strspn(s, "0123456789"), n = 0;
  char digits[32] = {0};
  while ((*s >= '0' && *s <= '9') || *s == '.') {
    CHECK(n < 30);
    if (*s != '.') digits[n++] = *s;
    s++;
  }
  int first = strspn(digits, "0");
  int exp = point - first - 1 + (*s == 'E' ? atoi(s + 1) : 0);
  CHECK(first < n && n - first <= 10 && exp >= -99 && exp <= 99);
  uint64_t x = negative ? 9 : 0;
  for (int i = first; i < first + 10; i++)
    x = (x << 4) | (i < n ? digits[i] - '0' : 0);
  if (exp < 0) exp += 1000;
  return (x << 12) | (exp / 100 << 8) | ((exp / 10 % 10) << 4) | (exp % 10);
}

static void constants(np_app *a) {
  char *rows = np_wand_tree(a, "constants");
  CHECK(rows && strstr(rows, "CODATA 2022") && strstr(rows, "IUPAC 2024"));
  unsigned count = 0;
  for (char *line = rows; *line;) {
    char *end = strchr(line, '\n');
    CHECK(end);
    *end = 0;
    if (*line == '2') {
      char *detail = strchr(line + 2, '\t') + 1;
      char *action = strchr(detail, '\t') + 1;
      CHECK(!*np_wand_send(a, action, ""));
      sim_advance(a->sim, 60000);
      if (x_reg(a) != expected_x(detail))
        fprintf(stderr, "%s, X=%014llx\n", line, (unsigned long long)x_reg(a));
      CHECK(!wand_flag(a) && x_reg(a) == expected_x(detail));
      count++;
    }
    line = end + 1;
  }
  CHECK(count == 150);
  free(rows);
  rows = np_wand_tree(a, "hydrogen");
  CHECK(rows && strstr(rows, "Hydrogen (H)\t1.0080 (conventional)") && !strstr(rows, "Helium"));
  free(rows);
  rows = np_wand_tree(a, "unitless");
  CHECK(rows && strstr(rows, "Golden ratio\t1.618033989\t") && !strstr(rows, "unitless"));
  free(rows);
  rows = np_wand_tree(a, "mol^-1");
  CHECK(rows && strstr(rows, "6.02214076E23 mol⁻¹"));
  free(rows);
  rows = np_wand_tree_for_font(a, "mol⁻¹", false);
  CHECK(rows && strstr(rows, "6.02214076E23 mol^-1"));
  free(rows);
  scan(a, np_wand_number("-1.234567891E-99"));
  CHECK(x_reg(a) == 0x91234567891901ULL);
  scan(a, np_wand_number("9.876543219E99"));
  CHECK(x_reg(a) == 0x09876543219099ULL);
  scan(a, np_wand_number("+.5"));
  CHECK(x_reg(a) == 0x05000000000999ULL);
  scan(a, np_wand_number(" -2.25e-3 "));
  CHECK(x_reg(a) == 0x92250000000997ULL);
  printf("PASS %u constants in X and full exponent range\n", count);
}

static void wand_functions(np_app *a, const char *state) {
  encoder();
  CHECK((np_capabilities(a) & NP_CAP_HP41_WAND) && !wand_flag(a));
  scan(a, np_wand_digit(3));
  CHECK(atoi(np_display_text(a)) == 3);
  scan(a, np_wand_digit(0));
  scan(a, np_wand_key(NP_WAND_FUNCTION, 0x91)); /* STO, then 00 */
  CHECK(strstr(np_display_text(a), "STO"));
  scan(a, np_wand_digit(0));
  scan(a, np_wand_digit(0));
  scan(a, np_wand_key(NP_WAND_FUNCTION, 0x59)); /* SIN 30 degrees */
  CHECK(x_reg(a) == 0x05000000000999ULL);
  np_wand_row recall = np_wand_direct(0x90, (const uint8_t[]){0}, 1);
  scan(a, recall);
  CHECK(atoi(np_display_text(a)) == 30);
  scan(a, np_wand_xrom(30, 11)); /* 7CLREG in the other plug-in ROM */
  scan(a, recall);
  CHECK(x_reg(a) == 0);
  puts("PASS digits, STO 00, SIN, direct RCL 00 and XROM 30,11");
  scan(a, np_wand_xrom(27, 1));
  CHECK(strstr(np_display_text(a), "SCAN DATA"));
  scan(a, np_wand_number("-2.5E+2"));
  CHECK(atoi(np_display_text(a)) == -250);
  scan(a, np_wand_number("2"));
  scan(a, np_wand_xrom(27, 2));
  CHECK(strstr(np_display_text(a), "SC TO"));
  scan(a, np_wand_number("123"));
  scan(a, np_wand_direct(0x90, (const uint8_t[]){2}, 1));
  CHECK(atoi(np_display_text(a)) == 123);
  scan(a, np_wand_xrom(27, 1));
  scan(a, np_wand_text((const uint8_t *)"HELLO", 5, false));
  scan(a, np_wand_text((const uint8_t *)"!", 1, true));
  char alpha[NP_MEM_ALPHA_CAPACITY + 1];
  CHECK(np_mem_alpha_read(a, alpha) == NP_MEM_OK && !strcmp(alpha, "HELLO!"));
  puts("PASS WNDDTA number and ALPHA, WNDDTX R02, text append");
  np_wand_row bad = np_wand_number("12");
  bad.bytes[0] ^= 1;
  CHECK(sim_wand_scan(a->sim, bad.bytes, bad.count));
  /* The error is transient. The wand then prompts to rescan. */
  for (unsigned i = 0; i < 600 && !strstr(np_display_text(a), "CKSUM ERR"); i++)
    sim_advance(a->sim, 100);
  CHECK(strstr(np_display_text(a), "CKSUM ERR"));
  printf("PASS ROM refused damaged scan: %s\n", np_display_text(a));
  sim_advance(a->sim, 60000);
  key(a, 44);
  pending(a, state);
  key(a, 1);
  sim_advance(a->sim, 100000);
  CHECK(np_hp41_is_off(a->sim));
  scan(a, np_wand_digit(5));
  printf("after scan from OFF: [%s]\n", np_display_text(a));
  CHECK(!np_hp41_is_off(a->sim) && atoi(np_display_text(a)) == 5);
  key(a, 44);
  scan(a, np_wand_number("30"));
  np_wand_row factorial = np_wand_key(NP_WAND_FUNCTION, 0x62);
  CHECK(sim_wand_scan(a->sim, factorial.bytes, factorial.count));
  for (int i = 0; i < 10000 && wand_flag(a); i++) sim_advance(a->sim, 1);
  sim_advance(a->sim, 1500);
  CHECK(awake(a) && !wand_flag(a) && x_reg(a) == 0x03000000000001ULL);
  scan(a, np_wand_number("83"));
  CHECK(atoi(np_display_text(a)) == 83 && !awake(a));
  puts("PASS input from OFF and while busy calculating factorial");
  /* A running program reaches WNDDTA after calculating 30 factorial.
     The wand can be scanned when the CPU is busy, before the prompt. */
  const uint8_t prog[] = {0xc0,0,0xf4,0,'F','O','O',0x14,0x12,0,0x85,
                          0xc0,0,0xf4,0,'B','A','R',0x13,0x10,0,0x62,0xa6,0xc1,0x85,0xc0,0,0x0d};
  CHECK(np_hp41_import_raw_bytes(a, prog, sizeof prog));
  char *tree = np_wand_tree(a, "");
  CHECK(tree && strstr(tree, "\tSTO\t") && strstr(tree, "\tSIN\t") && strstr(tree, "\tPACK\t"));
  CHECK(strstr(tree, "\tWNDDTA\tXROM 27,01") && strstr(tree, "\t7CLREG\tXROM 30,11"));
  CHECK(strstr(tree, "Reads programs and data from bar code."));
  CHECK(strstr(tree, "XEQ \"FOO\"") && strstr(tree, "GTO \"BAR\""));
  free(tree);
  tree = np_wand_tree(a, "wndd");
  CHECK(tree && strstr(tree, "WNDDTA") && strstr(tree, "WNDDTX") && !strstr(tree, "WNDTST"));
  free(tree);
  CHECK(*np_wand_send(a, "CEC1:OLD", "") && !wand_flag(a));
  CHECK(!*np_wand_send(a, "43401E464F4F:XEQ \"FOO\"", ""));
  sim_advance(a->sim, 60000);
  CHECK(atoi(np_display_text(a)) == 42);
  puts("PASS paper keyboard and live CAT 1/2, search and stale action rejected");
  np_wand_row xeq_foo = np_wand_direct(0x1e, (const uint8_t *)"FOO", 3);

  np_wand_row bar = np_wand_direct(0x1e, (const uint8_t *)"BAR", 3);
  CHECK(sim_wand_scan(a->sim, bar.bytes, bar.count));
  for (int i = 0; i < 10000 && wand_flag(a); i++) sim_advance(a->sim, 1);
  sim_advance(a->sim, 3000);
  CHECK(!wand_flag(a) && awake(a) && !strstr(np_display_text(a), "SCAN DATA"));
  scan(a, np_wand_number("83"));
  CHECK(atoi(np_display_text(a)) == 83 && !awake(a));
  scan(a, np_wand_direct(0x1d, (const uint8_t *)"FOO", 3));
  key(a, 3);
  scan(a, xeq_foo);
  uint8_t raw[128];
  size_t size = np_hp41_all_program_bytes(a, raw, sizeof raw);
  bool found = false;
  for (size_t i = 0; i + 5 <= size; i++)
    if (!memcmp(raw + i, "\x1e\xf3" "FOO", 5)) found = true;
  CHECK(found);
  key(a, 3);
  puts("PASS XEQ runs FOO, data during BAR, GTO and XEQ stored as a program line");
}

static char *next_leaf(char **cursor) {
  while (**cursor) {
    char *line = *cursor;
    *cursor = strchr(line, '\n');
    *(*cursor)++ = 0;
    if (strcmp(strrchr(line, '\t') + 1, "-")) return line;
  }
  return NULL;
}

/* Match both visible fields in order, with no missing or extra leaves. */
static void short_search(np_app *a, bool powers, const char *query) {
  char *all = np_wand_tree_for_font(a, "", powers);
  char *filtered = np_wand_tree_for_font(a, query, powers);
  CHECK(all && filtered);
  char *source = all, *results = filtered, *line;
  while ((line = next_leaf(&source))) {
    char *token = strrchr(line, '\t');
    char *p = line + 2;
    while (p < token && strncasecmp(p, query, strlen(query))) p++;
    if (p == token) continue;
    char *next = next_leaf(&results);
    if (!next || strcmp(line, next)) {
      fprintf(stderr, "Query [%s] expected [%s], got [%s]\n", query, line, next ? next : "");
      CHECK(false);
    }
  }
  CHECK(!next_leaf(&results));
  free(filtered);
  free(all);
}

static void wand_catalog(np_app *a) {
  const char *empty = "0\tMy programs\tCAT 1\t-\n1\tNo programs in memory\t\t!\n"
                      "0\tModule functions\tCAT 2\t-\n";
  char *rows = np_wand_tree(a, "");
  CHECK(rows && !strncmp(rows, empty, strlen(empty)));
  char *functions = strstr(rows, "0\tFunctions\tCAT 3\t-\n");
  char *numbers = strstr(rows, "0\tNumbers and keys\t\t-\n");
  CHECK(functions && numbers && functions < numbers && strstr(numbers, "\t7\t\tE7:7\n"));
  free(rows);

  /* PRGM, LBL "AB", 1, PRGM. There is no explicit END yet. */
  key(a, 3); key(a, 31); key(a, 33); key(a, 4); text(a, "ab"); key(a, 4);
  text(a, "1"); key(a, 3);
  rows = np_wand_tree(a, "");
  CHECK(rows && strstr(rows, "XEQ \"AB\"") && strstr(rows, "GTO \"AB\"") && !strstr(rows, "No programs"));
  free(rows);
  rows = np_wand_tree(a, "No programs");
  CHECK(rows && !*rows);
  free(rows);
  for (int powers = 0; powers <= 1; powers++) {
    for (const char *q = "ABCDEFGHIJKLMNOPQRSTUVWXYZ0123456789"; *q; q++)
      short_search(a, powers, (char[]){*q, 0});
    short_search(a, powers, "nu");
    short_search(a, powers, "un");
    short_search(a, powers, "⁻¹");
  }
  rows = np_wand_tree(a, "num");
  CHECK(rows && strstr(rows, "\t7\t\tE7:7\n"));
  free(rows);
  rows = np_wand_tree(a, "wan");
  CHECK(rows && strstr(rows, "\tWNDDTA\t"));
  free(rows);
  char error[256];
  CHECK(np_hp41_delete_program(a, 0, error, sizeof error));
  rows = np_wand_tree(a, "");
  CHECK(rows && !strncmp(rows, empty, strlen(empty)) && !strstr(rows, "XEQ \"AB\""));
  free(rows);
  const uint8_t unnamed[] = {0x11, 0x85, 0xc0, 0, 0x0d};
  CHECK(np_hp41_import_raw_bytes(a, unnamed, sizeof unnamed));
  rows = np_wand_tree(a, "CAT 1");
  CHECK(rows && strstr(rows, "\tNo global labels in memory\t\t!\n"));
  free(rows);
  CHECK(np_hp41_delete_program(a, 0, error, sizeof error));
  puts("PASS CAT 1 empty, keyed label, deletion and unnamed program, A-Z and 0-9 with both unit spellings");
}

static void label_names(np_app *a) {
  const uint8_t code[] = {0xc0,0,0xf3,0,'A',2,0x11,0,0x85,
                          0xc0,0,0xf3,0,'A','?',0x12,0,0x85,
                          0xc0,0,0xf3,0,'B',0,0x13,0,0x85,
                          0xc0,0,0xf3,0,'B',10,0x14,0,0x85,0xc0,0,0x0d};
  CHECK(np_hp41_import_raw_bytes(a, code, sizeof code));
  char *tree = np_wand_tree(a, "CAT 1");
  CHECK(tree && strstr(tree, "A1401E4102:XEQ \"Ax̄\"") && strstr(tree, "DE401E413F:XEQ \"A?\""));
  CHECK(strstr(tree, "A0401D4102:GTO \"Ax̄\"") && strstr(tree, "DD401D413F:GTO \"A?\""));
  CHECK(strstr(tree, "XEQ \"B◆\" [4200]") && strstr(tree, "XEQ \"B◆\" [420A]"));
  free(tree);
  puts("PASS distinct CAT 1 labels and tokens");
}

/* Read M directly. The text accessor omits nulls, and a starburst on the
   display cannot tell us which of the 48 printer characters was scanned. */
static void character_keys(np_app *a) {
  char *tree = np_wand_tree(a, "Characters");
  CHECK(tree);
  char *cursor = tree;
  bool seen[128] = {false};
  unsigned plain = 0, figures = 0, stars = 0;
  key(a, 4); /* ALPHA */
  for (int i = 0; i < 128; i++) {
    char *line = next_leaf(&cursor);
    CHECK(line);
    char *detail = strstr(line, "\tCharacter ");
    unsigned c;
    CHECK(detail && sscanf(detail, "\tCharacter %u", &c) == 1 && c < 128 && !seen[c]);
    seen[c] = true;
    np_wand_row row = np_wand_key(NP_WAND_CHAR, c);
    char token[80];
    const char *name = c == 0 ? "Backspace" : c == 127 ? "Append" :
                       c == ' ' ? "Space" : np_hp41_alpha_glyph(c);
    CHECK(!strncmp(line + 2, name, strlen(name)) && line[2 + strlen(name)] == '\t');
    snprintf(token, sizeof token, "%02X%02X:%s", row.bytes[0], row.bytes[1], name);
    char *action = strrchr(line, '\t');
    CHECK(action && !strcmp(action + 1, token));
    *action++ = 0;

    key(a, 31); key(a, 44); /* CLA */
    key(a, 11); /* A */
    CHECK(!*np_wand_send(a, action, ""));
    sim_advance(a->sim, 60000);
    uint64_t m;
    CHECK(!wand_flag(a) && sim_read_ram(a->sim, 5, &m));
    CHECK(m == (c == 0 ? 0 : c == 127 ? 'A' : 0x4100u + c));
    const char *note = "";
    if ((a->display[1] & 0x3fff) == 0x3fff) {
      note = "  LCD star";
      stars++;
    } else if (c == 1 || (c >= 4 && c <= 6)) {
      note = "  LCD figure";
      figures++;
    } else if (c != 0 && c != 127) {
      CHECK(i == (int)plain);
      plain++;
    }
    char expected[48];
    snprintf(expected, sizeof expected, "\tCharacter %03u%s", c, note);
    CHECK(!strcmp(expected, detail));
  }
  CHECK(!next_leaf(&cursor) && plain == 74 && stars == 48 && figures == 4);
  free(tree);
  puts("PASS 128 Wand keys in ALPHA, plain characters first, 48 LCD stars and 4 figures");
}

static uint64_t r00(np_app *a) {
  uint64_t partition, value;
  CHECK(sim_read_ram(a->sim, 13, &partition));
  CHECK(sim_read_ram(a->sim, (partition >> 12) & 0xfff, &value));
  return value;
}

static void action(np_app *a, const char *name, char result[256]) {
  char *tree = np_wand_tree(a, name);
  CHECK(tree);
  char *line = strstr(tree, name);
  CHECK(line && strstr(line, "XROM 30,11"));
  char *token = strchr(line, '\t');
  CHECK(token && (token = strchr(token + 1, '\t')));
  token++;
  size_t n = strcspn(token, "\n");
  CHECK(n && n < 256);
  memcpy(result, token, n);
  result[n] = 0;
  if (!strcmp(result, "!")) CHECK(strstr(line, "comes first"));
  free(tree);
}

/* The 41 can only see the two bytes 4F 8B. Installing a different XROM 30
   can turn a countries lookup into a register clear, and vice versa. */
static int duplicate(const char *kml, const char *countries, const char *wand, const char *reader) {
  np_app *a = cur = np_open(kml);
  char why[256], clear[256], lookup[256], hidden[256];
  CHECK(a && np_module_install(a, wand, 2, why, sizeof why));
  CHECK(np_module_install(a, reader, 4, why, sizeof why));
  sim_advance(a->sim, 200000);
  key(a, 44);
  action(a, "7CLREG", clear);
  CHECK(np_module_install(a, countries, 1, why, sizeof why));
  sim_advance(a->sim, 200000);
  key(a, 44);
  text(a, "5"); key(a, 33); text(a, "00");
  uint64_t five = 0x05000000000000ULL;
  CHECK(r00(a) == five);
  action(a, "AMERY", lookup);
  action(a, "7CLREG", hidden);
  CHECK(!strncmp(lookup, "4F8B", 4) && !strcmp(hidden, "!"));
  CHECK(*np_wand_send(a, hidden, "") && *np_wand_send(a, clear, "") && !wand_flag(a));
  CHECK(!*np_wand_send(a, lookup, ""));
  sim_advance(a->sim, 100000);
  printf("XROM 30,11 with both modules: [%s] R00=%014llX\n", np_display_text(a), (unsigned long long)r00(a));
  CHECK(!wand_flag(a) && r00(a) == five);
  CHECK(np_module_remove_checked(a, 1, why, sizeof why));
  sim_advance(a->sim, 200000);
  CHECK(*np_wand_send(a, lookup, "") && !wand_flag(a) && r00(a) == five);
  action(a, "7CLREG", clear);
  CHECK(!*np_wand_send(a, clear, ""));
  sim_advance(a->sim, 100000);
  CHECK(!wand_flag(a) && r00(a) == 0);
  puts("PASS XROM 30,11 priority, disabled and stale scans, R00 kept until 7CLREG");
  wand_catalog(a);
  label_names(a);
  character_keys(a);
  np_close(a);
  cur = NULL;
  return 0;
}

static int hepmem(int argc, char **argv) {
  if (argc != 6)
    return 2;
  for (int alone = 0; alone < 2; alone++) {
    np_app *a = np_open(argv[2]);
    cur = a;
    CHECK(a);
    for (int m = 4; m <= 5; m++) {
      if (!alone)
        CHECK(np_module_load(a, argv[3]));
      bool ok = np_module_load(a, argv[m]);
      printf("HEPMEM %s %s: %s\n", alone ? "alone" : "after-HEPAX",
             strrchr(argv[m], '/') ? strrchr(argv[m], '/') + 1 : argv[m],
             ok ? "LOADED" : "REJECTED");
      np_close(a);
      a = np_open(argv[2]);
      cur = a;
      CHECK(a);
    }
    np_close(a);
  }
  cur = NULL;
  return 0;
}

int main(int argc, char **argv) {
  if (argc == 6 && !strcmp(argv[1], "duplicate"))
    return duplicate(argv[2], argv[3], argv[4], argv[5]);
  if (argc > 1 && !strcmp(argv[1], "hepmem"))
    return hepmem(argc, argv);
  if (argc != 4)
    return 2;
  char dir[] = "/tmp/np-card-wand-XXXXXX";
  CHECK(mkdtemp(dir));
  char lod[512], state[512];
  snprintf(lod, sizeof lod, "%s/card-wand.lod", dir);
  snprintf(state, sizeof state, "%s/card-wand.xml", dir);

  np_app *a = np_open(argv[1]);
  cur = a;
  CHECK(a);
  CHECK(!sim_wand_present(a->sim) && !sim_wand_scan(a->sim, (const uint8_t[]){0x81}, 1));
  CHECK(np_module_load(a, argv[2]));
  CHECK(np_module_load(a, argv[3]));
  expect_modules(a);
  printf("PASS card reader page E (XROM 30, 37 fns) and wand page 8 (XROM 27) admitted\n");
  sim_advance(a->sim, 200000);
  key(a, 44);
  wand_functions(a, state);
  if (strstr(argv[1], "41cv")) constants(a);
  card_functions(a);
  bounded(a, "RDTA");
  bounded(a, "WNDDTA");

  CHECK(np_state_save(a, state));
  np_app *b = np_open(argv[1]);
  cur = b;
  CHECK(b);
  CHECK(np_state_restore(b, state));
  expect_modules(b);
  sim_advance(b->sim, 200000);
  expect_responsive(b);
  np_close(b);
  printf("PASS native state save/restore keeps both modules\n");

  cur = a;
  key(a, 44);
  CHECK(np_hp41_export_lod(a, lod));
  np_close(a);
  np_app *c = np_open(argv[1]);
  cur = c;
  CHECK(c);
  CHECK(np_hp41_import_lod(c, lod));
  expect_modules(c);
  sim_advance(c->sim, 200000);
  key(c, 44);
  card_functions(c);
  np_close(c);
  printf("PASS V41 LOD export/import keeps both modules and card-reader functions\n");
  cur = NULL;
  char cleanup[600];
  snprintf(cleanup, sizeof cleanup, "rm -rf '%s'", dir);
  if (system(cleanup) != 0)
    fprintf(stderr, "warning: could not remove %s\n", dir);
  return 0;
}
