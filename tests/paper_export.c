/* SPDX-License-Identifier: GPL-3.0-only */
/* Printer paper as plain text (np_paper_text; doc/native/printer-text.md).

   Known outputs: each case has the model's own ROM print something (a program
   listing, a stack print, trace printing, the HP-10's adding tape, the HP-41
   82143A's PRA, ACCOL and PRBUF, double-wide and lowercase printing), and the
   tape it leaves must be the committed fixture
   (tests/fixtures/paper-text/<case>.tape, the per-model paper file's format:
   NP_PAPER_WIDTH dot columns a line) and its text <case>.txt. The Windows,
   web and Android checks load the same tapes into the app and compare what
   Copy as Text and Save as Text give with the same .txt files.

     np-paper-export-test check <all-calculators> <82143a.mod> <fixtures> <printer-text.md> <hp97-printer-glyphs.txt>
     np-paper-export-test write <all-calculators> <82143a.mod> <fixtures>   (regenerates them)
     np-paper-export-test show  <all-calculators> <82143a.mod>              (prints the text)

   It also checks the conversion's rules on synthetic lines (unknown glyphs,
   graphics, wide characters, a two-column text, trailing blanks), that
   every code's text in the code is the documented one, and that the HP-97's
   are its generator's transcription (pacs/manual-transcription). */
#include "paper_text.h"
#include "program_loader.h"
#include "calcdef.h"
#include "helios.h"
#include "platform.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#define CHECK(x) do { if (!(x)) { fprintf(stderr, "FAIL %s:%d: %s\n", __FILE__, __LINE__, #x); exit(1); } } while (0)

static void tap(np_app *a, int k) {
  sim_key(a->sim, k, true); sim_advance(a->sim, 1000); sim_key(a->sim, k, false); sim_advance(a->sim, 200000);
}
static void taps(np_app *a, const int *keys, unsigned n) { for (unsigned i = 0; i < n; i++) tap(a, keys[i]); }
/* Let the printer finish: until the tape has not changed for 3 s of emulated time. */
static void settle(np_app *a) {
  unsigned revision = a->paper_revision, quiet = 0;
  for (int i = 0; i < 600 && quiet < 30; i++) {
    sim_advance(a->sim, 100000);
    if (a->paper_revision == revision) quiet++; else { quiet = 0; revision = a->paper_revision; }
  }
}
static void script(np_app *a, const char *text) {
  static np_script_report r;
  memset(&r, 0, sizeof r);
  int status = np_script_run(a, text, &r);
  if (status != NP_PROG_OK) { fprintf(stderr, "script failed (%d): %s\n%s\n", status, r.message, r.log); exit(1); }
  settle(a);
}
static void program(np_app *a, const char *listing) {
  static np_program p;
  static np_prog_report r;
  char error[256];
  if (!np_program_parse(listing, &p, error, sizeof error)) { fprintf(stderr, "FAIL listing: %s\n", error); exit(1); }
  np_prog_options o = {.clear = true};
  int status = np_program_load(a, &p, &o, &r);
  if (status != NP_PROG_OK) { fprintf(stderr, "program load failed (%d): %s\n", status, r.message); exit(1); }
}

/* The HP-97: a stack print (PRST, f PRINTx) and a program listing
   (PRINT: PRGM, f -12) of a program with the printer's symbols. */
static void case_97(np_app *a) {
  program(a, "model: 97\n"
             "001  21 11\n" "002  53\n" "003  54\n" "004  -41\n" "005  -24\n" "006  -35\n"
             "007  56\n" "008  52\n" "009  16 -14\n" "010  -14\n" "011  24\n");
  sim_set_switch(a->sim, 1, 0);   /* printer MAN */
  np_paper_clear(a);
  const int stack[] = {-52, -21, -53, -21, -54, -21, -42, 16, -14};   /* 1 ENTER 2 ENTER 3 ENTER 4, PRST */
  taps(a, stack, 9); settle(a);
  const int list[] = {24, 16, -12};                                    /* RTN, PRINT: PRGM */
  taps(a, list, 3); settle(a);
}
/* The HP-19C: trace printing (TRACE), then the stack (PRST is not on its
   keyboard: x and its function print in TRACE). */
