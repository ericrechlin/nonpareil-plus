/* SPDX-License-Identifier: GPL-2.0-or-later */
/* The HP-16C back label's carry/out-of-range table and its
   shift and rotate diagrams (third_party/back-labels/16C Back.svg),
   checked against the emulated HP-16C ROM. Each diagram is turned into the
   result it predicts for an 8-bit word (2's complement) and the C annunciator
   it predicts, then the operation is keyed on the calculator:
     SL   C <- [<- word] <- 0          SR   0 -> [word ->] -> C
     ASR  sign bit kept, -> C          RL   MSB -> C and -> LSB
     RR   LSB -> C and -> MSB          RLC  MSB -> C, old C -> LSB
     RRC  LSB -> C, old C -> MSB
   and the C (flag 4) and G (flag 5) columns: x = sets or clears, -- = no
   effect, o = always clears (the HP-16C Owner's Handbook, Appendix A,
   "Functions That Affect Flags", p. 98, has the same table).
   Usage: np-hp16c-back-label-test DIR (DIR holds 16c/16c.kml). */
#include "app.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

static np_app *a;
static int failures;
static void tick(double seconds) {
  while (seconds > 0) { double f = seconds > 0.016 ? 0.016 : seconds; np_tick(a, f); seconds -= f; }
}
static bool blank(void) { const char *t = np_display_text(a); return strspn(t, " ") == strlen(t); }
/* Press and release, then let the calculator finish: the Voyagers blank the
   display while they compute. */
static void key(int code) {
  sim_key(a->sim, code, true); tick(0.12); sim_key(a->sim, code, false); tick(0.3);
  for (int i = 0; i < 100 && blank(); i++) tick(0.1);
}
enum { K_A = 11, K_B, K_C, K_D, K_7 = 17, K_8, K_9, K_DIV = 10, K_HEX = 23, K_DEC, K_OCT, K_BIN,
       K_4 = 27, K_5, K_6, K_MUL = 20, K_ENTER = 36, K_1 = 37, K_2, K_3, K_SUB = 30, K_ON = 41,
       K_F = 42, K_G = 43, K_STO = 44, K_0 = 47, K_CHS = 49, K_BSP = 35 };
static bool carry(void) { return a->display[9] & SEGMENT_ANN; }  /* KML annunciator 9: C */
static bool range(void) { return a->display[6] & SEGMENT_ANN; }  /* KML annunciator 6: G */
static unsigned word(void) {  /* the binary word shown, e.g. "00101100 b" */
  const char *t = np_display_text(a);
  unsigned v = 0, digits = 0;
  for (; *t; t++) if (*t == '0' || *t == '1') { v = v * 2 + (*t - '0'); digits++; } else if (*t == 'b') break;
  return digits ? v : 0xffffffffu;
}
static void enter_binary(unsigned v) {
  key(K_BSP); /* clear entry so the word replaces X */
  for (int bit = 7; bit >= 0; bit--) key(v >> bit & 1 ? K_1 : K_0);
}
static void set_flag(int flag, bool on) { key(K_G); key(on ? K_4 : K_5); key(flag == 4 ? K_4 : K_5); }
static void check(const char *what, unsigned got, unsigned want, bool c, int want_c) {
  bool ok = got == want && (want_c < 0 || c == want_c);
  printf("%-4s %s: word %02x (label %02x), C %d (label %s)\n", ok ? "ok" : "FAIL", what, got, want, c,
         want_c < 0 ? "-" : want_c ? "1" : "0");
  failures += !ok;
}
static void shift(const char *name, int prefix, int code, unsigned in, bool c_before, unsigned want, int want_c) {
  enter_binary(in);
  set_flag(4, c_before);
  key(prefix); key(code);
  char what[64]; snprintf(what, sizeof what, "%s %02x (C was %d)", name, in, c_before);
  check(what, word(), want, carry(), want_c);
}
static void flags(const char *what, bool c, int want_c, bool g, int want_g) {
  bool ok = (want_c < 0 || c == want_c) && (want_g < 0 || g == want_g);
  printf("%-4s %s: C %d G %d (label C %s, G %s) [%s]\n", ok ? "ok" : "FAIL", what, c, g,
         want_c < 0 ? "--" : want_c ? "1" : "0", want_g < 0 ? "--" : want_g ? "1" : "0", np_display_text(a));
  failures += !ok;
}

