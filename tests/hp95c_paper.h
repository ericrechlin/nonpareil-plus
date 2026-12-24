/* SPDX-License-Identifier: GPL-2.0-only; the character tables are from src/pick.c, Copyright 2007-2010 Eric Smith <eric@brouhaha.com> */
#ifndef NP_TEST_HP95C_PAPER_H
#define NP_TEST_HP95C_PAPER_H
enum { key_settle = 60000 };
#include "hp95c_keys.h"

static const int dig[10] = {65, 56, 57, 58, 46, 47, 48, 36, 37, 38};

/* the printer's 64 codes as the table's glyphs (src/pick.c; D34 adds J pi y-hat Delta) */
static const char *const glyph[64] = {
  "N","L","G","O","P","R","S","T","%","W","A","B","C","D","E","I",
  "Y","M","\xe2\x81\xbb\xc2\xb9","H","\xe2\x88\x9a","F","J","\xe2\x86\x92","\xc2\xb2","\xcb\xa3","\xcf\x80","\xc5\xb7","\xce\x94","←","e","i",
  "=","\xe2\x89\xa0",">","\xe2\x89\xa4","X","Z","x\xcc\x84","\xe2\x87\x84","\xce\xa3","<","!","/","\xc3\xb7","\xe2\x86\x91","\xe2\x86\x93","\xc3\x97",
  "0","1","2","3","4","5","6","7","8","9",".","-","+","*"," ","<cr>"};

/* one paper row to text (blanks kept), 24 cells of 7 columns */
static void row_text(np_app *a, const segment_bitmap_t *font, unsigned row, char *out) {
  out[0] = 0;
  for (unsigned col = 0; col < NP_PAPER_WIDTH / 7; col++) {
    int found = -1;
    for (int ch = 0; ch < 64 && found < 0; ch++) {
      segment_bitmap_t bits = font[ch]; uint8_t g[7] = {0};
      for (int i = 0; i < 5; ++i) {
        g[6-i] = ((bits << 6) & 0x40) + (bits & 0x20) + ((bits >> 6) & 0x10) + ((bits >> 12) & 8) +
                 ((bits >> 18) & 4) + ((bits >> 24) & 2) + ((bits >> 30) & 1);
        bits >>= 1;
      }
      if (!memcmp(g, a->paper + row * NP_PAPER_WIDTH + col * 7, 7)) found = ch;
    }
    if (found < 0) { strcat(out, "?"); continue; }
    strcat(out, glyph[found]);
  }
}

static np_app *oh_open(np_app *a, const char *kml, const segment_bitmap_t **font) {
  a = start_95c(a, kml);
  *font = calcdef_get_char_gen(sim_get_calcdef(a->sim), "pick");
  CHECK(*font);
  np_exact_advance(a, 200000);
  key(a, 55);
  np_exact_advance(a, 3000000);
  np_paper_clear(a);   /* discard the initial SEE 1 */
  return a;
}
static void wait_idle(np_app *a, unsigned lines, unsigned settle) {
  for (int w = 0; w < 600 && a->paper_lines < lines; w++) sim_advance(a->sim, 100000);
  np_exact_advance(a, settle);
}

/* Handbook tapes include the leading columns. The older per-command
   checks compare the contents of each printed line. */
static void check_tape(np_app *a, const segment_bitmap_t *font, const char *what,
                       const char *const *want, unsigned n, bool columns) {
  if (a->paper_lines != n) {
    fprintf(stderr, "%s: %u lines, want %u\n", what, a->paper_lines, n);
    failures++;
  }
  for (unsigned r = 0; r < a->paper_lines; r++) {
    char row[600];
    row_text(a, font, r, row);
    size_t len = strlen(row);
    while (len && row[len - 1] == ' ') row[--len] = 0;
    const char *got = columns ? row : row + strspn(row, " ");
    if (getenv("HP95C_DUMP")) fprintf(stderr, "  %s |%-24s|\n", what, got);
    if (r < n && strcmp(got, want[r])) {
      fprintf(stderr, "%s row %u:\n   got  |%-24s|\n   want |%-24s|\n", what, r, got, want[r]);
      failures++;
    }
  }
}
#endif
