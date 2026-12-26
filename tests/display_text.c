/* SPDX-License-Identifier: GPL-2.0-or-later */
/* Focused test for the shared display-to-text decoder (np_display_text,
 * used by the Win32 Copy Display clipboard command).  Drives synthetic
 * segment values through a stack-allocated np_app with no simulator, so
 * the 7-segment fallback table, radix/comma splitting, annunciator
 * masking, digit-count clamping and buffer bounds are all exercised
 * deterministically without a calculator model. */
#include "app.h"
#include "display.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

static int failures;

static void expect(const char *what, const char *got, const char *want) {
  if (!got || strcmp(got, want) != 0) {
    printf("FAIL %s: got \"%s\", want \"%s\"\n", what, got ? got : "(null)",
           want);
    failures++;
  }
}

static np_app *make_app(int digits) {
  np_app *a = calloc(1, sizeof *a);
  if (!a)
    exit(2);
  a->kml = calloc(1, sizeof(kml_t));
  if (!a->kml)
    exit(2);
  a->kml->display_digits = digits;
  return a;
}

/* These codes come from the HP-41 NCD character table, independently of the
 * decoder's ASCII search order. Load real C/CV/CX assets; no ROM/font substitute. */
static void coconut(const char *path) {
  np_app *a = np_open(path);
  if (!a) { failures++; return; }
  const segment_bitmap_t *gen = calcdef_get_char_gen(sim_get_calcdef(a->sim), "coconut_lcd_0");
  if (!gen) { failures++; np_close(a); return; }
  sim_advance(a->sim, 1000000);
  sim_key(a->sim, 44, true);
  sim_advance(a->sim, 4000);
  sim_key(a->sim, 44, false);
  sim_advance(a->sim, 20000);
  np_key(a, '1', true);
  sim_advance(a->sim, 4000);
  np_key(a, '1', false);
  sim_advance(a->sim, 20000);
  bool right_segments = false;
  for (int i = 0; i < a->kml->display_digits; i++)
    right_segments |= (a->display[i] & ~SEGMENT_ANN) == 0x06;
  if (!strchr(np_display_text(a), '1') || !right_segments) {
    puts("FAIL HP41 numeric entry uses the two right-hand segments for 1");
    failures++;
  }
  /* Compare the close-up's glyphs and the comma photo's 8 with the HP-41
   * display codes. In particular, 1 lights b/c and I lights a/d/i/j. */
  static const struct { unsigned code; const char *segments; } photographed[] = {
    {0x08, "bcefgh"}, {0x10, "abefgh"}, {0x34, "bcfgh"}, {0x31, "bc"},
    {0x03, "adef"}, {0x18, "klmn"}, {0x2a, "ghijklmn"}, {0x38, "abcdefgh"},
    {0x3a, "abcdefghijklmn"}, {0x09, "adij"},
  };
  for (size_t i = 0; i < sizeof photographed / sizeof photographed[0]; i++) {
    char lit[15];
    size_t n = 0;
    for (int bit = 0; bit < 14; bit++)
      if (gen[photographed[i].code] & (1u << bit))
        lit[n++] = 'a' + bit;
    lit[n] = '\0';
    expect("HP41 photographed glyph segments", lit, photographed[i].segments);
  }
  a->kml->display_digits = 1;
  for (unsigned code = 1; code <= 26; ++code) {
    char want[2] = {'A' + code - 1, 0};
    a->display[0] = gen[code]; expect("HP41 uppercase", np_display_text(a), want);
  }
  for (unsigned code = 0x61; code <= 0x7a; ++code) {
    char want[2] = {(char)(code == 0x77 ? 'v' : code), 0};
    a->display[0] = gen[code]; expect("HP41 lowercase", np_display_text(a), want);
  }
  const unsigned codes[] = {0x0f,0x30,0x1b,0x2c,0x2e,0x40,0x3f,0x21,0x22,0x2b,0x3d,0x5e};
  a->kml->display_digits = 12;
  for (unsigned i=0;i<12;i++) a->display[i] = gen[codes[i]];
  expect("HP41 O/zero, canonical C, special symbols", np_display_text(a), "O0C????" "!\"" "+=?");
  a->kml->display_digits = 2;
  a->display[0] = gen[0x1e];
  a->display[1] = gen[0x5e];
  expect("HP41 arrow and lambda", np_display_text(a), "^?");
  a->kml->display_digits = 12;
  const unsigned punctuation[] = {0x00,0x23,0x24,0x25,0x26,0x27,0x28,0x29,0x2a,0x2f,0x3b,0x3c};
  for (unsigned i=0;i<12;i++) a->display[i] = gen[punctuation[i]];
  expect("HP41 literal punctuation", np_display_text(a), "@#$%&'()*/;<");
  a->kml->display_digits = 6;
  a->display[0] = gen[0x13] | SEGMENT_ANN;
  a->display[1] = gen[1] | SEGMENTS_PERIOD;
  a->display[2] = gen[0x14] | SEGMENTS_COMMA;
  a->display[3] = SEGMENTS_COLON;
  a->display[4] = SEGMENTS_PERIOD;
  a->display[5] = SEGMENTS_COMMA;
  expect("HP41 separate punctuation and annunciator", np_display_text(a), "SA.T,:.,");
  a->kml->display_digits = 12;
  const unsigned message[] = {16,18,7,32,9,14,32,8,5,16,1,24};
  for (unsigned i=0;i<12;i++) a->display[i] = gen[message[i]];
  expect("HP41 module ALPHA message", np_display_text(a), "PRG IN HEPAX");
  memset(a->display,0,sizeof a->display);
  expect("HP41 disabled display", np_display_text(a), "            ");
  np_close(a);
}

