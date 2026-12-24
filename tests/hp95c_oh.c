/* SPDX-License-Identifier: GPL-2.0-or-later
 * HP-95C reconstructed: every sample printout (the blue fields) of the Owner's Handbook,
 * keyed on a fresh calculator and compared with the paper decoded glyph by glyph, the FULL row (leading blanks
 * kept: the columns are the book's, measured from 300 dpi renders of the pages). Each case names its OH page.
 * usage: hp95c_oh KML [--display] CASES
 */
#include "app.h"
#include "calcdef.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <stdint.h>

static int failures;
#define CHECK(x) do { if (!(x)) { fprintf(stderr, "hp95c_oh line %d: %s\n", __LINE__, #x); failures++; } } while (0)

#include "hp95c_paper.h"

/* ---- the case file: tests/hp95c_oh_cases.txt. A case:
     case NAME            (a fresh calculator: RUN, FIX 2, DEG, empty paper)
     mode MAN|TRACE|NORM
     keys TOKEN ...       (numbers "12" "-3" "6.02E23" "1E-5"; names below)
     row NUM|TEXT         (one printed line; empty = blank line)
   A row is laid out as the book's tapes are measured (300 dpi, every printout of the OH): the number (or the step
   "A-001") ends at cell E = 14; a name starts at cell 16 (e+2), "***" at 17 (e+3..e+5); a one-glyph name is at 18
   (+ - x / .), 19 (a digit step) or 17 (anything else); "@N:" before the text gives the cell. */
