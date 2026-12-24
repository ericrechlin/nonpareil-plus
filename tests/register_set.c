/* SPDX-License-Identifier: GPL-2.0-or-later */
/* Set on the Stack and Registers screen. Parse values as
   the calculator's mode allows, write them, and read them back through the
   calculator's own keys (RCL, roll down) rather than the report alone. */
#include "user_registers.h"
#include "flag_info.h"
#include "keymap.h"
#include "power_switch.h"
#include <stdlib.h>
#include <string.h>

static int failures;
static const char *current = "parser";
static void check(bool ok, const char *what) {
  if (!ok) {
    fprintf(stderr, "%s: %s\n", current, what);
    failures++;
  }
}

static void real(const char *text, bool comma, uint64_t expected) {
  uint64_t w = 0;
  char why[160];
  bool ok = np_register_parse_real(text, comma, &w, why, sizeof why);
  char what[256];
  snprintf(what, sizeof what, "parse \"%s\": %s %014llx (%s)", text, ok ? "ok" : "error",
           (unsigned long long)w, why);
  check(ok && w == expected, what);
}
static void bad_real(const char *text, bool comma, const char *reason) {
  uint64_t w = 0;
  char why[160] = "";
  bool ok = np_register_parse_real(text, comma, &w, why, sizeof why);
  char what[256];
  snprintf(what, sizeof what, "parse \"%s\" should fail with \"%s\", got \"%s\"", text, reason, why);
  check(!ok && strstr(why, reason), what);
}
static np_y_state integer_mode(int base, int complement, int size) {
  return (np_y_state){.model = NP_Y_16C, .integer = true, .base = base, .complement = complement,
                      .word_size = size};
}
static void integer(np_y_state st, const char *text, uint64_t high, uint64_t low) {
  np_y_register v = {0};
  char why[160] = "";
  bool ok = np_register_parse_integer(&st, text, &v, why, sizeof why);
  char what[256];
  snprintf(what, sizeof what, "integer \"%s\" (base %d, %d bits): %s %llx:%llx (%s)", text, st.base,
           st.word_size, ok ? "ok" : "error", (unsigned long long)v.high,
           (unsigned long long)v.low, why);
  check(ok && v.low == low && v.high == high, what);
}
static void bad_integer(np_y_state st, const char *text, const char *reason) {
  np_y_register v = {0};
  char why[160] = "";
  bool ok = np_register_parse_integer(&st, text, &v, why, sizeof why);
  char what[256];
  snprintf(what, sizeof what, "integer \"%s\" should fail with \"%s\", got \"%s\"", text, reason, why);
  check(!ok && strstr(why, reason), what);
}

