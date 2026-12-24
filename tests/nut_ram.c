/* SPDX-License-Identifier: GPL-2.0-or-later */
/* The Nut RAM Editor's tree, tags and edits, against the
   real ROMs; HEPAX RAM in it.
   Usage: np-nut-ram-test <faceplates folder> [HEPAX.MOD] */
#include "nut_ram.h"
#include "user_registers.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

static int failures;
static const char *current = "";
static bool check(bool ok, const char *what) {
  if (!ok) {
    failures++;
    printf("%s: FAIL %s\n", current, what);
  }
  return ok;
}

static void parsers(void) {
  current = "parse";
  uint64_t v = 0;
  char why[160];
  check(np_nut_ram_parse("01 23 45 67 89 AB CD", &v, why, sizeof why) && v == UINT64_C(0x0123456789abcd),
        "spaced bytes");
  check(np_nut_ram_parse("0123456789abcd", &v, why, sizeof why) && v == UINT64_C(0x0123456789abcd),
        "lower case, no spaces");
  check(!np_nut_ram_parse("01 23 45 67 89 AB C", &v, why, sizeof why) && strstr(why, "14 hexadecimal"),
        "13 digits refused");
  check(!np_nut_ram_parse("01 23 45 67 89 AB CD E", &v, why, sizeof why) && strstr(why, "14 hexadecimal"),
        "15 digits refused");
  check(!np_nut_ram_parse("01 23 45 67 89 AB CG", &v, why, sizeof why) && strstr(why, "hexadecimal digits"),
        "G refused");
  char bytes[24];
  np_nut_ram_bytes(UINT64_C(0x0123456789abcd), bytes);
  check(!strcmp(bytes, "01 23 45 67 89 AB CD"), "bytes text");
  printf("parsers %s\n", failures ? "FAIL" : "PASS");
}

static np_app *a;
static np_nut_ram_node *nodes;
static size_t count;
static void key(int code) {
  sim_key(a->sim, code, true);
  sim_advance(a->sim, 4000);
  sim_key(a->sim, code, false);
  sim_advance(a->sim, 60000);
}
static void keys(const int *seq) {
  for (; *seq; seq++)
    key(*seq);
}
static void wait_long(void) {
  for (int i = 0; i < 200; i++)
    sim_advance(a->sim, 100000);
}
static const char *lcd(void) {
  static char out[64];
  const char *p = np_display_text(a);
  while (*p == ' ')
    p++;
  snprintf(out, sizeof out, "%s", p);
  size_t n = strlen(out);
  while (n && out[n - 1] == ' ')
    out[--n] = 0;
  return out;
}
static void reread(void) {
  free(nodes);
  nodes = np_nut_ram_read(a, &count);
  check(nodes && count, "read the tree");
}
static const np_nut_ram_node *reg(unsigned address) {
  for (size_t i = 0; nodes && i < count; i++)
    if (nodes[i].kind == NP_NUT_RAM_REGISTER && nodes[i].address == address)
      return &nodes[i];
  return NULL;
}
/* The group a register is in. */
static const char *group_of(unsigned address) {
  const char *g = "";
  for (size_t i = 0; nodes && i < count; i++) {
    if (nodes[i].kind == NP_NUT_RAM_GROUP)
      g = nodes[i].label;
    if (nodes[i].kind == NP_NUT_RAM_REGISTER && nodes[i].address == address)
      return g;
  }
  return "(none)";
}
static void tagged(unsigned address, const char *want) {
  const np_nut_ram_node *n = reg(address);
  char what[512];
  snprintf(what, sizeof what, "%03X tag [%s], expected [%s]", address, n ? n->label : "(no row)", want);
  check(n && !strcmp(n->label, want), what);
}
static void tag_has(unsigned address, const char *want) {
  const np_nut_ram_node *n = reg(address);
  char what[512];
  snprintf(what, sizeof what, "%03X tag [%s] lacks [%s]", address, n ? n->label : "(no row)", want);
  check(n && strstr(n->label, want), what);
}
static void in_group(unsigned address, const char *want) {
  char what[512];
  snprintf(what, sizeof what, "%03X in [%s], expected [%s]", address, group_of(address), want);
  check(!strcmp(group_of(address), want), what);
}
static void value(unsigned address, uint64_t want) {
  const np_nut_ram_node *n = reg(address);
  char what[96];
  snprintf(what, sizeof what, "%03X value %014llX", address, n ? (unsigned long long)n->value : 0ULL);
  check(n && n->value == want, what);
}
static bool group_listed(const char *want) {
  for (size_t i = 0; nodes && i < count; i++)
    if (nodes[i].kind == NP_NUT_RAM_GROUP && !strcmp(nodes[i].label, want))
      return true;
  return false;
}
static void shows(const char *want, const char *what) {
  char text[160];
  snprintf(text, sizeof text, "%s: LCD [%s], expected [%s]", what, lcd(), want);
  check(!strcmp(lcd(), want), text);
}
static bool open_model(const char *root, const char *id) {
  char path[1024];
  snprintf(path, sizeof path, "%s/%s-adaptive/%s.kml", root, id, id);
  current = id;
  free(nodes);
  nodes = NULL;
  a = np_open(path);
  if (!check(a != NULL, "open"))
    return false;
  sim_advance(a->sim, 200000);
  if (id[0] == '1') { /* Voyagers start switched off */
    key(41);
    key(35); /* clear Pr Error */
  }
  return true;
}

