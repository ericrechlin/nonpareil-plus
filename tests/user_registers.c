/* SPDX-License-Identifier: GPL-2.0-or-later */
#include "user_registers.h"
#include "firmware.h"
#include "memory_edit.h"
#include "keymap.h"
#include "power_switch.h"
#include <stdlib.h>
#include <string.h>

static int failures;
static void check(np_app *a, bool ok, const char *what) {
  if (!ok) {
    fprintf(stderr, "%s: %s\n", a->kml->model, what);
    failures++;
  }
}
static void key(np_app *a, int code) {
  sim_key(a->sim, code, true);
  sim_advance(a->sim, 4000);
  sim_key(a->sim, code, false);
  sim_advance(a->sim, 60000);
}
static void keys(np_app *a, const int *seq) {
  for (; *seq; seq++)
    key(a, *seq);
}
static void shown(np_app *a, char out[64]) {
  const char *p = np_display_text(a);
  while (*p == ' ')
    p++;
  snprintf(out, 64, "%s", p);
  size_t n = strlen(out);
  while (n && out[n - 1] == ' ')
    out[--n] = 0;
}
/* The text after label on its line of the report, or NULL. A named register
 * may carry its number, "Σx (R3)", which number receives. */
static const char *row_of(const char *report, const char *label, char number[8]) {
  size_t n = strlen(label);
  if (number)
    number[0] = 0;
  for (const char *p = report; p && *p; p = strchr(p, '\n'), p = p ? p + 1 : NULL) {
    if (strncmp(p, label, n) || (p[n] != ' ' && p[n] != '\n'))
      continue;
    const char *q = p + n;
    if (!strncmp(q, " (R", 3)) {
      const char *end = strchr(q, ')');
      if (number)
        snprintf(number, 8, "%.*s", (int)(end - q - 2), q + 2);
      q = end + 1;
    }
    while (*q == ' ')
      q++;
    return q;
  }
  return NULL;
}
static void expect(np_app *a, const char *report, const char *label, const char *expected) {
  const char *p = row_of(report, label, NULL);
  size_t n = strlen(expected);
  if (!p || strncmp(p, expected, n) || p[n] != '\n') {
    char field[196];
    snprintf(field, sizeof field, "%s: expected %s", label, expected);
    check(a, false, field);
  }
}

typedef struct {
  const char *model, *suffix, *reg, *flag;
  int setup[12], stack[7], recall[5];
} scenario;
/* setup keys store 7 and set flag 1 (flag 2 on the 65). stack keys are
 * 1, 2, 3, 4, ENTER, +, roll down. A complete roll is an independent LCD
 * reference for each row, including its precision and radix. */
static const scenario cases[] = {
    {"35", ".", NULL, NULL, {0}, {72, 73, 74, 62, 41, 61, 33}},
    {"25", ".00", "R1", NULL, {42, 23, 62}, {62, 63, 64, 52, 31, 51, 22}, {24, 62}},
    {"65", ".00", "R1", "Flag 2", {52, 33, 72, 31, 71}, {72, 73, 74, 62, 41, 61, 0}, {34, 72}},
    {"67", ".00", "R1", "Flag 1", {52, 33, 72, 35, 51, 72}, {72, 73, 74, 62, 41, 61, 0}, {34, 72}},
    {"97",
     ".00",
     "R1",
     "Flag 1",
     {-32, 35, -52, 16, 21, -52},
     {-52, -53, -54, -42, -21, -55, -31},
     {36, -52}},
    {"95c", ".00", "R.1", NULL, {55, 36, 35, 66, 56}, {56, 57, 58, 46, 21, 59, 12}, {45, 66, 56}},
    {"11c",
     ".0000",
     "R.1",
     "Flag 1",
     {41, 35, 17, 44, 48, 37, 43, 27, 37},
     {37, 38, 39, 27, 36, 40, 33},
     {45, 48, 37}},
    {"15c",
     ".0000",
     "R.1",
     "Flag 1",
     {41, 35, 17, 44, 48, 37, 43, 27, 37},
     {37, 38, 39, 27, 36, 40, 33},
     {45, 48, 37}},
    {"16c",
     " h",
     "R1",
     "Flag 1",
     {41, 35, 17, 44, 37, 43, 27, 37},
     {37, 38, 39, 27, 36, 40, 33},
     {45, 37}},
    {"41cv",
     ".0000",
     "R01",
     "Flag 01",
     {44, 52, 33, 82, 72, 31, 52, 82, 72},
     {72, 73, 74, 62, 41, 61, 22},
     {34, 82, 72}}};