static void parsers(void) {
  real("12.5", false, UINT64_C(0x01250000000001));
  real("-3E-7", false, UINT64_C(0x93000000000993));
  real("6.02e23", false, UINT64_C(0x06020000000023));
  real(" 0 ", false, 0);
  real("-0.000", false, 0);
  real("1,234.5", false, UINT64_C(0x01234500000003));
  real("1.234,5", true, UINT64_C(0x01234500000003));
  real("0,5", true, UINT64_C(0x05000000000999));
  real("1.2345 -12", false, UINT64_C(0x01234500000988)); /* the LED display's form */
  real("12345678901", false, UINT64_C(0x01234567890010));
  real("12345678905", false, UINT64_C(0x01234567891010)); /* half up */
  real("9.9999999999e98", false, UINT64_C(0x01000000000099));
  real("1e-99", false, UINT64_C(0x01000000000901));
  real("+.5", false, UINT64_C(0x05000000000999));
  bad_real("1e100", false, "Out of range");
  bad_real("9.9999999999e99", false, "Out of range");
  bad_real("1e-100", false, "Out of range");
  bad_real("1,23", false, "three digits");
  bad_real("1234,567.8", false, "three digits");
  bad_real("abc", false, "Enter a number");
  bad_real("", false, "Enter a number");
  bad_real("1.5e", false, "exponent");
  bad_real("1.5 x", false, "not a number");
  bad_real("1.2.3", false, "not a number");

  integer(integer_mode(NP_Y_HEX, NP_Y_TWOS, 16), "FFFF", 0, 0xffff);
  integer(integer_mode(NP_Y_HEX, NP_Y_TWOS, 16), "1F h", 0, 0x1f);
  integer(integer_mode(NP_Y_HEX, NP_Y_TWOS, 16), "1b", 0, 0x1b); /* b is a digit here */
  integer(integer_mode(NP_Y_DEC, NP_Y_TWOS, 8), "-128", 0, 0x80);
  integer(integer_mode(NP_Y_DEC, NP_Y_TWOS, 8), "127 d", 0, 0x7f);
  integer(integer_mode(NP_Y_DEC, NP_Y_ONES, 8), "-127", 0, 0x80);
  integer(integer_mode(NP_Y_DEC, NP_Y_ONES, 8), "-0", 0, 0xff);
  integer(integer_mode(NP_Y_DEC, NP_Y_UNSIGNED, 8), "255", 0, 0xff);
  integer(integer_mode(NP_Y_OCT, NP_Y_TWOS, 12), "7777", 0, 0xfff);
  integer(integer_mode(NP_Y_BIN, NP_Y_TWOS, 4), "1 0 1 1", 0, 0xb);
  integer(integer_mode(NP_Y_HEX, NP_Y_TWOS, 128), "FEDCBA9876543210FEDCBA9876543210",
          UINT64_C(0xFEDCBA9876543210), UINT64_C(0xFEDCBA9876543210));
  integer(integer_mode(NP_Y_DEC, NP_Y_TWOS, 128), "-1", UINT64_MAX, UINT64_MAX);
  /* Word size 64, the HP-16C's largest: the limit and the half-word sit on the
     64-bit boundary of the two-half arithmetic, in every complement mode. */
  integer(integer_mode(NP_Y_HEX, NP_Y_TWOS, 64), "FFFFFFFFFFFFFFFF", 0, UINT64_MAX);
  integer(integer_mode(NP_Y_HEX, NP_Y_UNSIGNED, 64), "8000000000000000", 0, UINT64_C(0x8000000000000000));
  integer(integer_mode(NP_Y_OCT, NP_Y_TWOS, 64), "1777777777777777777777", 0, UINT64_MAX);
  integer(integer_mode(NP_Y_BIN, NP_Y_TWOS, 64),
          "1000000000000000000000000000000000000000000000000000000000000001", 0,
          UINT64_C(0x8000000000000001));
  integer(integer_mode(NP_Y_DEC, NP_Y_TWOS, 64), "9223372036854775807", 0, UINT64_C(0x7FFFFFFFFFFFFFFF));
  integer(integer_mode(NP_Y_DEC, NP_Y_TWOS, 64), "-9223372036854775808", 0, UINT64_C(0x8000000000000000));
  integer(integer_mode(NP_Y_DEC, NP_Y_TWOS, 64), "-1", 0, UINT64_MAX);
  integer(integer_mode(NP_Y_DEC, NP_Y_TWOS, 64), "-2", 0, UINT64_MAX - 1);
  integer(integer_mode(NP_Y_DEC, NP_Y_ONES, 64), "-9223372036854775807", 0, UINT64_C(0x8000000000000000));
  integer(integer_mode(NP_Y_DEC, NP_Y_ONES, 64), "-0", 0, UINT64_MAX);
  integer(integer_mode(NP_Y_DEC, NP_Y_ONES, 64), "-1", 0, UINT64_MAX - 1);
  integer(integer_mode(NP_Y_DEC, NP_Y_UNSIGNED, 64), "18446744073709551615", 0, UINT64_MAX);
  bad_integer(integer_mode(NP_Y_HEX, NP_Y_TWOS, 64), "10000000000000000", "64-bit");
  bad_integer(integer_mode(NP_Y_OCT, NP_Y_TWOS, 64), "2000000000000000000000", "64-bit");
  bad_integer(integer_mode(NP_Y_DEC, NP_Y_TWOS, 64), "9223372036854775808", "64-bit");
  bad_integer(integer_mode(NP_Y_DEC, NP_Y_TWOS, 64), "-9223372036854775809", "64-bit");
  bad_integer(integer_mode(NP_Y_DEC, NP_Y_ONES, 64), "-9223372036854775808", "64-bit");
  bad_integer(integer_mode(NP_Y_DEC, NP_Y_UNSIGNED, 64), "18446744073709551616", "64-bit");
  /* The message names the complement mode only where the mode is the limit. */
  bad_integer(integer_mode(NP_Y_HEX, NP_Y_TWOS, 8), "100", "8-bit word size.");
  bad_integer(integer_mode(NP_Y_DEC, NP_Y_UNSIGNED, 8), "256", "8-bit word size.");
  bad_integer(integer_mode(NP_Y_DEC, NP_Y_TWOS, 8), "128", "8-bit word size in this complement mode.");
  bad_integer(integer_mode(NP_Y_DEC, NP_Y_TWOS, 8), "300", "8-bit word size in this complement mode.");
  /* Past 64 bits (16C+ words): carries between the halves, and the 128-bit edge. */
  integer(integer_mode(NP_Y_HEX, NP_Y_TWOS, 65), "1FFFFFFFFFFFFFFFF", 1, UINT64_MAX);
  integer(integer_mode(NP_Y_DEC, NP_Y_TWOS, 65), "-1", 1, UINT64_MAX);
  integer(integer_mode(NP_Y_DEC, NP_Y_UNSIGNED, 65), "18446744073709551616", 1, 0);
  integer(integer_mode(NP_Y_DEC, NP_Y_TWOS, 65), "-18446744073709551616", 1, 0);
  integer(integer_mode(NP_Y_DEC, NP_Y_UNSIGNED, 128), "340282366920938463463374607431768211455",
          UINT64_MAX, UINT64_MAX);
  integer(integer_mode(NP_Y_DEC, NP_Y_TWOS, 128), "-170141183460469231731687303715884105728",
          UINT64_C(0x8000000000000000), 0);
  bad_integer(integer_mode(NP_Y_DEC, NP_Y_UNSIGNED, 128), "340282366920938463463374607431768211456",
              "128-bit");
  bad_integer(integer_mode(NP_Y_DEC, NP_Y_UNSIGNED, 128), "999999999999999999999999999999999999999999",
              "128-bit");
  bad_integer(integer_mode(NP_Y_HEX, NP_Y_TWOS, 16), "10000", "16-bit");
  bad_integer(integer_mode(NP_Y_HEX, NP_Y_TWOS, 16), "1F d", "HEX mode, not DEC");
  bad_integer(integer_mode(NP_Y_HEX, NP_Y_TWOS, 16), "-1", "DEC mode");
  bad_integer(integer_mode(NP_Y_DEC, NP_Y_TWOS, 8), "-129", "8-bit");
  bad_integer(integer_mode(NP_Y_DEC, NP_Y_TWOS, 8), "128", "8-bit");
  bad_integer(integer_mode(NP_Y_DEC, NP_Y_ONES, 8), "-128", "8-bit");
  bad_integer(integer_mode(NP_Y_DEC, NP_Y_UNSIGNED, 8), "-1", "unsigned");
  bad_integer(integer_mode(NP_Y_BIN, NP_Y_TWOS, 8), "102", "not a BIN digit");
  bad_integer(integer_mode(NP_Y_OCT, NP_Y_TWOS, 8), "8", "not a OCT digit");
  printf("parsers %s\n", failures ? "FAIL" : "PASS");
}