static void voyager_15c(const char *root) {
  if (!open_model(root, "15c"))
    return;
  int before = failures;
  keys((int[]){38, 36, 39, 42, 23, 11, 0}); /* 2 ENTER 3 f DIM A */
  keys((int[]){38, 36, 38, 42, 23, 12, 0}); /* 2 ENTER 2 f DIM B */
  keys((int[]){42, 16, 37, 17, 44, 11, 0}); /* f MATRIX 1, 7 STO A: a1,1 */
  keys((int[]){38, 44, 47, 39, 44, 37, 19, 44, 11, 0}); /* R0=2 R1=3, 9 STO A: a2,3 */
  reread();
  check(!reg(0x0b) && reg(0x0a) && reg(0xc0) && !reg(0xbf), "installed registers only");
  in_group(0xd2, "Matrix A (2×3) (D7–D2)");
  tagged(0xd2, "a1,1");
  tagged(0xd4, "a1,3");
  tagged(0xd7, "a2,3");
  value(0xd2, UINT64_C(0x07000000000000));
  value(0xd7, UINT64_C(0x09000000000000));
  in_group(0xd8, "Matrix B (2×2) (DB–D8)");
  tagged(0xdb, "b2,2");
  in_group(0xd1, "Data (D1–C0)");
  tagged(0xc0, "R2, n (Σ)");
  tagged(0xd1, "R.9");
  in_group(0x10, "Data/Index (12–10)");
  tagged(0x10, "R0");
  tagged(0x11, "R1");
  tagged(0x12, "I");
  tag_has(0x13, "Last X");
  in_group(0x00, "Stack (02–00)");
  tagged(0x00, "Y");
  tagged(0x02, "T");
  in_group(0xff, "Free (uncommitted) (FF–DC)");
  check(group_listed("Display/Scratch (0A–03)"), "Display/Scratch group");
  /* Empty registers: collapsed runs, but every register is listed. */
  size_t registers = 0, runs = 0;
  for (size_t i = 0; i < count; i++) {
    registers += nodes[i].kind == NP_NUT_RAM_REGISTER;
    runs += nodes[i].kind == NP_NUT_RAM_EMPTY;
  }
  check(registers == 11 + 11 + 64, "every installed register is listed");
  check(runs > 0, "empty runs");
  for (size_t i = 0; i + 1 < count; i++)
    if (nodes[i].kind == NP_NUT_RAM_EMPTY)
      check(nodes[i + 1].depth == 2 && nodes[i + 1].value == 0, "a run holds empty registers");
  /* Complex mode allocates the imaginary stack below the data registers. */
  key(42), key(25); /* f I */
  reread();
  in_group(0xc0, "Imaginary stack (Complex mode) (C4–C0)");
  tagged(0xc0, "Im Last X");
  tagged(0xc4, "Im X"); /* zero, yet listed by name rather than folded */
  tagged(0x15, "Pointers: data start; ends of data and matrices A–E");
  in_group(0xd7, "Matrix A (2×3) (DC–D7)");
  tagged(0xd7, "a1,1");
  value(0xd7, UINT64_C(0x07000000000000));
  keys((int[]){43, 28, 18, 0}); /* g CF 8 */
  /* A program occupies the top. */
  keys((int[]){43, 31, 42, 21, 11, 38, 30, 43, 32, 43, 31, 0}); /* LBL A 2 - RTN */
  reread();
  in_group(0xff, "PRGM (FF)");
  in_group(0xfe, "Free (uncommitted) (FE–DC)");
  /* Edits: R0 = 4.2 through RAM; the report reads it back. */
  char why[160] = "";
  check(np_nut_ram_set(a, 0x10, "04 20 00 00 00 00 00", why, sizeof why), "set R0");
  char *fields = np_register_fields(a);
  check(fields && strstr(fields, "R\tR0\t4.2000\n"), "R0 reads 4.2000");
  free(fields);
  uint64_t r1 = 0;
  sim_read_ram(a->sim, 0x11, &r1);
  check(!np_nut_ram_set(a, 0x11, "04 20 00 00", why, sizeof why) && strstr(why, "14 hexadecimal"),
        "short value refused");
  uint64_t after = 0;
  sim_read_ram(a->sim, 0x11, &after);
  check(after == r1, "a refused edit writes nothing");
  check(!np_nut_ram_set(a, 0x0b, "00 00 00 00 00 00 00", why, sizeof why) && strstr(why, "not installed"),
        "missing register refused");
  char *text = np_nut_ram_text(a);
  check(text && strstr(text, "0\tG\t-\t-\tMatrix A (2×3) (D7–D2)\n") &&
            strstr(text, "1\tR\tD2\t07 00 00 00 00 00 00\ta1,1\n"),
        "text listing");
  free(text);
  /* SOLVE A from 1 and 10: five registers above the pool; the root is 2. */
  keys((int[]){37, 36, 37, 47, 42, 10, 11, 0});
  wait_long();
  reread();
  in_group(0xc0, "SOLVE (C4–C0)");
  tagged(0xc1, "SOLVE: latest estimate");
  tagged(0xc4, "SOLVE: next estimate (the root when done)");
  value(0xc4, UINT64_C(0x02000000000000));
  /* SF 8 after a finished SOLVE reuses its five for the imaginary stack. */
  keys((int[]){43, 27, 18, 0}); /* g SF 8 */
  reread();
  in_group(0xc0, "Imaginary stack (Complex mode) (C4–C0)");
  /* SOLVE in Complex mode: SOLVE from the pool up, the imaginary stack just
     below the data. */
  keys((int[]){37, 36, 37, 47, 42, 10, 11, 0});
  wait_long();
  reread();
  in_group(0xc0, "SOLVE (C4–C0)");
  in_group(0xc5, "Imaginary stack (Complex mode) (C9–C5)");
  tagged(0xc9, "Im X");
  tagged(0xc4, "SOLVE: next estimate (the root when done)");
  keys((int[]){43, 28, 18, 0}); /* g CF 8 */
  printf("15c Nut RAM %s\n", before == failures ? "PASS" : "FAIL");
}

