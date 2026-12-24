/* SPDX-License-Identifier: GPL-2.0-or-later */
#include "program_mnemonic_catalog.h"
#include <ctype.h>
#include <stdio.h>
#include <string.h>

/* Displayed HP-15C instruction forms, in key-code order. Each operand
   family lists only forms accepted and read back by the stock ROM.
   USER mode is stored separately from the displayed key-code tokens. */
#define DIGITS(C, p) \
  C(p "0"), C(p "1"), C(p "2"), C(p "3"), C(p "4"), \
  C(p "5"), C(p "6"), C(p "7"), C(p "8"), C(p "9")
#define LETTERS(C, p) C(p "11"), C(p "12"), C(p "13"), C(p "14"), C(p "15")
#define REGISTERS(p) DIGITS(CODE, p "."), DIGITS(CODE, p)
#define BRANCHES(p) REGISTERS(p), LETTERS(CODE, p)
#define INDEXED(p) BRANCHES(p), CODE(p "24"), CODE(p "25")
#define MATRIX(p) LETTERS(CODE, p), CODE(p "24")
#define DIGIT_OR_INDEX(p) DIGITS(CODE, p), CODE(p "25")
#define MATRIX_USER(p) \
  CODE(p "11"), USER(p "11"), CODE(p "12"), USER(p "12"), \
  CODE(p "13"), USER(p "13"), CODE(p "14"), USER(p "14"), \
  CODE(p "15"), USER(p "15")

typedef struct {
  const char *codes;
  bool user;
} catalog_entry;

static const catalog_entry hp15c_catalog[] = {
#define CODE(s) {s, false}
#define USER(s) {s, true}
  DIGITS(CODE, ""),
  CODE("10"), CODE("11"), CODE("12"), CODE("13"), CODE("14"), CODE("15"),
  CODE("16"), CODE("20"), BRANCHES("22 "), CODE("22 25"), CODE("23"),
  CODE("24"), CODE("25"), CODE("26"), CODE("30"), CODE("31"),
  BRANCHES("32 "), CODE("32 25"), CODE("33"), CODE("34"), CODE("36"), CODE("40"),

  CODE("42 0"), CODE("42 1"), CODE("42 2"), CODE("42 3"),
  INDEXED("42 4 "), INDEXED("42 5 "), INDEXED("42 6 "),
  DIGIT_OR_INDEX("42 7 "), DIGIT_OR_INDEX("42 8 "), DIGIT_OR_INDEX("42 9 "),
  BRANCHES("42 10 "), DIGITS(CODE, "42 16 "), BRANCHES("42 20 "), BRANCHES("42 21 "),
  CODE("42 22 23"), CODE("42 22 24"), CODE("42 22 25"), MATRIX("42 23 "),
  CODE("42 23 25"), CODE("42 25"), LETTERS(CODE, "42 26 "), CODE("42 30"),
  CODE("42 31"), CODE("42 32"), CODE("42 34"), CODE("42 36"), CODE("42 40"),
  CODE("42 44"), CODE("42 48"), CODE("42 49"),

  CODE("43 0"), CODE("43 1"), CODE("43 2"), CODE("43 3"),
  DIGIT_OR_INDEX("43 4 "), DIGIT_OR_INDEX("43 5 "), DIGIT_OR_INDEX("43 6 "),
  CODE("43 7"), CODE("43 8"), CODE("43 9"), CODE("43 10"), CODE("43 11"),
  CODE("43 12"), CODE("43 13"), CODE("43 14"), CODE("43 15"), CODE("43 16"),
  CODE("43 20"), CODE("43 22 23"), CODE("43 22 24"), CODE("43 22 25"),
  CODE("43 23"), CODE("43 24"), CODE("43 25"), CODE("43 26"), DIGITS(CODE, "43 30 "),
  CODE("43 32"), CODE("43 33"), CODE("43 34"), CODE("43 35"), CODE("43 36"),
  CODE("43 40"), CODE("43 44"), CODE("43 48"), CODE("43 49"),

  REGISTERS("44 "), INDEXED("44 10 "), MATRIX_USER("44 "), LETTERS(CODE, "44 16 "), INDEXED("44 20 "),
  CODE("44 24"), USER("44 24"), CODE("44 25"), CODE("44 26"), INDEXED("44 30 "),
  CODE("44 36"), INDEXED("44 40 "), MATRIX("44 43 "),

  REGISTERS("45 "), INDEXED("45 10 "), MATRIX_USER("45 "), LETTERS(CODE, "45 16 "), INDEXED("45 20 "),
  MATRIX("45 23 "), CODE("45 23 25"), CODE("45 24"), USER("45 24"), CODE("45 25"),
  CODE("45 26"), INDEXED("45 30 "), CODE("45 36"), INDEXED("45 40 "),
  MATRIX("45 43 "), CODE("45 49"), CODE("48"), CODE("49"),
#undef USER
#undef CODE
};
#undef MATRIX_USER
#undef DIGIT_OR_INDEX
#undef MATRIX
#undef INDEXED
#undef BRANCHES
#undef REGISTERS
#undef LETTERS
#undef DIGITS