static np_app *a;
static void key(int code) {
  sim_key(a->sim, code, true);
  sim_advance(a->sim, 4000);
  sim_key(a->sim, code, false);
  sim_advance(a->sim, 60000);
}
static void keys(const int *seq) {
  for (; *seq; seq++)
    key(*seq);
}
static const char *lcd(void) {
  static char out[64];
  const char *p = np_display_text(a);
  while (*p == ' ')
    p++;
  snprintf(out, sizeof out, "%s", p);
  size_t n = strlen(out);
  while (n && out[n - 1] == ' ')
    out[--n] = 0;
  return out;
}
static bool open_model(const char *root, const char *id) {
  char path[1024];
  snprintf(path, sizeof path, "%s/%s-adaptive/%s.kml", root, id, id);
  a = np_open(path);
  current = id;
  if (!a) {
    check(false, "open");
    return false;
  }
  sim_advance(a->sim, 200000);
  if (id[0] == '1') { /* Voyagers start switched off */
    key(41);
    key(35); /* clear Pr Error (Continuous Memory reset) */
  }
  return true;
}
static bool set(char kind, const char *label, const char *text) {
  char why[160];
  bool ok = np_register_set(a, kind, label, text, why, sizeof why);
  if (!ok) {
    char what[256];
    snprintf(what, sizeof what, "Set %s to \"%s\": %s", label, text, why);
    check(false, what);
  }
  return ok;
}
static void refused(char kind, const char *label, const char *text, const char *reason) {
  char why[160] = "";
  char *before = np_register_fields(a);
  bool ok = np_register_set(a, kind, label, text, why, sizeof why);
  char *after = np_register_fields(a);
  char what[256];
  snprintf(what, sizeof what, "Set %s to \"%s\" should fail with \"%s\", got \"%s\"", label, text,
           reason, why);
  check(!ok && strstr(why, reason) && !strcmp(before, after), what);
  free(before);
  free(after);
}
static void field(char kind, const char *label, const char *value) {
  char *fields = np_register_fields(a), want[128];
  snprintf(want, sizeof want, "%c\t%s\t%s\n", kind, label, value);
  char what[200];
  snprintf(what, sizeof what, "report shows %c %s = %s", kind, label, value);
  check(fields && (strstr(fields, want) == fields || (strstr(fields, want) && strstr(fields, want)[-1] == '\n')), what);
  free(fields);
}
static void shows(const char *expected, const char *what) {
  char text[200];
  snprintf(text, sizeof text, "%s: LCD [%s], expected [%s]", what, lcd(), expected);
  check(!strcmp(lcd(), expected), text);
}
static void mask_matches(void) {
  char *fields = np_register_fields(a), *mask = np_register_writable(a);
  size_t lines = 0;
  for (char *p = fields; p && *p; p++)
    lines += *p == '\n';
  check(mask && strlen(mask) == lines, "one writable mark per record");
  free(fields);
  free(mask);
}

static void voyager_15c(const char *root) {
  if (!open_model(root, "15c")) return;
  int before = failures;
  mask_matches();
  if (set('R', "R0", "-3e-7")) {
    keys((int[]){45, 47, 0}); /* RCL 0 */
    shows("-3.0000  -07", "RCL 0 after Set");
  }
  if (set('S', "Y", "1,234.5")) {
    key(34); /* x<>y */
    shows("1,234.5000", "x<>y after Set Y");
  }
  /* An idle X is the register: Set shows it on the LCD too. */
  if (set('S', "X", "-2.5")) {
    shows("-2.5000", "LCD after Set X");
    field('S', "X", "-2.5000");
    key(34);
    shows("-3.0000  -07", "x<>y after Set X");
    key(34);
  }
  key(37); /* digit entry: X is the display */
  refused('S', "X", "5", "can't be changed");
  key(36);
  set('S', "Last X", "42");
  keys((int[]){43, 36, 0}); /* g LSTx */
  shows("42.0000", "LSTx after Set Last X");
  set('F', "1", "1");
  field('F', "1", "1");
  set('F', "1", "0");
  field('F', "1", "0");
  /* Flag 8 is changed by the calculator's own SF 8 / CF 8 (flags_15c). */
  refused('R', "R0", "1e100", "Out of range");
  refused('R', "R0", "12abc", "not a number");
  refused('R', "R99", "1", "no longer shows");
  char *clip = np_register_clipboard(a);
  check(clip && strstr(clip, "Stack and Registers") && strstr(clip, "\r\nStack\r\n") &&
            strstr(clip, "\r\nFlags\r\n") && strstr(clip, "\r\nRegisters\r\n") &&
            strstr(clip, "\r\n  n (Σ) (R2)   0.0000\r\n") && strstr(clip, "\r\n  R0           -3.0000") && strstr(clip, "  Set: none") ,
        "clipboard text");
  if (clip && failures != before) fputs(clip, stderr);
  free(clip);
  set('F', "9", "1");
  clip = np_register_clipboard(a);
  check(clip && strstr(clip, "  Set: 9\r\n"), "clipboard lists set flags");
  free(clip);
  np_close(a);
  printf("15c Set %s\n", before == failures ? "PASS" : "FAIL");
}

