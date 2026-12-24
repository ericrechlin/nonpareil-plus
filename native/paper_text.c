/* SPDX-License-Identifier: GPL-2.0-only; the character tables are from src/pick.c, Copyright 2007-2010 Eric Smith <eric@brouhaha.com> */
#include "paper_text.h"
#include "calcdef.h"
#include "platform.h"
#include "helios.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

/* PICK character codes to HPprinter.ttf code points, one table per code
   assignment. The 97 and 19C share one assignment (the 19C draws some glyphs
   differently); the 91 and 92 have their own, transcribed with their
   generators in ncd/91/91.ncd.tmpl and ncd/92/92.ncd.tmpl (cross-checked
   against Teenix's character sets; their UNKNOWN and unprintable-pattern
   codes, and glyphs the font lacks — pi, y-hat, Delta, theta, the left
   arrow, the 92's lowercase n, whose font slot is not-equal — are 0: draw
   the ROM dots); the 95C is the 97's with the four codes it re-draws
   (spec D34: J, pi, y-hat, Delta and a left arrow in the 97's d).
   The font stores HP symbols in otherwise unused lowercase slots:
   m = ^-1, s = sqrt, r = right arrow, q = ^2, n = not equal, l = <=,
   g = x-bar, w = exchange arrows, z = Sigma, v = divide, u = up arrow,
   f = down arrow, x = multiply. 0 means no glyph: draw the ROM dots. */
static const uint32_t pick_font_97[64] = {
  'N', 'L', 'G', 'O', 'P', 'R', 'S', 'T',
  '%', 'W', 'A', 'B', 'C', 'D', 'E', 'I',
  'Y', 'M', 'm', 'H', 's', 'F', '?', 'r',
  'q', 0,   'a', 'b', 'c', 'd', 'e', 'i',
  '=', 'n', '>', 'l', 'X', 'Z', 'g', 'w',
  'z', '<', 0,   '/', 'v', 'u', 'f', 'x',
  '0', '1', '2', '3', '4', '5', '6', '7',
  '8', '9', '.', '-', '+', '*', ' ', 0};
static const uint32_t pick_font_91[64] = {
  ' ', 'g', 'E', 'C', 'R', 'G', 'z', '!',
  '-', 'v', 'x', '+', 'S', 'N', 'L', ' ',
  0,   'm', 0,   '%', 'w', 0,   'M', 'H',
  'P', 'e', 'I', ' ', 'u', 'f', '/', ' ',
  ' ', '*', 'T', 'Z', 'Y', 'X', 0,   'R',
  0,   'A', 0,   'r', 0,   'q', 's', ' ',
  '0', '1', '2', '3', '4', '5', '6', '7',
  '8', '9', '.', '-', '+', 0,   ' ', 0};
static const uint32_t pick_font_92[64] = {
  ' ', 'z', '%', 'N', '*', 'T', 'Z', 'Y',
  'X', 'C', 'E', 'S', 0,   0,   'i', 'e',
  0,   'f', 'u', 'A', 0,   '/', 'w', 'r',
  'g', 'B', 'D', 'F', 0,   'G', 'H', 'I',
  0,   'O', 'K', 'L', 0,   'M', 'P', 0,
  's', 'R', 'U', 'V', 0,   'W', 'v', 'x',
  '0', '1', '2', '3', '4', '5', '6', '7',
  '8', '9', '.', '+', '-', 0,   ' ', 0};
static const uint32_t pick_font_95c[64] = {
  'N', 'L', 'G', 'O', 'P', 'R', 'S', 'T',
  '%', 'W', 'A', 'B', 'C', 'D', 'E', 'I',
  'Y', 'M', 'm', 'H', 's', 'F', 'J', 'r',
  'q', 0,   0,   0,   0,   0,   'e', 'i',
  '=', 'n', '>', 'l', 'X', 'Z', 'g', 'w',
  'z', '<', 0,   '/', 'v', 'u', 'f', 'x',
  '0', '1', '2', '3', '4', '5', '6', '7',
  '8', '9', '.', '-', '+', '*', ' ', 0};
