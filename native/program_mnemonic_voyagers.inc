/* SPDX-License-Identifier: GPL-2.0-or-later */
/* ROM-stored Voyager forms used by the Web pickers. The HP-10C and
   HP-12C line addresses always have two digits. The HP-16C display uses
   lowercase b and d for hexadecimal digits. */
#define DIGITS_5(p) p "0", p "1", p "2", p "3", p "4"
#define DIGITS_6(p) DIGITS_5(p), p "5"
#define DIGITS_8(p) DIGITS_6(p), p "6", p "7"
#define DIGITS(p) DIGITS_8(p), p "8", p "9"
#define LABELS(p) DIGITS(p), p "11", p "12", p "13", p "14", p "15"
#define HEX_LETTERS(p) p "A", p "b", p "C", p "d", p "E", p "F"
#define HEX(p) DIGITS(p), HEX_LETTERS(p)
#define TARGETS_80(p) \
  DIGITS(p "0"), DIGITS(p "1"), DIGITS(p "2"), DIGITS(p "3"), \
  DIGITS(p "4"), DIGITS(p "5"), DIGITS(p "6"), DIGITS(p "7")

static const char *const hp10c_codes[] = {
  DIGITS(""),
  "10", "11", "12", "13", "14", "15", "16", "20", "21",
  TARGETS_80("22 "),
  "23", "24", "25", "26", "30", "31", "33", "34", "35", "36", "40",
  DIGITS_5("42 "), "42 5", "42 6",
  DIGITS("42 7 "), DIGITS("42 8 "), DIGITS("42 9 "),
  "42 10", "42 11", "42 12", "42 13", "42 14", "42 15", "42 16",
  "42 20", "42 21", "42 22", "42 23", "42 24", "42 25", "42 26", "42 30",
  "42 31", "42 34", "42 36", "42 40", "42 44", "42 45", "42 48", "42 49",
  DIGITS("44 "), DIGITS("44 10 "), DIGITS("44 20 "), DIGITS("44 30 "), DIGITS("44 40 "),
  DIGITS("45 "), "48", "49",
};

static const char *const hp11c_codes[] = {
  DIGITS(""),
  "10", "11", "12", "13", "14", "15", "16", "20",
  LABELS("22 "), "22 25", "23", "24", "25", "26", "30", "31",
  LABELS("32 "), "32 25", "33", "34", "36", "40",
  "42 0", "42 1", "42 2", "42 3", "42 4", "42 5", "42 6",
  DIGITS("42 7 "), DIGITS_8("42 8 "), DIGITS_8("42 9 "),
  "42 10", "42 16", "42 20", LABELS("42 21 "), "42 22 23", "42 22 24", "42 22 25",
  "42 23", "42 26", "42 30", "42 31", "42 32", "42 34", "42 36", "42 40",
  "42 44", "42 48", "42 49",
  "43 0", "43 1", "43 2", "43 3", "43 4 0", "43 4 1", "43 5 0", "43 5 1",
  "43 6 0", "43 6 1", "43 7", "43 8", "43 9", "43 10", "43 11", "43 12", "43 13",
  "43 14", "43 15", "43 16", "43 20", "43 22 23", "43 22 24", "43 22 25",
  "43 23", "43 24", "43 25", "43 26", "43 30", "43 32", "43 33", "43 34",
  "43 35", "43 36", "43 40", "43 44", "43 48", "43 49",
  DIGITS("44 ."), DIGITS("44 "), DIGITS("44 10 "), "44 10 24", DIGITS("44 20 "), "44 20 24",
  "44 24", "44 25", DIGITS("44 30 "), "44 30 24", "44 36", DIGITS("44 40 "), "44 40 24",
  DIGITS("45 ."), DIGITS("45 "), "45 24", "45 25", "45 49", "48", "49",
};

static const char *const hp12c_codes[] = {
  DIGITS(""),
  "10", "11", "12", "13", "14", "15", "16", "20", "21", "22", "23", "24", "25", "26",
  "30", "31", "33", "34", "35", "36", "40",
  DIGITS("42 "), "42 11", "42 12", "42 13", "42 14", "42 15", "42 21", "42 22",
  "42 23", "42 24", "42 25", "42 32", "42 34", "42 48",
  "43 0", "43 1", "43 2", "43 3", "43 6", "43 7", "43 8", "43 11", "43 12",
  "43 13", "43 14", "43 15", "43 16", "43 21", "43 22", "43 23", "43 24",
  "43 25", "43 26", "43 31",
  TARGETS_80("43 33 "), DIGITS("43 33 8"), DIGITS("43 33 9"),
  "43 34", "43 35", "43 36", "43 48", "43 49",
  DIGITS("44 "), DIGITS_5("44 10 "), "44 11", "44 12", "44 13", "44 14", "44 15",
  DIGITS_5("44 20 "), DIGITS_5("44 30 "),
  DIGITS_5("44 40 "), DIGITS("44 48 "), LABELS("45 "), "45 43 11", "45 43 12", "45 43 14", "45 43 15",
  DIGITS("45 48 "), "48", "49",
};

