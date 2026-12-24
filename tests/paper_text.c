/* SPDX-License-Identifier: GPL-3.0-only */
/* Paper text decoding for the HP printer font style: real ROM printouts on
   the HP-97, 19C and HP-10 decode to the printed characters; every PICK
   code round-trips through the model's own generator; fallbacks (missing
   glyph, unknown pattern, graphics ink, unverified generator) are explicit. */
#include "paper_text.h"
#include "calcdef.h"
#include "arch.h"
#include "digit_ops.h"
#include "proc_int.h"
#include "proc_nut.h"
#include "helios.h"
#include "platform.h"
#include <assert.h>
#include <stdio.h>
#include <string.h>
static void tap(np_app *a, int k) { sim_key(a->sim, k, true); sim_advance(a->sim, 1000); sim_key(a->sim, k, false); sim_advance(a->sim, 200000); }
static void host(np_app *a, int k) { np_key(a, k, true); sim_advance(a->sim, 1000); np_key(a, k, false); sim_advance(a->sim, 100000); }
static void text(np_app *a, unsigned line, char *out) {
  np_paper_cell c[NP_PAPER_TEXT_CELLS];
  int n = np_paper_line_cells(a, line, c, NP_PAPER_TEXT_CELLS);
  assert(n > 0);
  /* Cells carry their columns; a 7-column step without a cell is a space. */
  int k = 0, at = c[0].column % 7;
  for (int i = 0; i < n; i++) {
    while (at + 7 <= c[i].column) { out[k++] = ' '; at += 7; }
    out[k++] = c[i].glyph ? (char)c[i].glyph : '#'; at = c[i].column + 7;
  }
  while (k && out[k - 1] == ' ') k--;
  out[k] = 0;
}
static const char *trim(const char *s) { while (*s == ' ') s++; return s; }
static np_app *print(const char *kml) {
  np_app *a = np_open(kml); assert(a);
  sim_advance(a->sim, 100000); np_paper_clear(a);
  if (!strcmp(a->kml->model, "10")) {
    sim_set_switch(a->sim, 2, 1); tap(a, 52); tap(a, 54); tap(a, 53); tap(a, 54); tap(a, 34);
  } else if (!strcmp(a->kml->model, "95c")) {
    /* its PRINT functions (the printer is a reconstruction): the start-up
       key (SEE 1) first, then f A lists program A (tests/hp95c_print.c's
       sequence and timings) */
    sim_advance(a->sim, 100000); tap(a, 55); sim_advance(a->sim, 3000000); np_paper_clear(a);
    sim_set_switch(a->sim, 1, 0); sim_set_switch(a->sim, 2, 0);
    tap(a, 61); tap(a, 31);
  } else {
    bool sting = !strcmp(a->kml->model, "19c");
    sim_set_switch(a->sim, sting ? 2 : 1, 0);
    const int keys[] = {'0', '2', 13, '3', '+'};
    for (unsigned i = 0; i < 5; i++) host(a, keys[i]);
    tap(a, sting ? 65 : -14);
  }
  sim_advance(a->sim, 500000);
  assert(a->paper_lines > 0);
  /* Every model printed on here has a built-in
     printer, so the HP printer font applies to it: by default,
     from the built-in printers' stored choice alone; the HP-41's
     own choice is not theirs to make. */
  assert(np_paper_font_applies(a) && !np_paper_font_optional(a));
  assert(np_paper_font_draw(a, true, false) && !np_paper_font_draw(a, false, true));
  return a;
}
/* Same column transform as pick_line_add_char. */
static void pick_columns(segment_bitmap_t b, uint8_t out[5]) {
  for (int i = 0; i < 5; i++) {
    out[4 - i] = (uint8_t)(((b << 6) & 0x40) + (b & 0x20) + ((b >> 6) & 0x10) + ((b >> 12) & 0x08) +
                           ((b >> 18) & 0x04) + ((b >> 24) & 0x02) + ((b >> 30) & 0x01));
    b >>= 1;
  }
}
/* Every code decodes through the model's own generator to the model's own
   font glyph: 91/92 repeat some patterns (spaces, hyphens), so a code whose
   pattern first occurs earlier decodes as that first code. */