static const char *const pick_names_97[64] = {
  "N", "L", "G", "O", "P", "R", "S", "T", "%", "W", "A", "B", "C", "D", "E", "I",
  "Y", "M", "^-1", "H", "sqrt", "F", "?", "->", "^2", "superscript x", "a", "b",
  "c", "d", "e", "i", "=", "!=", ">", "<=", "X", "Z", "x-bar", "exchange", "Sigma",
  "<", "!", "/", "divide", "up arrow", "down arrow", "multiply", "0", "1", "2", "3",
  "4", "5", "6", "7", "8", "9", ".", "-", "+", "*", "space", "carriage return"};
static const char *const pick_names_91[64] = {
  "space", "x-bar", "E", "C", "R", "G", "Sigma", "!", "-", "divide", "multiply",
  "+", "S", "N", "L", "space/end", "y-hat", "^-1", "pi", "%", "exchange", "Delta",
  "M", "H", "P", "e", "I", "space", "up arrow", "down arrow", "/", "space/end",
  "space", "*", "T", "Z", "Y", "X", "theta", "R", "UNKNOWN", "A", "UNKNOWN", "->",
  "superscript x", "^2", "sqrt", "space/end", "0", "1", "2", "3", "4", "5", "6",
  "7", "8", "9", ".", "-", "+", "left arrow", "space", "end"};
static const char *const pick_names_92[64] = {
  "space", "Sigma", "%", "N", "*", "T", "Z", "Y", "X", "C", "E", "S", "UNKNOWN",
  "n", "i", "e", "Delta", "down arrow", "up arrow", "A", "y-hat", "/", "exchange",
  "->", "x-bar", "B", "D", "F", "UNKNOWN", "G", "H", "I", "UNKNOWN", "O", "K",
  "L", "superscript x", "M", "P", "UNKNOWN", "sqrt", "R", "U", "V", "UNKNOWN",
  "W", "divide", "multiply", "0", "1", "2", "3", "4", "5", "6", "7", "8", "9",
  ".", "+", "-", "left arrow", "space", "end"};
static const char *const pick_names_95c[64] = {
  "N", "L", "G", "O", "P", "R", "S", "T", "%", "W", "A", "B", "C", "D", "E", "I",
  "Y", "M", "^-1", "H", "sqrt", "F", "J", "->", "^2", "superscript x", "pi",
  "y-hat", "Delta", "left arrow", "e", "i", "=", "!=", ">", "<=", "X", "Z",
  "x-bar", "exchange", "Sigma", "<", "!", "/", "divide", "up arrow", "down arrow",
  "multiply", "0", "1", "2", "3", "4", "5", "6", "7", "8", "9", ".", "-", "+",
  "*", "space", "carriage return"};
static const uint32_t *pick_font_table(const np_app *a, const char *const **names) {
  if (!a || !a->kml || !a->kml->model) return NULL;
  if (!strcmp(a->kml->model, "91")) { *names = pick_names_91; return pick_font_91; }
  if (!strcmp(a->kml->model, "92")) { *names = pick_names_92; return pick_font_92; }
  if (!strcmp(a->kml->model, "95c")) { *names = pick_names_95c; return pick_font_95c; }
  *names = pick_names_97;              /* the 97 and 19C share the assignment */
  return pick_font_97;
}
/* The HP-10's six-bit glyphs are drawn with 82143A ASCII patterns (see
   proc_woodstock_hp10.inc); the font covers that ASCII set except '#'. */
static const char hp10_chars[] = " Y=0LM1G>2OH3P*4RFZ5S?x6T7%8JX9A#K.Bb/-Cc+DdEeIi";
/* 82143A (HP-41 printer, src/helios_chargen.c) codes the font can draw:
   ASCII digits, capitals and % * + - . / < = > ?, the lowercase letters the
   font really has (a b c d e i), and x-bar, down arrow, not equal, up
   arrow, right arrow and Sigma. The font's other lowercase slots hold HP
   symbols, so the remaining lowercase letters, punctuation, Greek and
   accented letters keep their ROM dots. */
