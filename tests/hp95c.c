/* SPDX-License-Identifier: GPL-2.0-or-later
 * The reconstructed HP-95C (ncd/95c), phase 2: the HP-97-derived
 * ROM without a card reader. Keyboard arithmetic; the PRGM-RUN and
 * MAN-TRACE-NORM switches, read through the ACT key scanner; SST held shows
 * the step and runs it on release (the ACT's KE input); a PAUSE loop runs,
 * and a key during the pause stops the program after it with X kept (spec D9).
 * Keycodes are the 95C handbook's, decoded by the 95C's key decoder (phase 3,
 * ncd/95c/95c-decode.asm): f GTO is LBL, f R/S PAUSE, g CHS RAD, g ENTER DEG.
 * Phase 3: the decoder stores each step family's byte (ncd/95c/95c-steps.tsv);
 * program A's partition (its length, SST, BST and DELETE at its ends);
 * running within a program: calls, RTN, the end, SST in RUN, SEE 3; labels
 * within a program (GTO n, GSB n, JUMP X n, SEE 4); FIX n, SCI n, ENG n;
 * errors shown as SEE n (2 memory full, 3, 4, 5 improper math); Continuous
 * Memory (SEE 1 on a fresh calculator; what survives power-off); STO i
 * guarded (SEE 7), CLEAR STACK.
 */
#include "app.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <stdint.h>

static int failures;
#define CHECK(x) do { if (!(x)) { fprintf(stderr, "hp95c line %d: %s\n", __LINE__, #x); failures++; } } while (0)

enum { key_settle = 30000 };
#include "hp95c_keys.h"

static void keys(np_app *a, const int *k, size_t n) { for (size_t i = 0; i < n; i++) key(a, k[i]); }
#define KEYS(...) do { const int k_[] = {__VA_ARGS__}; keys(a, k_, sizeof k_ / sizeof k_[0]); } while (0)
static const char *shown(np_app *a) { return np_display_text(a); }
/* The trig mode, by its effect: sin 1 is 0.84 in RAD, 0.02 in DEG. (Its flag
   is status bit s0, which the switch reads borrow; reading s0 directly can
   catch them mid-read.) Leaves X = sin 1 and the stack lifted. */
static bool rad(np_app *a) {
  key(a, 55); key(a, 56); key(a, 61); key(a, 36); /* CLx 1 f SIN */
  return !strcmp(np_display_text(a), " 0.84          ");
}

/* A fresh calculator: its memory is new, so it shows SEE 1 (spec D17); a
   key clears it. Register 0x31 (A's length) then holds the signature in
   its unused digits. */
static np_app *fresh(np_app *a, const char *kml) {
  a = start_95c(a, kml);
  np_exact_advance(a, 200000);
  CHECK(!strncmp(shown(a), " 5EE 1", 6));
  key(a, 55);
  CHECK(!strcmp(shown(a), " 0.00          "));
  np_paper_clear(a);                            /* (the error printed) */
  return a;
}
/* power off and on: Continuous Memory */
static void power_cycle(np_app *a) { sw(a, 0, 0); sim_advance(a->sim, 20000); sw(a, 0, 1); sim_advance(a->sim, 100000); }


/* The label search (spec D24, D40), against a model of D4 (and D25 for JUMP).
   Memory is written directly: the program bytes (registers 0x2f down, seven
   steps a register, step 1 at the low byte), the four lengths, then a power
   cycle rebuilds the program cache; the pointer is set to a GTO n, GSB n or
   JUMP X n step, which an SST in RUN executes. The instructions the search takes
   (from op_gto's lb_s @6101 to L0063 @0063 or see4 @7336) are counted. */
static np_app *ls_app; static long ls_count, ls_search; static int ls_started, ls_ended; static uint64_t ls_target;
static uint64_t ls_rd(const char *nm) {
  chip_t *c = sim_get_next_chip(ls_app->sim, NULL); int r = sim_find_register(ls_app->sim, c, (char *)nm);
  uint64_t v = 0; sim_read_register(ls_app->sim, c, r, 0, &v); return v;
}
static void ls_hook(sim_t *s, void *ref) {
  (void)s; (void)ref;
  unsigned pc = (unsigned)ls_rd("pc"); ls_count++;
  if (!ls_started && pc == 06101) { ls_started = 1; ls_search = ls_count; }
  else if (ls_started && !ls_ended && (pc == 00063 || pc == 07336)) { ls_ended = 1; ls_search = ls_count - ls_search;
    CHECK(sim_read_ram(s, 0x3d, &ls_target)); /* destination before SST executes a called subroutine */
  }
}
static int ls_pc(int g) { return g == 0 ? 0 : ((6 - (g - 1) % 7) << 8) | (0x2f - (g - 1) / 7); }
static void ls_wr(np_app *a, int ad, uint64_t v) { CHECK(sim_write_ram(a->sim, ad, &v)); }
#define LS_BCD(x) ((uint64_t)((x) / 100) << 8 | (uint64_t)(((x) / 10) % 10) << 4 | (uint64_t)((x) % 10))
/* one search: steps st[1..200], lengths len[], the step gs (in program p) is st[gs]
   (a GTO, GSB or JUMP); returns the PC register's low digits at search completion, and
   the instructions of the search in *icount (-1 if it did not run) */
static unsigned ls_run(np_app *a, const uint8_t *st, const int *len, int p, int gs, long *icount) {
  uint64_t regs[0x30] = {0};
  for (int g = 1; g <= 200; g++) regs[0x2f - (g - 1) / 7] |= (uint64_t)st[g] << (8 * ((g - 1) % 7));
  for (int r = 0x12; r <= 0x2f; r++) ls_wr(a, r, regs[r]);
  ls_wr(a, 0x31, 0x09999999999000ull | LS_BCD(len[0])); ls_wr(a, 0x32, LS_BCD(len[1]));
  ls_wr(a, 0x39, LS_BCD(len[2])); ls_wr(a, 0x3c, LS_BCD(len[3]));
  power_cycle(a);
  int pre = 0; for (int i = 0; i < p; i++) pre += len[i];
  ls_wr(a, 0x3a, ((uint64_t)p << 48) | ((uint64_t)ls_pc(pre) << 12) | (uint64_t)ls_pc(pre + len[p]));
  ls_wr(a, 0x3d, (uint64_t)ls_pc(gs));
  sw(a, 2, 1);
  ls_app = a; ls_count = 0; ls_started = ls_ended = 0; ls_search = -1;
  sim_set_instruction_hook(a->sim, ls_hook, NULL);
  key(a, 54);
  sim_set_instruction_hook(a->sim, NULL, NULL);
  *icount = ls_search;
  key(a, 55);
  return (unsigned)(ls_target & 0xfff);
}

/* ---- statistics (phase 4; spec D41-D44): L.R., y-hat, %Sigma, CLEAR Sigma, H.MS-.
   R.0-R.5 are 0x33-0x38 (D33): n, Sigma x, Sigma x^2, Sigma y, Sigma y^2, Sigma xy. L.R., y-hat and %Sigma run on COPIES of the shared package's mul, div and
   add (bank 1, 95c-stat.asm), so each is compared here with the bank 0 originals: the same
   operations on the same operands, keyed in on the keyboard (x, y, +, -, *, /). */