static void voyager_16c(const char *root) {
  if (!open_model(root, "16c")) return;
  int before = failures;
  keys((int[]){24, 38, 47, 42, 44, 23, 0}); /* DEC 20 f WSIZE, HEX */
  if (set('R', "R2", "ABCDE")) { /* crosses a physical word */
    keys((int[]){45, 38, 0});
    shows("AbCdE h", "RCL 2 after Set, 20-bit word");
  }
  refused('R', "R2", "100000", "20-bit");
  refused('R', "R2", "1.5", "not a HEX digit");
  if (set('R', "R3", "12345")) {
    keys((int[]){45, 39, 0});
    shows("12345 h", "RCL 3 beside an unaligned neighbor");
    keys((int[]){45, 38, 0});
    shows("AbCdE h", "R2 unchanged by Set R3");
  }
  set('R', "I", "3");
  keys((int[]){45, 32, 0}); /* RCL I */
  shows("3 h", "RCL I after Set I");
  keys((int[]){24, 18, 42, 44, 0}); /* DEC 8 f WSIZE */
  if (set('R', "R1", "-5")) {
    keys((int[]){45, 37, 0});
    shows("-5 d", "RCL 1 after Set, 8-bit two's complement");
  }
  refused('R', "R1", "-129", "8-bit");
  if (set('S', "Y", "-7")) {
    key(34);
    shows("-7 d", "x<>y after Set Y, integer mode");
  }
  keys((int[]){24, 29, 27, 42, 44, 0}); /* DEC 64 f WSIZE: a word spans two registers' nibbles */
  if (set('R', "R1", "-2")) {
    keys((int[]){45, 37, 0});
    shows("-2 d", "RCL 1 after Set, 64-bit two's complement");
  }
  refused('R', "R1", "9223372036854775808", "64-bit");
  np_close(a);
  printf("16c Set %s\n", before == failures ? "PASS" : "FAIL");
}

static void voyager_12c(const char *root) {
  if (!open_model(root, "12c")) return;
  int before = failures;
  if (set('R', "n", "360")) {
    keys((int[]){45, 11, 0}); /* RCL n */
    shows("360.00", "RCL n after Set");
  }
  if (set('R', "FV", "-1500.25")) {
    keys((int[]){45, 15, 0});
    shows("-1,500.25", "RCL FV after Set");
  }
  np_close(a);
  printf("12c Set %s\n", before == failures ? "PASS" : "FAIL");
}

static void coconut(const char *root) {
  if (!open_model(root, "41cv")) return;
  int before = failures;
  key(44); /* clear the entry */
  mask_matches();
  if (set('R', "R01", "7")) {
    keys((int[]){34, 82, 72, 0}); /* RCL 01 */
    shows("7.0000", "RCL 01 after Set");
  }
  if (set('R', "R00", "\"ABC\"")) {
    field('R', "R00", "\"ABC\"");
    keys((int[]){34, 82, 82, 0}); /* RCL 00 */
    shows("ABC", "RCL 00 shows ALPHA data");
  }
  refused('R', "R00", "\"ABCDEFG\"", "six");
  set('F', "01", "1");
  field('F', "01", "1");
  if (set('S', "Y", "2.5")) {
    key(21); /* x<>y */
    shows("2.5000", "x<>y after Set Y");
  }
  key(21); /* back */
  if (set('S', "X", "9.75")) {
    shows("9.7500", "LCD after Set X");
    key(21);
    shows("2.5000", "x<>y after Set X");
  }
  key(72); /* digit entry: X is the display, not a register */
  refused('S', "X", "5", "can't be changed");
  np_close(a);
  printf("41cv Set %s\n", before == failures ? "PASS" : "FAIL");
}

static void legacy(const char *root) {
  if (!open_model(root, "25")) return;
  int before = failures;
  if (set('R', "R1", "8")) {
    keys((int[]){24, 62, 0}); /* RCL 1 */
    shows("8.00", "25 RCL 1 after Set");
  }
  np_close(a);
  if (!open_model(root, "35")) return;
  if (set('S', "Y", "4.5")) {
    key(33); /* roll down */
    shows("4.5", "35 roll down after Set Y");
  }
  refused('S', "Last X", "1", "can't be changed");
  np_close(a);
  if (!open_model(root, "67")) return;
  set('F', "2", "1");
  field('F', "2", "1");
  set('R', "A", "-1");
  field('R', "A", "-1.00");
  np_close(a);
  printf("25, 35, 67 Set %s\n", before == failures ? "PASS" : "FAIL");
}