#include "program_mnemonic_voyagers.inc"

static bool hp15c_model(const char *model) {
  return model && (!strcmp(model, "15c") || !strcmp(model, "15c-ce") || !strcmp(model, "15c-192"));
}

static bool woodstock_model(const char *model) {
  return model && (!strcmp(model, "25") || !strcmp(model, "25c") || !strcmp(model, "29c"));
}

static const size_t hp15c_count = sizeof hp15c_catalog / sizeof hp15c_catalog[0];

static catalog_entry entry_for(const char *model, bool hp15c, const voyager_catalog *voyager,
                               size_t index) {
  if (hp15c)
    return index < hp15c_count ? hp15c_catalog[index] : (catalog_entry){0};
  if (voyager)
    return (catalog_entry){.codes = index < voyager->count ? voyager->codes[index] : NULL};
  return (catalog_entry){.codes = np_progmem_exact_picker_code(model, index)};
}

size_t np_progmem_mnemonic_catalog_count(const char *model) {
  if (hp15c_model(model)) return hp15c_count;
  const voyager_catalog *voyager = voyager_catalog_for(model);
  if (voyager) return voyager->count;
  size_t count = 0;
  while (np_progmem_exact_picker_code(model, count)) count++;
  return count;
}

static char hp15c_label_letter(const char *operand) {
  return operand[0] == '1' && operand[1] >= '1' && operand[1] <= '5' && !operand[2]
           ? (char)('A' + operand[1] - '1') : '\0';
}

static bool hp15c_override(const np_progmem_step *step, char *mnemonic, size_t size) {
  static const struct { const char *first, *second, *mnemonic; } pairs[] = {
    {"22", "25", "GTO I"}, {"32", "25", "GSB I"}, {"42", "0", "f x!"},
    {"43", "10", "g x≤y?"}, {"44", "26", "STO RESULT"}, {"44", "36", "STO RAN#"},
    {"45", "26", "RCL RESULT"}, {"45", "36", "RCL RAN#"}, {"45", "49", "RCL Σ+"},
  };
  if (step->count == 2) {
    for (size_t i = 0; i < sizeof pairs / sizeof pairs[0]; i++)
      if (!strcmp(step->code[0], pairs[i].first) && !strcmp(step->code[1], pairs[i].second)) {
        snprintf(mnemonic, size, "%s", pairs[i].mnemonic);
        return true;
      }
  }
  if (step->count != 3) return false;

  const char *first = step->code[0], *second = step->code[1], *operand = step->code[2];
  if (!strcmp(first, "43") && !strcmp(second, "30") &&
      operand[0] >= '0' && operand[0] <= '9' && !operand[1]) {
    static const char *const tests[] = {
      "x≠0", "x>0", "x<0", "x≥0", "x≤0", "x=y", "x≠y", "x>y", "x<y", "x≥y",
    };
    snprintf(mnemonic, size, "g TEST %s (%s?)", operand, tests[operand[0] - '0']);
    return true;
  }

  const char *matrix_op = NULL;
  if (!strcmp(second, "16") && hp15c_label_letter(operand)) {
    if (!strcmp(first, "44")) matrix_op = "STO MATRIX";
    if (!strcmp(first, "45")) matrix_op = "RCL MATRIX";
  }
  if (!strcmp(first, "44") && !strcmp(second, "43")) matrix_op = "STO g";
  if (!strcmp(first, "45") && !strcmp(second, "43")) matrix_op = "RCL g";
  if (!strcmp(first, "45") && !strcmp(second, "23")) matrix_op = "RCL DIM";
  if (!matrix_op) return false;

  char label[2] = {hp15c_label_letter(operand), 0};
  const char *name = label[0] ? label : !strcmp(operand, "24") ? "(i)" :
                     !strcmp(operand, "25") ? "I" : operand;
  snprintf(mnemonic, size, "%s %s", matrix_op, name);
  return true;
}