static void typ(np_app *a, const char *s) {      /* key a decimal string (an optional '-' first) */
  static const int dig[10] = {65, 56, 57, 58, 46, 47, 48, 36, 37, 38};
  int neg = *s == '-'; if (neg) s++;
  for (; *s; s++) key(a, *s == '.' ? 66 : dig[*s - '0']);
  if (neg) key(a, 22);
}
static void bcd_reg(np_app *a, int reg, const char *s) {   /* poke a decimal string as the ROM's number */
  int neg = *s == '-'; if (neg) s++;
  char all[40]; int na = 0, ip = 0, seen_point = 0;
  for (; *s; s++) { if (*s == '.') { seen_point = 1; continue; } all[na++] = *s; if (!seen_point) ip++; }
  int k = 0; while (k < na && all[k] == '0') k++;
  if (k == na) { ls_wr(a, reg, 0); return; }
  int e = ip - 1 - k; uint64_t v = 0;
  for (int i = 0; i < 10; i++) v |= (uint64_t)(k + i < na ? all[k + i] - '0' : 0) << (4 * (12 - i));
  int ex = e < 0 ? 1000 + e : e; v |= (uint64_t)((ex / 100) << 8 | ((ex / 10) % 10) << 4 | (ex % 10));
  if (neg) v |= (uint64_t)9 << 52;
  ls_wr(a, reg, v);
}
static void fmt_sci9(np_app *a) { KEYS(61, 22, 38); }       /* f SCI 9: all ten digits */
static void stat_regs(np_app *a, const char *n, const char *sx, const char *sxx, const char *sy, const char *sxy) {
  bcd_reg(a, 0x34, sx); bcd_reg(a, 0x35, sxx); bcd_reg(a, 0x36, sy); bcd_reg(a, 0x37, "0"); bcd_reg(a, 0x38, sxy); bcd_reg(a, 0x33, n);
}
static int rnd_n(uint32_t *seed, int m) { *seed = *seed * 1103515245u + 12345u; return (int)((*seed >> 16) & 0x7fff) % m; }
static void rnd_dec(uint32_t *seed, char *out, int neg_ok) {   /* a decimal of 1-6 digits, the point anywhere */
  int nd = 1 + rnd_n(seed, 6), pt = rnd_n(seed, nd + 1), k = 0;
  if (neg_ok && rnd_n(seed, 2)) out[k++] = '-';
  for (int i = 0; i < nd; i++) {
    if (i == pt) { if (i == 0) out[k++] = '0'; out[k++] = '.'; }
    int d = rnd_n(seed, 10); if (i == 0 && pt != 0 && d == 0) d = 1;
    out[k++] = (char)('0' + d);
  }
  out[k] = 0;
}

static void label_search_tests(np_app *a) {
  uint8_t st[201]; int len[4];
  long ic;
  /* A of 200 steps, no labels but the one: GTO 5 at step 1, LBL 5 at step 200 (found
     after the whole program: 200 steps took the old search about 25,000 instructions) */
  for (int g = 1; g <= 200; g++) st[g] = 0x11; st[1] = 0xd5; st[200] = 0xf5; len[0] = 200; len[1] = len[2] = len[3] = 0;
  CHECK(ls_run(a, st, len, 0, 1, &ic) == (unsigned)ls_pc(200)); CHECK(ic > 0 && ic < 3500);
  /* the same label before the GTO: found after wrapping; at step 1 itself, with the GTO step 1 */
  st[200] = 0x11; st[1] = 0xf5; st[100] = 0xd5;
  CHECK(ls_run(a, st, len, 0, 100, &ic) == (unsigned)ls_pc(1)); CHECK(ic > 0 && ic < 3500);
  /* none: SEE 4 with the pointer where it was; a search of all 200 steps is the longest */
  st[1] = 0x11;
  CHECK(ls_run(a, st, len, 0, 100, &ic) == (unsigned)ls_pc(100)); CHECK(ic > 0 && ic < 4000);
  /* a LBL 5 on the GTO's own step is not it (the GTO is there); LBL 6 is not LBL 5; the first
     after the GTO wins over an earlier one (repeated labels, D4) */
  st[60] = 0xf6; st[100] = 0xd5; st[130] = 0xf5; st[20] = 0xf5; st[140] = 0xf5;
  CHECK(ls_run(a, st, len, 0, 100, &ic) == (unsigned)ls_pc(130));
  /* random programs: GTO n, GSB n and JUMP X n against the model */
  uint32_t seed = 12345;
#define LS_RAND() (seed = seed * 1103515245u + 12345u, (int)((seed >> 16) & 0x7fff))
  for (int t = 0; t < 48; t++) {
    int tot = 40 + LS_RAND() % 161, p = LS_RAND() % 4, sum = 0;
    for (int i = 0; i < 4; i++) { len[i] = LS_RAND() % (tot - sum + 1); sum += len[i]; }
    if (LS_RAND() % 3 == 0) { len[LS_RAND() % 4] += tot - sum; sum = tot; }
    int density = (t % 3 == 0) ? 50 : (t % 3 == 1) ? 10 : 3;
    for (int g = 1; g <= 200; g++) {
      int r = LS_RAND() % 100;
      st[g] = r < density ? 0xf0 + LS_RAND() % 10 : r < density + 2 ? 0xfa + LS_RAND() % 6 : LS_RAND() % 0xaa;
    }
    if (len[p] == 0) continue;
    int pre[5] = {0}; for (int i = 0; i < 4; i++) pre[i + 1] = pre[i] + len[i];
    int n = LS_RAND() % 10, s = 1 + LS_RAND() % len[p], gs = pre[p] + s, kind = LS_RAND() % 3, X = p;
    if (kind == 0) st[gs] = 0xd0 + n;
    else if (kind == 1) st[gs] = 0xb0 + n;
    else { int k = 1 + LS_RAND() % 3, v = 10 * (k - 1) + n; X = (p + k) % 4; st[gs] = 0xaa + 16 * (v / 6) + v % 6; }
    int exp = -1;
    if (kind == 2) { for (int i = 1; i <= len[X] && exp < 0; i++) if (st[pre[X] + i] == 0xf0 + n) exp = pre[X] + i; }
    else { for (int i = s + 1; i <= len[p] && exp < 0; i++) if (st[pre[p] + i] == 0xf0 + n) exp = pre[p] + i;
           for (int i = 1; i <= s && exp < 0; i++) if (st[pre[p] + i] == 0xf0 + n) exp = pre[p] + i; }
    int expc = exp >= 0 ? ls_pc(exp) : kind == 2 ? ls_pc(pre[X]) : ls_pc(gs);
    unsigned got = ls_run(a, st, len, p, gs, &ic);
    if (got != (unsigned)expc) fprintf(stderr, "label search trial %d: p=%d len=%d,%d,%d,%d step %d kind %d n=%d: PC %03x, expected %03x\n",
                                      t, p, len[0], len[1], len[2], len[3], s, kind, n, got, (unsigned)expc);
    CHECK(got == (unsigned)expc); CHECK(ic > 0 && ic < 4500);
  }
}


static double ab(double x) { return x < 0 ? -x : x; }
static double dval(np_app *a) { return atof(shown(a)); }
/* the keyboard path of L.R. and y-hat with the originals, in the ROM's order and operand roles
   (A register = Y, C = X), which is the HP-91 ROM's (spec D41): D' = Sx Sx / n - Sx2 (R1),
   B' = Sx Sy / n - Sxy (R2), N = (Sxy Sx / Sy - Sx2) Sy / n, or Sxy Sx / n when Sy = 0.
   kb_lr leaves X = A = N / D', Y = B = B' / D'; kb_yh leaves X = (N + B' x) / D'. */