/* Flags do what SF/CF do. */
static uint64_t ram_at(unsigned address) {
  uint64_t v = 0;
  sim_read_ram(a->sim, address, &v);
  return v;
}
static uint64_t status_bits(void) {
  chip_t *chip = sim_get_next_chip(a->sim, NULL);
  uint64_t v = 0;
  sim_read_register(a->sim, chip, sim_find_register(a->sim, chip, "s"), 0, &v);
  return v;
}
static void table_line(int flag, char kind, const char *tip_part, bool ask_set, bool ask_clear) {
  char *t = np_flag_table(a), what[200], head[16];
  snprintf(head, sizeof head, "%d\t%c\t", flag, kind);
  char *line = NULL;
  for (char *p = t; p && *p; p = strchr(p, '\n') + 1) {
    if (!strncmp(p, head, strlen(head))) {
      line = p;
      break;
    }
    if (!strchr(p, '\n'))
      break;
  }
  snprintf(what, sizeof what, "flag %d: kind %c, tooltip has \"%s\", questions %d/%d", flag, kind,
           tip_part, ask_set, ask_clear);
  bool ok = line != NULL;
  if (ok) {
    char copy[2048];
    snprintf(copy, sizeof copy, "%.*s", (int)(strchr(line, '\n') - line), line);
    char *f[5] = {0};
    int n = 0;
    for (char *q = copy; n < 5 && q; n++) {
      f[n] = q;
      q = strchr(q, '\t');
      if (q)
        *q++ = 0;
    }
    ok = n == 5 && strstr(f[2], tip_part) && (*f[3] != 0) == ask_set && (*f[4] != 0) == ask_clear;
  }
  check(ok, what);
  free(t);
}
static void flags_15c(const char *root) {
  int before_failures = failures;
  if (!open_model(root, "15c"))
    return;
  table_line(0, 'U', "User Flag", false, false);
  table_line(8, 'E', "Complex mode", true, true);
  table_line(9, 'E', "blinks", true, true);
  char q[512];
  check(np_flag_question(a, 8, true, q, sizeof q) && strstr(q, "imaginary") && strstr(q, "Set flag 8?"),
        "the flag 8 question says what SF 8 does");
  /* 1 ENTER, then set flag 8: Complex mode and its five registers, as g SF 8;
     the stack lift stays disabled, so 2 still replaces the copy of 1 in X. */
  keys((int[]){37, 36, 0});
  uint64_t before = ram_at(0x15);
  if (set('F', "8", "1")) {
    check(status_bits() & 8, "flag 8 set: status bit 3");
    check(((ram_at(0x15) >> 48) & 255) == ((before >> 48) & 255) + 5, "five registers for the imaginary stack");
    field('F', "8", "1");
  }
  keys((int[]){38, 0});
  check(ram_at(0) >> 48 == 1 && ram_at(1) == 0, "the stack did not lift: Y 1, Z 0");
  key(36); /* ENTER ends the entry */
  if (set('F', "8", "0"))
    check(!(status_bits() & 8) && ram_at(0x15) == before, "flag 8 cleared: memory as before");
  /* Flag 9: the display blinks, and clearing it stops. */
  if (set('F', "9", "1"))
    check((ram_at(0x1a) >> 17) & 1, "flag 9 set");
  if (set('F', "9", "0"))
    check(!((ram_at(0x1a) >> 17) & 1), "flag 9 cleared while blinking");
  /* During digit entry the keys would mean something else: refused. */
  key(37);
  refused('F', "8", "1", "idle and showing X");
  key(36);
  /* No room for the imaginary stack: the calculator's own Error 10. */
  keys((int[]){29, 39, 42, 23, 24, 0}); /* 63 DIM (i) */
  char why[256] = "";
  check(!np_register_set(a, 'F', "8", "1", why, sizeof why) && strstr(why, "Error 10") &&
            !(status_bits() & 8),
        "SF 8 without room is refused with the calculator's Error 10");
  /* A plain user flag is just the bit, whatever the calculator shows. */
  key(35); /* clear Error 10 */
  key(37);
  if (set('F', "3", "1"))
    check((ram_at(0x1a) >> 11) & 1, "flag 3 written during entry");
  shows("1", "digit entry continues");
  printf("15c flags %s\n", failures > before_failures ? "FAIL" : "PASS");
}
static void flags_16c(const char *root) {
  int before_failures = failures;
  if (!open_model(root, "16c"))
    return;
  table_line(2, 'U', "User Flag", false, false);
  table_line(3, 'E', "Leading zeros", true, true);
  keys((int[]){37, 36, 0}); /* 1 ENTER */
  if (set('F', "3", "1"))
    shows("0001 h", "leading zeros shown, as after g SF 3");
  keys((int[]){38, 0});
  check((ram_at(0) & 0xff) == 1 && (ram_at(1) & 0xff) == 0, "the 16C stack did not lift");
  key(35);
  if (set('F', "3", "0"))
    check(!((ram_at(6) >> 27) & 1), "flag 3 cleared");
  printf("16c flags %s\n", failures > before_failures ? "FAIL" : "PASS");
}
static void flags_41(const char *root) {
  int before_failures = failures;
  char path[1024];
  snprintf(path, sizeof path, "%s/41cv-adaptive/41cv.kml", root);
  a = np_open(path);
  current = "41cv flags";
  if (!a) {
    check(false, "open");
    return;
  }
  sim_advance(a->sim, 200000);
  key(44); /* MEMORY LOST */
  table_line(5, 'U', "User Flag", false, false);
  table_line(11, 'E', "Automatic execution", true, false);
  table_line(28, 'E', "radix", true, true);
  table_line(48, 'I', "ALPHA mode", true, true);
  char q[768];
  check(np_flag_question(a, 48, true, q, sizeof q) && strstr(q, "internal use"),
        "flag 48 is described as internal");
  check(!np_flag_question(a, 5, true, q, sizeof q), "no question for a user flag");
  /* Flags 11-20 survive the redraw (switching off and on cleared them). */
  for (int f = 11; f <= 20; f++) {
    char label[16];
    snprintf(label, sizeof label, "%02d", f);
    set('F', label, "1");
  }
  if (set('F', "28", "0"))
    shows("0,0000", "the radix follows flag 28 at once");
  uint64_t flags = ram_at(14);
  int kept = 0;
  for (int f = 11; f <= 20; f++)
    kept += (flags >> (55 - f)) & 1;
  check(kept == 10, "flags 11-20 kept by the redraw");
  set('F', "28", "1");
  /* During digit entry the flag changes and the entry goes on. */
  key(72);
  if (set('F', "29", "0"))
    shows("1_", "digit entry not ended by a flag change");
  printf("41cv flags %s\n", failures > before_failures ? "FAIL" : "PASS");
}