static uint32_t helios_font(int code) {
  if ((code >= '0' && code <= '9') || (code >= 'A' && code <= 'Z') || code == ' ') return (uint32_t)code;
  switch (code) {
  case '%': case '*': case '+': case '-': case '.': case '/': case '<': case '=': case '>': case '?':
  case 'a': case 'b': case 'c': case 'd': case 'e': case 'i': return (uint32_t)code;
  case 0x02: return 'g'; /* x-bar */
  case 0x07: return 'f'; /* down arrow */
  case 0x1d: return 'n'; /* not equal */
  case 0x5e: return 'u'; /* up arrow */
  case 0x7d: return 'r'; /* right arrow */
  case 0x7e: return 'z'; /* Sigma */
  default: return 0;
  }
}

/* Which decoder applies to the loaded model (NONE: no printer). Every PICK
   model's code-to-glyph table is verified against its own generator
   (tests/paper_text.c): the 97/19C, the 91, the 92 and the 95C. Decoding is
   one thing and the HP printer font another: see np_paper_font_applies. */
np_paper_text_kind np_paper_text_kind_of(const np_app *a) {
  if (!a || !a->sim || !a->printer_chip) return NP_PAPER_TEXT_NONE;
  chip_type_t type = sim_get_chip_info(a->sim, a->printer_chip)->type;
  if (type == CHIP_WOODSTOCK_PICK && a->kml && a->kml->model &&
      (!strcmp(a->kml->model, "97") || !strcmp(a->kml->model, "19c") ||
       !strcmp(a->kml->model, "91") || !strcmp(a->kml->model, "92") ||
       !strcmp(a->kml->model, "95c")) &&
      calcdef_get_char_gen(sim_get_calcdef(a->sim), "pick"))
    return NP_PAPER_TEXT_PICK;
  if (a->kml && a->kml->model && !strcmp(a->kml->model, "10"))
    return NP_PAPER_TEXT_HP10;
  /* the HP-75's HP-IL printer prints the 82143A's glyphs */
  if (type == CHIP_HELIOS || type == CHIP_CAPRICORN_CPU) return NP_PAPER_TEXT_HELIOS;
  return NP_PAPER_TEXT_NONE;
}

/* Whether the HP printer font paper style applies to the loaded model, i.e.
   a frontend offers the setting and hands the decoded tape to the font: to
   the built-in printers whose character generator the model carries, the
   PICK printers (the setting applies to all of them) and
   the HP-10, and now
   to the HP-41's thermal 82143A as well, as an option that
   is off by default (np_paper_font_optional). The 82240A/B have no on-screen
   tape at all (doc/native/infrared.md). Whether the font is then drawn is
   np_paper_font_draw. */
bool np_paper_font_applies(const np_app *a) {
  np_paper_text_kind kind = np_paper_text_kind_of(a);
  return kind == NP_PAPER_TEXT_PICK || kind == NP_PAPER_TEXT_HP10 ||
         kind == NP_PAPER_TEXT_HELIOS;
}
/* Whether the font is only an option on the loaded model: the HP-41's
   thermal 82143A. Its tape still decodes to text, which
   the program loader reads to check a script's printouts, and the font is
   drawn only when the user chose it for the HP-41. */