static void run(np_app *a, const scenario *c) {
  keys(a, c->setup);
  const int *k = c->stack;
  key(a, k[1]);
  key(a, k[4]);
  key(a, k[2]);
  key(a, k[5]); /* 2 ENTER 3 + */
  for (int i = 0; i < 4; i++) {
    key(a, k[i]);
    if (i < 3)
      key(a, k[4]);
  }
  char lcd[64], expected[64];
  shown(a, lcd);
  uint64_t cycles = sim_get_cycle_count(a->sim);
  bool running = sim_running(a->sim);
  char *report = np_user_registers(a);
  check(a, sim_get_cycle_count(a->sim) == cycles && sim_running(a->sim) == running,
        "read-only snapshot");
  if (!report) {
    check(a, false, "missing report");
    return;
  }
  check(a, !strncmp(report, "T ", 2), "T is the first stack field");
  if (strcmp(c->model, "41cv"))
    check(a, !strstr(report, "\nAlpha "), "Alpha is absent on other models");
  if (!strcmp(c->model, "41cv")) {
    uint64_t flags = 0;
    sim_read_ram(a->sim, 14, &flags);
    for (int i = 0; i < 56; i++) {
      char label[16];
      snprintf(label, sizeof label, "Flag %02d", i);
      expect(a, report, label, flags & (UINT64_C(1) << (55-i)) ? "Set" : "Clear");
    }
  }
  expect(a, report, "X", lcd);
  const char *levels[] = {"Y", "Z", "T"};
  for (int i = 0; i < 3; i++) {
    snprintf(expected, sizeof expected, "%d%s", 3 - i, c->suffix);
    expect(a, report, levels[i], expected);
    if (k[6]) {
      key(a, k[6]);
      shown(a, lcd);
      expect(a, report, levels[i], lcd);
    }
  }
  snprintf(expected, sizeof expected, "3%s", c->suffix);
  expect(a, report, "Last X", c->reg ? expected : "Unavailable on this model");
  if (c->reg) {
    keys(a, c->recall);
    shown(a, lcd);
    snprintf(expected, sizeof expected, "7%s", c->suffix);
    check(a, !strcmp(lcd, expected), "ROM recalled stored 7");
    expect(a, report, c->reg, lcd);
  } else
    /* The HP-35's one storage register, M, is all it has besides the stack. */
    check(a, strstr(report, "User registers") && row_of(report, "M", NULL) && !row_of(report, "R0", NULL),
          "stack and the memory M");
  if (c->flag)
    expect(a, report, c->flag, "Set");
  else
    check(a, !strstr(report, "Flag"), "no user flags");
  /* The HP-67/97 secondary registers are RS0 to RS9 in the numbered list, as in their handbooks. */
  if (!strcmp(c->model, "67") || !strcmp(c->model, "97")) {
    check(a, !strstr(report, "Secondary"), "no register is called Secondary");
    for (int i = 0; i < 10; i++) {
      char label[8];
      snprintf(label, sizeof label, "RS%d", i);
      check(a, row_of(report, label, NULL) != NULL, label);
    }
  }
  free(report);
}
/* Exercise changes in storage allocation through the same keys a user presses. */
static void host_text(np_app *a, const char *s) {
  for (; *s; s++) {
    np_key(a, *s, true);
    sim_advance(a->sim, 4000);
    np_key(a, *s, false);
    sim_advance(a->sim, 60000);
  }
}
static void alpha_field(np_app *a) {
  char *before = np_register_fields(a);
  check(a, before && strstr(before, "S\tAlpha\t\n"), "empty Alpha row");
  free(before);
  check(a, np_mem_alpha_write(a, "12345678901234567890 \x1d^~") == NP_MEM_OK,
        "fill all 24 Alpha positions");
  uint64_t prior[4], next;
  for (int i = 0; i < 4; i++)
    sim_read_ram(a->sim, 5 + i, &prior[i]);
  uint64_t cycles = sim_get_cycle_count(a->sim);
  const char expected[] = "12345678901234567890 ≠↑Σ";
  char *fields = np_register_fields(a), *copy = np_register_clipboard(a);
  char *mask = np_register_writable(a);
  char *last = fields ? strstr(fields, "S\tLast X\t") : NULL;
  char row[96];
  snprintf(row, sizeof row, "\nS\tAlpha\t%s\n", expected);
  check(a, last && !strncmp(strchr(last, '\n'), row, strlen(row)),
        "full Alpha immediately after Last X");
  check(a, copy && strstr(copy, expected), "copy includes all Alpha characters");
  check(a, mask && strlen(mask) > 5 && mask[5] == '0', "Alpha is read-only");
  check(a, sim_get_cycle_count(a->sim) == cycles, "Alpha reads do not execute the CPU");
  for (int i = 0; i < 4; i++)
    check(a, sim_read_ram(a->sim, 5 + i, &next) && prior[i] == next, "Alpha RAM preserved");
  free(fields);
  free(copy);
  free(mask);
}
static void storage_modes(np_app *a, const char *id) {
  char *report = NULL;
  if (!strcmp(id, "25")) {
    keys(a, (int[]){63, 31, 72, 71, 0}); /* 2 ENTER 0 / */
    check(a, strstr(np_display_text(a), "Error") != NULL, "ROM error display");
    report = np_user_registers(a);
    expect(a, report, "X", "0.00");
  } else if (!strcmp(id, "41cv")) {
    alpha_field(a);
    /* SF 09, SF 10, CF 01 cross a grid-row boundary and update a
       previously set flag. The UI receives one cell per flag. */
    keys(a, (int[]){31, 52, 82, 54, 31, 52, 72, 82, 31, 53, 82, 72, 0});
    report = np_register_fields(a);
    check(a, strstr(report, "F\t09\t1\nF\t10\t1\n") &&
             strstr(report, "F\t01\t0\n"), "flag cell order and state after SF/CF");
    free(report);
    key(a, 32);
    key(a, 4);
    host_text(a, "size");
    key(a, 4);
    host_text(a, "010");
    report = np_user_registers(a);
    expect(a, report, "R09", "0.0000");
    check(a, !strstr(report, "R10 "), "SIZE 010 hides R10 and above");
    free(report);
    keys(a, (int[]){44, 72, 41, 73, 61, 3, 0}); /* 1 ENTER 2 +, PRGM */
    report = np_user_registers(a);
    expect(a, report, "X", "3.0000");
  } else if (!strcmp(id, "15c")) {
    keys(a, (int[]){43, 35, 37, 38, 42, 23, 24, 0}); /* 12 DIM (i) */
    report = np_user_registers(a);
    expect(a, report, "R.2", "0.0000");
    check(a, !strstr(report, "R.3 "), "DIM bounds the data registers");
    free(report);
    keys(a, (int[]){17, 44, 48, 37, 45, 48, 37, 43, 31, 0}); /* 7 STO .1, RCL .1, PRGM */
    report = np_user_registers(a);
    expect(a, report, "R.1", "7.0000");
    expect(a, report, "X", "7.0000");
    free(report);
    /* Stock 15C: DIM 65 fills the pool through address FF. Use I to
       store in the final logical register and compare it to RCL (i). */
    keys(a, (int[]){43, 31, 43, 35, 29, 28, 42, 23, 24, 44, 25, 17, 44, 24, 47, 45, 24, 0});
    char lcd[64];
    shown(a, lcd);
    check(a, !strcmp(lcd, "7.0000"), "indirect recall at maximum DIM");
    report = np_user_registers(a);
    expect(a, report, "R65", lcd);
    check(a, !strstr(report, "R66 "), "maximum DIM stops at R65");
  } else if (!strcmp(id, "16c")) {
    keys(a, (int[]){24, 38, 47, 42, 44, 23, 11, 12, 13, 14, 15, 44, 38, 47, 45, 38, 0});
    /* WSIZE 20, ABCDE STO 2 crosses a physical word; RCL 2. */
    char lcd[64];
    shown(a, lcd);
    check(a, !strcmp(lcd, "AbCdE h"), "20-bit cross-word recall");
    report = np_user_registers(a);
    expect(a, report, "R2", lcd);
    free(report);
    check(a, np_firmware_select(a, "16c-plus"), "select 128-bit firmware");
    keys(a, (int[]){41, 35, 24, 37, 38, 18, 42, 44, 23, 0}); /* WSIZE 128 */
    keys(a, (
                int[]){11, 12, 13, 14, 15, 16, 37, 38, 39, 27, 28, 29, 17, 18,
                       19, 47, 16, 15, 14, 13, 12, 11, 19, 18, 17, 29, 28, 27,
                       39, 38, 37, 47, 44, 37, 36, 42, 36, 38, 0}); /* STO 1, ENTER, WINDOW 2 */
    shown(a, lcd);
    report = np_user_registers(a);
    check(a, !strcmp(lcd, "34567890.h."), "ROM window 2");
    expect(a, report, "Y", lcd);
    expect(a, report, "R1", "AbCdEF1234567890FEdCbA9876543210 h");
  }
  free(report);
}
/* Enter distinct values through the financial keys, then recall each from
   the ROM. The 38C has a different RAM layout from the 38E. */
/* The HP-10 panel (Owner's Handbook pp. 25 and 27-31): the display, the memory M,
 * the accumulator and the automatic decimal mode. */
static void hp10_panel(const char *root) {
  char path[1024];
  snprintf(path, sizeof path, "%s/10-adaptive/10.kml", root);
  np_app *a = np_open(path);
  if (!a) { failures++; return; }
  sim_advance(a->sim, 200000);
  char *r = np_user_registers(a);
  check(a, r && strstr(r, "Auto decimal OFF") && !strstr(r, "no RPN stack"), "HP-10 starts with automatic decimal off");
  expect(a, r, "M", "0.");
  expect(a, r, "Accumulator", "0.");
  free(r);
  /* 5 M+ puts 5 in the memory; 7 + 12 + builds 19 in the accumulator. */
  keys(a, (int[]){42, 12, 31, 54, 51, 52, 54, 0});
  r = np_user_registers(a);
  expect(a, r, "M", "5.");
  expect(a, r, "Accumulator", "19.");
  expect(a, r, "Display", "19.00");
  check(a, strstr(r, "Auto decimal OFF") != NULL, "the mode is still off");
  free(r);
  /* A subtotal leaves the accumulator; the total clears it; the memory stays. */
  keys(a, (int[]){21, 25, 0});
  r = np_user_registers(a);
  expect(a, r, "Accumulator", "19.");
  free(r);
  key(a, 34);
  r = np_user_registers(a);
  expect(a, r, "Accumulator", "0.");
  expect(a, r, "M", "5.");
  free(r);
  /* G . selects the mode; G and a digit (here 2) leaves it. */
  keys(a, (int[]){21, 62, 0});
  r = np_user_registers(a);
  check(a, strstr(r, "Auto decimal ON") != NULL, "G . turns the mode on");
  free(r);
  keys(a, (int[]){21, 52, 0});
  r = np_user_registers(a);
  check(a, strstr(r, "Auto decimal OFF") != NULL, "G 2 turns the mode off");
  free(r);
  /* Clear Memory (G MR) clears only M; Clear (G C) clears everything, including
   * M, but keeps the display format and so the mode (Handbook p. 25 clears with
   * G C and then keeps its two decimals). */
  keys(a, (int[]){21, 14, 0});
  r = np_user_registers(a);
  expect(a, r, "M", "0.");
  free(r);
  keys(a, (int[]){42, 12, 21, 62, 0});
  r = np_user_registers(a);
  expect(a, r, "M", "5.");
  free(r);
  keys(a, (int[]){21, 15, 0});
  r = np_user_registers(a);
  check(a, strstr(r, "Auto decimal ON") != NULL, "G C keeps the mode");
  expect(a, r, "M", "0.");
  free(r);
  /* Set writes M and the accumulator: MR and a subtotal show them. */
  char why[256], lcd[64];
  check(a, np_register_set(a, 'S', "M", "12.5", why, sizeof why), why);
  key(a, 14);
  shown(a, lcd);
  check(a, !strcmp(lcd, "12.5"), "MR shows the value Set wrote");
  check(a, np_register_set(a, 'S', "Accumulator", "40", why, sizeof why), why);
  key(a, 25);
  shown(a, lcd);
  check(a, !strcmp(lcd, "40.00"), "S shows the accumulator Set wrote");
  /* The fields report names the same rows and does not offer the mode as a number. */
  char *f = np_register_fields(a);
  check(a, f && strstr(f, "S\tM\t") && strstr(f, "S\tAccumulator\t") && strstr(f, "S\tAuto decimal\tON"), "HP-10 fields");
  free(f);
  np_close(a);
}
static void financial_keys(const char *root, const char *id) {
  char path[1024], lcd[64];
  snprintf(path, sizeof path, "%s/%s-adaptive/%s.kml", root, id, id);
  np_app *a = np_open(path);
  if (!a) { failures++; return; }
  sim_advance(a->sim, 200000);
  bool voyager = !strcmp(id, "12c");
  if (voyager) keys(a, (int[]){41, 35, 0});
  else key(a, 34);
  const int digits[] = {62, 63, 64, 52, 53};
  const int voyager_digits[] = {37, 38, 39, 27, 28};
  const char *names[] = {"n", "i", "PV", "PMT", "FV"};
  for (int i = 0; i < 5; i++) {
    key(a, voyager ? voyager_digits[i] : digits[i]);
    key(a, 11+i);
  }
  char *report = np_user_registers(a);
  for (int i = 0; i < 5; i++) {
    key(a, voyager ? 45 : 22);
    key(a, 11+i);
    shown(a, lcd);
    check(a, lcd[0] == '1'+i, "financial recall on LCD");
    expect(a, report, names[i], lcd);
  }
  const char *named = strstr(report, "\nFV ");
  const char *r0 = strstr(report, "\nR0 ");
  check(a, named && r0 && named < r0, "financial registers precede R0");
  free(report);
  np_close(a);
}
/* Two (y,x) samples, (3,2) and (7,4), distinguish all six sums,
   including the sample count, on each of the firmware register layouts. */