static const char *woodstock_override(bool hp29c, const np_progmem_step *step) {
  if (step->count != 2) return NULL;
  const char *first = step->code[0], *second = step->code[1];
  if (!hp29c && !strcmp(first, "14") && !strcmp(second, "51")) return "f x≥y?";
  if (hp29c && !strcmp(second, "22")) {
    if (!strcmp(first, "12")) return "GSB i";
    if (!strcmp(first, "13")) return "GTO i";
  }
  if (hp29c && !strcmp(first, "24") && !strcmp(second, "25")) return "RCL Σ+";
  return NULL;
}

typedef enum { SPICE_NONE, SPICE_33, SPICE_34, SPICE_38 } spice_family;

static spice_family spice_family_for(const char *model) {
  if (!model) return SPICE_NONE;
  if (!strcmp(model, "33c") || !strcmp(model, "33e")) return SPICE_33;
  if (!strcmp(model, "34c")) return SPICE_34;
  if (!strcmp(model, "38c") || !strcmp(model, "38e")) return SPICE_38;
  return SPICE_NONE;
}

static int spice_digit(const char *code) {
  if (code[0] == '0' && code[1]) code++;
  return code[0] >= '0' && code[0] <= '9' && !code[1] ? code[0] - '0' : -1;
}

static bool spice_address_operand(spice_family family, const np_progmem_step *step, int i) {
  if (family == SPICE_33 && step->count == 2 && i == 1)
    return !strcmp(step->code[0], "12") || !strcmp(step->code[0], "13");
  return family == SPICE_38 && step->count == 3 && i == 2 &&
         !strcmp(step->code[0], "25") && spice_digit(step->code[1]) == 7;
}

static bool spice34_label(const np_progmem_step *step, char *out, size_t size) {
  const char *first = step->code[0], *second = step->code[1], *third = step->code[2];
  if (step->count == 2) {
    int digit = spice_digit(second);
    if (digit == 5 && (!strcmp(first, "14") || !strcmp(first, "15"))) {
      snprintf(out, size, "%s", !strcmp(first, "14") ? "f →DEG" : "g →RAD");
      return true;
    }
    if (digit >= 7 && (!strcmp(first, "14") || !strcmp(first, "15"))) {
      static const char *const trig[] = {"SIN", "COS", "TAN"};
      bool inverse = !strcmp(first, "15");
      snprintf(out, size, "%c %s%s", inverse ? 'g' : 'f', trig[digit - 7], inverse ? "⁻¹" : "");
      return true;
    }
    if (!strcmp(first, "25") && digit == 1) {
      snprintf(out, size, "h x!");
      return true;
    }
  }
  if (step->count != 3) return false;
  if (!strcmp(first, "14") && !strcmp(second, "72")) {
    const char *label = !strcmp(third, "11") ? "A" : !strcmp(third, "12") ? "B" : third;
    snprintf(out, size, "f INTEGRATE %s", label);
    return true;
  }
  if (strcmp(second, "14")) return false;
  static const struct { const char *first, *last, *label; } indirect[] = {
    {"13", "23", "GSB I"}, {"22", "23", "GTO I"},
    {"23", "23", "STO I"}, {"23", "24", "STO (i)"},
    {"24", "23", "RCL I"}, {"24", "24", "RCL (i)"}, {"24", "74", "RCL Σ+"},
  };
  for (size_t i = 0; i < sizeof indirect / sizeof indirect[0]; i++)
    if (!strcmp(first, indirect[i].first) && !strcmp(third, indirect[i].last)) {
      snprintf(out, size, "%s", indirect[i].label);
      return true;
    }
  return false;
}