bool np_paper_font_optional(const np_app *a) {
  return np_paper_text_kind_of(a) == NP_PAPER_TEXT_HELIOS;
}
bool np_paper_font_draw(const np_app *a, bool font, bool font_hp41) {
  if (!np_paper_font_applies(a)) return false;
  return np_paper_font_optional(a) ? font_hp41 : font;
}
/* Same column transform as pick_line_add_char (src/pick.c). */
static void pick_columns(segment_bitmap_t b, uint8_t out[5]) {
  for (int i = 0; i < 5; i++) {
    out[4 - i] = (uint8_t)(((b << 6) & 0x40) + (b & 0x20) + ((b >> 6) & 0x10) +
                           ((b >> 12) & 0x08) + ((b >> 18) & 0x04) +
                           ((b >> 24) & 0x02) + ((b >> 30) & 0x01));
    b >>= 1;
  }
}
const char *np_paper_code_name(const np_app *a, int code) {
  static char hp10[8];
  np_paper_text_kind kind = np_paper_text_kind_of(a);
  if (kind == NP_PAPER_TEXT_PICK && code >= 0 && code < 64) {
    const char *const *names = pick_names_97;
    pick_font_table(a, &names);
    return names[code];
  }
  if (kind == NP_PAPER_TEXT_HP10 && code >= 0 && code < 128) {
    if (code < 0x20 || code == 0x7f) { snprintf(hp10, sizeof hp10, "0x%02x", code); return hp10; }
    hp10[0] = (char)code; hp10[1] = 0; return hp10;
  }
  return "?";
}
/* The 82143A builds a line from 7-column characters (blank, five glyph
   columns, blank) placed after column skips, e.g. trace mode's
   right-justified function names, so characters need not sit on a fixed
   grid. Parse the line as glyph windows and blank skip columns: can[x]
   says whether columns x.. can be explained, preferring a glyph at the
   earliest position. No 82143A glyph equals another shifted by one column
   (checked in tests/paper_text.c), so the parse is the printer's own. */
static int helios_cells(const uint8_t *dots, np_paper_cell *cells, int max) {
  int glyph_at[NP_PAPER_WIDTH + 1];
  bool can[NP_PAPER_WIDTH + 2];
  can[NP_PAPER_WIDTH] = can[NP_PAPER_WIDTH + 1] = true;
  for (int x = NP_PAPER_WIDTH - 1; x >= 0; x--) {
    glyph_at[x] = -1;
    can[x] = false;
    if (x + 7 <= NP_PAPER_WIDTH && !dots[x] && !dots[x + 6] &&
        (dots[x + 1] | dots[x + 2] | dots[x + 3] | dots[x + 4] | dots[x + 5]) &&
        can[x + 7])
      for (int c = 0; c < 128; c++)
        if (!memcmp(dots + x + 1, helios_chargen[c], 5)) { glyph_at[x] = c; can[x] = true; break; }
    if (!can[x] && !dots[x] && can[x + 1]) can[x] = true;
  }
  if (!can[0]) return -1;
  int count = 0;
  for (int x = 0; x < NP_PAPER_WIDTH;) {
    if (glyph_at[x] >= 0) {
      if (count == max) return -1;
      cells[count].column = x + 1;
      cells[count].code = glyph_at[x];
      cells[count].glyph = helios_font(glyph_at[x]);
      count++; x += 7;
    } else x++;
  }
  return count;
}
/* The fixed character grid of the PICK printers and the HP-10: count
   7-column cells per line, the glyph's five columns from offset in each, and
   each code's five columns in table (the model's own generator; codes is how
   many there are). */