/* The calculator's key with this legend, or 0. */
static int key_named(np_app *a, const char *legend) {
  const np_keymap_layout *layout = np_keymap_find(a->kml->model);
  for (unsigned i = 0; layout && i < layout->count; i++)
    if (!strcmp(layout->keys[i].legend, legend))
      return layout->keys[i].code;
  return 0;
}
/* The number after a named register is the one the
 * calculator recalls it by: RCL with that number shows the named value. */
/* Storage registers a model has but the panel left out: each register gets its
 * own number with the model's own STO, and the row must equal what the model's
 * own RCL shows. digits are the keys 0 to 9. */
static const int classic_digits[10] = {82, 72, 73, 74, 62, 63, 64, 52, 53, 54};
static const int spice_digits[10] = {72, 62, 63, 64, 52, 53, 54, 42, 43, 44};
static const int topcat_digits[10] = {-61, -52, -53, -54, -42, -43, -44, -32, -33, -34};
static void number_keys(np_app *a, const int *digits, int value) {
  char text[16];
  snprintf(text, sizeof text, "%d", value);
  for (const char *c = text; *c; c++)
    key(a, digits[*c - '0']);
}
static bool row_matches_recall(np_app *a, const char *label, int recall, int select, bool selects) {
  char lcd[64], expected[64];
  key(a, recall);
  if (selects)
    key(a, select);
  shown(a, lcd);
  char *report = np_user_registers(a);
  const char *row = row_of(report, label, NULL);
  bool ok = false;
  if (row) {
    snprintf(expected, sizeof expected, "%s", row);
    char *end = strchr(expected, '\n');
    if (end)
      *end = 0;
    ok = !strcmp(expected, lcd);
    if (!ok)
      fprintf(stderr, "%s: %s shows %s, RCL shows %s\n", a->kml->model, label, expected, lcd);
  }
  free(report);
  return ok;
}
/* The HP-92 lists its 20 general registers (R0-R9, R.0-R.9), the six statistics
 * registers Σ+ sums into (RΣ0-RΣ5, as the handbook p. 68 has them) and the 5 financial ones. Each
 * of the 26 addressable ones gets its own number with STO, and its row must equal what RCL shows. */
static void hp92_registers(const char *root) {
  static const char *const named[6] = {"n (Σ)", "Σx", "Σx²", "Σy", "Σy²", "Σxy"};
  char path[1024];
  snprintf(path, sizeof path, "%s/92-adaptive/92.kml", root);
  np_app *a = np_open(path);
  if (!a) { failures++; return; }
  int before = failures;
  sim_advance(a->sim, 200000);
  key(a, topcat_digits[0]); /* the first keys after a start can be lost */
  key(a, topcat_digits[0]);
  int dot = key_named(a, "."), sigma = key_named(a, "Σ+");
  check(a, dot && sigma, "the . and Σ+ keys");
  for (int k = 0; k < 26; k++) {
    number_keys(a, topcat_digits, 11 * (k + 1)); /* 11 to 330: no two alike */
    key(a, -31);
    if (k >= 10 && k < 20) key(a, dot);
    if (k >= 20) key(a, sigma);
    key(a, topcat_digits[k % 10]);
  }
  char *report = np_user_registers(a);
  check(a, report != NULL, "the HP-92 listing");
  check(a, report && !strstr(report, "RΣ6") && !strstr(report, "RΣ9"), "no statistics rows beyond RΣ5");
  for (int k = 0; report && k < 26; k++) {
    char label[32], lcd[64], expected[64];
    int group = k / 10, n = k % 10;
    if (group == 2)
      snprintf(label, sizeof label, "%s", named[n]);
    else
      snprintf(label, sizeof label, group == 0 ? "R%d" : "R.%d", n);
    key(a, -41); /* RCL */
    if (group == 1) key(a, dot);
    if (group == 2) key(a, sigma);
    key(a, topcat_digits[n]);
    shown(a, lcd);
    const char *row = row_of(report, label, NULL);
    check(a, row != NULL, "an HP-92 register is listed");
    if (!row)
      continue;
    snprintf(expected, sizeof expected, "%s", row);
    char *end = strchr(expected, '\n');
    if (end) *end = 0;
    if (strcmp(expected, lcd)) {
      char why[160];
      snprintf(why, sizeof why, "%s shows %s, RCL shows %s", label, expected, lcd);
      check(a, false, why);
    }
    snprintf(expected, sizeof expected, "%d.00", 11 * (k + 1));
    check(a, !strcmp(lcd, expected), "RCL gives the number stored in that register");
  }
  for (const char *fin[] = {"n", "i", "PV", "PMT", "FV"}, **f = fin; report && f < fin + 5; f++)
    check(a, row_of(report, *f, NULL) != NULL, "a financial register is listed");
  free(report);
  np_close(a);
  printf("92 registers %s\n", before == failures ? "PASS" : "FAIL");
}
static void storage_audit(const char *root) {
  static const struct {
    const char *id;
    const int *digits;
    int sto, rcl, first, count;
  } models[] = {
      {"45", classic_digits, 33, 34, 1, 9},   {"22", spice_digits, 23, 24, 0, 10},
      {"27", spice_digits, 23, 24, 0, 10},    {"31e", spice_digits, 23, 24, 0, 4},
      {"32e", spice_digits, 23, 24, 0, 9},    {"91", topcat_digits, -31, -41, 0, 10},
      {"92", topcat_digits, -31, -41, 0, 10},
  };
  for (size_t m = 0; m < sizeof models / sizeof *models; m++) {
    char path[1024], label[16];
    snprintf(path, sizeof path, "%s/%s-adaptive/%s.kml", root, models[m].id, models[m].id);
    np_app *a = np_open(path);
    if (!a) { failures++; continue; }
    int before = failures;
    sim_advance(a->sim, 200000);
    key(a, models[m].digits[0]); /* the first keys after a start can be lost */
    key(a, models[m].digits[0]);
    for (int r = models[m].first; r < models[m].first + models[m].count; r++) {
      number_keys(a, models[m].digits, 11 * (r + 1));
      key(a, models[m].sto);
      key(a, models[m].digits[r]);
    }
    for (int r = models[m].first; r < models[m].first + models[m].count; r++) {
      snprintf(label, sizeof label, "R%d", r);
      check(a, row_matches_recall(a, label, models[m].rcl, models[m].digits[r], true), "numbered register row equals RCL");
    }
    np_close(a);
    printf("%s storage registers %s\n", models[m].id, before == failures ? "PASS" : "FAIL");
  }
}
/* The one register STO and RCL work on, called M, on the models that have no
 * numbered registers; the HP-70 also has its constant K and the HP-80 has the
 * stack for its financial keys. */