static void voyager_12c(const char *root) {
  if (!open_model(root, "12c"))
    return;
  int before = failures;
  reread();
  tagged(0xef, "n");
  tagged(0xee, "i");
  tagged(0xed, "PV");
  tagged(0xec, "PMT");
  tagged(0xeb, "FV");
  tag_has(0xea, "Last X");
  tagged(0xe7, "Nj");
  tagged(0xe6, "R0");
  tag_has(0xe0, "R1");
  in_group(0xff, "Scratch (FF)");
  in_group(0xe0, group_of(0xef));
  check(!strncmp(group_of(0xe0), "Data (", 6), "TVM registers are in Data");
  printf("12c Nut RAM %s\n", before == failures ? "PASS" : "FAIL");
}

static void voyager_16c(const char *root) {
  if (!open_model(root, "16c"))
    return;
  int before = failures;
  keys((int[]){24, 38, 47, 42, 44, 23, 0}); /* DEC 20 f WSIZE, HEX */
  reread();
  /* 20-bit registers: five nibbles each from E0; R2 straddles E0/E1. */
  in_group(0xe0, group_of(0xe1));
  check(!strncmp(group_of(0xe0), "Data (", 6), "integer pool is Data");
  tagged(0xe0, "R2 bits 15–0 (nibbles 13–10), R1 (nibbles 9–5), R0 (nibbles 4–0)");
  tag_has(0xe1, "R2 bits 19–16 (nibble 0)");
  tag_has(0xe1, "R3 (nibbles 5–1)");
  tagged(0xfd, "I");
  tag_has(0xfe, "I bits 63–56 (nibbles");
  tagged(0x00, "Y");
  in_group(0xfd, "Index (FD)");
  /* Fifteen program lines, then GTO .003: FE keeps the program's end while
     FF follows the current line, and PRGM still spans all three registers. */
  keys((int[]){43, 31, 37, 37, 37, 37, 37, 37, 37, 37, 37, 37, 37, 37, 37, 37, 37, 43, 31, 0});
  keys((int[]){22, 48, 47, 47, 39, 0});
  reread();
  in_group(0xfa, "PRGM (FC–FA)");
  tag_has(0xfe, "Program end: lowest program register, lines in it");
  tagged(0xff, "Current program line: register, byte");
  printf("16c Nut RAM %s\n", before == failures ? "PASS" : "FAIL");
}