static int grid_setup(const np_app *a, np_paper_text_kind kind, uint8_t table[128][5], int *count, int *offset) {
  if (kind == NP_PAPER_TEXT_PICK) {
    const segment_bitmap_t *gen = calcdef_get_char_gen(sim_get_calcdef(a->sim), "pick");
    *count = calcdef_get_platform(sim_get_calcdef(a->sim)) == PLATFORM_CLYDE ? 21 : 20;
    *offset = 2; /* two blank columns, then five glyph columns */
    for (int c = 0; c < 64; c++) pick_columns(gen[c], table[c]);
    return 64;
  }
  *count = 20;
  *offset = 1; /* blank, five glyph columns, blank */
  memset(table, 0xff, 128 * 5); /* impossible pattern: unused codes never match */
  for (const char *p = hp10_chars; *p; p++) memcpy(table[(unsigned char)*p], helios_chargen[(unsigned char)*p], 5);
  return 128;
}
int np_paper_line_cells(const np_app *a, unsigned line, np_paper_cell *cells,
                        int max) {
  np_paper_text_kind kind = np_paper_text_kind_of(a);
  if (kind == NP_PAPER_TEXT_NONE || !cells || !a->paper || line >= a->paper_lines ||
      line >= NP_PAPER_LINES)
    return -1;
  const uint8_t *dots = a->paper + (size_t)line * NP_PAPER_WIDTH;
  if (kind == NP_PAPER_TEXT_HELIOS) return helios_cells(dots, cells, max);
  int count, offset;
  uint8_t table[128][5];
  const uint32_t *pick_font = pick_font_97;
  if (kind == NP_PAPER_TEXT_PICK) {
    const char *const *names = pick_names_97;
    pick_font = pick_font_table(a, &names);
  }
  int codes = grid_setup(a, kind, table, &count, &offset);
  if (count > max || count * 7 > NP_PAPER_WIDTH) return -1;
  /* Ink outside the glyph columns (graphics, other layouts): dots only. */
  for (int x = 0; x < NP_PAPER_WIDTH; x++) {
    int cell = x / 7, in = x % 7;
    bool glyph = cell < count && in >= offset && in < offset + 5;
    if (!glyph && dots[x]) return -1;
  }
  for (int i = 0; i < count; i++) {
    const uint8_t *d = dots + i * 7 + offset;
    np_paper_cell *cell = &cells[i];
    cell->column = i * 7 + offset;
    cell->code = -1;
    cell->glyph = 0;
    bool blank = !(d[0] | d[1] | d[2] | d[3] | d[4]);
    for (int c = 0; c < codes; c++)
      if (!memcmp(d, table[c], 5)) { cell->code = c; break; }
    if (blank) { cell->glyph = ' '; continue; }
    if (cell->code < 0) continue; /* unknown pattern: dots */
    cell->glyph = kind == NP_PAPER_TEXT_PICK ? pick_font[cell->code]
                  : kind == NP_PAPER_TEXT_HELIOS ? helios_font(cell->code)
                  : (cell->code == '#' ? 0 : (uint32_t)cell->code);
  }
  return count;
}

/* ---- Plain text (Copy as Text, Save as Text...) --------------------------
   doc/native/printer-text.md documents this conversion and its tables (the
   paper-text test checks the tables there against these). Each printer code
   is the Unicode its printed glyph shows; NULL is a code whose glyph has no
   known meaning, written as the replacement character. */