static void memory_audit(const char *root) {
  static const struct {
    const char *id;
    const int *digits;
    int sto, rcl;
  } models[] = {{"35", classic_digits, 34, 35}, {"21", spice_digits, 24, 25},
                {"80", classic_digits, 33, 42}, {"70", classic_digits, 33, 0}};
  for (size_t m = 0; m < sizeof models / sizeof *models; m++) {
    char path[1024];
    snprintf(path, sizeof path, "%s/%s-adaptive/%s.kml", root, models[m].id, models[m].id);
    np_app *a = np_open(path);
    if (!a) { failures++; continue; }
    int before = failures;
    sim_advance(a->sim, 200000);
    number_keys(a, models[m].digits, 73);
    if (!strcmp(models[m].id, "70")) {
      key(a, 33); /* STO M */
      key(a, 43);
      number_keys(a, models[m].digits, 5);
      key(a, 33); /* STO K */
      key(a, 34);
      key(a, 84); /* CLx */
      check(a, row_matches_recall(a, "M", 43, 0, false), "70: M equals the M key's recall");
      check(a, row_matches_recall(a, "K", 34, 0, false), "70: K equals the K key's recall");
      char *r = np_user_registers(a);
      expect(a, r, "K", "5.00");
      free(r);
    } else {
      key(a, models[m].sto);
      key(a, !strcmp(models[m].id, "35") || !strcmp(models[m].id, "21") ? models[m].digits[0] : 44);
      check(a, row_matches_recall(a, "M", models[m].rcl, 0, false), "M equals RCL");
      if (!strcmp(models[m].id, "80")) {
        char *fields = np_register_fields(a);
        check(a, fields && !strstr(fields, "financial keys") && !strstr(fields, "\nN\t"), "80: no note about the financial keys");
        free(fields);
      }
    }
    np_close(a);
    printf("%s memory M %s\n", models[m].id, before == failures ? "PASS" : "FAIL");
  }
}
/* The HP-01's memory: shifted M stores, M recalls. */
static void hp01_memory_test(const char *root) {
  char path[1024];
  snprintf(path, sizeof path, "%s/01-adaptive/01.kml", root);
  np_app *a = np_open(path);
  if (!a) { failures++; return; }
  int before = failures;
  sim_advance(a->sim, 200000);
  static const struct { int keys[8]; const char *expected; } cases[] = {
      {{14, 12, 11, 36, 35, 0}, "123"}, {{54, 15, 7, 36, 35, 0}, "0.05"}, {{30, 14, 12, 11, 36, 35, 0}, "-123"}};
  for (size_t i = 0; i < 3; i++) {
    keys(a, cases[i].keys);
    char *r = np_user_registers(a);
    expect(a, r, "M", cases[i].expected);
    free(r);
    key(a, 57); /* C */
  }
  np_close(a);
  printf("01 memory %s\n", before == failures ? "PASS" : "FAIL");
}

static void recall_numbers(np_app *a, const char *id, const char *report) {
  static const char *const labels[] = {"n (Σ)", "Σx", "Σx²", "Σy", "Σy²", "Σxy"};
  const int amounts[] = {2, 6, 20, 10, 58, 34};
  for (int i = 0; i < 6; i++) {
    char number[8], text[64];
    if (!row_of(report, labels[i], number) || !number[0])
      continue;
    const char *n = number + 1; /* after the R */
    bool secondary = *n == 'S';
    n += secondary;
    bool sigma = !strncmp(n, "Σ", strlen("Σ")); /* the HP-92's RΣn */
    n += sigma ? strlen("Σ") : 0;
    bool hp41 = !strncmp(id, "41", 2);
    /* f P<>S: over CHS on the HP-67, over CLx on the HP-97. */
    const char *swap = !strcmp(id, "97") ? "CLx" : "CHS";
    if (secondary)
      keys(a, (int[]){key_named(a, "f"), key_named(a, swap), 0});
    key(a, key_named(a, "RCL"));
    if (sigma)
      key(a, key_named(a, "Σ+"));
    for (; *n; n++) {
      char digit[2] = {*n, 0};
      int code = key_named(a, *n == '.' ? (hp41 ? "•" : ".") : digit);
      check(a, code != 0, "a key for the register number");
      key(a, code);
    }
    shown(a, text);
    if (atof(text) != amounts[i]) {
      char why[160];
      snprintf(why, sizeof why, "RCL %s shows %s, not %s = %d", number, text, labels[i],
               amounts[i]);
      check(a, false, why);
    } else
      printf("%s %s is %s: RCL shows %s\n", id, labels[i], number, text);
    if (secondary)
      keys(a, (int[]){key_named(a, "f"), key_named(a, swap), 0});
  }
}
/* The numbers follow the registers when the calculator moves them: the
 * HP-41's statistics block with SigmaREG, the 15C's numbered registers with
 * DIM (i), which moves their RAM addresses. */
static void expect_number(np_app *a, const char *report, const char *label, const char *number) {
  char found[8];
  if (!row_of(report, label, found) || strcmp(found, number)) {
    char why[96];
    snprintf(why, sizeof why, "%s should be numbered %s, not %s", label, number, found);
    check(a, false, why);
  }
}
static void moved_numbers(const char *root) {
  for (int m = 0; m < 2; m++) {
    const char *id = m ? "15c" : "41cv";
    char path[1024];
    snprintf(path, sizeof path, "%s/%s-adaptive/%s.kml", root, id, id);
    np_app *a = np_open(path);
    if (!a) {
      failures++;
      continue;
    }
    int before = failures;
    sim_advance(a->sim, 200000);
    int sum = key_named(a, "Σ+"), enter = key_named(a, m ? "ENTER" : "ENTER↑");
    if (m)
      keys(a, (int[]){key_named(a, "ON"), key_named(a, "←"), 0}); /* on; clear Pr Error */
    else
      key(a, key_named(a, "←")); /* clear MEMORY LOST */
    if (!m) { /* XEQ ALPHA shift-Sigma R E G ALPHA 10 */
      keys(a, (int[]){32, 4, 31, 21, 52, 15, 22, 4, 72, 82, 0}); /* Sigma is shift x<>y */
    }
    keys(a, (int[]){key_named(a, "3"), enter, key_named(a, "2"), sum, 0});
    keys(a, (int[]){key_named(a, "7"), enter, key_named(a, "4"), sum, 0});
    char *report = np_user_registers(a);
    if (!m) {
      expect_number(a, report, "Σx", "R10");
      expect_number(a, report, "Σxy", "R14");
      expect_number(a, report, "n (Σ)", "R15");
      recall_numbers(a, id, report);
      free(report);
    } else {
      free(report);
      const char *sizes[] = {"25", "7", "5"}; /* highest numbered register */
      for (int i = 0; i < 3; i++) {
        for (const char *d = sizes[i]; *d; d++)
          key(a, key_named(a, (char[]){*d, 0}));
        keys(a, (int[]){key_named(a, "f"), key_named(a, "SIN"), key_named(a, "COS"), 0});
        report = np_user_registers(a);
        expect_number(a, report, "n (Σ)", "R2");
        if (i < 2)
          expect_number(a, report, "Σy²", "R6");
        if (i == 2) { /* R6 and R7 are gone, so their sums are too */
          check(a, !row_of(report, "Σy²", NULL) && !row_of(report, "Σxy", NULL),
                "sums past DIM are not shown");
          expect_number(a, report, "Σy", "R5");
        } else
          recall_numbers(a, id, report);
        free(report);
      }
    }
    np_close(a);
    printf("%s moved registers %s\n", id, before == failures ? "PASS" : "FAIL");
  }
}
/* ---- The HP-15C's matrices --------------------------- */