#define E_CELL 14
static int glyphs(const char *t) {
  int n = 0;
  for (const unsigned char *p = (const unsigned char *)t; *p; p++) {
    if ((*p & 0xc0) == 0x80) continue;
    if (*p == 0xcc && p[1]) { p++; continue; }                                  /* the combining macron of x-bar */
    if (!strncmp((const char *)p, "\xe2\x81\xbb\xc2\xb9", 5)) { n++; p += 4; continue; } /* superscript minus + one */
    n++;
  }
  return n;
}
static void layout(const char *num, const char *text, char *out) {
  int col = 16;
  out[0] = 0;
  if (*text == '@') {
    char *end;
    long column = strtol(text + 1, &end, 10);
    if (end == text + 1 || *end != ':' || column < 0 || column >= 24) {
      fprintf(stderr, "invalid tape column [%s]\n", text); failures++; return;
    }
    col = (int)column;
    text = end + 1;
  } else if (!strcmp(text, "***")) col = 17;
  else if (glyphs(text) == 1) {
    if (strchr("+-.", text[0]) || !strcmp(text, "\xc3\x97") || !strcmp(text, "\xc3\xb7") || !strcmp(text, "\xe2\x88\x92")) col = 18;
    else if (text[0] >= '0' && text[0] <= '9') col = 19;
    else col = 17;
  }
  int left = E_CELL + 1 - glyphs(num);
  int gap = *text && col > E_CELL + 1 ? col - E_CELL - 1 : 0;
  if (left < 0) left = 0;
  CHECK(snprintf(out, 64, "%*s%s%*s%s", left, "", num, gap, "", text) < 64);
}
struct tok { const char *name; int k[3]; };
static const struct tok toks[] = {
  {"ENT",{21}},{"CHS",{22}},{"EEX",{23}},{"/",{24}},{"STO",{35}},{"x",{39}},{"SQRT",{41}},{"X2",{42}},{"YX",{43}},{"INV",{44}},
  {"RCL",{45}},{"-",{49}},{"%",{51}},{"I",{52}},{"GSB",{53}},{"SST",{54}},{"CLX",{55}},{"+",{59}},{"RS",{64}},{"SIGMA+",{67}},
  {"XY",{11}},{"RDN",{12}},{"RUP",{13}},{"PRX",{14}},{"DOT",{66}},{"f",{61}},{"g",{62}},{"GTO",{63}},
  {"PRS",{61,11}},{"PRR",{61,12}},{"PRSIG",{61,13}},{"SPACE",{61,14}},{"FIX",{61,21}},{"SCI",{61,22}},{"ENG",{61,23}},
  {"DEG",{62,21}},{"RAD",{62,22}},{"GRD",{62,23}},{"HMS",{61,24}},{"HMSH",{61,39}},{"HMS+",{61,59}},{"HMS-",{61,49}},
  {"SIN",{61,36}},{"ASIN",{62,36}},{"COS",{61,37}},{"ACOS",{62,37}},{"TAN",{61,38}},{"ATAN",{62,38}},
  {"LN",{61,46}},{"EX",{62,46}},{"LOG",{61,47}},{"TENX",{62,47}},{"TOR",{61,48}},{"TOP",{62,48}},
  {"PCTSIG",{61,51}},{"DPCT",{62,51}},{"INT",{61,56}},{"FRAC",{62,56}},{"ABS",{61,57}},{"FACT",{62,57}},{"XBAR",{61,58}},{"SDEV",{62,58}},
  {"LSTX",{61,65}},{"PI",{62,65}},{"LR",{61,66}},{"YHAT",{62,66}},{"SIGMA-",{61,67}},{"CLS",{62,11}},{"CLR",{62,12}},{"CLSIG",{62,13}},
  {"PRA",{61,31}},{"PRB",{61,32}},{"PRC",{61,33}},{"PRD",{61,34}},{"CLA",{62,31}},{"CLB",{62,32}},{"CLC",{62,33}},{"CLD",{62,34}},
  {"A",{31}},{"B",{32}},{"C",{33}},{"D",{34}},{"SPACEK",{61,14}},{"STOI",{35,52}},{"RCLI",{45,52}},{"PAUSE",{61,64}},
  {"LBL",{61,63}},{"RTN",{61,53}},{"BST",{61,54}},{"DEL",{61,55}},{"JUMP",{62,63}},{"STOi",{61,35}},{"RCLi",{61,45}},
  {"X=Y",{61,41}},{"X!=Y",{61,42}},{"X<=Y",{61,43}},{"X>Y",{61,44}},{"X=0",{62,41}},{"X!=0",{62,42}},{"X<0",{62,43}},{"X>0",{62,44}},
  {"ISZ",{61,52}},{"DSZ",{62,52}},
};
enum { MAN = 0, TRACE = 1, NORM = 2 };
static np_app *fresh(np_app *a, const char *kml, const segment_bitmap_t **font, int mode) {
  a = oh_open(a, kml, font);
  sw(a, 2, 1);                      /* RUN */
  sw(a, 1, mode); np_paper_clear(a);
  return a;
}
static void press_token(np_app *a, const char *t) {
  if (!strcmp(t, "PAPER")) { np_exact_advance(a, 800000); np_paper_clear(a); return; }
  if (!strcmp(t, "PRGM")) { sw(a, 2, 0); return; }
  if (!strcmp(t, "RUN")) { sw(a, 2, 1); return; }
  if (!strcmp(t, "MAN")) { sw(a, 1, 0); return; }
  if (!strcmp(t, "TRACE")) { sw(a, 1, 1); return; }
  if (!strcmp(t, "NORM")) { sw(a, 1, 2); return; }
  if ((t[0] >= '0' && t[0] <= '9') || t[0] == '.' || (t[0] == '-' && t[1])) {
    int neg = 0;
    if (*t == '-') { neg = 1; t++; }
    for (; *t; t++) {
      if (*t == 'E') {
        if (neg) { key(a, 22); neg = 0; }                 /* the mantissa's sign, before EEX */
        key(a, 23); if (t[1] == '-') { key(a, 22); t++; } /* the exponent's sign right after EEX */
        continue;
      }
      if (*t != '.' && (*t < '0' || *t > '9')) {
        fprintf(stderr, "invalid number near [%s]\n", t); failures++; return;
      }
      key(a, *t == '.' ? 66 : dig[*t - '0']);
    }
    if (neg) key(a, 22);
    return;
  }
  for (size_t i = 0; i < sizeof toks / sizeof toks[0]; i++)
    if (!strcmp(toks[i].name, t)) { for (int j = 0; j < 3 && toks[i].k[j]; j++) key(a, toks[i].k[j]); return; }
  fprintf(stderr, "unknown key token [%s]\n", t); failures++;
}

#define MAXROWS 80

static np_app *run_case(np_app *a, const char *kml, const char *name, int mode, char *keys,
                     char (*rows)[64], int nrows) {
  const segment_bitmap_t *font;
  a = fresh(a, kml, &font, mode);
  for (char *t = strtok(keys, " "); t; t = strtok(NULL, " ")) press_token(a, t);
  wait_idle(a, (unsigned)nrows, 600000);
  const char *want[MAXROWS];
  for (int i = 0; i < nrows; i++) want[i] = rows[i];
  check_tape(a, font, name, want, (unsigned)nrows, true);
  return a;
}

