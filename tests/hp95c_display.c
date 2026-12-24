/* SPDX-License-Identifier: GPL-2.0-or-later
 * The reconstructed HP-95C's PRGM-mode step display
 * (ncd/95c/95c-dsp.asm, generated ncd/95c/95c-dtab.asm): every one of the 256
 * step bytes is shown as the handbook shows it (ncd/95c/95c-steps.tsv, its
 * display column), after the program's letter, '-' and the step number:
 *     A-001   35   0
 * Program memory is written directly, seven bytes (a register) at a time, and
 * stepped with SST; the marker (step 000) is shown as A-000 1b1 A.
 * usage: hp95c_display KML STEPS_TSV
 */
#include "app.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <stdint.h>

static int failures;
#define CHECK(x) do { if (!(x)) { fprintf(stderr, "hp95c_display line %d: %s\n", __LINE__, #x); failures++; } } while (0)

enum { key_settle = 60000 };
#include "hp95c_keys.h"

typedef struct { char name[16], disp[32]; } step_t;
static step_t steps[256];
static int jump[30];                           /* the JUMP bytes (JP+k/n), in order */
static const int other[5] = {0x1f, 0x2e, 0x2f, 0x33, 0x34};   /* GTO A-D and the A key: letters */

/* The text the display shows for a step in program 0 (A): 15 characters, the first
   the sign room; digits A[13:0] in the rest. */
static void expected(int pn, int byte, char out[16]) {
  char cells[15]; memset(cells, ' ', 14); cells[14] = 0;      /* cells[0] is A[13] */
  static const char letter[] = "AbCd";
  cells[0] = letter[pn]; cells[1] = '-';
  /* the step number is set by the caller */
  char tok[4][8]; int n = 0;
  char tmp[32]; snprintf(tmp, sizeof tmp, "%s", steps[byte].disp);
  for (char *t = strtok(tmp, " "); t && n < 4; t = strtok(NULL, " ")) snprintf(tok[n++], 8, "%s", t);
  int k = 0;
  if (!strncmp(steps[byte].name, "JP+", 3)) k = steps[byte].name[3] - '0';
  for (int i = 0; i < n; i++) {
    char *t = tok[n - 1 - i]; char right[3] = {' ', ' ', 0};
    if (t[0] == 'X') { right[0] = letter[(pn + k) % 4]; right[1] = t[1]; }
    else if (strlen(t) == 2) { right[0] = t[0]; right[1] = t[1]; }
    else right[1] = t[0];
    int at = 12 - 3 * i;                       /* cells[at], cells[at+1] = A[1:0], A[4:3], A[7:6] */
    cells[at] = right[0]; cells[at + 1] = right[1];
  }
  out[0] = ' '; memcpy(out + 1, cells, 14); out[15] = 0;
}

int main(int argc, char **argv) {
  if (argc != 3) return 2;
  FILE *f = fopen(argv[2], "r"); if (!f) { perror(argv[2]); return 2; }
  char line[512];
  while (fgets(line, sizeof line, f)) {
    if (line[0] == '#' || !strncmp(line, "code\t", 5)) continue;
    char *col[4] = {0}; int c = 0; char *p = line;
    for (char *s = strtok(p, "\t\n"); s && c < 3; s = strtok(NULL, "\t\n")) col[c++] = s;
    if (c < 3) continue;
    int b = (int)strtol(col[0], NULL, 16);
    snprintf(steps[b].name, sizeof steps[b].name, "%s", col[1]);
    snprintf(steps[b].disp, sizeof steps[b].disp, "%s", col[2]);
  }
  { int n = 0; for (int b = 0; b < 256; b++) if (!strncmp(steps[b].name, "JP+", 3)) jump[n++] = b; CHECK(n == 30); }
  fclose(f);
  np_app *a = start_95c(NULL, argv[1]);
  if (!a) { fprintf(stderr, "cannot open %s\n", argv[1]); return 1; }
  sim_advance(a->sim, 200000);
  key(a, 55);                                      /* clear SEE 1 */
  sw(a, 2, 0);                                     /* PRGM */
  int shown = 0;
  static const char letter[] = "AbCd";
  for (int pn = 0; pn < 4; pn++) {                 /* each program: its letter, JUMP's target letters */
    if (pn) { sw(a, 2, 1); key(a, 63); key(a, 31 + pn); sw(a, 2, 0); }   /* RUN: GTO b etc., then PRGM */
    for (int i = 0; i < 7; i++) key(a, 56);        /* seven steps: one register */
    char marker[16]; snprintf(marker, sizeof marker, " %c-000   1b1  %c", letter[pn], letter[pn]);
    for (int b0 = 0; b0 < (pn ? 35 : 256); b0 += 7) {   /* the other programs: JUMP's 30 bytes and 5 others */
      uint64_t v = 0;
      for (int i = 0; i < 7; i++) { int b = b0 + i < 256 ? b0 + i : 0x10; if (pn) { int j = b0 + i; b = j < 30 ? jump[j] : other[j - 30]; } v |= (uint64_t)b << (8 * i); }
      CHECK(sim_write_ram(a->sim, 0x2f - pn, &v));
      for (int guard = 0; guard < 9; guard++) {    /* SST until the marker */
        key(a, 54);
        if (!strncmp(np_display_text(a), marker, 6)) break;
      }
      CHECK(!strcmp(np_display_text(a), marker));
      for (int i = 0; i < 7; i++) {
        key(a, 54);
        int b = (int)((v >> (8 * i)) & 0xff);
        char want[16]; expected(pn, b, want);
        char num[4]; snprintf(num, sizeof num, "%03d", i + 1);
        memcpy(want + 3, num, 3);
        const char *got = np_display_text(a);
        if (strcmp(got, want)) { fprintf(stderr, "program %c, byte %02x (%s): shows [%s], want [%s]\n", letter[pn], b, steps[b].name, got, want); failures++; }
        if (!pn && b0 + i < 256) shown++;
      }
    }
  }
  CHECK(shown == 256);
  np_close(a);
  if (failures) return 1;
  puts("hp95c_display: all 256 steps shown as the handbook does");
  return 0;
}
