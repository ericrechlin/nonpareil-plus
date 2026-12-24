/* SPDX-License-Identifier: GPL-2.0-or-later */
/* ROM-verified displayed codes. Digits are unpadded except for the HP-33
   and HP-38 absolute branch addresses. */
#define ZERO_TO_THREE(p) p "0", p "1", p "2", p "3"
#define ZERO_TO_SIX(p) ZERO_TO_THREE(p), p "4", p "5", p "6"
#define ZERO_TO_SEVEN(p) ZERO_TO_SIX(p), p "7"
#define ONE_TO_NINE(p) p "1", p "2", p "3", p "4", p "5", p "6", p "7", p "8", p "9"
#define DIGITS(p) p "0", ONE_TO_NINE(p)
#define STEPS_10_TO_49(p) DIGITS(p "1"), DIGITS(p "2"), DIGITS(p "3"), DIGITS(p "4")
#define LABELS_34(p) DIGITS(p), p "11", p "12"
#define SOLVE_LABELS(p) ZERO_TO_THREE(p), p "11", p "12"
#define REGISTERS_34(p) DIGITS(p "."), DIGITS(p)
#define REGISTERS_38(p) DIGITS(p), p "11", p "12", p "13", p "14", p "15"
#define UNSHIFTED_TAIL "31", "32", "33", "34", "41", "51", "61", "71", "73", "74"

static const char *const hp33_picker_codes[] = {
  DIGITS(""),
  ONE_TO_NINE("12 0"), STEPS_10_TO_49("12 "),
  DIGITS("13 0"), STEPS_10_TO_49("13 "),
  DIGITS("14 "), DIGITS("14 11 "), DIGITS("14 12 "), DIGITS("14 13 "),
  "14 21", "14 22", "14 23", "14 24", "14 25", "14 33", "14 34", "14 41", "14 51", "14 61", "14 71", "14 73", "14 74",
  DIGITS("15 "),
  "15 12", "15 13", "15 21", "15 22", "15 23", "15 24", "15 25", "15 32",
  "15 33", "15 34", "15 41", "15 51", "15 61", "15 71", "15 73", "15 74",
  "21", "22",
  ZERO_TO_SEVEN("23 "), ZERO_TO_SEVEN("23 41 "), ZERO_TO_SEVEN("23 51 "),
  ZERO_TO_SEVEN("23 61 "), ZERO_TO_SEVEN("23 71 "), ZERO_TO_SEVEN("24 "), "24 25",
  "25", UNSHIFTED_TAIL,
};

static const char *const hp34c_picker_codes[] = {
  DIGITS(""), LABELS_34("13 "), "13 14 23",
  ONE_TO_NINE("14 "), DIGITS("14 11 "), ZERO_TO_SEVEN("14 12 "), ZERO_TO_SEVEN("14 13 "),
  "14 21", "14 22", "14 33", "14 34", "14 41", "14 51", "14 61", "14 71",
  SOLVE_LABELS("14 72 "), SOLVE_LABELS("14 73 "), "14 74",
  ONE_TO_NINE("15 "),
  "15 11", "15 12", "15 13", "15 22", "15 23", "15 24", "15 41", "15 51", "15 61", "15 71", "15 74",
  "21", LABELS_34("22 "), "22 14 23",
  REGISTERS_34("23 "), "23 14 23", "23 14 24",
  DIGITS("23 41 "), "23 41 24", DIGITS("23 51 "), "23 51 24",
  DIGITS("23 61 "), "23 61 24", DIGITS("23 71 "), "23 71 24",
  REGISTERS_34("24 "), "24 14 23", "24 14 24", "24 14 74",
  DIGITS("25 "), "25 11", "25 12", LABELS_34("25 13 "),
  "25 21", "25 32", "25 33", "25 34", "25 41",
  ZERO_TO_THREE("25 51 "), ZERO_TO_THREE("25 61 "), ZERO_TO_THREE("25 71 "), "25 73", "25 74",
  UNSHIFTED_TAIL,
};

static const char *const hp38_picker_codes[] = {
  DIGITS(""), "11", "12", "13", "14", "15",
  REGISTERS_38("21 "), ZERO_TO_SIX("21 41 "), ZERO_TO_SIX("21 51 "),
  ZERO_TO_SIX("21 61 "), ZERO_TO_SIX("21 71 "), DIGITS("21 73 "),
  REGISTERS_38("22 "), "22 25 11", "22 25 12", "22 25 14", "22 25 15", DIGITS("22 73 "), "23",
  DIGITS("24 "), "24 11", "24 12", "24 13", "24 14", "24 15",
  "24 21", "24 22", "24 23", "24 32", "24 33", "24 41", "24 51", "24 61", "24 71", "24 73", "24 74",
  ZERO_TO_SIX("25 "), DIGITS("25 7 0"), STEPS_10_TO_49("25 7 "),
  DIGITS("25 7 5"), DIGITS("25 7 6"), DIGITS("25 7 7"), DIGITS("25 7 8"), DIGITS("25 7 9"),
  "25 11", "25 12", "25 13", "25 14", "25 15",
  "25 21", "25 22", "25 23", "25 31", "25 32", "25 33", "25 61", "25 71", "25 73", "25 74",
  UNSHIFTED_TAIL,
};

#undef UNSHIFTED_TAIL
#undef REGISTERS_38
#undef REGISTERS_34
#undef SOLVE_LABELS
#undef LABELS_34
#undef STEPS_10_TO_49
#undef DIGITS
#undef ONE_TO_NINE
#undef ZERO_TO_SEVEN
#undef ZERO_TO_SIX
#undef ZERO_TO_THREE