static void case_19c(np_app *a) {
  sim_set_switch(a->sim, 2, 1);   /* TRACE */
  tap(a, 24); settle(a);          /* CLx: its first key is not traced (as tests/paper_text.c keys a 0 first) */
  np_paper_clear(a);
  const int keys[] = {53, 21, 54, 41, 11, 35, 52, 61, 44, 51, 65}; /* 2 ENTER 3 + x<>y S+ 1 / 6 * PRTx */
  taps(a, keys, 11); settle(a);
}
/* The HP-91 and HP-92: their ALL position prints every key with its function. */
static void case_91(np_app *a) {
  sim_set_switch(a->sim, 1, 1);   /* ALL */
  sim_advance(a->sim, 2000000); np_paper_clear(a);
  const int keys[] = {-53, -21, -54, -55, 11, 12, 14, -11, 43, -24, -35, -14}; /* 2 ENTER 3 + sqrt x^2 1/x x<>y S+ / * PRINTx */
  taps(a, keys, 12); settle(a);
}
static void case_92(np_app *a) {
  sim_set_switch(a->sim, 1, 1);   /* ALL */
  sim_advance(a->sim, 2000000); np_paper_clear(a);
  const int keys[] = {-53, -21, -54, -55, -11, -63, -23, -24, -35, -45, -14}; /* 2 ENTER 3 + x<>y S+ % / * - PRINTx */
  taps(a, keys, 11); settle(a);
}
/* The HP-95C: a program listing (f A lists program A, as tests/hp95c_print.c). */
static void case_95c(np_app *a) {
  sim_advance(a->sim, 100000); tap(a, 55); sim_advance(a->sim, 3000000);
  program(a, "model: 95c\n" "A-001  X²       42\n" "A-002  √X       41\n" "A-003  Σ+       67\n"
             "A-004  X⇄Y      11\n" "A-005  1/X      44\n" "A-006  ÷        24\n" "A-007  ×        39\n");
  sim_set_switch(a->sim, 1, 0);   /* printer MAN (switch 2 stays RUN) */
  np_paper_clear(a);
  const int keys[] = {63, 31, 61, 31};   /* GTO A, f A (as tests/hp95c_print.c) */
  taps(a, keys, 4); settle(a);
}
/* The HP-10: its adding-machine tape (print switch on). */
static void case_10(np_app *a) {
  sim_set_switch(a->sim, 2, 1);
  np_paper_clear(a);
  const int keys[] = {52, 54, 53, 54, 34, 41, 24, 43, 54, 34}; /* 2 + 3 + T 4 * 6 + T */
  taps(a, keys, 10); settle(a);
}
/* The HP-41 with the 82143A in MAN: PRA, a line of ACCOL columns between
   ACA text (PRBUF), a stack print (PRSTK), double-wide (flag 12) and
   lowercase (flag 13) PRA and a right-justified PRX. */
static void case_41(np_app *a) {
  CHECK(np_printer_mode(a, 0) == 0);
  np_paper_clear(a);
  /* One script a printout, the tape quiet before the next. CLA after the
     long PRA: ALPHA shows the alpha register, and with 12 characters there
     that takes longer than the script runner's key gap, which loses the
     next alpha line's first character. */
  script(a, "model: 41cv\n" "alpha: HELLO, WORLD\n" "xeq: PRA\n" "xeq: CLA\n");
  script(a, "model: 41cv\n" "alpha: AB\n" "xeq: ACA\n"
            "keys: 127\n" "xeq: ACCOL\n" "keys: 65\n" "xeq: ACCOL\n" "keys: 8\n" "xeq: ACCOL\n"
            "alpha: CD\n" "xeq: ACA\n" "xeq: PRBUF\n");
  script(a, "model: 41cv\n" "keys: 1 ENTER 2 ENTER 3 ENTER 4\n" "xeq: PRSTK\n");
  script(a, "model: 41cv\n" "xeq: SF\n" "keys: 12\n" "alpha: WIDE\n" "xeq: PRA\n");
  script(a, "model: 41cv\n" "xeq: CF\n" "keys: 12\n" "xeq: SF\n" "keys: 13\n" "alpha: LOWER\n" "xeq: PRA\n");
  script(a, "model: 41cv\n" "xeq: CF\n" "keys: 13\n" "keys: 2 . 5\n" "xeq: PRX\n");
}

static const struct paper_case {
  const char *name, *kml;
  bool module;
  void (*run)(np_app *);
} cases[] = {
  {"97", "97/97.kml", false, case_97},
  {"19c", "19c/19c.kml", false, case_19c},
  {"91", "91/91.kml", false, case_91},
  {"92", "92/92.kml", false, case_92},
  {"95c", "95c-adaptive/95c.kml", false, case_95c},
  {"10", "10-adaptive/10.kml", false, case_10},
  {"41", "41cv/41cv.kml", true, case_41},
};