/* Type a number: digits, ".", a leading "-" (CHS after), "e" (EEX). */
static void type(np_app *a, const char *text) {
  static const int digits[] = {47, 37, 38, 39, 27, 28, 29, 17, 18, 19};
  bool negative = *text == '-';
  for (const char *p = text + negative; *p; p++) {
    if (*p == 'e') {
      if (negative)
        key(a, 16);
      negative = p[1] == '-';
      p += negative;
      key(a, 26);
    } else
      key(a, *p == '.' ? 48 : digits[*p - '0']);
  }
  if (negative)
    key(a, 16);
}
static int matrix_key(int m) { return 11 + m; } /* A-E are the top row */
static void dim(np_app *a, int m, int rows, int cols) {
  char n[8];
  snprintf(n, sizeof n, "%d", rows);
  type(a, n);
  key(a, 36);
  snprintf(n, sizeof n, "%d", cols);
  type(a, n);
  keys(a, (int[]){42, 23, matrix_key(m), 0}); /* f DIM A */
}
/* R0 and R1 = the row and column STO and RCL of a matrix use. */
static void point(np_app *a, int row, int col) {
  char n[8];
  snprintf(n, sizeof n, "%d", row);
  type(a, n);
  keys(a, (int[]){44, 47, 0});
  snprintf(n, sizeof n, "%d", col);
  type(a, n);
  keys(a, (int[]){44, 37, 0});
}
static void store(np_app *a, int m, int row, int col, const char *value) {
  point(a, row, col);
  type(a, value);
  keys(a, (int[]){44, matrix_key(m), 0});
}
/* The display after RCL of the element, and after RCL MATRIX. */
static void recall(np_app *a, int m, int row, int col, char out[64]) {
  point(a, row, col);
  keys(a, (int[]){45, matrix_key(m), 0});
  shown(a, out);
}
static void descriptor(np_app *a, int m, char out[64]) {
  keys(a, (int[]){45, 16, matrix_key(m), 0}); /* RCL MATRIX A */
  shown(a, out);
}
/* The E record's value for a label, or "" when there is none. */
static void element(np_app *a, const char *label, char out[64]) {
  char *fields = np_register_fields(a), start[24];
  snprintf(start, sizeof start, "\nE\t%s\t", label);
  const char *p = fields ? strstr(fields, start) : NULL;
  out[0] = 0;
  if (p) {
    p += strlen(start);
    snprintf(out, 64, "%.*s", (int)strcspn(p, "\n"), p);
  }
  free(fields);
}
static uint64_t x_word(np_app *a) {
  chip_t *chip = sim_get_next_chip(a->sim, NULL);
  uint64_t v = 0;
  sim_read_register(a->sim, chip, sim_find_register(a->sim, chip, "n"), 0, &v);
  return v;
}
static int records(np_app *a, const char *start) {
  char *fields = np_register_fields(a);
  int n = 0;
  for (const char *p = fields; p && (p = strstr(p, start)); p++)
    n++;
  free(fields);
  return n;
}
static void have(np_app *a, const char *title) {
  char *fields = np_register_fields(a), want[128];
  snprintf(want, sizeof want, "\t%s\n", title);
  if (!fields || !strstr(fields, want)) {
    check(a, false, title);
    fprintf(stderr, "%s", fields ? fields : "(none)\n");
  }
  free(fields);
}
static void same(np_app *a, const char *what, const char *got, const char *want) {
  if (strcmp(got, want)) {
    char why[200];
    snprintf(why, sizeof why, "%s: \"%s\", expected \"%s\"", what, got, want);
    check(a, false, why);
  }
}
/* Every element on the screen reads as RCL shows it on the calculator. */
static void elements_match(np_app *a, int m, int rows, int cols) {
  for (int i = 1; i <= rows; i++)
    for (int j = 1; j <= cols; j++) {
      char label[32], screen[64], lcd[64];
      snprintf(label, sizeof label, "%c%d,%d", 'a' + m, i, j);
      element(a, label, screen);
      recall(a, m, i, j, lcd);
      same(a, label, screen, lcd);
    }
}
/* firmware: the original 64-register 15C, or one of the CE's. */
/* HP-15C complex mode (g SF 8): the imaginary parts of X, Y, Z, T and LAST X
 * live in the five registers below the numbered ones. */
static void complex_15c(const char *root, const char *firmware) {
  char path[1024];
  snprintf(path, sizeof path, "%s/15c-adaptive/15c.kml", root);
  np_app *a = np_open(path);
  if (!a) { failures++; return; }
  int before = failures;
  if (strcmp(firmware, "15c") && !np_firmware_select(a, firmware)) {
    check(a, false, "firmware");
    np_close(a);
    return;
  }
  sim_advance(a->sim, 200000);
  keys(a, (int[]){41, 41, 41, 0}); /* the first key after a start can be lost */
  char *r = np_user_registers(a);
  check(a, strstr(r, "Flag 8") && !strstr(r, "Im X"), "no imaginary rows outside complex mode");
  free(r);
  keys(a, (int[]){43, 27, 18, 0}); /* g SF 8 */
  r = np_user_registers(a);
  expect(a, r, "Im X", "0.0000");
  check(a, row_of(r, "Im Y", NULL) && row_of(r, "Im Z", NULL) && row_of(r, "Im T", NULL) &&
               row_of(r, "Im Last X", NULL), "five imaginary rows in complex mode");
  free(r);
  /* -1 g LN is i pi: the imaginary part of X. ENTER and 2 push it up to Y. */
  keys(a, (int[]){37, 16, 43, 12, 0});
  r = np_user_registers(a);
  expect(a, r, "Im X", "3.1416");
  free(r);
  keys(a, (int[]){36, 38, 0});
  r = np_user_registers(a);
  expect(a, r, "Im X", "0.0000");
  expect(a, r, "Im Y", "3.1416");
  free(r);
  /* ENTER ENTER lifts it to Z and T; g LN of i pi keeps i pi in LAST X. */
  keys(a, (int[]){36, 36, 36, 37, 16, 43, 12, 36, 36, 0});
  r = np_user_registers(a);
  expect(a, r, "Im Y", "3.1416");
  expect(a, r, "Im Z", "3.1416");
  free(r);
  keys(a, (int[]){43, 12, 0}); /* ln of i pi */
  r = np_user_registers(a);
  expect(a, r, "Im X", "1.5708");
  expect(a, r, "Im Last X", "3.1416");
  free(r);
  keys(a, (int[]){43, 28, 18, 0}); /* g CF 8 */
  r = np_user_registers(a);
  check(a, !strstr(r, "Im X") && !strstr(r, "Im Last X"), "gone with complex mode off");
  free(r);
  np_close(a);
  printf("%s complex mode %s\n", firmware, before == failures ? "PASS" : "FAIL");
}

/* The imaginary stack sits just below the numbered registers wherever DIM puts
 * them: after DIM (i) with I = 25, and with a matrix dimensioned before or after
 * complex mode is turned on. */
static void complex_dim_15c(const char *root) {
  static const struct {
    const char *what;
    int keys[28];
    bool large; /* DIM (i) with I = 25: R25 exists, else R0-R9 */
  } cases[] = {
      {"DIM (i) 25 then complex", {38, 28, 44, 25, 42, 23, 24, 43, 27, 18, 0}, true},
      {"complex then DIM (i) 25", {43, 27, 18, 38, 28, 44, 25, 42, 23, 24, 0}, true},
      {"matrix A 2x3 then complex", {38, 36, 39, 42, 23, 12, 43, 27, 18, 0}, false},
      {"complex then matrix A 2x3", {43, 27, 18, 38, 36, 39, 42, 23, 12, 0}, false},
      {"DIM (i) 25, matrix, complex", {38, 28, 44, 25, 42, 23, 24, 38, 36, 39, 42, 23, 12, 43, 27, 18, 0}, true},
  };
  for (size_t c = 0; c < sizeof cases / sizeof *cases; c++) {
    char path[1024];
    snprintf(path, sizeof path, "%s/15c-adaptive/15c.kml", root);
    np_app *a = np_open(path);
    if (!a) { failures++; continue; }
    int before = failures;
    sim_advance(a->sim, 200000);
    keys(a, (int[]){41, 41, 41, 0});
    keys(a, cases[c].keys);
    keys(a, (int[]){37, 16, 43, 12, 36, 38, 0}); /* -1 LN is i pi; ENTER 2 moves it to Y */
    char *r = np_user_registers(a);
    expect(a, r, "Im Y", "3.1416");
    expect(a, r, "Im X", "0.0000");
    expect(a, r, "Im Z", "0.0000");
    check(a, !cases[c].large || row_of(r, "R25", NULL) != NULL, "R25 listed");
    check(a, cases[c].large || (row_of(r, "R9", NULL) && !row_of(r, "R10", NULL)), "R0-R9 and R.0-R.9 listed");
    free(r);
    keys(a, (int[]){43, 12, 0}); /* LN of 2: its imaginary part is 0, LAST X holds 2 */
    r = np_user_registers(a);
    expect(a, r, "Im Last X", "0.0000");
    free(r);
    np_close(a);
    printf("15c complex, %s: %s\n", cases[c].what, before == failures ? "PASS" : "FAIL");
  }
}