int main(int argc, char **argv) {
  /* NULL and bare-app guards */
  if (np_display_text(NULL) != NULL) {
    printf("FAIL: NULL app must return NULL\n");
    failures++;
  }
  np_app *bare = make_app(0);
  if (np_display_text(bare) == NULL) {
    printf("FAIL: zero-digit app must decode to empty text\n");
    failures++;
  }

  /* digits, blank, minus */
  np_app *a = make_app(5);
  a->display[0] = 0x3f;                     /* 0 */
  a->display[1] = 0x6f;                     /* 9 */
  a->display[2] = 0x00;                     /* blank */
  a->display[3] = 0x40;                     /* - */
  a->display[4] = 0x7f;                     /* 8 */
  expect("digits", np_display_text(a), "09 -8");

  /* decimal point combined with a digit, and comma */
  a->display[0] = 0x6d | 0x80;   /* 5. */
  a->display[1] = 0x5b | 0x180;    /* 2, */
  a->display[2] = 0x80;          /* lone . */
  a->display[3] = 0x00;
  a->display[4] = 0x00;
  expect("radix", np_display_text(a), "5.2,.  ");

  /* annunciator bit must not affect the digit */
  a->display[0] = 0x5b | SEGMENT_ANN;
  a->display[1] = 0x06 | SEGMENT_ANN;
  a->display[2] = a->display[3] = a->display[4] = 0;
  expect("annunciator masked", np_display_text(a), "21   ");

  /* HP-16C hexadecimal digits */
  a->display[0] = 0x77; /* A */
  a->display[1] = 0x7c; /* b */
  a->display[2] = 0x39; /* C */
  a->display[3] = 0x71; /* F */
  a->display[4] = 0x66; /* 4 */
  expect("hex", np_display_text(a), "AbCF4");

  /* "Error" as HP spells it on seven-segment displays */
  np_app *e = make_app(5);
  e->display[0] = 0x79; /* E */
  e->display[1] = 0x50; /* r */
  e->display[2] = 0x50; /* r */
  e->display[3] = 0x5c; /* o */
  e->display[4] = 0x50; /* r */
  expect("error", np_display_text(e), "Error");

  /* unknown pattern degrades visibly instead of silently */
  np_app *u = make_app(1);
  u->display[0] = 0x200 | 0x80; /* stray segment 10 */
  expect("unknown", np_display_text(u), "?.");

  /* digit-count clamping: negative and oversized */
  np_app *n = make_app(-3);
  expect("negative digits", np_display_text(n), "");
  np_app *big = make_app(99);
  big->display[0] = 0x3f;
  big->display[14] = 0x7f | 0x80;
  const char *t = np_display_text(big);
  if (strlen(t) != 16) { /* 14 single chars + final "8." */
    printf("FAIL clamp: length %zu, want 16 (\"%s\")\n", strlen(t), t);
    failures++;
  }

  free(a->kml); free(a);
  free(e->kml); free(e);
  free(u->kml); free(u);
  free(n->kml); free(n);
  free(big->kml); free(big);
  free(bare->kml); free(bare);

  if (argc == 2) coconut(argv[1]);
  if (failures) {
    printf("%d display-text failures\n", failures);
    return 1;
  }
  printf("display-text decoder: PASS\n");
  return 0;
}