static char *slurp(const char *path, size_t *size) {
  FILE *f = fopen(path, "rb");
  if (!f) return NULL;
  fseek(f, 0, SEEK_END); long n = ftell(f); fseek(f, 0, SEEK_SET);
  char *data = malloc((size_t)n + 1);
  CHECK(data && fread(data, 1, (size_t)n, f) == (size_t)n);
  fclose(f); data[n] = 0;
  if (size) *size = (size_t)n;
  return data;
}
static void spill(const char *path, const void *data, size_t size) {
  FILE *f = fopen(path, "wb");
  CHECK(f && fwrite(data, 1, size, f) == size && !fclose(f));
}

/* The documented tables (<!-- printer-text KEY --> ... <!-- end printer-text KEY -->
   in doc/native/printer-text.md): every code's text, as the code gives it. */
static void doc_cell(const char *cell, char *out, size_t size) {
  while (*cell == ' ') cell++;
  size_t k = 0;
  if (!strncmp(cell, "(space)", 7)) { snprintf(out, size, " "); return; }
  if (!strncmp(cell, "(unknown)", 9)) { snprintf(out, size, "\xef\xbf\xbd"); return; }
  CHECK(*cell == '`');
  for (cell++; *cell && *cell != '`' && k + 1 < size; cell++) {
    if (*cell == '\\' && cell[1] == '|') cell++;   /* a table's escaped bar */
    out[k++] = *cell;
  }
  out[k] = 0;
}
static unsigned doc_table(const char *doc, const char *key, np_app *a, int codes) {
  char start[64], end[64];
  snprintf(start, sizeof start, "<!-- printer-text %s -->", key);
  snprintf(end, sizeof end, "<!-- end printer-text %s -->", key);
  const char *s = strstr(doc, start), *e = strstr(doc, end);
  CHECK(s && e && s < e);
  bool seen[128] = {false};
  unsigned checked = 0;
  for (const char *line = s; line < e; line = strchr(line, '\n') + 1) {
    if (strncmp(line, "| ", 2) || !strncmp(line, "| Code", 6)) continue;
    const char *p = line + 1;
    for (int column = 0; column < 4; column++) {
      int code; int used = 0;
      while (*p == ' ') p++;
      CHECK(sscanf(p, "%i |%n", &code, &used) == 1 && used && code >= 0 && code < codes);
      p += used;
      char text[32], cell[64];
      const char *bar = p;
      while (*bar && *bar != '\n' && !(*bar == '|' && bar[-1] != '\\')) bar++;
      CHECK(*bar == '|' && (size_t)(bar - p) < sizeof cell);
      memcpy(cell, p, (size_t)(bar - p)); cell[bar - p] = 0;
      doc_cell(cell, text, sizeof text);
      const char *mine = np_paper_code_text(a, code);
      if (!mine || strcmp(mine, text)) { fprintf(stderr, "FAIL doc %s code %d: \"%s\" documented, \"%s\" in the code\n", key, code, text, mine ? mine : "(none)"); exit(1); }
      seen[code] = true; checked++;
      p = bar + 1;
    }
  }
  for (int c = 0; c < codes; c++) CHECK(seen[c]);
  return checked;
}