static void matrices_15c(const char *root, const char *firmware) {
  const char *id = "15c";
  char path[1024], lcd[64], text[64], message[160];
  snprintf(path, sizeof path, "%s/%s-adaptive/%s.kml", root, id, id);
  np_app *a = np_open(path);
  if (!a) {
    failures++;
    return;
  }
  int before = failures;
  if (strcmp(firmware, id) && !np_firmware_select(a, firmware)) {
    check(a, false, "firmware");
    np_close(a);
    return;
  }
  sim_advance(a->sim, 200000);
  keys(a, (int[]){41, 35, 0}); /* on; clear Pr Error */
  check(a, !records(a, "\nM\t") && !records(a, "\nE\t"), "no section without a matrix");

  static const int size[5][2] = {{2, 3}, {3, 3}, {1, 4}, {4, 1}, {2, 2}};
  static const char *const values[] = {"1", "-2.5", "3.25e7", "-4e-9", "0", "123456", "7",
                                       "-.125", "9.999999999e99", "8"};
  int v = 0;
  for (int m = 0; m < 5; m++) {
    dim(a, m, size[m][0], size[m][1]);
    for (int i = 1; i <= size[m][0]; i++)
      for (int j = 1; j <= size[m][1]; j++)
        store(a, m, i, j, values[v++ % 10]);
  }
  check(a, records(a, "\nM\t") == 5 && records(a, "\nE\t") == 6 + 9 + 4 + 4 + 4,
        "five matrices and their elements");
  have(a, "Matrix A, 2×3, RESULT"); /* A is the result matrix until RESULT */
  have(a, "Matrix B, 3×3");
  have(a, "Matrix C, 1×4");
  have(a, "Matrix D, 4×1");
  have(a, "Matrix E, 2×2");
  for (int m = 0; m < 5; m++)
    elements_match(a, m, size[m][0], size[m][1]);
  for (int m = 0; m < 5; m++) {
    descriptor(a, m, lcd);
    char want[32];
    snprintf(want, sizeof want, "%c     %d  %d", m == 1 ? 'b' : m == 3 ? 'd' : 'A' + m,
             size[m][0], size[m][1]);
    same(a, "RCL MATRIX", lcd, want);
  }

  keys(a, (int[]){42, 26, 13, 0}); /* f RESULT C */
  have(a, "Matrix C, 1×4, RESULT");
  have(a, "Matrix A, 2×3");

  /* Edit elements on the screen and read them back on the calculator, exactly:
     ten digits and the exponent. */
  static const struct {
    int m, i, j;
    const char *label, *text, *word;
  } edits[] = {{0, 2, 3, "a2,3", "-1.234567891E-12", "91234567891988"},
               {1, 1, 1, "b1,1", "6.022140761E23", "06022140761023"},
               {4, 2, 1, "e2,1", "42", "04200000000001"}};
  for (size_t i = 0; i < sizeof edits / sizeof *edits; i++) {
    check(a, np_register_set(a, 'E', edits[i].label, edits[i].text, message, sizeof message),
          message);
    recall(a, edits[i].m, edits[i].i, edits[i].j, lcd);
    element(a, edits[i].label, text);
    same(a, "edited element", text, lcd);
    /* The X register now holds exactly the word written. */
    char word[20];
    snprintf(word, sizeof word, "%014llx", (unsigned long long)x_word(a));
    same(a, "exact value", word, edits[i].word);
  }
  elements_match(a, 0, 2, 3);
  check(a, !np_register_set(a, 'E', "a1,1", "12abc", message, sizeof message) && message[0],
        "text that is not a number is refused");
  check(a, !np_register_set(a, 'E', "a1,1", "1E100", message, sizeof message),
        "a number out of range is refused");
  check(a, !np_register_set(a, 'E', "a3,1", "1", message, sizeof message),
        "an element the matrix does not have is refused");
  recall(a, 0, 1, 1, lcd);
  same(a, "refused edits change nothing", lcd, "1.0000");
  /* Set with the displayed (rounded) text unchanged keeps every digit. */
  store(a, 2, 1, 1, "3.141592654");
  element(a, "c1,1", text);
  check(a, np_register_set(a, 'E', "c1,1", text, message, sizeof message), message);
  recall(a, 2, 1, 1, lcd);
  check(a, x_word(a) == UINT64_C(0x03141592654000), "an unchanged Set keeps all ten digits");

  /* MATRIX 0 removes every matrix. */
  keys(a, (int[]){42, 16, 47, 0});
  check(a, !records(a, "\nM\t") && !records(a, "\nE\t"), "no section after MATRIX 0");

  /* DIM changes the size, and the screen follows. */
  dim(a, 0, 2, 2);
  dim(a, 1, 2, 2);
  have(a, "Matrix A, 2×2");
  for (int i = 1; i <= 2; i++)
    for (int j = 1; j <= 2; j++) {
      static const char *const square[2][2] = {{"1", "2"}, {"3", "4"}};
      store(a, 0, i, j, square[i - 1][j - 1]);
      store(a, 1, i, j, "5");
    }
  dim(a, 0, 3, 2); /* the elements keep their order; new ones are zero */
  have(a, "Matrix A, 3×2");
  elements_match(a, 0, 3, 2);
  elements_match(a, 1, 2, 2);
  dim(a, 0, 2, 2);

  /* LU form: the determinant leaves its decomposition in the RESULT matrix,
     here A itself (with a row exchange). */
  keys(a, (int[]){42, 26, 11, 0}); /* f RESULT A */
  descriptor(a, 0, lcd);
  keys(a, (int[]){42, 16, 19, 0}); /* f MATRIX 9 */
  have(a, "Matrix A, 2×2, LU decomposed (A--), RESULT");
  descriptor(a, 0, lcd);
  same(a, "the calculator's LU descriptor", lcd, "A--   2  2");
  char *report = np_user_registers(a);
  check(a, report && row_of(report, "X", NULL) && !strncmp(row_of(report, "X", NULL), "A--", 3),
        "the descriptor in X reads A--");
  free(report);
  keys(a, (int[]){36, 36, 0}); /* the descriptor in Y and Z */
  report = np_user_registers(a);
  check(a, report && row_of(report, "Y", NULL) && !strncmp(row_of(report, "Y", NULL), "A--", 3),
        "the descriptor in Y reads A--");
  free(report);
  elements_match(a, 0, 2, 2);
  element(a, "a1,1", text);
  same(a, "U's first pivot is the largest of its column", text, "3.0000");
  char *clip = np_register_clipboard(a);
  check(a, clip && strstr(clip, "\r\nMatrix A, 2×2, LU decomposed (A--)") &&
               strstr(clip, "\r\n  a1,1         3.0000\r\n") && strstr(clip, "\r\nRegisters\r\n"),
        "copied report has the matrices");
  free(clip);
  /* Writing (1,1) keeps the form; writing the last diagonal element ends it,
     as STO does. */
  check(a, np_register_set(a, 'E', "a1,1", "9", message, sizeof message), message);
  descriptor(a, 0, lcd);
  same(a, "still LU", lcd, "A--   2  2");
  check(a, np_register_set(a, 'E', "a2,2", "9", message, sizeof message), message);
  descriptor(a, 0, lcd);
  same(a, "no longer LU", lcd, "A     2  2");
  recall(a, 0, 2, 2, lcd);
  same(a, "a2,2", lcd, "9.0000");

  /* Large matrices: 1 DIM (i) frees 64 registers. */
  keys(a, (int[]){42, 16, 47, 0});
  type(a, "1");
  keys(a, (int[]){42, 23, 24, 0});
  static const int large[2][2] = {{8, 8}, {1, 64}};
  for (int k = 0; k < 2; k++) {
    dim(a, 0, large[k][0], large[k][1]);
    check(a, records(a, "\nE\t") == 64, "64 elements");
    int i = large[k][0], j = large[k][1];
    char label[16];
    snprintf(label, sizeof label, "a%d,%d", i % 100, j % 100);
    check(a, np_register_set(a, 'E', label, "-77", message, sizeof message), message);
    recall(a, 0, i, j, lcd);
    same(a, "last element of a large matrix", lcd, "-77.0000");
    keys(a, (int[]){42, 16, 47, 0});
  }
  np_close(a);
  printf("%s matrices %s\n", firmware, before == failures ? "PASS" : "FAIL");
}
static void statistics_keys(const char *root) {
  static const struct {
    const char *id, *suffix;
    int setup[3], three, enter, two, seven, four, sum[3];
    unsigned absent;
  } models[] = {
    {"45", ".00", {0}, 74, 41, 73, 52, 62, {84}, (1u << 4) | (1u << 5)},
    {"55", ".00", {0}, 74, 41, 73, 52, 62, {11}, 0},
    {"67", ".00", {0}, 74, 41, 73, 52, 62, {21}, 0},
    {"97", ".00", {0}, -54, -21, -53, -32, -42, {56}, 0},
    {"95c", ".00", {55}, 58, 21, 57, 36, 46, {67}, 0},
    {"25", ".00", {0}, 64, 31, 63, 42, 52, {25}, (1u << 4)},
    {"19c", ".00", {24}, 54, 21, 53, 32, 42, {35}, 0},
    {"29c", ".00", {34}, 64, 31, 63, 42, 52, {25}, 0},
    {"10c", ".0000", {41, 35}, 39, 36, 38, 17, 27, {49}, 0},
    {"11c", ".0000", {41, 35}, 39, 36, 38, 17, 27, {49}, 0},
    {"12c", ".00", {41, 35}, 39, 36, 38, 17, 27, {49}, 0},
    {"15c", ".0000", {41, 35}, 39, 36, 38, 17, 27, {49}, 0},
    {"41cv", ".0000", {44}, 74, 41, 73, 52, 62, {11}, 0},
    {"32e", ".0000", {0}, 64, 31, 63, 42, 52, {25}, 0},
    {"33e", ".0000", {0}, 64, 31, 63, 42, 52, {25}, 0},
    {"34c", ".0000", {34}, 64, 31, 63, 42, 52, {14, 74}, 0},
    {"37e", ".00", {0}, 64, 31, 63, 42, 52, {74}, 0},
    {"38e", ".00", {0}, 64, 31, 63, 42, 52, {24, 74}, 0},
    {"38c", ".00", {34}, 64, 31, 63, 42, 52, {24, 74}, 0},
    {"22", ".00", {0}, 64, 31, 63, 42, 52, {74}, (1u << 4)},
    {"27", ".00", {0}, 64, 31, 63, 42, 52, {74}, 0},
    {"91", ".00", {0}, -54, -21, -53, -32, -42, {43}, 0},
    {"92", ".00", {0}, -54, -21, -53, -32, -42, {-63}, 0},
  };
  const char *labels[] = {"n (Σ)", "Σx", "Σx²", "Σy", "Σy²", "Σxy"};
  const int amounts[] = {2, 6, 20, 10, 58, 34};
  for (size_t m = 0; m < sizeof models / sizeof *models; m++) {
    char path[1024], expected[32], lcd[64];
    const char *id = models[m].id;
    snprintf(path, sizeof path, "%s/%s-adaptive/%s.kml", root, id, id);
    np_app *a = np_open(path);
    if (!a) { failures++; continue; }
    int before = failures;
    sim_advance(a->sim, 200000);
    keys(a, models[m].setup);
    keys(a, (int[]){models[m].three, models[m].enter, models[m].two, 0});
    keys(a, models[m].sum);
    keys(a, (int[]){models[m].seven, models[m].enter, models[m].four, 0});
    keys(a, models[m].sum);
    shown(a, lcd);
    char *report = np_user_registers(a);
    expect(a, report, labels[0], lcd); /* ROM displays the new count. */
    for (int i = 0; i < 6; i++) {
      if (models[m].absent & (1u << i)) {
        check(a, !row_of(report, labels[i], NULL), "unsupported sum omitted");
      } else {
        snprintf(expected, sizeof expected, "%d%s", amounts[i], models[m].suffix);
        expect(a, report, labels[i], expected);
      }
    }
    recall_numbers(a, id, report);
    free(report);
    np_close(a);
    printf("%s statistics %s\n", id, before == failures ? "PASS" : "FAIL");
  }
}
/* The calculators whose display shows no angle mode. Each is
 * set to DEG, RAD and GRD with its own keys (prefix, then the key) or switch,
 * and the panel names the mode. */