int main(int argc, char **argv) {
  if (argc != 2) return 2;
  char path[4096];
  snprintf(path, sizeof path, "%s/16c/16c.kml", argv[1]);
  a = np_open(path);
  if (!a) { fprintf(stderr, "cannot open %s\n", path); return 1; }
  tick(1.0);
  if (blank()) { sim_key(a->sim, K_ON, true); tick(0.12); sim_key(a->sim, K_ON, false); tick(1.0); }
  /* HEX, 2's complement, word size 8, leading zeros shown, then binary. */
  key(K_HEX); key(K_F); key(K_2);
  key(K_8); key(K_F); key(K_STO);
  key(K_G); key(K_4); key(K_3);
  key(K_BIN);
  /* The diagrams. */
  shift("SL ", K_F, K_A, 0x96, 0, 0x2c, 1);
  shift("SL ", K_F, K_A, 0x16, 1, 0x2c, 0);
  shift("SR ", K_F, K_B, 0x97, 0, 0x4b, 1);
  shift("SR ", K_F, K_B, 0x96, 1, 0x4b, 0);
  shift("ASR", K_G, K_B, 0x96, 1, 0xcb, 0);  /* sign bit 1 regenerated */
  shift("ASR", K_G, K_B, 0x17, 0, 0x0b, 1);  /* sign bit 0 regenerated */
  shift("RL ", K_F, K_C, 0x96, 0, 0x2d, 1);
  shift("RL ", K_F, K_C, 0x16, 1, 0x2c, 0);
  shift("RR ", K_F, K_D, 0x97, 0, 0xcb, 1);
  shift("RR ", K_F, K_D, 0x96, 1, 0x4b, 0);
  shift("RLC", K_G, K_C, 0x96, 0, 0x2c, 1);  /* old C (0) into the LSB, MSB (1) into C */
  shift("RLC", K_G, K_C, 0x16, 1, 0x2d, 0);  /* old C (1) into the LSB */
  shift("RRC", K_G, K_D, 0x97, 0, 0x4b, 1);  /* old C (0) into the MSB, LSB (1) into C */
  shift("RRC", K_G, K_D, 0x96, 1, 0xcb, 0);  /* old C (1) into the MSB */
  /* The C and G columns (decimal mode, 2's complement, word size 8). */
  key(K_DEC);
  /* + and -: C x, G x. 127 + 1 overflows (G set, no carry); 255 is -1: -1 + 1 carries. */
  key(K_1); key(K_2); key(K_7); key(K_ENTER); key(K_1); key(40);
  flags("+  127+1", carry(), 0, range(), 1);
  key(K_1); key(K_CHS); key(K_ENTER); key(K_1); key(40);
  flags("+  -1+1", carry(), 1, range(), 0);
  key(K_2); key(K_ENTER); key(K_3); key(K_SUB);
  flags("-  2-3 (borrow)", carry(), 1, range(), 0);
  /* x: C --, G x. */
  set_flag(4, true); key(K_6); key(K_4); key(K_ENTER); key(K_4); key(K_MUL);
  flags("x  64*4 with C set", carry(), 1, range(), 1);
  set_flag(4, false); key(K_3); key(K_ENTER); key(K_3); key(K_MUL);
  flags("x  3*3 with C clear", carry(), 0, range(), 0);
  /* /: C x (RMD != 0 -> C), G x. */
  key(K_7); key(K_ENTER); key(K_2); key(K_DIV);
  flags("/  7/2 (remainder 1)", carry(), 1, range(), 0);
  key(K_8); key(K_ENTER); key(K_2); key(K_DIV);
  flags("/  8/2 (remainder 0)", carry(), 0, range(), 0);
  /* sqrt x: C x (remainder != 0 -> C), G --. */
  set_flag(5, true); key(K_8); key(K_G); key(K_OCT);
  flags("sqrt 8 with G set", carry(), 1, range(), 1);
  key(K_9); key(K_G); key(K_OCT);
  flags("sqrt 9 with G set", carry(), 0, range(), 1);
  /* CHS and ABS: C --, G x. -128 has no positive in 8 bits. */
  key(K_1); key(K_2); key(K_7); key(K_CHS); key(K_ENTER); key(K_1); key(K_SUB);  /* -128 */
  set_flag(5, false); set_flag(4, true); key(K_CHS);
  flags("CHS -128 with C set", carry(), 1, range(), 1);
  key(K_5); key(K_CHS); key(K_G); key(K_8);
  flags("ABS -5 with C set", carry(), 1, range(), 0);
  /* DBLx: C --, G o (always clears). */
  set_flag(5, true); set_flag(4, true);
  key(K_1); key(K_0); key(K_0); key(K_ENTER); key(K_1); key(K_0); key(K_0); key(K_G); key(K_MUL);
  flags("DBLx 100*100 with C and G set", carry(), 1, range(), 0);
  /* DBL/: C x (RMD != 0 -> C), G o. (y&z) / x: z = 7 low word, y = 0 high word. */
  set_flag(5, true);
  key(K_7); key(K_ENTER); key(K_0); key(K_ENTER); key(K_2); key(K_G); key(K_DIV);
  flags("DBL/ 7/2 with G set", carry(), 1, range(), 0);
  np_close(a);
  if (failures) { printf("FAIL: %d checks differ from the label\n", failures); return 1; }
  puts("PASS: the HP-16C back label's shift/rotate diagrams and C/G table agree with the emulated ROM");
  return 0;
}
