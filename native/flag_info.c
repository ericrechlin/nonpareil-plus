/* SPDX-License-Identifier: GPL-2.0-or-later */
/* Flag descriptions for the Stack and Registers screen (flag_info.h). Each
   table follows the model's owner's handbook; the pages are those printed on
   the page, as cited in "source". */
#include "flag_info.h"
#include <ctype.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#define USER(src) {NP_FLAG_USER, false, "User Flag", NULL, NULL, src}

/* HP-41C Owner's Handbook and Programming Guide: the flag tables on pages
   210-211 and the descriptions on pages 216-232. The HP-41CV and 41CX
   share the same flags. */
#define HB41 "HP-41C Owner's Handbook and Programming Guide"
#define SYSTEM(text, page) {NP_FLAG_INTERNAL, false, text, NULL, NULL, HB41 ", pp. 211, " page}
static const np_flag_info hp41[56] = {
  [0] = {NP_FLAG_USER, false, "User Flag. Its number shows in the display while it is set.", NULL, NULL, HB41 ", pp. 210, 212, 216"},
  [1] = {NP_FLAG_USER, false, "User Flag. Its number shows in the display while it is set.", NULL, NULL, HB41 ", pp. 210, 212, 216"},
  [2] = {NP_FLAG_USER, false, "User Flag. Its number shows in the display while it is set.", NULL, NULL, HB41 ", pp. 210, 212, 216"},
  [3] = {NP_FLAG_USER, false, "User Flag. Its number shows in the display while it is set.", NULL, NULL, HB41 ", pp. 210, 212, 216"},
  [4] = {NP_FLAG_USER, false, "User Flag. Its number shows in the display while it is set.", NULL, NULL, HB41 ", pp. 210, 212, 216"},
  [5] = USER(HB41 ", pp. 210, 216"), [6] = USER(HB41 ", pp. 210, 216"), [7] = USER(HB41 ", pp. 210, 216"),
  [8] = USER(HB41 ", pp. 210, 216"), [9] = USER(HB41 ", pp. 210, 216"), [10] = USER(HB41 ", pp. 210, 216"),
  [11] = {NP_FLAG_EFFECT, false,
          "Automatic execution: if it is set when the calculator is turned off, the current program "
          "runs, after a tone, when it is turned on again. Cleared each time the calculator is turned on.",
          "The calculator will run its current program the next time it is turned on.", NULL,
          HB41 ", pp. 210, 216"},
#define SPECIAL {NP_FLAG_USER, false, \
  "Special-purpose user flag: peripherals such as the printer or card reader may use or change it " \
  "(see the peripheral's handbook). Cleared each time the calculator is turned on.", \
  NULL, NULL, HB41 ", pp. 210, 216"}
  [12] = SPECIAL, [13] = SPECIAL, [14] = SPECIAL, [15] = SPECIAL, [16] = SPECIAL,
  [17] = SPECIAL, [18] = SPECIAL, [19] = SPECIAL, [20] = SPECIAL,
  [21] = {NP_FLAG_EFFECT, false,
          "Printer enable: while it is set, programs print on the HP 82143A printer; while it is clear, "
          "printing from programs is suppressed. Set to match flag 55 each time the calculator is turned on.",
          "Programs will print on the printer.", "Programs will no longer print on the printer.",
          HB41 ", pp. 210, 216-217"},
  [22] = {NP_FLAG_USER, false,
          "Numeric input: the calculator sets it when a number is entered from the keyboard. "
          "Cleared each time the calculator is turned on.", NULL, NULL, HB41 ", pp. 210, 217"},
  [23] = {NP_FLAG_USER, false,
          "ALPHA input: the calculator sets it when ALPHA data is entered from the keyboard. "
          "Cleared each time the calculator is turned on.", NULL, NULL, HB41 ", pp. 210, 217"},
  [24] = {NP_FLAG_EFFECT, false,
          "Range error ignore: while it is set, an overflow stores ±9.999999999×10⁹⁹ "
          "and execution continues instead of stopping with OUT OF RANGE. Cleared each time the "
          "calculator is turned on.",
          "Overflows will no longer stop programs: the largest number is stored instead.",
          "Overflows will stop programs with OUT OF RANGE again.", HB41 ", pp. 210, 222"},
  [25] = {NP_FLAG_EFFECT, false,
          "Error ignore: while it is set, the next improper operation (such as dividing by zero) is "
          "skipped instead of stopping with an error, and the flag is cleared. Cleared each time the "
          "calculator is turned on.",
          "The next improper operation will be skipped instead of stopping with an error.",
          "Errors will stop programs again.", HB41 ", pp. 210, 225"},
  [26] = {NP_FLAG_EFFECT, false,
          "Audio enable: while it is clear, BEEP, TONE and the calculator's other tones are silent. "
          "Set each time the calculator is turned on.",
          NULL, "The calculator's tones (BEEP, TONE) will be silent.", HB41 ", pp. 210, 227"},
  [27] = {NP_FLAG_EFFECT, false,
          "USER mode: while it is set, the calculator is in USER mode (the USER annunciator is lit "
          "and the keyboard runs the key assignments).",
          "The calculator will be in USER mode: the keyboard runs the key assignments.",
          "The calculator will leave USER mode.", HB41 ", pp. 210, 230"},
  [28] = {NP_FLAG_EFFECT, false,
          "Decimal point: while it is set, the radix mark is the point and the separator the comma "
          "(1,234.5); while it is clear, the reverse (1.234,5).",
          "The display will use the point as the radix mark (1,234.5).",
          "The display will use the comma as the radix mark (1.234,5).", HB41 ", pp. 210, 230-231"},
  [29] = {NP_FLAG_EFFECT, false,
          "Digit grouping: while it is set, the display separates groups of three digits "
          "(1,234,567.01).",
          "The display will separate groups of three digits (1,234,567.01).",
          "The display will no longer separate groups of digits (1234567.01).", HB41 ", pp. 210, 231"},
  [30] = SYSTEM("Catalog flag: used while a catalog is listed.", "231"),
  [31] = SYSTEM("Peripheral flag: used by peripheral extensions.", "231"),
  [32] = SYSTEM("Peripheral flag: used by peripheral extensions.", "231"),
  [33] = SYSTEM("Peripheral flag: used by peripheral extensions.", "231"),
  [34] = SYSTEM("Peripheral flag: used by peripheral extensions.", "231"),
  [35] = SYSTEM("Peripheral flag: used by peripheral extensions.", "231"),
