/* SPDX-License-Identifier: GPL-2.0-or-later
 * The reconstructed HP-95C's PRINT A (ncd/95c/95c-prt.asm and the
 * generated 95c-ptab.asm, bank 3): the listing `A-000 LBLA`, `A-001 X2` ... of every one of
 * the 256 step bytes, decoded from the paper glyph by glyph and compared with the step
 * table's print column (ncd/95c/95c-steps.tsv), left-justified, the mnemonic right-aligned in
 * six columns after the program's letter, `-` and step number.
 * usage: hp95c_print KML STEPS_TSV [COMPLEX_OPERATIONS_LISTING]
 */
#include "app.h"
#include "calcdef.h"
#include "program_loader.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <stdint.h>

static int failures;
#define CHECK(x) do { if (!(x)) { fprintf(stderr, "hp95c_print line %d: %s\n", __LINE__, #x); failures++; } } while (0)

#include "hp95c_paper.h"

static const char *shown(np_app *a) { return np_display_text(a); }
static char names[256][16];

/* a listing/TRACE line as the book prints it (PDF 125, 134, 137: measured by the second reading): "A-001 ", then
   the step's name from the next column, left-justified; a one-glyph name is indented by two blanks ("+" at column 8) */
static void fmt_line(char *out, char letter, int n, const char *m) {
  int glyphs = 0;
  for (const char *p = m; *p; p++) if ((*p & 0xc0) != 0x80 && (unsigned char)*p != 0xcc) glyphs++;
  for (const char *p = m; (p = strstr(p, "\xe2\x81\xbb")); p += 3) glyphs--;
  const char *ind = "";                       /* + - x / . in the third cell, a digit in the fourth, other one-glyph names in the second */
  if (glyphs == 1) {
    if (m[0] >= '0' && m[0] <= '9') ind = "   ";
    else if (strchr("+-.", m[0]) || !strcmp(m, "\xc3\x97") || !strcmp(m, "\xc3\xb7")) ind = "  ";
    else ind = " ";
  }
  sprintf(out, "%c-%03d %s%s", letter, n, ind, m);
}
static void trimmed(char *dst, const char *src) {
  while (*src == ' ') src++;
  strcpy(dst, src);
  size_t len = strlen(dst); while (len && dst[len - 1] == ' ') dst[--len] = 0;
}
static void set_len(np_app *a, int reg, int n) {
  uint64_t v = 0; CHECK(sim_read_ram(a->sim, reg, &v));
  v = (v & ~(uint64_t)0xfff) | (uint64_t)(((n / 100) << 8) | (((n / 10) % 10) << 4) | (n % 10));
  CHECK(sim_write_ram(a->sim, reg, &v));
}


/* ---- Phase 5: the Owner's Handbook examples that print. A fresh calculator, MAN/TRACE/NORM and PRGM/RUN set,
   keys pressed, the tape decoded and compared line by line (a blank line is "") */
static void keys(np_app *a, const int *k, int n) { for (int i = 0; i < n; i++) key(a, k[i]); }
#define KS(...) do { const int k_[] = {__VA_ARGS__}; keys(a, k_, (int)(sizeof k_ / sizeof k_[0])); } while (0)
/* The long listing exercises the gap between the mnemonic and step number
   writes. The PICK may finish a partial row when that gap is too long. */
static void long_listing(const char *kml, const char *path) {
  static np_program listing;
  static np_prog_report report;
  char error[256];
  if (!np_program_parse_file(path, &listing, error, sizeof error)) {
    fprintf(stderr, "%s: %s\n", path, error);
    failures++;
    return;
  }
  CHECK(listing.count == 123);
  const segment_bitmap_t *font;
  np_app *a = oh_open(NULL, kml, &font);
  np_prog_options options = {.clear = true};
  if (np_program_load(a, &listing, &options, &report) != NP_PROG_OK ||
      report.steps_verified != listing.count) {
    fprintf(stderr, "%s: %s\n", path, report.message);
    failures++;
    np_close(a);
    return;
  }

  sw(a, 1, 0);
  np_paper_clear(a);
  KS(63, 31, 61, 31); /* GTO A, f A (PRINT) */
  unsigned lines = (unsigned)listing.count + 1;
  wait_idle(a, lines, 400000);
  CHECK(a->paper_lines == lines);
  for (unsigned r = 0; r < a->paper_lines && r < lines; r++) {
    char raw[600], got[600], want[128];
    row_text(a, font, r, raw);
    trimmed(got, raw);
    if (r) fmt_line(want, 'A', (int)r, listing.step[r - 1].mnemonic);
    else strcpy(want, "A-000 LBLA");
    if (strcmp(got, want)) {
      fprintf(stderr, "Complex Operations row %u: [%s], want [%s]\n", r, got, want);
      failures++;
    }
  }
  np_close(a);
}

