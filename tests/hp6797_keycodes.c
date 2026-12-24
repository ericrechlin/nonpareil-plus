/* SPDX-License-Identifier: GPL-2.0-or-later
 * The HP-67 <-> HP-97 keycode table, derived from the two ROMs.
 *
 *   np-hp6797-keycodes <67.kml> <97.kml>        print the table (TSV) to stdout
 *   np-hp6797-keycodes --model 67|97|19c|29c <model.kml>   sweep one ROM
 *
 * A program step is one byte of program memory, and a card written on one
 * model loads on the other, so the same instruction is the same byte on both.
 * On each model, in W/PRGM with program memory cleared, every key sequence
 * is keyed at step 001: a sequence that leaves the calculator
 * at step 001 is an instruction, and its byte (program memory, RAM register
 * 47, low byte) and the keycodes the program display shows are recorded; a
 * sequence that leaves it at step 000 is a pending prefix (f, STO, LBL ...)
 * and is extended by every key, up to MAX_DEPTH keys. Nothing comes from a
 * manual: the rows are what each ROM stored and displayed. Joining the two
 * models on the byte gives one row per instruction. The HP-19C and HP-29C
 * share a ROM instruction set too (ncd/19c-29c), and use RAM register 45
 * rather than 47 for the first seven instructions. The same sweep confirms
 * which keyboard sequences produce each byte on those models.
 *
 *   byte  first model keycodes  second model keycodes
 *
 * A hyphen represents a byte with no key sequence on that model.
 * tools/hp6797_keycodes.py compares the committed tables against this output. */
#include "app.h"
#include "../tools/exact_advance.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#define MAX_DEPTH 4
typedef struct {
  const char *model;
  int prgm_switch;
  const char *clear;
  unsigned hold, gap;
  int register_address;   /* holds steps 1-7, step 1 in the low byte */
  int depth;
} model_t;
static const model_t models[] = {
  {"67", 1, "31 44", 2000, 20000, 47, 4},
  {"97", 2, "16 -54", 2000, 20000, 47, 4},
  {"19c", 1, "16 22", 32, 2250, 45, 3},
  {"29c", 1, "14 32", 32, 1750, 45, 3},
};

typedef struct { char shown[64]; int keys; } entry;
static entry table[4][256];

static void key(np_app *a, const model_t *m, int code) {
  sim_key(a->sim, code, true); sim_advance(a->sim, m->hold);
  /* Keep the firmware settle time, skipping only proven idle periods. */
  sim_key(a->sim, code, false); np_exact_advance(a, m->gap);
}
static void clear(np_app *a, const model_t *m) {
  for (const char *p = m->clear; *p;) {
    while (*p == ' ') p++;
    if (!*p) break;
    key(a, m, atoi(p));
    p += strcspn(p, " ");
  }
}
/* "001      21 11" -> step 1, codes "21 11" */
static int shown(np_app *a, char *codes, size_t size) {
  const char *t = np_display_text(a);
  while (*t == ' ') t++;
  int step = atoi(t);
  t += strspn(t, "0123456789");
  while (*t == ' ') t++;
  snprintf(codes, size, "%s", t);
  size_t n = strlen(codes);
  while (n && codes[n - 1] == ' ') codes[--n] = 0;
  /* The 97 shows "16-55": a '-' after a digit starts the next code. */
  char spaced[64]; size_t o = 0;
  for (const char *r = codes; *r && o + 2 < sizeof spaced; r++) {
    if (*r == '-' && r > codes && r[-1] != ' ') spaced[o++] = ' ';
    spaced[o++] = *r;
  }
  spaced[o] = 0;
  snprintf(codes, size, "%s", spaced);
  /* collapse runs of spaces */
  char *w = codes;
  for (char *r = codes; *r; r++)
    if (!(*r == ' ' && w > codes && w[-1] == ' ')) *w++ = *r;
  *w = 0;
  return step;
}

static int all_keys[64], key_count;

static void explore(np_app *a, int m, const int *seq, int depth) {
  for (int k = 0; k < key_count; k++) {
    int next[MAX_DEPTH];
    if (depth) memcpy(next, seq, sizeof next[0] * (size_t)depth);
    next[depth] = all_keys[k];
    clear(a, &models[m]);
    for (int i = 0; i <= depth; i++) key(a, &models[m], next[i]);
    char codes[64];
    int step = shown(a, codes, sizeof codes);
    if (step == 1) {
      uint64_t reg = 0;
      sim_read_ram(a->sim, models[m].register_address, &reg);
      unsigned byte = (unsigned)(reg & 0xff);
      entry *e = &table[m][byte];
      /* The display shows the canonical keycodes; keep the shortest way in. */
      if (!e->shown[0] || depth + 1 < e->keys) {
        if (e->shown[0] && strcmp(e->shown, codes))
          fprintf(stderr, "HP-%s byte %02x shown as both \"%s\" and \"%s\"\n", models[m].model, byte, e->shown, codes);
        snprintf(e->shown, sizeof e->shown, "%s", codes);
        e->keys = depth + 1;
      }
    } else if (step == 0 && depth + 1 < models[m].depth) {
      explore(a, m, next, depth + 1);
    }
  }
}

static bool sweep_model(int m, const char *path) {
  np_app *a = np_open(path);
  if (!a || strcmp(a->kml->model, models[m].model)) {
    fprintf(stderr, "cannot open the HP-%s\n", models[m].model);
    if (a) np_close(a);
    return false;
  }
  sim_advance(a->sim, 300000);
  key_count = 0;
  for (unsigned i = 0; i < KML_MAX_BUTTON; i++)
    if (a->kml->button[i] && key_count < 64) all_keys[key_count++] = a->kml->button[i]->user_keycode;
  sim_set_switch(a->sim, (uint8_t)models[m].prgm_switch, 0);
  sim_advance(a->sim, 80000);
  explore(a, m, NULL, 0);
  np_close(a);
  return true;
}

static void print_table(int first) {
  const char *left = models[first].model, *right = models[first + 1].model;
  printf("# byte\t%s keycodes\t%s keycodes   (tests/hp6797_keycodes.c: keyed on each ROM, joined on the stored byte)\n",
         left, right);
  int both = 0, only_left = 0, only_right = 0;
  for (int b = 0; b < 256; b++) {
    const char *left_codes = table[first][b].shown, *right_codes = table[first + 1][b].shown;
    if (!*left_codes && !*right_codes) continue;
    printf("%02x\t%s\t%s\n", b, *left_codes ? left_codes : "-", *right_codes ? right_codes : "-");
    if (*left_codes && *right_codes) both++; else if (*left_codes) only_left++; else only_right++;
  }
  fprintf(stderr, "%d instructions on both, %d only on the %s, %d only on the %s\n", both, only_left, left, only_right, right);
}

int main(int argc, char **argv) {
  int first = 0;
  if (argc == 3) {
    if (!sweep_model(0, argv[1]) || !sweep_model(1, argv[2]))
      return 1;
  } else if (argc == 4 && !strcmp(argv[1], "--model")) {
    size_t m = 0;
    while (m < sizeof models / sizeof models[0] && strcmp(argv[2], models[m].model)) m++;
    if (m == sizeof models / sizeof models[0]) {
      fprintf(stderr, "unknown model: %s\n", argv[2]);
      return 2;
    }
    first = (int)(m / 2) * 2;
    if (!sweep_model((int)m, argv[3]))
      return 1;
  } else {
    fprintf(stderr, "usage: %s <67.kml> <97.kml> | --model 67|97|19c|29c <model.kml>\n", argv[0]);
    return 2;
  }
  print_table(first);
  return 0;
}