#define DIGITS SYSTEM("Number of digits: flags 36-39 hold, in binary (36 highest), the number of " \
                      "decimal places shown in FIX, SCI and ENG.", "231")
  [36] = DIGITS, [37] = DIGITS, [38] = DIGITS, [39] = DIGITS,
  [40] = SYSTEM("FIX display format (flag 41 is then clear; SCI when both are clear).", "232"),
  [41] = SYSTEM("ENG display format (flag 40 is then clear; SCI when both are clear).", "232"),
  [42] = SYSTEM("GRAD mode (flag 43 is then clear; DEG when both are clear).", "232"),
  [43] = SYSTEM("RAD mode (flag 42 is then clear; DEG when both are clear).", "232"),
  [44] = SYSTEM("Continuous on: while it is set, the calculator does not turn itself off after "
                "10 minutes.", "232"),
  [45] = SYSTEM("System data entry: used during data entry.", "232"),
  [46] = SYSTEM("Partial key sequence: used while a function waits for more keys.", "232"),
  [47] = SYSTEM("Shift set: used for shifted keys.", "232"),
  [48] = SYSTEM("ALPHA mode: set while the calculator is in ALPHA mode.", "232"),
  [49] = SYSTEM("Low battery: set while battery power is low (the BAT annunciator).", "232"),
  [50] = SYSTEM("Message: set while the display shows a message instead of X or ALPHA.", "232"),
  [51] = SYSTEM("SST: used for single-step execution.", "232"),
  [52] = SYSTEM("PRGM mode: set while the calculator is in program mode.", "232"),
  [53] = SYSTEM("I/O: set when a peripheral is ready for input or output.", "232"),
  [54] = SYSTEM("Pause: set while a PSE pause is in progress.", "232"),
  [55] = SYSTEM("Printer existence: set when the HP 82143A printer is attached.", "232"),
};

