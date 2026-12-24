/* SPDX-License-Identifier: GPL-2.0-or-later */
/* Displayed key codes confirmed by ROM readback. The HP-25 and HP-25C
   show shifted digit numbers; the HP-29C shows their key positions. */
#define DECADE(p) p "0", p "1", p "2", p "3", p "4", p "5", p "6", p "7", p "8", p "9"
#define DIGITS(p) DECADE(p "0")
#define REG25(p) p "00", p "01", p "02", p "03", p "04", p "05", p "06", p "07"
#define REG29(p) p ".0", p ".1", p ".2", p ".3", p ".4", p ".5", DIGITS(p), p "22"
#define MODES DIGITS("14 11 "), DIGITS("14 12 "), DIGITS("14 13 ")
#define UNSHIFTED "25", "31", "32", "33", "34", "41", "51", "61", "71", "73", "74"

static const char *const hp25_picker_codes[] = {
  DIGITS(""),
  DIGITS("13 "), DECADE("13 1"), DECADE("13 2"), DECADE("13 3"), DECADE("13 4"),
  DIGITS("14 "), MODES,
  "14 21", "14 22", "14 25", "14 33", "14 34", "14 41", "14 51", "14 61", "14 71", "14 73", "14 74",
  DIGITS("15 "),
  "15 21", "15 22", "15 32", "15 33", "15 34", "15 41", "15 51", "15 61", "15 71", "15 73", "15 74",
  "21", "22",
  REG25("23 "), REG25("23 41 "), REG25("23 51 "), REG25("23 61 "), REG25("23 71 "), REG25("24 "),
  UNSHIFTED,
};

static const char *const hp29c_picker_codes[] = {
  DIGITS(""), DIGITS("12 "), "12 22", DIGITS("13 "), "13 22",
  MODES,
  "14 21", "14 22", "14 25", "14 33", "14 34", "14 41", "14 42", "14 43", "14 44",
  "14 51", "14 52", "14 53", "14 54", "14 61", "14 62", "14 63", "14 64", "14 71", "14 72", "14 73", "14 74",
  "15 12", DIGITS("15 13 "),
  "15 21", "15 23", "15 24", "15 32", "15 33", "15 34", "15 41", "15 42", "15 43", "15 44",
  "15 51", "15 52", "15 53", "15 54", "15 61", "15 62", "15 63", "15 64", "15 71", "15 72", "15 73", "15 74",
  "21", "22",
  REG29("23 "), REG29("23 41 "), REG29("23 51 "), REG29("23 61 "), REG29("23 71 "), REG29("24 "), "24 25",
  UNSHIFTED,
};

#undef UNSHIFTED
#undef MODES
#undef REG29
#undef REG25
#undef DIGITS
#undef DECADE