/* The rules on synthetic lines of the loaded model's tape. */
static void line(np_app *a, const uint8_t *dots, const char *expected) {
  unsigned saved = a->paper_lines;
  memcpy(a->paper, dots, NP_PAPER_WIDTH); a->paper_lines = 1;
  char out[NP_PAPER_TEXT_LINE];
  int n = np_paper_line_text(a, 0, out, sizeof out);
  a->paper_lines = saved;
  if (n < 0 || strcmp(out, expected)) { fprintf(stderr, "FAIL line: \"%s\" expected, \"%s\" given\n", expected, n < 0 ? "(error)" : out); exit(1); }
}
static void pick_rules(np_app *a) {
  const segment_bitmap_t *gen = calcdef_get_char_gen(sim_get_calcdef(a->sim), "pick");
  uint8_t dots[NP_PAPER_WIDTH];
  uint8_t g[5];
  #define PUT(cell, code) do { segment_bitmap_t b = gen[code]; for (int i = 0; i < 5; i++) { dots[(cell) * 7 + 2 + 4 - i] = (uint8_t)(((b << 6) & 0x40) + (b & 0x20) + ((b >> 6) & 0x10) + ((b >> 12) & 0x08) + ((b >> 18) & 0x04) + ((b >> 24) & 0x02) + ((b >> 30) & 0x01)); b >>= 1; } } while (0)
  (void)g;
  memset(dots, 0, sizeof dots);
  PUT(0, 4); PUT(1, 3); PUT(2, 1); PUT(3, 40);                 /* P O L Sigma */
  line(a, dots, "POLΣ");
  memset(dots, 0, sizeof dots);
  PUT(0, 15); PUT(1, 18); PUT(3, 53);                          /* I ^-1, blank, 5: the blank takes ^-1's second column */
  line(a, dots, "I⁻¹5");
  memset(dots, 0, sizeof dots);
  PUT(0, 15); PUT(1, 18); PUT(2, 53);                          /* no blank after it: one column on */
  line(a, dots, "I⁻¹5");
  memset(dots, 0, sizeof dots);
  PUT(0, 38); dots[1 * 7 + 3] = 0x55; dots[1 * 7 + 4] = 0x2a; PUT(2, 50); /* x-bar, an unknown glyph, 2 */
  line(a, dots, "x̄\xef\xbf\xbd" "2");
  memset(dots, 0, sizeof dots);
  PUT(0, 50); dots[2 * 7] = 0x7f; dots[23 * 7 + 1] = 1;         /* graphics ink: between glyph columns, past the grid */
  line(a, dots, "2 ░" "                    ░");
  memset(dots, 0, sizeof dots);
  line(a, dots, "");                                            /* nothing printed: an empty line */
  #undef PUT
}
static void helios_rules(np_app *a) {
  uint8_t dots[NP_PAPER_WIDTH];
  memset(dots, 0, sizeof dots);
  memcpy(dots + 1, helios_chargen['A'], 5); memcpy(dots + 8, helios_chargen[0x7e], 5);
  memcpy(dots + 15, helios_chargen[0x1d], 5);
  line(a, dots, "AΣ≠");                                         /* the program loader's parse */
  memset(dots, 0, sizeof dots);
  for (int k = 0; k < 5; k++) dots[2 + 2 * k] = dots[3 + 2 * k] = helios_chargen['W'][k];
  memcpy(dots + 15, helios_chargen['x'], 5);
  line(a, dots, "W x");                                         /* double-wide W, then x */
  memset(dots, 0, sizeof dots);
  memcpy(dots + 1, helios_chargen['A'], 5); dots[7] = 0x41; dots[8] = 0x22; memcpy(dots + 15, helios_chargen['B'], 5);
  line(a, dots, "A░B");                                         /* ACCOL columns between characters */
  memset(dots, 0, sizeof dots);
  memcpy(dots + 161, helios_chargen['1'], 5);
  line(a, dots, "                       1");                      /* right-justified: position 23 */
}

