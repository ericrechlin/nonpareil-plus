/* SPDX-License-Identifier: GPL-2.0-or-later */
/* The HP-10 against its Owner's Handbook: every example in tests/hp10-manual.tsv is keyed in
 * after a power-up with the print switch at ALL, and the tape it prints and the display it ends
 * on must be the ones the Handbook shows (or, for the cases after them, a real HP-10). The keys
 * DSP, ALL and PRT move the print switch. Blank tape rows count only where the tape column names
 * them, as ^. */
#include "app.h"
#include "arch.h"
#include "digit_ops.h"
#include "proc_int.h"
#include "proc_woodstock.h"
#include "helios.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

static void press(np_app *a, int key) {
  sim_key(a->sim, key, true); sim_advance(a->sim, 3000);
  sim_key(a->sim, key, false); sim_advance(a->sim, 200000);
}
static int key_of(const char *t) {
  static const struct { const char *name; int key; } map[] = {
    {"0", 61}, {"1", 51}, {"2", 52}, {"3", 53}, {"4", 41}, {"5", 42}, {"6", 43}, {"7", 31}, {"8", 32},
    {"9", 33}, {".", 62}, {"+", 54}, {"-", 44}, {"x", 24}, {"/", 23}, {"%", 22}, {"S", 25}, {"T", 34},
    {"^", 11}, {"M+", 12}, {"M-", 13}, {"MR", 14}, {"CE", 15}, {"G", 21}};
  for (size_t i = 0; i < sizeof map / sizeof map[0]; i++)
    if (!strcmp(t, map[i].name))
      return map[i].key;
  return -1;
}
static uint64_t reg_a(np_app *a) {
  chip_t *c = sim_get_next_chip(a->sim, NULL); uint64_t v = 0;
  int n = sim_find_register(a->sim, c, "a");
  if (n >= 0) sim_read_register(a->sim, c, n, 0, &v);
  return v;
}
/* The display as text: A[11:0], A = r, B = point, C = o, D = minus, E = E, F = blank. */
static void display_text(np_app *a, char *out) {
  uint64_t v = reg_a(a); int k = 0;
  for (int i = 11; i >= 0; i--) {
    int n = (v >> (4 * i)) & 15;
    if (n == 15) continue;
    out[k++] = n < 10 ? '0' + n : n == 0xa ? 'r' : n == 0xb ? '.' : n == 0xc ? 'o' : n == 0xd ? '-' : 'E';
  }
  out[k] = 0;
}
/* One tape row as text, with blanks squeezed; the multiply glyph reads as x. */
static void row_text(np_app *a, unsigned row, char *out) {
  int k = 0; bool space = false;
  for (unsigned col = 0; col < 20; col++) {
    const uint8_t *g = a->paper + row * NP_PAPER_WIDTH + col * 7 + 1; char ch = '?';
    for (int c = 32; c < 127; c++) if (!memcmp(g, helios_chargen[c], 5)) { ch = c; break; }
    if (ch == '*') ch = 'x';
    if (ch == ' ') { space = k > 0; continue; }
    if (space) out[k++] = ' ';
    space = false;
    out[k++] = ch;
  }
  out[k] = 0;
}
int main(int argc, char **argv) {
  if (argc != 3) return 2;
  FILE *f = fopen(argv[2], "r");
  if (!f) { perror(argv[2]); return 2; }
  char line[4096]; int run = 0, failed = 0;
  np_app *a = np_open(argv[1]);
  if (!a) return 3;
  while (fgets(line, sizeof line, f)) {
    if (line[0] == '#' || line[0] == '\n') continue;
    line[strcspn(line, "\n")] = 0;
    char *name = strtok(line, "\t"), *keys = strtok(NULL, "\t"), *tape = strtok(NULL, "\t"), *disp = strtok(NULL, "\t");
    if (!name || !keys || !tape || !disp) { fprintf(stderr, "bad line: %s\n", line); return 2; }
    /* A power-up: OFF, then ON clears the memory, the accumulator and the format. */
    sim_set_switch(a->sim, 2, 1);
    sim_set_switch(a->sim, 1, 0); sim_advance(a->sim, 100000);
    sim_set_switch(a->sim, 1, 1); sim_advance(a->sim, 200000);
    np_paper_clear(a);
    char *save = NULL;
    for (char *t = strtok_r(keys, " ", &save); t; t = strtok_r(NULL, " ", &save)) {
      int position = !strcmp(t, "DSP") ? 0 : !strcmp(t, "ALL") ? 1 : !strcmp(t, "PRT") ? 2 : -1;
      if (position >= 0) {
        sim_set_switch(a->sim, 2, position); sim_advance(a->sim, 100000);
        continue;
      }
      int key = key_of(t);
      if (key < 0) { fprintf(stderr, "%s: no key %s\n", name, t); return 2; }
      press(a, key);
    }
    /* The expected rows, then the printed ones with the blank rows between totals left out. */
    char got[64][64]; unsigned n = 0;
    for (unsigned r = 0; r < a->paper_lines && n < 64; r++) {
      row_text(a, r, got[n]);
      if (!got[n][0] && strchr(tape, '^')) strcpy(got[n], "^");
      if (got[n][0]) n++;
    }
    char text[16]; display_text(a, text);
    bool ok = true;
    if (strcmp(tape, "-")) {
      char want[4096]; snprintf(want, sizeof want, "%s", tape);
      unsigned i = 0; char *s2 = NULL;
      for (char *r = strtok_r(want, "|", &s2); r; r = strtok_r(NULL, "|", &s2), i++) {
        while (*r == ' ') r++;
        size_t len = strlen(r);
        while (len && r[len - 1] == ' ') r[--len] = 0;
        if (i >= n || strcmp(r, got[i])) ok = false;
      }
      if (i != n) ok = false;
    }
    if (strcmp(disp, "-")) {
      char want[16], have[16];
      snprintf(want, sizeof want, "%s", disp); snprintf(have, sizeof have, "%s", text);
      size_t l = strlen(want); if (l && want[l - 1] == '.') want[l - 1] = 0;
      l = strlen(have); if (l && have[l - 1] == '.') have[l - 1] = 0;
      if (strcmp(want, have)) ok = false;
    }
    run++;
    if (!ok) {
      failed++;
      fprintf(stderr, "FAIL %s: display %s, tape:\n", name, text);
      for (unsigned i = 0; i < n; i++) fprintf(stderr, "  | %s\n", got[i]);
    }
  }
  np_close(a);
  fclose(f);
  printf("HP-10 Owner's Handbook: %d examples, %d differ\n", run, failed);
  return failed ? 1 : 0;
}
