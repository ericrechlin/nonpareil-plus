/* SPDX-License-Identifier: GPL-2.0-or-later */
/* The 16C+ firmware (ncd/16c/16c-plus.patch): word sizes up to
   128 bits through the 16C face.  np-voyager-plus-test CALCULATORS
   Every expected value is computed here with unsigned __int128, not read from
   the ROM.  Hex results are read through WINDOW (f ENTER n), eight digits a
   window, as the 16C shows a word longer than its display.  Operands are
   chosen to fit the signed range, so no overflow rule is involved.  The same
   cases at word sizes 64 and 16 check the original behaviour is intact. */
#include "test_model_face.h"
#include "firmware.h"
#include <ctype.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

typedef unsigned __int128 u128;
static int failures, checks;
#define CHECK(cond, ...) do { checks++; if (!(cond)) { fprintf(stderr, "FAIL: " __VA_ARGS__); fputc('\n', stderr); failures++; } } while (0)

static void tick(np_app *a, double s) {
  while (s > 0) { double f = s > 0.016 ? 0.016 : s; np_tick(a, f); s -= f; }
}
static void key(np_app *a, int c) {
  sim_key(a->sim, c, true); tick(a, 0.15);
  sim_key(a->sim, c, false); tick(a, 0.4);
}
enum { F = 42, G = 43, ENTER = 36, STO = 44, PLUS = 40, MINUS = 30, TIMES = 20, DIVIDE = 10,
       HEX = 23, DEC = 24, CHS = 49 };
static const int digit_key[16] = {47, 37, 38, 39, 27, 28, 29, 17, 18, 19, 11, 12, 13, 14, 15, 16};

/* Run until the display has held one non-blank text for 1.5 emulated seconds
   (a 128-bit multiply or divide takes the 16C many seconds). */