static bool spice38_label(const np_progmem_step *step, char *out, size_t size) {
  const char *first = step->code[0], *second = step->code[1], *third = step->code[2];
  if (step->count == 2 && !strcmp(first, "24")) {
    int digit = spice_digit(second);
    if (digit >= 0) {
      snprintf(out, size, "f FIX %d", digit);
      return true;
    }
    if (!strcmp(second, "73")) {
      snprintf(out, size, "f SCI");
      return true;
    }
  }
  if (step->count == 3 && !strcmp(first, "22") && !strcmp(second, "25") &&
      third[0] == '1' && third[1] >= '1' && third[1] <= '5' && !third[2]) {
    static const char *const recall[] = {"RCL 12×", "RCL 12÷", NULL, "RCL CFj", "RCL Nj"};
    const char *label = recall[third[1] - '1'];
    if (label) {
      snprintf(out, size, "%s", label);
      return true;
    }
  }
  if (strcmp(first, "21") && strcmp(first, "22")) return false;
  const char *operation = !strcmp(first, "21") ? "STO" : "RCL";
  int digit = step->count == 3 ? spice_digit(third) : -1;
  if (digit >= 0 && !strcmp(second, "73")) {
    snprintf(out, size, "%s .%d", operation, digit);
    return true;
  }
  if (step->count == 2 && second[0] == '1' && second[1] >= '1' && second[1] <= '5' && !second[2]) {
    static const char *const financial[] = {"n", "i", "PV", "PMT", "FV"};
    snprintf(out, size, "%s %s", operation, financial[second[1] - '1']);
    return true;
  }
  return false;
}

static bool spice_label(spice_family family, const np_progmem_step *step, char *out, size_t size) {
  int last = step->count - 1;
  if (spice_address_operand(family, step, last)) {
    const char *operation = family == SPICE_38 ? "g GTO" : !strcmp(step->code[0], "12") ? "GSB" : "GTO";
    const char *address = step->code[last];
    bool pad = !address[1] && spice_digit(address) >= 0;
    snprintf(out, size, "%s %s%s", operation, pad ? "0" : "", address);
    return true;
  }
  if (family == SPICE_33 && step->count == 2 && !strcmp(step->code[0], "24") &&
      !strcmp(step->code[1], "25")) {
    snprintf(out, size, "RCL Σ+");
    return true;
  }
  if (family == SPICE_34) return spice34_label(step, out, size);
  return family == SPICE_38 && spice38_label(step, out, size);
}

static const char *hp19c_override(const np_progmem_step *step) {
  static const struct { const char *first, *second, *label; } forms[] = {
    {"13", "12", "GSB i"}, {"14", "12", "GTO i"}, {"55", "35", "RCL Σ+"},
    {"65", "", "PRT X"}, {"16", "45", "f PRT Σ"}, {"16", "65", "f PRT STK"},
    {"25", "65", "g SPACE"},
  };
  if (step->count > 2) return NULL;
  const char *second = step->count == 2 ? step->code[1] : "";
  for (size_t i = 0; i < sizeof forms / sizeof forms[0]; i++)
    if (!strcmp(step->code[0], forms[i].first) && !strcmp(second, forms[i].second))
      return forms[i].label;
  return NULL;
}

