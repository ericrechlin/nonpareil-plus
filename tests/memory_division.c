/* SPDX-License-Identifier: GPL-2.0-or-later */
/* The memory line of Stack and Registers against the calculator's own MEM key
   (the HP-41 has none: PRGM shows REG nn), from an empty program to a full one,
   and the listed registers against the same number.
   usage: np-memory-division-test FACEPLATES [MODEL-OR-FIRMWARE] */
#include "user_registers.h"
#include "firmware.h"
#include <ctype.h>
#include <stdlib.h>
#include <string.h>

static int failures;
static const char *current;
static void fail(int lines, const char *what, const char *mem, const char *line) {
  printf("FAIL %s, %d lines: %s; MEM [%s], line [%s]\n", current, lines, what, mem, line);
  failures++;
}
static void press(np_app *a, int code, char held[64]) {
  sim_key(a->sim, code, true);
  sim_advance(a->sim, 12000);
  if (held)
    snprintf(held, 64, "%s", np_display_text(a));
  sim_key(a->sim, code, false);
  sim_advance(a->sim, 60000);
}
static void keys(np_app *a, const int *k) {
  for (; *k; k++)
    press(a, *k, NULL);
}
/* The memory line, the number of listed R registers, and those without a value. */
static void panel(np_app *a, char line[200], unsigned *listed, unsigned *unavailable) {
  char *report = np_register_fields(a);
  *line = 0;
  *listed = *unavailable = 0;
  for (char *p = report; p && *p;) {
    char *end = strchr(p, '\n');
    if (end)
      *end = 0;
    if (!strncmp(p, "N\t\tMemory: ", 11))
      snprintf(line, 200, "%s", p + 3);
    if (!strncmp(p, "R\tR", 3) && (isxdigit((unsigned char)p[3]) || p[3] == '.'))
      ++*listed;
    if (*p == 'R' && strstr(p, "Unavailable"))
      ++*unavailable;
    p = end ? end + 1 : NULL;
  }
  free(report);
}