/* Set without a change, on the text as displayed (rounded in FIX 4), keeps every digit. */
static void unchanged(const char *root) {
  static const struct { char kind; const char *label, *value; } rows[] = {
    {'S', "X", "2.718281828"}, {'R', "R0", "3.141592654"}};
  if (!open_model(root, "15c")) return;
  for (int i = 0; i < 2; i++) {
    char start[32], text[64] = "";
    if (!set(rows[i].kind, rows[i].label, rows[i].value)) continue;
    snprintf(start, sizeof start, "\n%c\t%s\t", rows[i].kind, rows[i].label);
    char *fields = np_register_fields(a), *value = fields ? strstr(fields, start) : NULL;
    if (value) sscanf(value + strlen(start), "%63[^\n]", text);
    free(fields);
    check(*text && strlen(text) < strlen(rows[i].value), "the value is shown rounded");
    set(rows[i].kind, rows[i].label, text);
  }
  keys((int[]){42, 17, 19, 0}); /* f FIX 9 */
  check(!strcmp(lcd(), "2.718281828"), "Set without a change rounded X");
  keys((int[]){45, 47, 0}); /* RCL 0 */
  check(!strcmp(lcd(), "3.141592654"), "Set without a change rounded R0");
  np_close(a);
}

/* Every RPN model: a value that Set accepts is the one the calculator goes on with. */
static void host(const char *text) {
  for (; *text; text++) {
    np_key(a, *text, true);
    sim_advance(a->sim, 4000);
    np_key(a, *text, false);
    sim_advance(a->sim, 60000);
  }
}
static bool power_switch(int *sw, int *off, int *on) {
  for (*sw = 0; *sw < KML_MAX_SWITCH; ++*sw)
    if (np_power_switch(a->sim, *sw, off, on))
      return true;
  return false;
}
static void power(bool on) {
  int sw, o, n;
  if (power_switch(&sw, &o, &n))
    sim_set_switch(a->sim, (uint8_t)sw, (uint8_t)(on ? n : o));
  else {
    const np_keymap_layout *layout = np_keymap_find(a->kml->model);
    for (unsigned i = 0; layout && i < layout->count; i++)
      if (!strcmp(layout->keys[i].legend, "ON"))
        key(layout->keys[i].code);
  }
  sim_advance(a->sim, 200000);
}
static void start(const char *root, const char *id) {
  char path[1024];
  snprintf(path, sizeof path, "%s/%s-adaptive/%s.kml", root, id, id);
  a = np_open(path);
  current = id;
  if (!a) {
    check(false, "open");
    exit(1);
  }
  sim_advance(a->sim, 200000);
  if (!*lcd())
    power(true);
  host("\b\b");   /* Pr Error, MEMORY LOST */
}
/* The number the display starts with, separators left out; the HP-16C's are hexadecimal, of the same digits. */
static double number_shown(const char *text) {
  char plain[64];
  size_t n = 0;
  for (; *text && *text != ' ' && n < sizeof plain - 1; text++)
    if (*text != ',')
      plain[n++] = *text;
  plain[n] = 0;
  return atof(plain);
}
static void adds(double expected, const char *what) {
  host("+");
  char text[160];
  snprintf(text, sizeof text, "%s: + shows [%s], not %g", what, lcd(), expected);
  check(number_shown(lcd()) == expected, text);
}
static double listed(char kind, const char *label) {
  char *fields = np_register_fields(a), start[64];
  snprintf(start, sizeof start, "\n%c\t%s\t", kind, label);
  char *p = fields ? strstr(fields, start) : NULL;
  if (!p && fields && !strncmp(fields, start + 1, strlen(start + 1)))
    p = fields - 1;
  char value[64] = "?";
  if (p)
    sscanf(p + strlen(start), "%63[^\n]", value);
  free(fields);
  return *value == '?' ? -1 : number_shown(value);
}
static uint64_t cpu_word(const char *name) {
  chip_t *chip = sim_get_next_chip(a->sim, NULL);
  uint64_t v = 0;
  int r = sim_find_register(a->sim, chip, (char *)name);
  check(r >= 0 && sim_read_register(a->sim, chip, r, 0, &v), name);
  return v;
}
/* The words of the HP-55 and 65 that X is not in: the status, whatever Set writes. */
static uint64_t status_word(void) {
  if (!strcmp(current, "55"))
    return cpu_word("c");
  uint64_t m = cpu_word("m"), c = cpu_word("c");
  return m >> 12 ? c : c >> 12 || m ? m : c;
}
static bool zero_status;   /* RAD and DSP 0 on the HP-65 */
static bool try_set(char kind, const char *label, const char *text, char *why, size_t size) {
  bool status = !strcmp(current, "55") || !strcmp(current, "65");
  uint64_t before = status ? status_word() : 0;
  bool ok = np_register_set(a, kind, label, text, why, size);
  if (status && strcmp(label, "Last X"))
    check(status_word() == before && (before || zero_status), "the status word is untouched");
  return ok;
}
/* The HP-65 in RAD with DSP 0: its status word is zero, as X can be. */
static void zero_status_65(const char *root) {
  static const struct {
    const char *name;
    int keys[8];
  } modes[] = {{"RAD DSP 0", {35, 42, 21, 82}}, {"DSP 0 RAD", {21, 82, 35, 42}}, {"RAD DSP 0 RAD", {35, 42, 21, 82, 35, 42}}};
  static const struct {
    const char *keys;
    double y, x;
  } entries[] = {{"4\r3\r", 3, 3}, {"4\r3", 4, 3}, {"4\r1\r2+", 4, 3}, {"4\r0", 4, 0}, {"4\r3\r3-", 4, 0}};
  int before = failures, set = 0, refused = 0;
  char why[200], what[240];
  zero_status = true;
  for (size_t m = 0; m < sizeof modes / sizeof *modes; m++)
    for (size_t e = 0; e < sizeof entries / sizeof *entries; e++) {
      for (int prgm = 0; prgm < 2; prgm++) {
        start(root, "65");
        for (int i = 0; modes[m].keys[i]; i++)
          key(modes[m].keys[i]);
        host(entries[e].keys);
        if (prgm) {
          sim_set_switch(a->sim, 1, 1);
          sim_advance(a->sim, 200000 + 1999 * (int)e);
        }
        snprintf(what, sizeof what, "%s, entry %d%s: X listed as %g", modes[m].name, (int)e, prgm ? ", PRGM" : "", listed('S', "X"));
        check(listed('S', "X") == entries[e].x, what);
        bool ok = try_set('S', "X", "5", why, sizeof why);
        check(ok || (!entries[e].x && strstr(why, "can't be changed")), "Set X");
        set += ok;
        refused += !ok;
        if (prgm) {
          sim_set_switch(a->sim, 1, 0);
          sim_advance(a->sim, 200000);
        }
        snprintf(what, sizeof what, "%s, entry %d%s", modes[m].name, (int)e, prgm ? ", PRGM" : "");
        adds(entries[e].y + (ok ? 5 : entries[e].x), what);
        np_close(a);
      }
      start(root, "65");
      for (int i = 0; modes[m].keys[i]; i++)
        key(modes[m].keys[i]);
      host(entries[e].keys);
      power(false);
      snprintf(what, sizeof what, "%s, entry %d, off: X listed as %g", modes[m].name, (int)e, listed('S', "X"));
      check(listed('S', "X") == entries[e].x, what);
      np_close(a);
    }
  zero_status = false;
  printf("65 with a zero status word (%d set, %d refused) %s\n", set, refused, failures > before ? "FAIL" : "PASS");
}
/* Set in PRGM, and in the HP-55's TIMER: back in RUN the calculator goes on with it, or it was refused. */
static void program_modes(const char *root) {
  static const struct {
    const char *id;
    int sw, position, run;   /* no switch: g P/R */
  } modes[] = {{"55", 1, 1, 2}, {"55", 1, 0, 2}, {"65", 1, 1, 0}, {"25", 1, 0, 1}, {"25c", 1, 0, 1}, {"29c", 1, 0, 1}, {"19c", 0, 1, 2},
               {"33c", 1, 0, 1}, {"33e", 1, 0, 1}, {"34c", 1, 0, 1}, {"67", 1, 0, 1}, {"97", 2, 0, 1}, {"95c", 2, 0, 1},
               {"38c", -1, 0, 0}, {"38e", -1, 0, 0}};
  static const char *const rows[] = {"T", "Z", "Y", "X"}, *const values[] = {"1000", "200", "30", "4"};
  static const char *const entries[] = {"4\r3\r", "4\r3", "4\r1\r2+"};
  for (size_t m = 0; m < sizeof modes / sizeof *modes; m++) {
    int before = failures;
    bool timer = !strcmp(modes[m].id, "55") && !modes[m].position;
    char why[200], what[240];
    for (int round = 0; round < (!strcmp(modes[m].id, "65") ? 12 : 3); round++) {
      start(root, modes[m].id);
      host(entries[round % 3]);
      char run[64];
      snprintf(run, sizeof run, "%s", lcd());
      for (int back = 0; back < 2; back++) {
        if (modes[m].sw >= 0)
          sim_set_switch(a->sim, (uint8_t)modes[m].sw, (uint8_t)(back ? modes[m].run : modes[m].position));
        else {
          key(25);
          key(41);
        }
        sim_advance(a->sim, 200000 + 1999 * round);
        if (back)
          break;
        check(strcmp(run, lcd()) != 0, "the display changes with the mode");
        if (!timer)
          check(listed('S', "X") == 3, "X is listed in PRGM");
        for (int i = 0; i < 4; i++) {
          bool ok = timer && i == 3 ? np_register_set(a, 'S', "X", "4", why, sizeof why) : try_set('S', rows[i], values[i], why, sizeof why);
          snprintf(what, sizeof what, "Set %s in PRGM or TIMER: %s", rows[i], ok ? "accepted" : why);
          check(ok == !(timer && i == 3), what);
          if (ok)
            check(listed('S', rows[i]) == atof(values[i]), "it is listed as set");
        }
      }
      double x = timer ? 3 : 4;
      adds(30 + x, "X and Y as set in PRGM or TIMER");
      adds(230 + x, "Z as set in PRGM or TIMER");
      adds(1230 + x, "T as set in PRGM or TIMER");
      np_close(a);
    }
    printf("%s Set in %s %s\n", modes[m].id, timer ? "TIMER" : "PRGM", failures > before ? "FAIL" : "PASS");
  }
}
static void every_model(const char *root) {
  static const struct {
    const char *id;
    int last_x[2];   /* the keys that recall Last X */
  } models[] = {{"55", {31, 34}}, {"65", {35, 82}}, {"25", {14, 73}}, {"25c", {14, 73}}, {"32e", {15, 13}}, {"33c", {14, 73}},
                {"33e", {14, 73}}, {"34c", {25, 72}}, {"38c", {25, 31}}, {"38e", {25, 31}}, {"91", {44, -41}}, {"92", {41, -21}},
                {"35", {0}}, {"45", {15, 82}}, {"67", {35, 82}}, {"70", {0}}, {"80", {0}}, {"97", {16, -63}}, {"95c", {61, 65}},
                {"21", {0}}, {"22", {0}}, {"27", {14, 73}}, {"29c", {14, 73}}, {"19c", {16, 63}}, {"31e", {25, 24}}, {"37e", {0}},
                {"10c", {42, 36}}, {"11c", {43, 36}}, {"12c", {43, 36}}, {"15c", {43, 36}}, {"16c", {43, 36}},
                {"41c", {31, 83}}, {"41cv", {31, 83}}, {"41cx", {31, 83}}};
  static const char *const rows[] = {"T", "Z", "Y", "X"}, *const values[] = {"1000", "200", "30", "4"};
  for (size_t m = 0; m < sizeof models / sizeof *models; m++) {
    int before = failures, refusals = 0, kept = 0;
    char why[200], what[240];
    /* On, at several points of the ROM's display loop: the calculator itself adds up all four. */
    for (int round = 0; round < (!strcmp(models[m].id, "65") ? 12 : 2); round++) {
      start(root, models[m].id);
      host("4\r3\r");
      sim_advance(a->sim, 37 * round);
      for (int i = 0; i < 4; i++) {
        bool ok = try_set('S', rows[i], values[i], why, sizeof why);
        snprintf(what, sizeof what, "Set %s: %s", rows[i], ok ? "" : why);
        check(ok, what);
      }
      for (int i = 0; i < 4; i++) {
        snprintf(what, sizeof what, "%s is listed as set", rows[i]);
        check(listed('S', rows[i]) == atof(values[i]), what);
      }
      adds(34, "X and Y as set");
      check(listed('S', "X") == 34, "X is listed as calculated after the next key");
      adds(234, "Z as set");
      adds(1234, "T as set");
      np_close(a);
      /* While a number is being typed: the value set is used, or Set says that it cannot. */
      start(root, models[m].id);
      host("4\r3");
      sim_advance(a->sim, 37 * round);
      bool ok = try_set('S', "X", "5", why, sizeof why);
      if (!ok)
        check(strstr(why, "can't be changed") != NULL, why);
      adds(ok ? 9 : 7, ok ? "X set over a number being typed" : "a refused Set");
      np_close(a);
    }
    start(root, models[m].id);
    host("4\r3+");
    bool ok = np_register_set(a, 'S', "Last X", "55", why, sizeof why);
    if (models[m].last_x[0]) {
      check(ok, "Set Last X");
      key(models[m].last_x[0]);
      key(models[m].last_x[1]);
      snprintf(what, sizeof what, "Last X recalled as [%s]", lcd());
      check(number_shown(lcd()) == 55, what);
    } else if (ok) {
      snprintf(what, sizeof what, "no keys to check Last X with");
      check(false, what);
    }
    np_close(a);
    /* Off: every row, with a value of its own, is there when the calculator is on again, or is refused. */
    start(root, models[m].id);
    host("4\r3\r");
    int sw, o, n;
    bool led = power_switch(&sw, &o, &n);
    power(false);
    size_t count = 0;
    np_register_place *places = np_register_places(a, &count);
    char *mask = np_register_writable(a);
    bool *set_off = calloc(count + 1, sizeof *set_off);
    for (size_t i = 0; places && mask && set_off && i < count; i++) {
      const np_register_place *p = &places[i];
      if (!p->segments || (p->kind != 'S' && p->kind != 'R' && !(p->kind == 'F' && led)))
        continue;
      char text[16];
      snprintf(text, sizeof text, "%u", p->flag ? 1u : 11u + (unsigned)i);
      set_off[i] = try_set(p->kind, p->label, text, why, sizeof why);
      check(set_off[i] == (mask[i] == '1'), "the window knows whether Set can change it");
      if (!set_off[i])
        check(strstr(why, "must be on") != NULL, why);
      refusals += !set_off[i];
    }
    check(!*lcd(), "the calculator stays off");
    power(true);
    for (size_t i = 0; places && set_off && i < count; i++) {
      bool again = false;   /* the same register under a later label */
      for (size_t j = i + 1; j < count; j++)
        again |= set_off[j] && places[j].segment[0].ram == places[i].segment[0].ram &&
                 places[j].segment[0].address == places[i].segment[0].address && !places[i].flag;
      if (!set_off[i] || again)
        continue;
      double value = listed(places[i].kind, places[i].label), expected = places[i].flag ? 1 : 11 + (double)i;
      snprintf(what, sizeof what, "%s set to %g while off is %g when on", places[i].label, expected, value);
      check(value == expected, what);
      kept++;
    }
    free(places);
    free(mask);
    free(set_off);
    np_close(a);
    printf("%s Set, on and off (off: %d kept, %d refused) %s\n", models[m].id, kept, refusals, failures > before ? "FAIL" : "PASS");
  }
}

int main(int argc, char **argv) {
  if (argc != 2)
    return 2;
  parsers();
  voyager_15c(argv[1]);
  voyager_16c(argv[1]);
  voyager_12c(argv[1]);
  coconut(argv[1]);
  legacy(argv[1]);
  flags_15c(argv[1]);
  flags_16c(argv[1]);
  flags_41(argv[1]);
  unchanged(argv[1]);
  zero_status_65(argv[1]);
  program_modes(argv[1]);
  every_model(argv[1]);
  return failures != 0;
}