static void round_trip(np_app *a, int want_missing) {
  const segment_bitmap_t *gen = calcdef_get_char_gen(sim_get_calcdef(a->sim), "pick");
  int cells = calcdef_get_platform(sim_get_calcdef(a->sim)) == PLATFORM_CLYDE ? 21 : 20;
  uint8_t patterns[64][5];
  for (int c = 0; c < 64; c++) pick_columns(gen[c], patterns[c]);
  unsigned saved = a->paper_lines;
  int missing = 0;
  for (int code = 0; code < 64; code++) {
    uint8_t *line = a->paper; memset(line, 0, NP_PAPER_WIDTH);
    pick_columns(gen[code], line + 3 * 7 + 2); /* cell 3 */
    a->paper_lines = 1;
    np_paper_cell c[NP_PAPER_TEXT_CELLS];
    assert(np_paper_line_cells(a, 0, c, NP_PAPER_TEXT_CELLS) == cells);
    bool blank = !(patterns[code][0] | patterns[code][1] | patterns[code][2] |
                   patterns[code][3] | patterns[code][4]);
    if (blank) { assert(c[3].glyph == ' '); continue; }
    int first = code;
    for (int e = 0; e < code; e++)
      if (!memcmp(patterns[e], patterns[code], 5)) { first = e; break; }
    assert(c[3].code == first && c[3].column == 23);
    if (!c[3].glyph) missing++;
    for (int i = 0; i < cells; i++) if (i != 3) assert(c[i].glyph == ' ');
  }
  assert(missing == want_missing);
  /* The names cover every code (logs; per model through np_paper_code_name). */
  for (int code = 0; code < 64; code++) assert(*np_paper_code_name(a, code));
  /* Graphics-like ink in a gap column: the whole line stays dots. */
  memset(a->paper, 0, NP_PAPER_WIDTH); a->paper[7] = 1; a->paper_lines = 1;
  np_paper_cell c[NP_PAPER_TEXT_CELLS];
  assert(np_paper_line_cells(a, 0, c, NP_PAPER_TEXT_CELLS) == -1);
  /* Unknown pattern in a cell: that cell alone falls back. */
  memset(a->paper, 0, NP_PAPER_WIDTH); a->paper[2] = 0x55; a->paper[3] = 0x2a; a->paper_lines = 1;
  assert(np_paper_line_cells(a, 0, c, NP_PAPER_TEXT_CELLS) == cells && c[0].code == -1 && c[0].glyph == 0);
  a->paper_lines = saved;
}
/* Same as tests/thermal_udp.c: hand one byte to the 82143A. */
static void print_byte(sim_t *sim, uint8_t value) {
  nut_reg_t *n = get_chip_data(sim->first_chip);
  n->c[0] = value & 15; n->c[1] = value >> 4;
  n->selpf_fcn[HELIOS_NPIC_PERTCT_ADDR](sim, 0x007);
}
static void print_text(np_app *a, const char *text) {
  for (const char *p = text; *p; p++) print_byte(a->sim, (uint8_t)*p);
  print_byte(a->sim, 0xe0); /* end of line */
}
/* The 82143A (the HP-41's thermal printer). Its tape decodes to text for
   the program loader, which reads it to check a keyed script's printouts
   (native/program_loader.c). The
 HP printer font is an option here,
   though off by default. np_paper_font_applies: the setting is offered and
   the tape is decoded for the font. np_paper_font_optional: it is drawn only
   when the user chose the font for the HP-41, whatever the built-in
   printers' stored paper style says. */