typedef struct {
  const char *id, *firmware;
  int run_switch, program[3], mem[3], step, fullest;
  bool highest;  /* MEM names the highest register, .9; the others count them */
  bool from_top; /* leaving program mode goes back to line 00 */
} stepped;
static const stepped models[] = {
  {"10c", NULL, 0, {43}, {42, 43}, 37, 79, false, true},
  {"11c", NULL, 0, {43, 31}, {43, 45}, 37, 203, true, false},
  {"12c", NULL, 0, {42, 31}, {43, 19}, 37, 99, false, true},
  {"12c", "12c-improved", 0, {42, 31}, {43, 19}, 37, 99, false, true},
  {"16c", NULL, 0, {43, 31}, {42, 47}, 37, 203, false, false},
  {"16c", "16c-extended", 0, {43, 31}, {42, 47}, 37, 203, false, false},
  {"16c", "16c-plus", 0, {43, 31}, {42, 47}, 37, 203, false, false},
  {"34c", NULL, 1, {0}, {15, 31}, 62, 210, true, false},
  {"38e", NULL, 0, {25, 41}, {25, 51}, 62, 99, false, true},
  {"38c", NULL, 0, {25, 41}, {25, 51}, 62, 99, false, true},
};
static void program_mode(np_app *a, const stepped *m, bool on) {
  if (m->run_switch) {
    sim_set_switch(a->sim, 1, !on);
    sim_advance(a->sim, 60000);
  } else
    keys(a, m->program);
}
/* MEM shows two numbers: program lines and registers. */
static void compare(np_app *a, const stepped *m, int lines) {
  char mem[64], line[200], what[120];
  unsigned listed, unavailable, registers = 999, steps = 999, spare = 999;
  int end = 0;
  press(a, m->mem[0], NULL);
  press(a, m->mem[1], mem);
  panel(a, line, &listed, &unavailable);
  if (m->from_top) /* its unused steps cannot be told from GTO 00: no free ones in the line */
    sscanf(line, "Memory: %u register%*[s,] %u program steps%n", &registers, &steps, &end);
  else
    sscanf(line, "Memory: %u register%*[s,] %u program steps, %u free%n", &registers, &steps, &spare, &end);
  printf("%s, %d lines: MEM [%s], line [%s], %u listed\n", current, lines, mem, line, listed);
  if (!end || line[end])
    fail(lines, "other words", mem, line);
  if (registers != listed)
    fail(lines, "the line and the list differ", mem, line);
  if (unavailable)
    fail(lines, "a register that is gone is listed", mem, line);
  if ((unsigned)lines > steps)
    fail(lines, "more lines than steps", mem, line);
  /* the calculator's own two numbers, in the order it shows them */
  unsigned number[4] = {0}, count = 0;
  bool dot[4] = {false};
  for (const char *p = mem; *p && count < 4;) {
    if (isdigit((unsigned char)*p)) {
      dot[count] = p > mem && p[-1] == '.';
      number[count++] = (unsigned)strtoul(p, (char **)&p, 10);
    } else
      p++;
  }
  if (count == 1 && m->highest && !registers)
    count = 2; /* no register left: none is named */
  else if (count == 2 && m->highest)
    number[1] += dot[1] ? 11 : 1;
  if (count < 2) {
    fail(lines, "MEM did not show two numbers", mem, line);
    return;
  }
  unsigned own = number[1];
  if (own != registers) {
    snprintf(what, sizeof what, "the calculator has %u registers", own);
    fail(lines, what, mem, line);
  }
  if (number[0] != (m->from_top ? steps : spare)) {
    snprintf(what, sizeof what, "the calculator says %u lines", number[0]);
    fail(lines, what, mem, line);
  }
  if (!m->from_top && steps - spare != (unsigned)lines)
    fail(lines, "the used steps are not the lines keyed in", mem, line);
}
static np_app *open_model(const char *root, const char *id, const char *firmware) {
  char path[1024];
  snprintf(path, sizeof path, "%s/%s-adaptive/%s.kml", root, id, id);
  np_app *a = np_open(path);
  current = firmware ? firmware : id;
  if (!a || (firmware && !np_firmware_select(a, firmware))) {
    printf("FAIL %s does not open\n", current);
    failures++;
    return NULL;
  }
  sim_advance(a->sim, 2000000); /* a key during the start is not taken */
  return a;
}
static void stepped_model(const char *root, const stepped *m) {
  np_app *a = open_model(root, m->id, m->firmware);
  if (!a)
    return;
  if (m->id[0] == '1')
    keys(a, (int[]){41, 35, 0});
  if (m->run_switch)
    program_mode(a, m, false);
  char start[64];
  snprintf(start, sizeof start, "%s", np_display_text(a));
  if (strstr(start, "rror")) /* the Pr Error of a new one: any key ends it, and does nothing else */
    press(a, m->mem[0], NULL);
  printf("%s starts with [%s], then [%s]\n", current, start, np_display_text(a));
  compare(a, m, 0);
  for (int lines = 1; lines <= m->fullest; lines++) {
    bool look = lines < 12 || lines % 7 < 3 || lines > m->fullest - 3;
    if (m->from_top && !look)
      continue;
    program_mode(a, m, true);
    for (int i = m->from_top ? 0 : lines - 1; i < lines; i++)
      press(a, m->step, NULL);
    program_mode(a, m, false);
    if (look)
      compare(a, m, lines);
    if (lines == 100 && (!strcmp(m->id, "11c") || !strcmp(m->id, "16c"))) {
      /* another current line moves nothing */
      keys(a, (int[]){22, 48, 47, 47, 28, 0}); /* GTO .005 */
      compare(a, m, lines);
      keys(a, (int[]){22, 48, 37, 47, 47, 0}); /* GTO .100 */
    }
  }
  if (!m->from_top) {
    /* deleted from the end, the steps become free, and registers again */
    for (int lines = m->fullest - 1; lines > m->fullest - 17; lines--) {
      program_mode(a, m, true);
      keys(a, m->run_switch ? (int[]){25, 22, 0} : (int[]){35, 0});
      program_mode(a, m, false);
      compare(a, m, lines);
    }
  }
  np_close(a);
}

/* The 15C's MEM: the highest register, the free ones, those with program steps. */
static void compare_15c(np_app *a, const char *what) {
  char mem[64], line[200];
  unsigned listed, unavailable, highest = 999, open = 999, program = 999;
  press(a, 43, NULL);
  press(a, 45, mem);
  panel(a, line, &listed, &unavailable);
  unsigned registers = 999, spare = 999, steps = 999;
  sscanf(line, "Memory: %u registers", &registers);
  for (const char *p = line; *p; p++)
    if (*p == ' ' && isdigit((unsigned char)p[1])) {
      unsigned n;
      int end = 0;
      if (sscanf(p, " %u free%n", &n, &end) == 1 && end && !p[end])
        spare = n;
      end = 0;
      if (sscanf(p, " %u for program steps%n", &n, &end) == 1 && end)
        steps = n;
    }
  printf("%s, %s: MEM [%s], line [%s], %u listed\n", current, what, mem, line, listed);
  sscanf(mem, "%2u%3u %u", &highest, &open, &program); /* no space before three digits */
  if (registers != listed || registers != highest + 1 || spare != open || steps != program)
    fail(0, what, mem, line);
}
static void model_15c(const char *root, const char *firmware) {
  np_app *a = open_model(root, "15c", firmware);
  if (!a)
    return;
  keys(a, (int[]){41, 35, 0});
  compare_15c(a, "as delivered");
  keys(a, (int[]){43, 27, 18, 0}); /* SF 8 */
  compare_15c(a, "complex numbers");
  keys(a, (int[]){43, 28, 18, 0}); /* CF 8 */
  keys(a, (int[]){39, 36, 39, 42, 23, 11, 0}); /* DIM A 3 by 3 */
  compare_15c(a, "a matrix");
  keys(a, (int[]){43, 31, 0});
  for (int i = 0; i < 30; i++)
    press(a, 37, NULL);
  keys(a, (int[]){43, 31, 0});
  compare_15c(a, "30 program lines");
  keys(a, (int[]){37, 42, 23, 24, 0}); /* 1 DIM (i) */
  compare_15c(a, "the fewest registers");
  np_close(a);
  if (!(a = open_model(root, "15c", firmware)))
    return;
  keys(a, (int[]){41, 35, 29, 28, 42, 23, 24, 0}); /* 65 DIM (i) */
  compare_15c(a, "65 DIM (i)");
  np_close(a);
}