static void settle(np_app *a) {
  char last[64] = "";
  double same = 0;
  for (double t = 0; t < 120 && same < 1.5; t += 0.1) {
    tick(a, 0.1);
    const char *s = np_display_text(a);
    if (!strcmp(s, last) && strspn(s, " ") != strlen(s)) same += 0.1; else { same = 0; snprintf(last, sizeof last, "%s", s); }
  }
}
static void type_hex(np_app *a, u128 v) {
  char d[40]; int n = 0;
  do { d[n++] = (char)(v & 15); v >>= 4; } while (v);
  while (n) key(a, digit_key[(int)d[--n]]);
}
static void type_dec(np_app *a, unsigned v) {
  char t[16]; snprintf(t, sizeof t, "%u", v);
  for (char *p = t; *p; p++) key(a, digit_key[*p - '0']);
}
static void set_wsize(np_app *a, unsigned bits) {
  key(a, 35); key(a, DEC);
  type_dec(a, bits == 64 ? 0 : bits);
  key(a, F); key(a, STO);
  tick(a, 8.0);               /* the display may keep its old text meanwhile */
  key(a, HEX);
}
/* The hex digits on the display (the text before the "h" annunciator). */
static void digits(np_app *a, char *out) {
  const char *t = np_display_text(a); int n = 0;
  for (; *t && *t != 'h'; t++)
    if (isxdigit((unsigned char)*t)) out[n++] = (char)toupper((unsigned char)*t);
  out[n] = 0;
}
static void expect_text(u128 v, unsigned bits, char *out) {
  int ndig = (int)((bits + 3) / 4), windows = (ndig + 7) / 8, n = 0;
  u128 mask = bits == 128 ? ~(u128)0 : (((u128)1 << bits) - 1);
  v &= mask;
  int top = -1;
  for (int i = 0; i < 32; i++) if ((v >> (4 * i)) & 15) top = i;
  for (int w = windows - 1; w >= 0; w--)
    for (int i = 7; i >= 0; i--) {
      int pos = 8 * w + i;
      if (pos >= ndig) continue;
      int dig = (int)((v >> (4 * pos)) & 15);
      if (pos > top && !(pos == 0)) continue;           /* above the top digit */
      if (pos > top) { out[n++] = '0'; continue; }
      if (pos == top || pos < top || pos == 0) out[n++] = "0123456789ABCDEF"[dig];
    }
  out[n] = 0;
}
/* All windows of X, most significant first, joined. */
static void read_x(np_app *a, unsigned bits, char *out) {
  int windows = (int)(((bits + 3) / 4 + 7) / 8);
  char parts[4][16];
  for (int w = 0; w < windows; w++) {
    key(a, F); key(a, ENTER); key(a, digit_key[w]);
    digits(a, parts[w]);
  }
  out[0] = 0;
  for (int w = windows - 1; w >= 0; w--) strcat(out, parts[w]);
}
static void check_x(np_app *a, unsigned bits, u128 want, const char *what) {
  char got[64], exp[64];
  read_x(a, bits, got);
  expect_text(want, bits, exp);
  CHECK(!strcmp(got, exp), "%u bits %s: display [%s], expected [%s]", bits, what, got, exp);
}
/* y OP x: type y, ENTER, type x, then the op keys. */
static void binop(np_app *a, u128 y, u128 x, int shift, int opkey) {
  type_hex(a, y); key(a, ENTER); type_hex(a, x);
  if (shift) key(a, shift);
  key(a, opkey);
  settle(a);
}
static void unop(np_app *a, u128 x, int shift, int opkey) {
  key(a, 35); key(a, 35);
  type_hex(a, x);
  if (shift) key(a, shift);
  key(a, opkey);
  settle(a);
}
static void cases(np_app *a, unsigned bits) {
  u128 mask = bits == 128 ? ~(u128)0 : (((u128)1 << bits) - 1);
  u128 all = mask >> 1;                    /* largest positive */
  u128 m64 = (u128)0xFFFFFFFFFFFFFFFFull;
  u128 a1 = (((u128)0x0123456789ABCDEFull << 64) | 0x0FEDCBA987654321ull) & all;
  u128 b1 = (((u128)0x00000000F0F0F0F0ull << 64) | 0x00FF00FF00FF00FFull) & all;
  if (bits == 128) {
    binop(a, m64, 1, 0, PLUS);   check_x(a, bits, m64 + 1, "2^64-1 + 1 (carry across 64 bits)");
    binop(a, 0x123456789ABCDEF0ull, 0x0FEDCBA987654321ull, 0, TIMES);
    u128 prod = (u128)0x123456789ABCDEF0ull * 0x0FEDCBA987654321ull;
    check_x(a, bits, prod, "64-bit x 64-bit product");
    binop(a, prod, 0x123456789ABCDEF0ull, 0, DIVIDE);
    check_x(a, bits, 0x0FEDCBA987654321ull, "product / factor");
    binop(a, prod + 7, 0x123456789ABCDEF0ull, F, 19);   /* RMD */
    check_x(a, bits, 7, "RMD");
    binop(a, a1, (u128)1 << 70, 0, DIVIDE);
    check_x(a, bits, a1 >> 70, "128-bit / 2^70");
  }
  binop(a, 5, 7, 0, MINUS);        check_x(a, bits, mask & (u128)(5 - 7), "5 - 7 (all ones)");
  binop(a, a1, b1, 0, PLUS);       check_x(a, bits, a1 + b1, "wide sum");
  binop(a, a1, b1, 0, MINUS);      check_x(a, bits, a1 - b1, "wide difference");
  binop(a, a1, b1, F, TIMES);      check_x(a, bits, a1 & b1, "AND");
  binop(a, a1, b1, F, PLUS);       check_x(a, bits, a1 | b1, "OR");
  binop(a, a1, b1, F, DIVIDE);     check_x(a, bits, a1 ^ b1, "XOR");
  unop(a, a1, F, MINUS);           check_x(a, bits, ~a1, "NOT");
  unop(a, (u128)1 << (bits - 1) | 1, F, 13);                    /* RL */
  check_x(a, bits, 3, "RL carries the top bit round");
  unop(a, 1, F, 14);                                          /* RR */
  check_x(a, bits, (u128)1 << (bits - 1), "RR carries the low bit round");
  unop(a, a1, F, 11);                                         /* SL */
  check_x(a, bits, a1 << 1, "SL");
}
static void decimal(np_app *a) {
  key(a, DEC);
  key(a, 35); key(a, 35);
  type_dec(a, 100000); key(a, ENTER); type_dec(a, 100000); key(a, TIMES); settle(a);
  /* 10^10 is ten digits: the window 0 shows the low eight, window 1 the "10". */
  CHECK(strstr(np_display_text(a), "00000000") != NULL, "100000 x 100000 in DEC, window 0: [%s]", np_display_text(a));
  key(a, F); key(a, ENTER); key(a, digit_key[1]); settle(a);
  CHECK(!strncmp(np_display_text(a) + strspn(np_display_text(a), " "), "10 d", 4),
        "100000 x 100000 in DEC, window 1: [%s]", np_display_text(a));
  key(a, HEX);
}
int main(int argc, char **argv) {
  if (argc != 2) return 2;
  char path[4096];
  snprintf(path, sizeof path, "%s/16c" NP_TEST_MODEL_SUFFIX "/16c.kml", argv[1]);
  np_app *a = np_open(path);
  if (!a) { fprintf(stderr, "cannot open %s\n", path); return 1; }
  CHECK(np_firmware_select(a, "16c-plus"), "cannot select 16c-plus");
  tick(a, 1.0);
  if (strspn(np_display_text(a), " ") == strlen(np_display_text(a))) key(a, 41);
  tick(a, 0.5);
  key(a, 35);

  static const unsigned sizes[] = {128, 100, 65, 64, 16};
  for (unsigned i = 0; i < sizeof sizes / sizeof sizes[0]; i++) {
    set_wsize(a, sizes[i]);
    printf("word size %u\n", sizes[i]);
    cases(a, sizes[i]);
  }
  set_wsize(a, 128);
  decimal(a);
  /* 129 is refused, as the 16C refuses 65 (Error 2); the size stays 128. */
  key(a, DEC); type_dec(a, 129); key(a, F); key(a, STO); settle(a);
  CHECK(strstr(np_display_text(a), "Error 2") != NULL, "129 WSIZE: [%s]", np_display_text(a));
  key(a, 35);
  key(a, HEX);
  binop(a, 1, 0, 0, PLUS);
  check_x(a, 128, 1, "after the refused 129, still 128 bits");
  np_close(a);
  printf("%d checks, %d failures\n", checks, failures);
  return failures ? 1 : 0;
}