static void helios(const char *kml, const char *mod) {
  np_app *a = np_open(kml); assert(a && np_module_load(a, mod));
  sim_advance(a->sim, 200000); np_paper_clear(a);
  assert(np_paper_text_kind_of(a) == NP_PAPER_TEXT_HELIOS);
  assert(np_paper_font_applies(a) && np_paper_font_optional(a));
  assert((np_capabilities(a) & NP_CAP_PAPER_TEXT) && (np_capabilities(a) & NP_CAP_PRINTER));
  assert(!np_paper_font_draw(a, true, false) && !np_paper_font_draw(a, false, false));
  assert(np_paper_font_draw(a, false, true) && np_paper_font_draw(a, true, true));
  print_text(a, "HP-41 2+3=5 *A/B?");
  print_text(a, "abc xyz \x7e\x1d");
  assert(a->paper_lines >= 2);
  /* The lines are on the tape as ROM dots: "H" in the first character's
     five columns, blank columns between the characters. */
  const uint8_t *tape = a->paper + (size_t)(a->paper_lines - 2) * NP_PAPER_WIDTH;
  assert(!memcmp(tape + 1, helios_chargen['H'], 5) && !memcmp(tape + 8, helios_chargen['P'], 5));
  assert(!tape[0] && !tape[6] && !tape[7] && !tape[13]);
  assert(!np_paper_font_draw(a, true, false) && np_paper_font_optional(a));
  char line[64];
  text(a, a->paper_lines - 2, line);
  assert(!strcmp(line, "HP-41 2+3=5 *A/B?"));
  np_paper_cell c[NP_PAPER_TEXT_CELLS];
  int n = np_paper_line_cells(a, a->paper_lines - 1, c, NP_PAPER_TEXT_CELLS);
  /* Spaces are skip columns, not cells: "abc xyz <Sigma><not equal>". */
  assert(n == 8);
  assert(c[0].glyph == 'a' && c[1].glyph == 'b' && c[2].glyph == 'c');      /* real lowercase in the font */
  assert(c[3].code == 'x' && c[3].glyph == 0 && c[4].glyph == 0 && c[5].glyph == 0); /* x y z: ROM dots */
  assert(c[6].code == 0x7e && c[6].glyph == 'z' && c[7].code == 0x1d && c[7].glyph == 'n'); /* Sigma, not equal */
  assert(c[3].column == c[0].column + 28);                                  /* positions kept */
  /* No 82143A glyph equals another shifted by one column: the parse is unique. */
  for (int x = 0; x < 128; x++) for (int y = 0; y < 128; y++) {
    const uint8_t *X = helios_chargen[x], *Y = helios_chargen[y];
    if (!memcmp(X, Y, 5)) continue;
    assert(!(X[4] == 0 && Y[0] == 0 && !memcmp(Y + 1, X, 4)));
  }
  printf("PASS 82143A: \"%s\" decodes for the program loader and the font; the HP printer font is an option on the HP-41, off by default\n", line);
  np_close(a);
}
/* One code's decoded glyph (the model's own mapping), drawn into cell 3. */
static uint32_t code_glyph(np_app *a, int code) {
  const segment_bitmap_t *gen = calcdef_get_char_gen(sim_get_calcdef(a->sim), "pick");
  unsigned saved = a->paper_lines;
  memset(a->paper, 0, NP_PAPER_WIDTH);
  pick_columns(gen[code], a->paper + 3 * 7 + 2);
  a->paper_lines = 1;
  np_paper_cell c[NP_PAPER_TEXT_CELLS];
  int n = np_paper_line_cells(a, 0, c, NP_PAPER_TEXT_CELLS);
  assert(n > 3);
  a->paper_lines = saved;
  return c[3].glyph;
}
int main(int argc, char **argv) {
  assert(argc == 7 || argc == 9); /* 97 19c 10 91 92 95c [41cv 82143a.mod] */
  char line[64];
  np_app *a = print(argv[1]);
  assert(np_paper_text_kind_of(a) == NP_PAPER_TEXT_PICK);
  text(a, a->paper_lines - 1, line); assert(!strcmp(trim(line), "5.00  ***"));
  round_trip(a, 2);
  printf("PASS 97: ROM printout decodes to \"%s\"; 64 PICK codes round-trip (2 without font glyph)\n", trim(line));
  np_close(a);
  a = print(argv[2]);
  assert(np_paper_text_kind_of(a) == NP_PAPER_TEXT_PICK);
  text(a, a->paper_lines - 1, line); assert(!strcmp(trim(line), "5.00  ***"));
  round_trip(a, 2);
  printf("PASS 19C: 21-column ROM printout decodes to \"%s\"; 64 codes round-trip with the 19C glyph variants\n", trim(line));
  np_close(a);
  a = print(argv[3]);
  assert(np_paper_text_kind_of(a) == NP_PAPER_TEXT_HP10 && a->paper_lines >= 3);
  const char *expected[] = {"2.00 +", "3.00 +", "5.00 T"};
  for (unsigned i = 0; i < 3; i++) { text(a, i, line); assert(!strcmp(trim(line), expected[i])); }
  printf("PASS HP-10: ROM printout decodes to \"2.00 +\" / \"3.00 +\" / \"5.00 T\"\n");
  np_close(a);
  /* The 91, 92 and 95C generators decode too, each through
     its own code-to-glyph table (the 91/92 assignments are their NCDs'; the
     95C re-draws four codes the 97 does not use). */
  a = print(argv[4]);
  assert(np_paper_text_kind_of(a) == NP_PAPER_TEXT_PICK);
  assert(code_glyph(a, 0x06) == 'z' && code_glyph(a, 0x09) == 'v' && code_glyph(a, 0x0a) == 'x');
  assert(code_glyph(a, 0x0b) == '+' && code_glyph(a, 0x16) == 'M' && code_glyph(a, 0x21) == '*');
  assert(code_glyph(a, 0x11) == 'm' && code_glyph(a, 0x1c) == 'u' && code_glyph(a, 0x1d) == 'f');
  assert(code_glyph(a, 0x26) == 0 && code_glyph(a, 0x28) == 0 && code_glyph(a, 0x2c) == 0 && code_glyph(a, 0x3d) == 0);
  round_trip(a, 8);
  printf("PASS 91: decodes with its own codes (Sigma 0x06, + 0x0b; pi/y-hat/Delta/theta as dots); 8 codes without font glyph\n");
  np_close(a);
  a = print(argv[5]);
  assert(np_paper_text_kind_of(a) == NP_PAPER_TEXT_PICK);
  assert(code_glyph(a, 0x01) == 'z' && code_glyph(a, 0x2e) == 'v' && code_glyph(a, 0x2f) == 'x');
  assert(code_glyph(a, 0x21) == 'O' && code_glyph(a, 0x22) == 'K' && code_glyph(a, 0x3b) == '+' && code_glyph(a, 0x3c) == '-');
  assert(code_glyph(a, 0x0d) == 0 && code_glyph(a, 0x14) == 0 && code_glyph(a, 0x3d) == 0);
  round_trip(a, 10);
  printf("PASS 92: decodes with its own codes (Sigma 0x01, + 0x3b; lowercase n as dots, its font slot is not-equal); 10 codes without font glyph\n");
  np_close(a);
  a = print(argv[6]);
  assert(np_paper_text_kind_of(a) == NP_PAPER_TEXT_PICK);
  assert(code_glyph(a, 0x16) == 'J');
  assert(code_glyph(a, 0x1a) == 0 && code_glyph(a, 0x1b) == 0 && code_glyph(a, 0x1c) == 0 && code_glyph(a, 0x1d) == 0);
  assert(code_glyph(a, 0x30) == '0' && code_glyph(a, 0x39) == '9' && code_glyph(a, 0x3c) == '+');
  round_trip(a, 6);
  printf("PASS 95C: decodes with the 97's codes and its own four glyphs (J; pi/y-hat/Delta/left arrow as dots); 6 codes without font glyph\n");
  np_close(a);
  if (argc == 9) helios(argv[7], argv[8]);
  return 0;
}