bool np_progmem_hp55_shift_label(const char *code, const char *previous,
                                 char *out, size_t size) {
  static const struct { const char *code, *f, *g; } shifts[] = {
    {"00", "R←P", "R→P"}, {"01", "H←H.MS", "H→H.MS"}, {"02", "D←R", "D→R"},
    {"03", "Btu←J", "Btu→J"}, {"04", "lbm←kg", "lbm→kg"}, {"05", "lbf←N", "lbf→N"},
    {"06", "°F←°C", "°F→°C"}, {"07", "in←mm", "in→mm"}, {"08", "ft←m", "ft→m"},
    {"09", "gal←l", "gal→l"}, {"11", "Σ−", NULL}, {"12", "sin", "sin⁻¹"},
    {"13", "cos", "cos⁻¹"}, {"14", "tan", "tan⁻¹"}, {"21", "L.R.", NULL},
    {"22", "ln", "eˣ"}, {"23", "log", "10ˣ"}, {"24", "SCI", NULL},
    {"33", "x̄", "s"}, {"34", "LAST x", NULL}, {"41", "H.MS +", "H.MS −"},
    {"42", "√x", "x²"}, {"43", "n!", NULL}, {"44", "CLR", "CL .R"},
    {"51", "DEG", NULL}, {"61", "RAD", NULL}, {"71", "GRD", NULL}, {"83", "π", NULL},
  };
  if (!out || !size) return false;
  out[0] = 0;
  if (!code) return false;
  bool f = previous && !strcmp(previous, "31");
  bool g = previous && !strcmp(previous, "32");
  int written = -1;
  if (strlen(code) == 3 && code[0] == '-' && isdigit((unsigned char)code[1]) &&
      isdigit((unsigned char)code[2])) {
    written = snprintf(out, size, "%sGTO %s", f ? "f x≤y? " : g ? "g x=y? " : "", code + 1);
  } else if (f || g) {
    for (size_t i = 0; i < sizeof shifts / sizeof shifts[0]; i++)
      if (!strcmp(code, shifts[i].code)) {
        const char *label = f ? shifts[i].f : shifts[i].g;
        if (label) written = snprintf(out, size, "%c %s", f ? 'f' : 'g', label);
        break;
      }
  }
  if (written < 0 || (size_t)written >= size) {
    out[0] = 0;
    return false;
  }
  return true;
}

bool np_progmem_mnemonic_label(const char *model, const np_progmem_step *step,
                               char *out, size_t size) {
  if (!out || size == 0) return false;
  if (!step || step->count < 1 || step->count > NP_PROG_MAX_CODES) {
    out[0] = 0;
    return false;
  }
  bool hp15c = hp15c_model(model);
  bool hp29c = model && !strcmp(model, "29c");
  bool hp19c = model && !strcmp(model, "19c");
  const char *override = hp19c ? hp19c_override(step) :
                         woodstock_model(model) ? woodstock_override(hp29c, step) : NULL;
  char mnemonic[sizeof step->mnemonic] = "";
  spice_family spice = spice_family_for(model);
  bool spice_labelled = spice != SPICE_NONE && spice_label(spice, step, mnemonic, sizeof mnemonic);
  const voyager_catalog *voyager = voyager_catalog_for(model);
  /* These three HP-19C codes store FIX, SCI and ENG in that order,
     as paired with the HP-29C in HP's Applications Book. */
  const char *format_key = step->code[1];
  int digit = hp19c && step->count == 3 ? spice_digit(step->code[2]) : -1;
  if (hp19c && step->count == 3 && !strcmp(step->code[0], "16") &&
      format_key[0] == '1' && format_key[1] >= '3' && format_key[1] <= '5' &&
      !format_key[2] && digit >= 0) {
    static const char *const formats[] = {"FIX", "SCI", "ENG"};
    snprintf(mnemonic, sizeof mnemonic, "f %s %d", formats[format_key[1] - '3'], digit);
  } else if (override) {
    snprintf(mnemonic, sizeof mnemonic, "%s", override);
  } else if (voyager) {
    if (!voyager_mnemonic(voyager->model, step, mnemonic, sizeof mnemonic)) {
      out[0] = 0;
      return false;
    }
  } else if (!spice_labelled && (!hp15c || !hp15c_override(step, mnemonic, sizeof mnemonic))) {
    const char *codes[NP_PROG_MAX_CODES];
    for (int i = 0; i < step->count; i++) codes[i] = step->code[i];
    if (!np_progmem_mnemonic(hp15c ? "15c" : model, codes, step->count, mnemonic, sizeof mnemonic)) {
      out[0] = 0;
      return false;
    }
    if (hp15c && step->count > 1) {
      const char *operand = codes[step->count - 1];
      char letter = hp15c_label_letter(operand);
      size_t n = strlen(mnemonic);
      if (letter && n > 2 && mnemonic[n - 3] == ' ' && !strcmp(mnemonic + n - 2, operand)) {
        mnemonic[n - 2] = letter;
        mnemonic[n - 1] = 0;
      }
    }
    bool indirect = step->count > 1 &&
      ((hp29c && (!strcmp(codes[0], "23") || !strcmp(codes[0], "24")) &&
        !strcmp(codes[step->count - 1], "22")) ||
       (hp19c && (!strcmp(codes[0], "45") || !strcmp(codes[0], "55")) &&
        !strcmp(codes[step->count - 1], "12")));
    if (indirect) {
      size_t n = strlen(mnemonic);
      if (n >= 3 && mnemonic[n - 3] == ' ' && !strcmp(mnemonic + n - 2, codes[step->count - 1])) {
        mnemonic[n - 2] = 'i';
        mnemonic[n - 1] = 0;
      }
    }
  }
  const char *suffix = hp15c && step->user ? " (USER)" : "";
  if (strlen(mnemonic) + strlen(suffix) >= size) {
    out[0] = 0;
    return false;
  }
  snprintf(out, size, "%s%s", mnemonic, suffix);
  return true;
}

