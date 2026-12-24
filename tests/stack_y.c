/* SPDX-License-Identifier: GPL-2.0-or-later */
#include "dm_keys.h"
#include "stack_y.h"
#include "dm_font.h"
#include "firmware.h"
#include <inttypes.h>
#include <stdio.h>
#include <stdlib.h>

#define CHECK(condition) do { \
  if (!(condition)) { \
    fprintf(stderr, "%s:%d: %s\n", __FILE__, __LINE__, #condition); \
    exit(1); \
  } \
} while (0)

enum {
  ON = 41, F = 42, G = 43, STO = 44, ENTER = 36, POINT = 48, CHS = 16, RUN_STOP = 31,
  EEX = 26, CLX = 35, FLOAT = 45, HEX = 23, DEC = 24, OCT = 25, BIN = 26
};
static const int key_digit[] = {47, 37, 38, 39, 27, 28, 29, 17, 18, 19,
                               11, 12, 13, 14, 15, 16};

static void digits(np_app *app, const char *text) {
  for (; *text; text++)
    press(app, key_digit[*text >= 'A' ? *text - 'A' + 10 : *text - '0']);
}

static np_app *open_model(const char *root, const char *model) {
  char path[1024];
  int len = snprintf(path, sizeof path, "%s/%s/%s.kml", root, model, model);
  CHECK(len > 0 && (size_t)len < sizeof path);
  np_app *app = np_open(path);
  if (!app) {
    fprintf(stderr, "%s: %s\n", path, np_open_error());
    exit(1);
  }
  press(app, ON);
  return app;
}

static np_y_register read_y(np_app *app, np_y_state *state) {
  np_y_register y;
  int address;
  CHECK(np_stack_y_idle(app));
  CHECK(np_stack_y_read(app->sim, state, &y, &address));
  CHECK(address == (state->model == NP_Y_10C ? 0xfc : 0x00));
  return y;
}

static void floating(const char *root, const char *model, np_y_model expected) {
  np_app *app = open_model(root, model);
  press(app, CLX);
  digits(app, "3");
  press(app, POINT);
  digits(app, "030521017");
  press(app, EEX);
  press(app, CHS);
  digits(app, "06");
  press(app, ENTER);
  press(app, F);
  if (expected != NP_Y_12C)
    press(app, key_digit[8]);  /* SCI */
  digits(app, expected == NP_Y_12C ? "0" : "6");
  np_y_state state;
  np_y_register y = read_y(app, &state);
  CHECK(state.model == expected);
  CHECK(!y.high && y.low == UINT64_C(0x03030521017994));
  np_dm_line line;
  np_y_line(&state, y, &line);
  CHECK(line.cell[1].mark == NP_DM_MARK_PERIOD);
  if (expected == NP_Y_12C) {
    CHECK(state.notation == NP_Y_FIX && state.places == 0);
    CHECK(line.cell[1].glyph == NP_DM_0 && line.cell[7].glyph == NP_DM_3);
    press(app, F);
    press(app, POINT);
    y = read_y(app, &state);
    CHECK(state.notation == NP_Y_SCI && state.places == 6);
    np_y_line(&state, y, &line);
  }
  CHECK(line.cell[1].glyph == NP_DM_3 && line.cell[7].glyph == NP_DM_1);
  CHECK(line.cell[8].glyph == NP_DM_MINUS && line.cell[10].glyph == NP_DM_6);
  if (expected == NP_Y_15C) {
    press(app, CHS);
    press(app, ENTER);
    y = read_y(app, &state);
    np_y_line(&state, y, &line);
    CHECK(line.cell[0].glyph == NP_DM_MINUS);
    press(app, G);
    press(app, RUN_STOP);
    y = read_y(app, &state);
    np_y_line(&state, y, &line);
    CHECK(state.program && line.cell[0].glyph == NP_DM_BLANK && line.cell[1].glyph == NP_DM_BLANK);
  }
  np_close(app);
}

static void word_size(np_app *app, const char *width) {
  press(app, DEC);
  digits(app, width);
  press(app, F);
  press(app, STO);
  press(app, HEX);
}