#define HB15 "HP-15C Owner's Handbook"
static const np_flag_info hp15[10] = {
  USER(HB15 ", p. 92"), USER(HB15 ", p. 92"), USER(HB15 ", p. 92"), USER(HB15 ", p. 92"),
  USER(HB15 ", p. 92"), USER(HB15 ", p. 92"), USER(HB15 ", p. 92"), USER(HB15 ", p. 92"),
  {NP_FLAG_EFFECT, true,
   "Complex mode: setting it activates Complex mode (the C annunciator) and creates the imaginary "
   "stack; clearing it is the only way to leave Complex mode.",
   "As g SF 8 does, the calculator enters Complex mode: it takes five registers for the imaginary "
   "stack (Error 10 if they are not free) and lights the C annunciator.",
   "As g CF 8 does, the calculator leaves Complex mode: the imaginary stack and its contents are "
   "discarded.",
   HB15 ", pp. 92, 99, 121"},
  {NP_FLAG_EFFECT, true,
   "Overflow: set by an overflow, or by SF 9; while it is set the display blinks. Cleared by g CF 9, "
   "←, or turning the calculator off.",
   "As g SF 9 does, the display will blink.", "As g CF 9 does, the display stops blinking.",
   HB15 ", pp. 61, 92, 100"},
};

#define HB16 "HP-16C Computer Scientist Owner's Handbook"
static const np_flag_info hp16[6] = {
  USER(HB16 ", p. 36"), USER(HB16 ", p. 36"), USER(HB16 ", p. 36"),
  {NP_FLAG_EFFECT, true,
   "Leading zeros: while it is set, the display shows the zeros to the left of the highest nonzero "
   "digit (not in Decimal or Floating Point mode).",
   "As g SF 3 does, the display will show leading zeros.",
   "As g CF 3 does, the display will hide leading zeros.", HB16 ", pp. 31, 36"},
  {NP_FLAG_EFFECT, true,
   "Carry: set (the C annunciator) when a shift, rotate or arithmetic operation carries or borrows "
   "in Integer mode.",
   "As g SF 4 does, the C annunciator lights.", "As g CF 4 does, the C annunciator goes out.",
   HB16 ", pp. 36, 39"},
  {NP_FLAG_EFFECT, true,
   "Out-of-range: set (the G annunciator) when a result does not fit the word size.",
   "As g SF 5 does, the G annunciator lights.", "As g CF 5 does, the G annunciator goes out.",
   HB16 ", pp. 36, 40"},
};

static const np_flag_info hp11[2] = {USER("HP-11C Owner's Handbook and Problem Solver, p. 111"),
                                     USER("HP-11C Owner's Handbook and Problem Solver, p. 111")};
static const np_flag_info hp34[4] = {
  USER("HP-34C Owner's Handbook and Programming Guide, pp. 120-121"),
  USER("HP-34C Owner's Handbook and Programming Guide, pp. 120-121"),
  USER("HP-34C Owner's Handbook and Programming Guide, pp. 120-121"),
  USER("HP-34C Owner's Handbook and Programming Guide, pp. 120-121")};
/* The HP-65 numbers its two flags 1 and 2. */
static const np_flag_info hp65[3] = {{0}, USER("HP-65 Owner's Handbook, pp. 59, 63"),
                                     USER("HP-65 Owner's Handbook, pp. 59, 63")};