static void kb_common(np_app *a, const char *n, const char *sx, const char *sxx, const char *sy, const char *sxy) {
  key(a, 55);
  typ(a, sx); key(a, 21); typ(a, sx); key(a, 39); typ(a, n); key(a, 24);   /* Sx Sx / n */
  typ(a, sxx); key(a, 22); key(a, 59); KEYS(35, 56);                      /* - Sx2: D' to R1 */
  typ(a, sx); key(a, 21); typ(a, sy); key(a, 39); typ(a, n); key(a, 24);   /* Sx Sy / n */
  typ(a, sxy); key(a, 22); key(a, 59); KEYS(35, 57);                      /* - Sxy: B' to R2 */
}
static void kb_n(np_app *a, const char *n, const char *sx, const char *sxx, const char *sy, const char *sxy) {
  typ(a, sxy); key(a, 21); typ(a, sx); key(a, 39);                        /* Sxy Sx */
  if (atof(sy) != 0) { typ(a, sy); key(a, 24); typ(a, sxx); key(a, 22); key(a, 59); typ(a, sy); key(a, 39); }
  typ(a, n); key(a, 24);                                                  /* N */
}
static void kb_lr(np_app *a, const char *n, const char *sx, const char *sxx, const char *sy, const char *sxy) {
  kb_common(a, n, sx, sxx, sy, sxy);
  KEYS(45, 57, 45, 56, 24, 35, 58);                                       /* B = B' / D' to R3 */
  kb_n(a, n, sx, sxx, sy, sxy);
  KEYS(45, 56, 24, 45, 58, 11);                                           /* A = N / D'; Y = B */
}
static void kb_yh(np_app *a, const char *n, const char *sx, const char *sxx, const char *sy, const char *sxy, const char *x) {
  kb_common(a, n, sx, sxx, sy, sxy);
  KEYS(45, 57); typ(a, x); key(a, 39); KEYS(35, 58);                      /* B' x to R3 */
  kb_n(a, n, sx, sxx, sy, sxy);
  KEYS(45, 58, 59, 45, 56, 24);                                           /* (N + B' x) / D' */
}
static void stat_tests(np_app *a) {
  /* the handbook's linear regression (OH PDF 100-102): motor fuel demand by year */
  static const char *pr[9][2] = {{"696", "1945"}, {"994", "1950"}, {"1330", "1955"}, {"1512", "1960"}, {"1750", "1965"},
                                 {"2162", "1970"}, {"2243", "1971"}, {"2382", "1972"}, {"2484", "1973"}};
  sw(a, 2, 1); key(a, 55);
  KEYS(62, 13);                                                         /* g CLEAR Sigma */
  for (int i = 0; i < 9; i++) { typ(a, pr[i][0]); key(a, 21); typ(a, pr[i][1]); key(a, 67); }
  CHECK(ab(dval(a) - 9) < 0.005);                                       /* n = 9 */
  KEYS(61, 66);                                                         /* f L.R. */
  CHECK(ab(dval(a) + 118290.63) < 0.005);                               /* A: the y-intercept */
  key(a, 11); CHECK(ab(dval(a) - 61.16) < 0.005);                       /* B: the slope */
  /* FIX 4: p. 98's 4031.86 is 4031.8562 on an owner's calculator, as on the HP-91 ROM (its FIX 9
     digits, 4031.856163, -118290.6322 and 61.16124419, also confirmed on that calculator) */
  KEYS(61, 21, 46);                                                     /* FIX 4 */
  typ(a, "1980"); KEYS(62, 66); CHECK(!strcmp(shown(a), " 2808.6313     "));
  typ(a, "2000"); KEYS(62, 66); CHECK(!strcmp(shown(a), " 4031.8562     "));
  KEYS(61, 21, 57);
  /* Sum y = 0: the 91's other branch (no division by Sum y); y = 3 - 2 x through (1, 1), (2, -1).
     3.00 and -2.00 confirmed on an owner's HP-95C */
  key(a, 55); stat_regs(a, "2", "3", "5", "0", "-1");
  KEYS(61, 66); CHECK(!strcmp(shown(a), " 3.00          ")); key(a, 11); CHECK(!strcmp(shown(a), "-2.00          "));
  key(a, 55); typ(a, "2"); KEYS(62, 66); CHECK(!strcmp(shown(a), "-1.00          "));
  /* %Sigma, the book's example (PDF 94): 5.4, 172.8 and 866.7 g of H, O, S; 5.4 is 0.52 % */
  KEYS(62, 13);
  { static const char *x[3] = {"5.4", "172.8", "866.7"}; for (int i = 0; i < 3; i++) { typ(a, x[i]); key(a, 67); } }
  typ(a, "5.4"); KEYS(61, 51); CHECK(!strcmp(shown(a), " 0.52          "));
  KEYS(61, 65); CHECK(!strcmp(shown(a), " 5.40          "));            /* x is in LAST x */
  /* H.MS- (PDF 82): 312.3217 (312 d 32 m 17 s) less 142.78 degrees (142 d 46.8 m = 142.4648) */
  key(a, 55); KEYS(61, 21, 48);
  typ(a, "312.3217"); key(a, 21); typ(a, "142.78"); KEYS(61, 24);       /* f H -> H.MS */
  CHECK(!strcmp(shown(a), " 142.464800    "));
  KEYS(61, 49); CHECK(!strcmp(shown(a), " 169.452900    "));
  /* stack effects: y = 0.5 + 0.5 x through (3, 2) and (1, 1): L.R. replaces x and y and leaves z, t;
     y-hat replaces x; CLEAR Sigma leaves the stack and the other registers */
  key(a, 55); stat_regs(a, "2", "4", "10", "3", "7");
  KEYS(36, 21, 37, 21, 38, 21, 47);                                     /* t 7, z 8, y 9, x 5 */
  KEYS(61, 66); CHECK(ab(dval(a) - 0.5) < 1e-9);
  key(a, 12); CHECK(ab(dval(a) - 0.5) < 1e-9);                          /* y = B */
  key(a, 12); CHECK(ab(dval(a) - 8) < 1e-9);
  key(a, 12); CHECK(ab(dval(a) - 7) < 1e-9);
  KEYS(61, 65); CHECK(ab(dval(a) - 5) < 1e-9);                          /* L.R. saves x in LAST x (OH p. 210) */
  key(a, 55); KEYS(36, 21, 37, 21, 38, 21, 58); KEYS(62, 66);          /* t 7, z 8, y 9, x 3 -> y-hat 2 */
  CHECK(ab(dval(a) - 2) < 1e-9); key(a, 12); CHECK(ab(dval(a) - 9) < 1e-9);
  KEYS(61, 65); CHECK(ab(dval(a) - 3) < 1e-9);                          /* LAST x = 3 */
  key(a, 55); KEYS(47, 21, 36);                                         /* 5 ENTER 7 */
  ls_wr(a, 0x39, 0x37);                                                 /* program C's length, 37 steps (BCD) */
  KEYS(62, 13);                                                         /* CLEAR Sigma */
  CHECK(ab(dval(a) - 7) < 1e-9); key(a, 12); CHECK(ab(dval(a) - 5) < 1e-9);
  for (int r = 0x33; r <= 0x38; r++) { uint64_t v = ~0ull; CHECK(sim_read_ram(a->sim, r, &v) && v == 0); }
  { uint64_t v = 0; CHECK(sim_read_ram(a->sim, 0x39, &v) && v == 0x37ull); }   /* C's length (D33) is not R.n */
  { uint64_t v = 0; CHECK(sim_read_ram(a->sim, 0x31, &v) && (v >> 12) == 0x9999999999ull); }
  /* the errors: n Sx2 - (Sx)^2 = 0 (and n = 0), Sigma x = 0 (the OH list, PDF 188) */
  key(a, 55); typ(a, "5"); KEYS(61, 51); CHECK(!strncmp(shown(a), " 5EE 5", 6));
  key(a, 55); KEYS(61, 66); CHECK(!strncmp(shown(a), " 5EE 5", 6));
  key(a, 55); typ(a, "5"); KEYS(62, 66); CHECK(!strncmp(shown(a), " 5EE 5", 6));
  key(a, 55);
  /* n = 0 with a sum register that is not 0 (the sums of D and the divisions by n and D): SEE 5,
     not a divide by 0 that never ends (found with 5 STO . 1, 5 y-hat) */
  KEYS(47, 35, 66, 56); KEYS(47, 62, 66); CHECK(!strncmp(shown(a), " 5EE 5", 6));
  key(a, 55); KEYS(61, 66); CHECK(!strncmp(shown(a), " 5EE 5", 6));
  key(a, 55); stat_regs(a, "0", "5", "7", "3", "2");
  KEYS(47, 62, 66); CHECK(!strncmp(shown(a), " 5EE 5", 6));
  key(a, 55); KEYS(61, 66); CHECK(!strncmp(shown(a), " 5EE 5", 6));
  key(a, 55);
  /* the copies against the originals (D42): random operands, L.R. and y-hat against the same
     operations keyed in (kb_lr, kb_yh; some with Sum y = 0), %Sigma against x ENTER 100 * Sigma x /; every digit of X and Y */
  uint32_t seed = 4242; int done = 0, tries = 0;
  fmt_sci9(a);
  while (done < 24 && tries++ < 200) {
    char n[12], sx[16], sxx[16], sy[16], sxy[16], x[16];
    snprintf(n, sizeof n, "%d", 1 + rnd_n(&seed, 200));
    rnd_dec(&seed, sx, 1); rnd_dec(&seed, sxx, 0); rnd_dec(&seed, sy, 1); rnd_dec(&seed, sxy, 1); rnd_dec(&seed, x, 1);
    if (done % 6 == 5) strcpy(sy, "0");                                /* the Sum y = 0 branch */
    long double nn = atof(n), d = nn * atof(sxx) - (long double)atof(sx) * atof(sx);
    if ((d < 0 ? -d : d) < 1e-6L * nn * atof(sxx)) continue;
    stat_regs(a, n, sx, sxx, sy, sxy);
    key(a, 55); KEYS(61, 66); char rx[16], ry[16], ryh[16], kx[16], ky[16], kyh[16];
    snprintf(rx, sizeof rx, "%s", shown(a)); key(a, 11); snprintf(ry, sizeof ry, "%s", shown(a));
    key(a, 55); typ(a, x); KEYS(62, 66); snprintf(ryh, sizeof ryh, "%s", shown(a));
    kb_lr(a, n, sx, sxx, sy, sxy); snprintf(kx, sizeof kx, "%s", shown(a)); key(a, 11); snprintf(ky, sizeof ky, "%s", shown(a));
    kb_yh(a, n, sx, sxx, sy, sxy, x); snprintf(kyh, sizeof kyh, "%s", shown(a));
    if (strcmp(rx, kx) || strcmp(ry, ky) || strcmp(ryh, kyh))
      fprintf(stderr, "stat trial: n=%s Sx=%s Sx2=%s Sy=%s Sxy=%s x=%s: L.R. [%s][%s] keys [%s][%s], y-hat [%s] keys [%s]\n",
              n, sx, sxx, sy, sxy, x, rx, ry, kx, ky, ryh, kyh);
    CHECK(!strcmp(rx, kx)); CHECK(!strcmp(ry, ky)); CHECK(!strcmp(ryh, kyh));
    done++;
  }
  CHECK(done == 24);
  for (int t2 = 0; t2 < 24; t2++) {
    char sx[16], x[16];
    rnd_dec(&seed, sx, 1); rnd_dec(&seed, x, 1);
    if (atof(sx) == 0) continue;
    stat_regs(a, "3", sx, "1", "1", "1");
    key(a, 55); typ(a, x); KEYS(61, 51); char r[16], k[16]; snprintf(r, sizeof r, "%s", shown(a));
    key(a, 55); typ(a, x); key(a, 21); typ(a, "100"); key(a, 39); typ(a, sx); key(a, 24); snprintf(k, sizeof k, "%s", shown(a));
    if (strcmp(r, k)) fprintf(stderr, "%%Sigma trial: x=%s Sx=%s: [%s] keys [%s]\n", x, sx, r, k);
    CHECK(!strcmp(r, k));
  }
  KEYS(61, 22, 57);                                                     /* SCI 2 -> (any) */
  key(a, 55);
}