static void hp41(const char *root) {
  if (!open_model(root, "41cx"))
    return;
  int before = failures;
  /* "AB" 5 XEQ "CRFLD": a five-register data file in X-Memory. */
  keys((int[]){4, 11, 12, 4, 63, 32, 4, 13, 52, 21, 33, 14, 4, 0});
  wait_long();
  /* Plug a second X-Memory block in, as a module would. */
  check(sim_create_ram(a->sim, 0x201, 239), "install X-Memory 1 RAM");
  reread();
  in_group(0x003, "Status (first page) (00F–000)");
  tagged(0x003, "X");
  tagged(0x00d, "c");
  tag_has(0x0bf, "File AB (data, 5 registers)");
  check(!strncmp(group_of(0x0bf), "X-Functions (0BF–040)", 21), "X-Functions group");
  in_group(0x2ef, "X-Memory 1 (2EF–201)");
  check(!reg(0x200) && !reg(0x2f0), "outside X-Memory 1");
  uint64_t c = 0;
  sim_read_ram(a->sim, 0x00d, &c);
  unsigned data = (unsigned)(c >> 12) & 0xfff;
  tagged(data, "R00");
  tagged(data + 11, "R11, Σx");
  tagged(data + 16, "R16, n (Σ)");
  check(!strncmp(group_of(data), "Data (", 6), "R00 is Data");
  check(!strncmp(group_of(data - 1), "PRGM (", 6) || !strncmp(group_of(data - 1), "Free", 4),
        "below R00");
  /* Set X: the idle HP-41 redraws its display. */
  char why[160] = "";
  check(np_nut_ram_set(a, 0x003, "01 50 00 00 00 00 00", why, sizeof why), "set X");
  shows("1.5000", "LCD after editing X");
  char *fields = np_register_fields(a);
  check(fields && strstr(fields, "S\tX\t1.5000\n"), "X reads 1.5000");
  free(fields);
  printf("41cx Nut RAM %s\n", before == failures ? "PASS" : "FAIL");
}