static const char *const pick_text_97[64] = {
  "N", "L", "G", "O", "P", "R", "S", "T",
  "%", "W", "A", "B", "C", "D", "E", "I",
  "Y", "M", "⁻¹", "H", "√", "F", "?", "→",
  "²", "ˣ", "a", "b", "c", "d", "e", "i",
  "=", "≠", ">", "≤", "X", "Z", "x̄", "⇄",
  "Σ", "<", "!", "/", "÷", "↑", "↓", "×",
  "0", "1", "2", "3", "4", "5", "6", "7",
  "8", "9", ".", "-", "+", "*", " ", " "
};
static const char *const pick_text_91[64] = {
  " ", "x̄", "E", "C", "R", "G", "Σ", "!",
  "-", "÷", "×", "+", "S", "N", "L", " ",
  "ŷ", "⁻¹", "π", "%", "⇄", "Δ", "M", "H",
  "P", "e", "I", " ", "↑", "↓", "/", " ",
  " ", "*", "T", "Z", "Y", "X", "θ", "R",
  NULL, "A", NULL, "→", "ˣ", "²", "√", " ",
  "0", "1", "2", "3", "4", "5", "6", "7",
  "8", "9", ".", "-", "+", "←", " ", NULL
};
static const char *const pick_text_92[64] = {
  " ", "Σ", "%", "N", "*", "T", "Z", "Y",
  "X", "C", "E", "S", NULL, "n", "i", "e",
  "Δ", "↓", "↑", "A", "ŷ", "/", "⇄", "→",
  "x̄", "B", "D", "F", NULL, "G", "H", "I",
  NULL, "O", "K", "L", "ˣ", "M", "P", NULL,
  "√", "R", "U", "V", NULL, "W", "÷", "×",
  "0", "1", "2", "3", "4", "5", "6", "7",
  "8", "9", ".", "+", "-", "←", " ", NULL
};
static const char *const pick_text_95c[64] = {
  "N", "L", "G", "O", "P", "R", "S", "T",
  "%", "W", "A", "B", "C", "D", "E", "I",
  "Y", "M", "⁻¹", "H", "√", "F", "J", "→",
  "²", "ˣ", "π", "ŷ", "Δ", "←", "e", "i",
  "=", "≠", ">", "≤", "X", "Z", "x̄", "⇄",
  "Σ", "<", "!", "/", "÷", "↑", "↓", "×",
  "0", "1", "2", "3", "4", "5", "6", "7",
  "8", "9", ".", "-", "+", "*", " ", " "
};
static const char *const helios_text[128] = {
  "◆", "×", "x̄", "←", "α", "β", "Γ", "↓",
  "Δ", "σ", "◆", "λ", "μ", "∡", "τ", "Φ",
  "Θ", "Ω", "δ", "Å", "å", "Ä", "ä", "Ö",
  "ö", "Ü", "ü", "Æ", "æ", "≠", "£", "▒",
  " ", "!", "\"", "#", "$", "%", "&", "'",
  "(", ")", "*", "+", ",", "-", ".", "/",
  "0", "1", "2", "3", "4", "5", "6", "7",
  "8", "9", ":", ";", "<", "=", ">", "?",
  "@", "A", "B", "C", "D", "E", "F", "G",
  "H", "I", "J", "K", "L", "M", "N", "O",
  "P", "Q", "R", "S", "T", "U", "V", "W",
  "X", "Y", "Z", "[", "\\", "]", "↑", "_",
  "ᵀ", "a", "b", "c", "d", "e", "f", "g",
  "h", "i", "j", "k", "l", "m", "n", "o",
  "p", "q", "r", "s", "t", "u", "v", "w",
  "x", "y", "z", "π", "|", "→", "Σ", "├"
};
#define PAPER_TEXT_UNKNOWN "\xef\xbf\xbd"   /* U+FFFD: a character the printer's set does not name */
#define PAPER_TEXT_GRAPHICS "\xe2\x96\x91"  /* U+2591: dots that are no character (graphics) */
#define PAPER_TEXT_POSITIONS (NP_PAPER_WIDTH / 7 + 1)
const char *np_hp41_alpha_glyph(unsigned code) {
  return code < 128 ? helios_text[code] : PAPER_TEXT_UNKNOWN;
}
static const char *const *pick_text_table(const np_app *a) {
  const char *model = a && a->kml && a->kml->model ? a->kml->model : "";
  if (!strcmp(model, "91")) return pick_text_91;
  if (!strcmp(model, "92")) return pick_text_92;
  if (!strcmp(model, "95c")) return pick_text_95c;
  return pick_text_97;                 /* the 97 and 19C share the assignment */
}
const char *np_paper_code_text(const np_app *a, int code) {
  np_paper_text_kind kind = np_paper_text_kind_of(a);
  const char *text = NULL;
  if (kind == NP_PAPER_TEXT_PICK && code >= 0 && code < 64) text = pick_text_table(a)[code];
  else if ((kind == NP_PAPER_TEXT_HP10 || kind == NP_PAPER_TEXT_HELIOS) && code >= 0 && code < 128) text = helios_text[code];
  else return NULL;
  return text ? text : PAPER_TEXT_UNKNOWN;
}
/* Display columns of a mapped text: its code points, less combining marks
   (x-bar is x and U+0304, one column; ^-1 is two). */
static int text_width(const char *s) {
  int width = 0;
  for (const unsigned char *p = (const unsigned char *)s; *p;) {
    uint32_t c = *p;
    int n = c < 0x80 ? 1 : c < 0xe0 ? 2 : c < 0xf0 ? 3 : 4;
    if (n == 2 && p[1]) c = (c & 0x1f) << 6 | (p[1] & 0x3f);
    if (!(c >= 0x300 && c < 0x370)) width++;
    for (int i = 0; i < n && *p; i++) p++;
  }
  return width;
}
/* A 7-column step from the line's left edge: the printed position of a glyph
   window that starts at column x (the 82143A places characters after column
   skips, so x need not be a multiple of 7). */
static int text_position(int x) { return (x + 3) / 7; }
/* The PICK printers and the HP-10: each cell is a character, a blank, or
   (any other ink in it, or a glyph its set does not have) not a character. */