int main(int argc, char **argv) {
  if (argc != 3 && argc != 4) return 2;
  FILE *f = fopen(argv[2], "r"); if (!f) { perror(argv[2]); return 2; }
  char line[512];
  while (fgets(line, sizeof line, f)) {
    if (line[0] == '#' || !strncmp(line, "code\t", 5)) continue;
    char *c[3] = {0}; int n = 0;
    for (char *s = strtok(line, "\t\n"); s && n < 3; s = strtok(NULL, "\t\n")) c[n++] = s;
    if (n >= 2) {
      snprintf(names[strtol(c[0], NULL, 16)], sizeof names[0], "%s", c[1]);
      /* OH PDF 214: the table records a JUMP relative (JP+k/n); the printer prints the target program's
         letter, JPBn for program A's listing (k = 1) ... */
      if (!strncmp(c[1], "JP+", 3)) snprintf(names[strtol(c[0], NULL, 16)], sizeof names[0], "JP%c%s", 'A' + (c[1][3] - '0'), c[1] + 5);
    }
  }
  fclose(f);
  if (argc == 4) long_listing(argv[1], argv[3]);
  np_app *a = start_95c(NULL, argv[1]);
  if (!a) return 1;
  const segment_bitmap_t *font = calcdef_get_char_gen(sim_get_calcdef(a->sim), "pick");
  CHECK(font);
  np_exact_advance(a, 200000);
  key(a, 55);
  sw(a, 1, 0);                                     /* MAN: only PRINT prints */
  sw(a, 2, 0);                                     /* PRGM */
  for (int i = 0; i < 7; i++) key(a, 56);          /* seven steps: one register */
  int printed = 0;
  for (int b0 = 0; b0 < 256; b0 += 7) {
    uint64_t v = 0;
    for (int i = 0; i < 7; i++) { int b = b0 + i < 256 ? b0 + i : 0x10; v |= (uint64_t)b << (8 * i); }
    CHECK(sim_write_ram(a->sim, 0x2f, &v));
    { uint64_t pc = 0; CHECK(sim_read_ram(a->sim, 0x3d, &pc)); pc &= ~(uint64_t)0xfff; CHECK(sim_write_ram(a->sim, 0x3d, &pc)); } /* PC := step 000 */
    np_paper_clear(a);
    key(a, 61); key(a, 31);                        /* f A: PRINT A */
    for (int w = 0; w < 400 && a->paper_lines < 8; w++) np_exact_advance(a, 100000);
    if (getenv("HP95C_DUMP")) fprintf(stderr, "paper_lines %u\n", a->paper_lines);
    CHECK(a->paper_lines == 8);
    for (unsigned r = 0; r < a->paper_lines && r < 8; r++) {
      char got[600]; row_text(a, font, r, got);
      if (getenv("HP95C_DUMP")) fprintf(stderr, "  [%s]\n", got);
      char want[64];
      if (r == 0) snprintf(want, sizeof want, "A-000 LBLA");
      else fmt_line(want, 'A', (int)r, names[b0 + (int)r - 1 < 256 ? b0 + (int)r - 1 : 0x10]);
      /* compare after the left blanks of the row (the line is left-justified) */
      const char *g = got; while (*g == ' ') g++;
      char trimmed[600]; snprintf(trimmed, sizeof trimmed, "%s", g);
      size_t len = strlen(trimmed); while (len && trimmed[len - 1] == ' ') trimmed[--len] = 0;
      if (strcmp(trimmed, want)) { if (getenv("HP95C_DUMP")) fprintf(stderr, "raw row %u: [%s]\n", r, got);
        fprintf(stderr, "row %u: [%s], want [%s]\n", r, trimmed, want); failures++; }
      if (r) printed++;
    }
  }
  CHECK(printed >= 256);
  /* PRINT b, C, d: four programs (lengths 2, 3, 0, 2: the global steps 1-2, 3-5, none, 6-7) */
  {
    const int len[4] = {2, 3, 0, 2}, reg[4] = {0x31, 0x32, 0x39, 0x3c}, first[4] = {0, 2, 5, 5};
    const int steps[7] = {0x02, 0x03, 0x04, 0x05, 0x06, 0x0a, 0x0b};   /* any bytes with names */
    uint64_t v = 0; for (int i = 0; i < 7; i++) v |= (uint64_t)steps[i] << (8 * i);
    CHECK(sim_write_ram(a->sim, 0x2f, &v));
    for (int p = 0; p < 4; p++) set_len(a, reg[p], len[p]);
    for (int p = 0; p < 4; p++) {
      uint64_t pc = 0; CHECK(sim_read_ram(a->sim, 0x3d, &pc)); pc &= ~(uint64_t)0xfff; CHECK(sim_write_ram(a->sim, 0x3d, &pc));
      np_paper_clear(a);
      key(a, 61); key(a, 31 + p);
      for (int w = 0; w < 400 && a->paper_lines < (unsigned)len[p] + 1; w++) np_exact_advance(a, 100000);
      np_exact_advance(a, 200000);
      CHECK(a->paper_lines == (unsigned)len[p] + 1);
      for (unsigned r = 0; r < a->paper_lines && r < (unsigned)len[p] + 1; r++) {
        char got[600], tr[600], want[80];
        row_text(a, font, r, got); trimmed(tr, got);
        if (getenv("HP95C_DUMP")) fprintf(stderr, "  program %c [%s]\n", 'A' + p, tr);
        if (r == 0) snprintf(want, sizeof want, "%c-000 LBL%c", 'A' + p, 'A' + p);
        else fmt_line(want, 'A' + p, (int)r, names[steps[first[p] + (int)r - 1]]);
        if (strcmp(tr, want)) { fprintf(stderr, "program %c row %u: [%s], want [%s]\n", 'A' + p, r, tr, want); failures++; }
      }
    }
  }
  /* NORM and TRACE keyboard: the symbol of each function, right-justified, with the number it ends;
     TRACE adds the result lines. TRACE running: each executed step, A-001 X2, then its result. */
  {
    #define LINES(want, n) do { \
      np_exact_advance(a, 12000000); \
      check_tape(a, font, #want, want, n, false); \
    } while (0)
    sw(a, 2, 1);
    sw(a, 1, 2); key(a, 55); np_paper_clear(a);
    key(a, 56); key(a, 21); key(a, 57); key(a, 59);
    const char *norm[] = {"1.00 ENT\xe2\x86\x91", "2.00   +"};
    LINES(norm, 2);
    sw(a, 1, 1); np_paper_clear(a);
    key(a, 56); key(a, 21); key(a, 57); key(a, 59);
    const char *trace[] = {"1.00 ENT\xe2\x86\x91", "2.00   +", "3.00  ***"};
    LINES(trace, 3);
    /* a program: X2, SQRT, R/S (bytes 02 03 00), run from step 000 in TRACE */
    uint64_t v = 0x000302; CHECK(sim_write_ram(a->sim, 0x2f, &v));
    set_len(a, 0x31, 3); set_len(a, 0x32, 0); set_len(a, 0x39, 0); set_len(a, 0x3c, 0);
    { uint64_t cur = 0; CHECK(sim_read_ram(a->sim, 0x3a, &cur)); cur = (cur & ~(((uint64_t)0xf << 48) | 0x3ffff)) | 0x003; CHECK(sim_write_ram(a->sim, 0x3a, &cur)); }   /* program A, its step 000 = 0, last step = 3 */
    { uint64_t pc = 0; CHECK(sim_read_ram(a->sim, 0x3d, &pc)); pc &= ~(uint64_t)0xfff; CHECK(sim_write_ram(a->sim, 0x3d, &pc)); }
    key(a, 55); key(a, 57); np_paper_clear(a);          /* x = 2 */
    key(a, 64);                                         /* R/S */
    const char *run[] = {"2.00 R/S", "A-001 X\xc2\xb2", "4.00  ***", "A-002 \xe2\x88\x9aX", "2.00  ***", "A-003 R/S"};
    LINES(run, 6);
    /* the same in NORM: the symbols of the keys only; a running program prints nothing (D13) */
    sw(a, 1, 2);
    { uint64_t pc = 0; CHECK(sim_read_ram(a->sim, 0x3d, &pc)); pc &= ~(uint64_t)0xfff; CHECK(sim_write_ram(a->sim, 0x3d, &pc)); }
    key(a, 55); key(a, 57); np_paper_clear(a);
    key(a, 64);
    const char *nrun[] = {"2.00 R/S"};
    LINES(nrun, 1);
    sw(a, 1, 0); np_paper_clear(a);
    { uint64_t pc = 0; CHECK(sim_read_ram(a->sim, 0x3d, &pc)); pc &= ~(uint64_t)0xfff; CHECK(sim_write_ram(a->sim, 0x3d, &pc)); }
    key(a, 55); key(a, 57); key(a, 64); np_exact_advance(a, 3000000);
    CHECK(a->paper_lines == 0);                         /* MAN: nothing */
  }
  /* PRGM mode with TRACE: the printer verifies each keyed step (OH PDF 125 / p. 121: D-001 S 1, D-002 X<>Y ...);
     NORM and MAN print nothing while keying (D13). Fresh calculator, program A: 1 ENTER 2 + STO 1. */
  {
    a = start_95c(a, argv[1]);
    font = calcdef_get_char_gen(sim_get_calcdef(a->sim), "pick");
    np_exact_advance(a, 200000); key(a, 55); np_paper_clear(a);
    sw(a, 2, 0); sw(a, 1, 1);
    const int ks[] = {56, 21, 57, 59, 35, 56};
    for (int i = 0; i < 6; i++) { key(a, ks[i]); np_exact_advance(a, 600000); }
    np_exact_advance(a, 3000000);
    uint64_t v = 0; CHECK(sim_read_ram(a->sim, 0x2f, &v));
    CHECK(a->paper_lines == 5);                         /* five steps: 1, ENTER, 2, +, STO 1 */
    for (unsigned r = 0; r < a->paper_lines && r < 5; r++) {
      char got[600], tr[600], want[80];
      row_text(a, font, r, got); trimmed(tr, got);
      fmt_line(want, 'A', (int)r + 1, names[(v >> (8 * r)) & 0xff]);
      if (getenv("HP95C_DUMP")) fprintf(stderr, "  keyed [%s]\n", tr);
      if (strcmp(tr, want)) { fprintf(stderr, "keyed step %u: [%s], want [%s]\n", r + 1, tr, want); failures++; }
    }
    np_paper_clear(a); sw(a, 1, 2); key(a, 57); np_exact_advance(a, 1500000);
    CHECK(a->paper_lines == 0);                         /* NORM, PRGM: nothing */
    sw(a, 1, 0); key(a, 57); np_exact_advance(a, 1500000);
    CHECK(a->paper_lines == 0);                         /* MAN: nothing */
    sw(a, 1, 1); key(a, 57); np_exact_advance(a, 3000000);
    CHECK(a->paper_lines == 1);                         /* TRACE again: the new step only */
  }
  /* PRINT STACK, PRINT REG and PRINT SIGMA (OH PDF 46, 64, 90): the header line, then each value with its label
     (T Z Y X; the arrow and R0-R9, R.0-R.5 at 0x33-0x38; N, SX, SX2, SY, SY2, SXY). */
  {
    a = start_95c(a, argv[1]);
    font = calcdef_get_char_gen(sim_get_calcdef(a->sim), "pick");
    np_exact_advance(a, 200000); key(a, 55); sw(a, 1, 0); sw(a, 2, 1);
    np_exact_advance(a, 3000000); np_paper_clear(a);          /* (the SEE 1 line of a new calculator) */
    for (int i = 0; i < 10; i++) { key(a, dig[(i + 1) % 10]); key(a, 35); key(a, dig[i]); }      /* (i+1) STO i */
    for (int i = 0; i < 6; i++) { key(a, dig[i + 1]); key(a, 35); key(a, 66); key(a, dig[i]); }  /* (i+1) STO .i */
    {
      uint64_t v; CHECK(sim_read_ram(a->sim, 0x33, &v));   /* R.0 is 0x33: the 97 would have printed 0x0a */
    }
    struct { int k1, k2; const char *want[24]; int n; } sc[3] = {
      {61, 12, {"1.00 \xe2\x86\x90 0", "2.00 \xe2\x86\x90 1", "3.00 \xe2\x86\x90 2", "4.00 \xe2\x86\x90 3", "5.00 \xe2\x86\x90 4", "6.00 \xe2\x86\x90 5", "7.00 \xe2\x86\x90 6", "8.00 \xe2\x86\x90 7", "9.00 \xe2\x86\x90 8", "0.00 \xe2\x86\x90 9",
        "1.00 \xe2\x86\x90.0", "2.00 \xe2\x86\x90.1", "3.00 \xe2\x86\x90.2", "4.00 \xe2\x86\x90.3", "5.00 \xe2\x86\x90.4", "6.00 \xe2\x86\x90.5"}, 16},
      {61, 13, {"1.00  N", "2.00 \xce\xa3X", "3.00 \xce\xa3X\xc2\xb2", "4.00 \xce\xa3Y", "5.00 \xce\xa3Y\xc2\xb2", "6.00 \xce\xa3XY"}, 6},
      {61, 11, {"1.00  T", "2.00  Z", "3.00  Y", "4.00  X"}, 4}};
    key(a, 56); key(a, 21); key(a, 57); key(a, 21); key(a, 58); key(a, 21); key(a, 46);   /* 1 2 3 4 ENTER'd: the stack */
    for (int s = 0; s < 3; s++) {
      np_paper_clear(a);
      key(a, sc[s].k1); key(a, sc[s].k2);
      np_exact_advance(a, 12000000);
      unsigned shown = 0;
      for (unsigned r = 0; r < a->paper_lines; r++) {
        char got[600], tr[600]; row_text(a, font, r, got); trimmed(tr, got);
        if (getenv("HP95C_DUMP")) fprintf(stderr, "  print [%s]\n", tr);
        if (!tr[0]) continue;                              /* the blank line the 97 code feeds first */
        if ((int)shown < sc[s].n && strcmp(tr, sc[s].want[shown])) { fprintf(stderr, "print %d row %u: [%s], want [%s]\n", s, shown, tr, sc[s].want[shown]); failures++; }
        shown++;
      }
      CHECK((int)shown == sc[s].n);
    }
  }
  /* ---- Phase 5 (printer): handbook examples ---- */
  {
    /* OH PDF 211 (p. 207): in NORM or TRACE an error is printed; in MAN not. 0 1/x is SEE 5. */
    a = oh_open(a, argv[1], &font);
    sw(a, 2, 1); sw(a, 1, 2);
    KS(dig[0], 44); wait_idle(a, 2, 400000);
    { const char *w[] = {"0.00 1/X", "SEE5"}; check_tape(a, font, "OH 211 NORM", w, 2, false); }
    key(a, 55); sw(a, 1, 0); np_paper_clear(a);
    KS(dig[0], 44); wait_idle(a, 1, 400000);
    CHECK(a->paper_lines == 0);

    /* OH PDF 46-49 (p. 42-45): the stack 4 3 2 1, PRINT STACK; R-down and PRINT STACK; X<>Y and PRINT STACK;
       CLEAR STACK and PRINT STACK */
    a = oh_open(a, argv[1], &font);
    sw(a, 2, 1); sw(a, 1, 0);
    KS(dig[4], 21, dig[3], 21, dig[2], 21, dig[1]);
    KS(61, 11); wait_idle(a, 4, 400000);
    { const char *w[] = {"4.00  T", "3.00  Z", "2.00  Y", "1.00  X"}; check_tape(a, font, "OH 46 stack", w, 4, false); }
    np_paper_clear(a); KS(12, 61, 11); wait_idle(a, 4, 400000);
    { const char *w[] = {"1.00  T", "4.00  Z", "3.00  Y", "2.00  X"}; check_tape(a, font, "OH 47 R-down", w, 4, false); }
    KS(12, 12, 12);                                     /* three more R-down: the book (PDF 52) is back at 4 3 2 1 */
    np_paper_clear(a); KS(11, 61, 11); wait_idle(a, 4, 400000);
    { const char *w[] = {"4.00  T", "3.00  Z", "1.00  Y", "2.00  X"}; check_tape(a, font, "OH 48 x<>y", w, 4, false); }
    np_paper_clear(a); KS(62, 11, 61, 11); wait_idle(a, 4, 400000);
    { const char *w[] = {"0.00  T", "0.00  Z", "0.00  Y", "0.00  X"}; check_tape(a, font, "OH 49 clear stack", w, 4, false); }

    /* OH PDF 50 (p. 46): the same in NORM: the digits just keyed go on the PR S line ("1.00 PR S"); R-down and
       x<>y print their symbols before PR S. 4 ENTER 3 ENTER 2 ENTER 1, PRINT STACK, R-down, PRINT STACK */
    a = oh_open(a, argv[1], &font);
    sw(a, 2, 1); sw(a, 1, 2);
    KS(dig[4], 21, dig[3], 21, dig[2], 21, dig[1], 61, 11); wait_idle(a, 7, 400000);
    { const char *w[] = {"4.00 ENT\xe2\x86\x91", "3.00 ENT\xe2\x86\x91", "2.00 ENT\xe2\x86\x91", "1.00 PR S", "4.00  T", "3.00  Z", "2.00  Y", "1.00  X"};
      check_tape(a, font, "OH 50 NORM stack", w, 8, false); }
    np_paper_clear(a); KS(12, 61, 11); wait_idle(a, 6, 400000);
    { const char *w[] = {"R\xe2\x86\x93", "PR S", "1.00  T", "4.00  Z", "3.00  Y", "2.00  X"}; check_tape(a, font, "OH 50 NORM R-down", w, 6, false); }
    np_paper_clear(a); KS(11, 61, 11); wait_idle(a, 6, 400000);
    { const char *w[] = {"X\xe2\x87\x84Y", "PR S", "1.00  T", "4.00  Z", "2.00  Y", "3.00  X"}; check_tape(a, font, "OH 51 NORM x<>y", w, 6, false); }

    /* OH PDF 94 (p. 90): the sums of x 3, 5, 8 and y 5, 7, 9: n 3, Sx 16, Sx2 98, Sy 21, Sy2 155, Sxy 122 */
    a = oh_open(a, argv[1], &font);
    sw(a, 2, 1); sw(a, 1, 2);                           /* NORM: the key's symbol is the header (D48) */
    KS(62, 13);                                         /* CLEAR Sigma */
    KS(dig[5], 21, dig[3], 67, dig[7], 21, dig[5], 67, dig[9], 21, dig[8], 67);
    np_paper_clear(a);
    KS(61, 13); wait_idle(a, 7, 400000);
    { const char *w[] = {"PR \xce\xa3", "3.00  N", "16.00 \xce\xa3X", "98.00 \xce\xa3X\xc2\xb2", "21.00 \xce\xa3Y", "155.00 \xce\xa3Y\xc2\xb2", "122.00 \xce\xa3XY"};
      check_tape(a, font, "OH 94 sums", w, 7, false); }

    /* OH PDF 194-195 (p. 190-191): miles and kilometres. Program A prints the miles and the time as h.mm; B converts
       km to miles and JUMPs into A. The tape: 1637. *** / 29.45 ***, then 1181. *** / 13.53 *** */
    a = oh_open(a, argv[1], &font);
    sw(a, 1, 0); sw(a, 2, 0);
    KS(35, 65, 12, 61, 63, 38, 35, 56, 61, 21, 65, 14, 45, 65, 24, 61, 24, 61, 21, 57, 14);   /* A */
    sw(a, 2, 1); KS(63, 32); sw(a, 2, 0);
    KS(35, 65, 12, 56, 66, 48, 65, 38, 58, 46, 46, 24, 62, 63, 31, 38);                       /* B */
    sw(a, 2, 1); np_paper_clear(a);
    KS(56, 48, 58, 36, 21, 47, 47, 31); wait_idle(a, 2, 400000);
    { const char *w[] = {"1637.  ***", "29.45  ***"}; check_tape(a, font, "OH 194 run", w, 2, false); }
    np_paper_clear(a);
    KS(56, 38, 65, 65, 21, 37, 47, 32); wait_idle(a, 2, 400000);
    { const char *w[] = {"1181.  ***", "13.53  ***"}; check_tape(a, font, "OH 195 run", w, 2, false); }

    /* OH PDF 176 (p. 172): the print-nnn subroutine, keyed in A and listed from its LBL 1 (A-001) */
    a = oh_open(a, argv[1], &font);
    sw(a, 1, 0); sw(a, 2, 0);
    KS(61, 63, 56, dig[1], dig[0], dig[0], 39, 11, dig[1], dig[0], 39, 13, 59, 59, 14, 61, 53);
    KS(63, 66, 31, 54);                                 /* GTO . A, SST: A-001 */
    CHECK(!strncmp(shown(a), " A-001", 6));
    np_paper_clear(a);
    KS(61, 31); wait_idle(a, 14, 400000);
    { const char *w[] = {"A-001 LBL1", "A-002    1", "A-003    0", "A-004    0", "A-005   \xc3\x97", "A-006 X\xe2\x87\x84Y", "A-007    1", "A-008    0",
                         "A-009   \xc3\x97", "A-010 R\xe2\x86\x91", "A-011   +", "A-012   +", "A-013 PRTX", "A-014 RTN"};
      check_tape(a, font, "OH 176 listing", w, 14, false); }

    /* OH PDF 173-175 (p. 169-171): the dice. Program b: a pseudo-random digit routine, run first as a subroutine
       (GSB 4) and then as part of the main program; a seed 0 < n < 1 and b print the two dice. The tape of the
       handbook: .2315478 6, 4; .3335897 4, 1; .9987562 5, 4; .9987563 5, 5; .21387963 2, 2; .6658975 6, 1 */
    a = oh_open(a, argv[1], &font);
    sw(a, 1, 0); sw(a, 2, 0);
    KS(62, 32);                                         /* g CLEAR b */
    KS(35, 65, 61, 14, 53, 46, 61, 63, 46, 45, 65, 38, 38, 36, 39, 62, 56, 35, 65, 48, 39, 56, 59, 61, 56, 61, 21, 65, 14);
    CHECK(!strcmp(shown(a), " b-018       14"));
    sw(a, 2, 1);
    { static const char *const seed[6] = {"2315478", "3335897", "9987562", "9987563", "21387963", "6658975"};
      static const char *const w[6][3] = {{"", "6.  ***", "4.  ***"}, {"", "4.  ***", "1.  ***"}, {"", "5.  ***", "4.  ***"},
                                          {"", "5.  ***", "5.  ***"}, {"", "2.  ***", "2.  ***"}, {"", "6.  ***", "1.  ***"}};
      for (int s = 0; s < 6; s++) {
        np_paper_clear(a);
        key(a, 66); for (const char *c = seed[s]; *c; c++) key(a, dig[*c - '0']);
        key(a, 32); wait_idle(a, 3, 400000);
        check_tape(a, font, "OH 170 dice", w[s], 3, false);
      } }

    /* OH PDF 196 (p. 192): keying the key of another program in program A shows only the step and its symbol */
    a = oh_open(a, argv[1], &font);
    sw(a, 2, 0);
    KS(dig[1], dig[1], dig[1], 32);
    CHECK(!strcmp(shown(a), " A-004        b"));

    /* OH PDF 70-71 (p. 66-67) and 92 (p. 88): a storage register that would exceed 9.999999999E99 is set to it, the
       operation is performed, SEE 6 is shown, and any key clears the error (and is not executed), showing X again.
       7.33E52 STO 1, 1E50 STO x 1 (the OH's example); and Sigma+ of 9E99 (its square overflows) */
    a = oh_open(a, argv[1], &font);
    sw(a, 2, 1); sw(a, 1, 0);
    KS(dig[7], 66, dig[3], dig[3], 23, dig[5], dig[2], 35, dig[1]);       /* 7.33 EEX 52 STO 1 */
    KS(dig[1], 23, dig[5], dig[0], 35, 39, dig[1]);                       /* 1 EEX 50 STO x 1 */
    np_exact_advance(a, 600000);
    CHECK(!strncmp(shown(a), " 5EE 6", 6));
    key(a, 55);                                                           /* the key only clears the error */
    CHECK(!strcmp(shown(a), " 1.000000000 50"));
    KS(55, 45, dig[1]);                                                   /* CLx, RCL 1 */
    CHECK(!strcmp(shown(a), " 9.999999999 99"));
    a = oh_open(a, argv[1], &font);
    sw(a, 2, 1); sw(a, 1, 0);
    KS(62, 13);                                                           /* CLEAR Sigma */
    KS(dig[9], 23, dig[9], dig[9], 67);                                   /* 9 EEX 99 Sigma+ */
    np_exact_advance(a, 600000);
    CHECK(!strncmp(shown(a), " 5EE 6", 6));
    key(a, 55);
    CHECK(!strcmp(shown(a), " 1.00          "));                         /* X = n */
    KS(45, 66, dig[2]); CHECK(!strcmp(shown(a), " 9.999999999 99"));      /* R.2 = the saturated sum of squares */
    KS(45, 66, dig[1]); CHECK(!strcmp(shown(a), " 9.000000000 99"));      /* R.1 = 9E99, not saturated */

    /* OH PDF 172-173 (p. 168-169): the quadratic roots program in A with its subroutine LBL 8: a, b, c in Z, Y, X;
       the tape prints the two roots: 1 1 -6 gives 2.00 and -3.00; 3 2 -1 gives 0.33 and -1.00 */
    a = oh_open(a, argv[1], &font);
    sw(a, 1, 0); sw(a, 2, 0);
    KS(62, 31);                                         /* g CLEAR A */
    KS(35, 58, 12, 35, 57, 12, 35, 56);                 /* STO 3, R-down, STO 2, R-down, STO 1 */
    KS(53, 37, 59, 45, 56, dig[2], 39, 24, 14);         /* GSB 8, +, RCL 1, 2, x, /, PRINT x */
    KS(53, 37, 49, 45, 56, dig[2], 39, 24, 14, 61, 53); /* GSB 8, -, RCL 1, 2, x, /, PRINT x, f RTN */
    KS(61, 63, 37, 45, 57, 22, 45, 57, 42, 45, 56, 45, 58, 39, dig[4], 39, 49, 41);   /* f LBL 8 ... sqrt(x) */
    CHECK(!strcmp(shown(a), " A-032       41"));       /* the book's 32 steps */
    sw(a, 2, 1); np_paper_clear(a);
    KS(dig[1], 21, dig[1], 21, dig[6], 22, 31); wait_idle(a, 2, 400000);
    CHECK(!strcmp(shown(a), "-3.00          "));
    { const char *w[] = {"2.00  ***", "-3.00  ***"}; check_tape(a, font, "OH 169 roots 1", w, 2, false); }
    np_paper_clear(a);
    KS(dig[3], 21, dig[2], 21, dig[1], 22, 31); wait_idle(a, 2, 400000);
    CHECK(!strcmp(shown(a), "-1.00          "));
    { const char *w[] = {"0.33  ***", "-1.00  ***"}; check_tape(a, font, "OH 169 roots 2", w, 2, false); }
    sw(a, 2, 0);                                        /* D6 (PDF 172-173: the routine ran off the end of A): the pointer is on the last step */
    CHECK(!strncmp(shown(a), " A-0", 4));

    /* OH PDF 116-117 (p. 112-113): the circle program in C, 2 / x2 pi x; 3 C = 7.07, 6 C = 28.27, 9 C = 63.62; the program
       stops at its last step (D6): PRGM then shows C-005 and its keycode 39 */
    a = oh_open(a, argv[1], &font);
    sw(a, 2, 0);
    KS(62, 33, dig[2], 24, 42, 62, dig[0], 39);         /* g CLEAR C, 2 / x2 g pi x */
    CHECK(!strcmp(shown(a), " C-005       39"));
    sw(a, 2, 1);
    KS(dig[3], 33); np_exact_advance(a, 600000); CHECK(!strcmp(shown(a), " 7.07          "));
    KS(dig[6], 33); np_exact_advance(a, 600000); CHECK(!strcmp(shown(a), " 28.27         "));
    KS(dig[9], 33); np_exact_advance(a, 600000); CHECK(!strcmp(shown(a), " 63.62         "));
    sw(a, 2, 0);
    CHECK(!strcmp(shown(a), " C-005       39"));      /* "after the instruction in step C-005 has been executed, the calculator stops there" */
    sw(a, 2, 1); KS(31); np_exact_advance(a, 300000);   /* a key that selects an empty program executes nothing */
    CHECK(!strcmp(shown(a), " 63.62         "));

    /* OH PDF 133-134 (p. 129-130): the Pythagorean program single-stepped in RUN (SST held shows the step and its keycode,
       released executes it): 73 ENTER 99, then x2 9801, x<>y 73, x2 5329, + 15130, sqrt 123; then GTO A, PRINT A: the
       listing, after which the pointer is at A-000 (D6) */
    a = oh_open(a, argv[1], &font);
    sw(a, 2, 0); sw(a, 1, 0);
    KS(42, 11, 42, 59, 41);                             /* x2, x<>y, x2, +, sqrt */
    sw(a, 2, 1);
    KS(63, 31);                                         /* GTO A */
    KS(dig[7], dig[3], 21, dig[9], dig[9]);             /* 73 ENTER 99 */
    { static const char *const hold[5] = {" A-001       42", " A-002       11", " A-003       42", " A-004       59", " A-005       41"};
      static const char *const done[5] = {" 9801.00       ", " 73.00         ", " 5329.00       ", " 15130.00      ", " 123.00        "};
      for (int i = 0; i < 5; i++) {
        sim_key(a->sim, 54, true); sim_advance(a->sim, 40000);
        CHECK(!strcmp(shown(a), hold[i]));
        sim_key(a->sim, 54, false); sim_advance(a->sim, 60000);
        CHECK(!strcmp(shown(a), done[i]));
      } }
    sw(a, 2, 0); CHECK(!strcmp(shown(a), " A-005       41"));     /* "the calculator is set at the final step" */
    sw(a, 2, 1);
    KS(63, 31); np_paper_clear(a);
    KS(61, 31); wait_idle(a, 6, 400000);
    { const char *w[] = {"A-000 LBLA", "A-001 X\xc2\xb2", "A-002 X\xe2\x87\x84Y", "A-003 X\xc2\xb2", "A-004   +", "A-005 \xe2\x88\x9aX"};
      check_tape(a, font, "OH 130 listing", w, 6, false); }
    sw(a, 2, 0); CHECK(!strcmp(shown(a), " A-000   1b1  A"));     /* "then returns to step A-000 and stops" */

    /* OH PDF 125-126 (p. 121-122): the parallel resistances program in D, keyed in PRGM mode at TRACE (the tape verifies
       each step), listed (PRINT D) and run: 1500 ENTER 2200 D = 891.89 */
    a = oh_open(a, argv[1], &font);
    sw(a, 2, 0); sw(a, 1, 1);
    KS(62, 34);                                         /* g CLEAR D */
    np_paper_clear(a);
    KS(35, 56, 11, 39, 61, 65, 45, 56, 59, 24);         /* STO 1, x<>y, x, LAST x, RCL 1, +, / */
    wait_idle(a, 7, 400000);
    { const char *w[] = {"D-001 S 1", "D-002 X\xe2\x87\x84Y", "D-003   \xc3\x97", "D-004 LSTX", "D-005 R 1", "D-006   +", "D-007   \xc3\xb7"};
      check_tape(a, font, "OH 125 load", w, 7, false); }
    sw(a, 1, 0); np_paper_clear(a);
    KS(61, 34); wait_idle(a, 8, 400000);                        /* PRINT D (the listing) */
    { const char *w[] = {"D-000 LBLD", "D-001 S 1", "D-002 X\xe2\x87\x84Y", "D-003   \xc3\x97", "D-004 LSTX", "D-005 R 1", "D-006   +", "D-007   \xc3\xb7"};
      check_tape(a, font, "OH 126 listing", w, 8, false); }
    sw(a, 2, 1); np_paper_clear(a);
    KS(dig[1], dig[5], dig[0], dig[0], 21, dig[2], dig[2], dig[0], dig[0], 34); sim_advance(a->sim, 3000 * 185);
    CHECK(!strcmp(shown(a), " 891.89        "));
    CHECK(a->paper_lines == 0);                         /* MAN: nothing printed by the run */

    /* OH PDF 137 (p. 133): the Pythagorean program with PRINT x added: keyed, the top gets a PRINT x inserted
       (GTO . A, BST at the top), then listed */
    a = oh_open(a, argv[1], &font);
    sw(a, 2, 0); sw(a, 1, 0);
    KS(42, 11, 14, 42, 59, 41, 14);                     /* x2, x<>y, PRINT x, x2, +, sqrt, PRINT x */
    KS(63, 66, 31);                                     /* GTO . A */
    CHECK(!strcmp(shown(a), " A-000   1b1  A"));
    KS(61, 54, 61, 54);                                 /* BST, BST: stays at the top */
    CHECK(!strcmp(shown(a), " A-000   1b1  A"));
    KS(14);
    CHECK(!strcmp(shown(a), " A-001       14"));
    KS(63, 66, 31);                                     /* GTO . A again: the listing starts at the current step */
    np_paper_clear(a);
    KS(61, 31); wait_idle(a, 9, 400000);
    { const char *w[] = {"A-000 LBLA", "A-001 PRTX", "A-002 X\xc2\xb2", "A-003 X\xe2\x87\x84Y", "A-004 PRTX", "A-005 X\xc2\xb2", "A-006   +", "A-007 \xe2\x88\x9aX", "A-008 PRTX"};
      check_tape(a, font, "OH 137 listing", w, 9, false); }

    /* OH PDF 146-147 (p. 142-143): the loop of integers and square roots in D; listed (PDF 147 prints the listing), then run
       from D. The book prints no tape for the run: the table 1 1, 2 1.41, 3 1.73 ... with a space after each pair is COMPUTED
       (what the program must print), not read from the book */
    a = oh_open(a, argv[1], &font);
    sw(a, 2, 0); sw(a, 1, 0);
    KS(62, 34, dig[0], 35, 56, 61, 63, 36, 56, 35, 59, 56, 45, 56, 14, 41, 14, 61, 14, 63, 36);
    np_paper_clear(a);
    KS(61, 34); wait_idle(a, 12, 400000);
    { const char *w[] = {"D-000 LBLD", "D-001    0", "D-002 S 1", "D-003 LBL7", "D-004    1", "D-005 S+1", "D-006 R 1", "D-007 PRTX", "D-008 \xe2\x88\x9aX", "D-009 PRTX", "D-010 SPC", "D-011 GTO7"};
      check_tape(a, font, "OH 147 listing", w, 12, false); }
    sw(a, 2, 1); np_paper_clear(a);
    key(a, 34);
    for (int w = 0; w < 600 && a->paper_lines < 9; w++) np_exact_advance(a, 100000);
    key(a, 55);                                         /* any key stops it */
    np_exact_advance(a, 3000000);
    { const char *w[] = {"1.00  ***", "1.00  ***", "", "2.00  ***", "1.41  ***", "", "3.00  ***", "1.73  ***", ""};
      unsigned n = 9;
      for (unsigned r = 0; r < n && r < a->paper_lines; r++) {
        char g[600], tr[600]; row_text(a, font, r, g); trimmed(tr, g);
        if (getenv("HP95C_DUMP")) fprintf(stderr, "  OH 146 run [%s]\n", tr);
        if (strcmp(tr, w[r])) { fprintf(stderr, "OH 146 run row %u: [%s], want [%s]\n", r, tr, w[r]); failures++; }
      }
      CHECK(a->paper_lines >= n); }
  }
  np_close(a);
  if (failures) return 1;
  puts("hp95c_print: PRINT A-d list all 256 step mnemonics; TRACE and NORM print executed steps and key symbols; PRINT STACK, REG and SIGMA");
  return 0;
}