static void angle_audit(const char *root) {
  static const struct {
    const char *id;
    int prefix, angle[3], clear; /* angle: DEG, RAD, GRD; 0 ends */
    int sw;                      /* or a slide switch and its positions */
  } models[] = {
      {"19c", 25, {24, 23, 22}, 34}, {"25", 15, {32, 33, 34}},  {"25c", 15, {32, 33, 34}},
      {"27", 15, {32, 33, 34}},      {"29c", 15, {34, 33, 32}, 34}, {"31e", 25, {21, 22, 23}},
      {"32e", 15, {34, 32, 33}},     {"33c", 15, {21, 22, 23}, 34}, {"33e", 15, {21, 22, 23}},
      {"34c", 15, {11, 12, 13}, 34}, {"45", 15, {41, 42, 43}},  {"55", 31, {51, 61, 71}},
      {"65", 35, {41, 42, 43}},      {"67", 35, {41, 42, 43}},  {"95c", 62, {21, 22, 23}, 44},
      {"97", 16, {-21, -22, -23}},   {"21", 0, {0, 1}, 0, 1},   {"91", 0, {0, 2, 1}, 0, 2},
      /* no angle mode, or one the display already shows */
      {"22"}, {"35"}, {"37e"}, {"38e"}, {"70"}, {"80"}, {"92"}, {"11c"}, {"41c"}};
  static const char *const names[] = {"DEG", "RAD", "GRD"};
  for (size_t m = 0; m < sizeof models / sizeof *models; m++) {
    char path[1024];
    snprintf(path, sizeof path, "%s/%s-adaptive/%s.kml", root, models[m].id, models[m].id);
    np_app *a = np_open(path);
    if (!a) {
      fprintf(stderr, "%s: did not open\n", models[m].id);
      failures++;
      continue;
    }
    int before = failures;
    sim_advance(a->sim, 200000);
    if (models[m].clear) /* continuous memory starts at Error */
      key(a, models[m].clear);
    int modes = models[m].sw == 1 ? 2 : models[m].sw || models[m].prefix ? 3 : 0;
    if (!modes) {
      char *r = np_user_registers(a);
      check(a, r && !row_of(r, "Angle", NULL), "no angle row");
      free(r);
    }
    /* every mode, then back to the first ones */
    for (int i = 0; i < (modes ? modes + 2 : 0); i++) {
      int mode = i % modes;
      if (models[m].sw)
        sim_set_switch(a->sim, models[m].sw, models[m].angle[mode]);
      else {
        key(a, models[m].prefix);
        key(a, models[m].angle[mode]);
      }
      sim_advance(a->sim, 60000);
      char *r = np_user_registers(a);
      expect(a, r, "Angle", names[mode]);
      free(r);
      char why[128];
      check(a, !np_register_set(a, 'S', "Angle", "RAD", why, sizeof why), "the angle row is read-only");
      /* and still after other keys: registers a computation reuses would not do */
      int seven, enter;
      const np_keymap_layout *map = np_keymap_find(a->kml->model);
      if (map && np_keymap_lookup(map, NP_KEYMAP_SEMANTIC, '7', &seven) &&
          np_keymap_lookup(map, NP_KEYMAP_SEMANTIC, NP_HOST_ENTER, &enter)) {
        key(a, seven);
        key(a, enter);
        r = np_user_registers(a);
        expect(a, r, "Angle", names[mode]);
        /* the HP-65's status word also gives the panel its decimals */
        if (!strcmp(models[m].id, "65"))
          expect(a, r, "Y", "7.00");
        free(r);
      } else
        check(a, false, "no 7 and ENTER keys");
    }
    if (!strcmp(models[m].id, "31e")) {
      /* Its GRD status bit is ENG on other calculators: SCI must stay SCI. */
      static const int seq[] = {25, 23, 25, 12, 63, 62, 63, 64, 52, 53, 31, 0};
      keys(a, seq);
      char *r = np_user_registers(a);
      expect(a, r, "Y", "1.23     04");
      free(r);
    }
    printf("%s angle mode %s\n", models[m].id, before == failures ? "PASS" : "FAIL");
    np_close(a);
  }
}