/* pacs/manual-transcription/hp97-printer-glyphs.txt: "<code> <text>" a line, SPACE a blank. */
static unsigned transcription(const char *path, np_app *a) {
  char *data = slurp(path, NULL);
  CHECK(data);
  unsigned checked = 0;
  for (char *line = strtok(data, "\n"); line; line = strtok(NULL, "\n")) {
    int code, used = 0;
    if (line[0] == '#' || sscanf(line, "%d %n", &code, &used) != 1 || !used) continue;
    const char *text = !strcmp(line + used, "SPACE") ? " " : line + used;
    const char *mine = np_paper_code_text(a, code);
    if (!mine || strcmp(mine, text)) { fprintf(stderr, "FAIL transcription code %d: \"%s\", the code has \"%s\"\n", code, text, mine ? mine : "(none)"); exit(1); }
    checked++;
  }
  free(data);
  CHECK(checked == 64);
  return checked;
}
static void run(const char *mode, const char *root, const char *module, const char *fixtures, const char *doc_path, const char *glyphs) {
  unsigned total = 0;
  for (size_t i = 0; i < sizeof cases / sizeof cases[0]; i++) {
    const struct paper_case *c = &cases[i];
    char kml[1024];
    snprintf(kml, sizeof kml, "%s/%s", root, c->kml);
    np_app *a = np_open(kml);
    CHECK(a);
    CHECK(!c->module || np_module_load(a, module));
    sim_advance(a->sim, 1000000);   /* on and idle before the first key */
    CHECK(np_paper_text_kind_of(a) != NP_PAPER_TEXT_NONE);
    c->run(a);
    CHECK(a->paper_lines > 0);
    size_t size = 0;
    char *text = np_paper_text(a, "\n", &size);
    CHECK(text && strlen(text) == size);
    char tape_path[1024], text_path[1024];
    if (fixtures) {
      snprintf(tape_path, sizeof tape_path, "%s/%s.tape", fixtures, c->name);
      snprintf(text_path, sizeof text_path, "%s/%s.txt", fixtures, c->name);
    }
    if (!strcmp(mode, "show")) {
      printf("==== %s (%u lines)\n%s", c->name, a->paper_lines, text);
    } else if (!strcmp(mode, "write")) {
      spill(tape_path, a->paper, (size_t)a->paper_lines * NP_PAPER_WIDTH);
      spill(text_path, text, size);
      printf("wrote %s (%u lines) and its text\n", tape_path, a->paper_lines);
    } else {
      size_t tape_size = 0, expected_size = 0;
      char *tape = slurp(tape_path, &tape_size), *expected = slurp(text_path, &expected_size);
      CHECK(tape && expected);
      if (tape_size != (size_t)a->paper_lines * NP_PAPER_WIDTH || memcmp(tape, a->paper, tape_size)) {
        fprintf(stderr, "FAIL %s: the ROM's tape (%u lines) is not %s\n", c->name, a->paper_lines, tape_path); exit(1);
      }
      if (size != expected_size || memcmp(text, expected, size)) {
        fprintf(stderr, "FAIL %s: the text is not %s; it is:\n%s", c->name, text_path, text); exit(1);
      }
      /* Loaded from the fixture as the frontends load it (the per-model paper file). */
      np_paper_clear(a);
      CHECK(np_paper_file(a, tape_path, false) && a->paper_lines == tape_size / NP_PAPER_WIDTH);
      size_t crlf_size = 0;
      char *crlf = np_paper_text(a, "\r\n", &crlf_size);
      CHECK(crlf);
      size_t k = 0;
      for (size_t j = 0; j < expected_size; j++) {
        if (expected[j] == '\n') CHECK(crlf[k++] == '\r');
        CHECK(crlf[k++] == expected[j]);
      }
      CHECK(k == crlf_size);
      printf("PASS %s: the ROM printed the fixture tape (%u lines); its text is %s (LF and CRLF)\n", c->name, a->paper_lines, text_path);
      free(crlf); free(tape); free(expected);
      total++;
    }
    free(text);
    if (!strcmp(mode, "check")) {
      char *doc = slurp(doc_path, NULL);
      CHECK(doc);
      if (!strcmp(c->name, "97")) {
        pick_rules(a);
        printf("PASS rules: unknown glyph, graphics ink, a two-column text, empty lines (HP-97 grid)\n");
        printf("PASS doc: %u HP-97/19C codes documented as the code maps them\n", doc_table(doc, "97", a, 64));
        printf("PASS transcription: %u HP-97 codes are its generator's transcription\n", transcription(glyphs, a));
      }
      if (!strcmp(c->name, "91")) printf("PASS doc: %u HP-91 codes\n", doc_table(doc, "91", a, 64));
      if (!strcmp(c->name, "92")) printf("PASS doc: %u HP-92 codes\n", doc_table(doc, "92", a, 64));
      if (!strcmp(c->name, "95c")) printf("PASS doc: %u HP-95C codes\n", doc_table(doc, "95c", a, 64));
      if (!strcmp(c->name, "41")) {
        helios_rules(a);
        printf("PASS rules: 82143A parse, double-wide, ACCOL columns between characters, right-justified\n");
        printf("PASS doc: %u 82143A (and HP-10) codes\n", doc_table(doc, "82143a", a, 128));
      }
      free(doc);
    }
    np_close(a);
  }
  CHECK(!np_paper_text(NULL, "\n", NULL));
  if (!strcmp(mode, "check")) printf("PASS %u known printouts\n", total);
}

int main(int argc, char **argv) {
  if (argc == 7 && !strcmp(argv[1], "check")) run("check", argv[2], argv[3], argv[4], argv[5], argv[6]);
  else if (argc == 5 && !strcmp(argv[1], "write")) run("write", argv[2], argv[3], argv[4], NULL, NULL);
  else if (argc == 4 && !strcmp(argv[1], "show")) run("show", argv[2], argv[3], NULL, NULL, NULL);
  else { fprintf(stderr, "usage: see tests/paper_export.c\n"); return 2; }
  return 0;
}