bool np_progmem_mnemonic_catalog_step(const char *model, size_t index,
                                      np_progmem_step *step) {
  if (!step) return false;
  catalog_entry entry = entry_for(model, hp15c_model(model), voyager_catalog_for(model), index);
  if (!entry.codes) return false;
  np_progmem_step choice = {.user = entry.user};
  for (const char *code = entry.codes; *code;) {
    size_t n = strcspn(code, " ");
    if (choice.count == NP_PROG_MAX_CODES || n >= sizeof choice.code[0]) return false;
    memcpy(choice.code[choice.count++], code, n);
    code += n;
    if (*code) code++;
  }
  if (!np_progmem_mnemonic_label(model, &choice, choice.mnemonic, sizeof choice.mnemonic)) return false;
  *step = choice;
  return true;
}

bool np_progmem_mnemonic_catalog_find(const char *model, const np_progmem_step *step,
                                      size_t *index) {
  if (!step || !index || step->count < 1 || step->count > NP_PROG_MAX_CODES) return false;
  bool hp15c = hp15c_model(model);
  const voyager_catalog *voyager = voyager_catalog_for(model);
  spice_family spice = spice_family_for(model);

  char codes[NP_PROG_MAX_CODES * sizeof step->code[0]] = "";
  size_t used = 0;
  for (int i = 0; i < step->count; i++) {
    if (i) codes[used++] = ' ';
    if (voyager) {
      if (!step->code[i][0] || !memchr(step->code[i], 0, sizeof step->code[i])) return false;
      voyager_code(voyager->model, step, i, codes + used);
      used += strlen(codes + used);
      continue;
    }
    const char *token = step->code[i];
    const char *end = memchr(token, 0, sizeof step->code[i]);
    if (!end || end == token) return false;
    /* Spice pads only absolute branch addresses. Signed keys and dotted
       operands retain their spelling. */
    bool padded = (!hp15c && spice == SPICE_NONE) || spice_address_operand(spice, step, i);
    if (!padded && end - token == 2 && token[0] == '0' && isdigit((unsigned char)token[1])) token++;
    if (padded && end - token == 1 && isdigit((unsigned char)token[0])) codes[used++] = '0';
    size_t length = (size_t)(end - token);
    memcpy(codes + used, token, length);
    used += length;
  }
  for (size_t i = 0;; i++) {
    catalog_entry entry = entry_for(model, hp15c, voyager, i);
    if (!entry.codes) return false;
    if (entry.user == step->user && !strcmp(entry.codes, codes)) {
      *index = i;
      return true;
    }
  }
}