/* The HP-41: SIZE sets the registers, and PRGM shows the free ones. A key held
   for half a second (3000 steps) is cancelled there: NULL. */
static void tap_41(np_app *a, int code) {
  sim_key(a->sim, code, true);
  sim_advance(a->sim, 1000);
  sim_key(a->sim, code, false);
  sim_advance(a->sim, 5000);
}
static void type(np_app *a, const char *text) {
  for (; *text; text++) {
    np_key(a, *text, true);
    sim_advance(a->sim, 1000);
    np_key(a, *text, false);
    sim_advance(a->sim, 5000);
  }
}
static void compare_41(np_app *a, unsigned size) {
  char line[200], shown[64];
  unsigned listed, unavailable, registers = 999, spare = 999, used = 999, own = 998;
  tap_41(a, 3);
  snprintf(shown, sizeof shown, "%s", np_display_text(a));
  tap_41(a, 3);
  panel(a, line, &listed, &unavailable);
  sscanf(line, "Memory: %u registers, %u for programs and key assignments, %u free", &registers, &used, &spare);
  const char *reg = strstr(shown, "REG ");
  if (reg)
    own = (unsigned)strtoul(reg + 4, NULL, 10);
  printf("%s, SIZE %03u: PRGM [%s], line [%s], %u listed\n", current, size, shown, line, listed);
  if (registers != size || listed != size || spare != own)
    fail(0, "SIZE and REG", shown, line);
}
static void model_41(const char *root, const char *id, const unsigned sizes[3]) {
  char path[1024];
  snprintf(path, sizeof path, "%s/%s-adaptive/%s.kml", root, id, id);
  np_app *a = np_open_for_keyboard(path);
  current = id;
  if (!a || !np_set_speed(a, 1)) {
    fail(0, "does not open", "", "");
    return;
  }
  sim_advance(a->sim, 200000);
  tap_41(a, 44); /* MEMORY LOST */
  for (int i = 0; i < 3; i++) {
    char digits[8];
    snprintf(digits, sizeof digits, "%03u", sizes[i]);
    tap_41(a, 32);
    tap_41(a, 4);
    type(a, "SIZE");
    tap_41(a, 4);
    sim_advance(a->sim, 200000);
    type(a, digits);
    sim_advance(a->sim, 400000);
    compare_41(a, sizes[i]);
  }
  np_close(a);
}

int main(int argc, char **argv) {
  if (argc < 2)
    return 2;
  setvbuf(stdout, NULL, _IOLBF, BUFSIZ);
  const char *only = argc > 2 ? argv[2] : NULL;
  int ran = 0;
#define WANTED(name) ((!only || !strcmp(only, name)) && ++ran)
  for (size_t i = 0; i < sizeof models / sizeof models[0]; i++)
    if (WANTED(models[i].firmware ? models[i].firmware : models[i].id))
      stepped_model(argv[1], &models[i]);
  if (WANTED("15c"))
    model_15c(argv[1], NULL);
  if (WANTED("15c-ce"))
    model_15c(argv[1], "15c-ce");
  if (WANTED("15c-192"))
    model_15c(argv[1], "15c-192");
  if (WANTED("41c"))
    model_41(argv[1], "41c", (unsigned[]){0, 17, 60});
  if (WANTED("41cv"))
    model_41(argv[1], "41cv", (unsigned[]){0, 100, 300});
  if (WANTED("41cx"))
    model_41(argv[1], "41cx", (unsigned[]){0, 100, 300});
  /* memory that does not move has no line */
  static const char *const fixed[] = {"25", "25c", "29c", "31e", "32e", "33c", "33e", "37e", "55", "65", "67", "97"};
  for (size_t i = 0; i < sizeof fixed / sizeof fixed[0]; i++)
    if (WANTED(fixed[i])) {
      np_app *a = open_model(argv[1], fixed[i], NULL);
      char line[200];
      unsigned listed, unavailable;
      if (!a)
        continue;
      panel(a, line, &listed, &unavailable);
      if (*line)
        fail(0, "a line without a division that moves", "", line);
      np_close(a);
    }
  if (!ran)
    printf("FAIL nothing to run\n"), failures++;
  printf("memory-division: %d models, %d failures\n", ran, failures);
  return failures != 0;
}