/* Slide the power switch, or press ON. */
static void power(np_app *a, bool on) {
  for (int s = 0; s < KML_MAX_SWITCH; s++) {
    int o, n;
    if (np_power_switch(a->sim, s, &o, &n)) {
      sim_set_switch(a->sim, (uint8_t)s, (uint8_t)(on ? n : o));
      sim_advance(a->sim, 200000);
      return;
    }
  }
  const np_keymap_layout *layout = np_keymap_find(a->kml->model);
  for (unsigned i = 0; layout && i < layout->count; i++)
    if (!strcmp(layout->keys[i].legend, "ON")) {
      key(a, layout->keys[i].code);
      sim_advance(a->sim, 200000);
      return;
    }
  check(a, false, "no power switch and no ON key");
}
/* Every row shows what the calculator holds, also X, when it is switched off: with X just typed or entered, and
   at any point of the ROM's display loop. */
static void switched_off(const char *root) {
  static const char *const models[] = {
      "35", "45", "55", "65", "70", "80", "67", "97", "95c", "91", "92", "21", "22", "25", "25c", "27", "29c", "19c",
      "31e", "32e", "33c", "33e", "34c", "37e", "38c", "38e", "10c", "11c", "12c", "15c", "16c", "41c", "41cv", "41cx"};
  for (size_t m = 0; m < sizeof models / sizeof *models; m++) {
    int before = failures;
    for (int round = 0; round < (!strcmp(models[m], "65") ? 6 : 2); round++) {
      char path[1024];
      snprintf(path, sizeof path, "%s/%s-adaptive/%s.kml", root, models[m], models[m]);
      np_app *a = np_open(path);
      if (!a) {
        fprintf(stderr, "%s: not opened\n", path);
        failures++;
        break;
      }
      sim_advance(a->sim, 200000);
      if (!*np_display_text(a) || strspn(np_display_text(a), " ") == strlen(np_display_text(a)))
        power(a, true);
      host_text(a, "\b");   /* Pr Error, MEMORY LOST */
      host_text(a, "4\r3\r12.5");
      if (round & 1)
        host_text(a, "\r");
      char lcd[64];
      shown(a, lcd);
      bool sixteen = !strcmp(models[m], "16c"); /* hexadecimal: no point */
      const char *x = sixteen ? "125" : "12.5";
      check(a, !strncmp(lcd, x, strlen(x)), "the number was typed");
      char *on = np_user_registers(a);
      sim_advance(a->sim, 37 * round);
      power(a, false);
      shown(a, lcd);
      check(a, !*lcd, "the display is dark when off");
      char *off = np_user_registers(a);
      const char *labels[] = {"T", "Z", "Y", "Last X"};
      for (int i = 0; on && off && i < 4; i++) {
        const char *p = row_of(on, labels[i], NULL), *q = row_of(off, labels[i], NULL);
        check(a, p && q && strcspn(p, "\n") == strcspn(q, "\n") && !strncmp(p, q, strcspn(p, "\n")), labels[i]);
      }
      const char *p = off ? row_of(off, "X", NULL) : NULL;
      if (!p || strncmp(p, x, strlen(x))) {
        fprintf(stderr, "%s off, %s: X is \"%.*s\", not %s\n", models[m], round & 1 ? "entered" : "typed",
                p ? (int)strcspn(p, "\n") : 0, p ? p : "", x);
        failures++;
      }
      free(on);
      free(off);
      if (!strcmp(models[m], "15c")) {
        char message[200] = "";
        check(a, !np_register_set(a, 'F', "8", "1", message, sizeof message) && strstr(message, "must be on"),
              "flag 8 is not keyed into a calculator that is off");
        check(a, np_register_set(a, 'S', "X", "7", message, sizeof message), "X is set when off");
        shown(a, lcd);
        check(a, !*lcd, "and the calculator stays off");
        power(a, true);
        shown(a, lcd);
        check(a, !strncmp(lcd, "7.0", 3), "and shows it when switched on");
      }
      np_close(a);
    }
    /* The HP-55 keeps a number that is being typed in its display digits only. */
    static const struct {
      const char *keys[10], *x;
    } typed[] = {{{"1"}, "1.00\n"},
                 {{".", "0", "5"}, ".05\n"},
                 {{"0"}, "0.00\n"},
                 {{"1", "2", "3", "4", "5", "6"}, "123456.00\n"},
                 {{"1", "2", ".", "5", "CHS"}, "-12.50\n"},
                 {{"1", "2", ".", "5", "EEX", "3"}, "12500.00\n"},
                 {{"1", "2", "5", "CHS", "EEX", "3", "CHS"}, "-.13\n"},
                 {{"EEX", "5"}, "100000.00\n"}};
    for (size_t t = 0; !strcmp(models[m], "55") && t < sizeof typed / sizeof *typed; t++) {
      char path[1024];
      snprintf(path, sizeof path, "%s/55-adaptive/55.kml", root);
      np_app *a = np_open(path);
      if (!a)
        break;
      sim_advance(a->sim, 200000);
      const np_keymap_layout *layout = np_keymap_find("55");
      for (int k = 0; k < 10 && typed[t].keys[k]; k++) {
        bool found = false;
        for (unsigned i = 0; layout && !found && i < layout->count; i++)
          if (!strcmp(layout->keys[i].legend, typed[t].keys[k])) {
            key(a, layout->keys[i].code);
            found = true;
          }
        check(a, found, typed[t].keys[k]);
      }
      char lcd[64];
      shown(a, lcd);
      power(a, false);
      char *off = np_user_registers(a);
      const char *p = off ? row_of(off, "X", NULL) : NULL;
      if (!p || strncmp(p, typed[t].x, strlen(typed[t].x))) {
        fprintf(stderr, "55 off, \"%s\" typed: X is \"%.*s\", not %s", lcd, p ? (int)strcspn(p, "\n") : 0,
                p ? p : "", typed[t].x);
        failures++;
      }
      free(off);
      np_close(a);
    }
    printf("%s switched off %s\n", models[m], before == failures ? "PASS" : "FAIL");
  }
}
int main(int argc, char **argv) {
  if (argc != 2)
    return 2;
  for (size_t i = 0; i <= sizeof cases / sizeof cases[0]; i++) {
    bool watch = i == sizeof cases / sizeof cases[0];
    const char *id = watch ? "01" : cases[i].model;
    char path[1024];
    snprintf(path, sizeof path, "%s/%s-adaptive/%s.kml", argv[1], id, id);
    np_app *a = np_open(path);
    if (!a)
      return 2;
    sim_advance(a->sim, 200000);
    int before = failures;
    if (watch) {
      char *r = np_user_registers(a);
      check(a, r && strstr(r, "no RPN stack") && !strstr(r, "Last X"), "algebraic model");
      free(r);
    } else {
      run(a, &cases[i]);
      storage_modes(a, id);
    }
    printf("%s %s\n", id, before == failures ? "PASS" : "FAIL");
    np_close(a);
  }
  const char *fin[] = {"12c", "37e", "38e", "38c"};
  for (size_t i = 0; i < sizeof fin / sizeof *fin; i++) {
    int before = failures;
    financial_keys(argv[1], fin[i]);
    printf("%s financial recall %s\n", fin[i], before == failures ? "PASS" : "FAIL");
  }
  switched_off(argv[1]);
  hp10_panel(argv[1]);
  storage_audit(argv[1]);
  hp92_registers(argv[1]);
  memory_audit(argv[1]);
  angle_audit(argv[1]);
  hp01_memory_test(argv[1]);
  statistics_keys(argv[1]);
  moved_numbers(argv[1]);
  for (const char *const *f = (const char *const[]){"15c", "15c-ce", "15c-192", NULL}; *f; f++)
    matrices_15c(argv[1], *f);
  for (const char *const *f = (const char *const[]){"15c", "15c-ce", "15c-192", NULL}; *f; f++)
    complex_15c(argv[1], *f);
  complex_dim_15c(argv[1]);
  return failures != 0;
}