/* The paper/home delay must not drop a burst of seven keys (p. 23).
   The key buffer is tested without advancing the CPU between events. */
static void buffer_and_clear_test(np_app *a) {
  const int digits[] = {56, 57, 58, 46, 47, 48, 36};
  for (size_t i = 0; i < sizeof digits / sizeof digits[0]; i++) {
    sim_key(a->sim, digits[i], true);
    sim_key(a->sim, digits[i], false);
  }
  sim_advance(a->sim, 150000);
  CHECK(!strcmp(shown(a), " 1234567.      "));
  sw(a, 1, 0);
  sw(a, 2, 0);
  KEYS(62, 31);
  for (int i = 0; i < 35; i++) key(a, 56);
  /* List from 000, then interrupt the listing from the keyboard (p. 122). */
  KEYS(63, 66, 31, 61);
  np_paper_clear(a);
  sim_key(a->sim, 31, true);
  sim_advance(a->sim, 200);
  sim_key(a->sim, 31, false);
  for (int i = 0; i < 20000 && a->paper_lines < 2; i++) sim_advance(a->sim, 64);
  CHECK(a->paper_lines == 2);
  key(a, 55);
  sim_advance(a->sim, 200000);
  CHECK(a->paper_lines >= 2 && a->paper_lines < 36);
  unsigned stopped = a->paper_lines;
  sim_advance(a->sim, 200000);
  CHECK(a->paper_lines == stopped);
  printf("Interrupted 36-line listing after %u rows\n", stopped);
  key(a, 62);
  sim_key(a->sim, 31, true);
  bool zeros = false, off_after_zeros = false, second_flash = false;
  for (int i = 0; i < 20000; i++) {
    sim_advance(a->sim, 16);
    if (i == 10) sim_key(a->sim, 31, false);
    const char *lcd = shown(a);
    if (strstr(lcd, "0000000000") && strspn(lcd, " 0") == strlen(lcd)) {
      if (off_after_zeros) second_flash = true;
      zeros = true;
    } else if (zeros && strspn(lcd, " ") == strlen(lcd)) {
      off_after_zeros = true;
    } else if (strstr(lcd, "A-000")) break;
  }
  CHECK(second_flash);
  CHECK(!strcmp(shown(a), " A-000   1b1  A"));
  KEYS(57, 42);
  sw(a, 2, 1);
  KEYS(63, 31);
  sim_key(a->sim, 64, true); sim_advance(a->sim, 60000);
  CHECK(!strcmp(shown(a), " A-001        2")); /* R/S held, p. 157 */
  sim_key(a->sim, 64, false); sim_advance(a->sim, 60000);
  CHECK(!strcmp(shown(a), " 4.00          "));
}

/* Stop during the recorded number, not between two hand-keyed digits.
   Observe the current PC to time the press; the oracle is the display
   and the subsequent RUN/PRGM behavior (OH pp. 161-162). */
static void keyboard_stop_test(np_app *a, bool end_at_square) {
  sw(a, 1, 0);
  sw(a, 2, 0);
  KEYS(62, 31, 56, 57, 58, 46, 42);
  if (!end_at_square) KEYS(36, 64);
  sw(a, 2, 1);
  sim_key(a->sim, 31, true);
  bool mid_number = false;
  for (int i = 0; i < 30000 && !mid_number; i++) {
    uint64_t pc = 0;
    sim_advance(a->sim, 1);
    CHECK(sim_read_ram(a->sim, 0x3d, &pc));
    mid_number = (pc & 0xfff) == ls_pc(3);
  }
  sim_key(a->sim, 31, false);
  CHECK(mid_number);
  key(a, 38);
  CHECK(!strcmp(shown(a), " 1522756.00    "));
  sw(a, 2, 0);
  CHECK(!strcmp(shown(a), " A-005       42"));
  if (!end_at_square) {
    sw(a, 2, 1);
    key(a, 64);
    CHECK(!strcmp(shown(a), " 7.00          "));
  }
}

/* The button on the face is a momentary paper advance (OH pp. 23, 42,
   123). Exercise the same pointer event a frontend sends. */
static void paper_button_test(np_app *a) {
  int x = a->kml->paper_button_offset.x + a->kml->paper_button_size.width / 2;
  int y = a->kml->paper_button_offset.y + a->kml->paper_button_size.height / 2;
  sw(a, 1, 0);
  KEYS(56, 14);
  sim_advance(a->sim, 60000);
  CHECK(a->paper_lines == 1);
  uint8_t first[NP_PAPER_WIDTH];
  memcpy(first, a->paper, sizeof first);
  KEYS(56, 57, 58);
  np_pointer(a, x, y, true);
  np_pointer(a, x, y, false);
  sim_advance(a->sim, 60000);
  CHECK(a->paper_lines == 2 && !memcmp(first, a->paper, sizeof first));
  printf("Paper advance displays |%s| with %u lines\n", shown(a), a->paper_lines);
  CHECK(!strcmp(shown(a), " 123.00        "));
  key(a, 46);
  printf("Paper advance displays |%s| with %u lines\n", shown(a), a->paper_lines);
  CHECK(!strcmp(shown(a), " 4.            "));
  KEYS(22, 41);
  CHECK(!strncmp(shown(a), " 5EE 5", 6));
  unsigned before = a->paper_lines;
  np_pointer(a, x, y, true);
  sim_advance(a->sim, 10000);
  np_pointer(a, x, y, false);
  sim_advance(a->sim, 60000);
  CHECK(a->paper_lines > before + 1);
  printf("Paper advance displays |%s| with %u lines\n", shown(a), a->paper_lines);
  CHECK(!strcmp(shown(a), "-4.00          "));
  for (unsigned line = 1; line < a->paper_lines; ++line)
    for (unsigned i = 0; i < NP_PAPER_WIDTH; ++i)
      CHECK(a->paper[line * NP_PAPER_WIDTH + i] == 0);
}