static void grid_slots(const np_app *a, np_paper_text_kind kind, const uint8_t *dots, const char **slot) {
  uint8_t table[128][5];
  int count, offset, codes = grid_setup(a, kind, table, &count, &offset);
  bool graphics[PAPER_TEXT_POSITIONS] = {false};
  for (int x = 0; x < NP_PAPER_WIDTH; x++) {
    int cell = x / 7, in = x % 7;
    if (dots[x] && !(cell < count && in >= offset && in < offset + 5)) graphics[cell] = true;
  }
  for (int i = 0; i < count && i < PAPER_TEXT_POSITIONS; i++) {
    const uint8_t *d = dots + i * 7 + offset;
    int code = -1;
    /* digits first: a letter drawn like one (the HP-92's O and 0) reads as the digit */
    for (int c = 0; c < codes && code < 0; c++) {
      int at = c < 10 ? 48 + c : c < 58 ? c - 10 : c;
      if (!memcmp(d, table[at], 5)) code = at;
    }
    bool blank = !(d[0] | d[1] | d[2] | d[3] | d[4]);
    slot[i] = graphics[i] ? PAPER_TEXT_GRAPHICS : blank ? " " :
              code < 0 ? PAPER_TEXT_UNKNOWN : np_paper_code_text(a, code);
  }
  for (int i = count; i < PAPER_TEXT_POSITIONS; i++) if (graphics[i]) slot[i] = PAPER_TEXT_GRAPHICS;
}
/* The 82143A: the program loader's parse (helios_cells) when the line is all
   characters; otherwise the parse that leaves the fewest inked columns out of
   characters, with double-wide characters (each column twice, 14 columns:
   flag 12) as well. Inked columns left over are graphics (ACCOL, PRPLOT). A
   double-wide character takes two positions: its text, then a space. */
static int helios_match(const uint8_t g[5]) {
  if (!(g[0] | g[1] | g[2] | g[3] | g[4])) return -1;
  for (int c = 0; c < 128; c++) if (!memcmp(g, helios_chargen[c], 5)) return c;
  return -1;
}
static void helios_slots(const uint8_t *dots, const char **slot) {
  np_paper_cell cells[NP_PAPER_TEXT_CELLS];
  int n = helios_cells(dots, cells, NP_PAPER_TEXT_CELLS);
  if (n >= 0) {
    for (int i = 0; i < n; i++) {
      int at = text_position(cells[i].column - 1);
      if (at < PAPER_TEXT_POSITIONS) slot[at] = helios_text[cells[i].code];
    }
    return;
  }
  enum { SKIP, INK, NARROW, WIDE };
  int cost[NP_PAPER_WIDTH + 1];
  uint8_t how[NP_PAPER_WIDTH];
  int8_t code[NP_PAPER_WIDTH];
  cost[NP_PAPER_WIDTH] = 0;
  for (int x = NP_PAPER_WIDTH - 1; x >= 0; x--) {
    int best = cost[x + 1] + (dots[x] != 0), c;
    how[x] = dots[x] ? INK : SKIP; code[x] = -1;
    if (x + 7 <= NP_PAPER_WIDTH && !dots[x] && !dots[x + 6] && (c = helios_match(dots + x + 1)) >= 0 &&
        cost[x + 7] <= best) {
      best = cost[x + 7]; how[x] = NARROW; code[x] = (int8_t)c;
    }
    if (x + 14 <= NP_PAPER_WIDTH && !dots[x] && !dots[x + 1] && !dots[x + 12] && !dots[x + 13]) {
      uint8_t g[5]; bool pairs = true;
      for (int k = 0; k < 5; k++) { g[k] = dots[x + 2 + 2 * k]; pairs &= dots[x + 3 + 2 * k] == g[k]; }
      /* ties go to the narrow glyph, then to the wide one, then to a skip */
      if (pairs && (c = helios_match(g)) >= 0 && cost[x + 14] <= best - (how[x] == NARROW)) {
        best = cost[x + 14]; how[x] = WIDE; code[x] = (int8_t)c;
      }
    }
    cost[x] = best;
  }
  /* Left to right: a glyph at its printed position, or the next free one;
     a run of graphics columns (gaps under 7 columns inside it) a U+2591 for
     each position it spans, from its own position or the next free one. So
     nothing is hidden, and the columns keep their printed positions wherever
     graphics are not squeezed between characters. */
  int next = 0, run = -1, last = -1;
  for (int x = 0; x <= NP_PAPER_WIDTH;) {
    bool glyph = x < NP_PAPER_WIDTH && (how[x] == NARROW || how[x] == WIDE);
    bool ink = x < NP_PAPER_WIDTH && how[x] == INK;
    if (run >= 0 && (glyph || x == NP_PAPER_WIDTH || (ink && x - last >= 7))) {
      int at = run / 7 > next ? run / 7 : next, count = last / 7 - run / 7 + 1;
      for (int k = 0; k < count && at + k < PAPER_TEXT_POSITIONS; k++) slot[at + k] = PAPER_TEXT_GRAPHICS;
      next = at + count; run = -1;
    }
    if (x == NP_PAPER_WIDTH) break;
    if (glyph) {
      int at = text_position(x) > next ? text_position(x) : next;
      if (at < PAPER_TEXT_POSITIONS) slot[at] = helios_text[code[x]];
      next = at + (how[x] == WIDE ? 2 : 1);   /* a wide character's second position stays a space */
      x += how[x] == WIDE ? 14 : 7;
      continue;
    }
    if (ink) { if (run < 0) run = x; last = x; }
    x++;
  }
}
/* Write the positions left to right; a mapped text wider than its one
   position (^-1) takes the space of a blank position after it, so the
   columns after a gap stay where they were printed. Trailing blanks go. */
