/* SPDX-License-Identifier: GPL-2.0-or-later */
/* HP-25/25C to HP-29C instruction equivalents, from each keyboard's
   key definitions and ROM display codes (np_pm_keys_25/29c). The ROMs
   have different instruction bytes. A normalized operand "0" here is
   the displayed "00" on the HP-25/25C. */
#define SAME(code) {code, code}
#define DIGITS_8(p) \
  SAME(p "0"), SAME(p "1"), SAME(p "2"), SAME(p "3"), \
  SAME(p "4"), SAME(p "5"), SAME(p "6"), SAME(p "7")
#define DIGITS(p) DIGITS_8(p), SAME(p "8"), SAME(p "9")
static const char *const hp25_29c_codes[256][2] = {
  DIGITS(""),
  SAME("21"), SAME("22"), SAME("31"), SAME("32"), SAME("33"), SAME("34"),
  SAME("41"), SAME("51"), SAME("61"), SAME("71"), SAME("73"), SAME("74"),
  /* Shifted digits use their physical key positions on the HP-29C. */
  {"14 0", "14 72"}, {"14 1", "14 62"}, {"14 2", "14 63"},
  {"14 4", "14 52"}, {"14 5", "14 53"}, {"14 6", "14 54"}, {"14 7", "14 42"},
  {"14 8", "14 43"}, {"14 9", "14 44"},
  {"15 0", "15 72"}, {"15 1", "15 62"}, {"15 2", "15 63"}, {"15 3", "15 64"},
  {"15 4", "15 52"}, {"15 5", "15 53"}, {"15 6", "15 54"}, {"15 7", "15 42"},
  {"15 8", "15 43"}, {"15 9", "15 44"},
  DIGITS("14 11 "), DIGITS("14 12 "), DIGITS("14 13 "),
  SAME("14 61"), SAME("14 71"), SAME("14 73"), SAME("14 74"),
  SAME("15 21"), {"15 22", "15 74"}, {"15 32", "15 34"},
  SAME("15 33"), {"15 34", "15 32"},
  SAME("15 41"), SAME("15 61"), SAME("15 71"), SAME("15 73"),
  DIGITS_8("23 "), DIGITS_8("23 41 "), DIGITS_8("23 51 "),
  DIGITS_8("23 61 "), DIGITS_8("23 71 "), DIGITS_8("24 "),
  /* The translator reserves label 9 for the stop at the last program step. */
  {"13 0", "13 9"},
  /* The HP-29C uses a strict comparison for this shifted key. */
  [0xfe] = {"14 51", NULL},
  /* The HP-25 Applications RNG using yˣ diverges on the HP-29C. */
  [0xff] = {"14 3", NULL},
};
static const char *const hp25_29c_exceptions[256] = {
  [0xfe] = "x≥y? (HP-29C skips on equality)",
  [0xff] = "yˣ (changes random results)",
};
#undef DIGITS
#undef DIGITS_8
#undef SAME