#define FLAGS67(HB, P1, P2) { \
  USER(HB ", p. " P1), USER(HB ", p. " P1), \
  {NP_FLAG_USER, false, "Test-cleared user flag: testing it with F? also clears it.", NULL, NULL, \
   HB ", p. " P2}, \
  {NP_FLAG_USER, false, "Test-cleared user flag: testing it with F? also clears it. The calculator " \
   "also sets it when a number is keyed in or data is loaded from a card.", NULL, NULL, HB ", p. " P2}}
static const np_flag_info hp67[4] = FLAGS67("HP-67 Owner's Handbook and Programming Guide", "256", "256");
static const np_flag_info hp97[4] = FLAGS67("HP-97 Owner's Handbook and Programming Guide", "231", "232");

static const struct {
  const char *model;
  const np_flag_info *flags;
  int first, count;
} tables[] = {
  {"41c", hp41, 0, 56}, {"41cv", hp41, 0, 56}, {"41cx", hp41, 0, 56},
  {"15c", hp15, 0, 10}, {"16c", hp16, 0, 6}, {"11c", hp11, 0, 2}, {"34c", hp34, 0, 4},
  {"65", hp65, 1, 2}, {"67", hp67, 0, 4}, {"97", hp97, 0, 4},
};

bool np_flag_describe(np_app *app, int flag, np_flag_info *out) {
  if (!app || !app->kml || !app->kml->model)
    return false;
  for (size_t i = 0; i < sizeof tables / sizeof tables[0]; i++)
    if (!strcmp(app->kml->model, tables[i].model)) {
      if (flag < tables[i].first || flag >= tables[i].first + tables[i].count)
        return false;
      *out = tables[i].flags[flag];
      return true;
    }
  return false;
}

bool np_flag_question(np_app *app, int flag, bool set, char *out, size_t size) {
  np_flag_info f;
  if (!np_flag_describe(app, flag, &f) || f.kind == NP_FLAG_USER)
    return false;
  const char *verb = set ? "Set" : "Clear";
  bool hp41 = !strncmp(app->kml->model, "41", 2);
  if (f.kind == NP_FLAG_INTERNAL)
    snprintf(out, size,
             "Flag %0*d is for the calculator's internal use; SF and CF cannot change it.\n\n%s\n\n"
             "Changing it directly may leave the calculator in an unexpected state. %s flag %0*d anyway?",
             hp41 ? 2 : 1, flag, f.purpose, verb, hp41 ? 2 : 1, flag);
  else {
    const char *what = set ? f.when_set : f.when_cleared;
    if (!what)
      return false;
    snprintf(out, size, "%s\n\n%s flag %0*d?", what, verb, hp41 ? 2 : 1, flag);
  }
  return true;
}

int np_flag_number(const char *label) {
  if (label && !strncmp(label, "Flag ", 5))
    label += 5;
  if (!label || !isdigit((unsigned char)label[0]))
    return -1;
  return atoi(label);
}

char *np_flag_table(np_app *app) {
  size_t capacity = 64 * 1024, used = 0;
  char *out = malloc(capacity);
  if (!out)
    return NULL;
  out[0] = 0;
  for (int flag = 0; flag < 56; flag++) {
    np_flag_info f;
    if (!np_flag_describe(app, flag, &f))
      continue;
    char set[768] = "", clear[768] = "";
    np_flag_question(app, flag, true, set, sizeof set);
    np_flag_question(app, flag, false, clear, sizeof clear);
    /* Tabs and newlines inside a field would break the line format. */
    for (char *p = set; *p; p++)
      if (*p == '\n' || *p == '\t')
        *p = '\r';
    for (char *p = clear; *p; p++)
      if (*p == '\n' || *p == '\t')
        *p = '\r';
    int w = snprintf(out + used, capacity - used, "%d\t%c\t%s\t%s\t%s\n", flag, f.kind, f.purpose, set, clear);
    if (w < 0 || (size_t)w >= capacity - used)
      break;
    used += (size_t)w;
  }
  return out;
}