/* Display checkpoints between keystrokes. Each case starts in RUN, MAN,
   DEG and FIX 2. Blank padding at the two ends is outside the legend. */
static int display_cases(const char *kml, const char *path) {
  FILE *f = fopen(path, "r");
  if (!f) { perror(path); return 2; }
  char line[1024], name[1024] = "", last_keys[1024] = "";
  np_app *a = NULL;
  const segment_bitmap_t *font;
  unsigned checked = 0;
  while (fgets(line, sizeof line, f)) {
    line[strcspn(line, "\r\n")] = 0;
    if (!line[0] || line[0] == '#') continue;
    if (!strncmp(line, "case ", 5)) {
      a = fresh(a, kml, &font, MAN);
      snprintf(name, sizeof name, "%s", line + 5);
    } else if (a && !strncmp(line, "keys ", 5)) {
      strcpy(last_keys, line + 5);
      for (char *t = strtok(line + 5, " "); t; t = strtok(NULL, " ")) {
        if (!strcmp(t, "OFF")) sw(a, 0, 0);
        else if (!strcmp(t, "ON")) { sw(a, 0, 1); np_exact_advance(a, 200000); }
        else press_token(a, t);
      }
    } else if (a && !strncmp(line, "lcd ", 4)) {
      const char *got = np_display_text(a);
      got += strspn(got, " ");
      size_t len = strlen(got);
      while (len && got[len - 1] == ' ') --len;
      const char *want = line + 4;
      bool ok = len == strlen(want) && !strncmp(got, want, len);
      printf("%s | %s | %s | %.*s | %s\n", name, last_keys, want, (int)len, got, ok ? "PASS" : "FAIL");
      if (!ok) failures++;
      checked++;
    } else {
      fprintf(stderr, "%s: invalid display check: %s\n", path, line);
      failures++;
    }
  }
  if (a) np_close(a);
  if (ferror(f) || !checked) failures++;
  fclose(f);
  return failures ? 1 : 0;
}

int main(int argc, char **argv) {
  if (argc == 4 && !strcmp(argv[2], "--display")) return display_cases(argv[1], argv[3]);
  if (argc != 3) return 2;
  FILE *f = fopen(argv[2], "r"); if (!f) { perror(argv[2]); return 2; }
  const char *only = getenv("HP95C_CASE");
  char line[1024], name[1024] = "", keys[1024] = "", rows[MAXROWS][64];
  np_app *a = NULL;
  int mode = NORM, nrows = 0, checked = 0;
  for (;;) {
    char *r = fgets(line, sizeof line, f);
    if (r) line[strcspn(line, "\r\n")] = 0;
    if (!r || !strncmp(line, "case ", 5)) {
      if (*name && (!only || strstr(name, only))) {
        CHECK(*keys && nrows);
        a = run_case(a, argv[1], name, mode, keys, rows, nrows);
        checked++;
      }
      if (!r) break;
      snprintf(name, sizeof name, "%s", line + 5);
      keys[0] = 0;
      mode = NORM;
      nrows = 0;
    } else if (!*line || *line == '#') {
      continue;
    } else if (!strncmp(line, "mode ", 5)) {
      CHECK(!strcmp(line + 5, "MAN") || !strcmp(line + 5, "TRACE") || !strcmp(line + 5, "NORM"));
      mode = !strcmp(line + 5, "MAN") ? MAN : !strcmp(line + 5, "TRACE") ? TRACE : NORM;
    } else if (!strncmp(line, "keys ", 5)) {
      CHECK(!*keys);
      strcpy(keys, line + 5);
    } else if ((!strcmp(line, "row") || !strncmp(line, "row ", 4)) && nrows < MAXROWS) {
      char *spec = line + (line[3] ? 4 : 3);
      char *bar = strchr(spec, '|');
      if (!*spec) rows[nrows][0] = 0;
      else if (!bar) { fprintf(stderr, "bad row [%s]\n", line); failures++; continue; }
      else { *bar = 0; layout(spec, bar + 1, rows[nrows]); }
      nrows++;
    } else {
      fprintf(stderr, "%s: invalid tape check: %s\n", argv[2], line);
      failures++;
    }
  }
  if (a) np_close(a);
  CHECK(!ferror(f) && checked);
  fclose(f);
  return failures ? 1 : 0;
}