/* HEPAX's two RAM pages, below the Nut RAM. */
static void hepax(const char *hepax_mod) {
  int before = failures;
  current = "41cx HEPAX";
  if (!check(np_module_load(a, hepax_mod), "load HEPAX"))
    return;
  sim_advance(a->sim, 200000);
  reread();
  const np_nut_ram_node *page = NULL, *row = NULL;
  int pages = 0;
  bool after_nut = true;
  for (size_t i = 0; nodes && i < count; i++) {
    if (nodes[i].kind == NP_NUT_RAM_MODULE && pages++ == 0)
      page = &nodes[i];
    if (page && nodes[i].kind == NP_NUT_RAM_REGISTER)
      after_nut = false;
    if (page && !row && nodes[i].kind == NP_NUT_RAM_WORDS && nodes[i].block == 0)
      row = &nodes[i];
  }
  check(pages == 2, "two HEPAX RAM pages");
  check(after_nut, "below the Nut RAM");
  if (!check(page && row, "a page and a row"))
    return;
  check(!strncmp(page->label, "Standard HEPAX Module: RAM page ", 32), page->label);
  check((row->address & 0xfff) == 0xff8, "the top row first");
  unsigned address = row->address;
  char why[160] = "";
  check(np_nut_ram_set_words(a, 0, address, "001 2 03 3ff 100 0 0 1A2", why, sizeof why), why);
  uint16_t words[8] = {0};
  check(np_nut_ram_row(a, 0, address, words) && words[0] == 1 && words[3] == 0x3ff && words[7] == 0x1a2,
        "row written");
  check(np_nut_ram_set_words(a, 0, address, "0000000000000000000003FF", why, sizeof why) &&
        np_nut_ram_row(a, 0, address, words) && words[0] == 0 && words[7] == 0x3ff,
        "24 digits run together");
  check(!np_nut_ram_set_words(a, 0, address, "000 400 0 0 0 0 0 0", why, sizeof why) && strstr(why, "3FF"),
        "400 refused");
  check(!np_nut_ram_set_words(a, 0, address, "000 001", why, sizeof why) && strstr(why, "exactly 8"),
        "two words refused");
  check(!np_nut_ram_set_words(a, 0, address, "0001 0 0 0 0 0 0 0", why, sizeof why) && strstr(why, "exactly 8"),
        "four digits refused");
  check(np_nut_ram_row(a, 0, address, words) && words[7] == 0x3ff, "nothing written when refused");
  char *text = np_nut_ram_text(a);
  char want[64];
  snprintf(want, sizeof want, "\tW\t0:%04X\t000 000 000 000 000 000 000 3FF\t", address);
  check(text && strstr(text, want), "word row in the text");
  free(text);
  printf("41cx HEPAX RAM %s\n", before == failures ? "PASS" : "FAIL");
}

static void unsupported(const char *root) {
  if (!open_model(root, "25"))
    return;
  int before = failures;
  check(!np_nut_ram_supported(a), "HP-25 has no Nut RAM");
  size_t n = 1;
  check(!np_nut_ram_read(a, &n) && n == 0, "no tree");
  char why[160] = "";
  check(!np_nut_ram_set(a, 0, "00 00 00 00 00 00 00", why, sizeof why) && strstr(why, "no Nut RAM"),
        "refused");
  printf("25 unsupported %s\n", before == failures ? "PASS" : "FAIL");
}

int main(int argc, char **argv) {
  if (argc < 2) {
    fprintf(stderr, "usage: %s FACEPLATES\n", argv[0]);
    return 2;
  }
  parsers();
  voyager_15c(argv[1]);
  voyager_12c(argv[1]);
  voyager_16c(argv[1]);
  hp41(argv[1]);
  if (argc > 2)
    hepax(argv[2]);
  unsupported(argv[1]);
  free(nodes);
  printf("%s (%d failures)\n", failures ? "FAIL" : "PASS", failures);
  return failures ? 1 : 0;
}