static int slots_text(const char **slot, char *out, size_t size) {
  int last = -1;
  for (int p = 0; p < PAPER_TEXT_POSITIONS; p++) if (slot[p] && strcmp(slot[p], " ")) last = p;
  size_t k = 0;
  int debt = 0;
  for (int p = 0; p <= last; p++) {
    const char *s = slot[p] ? slot[p] : " ";
    if (!strcmp(s, " ") && debt) { debt--; continue; }
    size_t n = strlen(s);
    if (k + n >= size) return -1;
    memcpy(out + k, s, n); k += n;
    debt += text_width(s) - 1;
  }
  out[k] = 0;
  return (int)k;
}
int np_paper_line_text(const np_app *a, unsigned line, char *out, size_t size) {
  np_paper_text_kind kind = np_paper_text_kind_of(a);
  if (!out || !size || kind == NP_PAPER_TEXT_NONE || !a->paper || line >= a->paper_lines || line >= NP_PAPER_LINES)
    return -1;
  const char *slot[PAPER_TEXT_POSITIONS] = {NULL};
  const uint8_t *dots = a->paper + (size_t)line * NP_PAPER_WIDTH;
  if (kind == NP_PAPER_TEXT_HELIOS) helios_slots(dots, slot);
  else grid_slots(a, kind, dots, slot);
  return slots_text(slot, out, size);
}
char *np_paper_text(const np_app *a, const char *eol, size_t *length) {
  if (length) *length = 0;
  if (!eol || np_paper_text_kind_of(a) == NP_PAPER_TEXT_NONE || !a->paper || !a->paper_lines) return NULL;
  unsigned lines = a->paper_lines > NP_PAPER_LINES ? NP_PAPER_LINES : a->paper_lines;
  size_t step = NP_PAPER_TEXT_LINE + strlen(eol), k = 0;
  char *text = malloc((size_t)lines * step + 1);
  if (!text) return NULL;
  for (unsigned l = 0; l < lines; l++) {
    int n = np_paper_line_text(a, l, text + k, NP_PAPER_TEXT_LINE);
    if (n < 0) { free(text); return NULL; }
    k += (size_t)n;
    memcpy(text + k, eol, strlen(eol)); k += strlen(eol);
  }
  text[k] = 0;
  if (length) *length = k;
  return text;
}