static void integer(const char *root) {
  np_app *app = open_model(root, "16c");
  word_size(app, "0");       /* HP-16C shorthand for 64 bits */
  digits(app, "ABCDEF1234567890");
  press(app, ENTER);
  uint64_t before, after;
  np_y_register value;
  CHECK(sim_read_ram(app->sim, 7, &before));
  np_y_state state;
  np_y_register y = read_y(app, &state);
  CHECK(sim_read_ram(app->sim, 7, &after) && before == after);
  CHECK(state.model == NP_Y_16C && state.word_size == 64);
  CHECK(!y.high && y.low == UINT64_C(0xabcdef1234567890));
  bool negative;
  CHECK(np_y_integer(&state, y, &value, &negative) && value.low == y.low && value.high == y.high && !negative);
  np_close(app);

  app = open_model(root, "16c");
  word_size(app, "8");
  digits(app, "FD");
  press(app, ENTER);
  static const struct {
    int key, base;
    unsigned marker, last_digit;
    uint64_t value;
  } bases[] = {
    {HEX, NP_Y_HEX, NP_DM_LOWER_H, NP_DM_D, 253},
    {DEC, NP_Y_DEC, NP_DM_LOWER_D, NP_DM_3, 3},
    {OCT, NP_Y_OCT, NP_DM_LOWER_O, NP_DM_5, 253},
    {BIN, NP_Y_BIN, NP_DM_LOWER_B, NP_DM_1, 253}
  };
  for (size_t i = 0; i < sizeof bases / sizeof *bases; i++) {
    press(app, bases[i].key);
    y = read_y(app, &state);
    CHECK(state.word_size == 8 && state.base == bases[i].base && !y.high && y.low == 253);
    CHECK(np_y_integer(&state, y, &value, &negative) && !value.high && value.low == bases[i].value);
    CHECK(negative == (bases[i].base == NP_Y_DEC));
    np_dm_line line;
    np_y_line(&state, y, &line);
    CHECK(line.cell[8].glyph == bases[i].last_digit);
    CHECK(line.cell[10].glyph == bases[i].marker && line.cell[10].mark == NP_DM_MARK_NONE);
  }
  press(app, DEC);
  for (int sign = 1; sign <= 3; sign++) {
    press(app, F);
    press(app, key_digit[sign]);
    y = read_y(app, &state);
    CHECK(np_y_integer(&state, y, &value, &negative));
    CHECK(!value.high && value.low == (sign == 3 ? 253u : (uint64_t)(sign + 1)));
    CHECK(negative == (sign != 3));
  }
  np_close(app);
}

static void floating_16c(const char *root) {
  np_app *app = open_model(root, "16c");
  digits(app, "2");
  press(app, ENTER);
  digits(app, "4");
  press(app, F);
  press(app, FLOAT);
  digits(app, "2");
  digits(app, "1");
  press(app, POINT);
  digits(app, "235");
  press(app, ENTER);
  np_y_state state;
  np_y_register y = read_y(app, &state);
  CHECK(state.model == NP_Y_16C && !state.integer);
  CHECK(state.notation == NP_Y_FIX && state.places == 2);
  CHECK(!y.high && y.low == UINT64_C(0x01235000000000));
  np_dm_line line;
  np_y_line(&state, y, &line);
  CHECK(line.cell[1].glyph == NP_DM_1 && line.cell[1].mark == NP_DM_MARK_PERIOD);
  CHECK(line.cell[2].glyph == NP_DM_2 && line.cell[3].glyph == NP_DM_4);
  np_close(app);
}

static void wide_integer(const char *root) {
  np_app *app = open_model(root, "16c");
  CHECK(np_firmware_select(app, "16c-plus"));
  press(app, ON);
  press(app, CLX);
  word_size(app, "128");
  digits(app, "ABCDEF1234567890FEDCBA9876543210");
  press(app, ENTER);
  np_y_state state;
  np_y_register y = read_y(app, &state);
  CHECK(state.integer && state.base == NP_Y_HEX && state.word_size == 128);
  CHECK(y.low == UINT64_C(0xfedcba9876543210));
  CHECK(y.high == UINT64_C(0xabcdef1234567890));
  np_dm_line line;
  np_y_line(&state, y, &line);
  CHECK(line.cell[1].glyph == NP_DM_7 && line.cell[8].glyph == NP_DM_0);
  CHECK(line.cell[10].glyph == NP_DM_LOWER_H && line.cell[10].mark == NP_DM_MARK_NONE);

  state.base = NP_Y_DEC;
  state.complement = NP_Y_TWOS;
  np_y_register magnitude;
  bool negative;
  CHECK(np_y_integer(&state, (np_y_register){0, UINT64_C(0x8000000000000000)}, &magnitude, &negative));
  CHECK(negative && !magnitude.low && magnitude.high == UINT64_C(0x8000000000000000));
  np_y_line(&state, (np_y_register){UINT64_MAX, UINT64_MAX}, &line);
  CHECK(line.cell[0].glyph == NP_DM_MINUS && line.cell[8].glyph == NP_DM_1);
  state.complement = NP_Y_UNSIGNED;
  np_y_line(&state, (np_y_register){UINT64_MAX, UINT64_MAX}, &line);
  /* 2^128 - 1 ends in 68211455 in decimal. */
  CHECK(line.cell[1].glyph == NP_DM_6 && line.cell[8].glyph == NP_DM_5);
  CHECK(line.cell[10].mark == NP_DM_MARK_NONE);
  np_close(app);
}

int main(int argc, char **argv) {
  if (argc != 2) {
    fprintf(stderr, "usage: %s CALCULATORS\n", argv[0]);
    return 2;
  }
  floating(argv[1], "10c", NP_Y_10C);
  floating(argv[1], "11c", NP_Y_11C);
  floating(argv[1], "12c", NP_Y_12C);
  floating(argv[1], "15c", NP_Y_15C);
  integer(argv[1]);
  floating_16c(argv[1]);
  wide_integer(argv[1]);
  puts("stack-y: PASS");
  return 0;
}