static const char *const hp16c_codes[] = {
  DIGITS(""), "10", "20", DIGITS("21 "), "21 32", HEX_LETTERS("21 "),
  DIGITS("22 "), "22 32", HEX_LETTERS("22 "),
  "23", "24", "25", "26", "30", "31", "33", "34", "36", "40",
  "42 1", "42 2", "42 3", "42 4", "42 5", "42 6", "42 7", "42 8", "42 9",
  "42 10", "42 20", "42 21", "42 22", "42 23", "42 24",
  "42 25", "42 26", "42 30", "42 34", DIGITS_8("42 36 "), "42 40", "42 44",
  DIGITS("42 45 "), "42 45 48", "42 49", HEX_LETTERS("42 "),
  "43 0", "43 1", "43 2", "43 3", DIGITS_6("43 4 "), DIGITS_6("43 5 "), DIGITS_6("43 6 "),
  "43 7", "43 8", "43 9", "43 10", "43 20", "43 21",
  HEX("43 22 "), "43 23", "43 24", "43 25", "43 26", "43 30", "43 33", "43 34",
  "43 35", "43 36", "43 40", "43 44", "43 45", "43 48", "43 49", HEX_LETTERS("43 "),
  HEX("44 ."), DIGITS("44 "), "44 31", "44 32", HEX_LETTERS("44 "),
  HEX("45 ."), DIGITS("45 "), "45 31", "45 32", HEX_LETTERS("45 "),
  "48", "49", HEX_LETTERS(""),
};

#undef TARGETS_80
#undef HEX
#undef HEX_LETTERS
#undef LABELS
#undef DIGITS
#undef DIGITS_8
#undef DIGITS_6
#undef DIGITS_5

typedef struct {
  const char *model;
  const char *const *codes;
  size_t count;
} voyager_catalog;

static const voyager_catalog *voyager_catalog_for(const char *model) {
  static const voyager_catalog catalogs[] = {
#define VOYAGER(model, codes) {model, codes, sizeof codes / sizeof codes[0]}
    VOYAGER("10c", hp10c_codes), VOYAGER("11c", hp11c_codes),
    VOYAGER("12c", hp12c_codes), VOYAGER("16c", hp16c_codes)
#undef VOYAGER
  };
  if (!model) return NULL;
  if (!strcmp(model, "12c-improved")) model = "12c";
  if (!strcmp(model, "16c-extended") || !strcmp(model, "16c-plus")) model = "16c";
  for (size_t i = 0; i < sizeof catalogs / sizeof catalogs[0]; i++)
    if (!strcmp(model, catalogs[i].model)) return &catalogs[i];
  return NULL;
}

/* Canonical spelling for lookup and display, including addressed branches
   and the ROM's mixed-case hexadecimal tokens. */
static void voyager_code(const char *model, const np_progmem_step *step, int index,
                         char out[sizeof step->code[0]]) {
  const char *token = step->code[index];
  bool address = (index == 1 && step->count == 2 && !strcmp(model, "10c") &&
                  !strcmp(step->code[0], "22")) ||
                 (index == 2 && step->count == 3 && !strcmp(model, "12c") &&
                  !strcmp(step->code[0], "43") && !strcmp(step->code[1], "33"));
  if (address && isdigit((unsigned char)token[0]) && !token[1]) {
    out[0] = '0';
    out[1] = token[0];
    out[2] = 0;
    return;
  }
  if (!address && token[0] == '0' && isdigit((unsigned char)token[1]) && !token[2]) token++;
  strcpy(out, token);
  if (!strcmp(model, "16c")) {
    char *digit = out[0] == '.' ? out + 1 : out;
    if (digit[0] && !digit[1] && isxdigit((unsigned char)digit[0])) {
      int upper = toupper((unsigned char)digit[0]);
      *digit = upper == 'B' || upper == 'D' ? (char)tolower(upper) : (char)upper;
    }
  }
}

