/* SPDX-License-Identifier: GPL-2.0-or-later */
#include "app.h"
#include "firmware_open.h"
#include "state_io.h"
#include <string.h>
#include <stdlib.h>
#define CHECK(x)                                                               \
  do {                                                                         \
    if (!(x)) {                                                                \
      fprintf(stderr, "extended test line %d: %s\n", __LINE__, #x);            \
      np_close(a);                                                             \
      return 1;                                                                \
    }                                                                          \
  } while (0)
static void press(np_app *a, int k) {
  sim_key(a->sim, k, true);
  sim_advance(a->sim, 1000);
  sim_key(a->sim, k, false);
  sim_advance(a->sim, 3000);
}
static void clear(np_app *a) {
  press(a, 43);
  press(a, 35);
}
static void number(np_app *a, unsigned value) {
  const int keys[] = {47, 37, 38, 39, 27, 28, 29, 17, 18, 19};
  char text[20];
  snprintf(text, sizeof text, "%u", value);
  clear(a);
  for (char *p = text; *p; p++)
    press(a, keys[*p - '0']);
}
static void wordsize(np_app *a, unsigned bits) {
  number(a, bits == 64 ? 0 : bits);
  press(a, 42);
  press(a, 44);
}
static void display(np_app *a, char *out) {
  const int digits[] = {0x3f, 6, 0x5b, 0x4f, 0x66, 0x6d, 0x7d, 7, 0x7f, 0x6f};
  for (int i = 0; i < 11; i++) {
    out[i] = ' ';
    for (int j = 0; j < 10; j++)
      if ((a->display[i] & 0x7f) == digits[j])
        out[i] = '0' + j;
  }
  out[11] = 0;
}
/* Observe the LCD enable register directly across a key service interval.
   The stock 16C blanks at 0x00b0 and restores at 0x0b69; B7B7 replaced
   both instructions with NOPs. */
static bool lcd_blank_observed(np_app *a, int key) {
  chip_t *chip = NULL;
  int enable_reg = -1;
  for (chip_t *c = sim_get_next_chip(a->sim, NULL); c;
       c = sim_get_next_chip(a->sim, c))
    for (int r = 0; r < sim_get_reg_count(a->sim, c); r++)
      if (!strcmp(sim_get_register_info(a->sim, c, r)->name, "enable")) {
        chip = c;
        enable_reg = r;
      }
  if (!chip || enable_reg < 0)
    return false;
  bool blanked = false, restored = false;
  uint64_t v = 0;
  if (!sim_read_register(a->sim, chip, enable_reg, 0, &v) || v != 1)
    return false;
  sim_key(a->sim, key, true);
  for (int i = 0; i < 200 && !restored; i++) {
    sim_advance(a->sim, 8);
    sim_read_register(a->sim, chip, enable_reg, 0, &v);
    if (v == 0)
      blanked = true;
    else if (blanked)
      restored = true;
  }
  sim_key(a->sim, key, false);
  sim_advance(a->sim, 2000);
  sim_read_register(a->sim, chip, enable_reg, 0, &v);
  return blanked && restored && v == 1;
}

int main(int argc, char **argv) {
  if (argc != 2 && (argc != 3 || strcmp(argv[2], "--display-only")))
    return 2;
  np_app *a = np_test_open(argv[1]);
  if (!a)
    return 1;
  sim_advance(a->sim, 10000);
  press(a, 41);
  press(a, 35);
  press(a, 24); // ON, clear, DEC
  CHECK(!strcmp(np_display_text(a), "        0 d"));

  // Use the same digit-entry sequence for stock and extended firmware.
  press(a, 37); // 1
  CHECK(lcd_blank_observed(a, 38)); // 2
  CHECK(lcd_blank_observed(a, 39)); // 3
  puts("LCD blank/restore observed for keys 2 and 3");
  if (argc == 3) {
    np_close(a);
    return 0;
  }
  clear(a);
  const unsigned sizes[] = {16, 4, 8, 32, 57, 58, 59, 60, 61, 62, 63, 64};
  for (unsigned t = 0; t < sizeof(sizes) / sizeof(sizes[0]); t++) {
    unsigned bits = sizes[t], capacity = 1232 * 8 / (((bits + 3) / 4) * 4);
    wordsize(a, 64);
    number(a, capacity - 1);
    press(a, 44);
    press(a, 32); // index register
    wordsize(a, bits);
    press(a, 42);
    sim_key(a->sim, 47, true);
    sim_advance(a->sim, 30000);
    char text[12], expected[5];
    display(a, text);
    snprintf(expected, sizeof expected, "%04u", capacity);
    fprintf(stdout, "WSIZE %u MEM [%s] expected %s\n", bits, text, expected);
    CHECK(!strcmp(text + 7, expected));
    sim_key(a->sim, 47, false);
    sim_advance(a->sim, 10000);
    number(a, 5);
    press(a, 44);
    press(a, 31); // STO (i), final available register
    clear(a);
    press(a, 45);
    press(a, 31);
    display(a, text);
    CHECK(strchr(text, '5'));
    CHECK(np_state_save(a, "extended-test.nst"));
    number(a, 9);
    CHECK(np_state_restore(a, "extended-test.nst"));
    sim_advance(a->sim, 10000);
    display(a, text);
    CHECK(strchr(text, '5'));
    // Decimal conversion must work at every tested word size, including
    // the CE extension boundaries. Verify integer Y, not just a digit.
    number(a, 2);
    press(a, 36); // ENTER
    number(a, 3);
    press(a, 40); // +
    CHECK(!strcmp(np_display_text(a), "        5 d"));
    press(a, 36);
    uint64_t y;
    CHECK(sim_read_ram(a->sim, 0, &y) && y == 5);
  }
  wordsize(a, 16);
  press(a, 43);
  press(a, 31); // program mode
  press(a, 42);
  press(a, 33); // CLEAR PRGM
  press(a, 37);
  press(a, 42);
  sim_key(a->sim, 47, true);
  sim_advance(a->sim, 30000);
  char text[12];
  display(a, text);
  fprintf(stdout, "One program step MEM [%s]\n", text);
  CHECK(!strcmp(text + 7, "0612"));
  sim_key(a->sim, 47, false);
  sim_advance(a->sim, 10000);
  for (int i = 1; i < 999; i++)
    press(a, 37);
  display(a, text);
  fprintf(stdout, "Program line 999 [%s]\n", text);
  CHECK(strstr(text, "999"));
  press(a, 37);
  display(a, text);
  fprintf(stdout, "Program overflow [%s]\n", text);
  CHECK(strchr(text, '4'));
  remove("extended-test.nst");
  np_close(a);
  return 0;
}
