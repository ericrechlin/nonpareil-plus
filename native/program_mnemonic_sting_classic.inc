/* SPDX-License-Identifier: GPL-2.0-or-later */
/* ROM instruction choices in the same order as the Web picker. */
#define DIGITS(p) p "00", p "01", p "02", p "03", p "04", p "05", p "06", p "07", p "08", p "09"
#define DOTTED(p) p ".0", p ".1", p ".2", p ".3", p ".4", p ".5"
#define REGISTERS(p) DOTTED(p), DIGITS(p), p "12"

static const char *const hp19c_picker_codes[] = {
  DIGITS(""), "11", "12", DIGITS("13 "), "13 12", DIGITS("14 "), "14 12",
  "16 11", "16 12", DIGITS("16 13 "), DIGITS("16 14 "), DIGITS("16 15 "),
  "16 23", "16 24", "16 31", "16 32", "16 33", "16 34", "16 35",
  "16 41", "16 42", "16 43", "16 44", "16 45",
  "16 51", "16 52", "16 53", "16 54", "16 55",
  "16 61", "16 62", "16 63", "16 64", "16 65",
  "21", "22", "23", "24",
  "25 11", "25 13", DIGITS("25 14 "), "25 22", "25 23", "25 24",
  "25 31", "25 32", "25 33", "25 34",
  "25 41", "25 42", "25 43", "25 44", "25 45",
  "25 51", "25 52", "25 53", "25 54", "25 55",
  "25 61", "25 62", "25 63", "25 64", "25 65",
  "31", "35", "41",
  REGISTERS("45 "), REGISTERS("45 31 "), REGISTERS("45 41 "),
  REGISTERS("45 51 "), REGISTERS("45 61 "),
  "51", REGISTERS("55 "), "55 35", "61", "63", "64", "65",
};

#define ADDRESSES(p) p "0", p "1", p "2", p "3", p "4", p "5", p "6", p "7", p "8", p "9"

static const char *const hp55_picker_codes[] = {
  ADDRESSES("-0"), ADDRESSES("-1"), ADDRESSES("-2"), ADDRESSES("-3"), ADDRESSES("-4"),
  DIGITS(""), "11", "12", "13", "14", "21", "22", "23", "24", "31", "32",
  "33", "34", "41", "42", "43", "44", "51", "61", "71", "81", "83", "84",
};

#undef ADDRESSES
#undef REGISTERS
#undef DOTTED
#undef DIGITS