static bool voyager_mnemonic(const char *model, const np_progmem_step *step,
                             char *out, size_t size) {
  static const struct { const char *model, *code, *label; } overrides[] = {
    {"10c", "4", "4"}, {"10c", "5", "5"}, {"10c", "6", "6"}, {"10c", "20", "×"}, {"10c", "26", "EEX"}, {"10c", "42 4", "f DEG"},
    {"10c", "42 5", "f RAD"}, {"10c", "42 6", "f GRD"}, {"10c", "42 10", "f x≤y?"},
    {"10c", "42 16", "f π"}, {"10c", "42 20", "f x=0?"}, {"10c", "42 26", "f n!"},
    {"11c", "22 25", "GTO I"}, {"11c", "32 25", "GSB I"}, {"11c", "42 0", "f x!"},
    {"11c", "42 10", "f x≤y?"}, {"11c", "42 16", "f π"}, {"11c", "42 30", "f x≠y?"},
    {"11c", "43 30", "g x≠0?"}, {"11c", "44 36", "STO RAN#"}, {"11c", "45 49", "RCL Σ+"},
    {"12c", "42 12", "f SIMPLE INTEREST"}, {"12c", "42 21", "f BOND PRICE"}, {"12c", "42 48", "f SCI"}, {"12c", "43 11", "g 12×"},
    {"12c", "43 0", "g x̄"}, {"12c", "43 1", "g x̂, r"}, {"12c", "43 2", "g ŷ, r"},
    {"12c", "43 3", "g n!"}, {"12c", "43 6", "g WEIGHTED MEAN"}, {"12c", "43 7", "g BEG"},
    {"12c", "43 8", "g END"}, {"12c", "43 12", "g 12÷"}, {"12c", "43 16", "g DATE"}, {"12c", "43 21", "g √"}, {"12c", "43 26", "g ∆DYS"},
    {"12c", "43 34", "g x≤y?"}, {"12c", "43 48", "g s"}, {"12c", "43 49", "g Σ−"},
    {"12c", "45 43 11", "RCL 12×"}, {"12c", "45 43 12", "RCL 12÷"},
    {"12c", "45 43 14", "RCL CFj"}, {"12c", "45 43 15", "RCL Nj"},
    {"16c", "b", "B"}, {"16c", "d", "D"}, {"16c", "21 32", "GSB I"}, {"16c", "22 32", "GTO I"},
    {"16c", "42 b", "f SR"}, {"16c", "42 d", "f RR"}, {"16c", "42 45 48", "f FLOAT ."},
    {"16c", "43 b", "g ASR"}, {"16c", "43 d", "g RRC"}, {"16c", "43 0", "g x≠y?"},
    {"16c", "43 1", "g x≤y?"}, {"16c", "43 44", "g disp ←"}, {"16c", "43 45", "g disp →"},
    {"16c", "43 48", "g x≠0?"},
  };
  char code[NP_PROG_MAX_CODES][sizeof step->code[0]];
  const char *tokens[NP_PROG_MAX_CODES];
  char joined[sizeof code] = "";
  size_t used = 0;
  for (int i = 0; i < step->count; i++) {
    if (!memchr(step->code[i], 0, sizeof step->code[i])) return false;
  }
  for (int i = 0; i < step->count; i++) {
    voyager_code(model, step, i, code[i]);
    tokens[i] = code[i];
    used += (size_t)snprintf(joined + used, sizeof joined - used, "%s%s", i ? " " : "", code[i]);
  }
  for (size_t i = 0; i < sizeof overrides / sizeof overrides[0]; i++)
    if (!strcmp(model, overrides[i].model) && !strcmp(joined, overrides[i].code)) {
      snprintf(out, size, "%s", overrides[i].label);
      return true;
    }

  const char *first = code[0], *second = step->count > 1 ? code[1] : "";
  const char *third = step->count > 2 ? code[2] : "";
  if (!strcmp(model, "10c")) {
    if (step->count == 2 && !strcmp(first, "22")) {
      snprintf(out, size, "GTO %s", second);
      return true;
    }
    if (step->count == 3 && !strcmp(first, "44") && !strcmp(second, "20")) {
      snprintf(out, size, "STO × %s", third);
      return true;
    }
  }
  if (!strcmp(model, "12c")) {
    if (step->count == 2 && !strcmp(first, "42") && isdigit((unsigned char)second[0]) && !second[1]) {
      snprintf(out, size, "f FIX %s", second);
      return true;
    }
    if (step->count == 3 && !strcmp(first, "43") && !strcmp(second, "33")) {
      snprintf(out, size, "g GTO %s", third);
      return true;
    }
    if (!strcmp(first, "44") || !strcmp(first, "45")) {
      const char *op = !strcmp(first, "44") ? "STO" : "RCL";
      if (step->count == 3 && !strcmp(second, "48")) {
        snprintf(out, size, "%s .%s", op, third);
        return true;
      }
      if (step->count == 2 && second[0] == '1' && second[1] >= '1' && second[1] <= '5' && !second[2]) {
        static const char *const registers[] = {"n", "i", "PV", "PMT", "FV"};
        snprintf(out, size, "%s %s", op, registers[second[1] - '1']);
        return true;
      }
    }
  }
  if (!np_progmem_mnemonic(model, tokens, step->count, out, size)) return false;
  if (!strcmp(model, "16c")) {
    const char *operand = code[step->count - 1];
    const char *digit = operand[0] == '.' ? operand + 1 : operand;
    if ((digit[0] == 'b' || digit[0] == 'd') && !digit[1]) {
      size_t n = strlen(out), length = strlen(operand);
      if (n > length && out[n - length - 1] == ' ' && !strcmp(out + n - length, operand))
        out[n - 1] = (char)toupper((unsigned char)out[n - 1]);
    }
  }
  return true;
}