int main(int argc, char **argv) {
  if (argc != 2) return 2;
  np_app *a = fresh(NULL, argv[1]);
  CHECK(!(np_capabilities(a) & NP_CAP_CARD));
  CHECK(np_capabilities(a) & NP_CAP_PRINTER);

  CHECK(!np_card_insert(a, NULL, true, false));
  CHECK(!np_card_record(a));
  keyboard_stop_test(a, false);
  keyboard_stop_test(a, true);
  a = fresh(a, argv[1]);
  buffer_and_clear_test(a);
  a = fresh(a, argv[1]);
  paper_button_test(a);
  a = fresh(a, argv[1]);

  /* keyboard arithmetic: 1 ENTER 2 + ; 9 x ; 7 - ; 4 sqrt */
  sw(a, 1, 0);                                  /* MAN: nothing printed */
  KEYS(56, 21, 57, 59); CHECK(!strcmp(shown(a), " 3.00          "));
  KEYS(38, 39, 36, 49); CHECK(!strcmp(shown(a), " 20.00         "));
  KEYS(46, 41); CHECK(!strcmp(shown(a), " 2.00          "));
  CHECK(a->paper_lines == 0);
  key(a, 14); CHECK(a->paper_lines == 1);       /* PRINT x prints in MAN */

  /* printer switch: lines for 1 ENTER 2 + in TRACE and NORM (the 97's 3 and 2) */
  np_paper_clear(a); sw(a, 1, 1); KEYS(56, 21, 57, 59); CHECK(a->paper_lines == 3);
  np_paper_clear(a); sw(a, 1, 2); KEYS(56, 21, 57, 59); CHECK(a->paper_lines == 2);
  sw(a, 1, 0); np_paper_clear(a);

  /* PRGM-RUN switch: key in 1 ENTER 2 + */
  sw(a, 2, 0); CHECK(!strcmp(shown(a), " A-000   1b1  A"));
  KEYS(56, 21, 57, 59); CHECK(!strcmp(shown(a), " A-004       59"));
  sw(a, 2, 1); KEYS(55, 61, 53);                /* CLx, f RTN: to step 000 */
  CHECK(!strcmp(shown(a), " 0.00          "));

  /* SST held shows the step; released, it runs it */
  sim_key(a->sim, 54, true); sim_advance(a->sim, 40000);
  CHECK(!strcmp(shown(a), " A-001        1"));
  sim_key(a->sim, 54, false); sim_advance(a->sim, 30000);
  CHECK(!strcmp(shown(a), " 1.            "));
  KEYS(54, 54, 54); CHECK(!strcmp(shown(a), " 3.00          "));

  /* RAD (g CHS) is s0, which the switch reads also use: it
     must survive them, the printer, PRGM-RUN and a held SST (whose wait
     would never end with s0 set: the ACT's switch common holds s15) */
  sw(a, 1, 1); CHECK(!rad(a));
  KEYS(62, 22); CHECK(rad(a));
  KEYS(56, 21, 57, 59); CHECK(rad(a));      /* TRACE printing reads the switch */
  sw(a, 2, 0); sw(a, 2, 1); CHECK(rad(a));
  KEYS(61, 53);
  sim_key(a->sim, 54, true); sim_advance(a->sim, 40000);
  CHECK(!strcmp(shown(a), " A-001        1"));
  sim_key(a->sim, 54, false); sim_advance(a->sim, 30000);
  CHECK(!strcmp(shown(a), " 1.            ")); /* the wait ended */
  CHECK(rad(a));
  KEYS(62, 21); CHECK(!rad(a));                /* g ENTER: DEG */
  sw(a, 1, 0);

  /* PAUSE loop, on a fresh calculator: LBL 1, 1, +, PAUSE, GTO 1; a key
     during a pause stops it */
  a = fresh(a, argv[1]);
  sw(a, 2, 0); KEYS(61, 63, 56, 56, 59, 61, 64, 63, 56); sw(a, 2, 1);
  KEYS(55, 61, 53, 64);
  sim_advance(a->sim, 1500 * 185);              /* (NORM prints the R/S symbol line first: 100 cycles a character) */
  char count[32]; snprintf(count, sizeof count, "%s", shown(a));
  sim_advance(a->sim, 500 * 185);
  CHECK(strcmp(count, shown(a)) != 0);          /* still counting */
  /* wait for a pause (X shown), then any key: the pause ends, and the run
     loop stops the program after the PAUSE with X kept and the key unused */
  /* Ignore the short scan transitions between program steps. Require X
     throughout a 160-cycle window inside the PAUSE instruction. */
  int steady = 0;
  for (int i = 0; i < 20000 && steady < 5; i++) {
    uint64_t pc;
    sim_advance(a->sim, 32);
    CHECK(sim_read_ram(a->sim, 0x3d, &pc));
    if ((pc & 0xfff) == ls_pc(4) && strstr(shown(a), ".00  ")) steady++;
    else steady = 0;
  }
  CHECK(steady == 5);
  snprintf(count, sizeof count, "%s", shown(a));
  key(a, 58);
  sim_advance(a->sim, 500 * 185);
  CHECK(!strcmp(count, shown(a)));              /* stopped, X kept */
  sim_advance(a->sim, 500 * 185);
  CHECK(!strcmp(count, shown(a)));
  sw(a, 2, 0); CHECK(!strcmp(shown(a), " A-004    61 64"));   /* last executed step, the PAUSE */
  sw(a, 2, 1); key(a, 64);                      /* R/S: the loop goes on */
  sim_advance(a->sim, 2500 * 185);              /* (after the NORM line of the R/S key) */
  for (int i = 0; i < 1500 && !(strstr(shown(a), ".00  ") && strchr(shown(a), '.') == strrchr(shown(a), '.')); i++) sim_advance(a->sim, 7 * 185);
  CHECK(atof(shown(a)) > atof(count));

  /* Phase 3, the key decoder: one step of each family, keyed in PRGM mode
     on a fresh calculator, stored as 95c-steps.tsv says (program memory
     keeps the 97's layout: register 0x2f first, low digits first). */
  a = fresh(a, argv[1]);
  sw(a, 2, 0);
  KEYS(61, 63, 56,            /* f LBL 1        f1 */
       62, 63, 31, 47,        /* g JUMP A 5     d5 (its own program: GTO 5) */
       62, 63, 32, 47,        /* g JUMP b 5     af */
       62, 63, 33, 57,        /* g JUMP C 2     ca */
       62, 63, 34, 38,        /* g JUMP d 9     ef */
       35, 66, 47,            /* STO . 5        fe */
       45, 66, 58,            /* RCL . 3        7d */
       61, 23, 36,            /* f ENG 7        fb */
       61, 22, 36,            /* f SCI 7        59 */
       61, 22, 57,            /* f SCI 2        6c */
       35, 24, 46,            /* STO / 4        84 */
       63, 32,                /* GTO b          2e */
       53, 33,                /* GSB C          3a */
       45, 67,                /* RCL Sigma+     0f */
       35, 52,                /* STO I          9f */
       45, 52,                /* RCL I          7f */
       61, 35,                /* f STO i        3e */
       52,                    /* I              7f */
       35, 61, 56,            /* STO f: cancels, the f unused; then 1  11 */
       61, 59, 62, 59);       /* f H.MS+ 40, then g + (no function) */
  static char mem[65536]; np_memory_debug(a, mem, sizeof mem);
  CHECK(strstr(mem, "02F  7DFEEFCAAFD5F1"));
  CHECK(strstr(mem, "02E  0F3A2E846C59FB"));
  CHECK(strstr(mem, "02D  0040117F3E7F9F"));
  if (failures) fputs(mem, stderr);

  /* Phase 3, program A's partition: steps are inserted after the shown one,
     its length is kept (register 0x31), SST at the last step goes to 000
     (D7), BST and DELETE at 000 do nothing, DELETE shortens A. */
  a = fresh(a, argv[1]);
  sw(a, 2, 0);
  KEYS(56, 59, 57);                             /* 1 + 2 */
  CHECK(!strncmp(shown(a), " A-003", 6));
  np_memory_debug(a, mem, sizeof mem);
  CHECK(strstr(mem, "02F  00000000123711"));
  CHECK(strstr(mem, "031  09999999999003"));
  key(a, 54); CHECK(!strncmp(shown(a), " A-000", 6));   /* SST: 003 -> 000 */
  key(a, 54); CHECK(!strcmp(shown(a), " A-001        1"));
  KEYS(61, 54); CHECK(!strncmp(shown(a), " A-000", 6)); /* BST */
  KEYS(61, 54); CHECK(!strncmp(shown(a), " A-000", 6)); /* stays */
  KEYS(61, 55); CHECK(!strncmp(shown(a), " A-000", 6)); /* DELETE: nothing */
  np_memory_debug(a, mem, sizeof mem);
  CHECK(strstr(mem, "031  09999999999003"));
  KEYS(54, 54, 61, 55);                         /* DELETE the + at 002 */
  CHECK(!strcmp(shown(a), " A-001        1"));
  np_memory_debug(a, mem, sizeof mem);
  CHECK(strstr(mem, "02F  00000000001211"));
  CHECK(strstr(mem, "031  09999999999002"));
  KEYS(62, 31);                                 /* CLEAR A (phase 4) */
  CHECK(!strcmp(shown(a), " A-000   1b1  A"));
  np_memory_debug(a, mem, sizeof mem);
  CHECK(strstr(mem, "02F  00000000000000"));
  CHECK(strstr(mem, "031  09999999999000"));
  if (failures) fputs(mem, stderr);

  /* Phase 3, running within a program. A: 1, b, 3, +; b: 5, x, RTN, 9.
     A calls b as a subroutine (byte 36), b returns at its RTN, and A runs
     off its end: it halts there, in A (D6). */
  a = fresh(a, argv[1]);
  sw(a, 2, 0); KEYS(56, 32, 58, 59);
  sw(a, 2, 1); KEYS(63, 32);                    /* GTO b: to b-000 */
  sw(a, 2, 0); KEYS(47, 39, 61, 53, 38);
  np_memory_debug(a, mem, sizeof mem);
  CHECK(strstr(mem, "031  09999999999004"));
  CHECK(strstr(mem, "032  00000000000004"));
  sw(a, 2, 1); key(a, 31); sim_advance(a->sim, 600 * 185);
  CHECK(!strcmp(shown(a), " 8.00          "));
  np_memory_debug(a, mem, sizeof mem);
  CHECK(strstr(mem, "03A  0000000000032F"));    /* in A, its last step */
  CHECK(strstr(mem, "03D  0000000000032F"));
  /* from the keyboard, b runs alone: 5 x, then its RTN halts it with the
     pointer on the next step (D6) */
  KEYS(56, 32); sim_advance(a->sim, 600 * 185);
  CHECK(!strcmp(shown(a), " 5.00          "));
  /* SST (RUN) in b: from b-000 to its step 1 and on; executing its last step leaves the pointer on it (OH PDF 134 /
     p. 130: "set at the final step"); a further SST goes to the next step, b's marker, and runs nothing (an owner's
     HP-95C; OH p. 129), and the one after runs b's step 1; f RTN goes to b-000 */
  KEYS(63, 32, 54, 54, 54);                     /* 5, x, RTN: on to b's 9 */
  np_memory_debug(a, mem, sizeof mem);
  CHECK(strstr(mem, "03D  0000000000062E"));
  key(a, 54);                                   /* 9: the last step, the pointer stays on it */
  np_memory_debug(a, mem, sizeof mem);
  CHECK(strstr(mem, "03D  0000000000062E"));
  key(a, 54);                                   /* again: to b-000 (A's last step's PC), X kept */
  CHECK(!strcmp(shown(a), " 9.00          "));
  np_memory_debug(a, mem, sizeof mem);
  CHECK(strstr(mem, "03D  0000000000032F"));
  key(a, 54);                                   /* and on: b's 5 runs (digit entry), the pointer on b-002 */
  CHECK(!strcmp(shown(a), " 5.            "));
  np_memory_debug(a, mem, sizeof mem);
  CHECK(strstr(mem, "03D  0000000000012F"));
  KEYS(61, 53);                                 /* f RTN: b-000 = A's last step */
  np_memory_debug(a, mem, sizeof mem);
  CHECK(strstr(mem, "03D  0000000000032F"));
  if (failures) fputs(mem, stderr);

  /* a fourth pending return is an error (SEE 3): A calls b, b C, C d,
     d A */
  a = fresh(a, argv[1]);
  sw(a, 2, 0); key(a, 32);
  sw(a, 2, 1); KEYS(63, 32); sw(a, 2, 0); key(a, 33);
  sw(a, 2, 1); KEYS(63, 33); sw(a, 2, 0); key(a, 34);
  sw(a, 2, 1); KEYS(63, 34); sw(a, 2, 0); key(a, 31);
  sw(a, 2, 1); KEYS(55, 47, 31); sim_advance(a->sim, 900 * 185);
  CHECK(!strncmp(shown(a), " 5EE 3", 6));       /* SEE 3 */
  key(a, 61); CHECK(!strcmp(shown(a), " 5.00          "));  /* a key clears it */

  /* labels are found within one program (D4): A: 1, GTO 3, 9, LBL 3, 2, +,
     GSB 7, RTN, LBL 7, 2, x; JUMP b 5 to b: 9, LBL 5, 4, +. b's LBL 3 is
     never found from A: GTO 3 in b gives SEE 4. */
  a = fresh(a, argv[1]);
  sw(a, 2, 0);
  KEYS(56, 63, 58, 38, 61, 63, 58, 57, 59,     /* 1 GTO 3 9 LBL 3 2 + */
       53, 36, 61, 53, 61, 63, 36, 57, 39);    /* GSB 7 RTN LBL 7 2 x */
  sw(a, 2, 1); key(a, 31); sim_advance(a->sim, 900 * 185);
  CHECK(!strcmp(shown(a), " 6.00          "));  /* (1 + 2) x 2 */
  KEYS(58, 53, 36); sim_advance(a->sim, 900 * 185);  /* keyboard GSB 7 */
  CHECK(!strcmp(shown(a), " 6.00          "));
  KEYS(63, 32);
  sw(a, 2, 0); KEYS(63, 58);                    /* b: GTO 3 */
  sw(a, 2, 1); KEYS(55, 63, 32, 64); sim_advance(a->sim, 900 * 185);
  CHECK(!strncmp(shown(a), " 5EE 4", 6));       /* SEE 4 */
  a = fresh(a, argv[1]);
  sw(a, 2, 0); KEYS(56, 62, 63, 32, 47);        /* A: 1, JUMP b 5 */
  sw(a, 2, 1); KEYS(63, 32);
  sw(a, 2, 0); KEYS(38, 61, 63, 47, 46, 59);    /* b: 9, LBL 5, 4, + */
  sw(a, 2, 1); key(a, 31); sim_advance(a->sim, 900 * 185);
  CHECK(!strcmp(shown(a), " 5.00          "));
  np_memory_debug(a, mem, sizeof mem);
  CHECK(strstr(mem, "03A  0100000052F12F"));    /* it ends in b */

  /* improper math is SEE 5 */
  KEYS(56, 21, 65, 24); CHECK(!strncmp(shown(a), " 5EE 5", 6));
  key(a, 55);

  /* FIX n, SCI n, ENG n: one step each */
  KEYS(56, 57, 58, 21);
  KEYS(61, 22, 57); CHECK(!strcmp(shown(a), " 1.23        02"));
  KEYS(61, 22, 38); CHECK(!strcmp(shown(a), " 1.230000000 02"));
  KEYS(61, 23, 46); CHECK(!strcmp(shown(a), " 123.00      00"));
  KEYS(61, 23, 47); CHECK(!strcmp(shown(a), " 123.000     00"));
  KEYS(61, 23, 36); CHECK(!strcmp(shown(a), " 123.00000   00"));
  KEYS(61, 21, 65); CHECK(!strcmp(shown(a), " 123.          "));
  KEYS(61, 21, 57); CHECK(!strcmp(shown(a), " 123.00        "));
  if (failures) fputs(mem, stderr);

  /* memory full: the 201st step is SEE 2 and nothing is lost */
  a = fresh(a, argv[1]);
  sw(a, 2, 0);
  for (int i = 0; i < 200; i++) key(a, 56);
  np_memory_debug(a, mem, sizeof mem);
  CHECK(strstr(mem, "031  09999999999200"));
  key(a, 57); CHECK(!strncmp(shown(a), " 5EE 2", 6));
  np_memory_debug(a, mem, sizeof mem);
  CHECK(strstr(mem, "031  09999999999200"));
  CHECK(strstr(mem, "013  00000011111111"));  /* steps 197-200: 1s, no 2 */
  if (failures) fputs(mem, stderr);

  /* STO i and RCL i: I 0-9 are R0-R9, 10-15 are R.0-R.5 (0x33-0x38); anything else is SEE 7, and
     never the registers that hold the programs' lengths. CLEAR STACK; ISZ and DSZ on I; y-hat
     with n = 0 is SEE 5. */
  a = fresh(a, argv[1]);
  KEYS(58, 35, 52, 47, 61, 35);                 /* 3 STO I, 5 STO i */
  CHECK(strncmp(shown(a), " 5EE", 4));
  KEYS(56, 57, 35, 52, 47, 61, 35);             /* 12 STO I, 5 STO i: R.2 */
  CHECK(strncmp(shown(a), " 5EE", 4));
  KEYS(56, 56, 35, 52, 47, 61, 35);             /* 11 STO I, 5 STO i: R.1 */
  CHECK(strncmp(shown(a), " 5EE", 4));
  KEYS(56, 47, 35, 52, 47, 61, 35);             /* 15 STO I, 5 STO i: R.5 */
  CHECK(strncmp(shown(a), " 5EE", 4));
  KEYS(56, 48, 35, 52, 47, 61, 35);             /* 16 STO I: SEE 7 (R.6 would be 0x39) */
  CHECK(!strncmp(shown(a), " 5EE 7", 6));
  key(a, 55);
  KEYS(57, 65, 35, 52, 47, 61, 35);             /* 20 STO I */
  CHECK(!strncmp(shown(a), " 5EE 7", 6));
  key(a, 55);
  KEYS(56, 65, 65, 35, 52, 47, 61, 35);         /* 100 STO I */
  CHECK(!strncmp(shown(a), " 5EE 7", 6));
  key(a, 55);
  KEYS(56, 57, 35, 52, 55, 61, 45);             /* 12 STO I, CLx, RCL i: R.2 = 5 */
  CHECK(!strcmp(shown(a), " 5.00          "));
  KEYS(56, 56, 35, 52, 55, 61, 45);             /* 11 STO I, CLx, RCL i: R.1 = 5 */
  CHECK(!strcmp(shown(a), " 5.00          "));
  KEYS(56, 65, 35, 52, 47, 55, 61, 45);         /* 10 STO I, 5, CLx, RCL i: R.0 = 0, no error */
  CHECK(!strcmp(shown(a), " 0.00          "));
  KEYS(56, 58, 35, 52, 55, 61, 45);             /* 13 STO I, CLx, RCL i: R.3 = 0 (never stored) */
  CHECK(!strcmp(shown(a), " 0.00          "));
  KEYS(56, 47, 35, 52, 55, 61, 45);             /* 15 STO I, CLx, RCL i: R.5 = 5 */
  CHECK(!strcmp(shown(a), " 5.00          "));
  np_memory_debug(a, mem, sizeof mem);
  CHECK(strstr(mem, "033  00000000000000"));      /* R.1, R.2, R.5 by STO i; R.0, R.3 untouched */
  CHECK(strstr(mem, "034  05000000000000"));
  CHECK(strstr(mem, "035  05000000000000"));
  CHECK(strstr(mem, "038  05000000000000"));
  CHECK(strstr(mem, "036  00000000000000"));
  KEYS(62, 13);                                 /* CLEAR Sigma (y-hat with n = 0 but Sigma x = 5 does not return: reported) */
  KEYS(56, 57, 35, 52);                         /* I = 12 again */
  KEYS(61, 52, 61, 52, 62, 52);                 /* ISZ ISZ DSZ: I = 13 */
  KEYS(56, 21, 57, 21, 58, 62, 11);             /* 1 2 3, CLEAR STACK */
  CHECK(!strcmp(shown(a), " 0.00          "));
  KEYS(12); CHECK(!strcmp(shown(a), " 0.00          "));
  KEYS(47, 62, 66); CHECK(!strncmp(shown(a), " 5EE 5", 6));   /* y-hat (the 97's P<>S byte) with n = 0 is SEE 5 */
  key(a, 55);
  np_memory_debug(a, mem, sizeof mem);
  CHECK(strstr(mem, "003  05000000000000"));
  CHECK(strstr(mem, "00F  01300000000001"));
  CHECK(strstr(mem, "031  09999999999000"));
  if (failures) fputs(mem, stderr);

  /* Phase 5, Owner's Handbook examples that need only phase 3 features.
     OH PDF 194-195 (printed 190-191), miles and kilometres: program A
     prints the miles and the time as h.mm; program B converts km to miles
     and JUMPs into A at LBL 9. (g CLEAR A and B are omitted: the memory
     is new. PDF 192: a JUMP to the same program is stored as GTO n.) */
  a = fresh(a, argv[1]);
  sw(a, 1, 0);                                  /* MAN: PRINT x only */
  sw(a, 2, 0);
  KEYS(35, 65, 12,                              /* A: STO 0, R-down */
       61, 63, 38,                              /*    LBL 9 */
       35, 56, 61, 21, 65, 14,                  /*    STO 1, FIX 0, PRINT x */
       45, 65, 24, 61, 24,                      /*    RCL 0, /, H.MS */
       61, 21, 57, 14);                         /*    FIX 2, PRINT x */
  sw(a, 2, 1); KEYS(63, 32); sw(a, 2, 0);
  KEYS(35, 65, 12, 56, 66, 48, 65, 38, 58, 46, 46, 24,  /* B: STO 0, R-down, 1.609344 / */
       62, 63, 31, 38);                         /*    JUMP A 9 */
  np_memory_debug(a, mem, sizeof mem);
  CHECK(strstr(mem, "031  09999999999011"));    /* A: 11 steps */
  CHECK(strstr(mem, "032  00000000000012"));    /* B: 12 steps */
  sw(a, 2, 1); np_paper_clear(a);
  KEYS(56, 48, 58, 36, 21, 47, 47, 31); sim_advance(a->sim, 3000 * 185);
  CHECK(!strcmp(shown(a), " 29.45         "));  /* 1637 miles at 55 */
  CHECK(a->paper_lines == 2);                   /* 1637. and 29.45 */
  np_paper_clear(a);
  KEYS(56, 38, 65, 65, 21, 37, 47, 32); sim_advance(a->sim, 3000 * 185);
  CHECK(!strcmp(shown(a), " 13.53         "));  /* 1900 km at 85 */
  CHECK(a->paper_lines == 2);                   /* 1181. and 13.53 */
  if (failures) fputs(mem, stderr);

  /* OH PDF 175 (printed 171): three subroutine returns can be pending.
     A: GSB 1; LBL 1 GSB 2 RTN; LBL 2 GSB 3 RTN; LBL 3 1 RTN. PDF 196: a
     program called by its key (b) and JUMP B 5 into a routine of another
     program, whose RTN returns to the step after the GSB, in program A. */
  a = fresh(a, argv[1]);
  sw(a, 2, 0);
  KEYS(53, 56, 61, 63, 56, 53, 57, 61, 53, 61, 63, 57, 53, 58, 61, 53,
       61, 63, 58, 56, 61, 53);
  sw(a, 2, 1); key(a, 31); sim_advance(a->sim, 900 * 185);
  CHECK(!strcmp(shown(a), " 1.00          "));
  a = fresh(a, argv[1]);
  sw(a, 2, 0);                                  /* A: GSB 2, 9, ..., LBL 2, JUMP B 5 */
  KEYS(53, 57, 38, 61, 53, 61, 63, 57, 62, 63, 32, 47);
  KEYS(46);                                     /* (not reached: B's RTN returns) */
  sw(a, 2, 1); KEYS(63, 32); sw(a, 2, 0);
  KEYS(61, 63, 47, 58, 61, 53);                 /* B: LBL 5, 3, RTN */
  sw(a, 2, 1); key(a, 31); sim_advance(a->sim, 900 * 185);
  CHECK(!strcmp(shown(a), " 9.00          ")); /* RTN to A's 9 */
  np_memory_debug(a, mem, sizeof mem);
  CHECK(strstr(mem, "03D  0000000000032F"));    /* halted in A, at the step after RTN (D6) */
  if (failures) fputs(mem, stderr);

  /* Continuous Memory (spec section 1, D17): programs, registers, the
     display format and the trig mode survive power-off; the stack and
     LAST X are cleared and the pointer goes to A-000. */
  a = fresh(a, argv[1]);
  sw(a, 2, 0); KEYS(56, 59);                    /* A: 1 + */
  sw(a, 2, 1); KEYS(63, 32);
  sw(a, 2, 0); KEYS(57, 39);                    /* b: 2 x */
  sw(a, 2, 1); KEYS(47, 35, 65, 62, 22, 61, 21, 46);  /* 5 STO 0, RAD, FIX 4 */
  KEYS(46, 21, 58, 59);                         /* 4 ENTER 3 +: LAST X 3 */
  power_cycle(a);
  CHECK(!strcmp(shown(a), " 0.0000        "));
  np_memory_debug(a, mem, sizeof mem);
  CHECK(strstr(mem, "000  05000000000000"));    /* R0 */
  CHECK(strstr(mem, "02F  00000039123711"));    /* the programs */
  CHECK(strstr(mem, "03A  0000000000052F"));    /* A, its two steps */
  CHECK(strstr(mem, "03D  00000000000000"));    /* A-000, no returns */
  KEYS(61, 65); CHECK(!strcmp(shown(a), " 0.0000        "));  /* LAST X */
  KEYS(55, 56, 61, 36); CHECK(!strcmp(shown(a), " 0.8415        "));  /* RAD */
  KEYS(62, 23); power_cycle(a);
  KEYS(56, 61, 36); CHECK(!strcmp(shown(a), " 0.0157        "));  /* GRD */
  KEYS(62, 21); power_cycle(a);
  KEYS(56, 61, 36); CHECK(!strcmp(shown(a), " 0.0175        "));  /* DEG */
  key(a, 31); sim_advance(a->sim, 600 * 185);   /* A still runs */
  CHECK(!strcmp(shown(a), " 1.0175        "));
  if (failures) fputs(mem, stderr);

  /* Bank 2 (spec D28): the 95C's third ROM bank, an overlay on pages 1 and 3. Its
     gate b2_gate (bank 1 @6030) is "bank2 on"; bank 2's @6034 is "bank2 off" and
     bank 1's @6035 the return it continues at; both display and CLEAR A-D (below)
     go through them. The bank bit never changes. */
  { rom_word_t w = 0;
    CHECK(sim_read_rom(a->sim, 1, 06030, &w) && w == 01510);
    CHECK(sim_read_rom(a->sim, 2, 06034, &w) && w == 01560);
    CHECK(sim_read_rom(a->sim, 1, 06035, &w) && w == 01020);
    CHECK(sim_read_rom(a->sim, 0, 06035, &w) && w != 01020); }

  /* CLEAR A-D (phase 4, ncd/95c/95c-clr.asm): in PRGM mode a program goes and the
     programs after it move down, the pointer at its marker (OH PDF 113-114); in RUN it
     only cancels the g (PDF 129). A: 1 + 2. b: 3 x. C: 9. */
  a = fresh(a, argv[1]);
  sw(a, 2, 0); KEYS(56, 59, 57);
  sw(a, 2, 1); KEYS(63, 32); sw(a, 2, 0); KEYS(58, 39);
  sw(a, 2, 1); KEYS(63, 33); sw(a, 2, 0); KEYS(38);
  np_memory_debug(a, mem, sizeof mem);
  CHECK(strstr(mem, "02F  00193913123711"));
  CHECK(strstr(mem, "031  09999999999003"));
  sw(a, 2, 1); KEYS(62, 31);                        /* RUN: g CLEAR A only cancels */
  sw(a, 2, 0);
  np_memory_debug(a, mem, sizeof mem);
  CHECK(strstr(mem, "02F  00193913123711"));
  KEYS(62, 32);                                     /* g CLEAR b */
  CHECK(!strcmp(shown(a), " b-000   1b1  b"));
  np_memory_debug(a, mem, sizeof mem);
  CHECK(strstr(mem, "02F  00000019123711"));        /* C's 9 moved down */
  CHECK(strstr(mem, "031  09999999999003"));
  CHECK(strstr(mem, "032  00000000000000"));        /* b is empty */
  CHECK(strstr(mem, "039  00000000000001"));
  KEYS(62, 32); CHECK(!strcmp(shown(a), " b-000   1b1  b"));   /* an empty program */
  KEYS(62, 33);                                     /* g CLEAR C */
  CHECK(!strcmp(shown(a), " C-000   1b1  C"));
  np_memory_debug(a, mem, sizeof mem);
  CHECK(strstr(mem, "02F  00000000123711"));
  CHECK(strstr(mem, "039  00000000000000"));
  KEYS(62, 31);                                     /* g CLEAR A */
  CHECK(!strcmp(shown(a), " A-000   1b1  A"));
  np_memory_debug(a, mem, sizeof mem);
  CHECK(strstr(mem, "02F  00000000000000"));
  CHECK(strstr(mem, "031  09999999999000"));

  /* the label search, a register at a time (phase 4; D24, D40) */
  a = fresh(a, argv[1]);
  label_search_tests(a);

  /* R.0-R.5 (phase 4, spec D33): STO . n and RCL . n reach R.0 = n, R.1 = sum x,
     R.2 = sum x^2, R.3 = sum y, R.4 = sum y^2, R.5 = sum xy, which Sigma+ fills
     (the 97's registers 0x33-0x38 here). y = 2 ENTER x = 3 Sigma+. */
  a = fresh(a, argv[1]);
  KEYS(57, 21, 58, 67);                           /* 2 ENTER 3 Sigma+ */
  static const char *const rdot[6] = {" 1.00          ", " 3.00          ", " 9.00          ",
                                      " 2.00          ", " 4.00          ", " 6.00          "};
  static const int dot_key[6] = {65, 56, 57, 58, 46, 47};
  for (int k = 0; k < 6; k++) {
    KEYS(45, 66, dot_key[k]);                     /* RCL . k */
    CHECK(!strcmp(shown(a), rdot[k]));
  }
  KEYS(36, 35, 66, 47);                           /* 7 STO . 5 */
  KEYS(37, 35, 66, 65);                           /* 8 STO . 0 */
  np_memory_debug(a, mem, sizeof mem);
  CHECK(strstr(mem, "033  08000000000000"));      /* R.0 */
  CHECK(strstr(mem, "038  07000000000000"));      /* R.5 */
  CHECK(strstr(mem, "034  03000000000000"));      /* R.1 is untouched */
  KEYS(55, 45, 66, 47); CHECK(!strcmp(shown(a), " 7.00          "));
  /* CLEAR REG clears R0-R9 and R.0-R.5 and leaves I (OH PDF 68) */
  KEYS(58, 35, 56); KEYS(46, 35, 52);             /* 3 STO 1, 4 STO I */
  KEYS(62, 12);                                   /* g CLEAR REG */
  np_memory_debug(a, mem, sizeof mem);
  CHECK(strstr(mem, "001  00000000000000"));      /* R1 */
  CHECK(strstr(mem, "00F  04000000000000"));      /* I stays */
  static const char *const rdot_reg[6] = {"033", "034", "035", "036", "037", "038"};
  for (int k = 0; k < 6; k++) {
    char want[24]; snprintf(want, sizeof want, "%s  00000000000000", rdot_reg[k]);
    CHECK(strstr(mem, want));                     /* R.0-R.5 */
  }
  CHECK(strstr(mem, "039  00000000000001") || strstr(mem, "039  00000000000000")); /* C's length is not R.n */

  /* The printer glyphs the 97 lacks (spec D34): J, pi, y-hat and Delta are drawn in the
     95C's pick chip, in codes 0x16, 0x1a, 0x1b, 0x1c; all different, none blank, and the
     arrows and the 97's letters are still there. */
  {
    const segment_bitmap_t *font = calcdef_get_char_gen(sim_get_calcdef(a->sim), "pick");
    CHECK(font);
    static const int newg[4] = {0x16, 0x1a, 0x1b, 0x1c};
    for (int i = 0; i < 4; i++) {
      CHECK(font[newg[i]] != 0 && font[newg[i]] != font[0x3e]);
      for (int j = 0; j < i; j++) CHECK(font[newg[i]] != font[newg[j]]);
      for (int c = 0; c < 64; c++) if (c != newg[i]) CHECK(font[newg[i]] != font[c]);
    }
    CHECK(font[0x2d] != 0 && font[0x2e] != 0);                /* the up and down arrows */
  }

  /* L.R., y-hat, %Sigma, CLEAR Sigma and H.MS- (phase 4; D41-D44) */
  a = fresh(a, argv[1]);
  stat_tests(a);

  np_close(a);
  if (failures) return 1;
  puts("hp95c: phase 2 and 3 checks pass");
  return 0;
}
