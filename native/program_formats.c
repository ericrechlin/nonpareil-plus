/* SPDX-License-Identifier: GPL-2.0-or-later */
/* Writers for other calculator programs' program files. The layouts follow
   each program's documentation and the files it writes; see
   doc/native/program-listing-format.md. */
#include "program_formats.h"

#include <ctype.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

/* One step's key codes. The HP-15C USER marker is not a key. */
typedef struct {
  char key[4][4];
  int count;
  bool user;
} format_codes;

static bool split_codes(const char *codes, format_codes *out) {
  *out = (format_codes){0};
  for (const char *p = codes; *p;) {
    p += strspn(p, " ,");
    size_t n = strcspn(p, " ,");
    if (!n) break;
    if (n == 1 && *p == 'u') out->user = true;
    else {
      if (n > 3 || out->count == 4) return false;
      memcpy(out->key[out->count++], p, n);
    }
    p += n;
  }
  return out->count > 0;
}

static bool starts(const char *text, const char *prefix) {
  return !strncmp(text, prefix, strlen(prefix));
}

static bool panamatik_model(const char *model, const char **header) {
  static const struct { const char *model, *header; } list[] = {
    {"25", "HP25"}, {"25c", "HP25"}, {"29c", "HP29C"}, {"19c", "HP19"}, {"33e", "HP33"},
    {"33c", "HP33"}, {"34c", "HP34C"}, {"38e", "HP38"}, {"38c", "HP38"}, {"65", "HP65"},
    {"67", "HP67"}, {"97", "HP67"},
  };
  for (size_t i = 0; i < sizeof list / sizeof *list; i++)
    if (!strcmp(model, list[i].model)) {
      if (header) *header = list[i].header;
      return true;
    }
  return false;
}

/* The models whose programs are key codes: each has the Torsten Manz format. */
#define MANZ_EXTENSION(model) model   /* the one place for the extension rule */
#define MANZ(model) {model, MANZ_EXTENSION(model)}

static const struct { const char *model, *extension; } manz_models[] = {
  MANZ("10c"), MANZ("11c"), MANZ("12c"), MANZ("15c"), MANZ("16c"), MANZ("19c"), MANZ("25"),
  MANZ("25c"), MANZ("29c"), MANZ("33c"), MANZ("33e"), MANZ("34c"), MANZ("38c"), MANZ("38e"),
  MANZ("55"), MANZ("65"), MANZ("67"), MANZ("95c"), MANZ("97"),
};

/* The table's row for a model or one of its variants, such as 15c-192; -1 if none. */
static int manz_model(const char *model) {
  for (size_t i = 0; i < sizeof manz_models / sizeof *manz_models; i++) {
    size_t n = strlen(manz_models[i].model);
    if (!strncmp(model, manz_models[i].model, n) && (!model[n] || model[n] == '-')) return (int)i;
  }
  return -1;
}

int np_program_formats(const char *model, np_program_format out[NP_PROGRAM_FORMATS]) {
  int n = 0;
  out[n++] = (np_program_format){"nonpareil", "Program listing", "txt", false};
  bool is15 = starts(model, "15c"), is16 = starts(model, "16c");
  bool is11 = !strcmp(model, "11c"), is12 = !strcmp(model, "12c"), is10 = !strcmp(model, "10c");
  if (is10 || is11 || is12 || is15 || is16)
    out[n++] = (np_program_format){"nutem", "NutEm/PC listing",
                                   is10 ? "10Clst" : is11 ? "11Clst" : is12 ? "12Clst" :
                                   is15 ? "15Clst" : "16Clst", false};
  int manz = manz_model(model);
  if (manz >= 0)
    /* The programs named are the released ones that open the file for this model. The HP-15C
       Simulator's own files are UTF-16. */
    out[n++] = (np_program_format){"manz",
                                   is15 ? "Torsten Manz format (HP-15C Simulator, JRPN, VoyagerCalc)" :
                                   is16 ? "Torsten Manz format (JRPN, VoyagerCalc)" : "Torsten Manz format",
                                   manz_models[manz].extension, is15};
  if (is11 || is12 || is15)
    out[n++] = (np_program_format){"rlm", is11 ? "RLM-11C" : is12 ? "RLM-12C" : "RLM-15C",
                                   is11 ? "11c" : is12 ? "12c" : "15c", false};
  if (panamatik_model(model, NULL))
    out[n++] = (np_program_format){"panamatik", "Panamatik emulator program", "txt", false};
  if (starts(model, "41"))
    out[n++] = (np_program_format){"hp41uc", "HP41UC text", "txt", false};
  return n;
}

/* ---- NutEm/PC ------------------------------------------------------------ */

/* Each key is two columns wide. The comma joins keys as the calculator's
   handbook prints them. */
static void key_field(char *out, size_t size, const char *model, const format_codes *c) {
  size_t used = 0;
  bool all = c->count == 3 && (starts(model, "11c") || starts(model, "15c") || starts(model, "16c"));
  /* The HP-12C uses it only for g GTO: 43,33 11 but 44 10  0. */
  bool first = c->count == 3 && !strcmp(model, "12c") && !strcmp(c->key[1], "33");
  out[0] = 0;
  for (int i = 0; i < c->count && used < size; i++) {
    const char *join = !i ? "" : all || (first && i == 1) ? "," : " ";
    /* The HP-12C writes a GTO line number with two digits. */
    const char *pad = first && i == 2 && strlen(c->key[i]) == 1 ? "0" : "";
    used += (size_t)snprintf(out + used, size - used, "%s%s%*s", join, pad, *pad ? 1 : 2,
                             c->key[i]);
  }
}

/* ---- Torsten Manz format ------------------------------------------------- */
/* The HP-15C Simulator's own format. JRPN reads and writes it for the 15C and 16C; VoyagerCalc
   reads and writes the 15C's and can read the 16C's. No other program is known to read it for
   the other models: their files are the same layout, with the model in a comment line. */

/* The spelling its own files use for the key codes of one step. */
static bool manz_name(const format_codes *c, char *out, size_t size) {
  static const char *const plain[50] = {
    "0", "1", "2", "3", "4", "5", "6", "7", "8", "9",
    "÷", "√x̅", "eˣ", "10ˣ", "yˣ", "1/x", "CHS", NULL, NULL, NULL,
    "×", NULL, "GTO", "SIN", "COS", "TAN", "EEX", NULL, NULL, NULL,
    "−", "R/S", "GSB", "R⬇", "x↔y", NULL, "ENTER", NULL, NULL, NULL,
    "+", NULL, NULL, NULL, "STO", "RCL", NULL, NULL, ".", "∑+",
  };
  static const char *const f[50] = {
    "x!", "→\xe2\x80\x89R", "→\xe2\x80\x89H.MS", "→\xe2\x80\x89RAD", "Χ↔", "DSE", "ISG",
    "FIX", "SCI", "ENG",
    "SOLVE", "A", "B", "C", "D", "E", "MATRIX", NULL, NULL, NULL,
    "∫xy", "LBL", "HYP", "DIM", "(i)", "I", "RESULT", NULL, NULL, NULL,
    "Re↔Im", "PSE", "∑", NULL, "REG", NULL, "RAN\xe2\x80\x89#", NULL, NULL, NULL,
    "P\xe2\x80\x89y,x", NULL, NULL, NULL, "FRAC", NULL, NULL, NULL, "ŷ,r", "L.R.",
  };
  static const char *const g[50] = {
    "x̅", "→P", "→H", "→DEG", "SF", "CF", "F?", "DEG", "RAD", "GRD",
    "x≤y", "x²", "LN", "LOG", "%", "Δ%", "ABS", NULL, NULL, NULL,
    "x=0", NULL, "HYP⁻¹", "SIN⁻¹", "COS⁻¹", "TAN⁻¹", "π", NULL, NULL, NULL,
    "TEST", NULL, "RTN", "R⬆", "RND", "CLx", "LSTΧ", NULL, NULL, NULL,
    "Cy,x", NULL, NULL, NULL, "INT", NULL, NULL, NULL, "s", "∑−",
  };
  static const char *const test[10] = {
    "x≠0", "x>0", "x<0", "x≥0", "x≤0", "x=y", "x≠y", "x>y", "x<y", "x≥y",
  };
  const char *const *table = plain;
  const char *prefix = "";
  int i = 0;
  if (c->count > 1 && !strcmp(c->key[0], "42")) table = f, prefix = "f ", i = 1;
  else if (c->count > 1 && !strcmp(c->key[0], "43")) table = g, prefix = "g ", i = 1;
  size_t used = (size_t)snprintf(out, size, "%s", prefix);
  int previous = -1;
  for (int first = i; i < c->count && used < size; i++) {
    const char *key = c->key[i];
    char *end;
    long code = *key == '.' ? -1 : strtol(key, &end, 10);
    const char *word = NULL;
    if (i == first) {
      if (code >= 0 && code < 50) word = table[code];
    } else if (*key == '.') word = key;
    else if (table == g && previous == 30 && code >= 0 && code < 10) word = test[code];
    else if (code >= 0 && code < 10) word = key;
    else if (table == f && previous == 22) word = code >= 23 && code <= 25 ? plain[code] : NULL;
    else if (table == g && previous == 22) word = code >= 23 && code <= 25 ? plain[code] : NULL;
    else {
      static const char *const operand[] = {"A", "B", "C", "D", "E"};
      if (code >= 11 && code <= 15) word = operand[code - 11];
      else if (code == 16) word = "MATRIX";
      else if (code == 23) word = "DIM";
      else if (code == 24) word = "(i)";
      else if (code == 25) word = "I";
      else if (code == 26) word = "RESULT";
      else if (code == 36) word = "RAN\xe2\x80\x89#";
      else if (code == 43) word = "g";
      else if (code == 49) word = "∑+";
      else if (code == 10) word = "÷";
      else if (code == 20) word = "×";
      else if (code == 30) word = "−";
      else if (code == 40) word = "+";
    }
    if (!word) return false;
    used += (size_t)snprintf(out + used, size - used, "%s%s", i == first ? "" : " ", word);
    previous = (int)code;
  }
  return used < size;
}

/* The spelling JRPN's 16C files use for a step: the catalog's name with the few differences its own
   files show (R⬇, x↔y, a plain minus, no question mark on a test). The simulator reads only the key
   codes; these words are notes. */
static void jrpn_name(const char *name, char *out, size_t size) {
  static const char *const swap[][2] = {
    {"R↓", "R⬇"}, {"R↑", "R⬆"}, {"X⇄Y", "x↔y"}, {"x⇄", "x↔"}, {"−", "-"},
    {"dbl mult", "DBL×"}, {"DBL div", "DBL÷"}, {"g √", "g √x"},
  };
  size_t used = 0;
  for (const char *p = name; *p && used + 8 < size;) {
    bool done = false;
    for (size_t i = 0; i < sizeof swap / sizeof *swap && !done; i++) {
      size_t length = strlen(swap[i][0]);
      if (!strncmp(p, swap[i][0], length) && (strcmp(swap[i][0], "g √") || !p[length])) {
        used += (size_t)snprintf(out + used, size - used, "%s", swap[i][1]);
        p += length;
        done = true;
      }
    }
    if (!done && *p == '?' && !p[1] && p > name) p++;   /* "x≠0?" is written "x≠0" */
    else if (!done) out[used++] = *p++;
  }
  out[used] = 0;
}

#define MANZ_RULE "# ------------------------------------------------------------------------------\r\n"

/* ---- HP41UC -------------------------------------------------------------- */

/* An HP-41 register or label operand byte. */
static void hp41_operand(unsigned byte, char *out, size_t size) {
  static const char special[] = "ABCDEFGHIJTZYXLMNOPQ";
  unsigned value = byte & 0x7f;
  if (value < 100) snprintf(out, size, "%02u", value);
  else if (value - 100 >= 2 && value - 102 < sizeof special - 1) snprintf(out, size, "%c", special[value - 102]);
  else snprintf(out, size, "%u", value);
}

/* Our BYTES steps are encodings without a name of their own. HP41UC writes
   indirect jumps, text with any character and number entry itself. */
static bool hp41uc_bytes(const char *hex, char *out, size_t size) {
  unsigned byte[32];
  size_t n = 0;
  for (int used = 0; n < 32 && sscanf(hex, " %2x%n", &byte[n], &used) == 1; hex += used) n++;
  if (!n) return false;
  if (n == 2 && (byte[0] == 0xae || byte[0] == 0x99)) {
    char operand[8];
    hp41_operand(byte[1], operand, sizeof operand);
    const char *op = byte[0] == 0x99 ? (byte[1] & 0x80 ? "SREG IND" : "SREG")
                     : (byte[1] & 0x80 ? "XEQ IND" : "GTO IND");
    return (size_t)snprintf(out, size, "%s %s", op, operand) < size;
  }
  size_t used = 0;
  if (byte[0] >= 0xf1 && n == (size_t)(byte[0] - 0xf0) + 1) {
    bool append = byte[1] == 0x7f;
    used = (size_t)snprintf(out, size, "%s\"", append ? ">" : "");
    for (size_t i = 1 + append; i < n && used + 6 < size; i++)
      if (byte[i] >= 32 && byte[i] < 127 && byte[i] != '"' && byte[i] != '\\')
        out[used++] = (char)byte[i];
      else used += (size_t)snprintf(out + used, size - used, "\\x%02X", byte[i]);
    if (used + 2 > size) return false;
    out[used++] = '"';
    out[used] = 0;
    return true;
  }
  for (size_t i = 0; i < n; i++) {
    static const char *const digit[] = {"0", "1", "2", "3", "4", "5", "6", "7", "8", "9", ".", " E", "-"};
    if (byte[i] < 0x10 || byte[i] > 0x1c || used + 3 >= size) return false;
    used += (size_t)snprintf(out + used, size - used, "%s", digit[byte[i] - 0x10]);
  }
  return true;
}

static bool hp41uc_line(const char *name, char *out, size_t size) {
  static const struct { const char *ours, *theirs; } whole[] = {
    {"Rv", "RDN"}, {"FRAC", "FRC"}, {"->R", "P-R"}, {"->P", "R-P"}, {"CLREG", "CLRG"},
    {"->H", "HR"}, {"->H.MS", "HMS"}, {"H.MS+", "HMS+"}, {"H.MS-", "HMS-"}, {"SIGMA+", "S+"},
    {"SIGMA-", "S-"}, {"D->R", "D-R"}, {"R->D", "R-D"}, {"STD DEV", "SDEV"}, {"CLSIGMA", "CLS"},
    {"CLSTK", "CLST"}, {"DELTA%", "%CH"}, {"X!=0?", "X#0?"}, {"X!=Y?", "X#Y?"},
  };
  if (!strncmp(name, "BYTES ", 6)) return hp41uc_bytes(name + 6, out, size);
  char listed[1024];
  if (!*name || !np_listing_hp41_name(name, true, listed, sizeof listed)) return false;
  for (const unsigned char *p = (const unsigned char *)listed; *p; p++)
    if (*p < 32 || *p >= 127) return false;
  const char *result = listed;
  for (size_t i = 0; i < sizeof whole / sizeof *whole; i++)
    if (!strcmp(listed, whole[i].ours)) result = whole[i].theirs;
  int n;
  static const char *const numbered[] = {"FIX ", "SCI ", "ENG ", "SF ", "CF ", "FS? ", "FC? ",
                                         "FS?C ", "FC?C ", "TONE "};
  if (starts(listed, "STO ") && listed[4] && strchr("+-*/", listed[4]) && listed[5] == ' ')
    n = snprintf(out, size, "ST%c %s", listed[4], listed + 6);
  else if (starts(listed, "|-\"")) n = snprintf(out, size, ">%s", listed + 2);
  else {
    n = snprintf(out, size, "%s", result);
    for (size_t i = 0; i < sizeof numbered / sizeof *numbered; i++) {
      size_t length = strlen(numbered[i]);
      if (starts(listed, numbered[i]) && listed[length] >= '0' && listed[length] <= '9' &&
          !listed[length + 1])
        n = snprintf(out, size, "%s0%c", numbered[i], listed[length]);
    }
  }
  if (n < 0 || (size_t)n >= size) return false;
  /* A text starting with ">" would read back as an append. */
  if (!strncmp(out, "\">", 2)) {
    size_t length = strlen(out);
    if (length + 4 > size) return false;
    memmove(out + 5, out + 2, length - 1);
    memcpy(out + 1, "\\x3E", 4);
  }
  /* It writes the up arrow of the HP-41 as the ASCII character in its place. */
  for (char *p = strstr(out, "\\x5E"); p; p = strstr(p + 1, "\\x5E")) {
    *p = '^';
    memmove(p + 1, p + 4, strlen(p + 4) + 1);
  }
  return true;
}

static bool number_line(const char *name) {
  return name[strspn(name, "0123456789.Ee- ")] == 0 && strpbrk(name, "0123456789.");
}

/* ---- Panamatik ----------------------------------------------------------- */

bool np_format_panamatik_name(const char *model, const char *name, char *out, size_t size) {
  /* Where the emulators spell a command differently from our listings. "*" is
     every model; the others are the emulator family. */
  static const struct { const char *models, *ours, *theirs; } spelled[] = {
    {"38", "12*", "12x"}, {"38", "CF 0", "CF0"}, {"38", "DELTADAYS", "DAYS"}, {"38", "FACT", "n!"},
    {"38", "INT", "INTG"}, {"38", "SIMPLE INTEREST", "INT"}, {"38", "WEIGHTED MEAN", "/xw"},
    {"38", "XHAT, R", "x^,r"}, {"38", "YHAT, R", "y^,r"}, {"38", "DELTA%", "D%"},
    {"33", "CLSIGMA", "CLSTK"}, {"33 34", "XHAT", "x^"}, {"33 34", "YHAT", "y^"},
    {"29 19 34 38", "CLSIGMA", "CLE"}, {"34", "DELTA%", "D%"}, {"34", "FACT", "x!"},
    {"34", "INTEGRATE A", "INTEG A"}, {"34", "INTEGRATE B", "INTEG B"},
    {"34", "INTEGRATE 0", "INTEG 0"}, {"34", "INTEGRATE 1", "INTEG 1"},
    {"34", "INTEGRATE 2", "INTEG 2"}, {"34", "INTEGRATE 3", "INTEG 3"},
    {"34", "X<> (i)", "X<>(i)"}, {"34 67 97", "X<> I", "X<>I"},
    {"67 97", "DELTA%", "%CH"}, {"67 97", "DSP i", "DSP (i)"}, {"67 97", "DSZ i", "DSZ (i)"},
    {"67 97", "FACT", "N!"}, {"67 97", "GSB i", "GSB (i)"}, {"67 97", "GTO i", "GTO (i)"},
    {"67 97", "ISZ i", "ISZ (i)"}, {"67 97", "MRG", "MERGE"},
    {"67 97", "RCL i", "RCL (i)"}, {"67 97", "RCLSIGMA", "RCL E+"}, {"67 97", "R^", "ROLL UP"},
    {"67 97", "SPACE", "SPC"}, {"67 97", "STO i", "STO (i)"}, {"67 97", "STO + i", "STO + (i)"},
    {"67 97", "STO - i", "STO - (i)"}, {"67 97", "STO * i", "STO * (i)"},
    {"67 97", "STO / i", "STO / (i)"}, {"67 97", "WDTA", "W/DATA"},
    /* The HP-67 file of an HP-97 program uses the HP-67 names of its print keys. */
    {"97", "PRT X", "-X-"}, {"97", "PRT REG", "REG"}, {"97", "PRT STK", "STK"},
    {"19", "PRT X", "PRX"}, {"19", "SPACE", "PRSPC"}, {"19", "PRT STK", "PRSTK"},
    {"19", "PRT REG", "PRREG"}, {"19", "PRT SIGMA", NULL},
    /* Commands their programs have no name for. */
    {"33", "RCL SIGMA+", NULL}, {"38", "RCL 12*", NULL}, {"38", "RCL 12/", NULL},
    {"38", "RCL CFJ", NULL}, {"38", "RCL NJ", NULL}, {"38", "SCI", NULL}, {"97", "SF 4", NULL},
    {"97", "CF 4", NULL},
    {"33 34", "D->R", "->RAD"}, {"33 34", "R->D", "->DEG"}, {"33 34", "R", "r"},
    {"38", "CFJ", "CFj"}, {"38", "CL FIN", "CLFIN"}, {"38", "I", "i"}, {"38", "N", "n"},
    {"38", "NJ", "Nj"}, {"38", "RCL N", "RCL n"}, {"38", "STO N", "STO n"},
    {"65", "F", "f"}, {"65", "F-1", "f-1"}, {"65", "G", "g"}, {"65", "X", "*"},
    {"*", "1/X", "1/x"}, {"*", "10^X", "10^x"}, {"*", "E^X", "e^x"}, {"*", "X^2", "x^2"},
    {"*", "PSE", "PAUSE"}, {"*", "ACOS", "COS-1"}, {"*", "ASIN", "SIN-1"}, {"*", "ATAN", "TAN-1"},
    {"*", "GRAD", "GRD"}, {"*", "MEAN", "/x"}, {"*", "Rv", "ROLL"}, {"*", "SIGMA+", "E+"},
    {"*", "SIGMA-", "E-"}, {"*", "RCL SIGMA+", "RCL E+"}, {"*", "STD DEV", "s"},
  };
  char plain[128];
  if (!np_listing_name(model, name, plain, sizeof plain)) return false;
  char family[3];
  snprintf(family, sizeof family, "%.2s", model);
  const char *result = plain;
  for (size_t i = 0; i < sizeof spelled / sizeof *spelled; i++)
    if (!strcmp(plain, spelled[i].ours) &&
        (!strcmp(spelled[i].models, "*") || strstr(spelled[i].models, family))) {
      result = spelled[i].theirs;
      if (!result) return false;
      break;
    }
  /* Comparisons are written with a small x and without the question mark. */
  char compare[16];
  size_t length = strlen(result);
  if (result == plain && *plain == 'X' && length > 2 && length < sizeof compare &&
      plain[length - 1] == '?' && strpbrk(plain, "=<>")) {
    snprintf(compare, sizeof compare, "x%.*s", (int)length - 2, plain + 1);
    for (char *c = compare + 1; *c; c++)
      if (*c == 'Y') *c = 'y';
    result = compare;
  }
  return (size_t)snprintf(out, size, "%s", result) < size;
}

/* ---- Writer -------------------------------------------------------------- */

/* A title is free text, but each file gives it one line. Line breaks and other
   controls become spaces; bytes that are not whole UTF-8 characters, such as a
   letter cut in half by a length limit, are dropped. */
static void title_line(const char *title, char *out, size_t size) {
  const unsigned char *p = (const unsigned char *)(title ? title : "");
  size_t used = 0;
  while (*p) {
    int length = *p < 0x80 ? 1 : (*p & 0xe0) == 0xc0 ? 2 : (*p & 0xf0) == 0xe0 ? 3
                 : (*p & 0xf8) == 0xf0 ? 4 : 0;
    uint32_t c = length > 1 ? *p & (0x7fu >> length) : *p;
    int have = 1;
    while (have < length && (p[have] & 0xc0) == 0x80) c = c << 6 | (p[have++] & 0x3f);
    if (!length || have < length || (length == 2 && c < 0x80) || (length == 3 && c < 0x800) ||
        (length == 4 && (c < 0x10000 || c > 0x10ffff)) || (c >= 0xd800 && c <= 0xdfff)) {
      p++;
      continue;
    }
    bool space = c <= 0x20 || (c >= 0x7f && c <= 0x9f) || c == 0x2028 || c == 0x2029;
    if (used + (size_t)length >= size) break;
    if (!space) {
      memcpy(out + used, p, (size_t)length);
      used += (size_t)length;
    } else if (used && out[used - 1] != ' ') {
      out[used++] = ' ';
    }
    p += length;
  }
  while (used && out[used - 1] == ' ') used--;
  out[used] = 0;
}

char *np_format_listing(const char *format, const char *model, const np_editor_row *row,
                        int count, const char *title, char *error, size_t size) {
  np_program_format list[NP_PROGRAM_FORMATS];
  int formats = np_program_formats(model, list), found = -1;
  for (int i = 1; i < formats; i++)
    if (!strcmp(list[i].id, format)) found = i;
  if (found < 0) {
    snprintf(error, size, "That file format does not have HP-%s programs.", model);
    return NULL;
  }
  const char *program = list[found].label;
  char clean[160];
  title_line(title, clean, sizeof clean);
  title = clean;
  np_listing_text text = {0};
  const char *header = NULL;
  bool ok = true;
  if (!strcmp(format, "nutem")) {
    char upper[8] = "";
    for (int i = 0; i < 3 && model[i]; i++)
      upper[i] = model[i] == 'c' ? 'C' : model[i];
    ok = np_listing_append(&text, "#! %s under NutEm/PC\r\n", upper);
    if (ok && title && *title) ok = np_listing_append(&text, "* %s\r\n", title);
  } else if (!strcmp(format, "manz") && !starts(model, "15c")) {
    char upper[8] = "";
    const char *base = manz_models[manz_model(model)].model;
    for (int i = 0; base[i] && i < 7; i++) upper[i] = (char)toupper((unsigned char)base[i]);
    ok = np_listing_append(&text, "#  Program produced by Nonpareil+ for the HP-%s.\r\n", upper);
    if (ok && title && *title) ok = np_listing_append(&text, "#  %s\r\n", title);
    if (ok) ok = np_listing_append(&text, "\r\n   000 {          } \r\n");
  } else if (!strcmp(format, "manz")) {
    ok = np_listing_append(&text, MANZ_RULE "# HP-15C Simulator program\r\n"
                                  "# Written by Nonpareil\r\n" MANZ_RULE);
    if (ok && title && *title) ok = np_listing_append(&text, "#T:%s\r\n" MANZ_RULE, title);
    if (ok) ok = np_listing_append(&text, "\r\n   000 {             } \r\n");
  } else if (!strcmp(format, "rlm")) {
    ok = np_listing_append(&text, "{\n  \"ID\": \"%s\",\n  \"TYPE\": \"MEMORY\",\n"
                                  "  \"LOGIC\": \"RPN\",\n  \"PRG\": {",
                           !strcmp(model, "11c") ? "11C" : !strcmp(model, "12c") ? "12C" : "15C");
  } else if (!strcmp(format, "panamatik")) {
    panamatik_model(model, &header);
    ok = np_listing_append(&text, "%s\n\nPROGRAM 1\nNAME %s\n\n", header,
                           title && *title ? title : "PROGRAM");
  }
  for (int i = 0; ok && i < count; i++) {
    const char *name = row[i].mnemonic, *reason = NULL;
    format_codes c = {0};
    char words[1024];
    /* The byte that separates two numbers is not written: HP41UC adds it. */
    if (!strcmp(format, "hp41uc") && !strcmp(name, "BYTES 00") && i && i + 1 < count &&
        number_line(row[i - 1].mnemonic) && number_line(row[i + 1].mnemonic))
      continue;
    if (strcmp(format, "hp41uc") && !split_codes(row[i].codes, &c))
      reason = "it has no key code";
    else if (!strcmp(format, "nutem")) {
      char keys[32], ascii[128];
      if (c.user) reason = "its listing has no way to mark a USER mode step";
      else if (!np_listing_name(model, name, ascii, sizeof ascii)) reason = "it has no plain name";
      else {
        key_field(keys, sizeof keys, model, &c);
        ok = np_listing_append(&text, "%0*d-%8s  %s\r\n",
                               starts(model, "12c") || starts(model, "10c") ? 2 : 3, i + 1, keys, ascii);
      }
    } else if (!strcmp(format, "manz")) {
      char keys[32] = "";
      size_t used = 0;
      for (int j = 0; j < c.count && used < sizeof keys; j++)
        used += (size_t)snprintf(keys + used, sizeof keys - used, "%s%2s", j ? " " : "", c.key[j]);
      if (c.user && used + 3 < sizeof keys) strcat(keys, "  u");
      if (!starts(model, "15c")) {
        if (starts(model, "16c")) {
          /* JRPN writes the hexadecimal keys in capitals. */
          for (char *k = keys; *k; k++)
            if (*k == 'b' || *k == 'd') *k -= 32;
          jrpn_name(name, words, sizeof words);
        } else snprintf(words, sizeof words, "%s", name);
        if (c.user) reason = "its file has no way to mark a USER mode step";
        else ok = np_listing_append(&text, "   %03d {%9s } %s\r\n", i + 1, keys, words);
      } else if (!manz_name(&c, words, sizeof words)) reason = "the simulator has no name for it";
      else ok = np_listing_append(&text, "   %03d {%12s } %s\r\n", i + 1, keys, words);
    } else if (!strcmp(format, "rlm")) {
      if (c.user) reason = "its file has no way to mark a USER mode step";
      else {
        ok = np_listing_append(&text, "%s\n    \"%03d\": \"", i ? "," : "", i + 1);
        for (int j = 0; ok && j < c.count; j++) {
          /* The HP-12C program files write a line number with three digits. */
          bool line = !strcmp(model, "12c") && j == 2 && !strcmp(c.key[1], "33");
          ok = line ? np_listing_append(&text, "|%03d", atoi(c.key[j]))
                    : np_listing_append(&text, "%s%s", j ? "|" : "", c.key[j]);
        }
        if (ok) ok = np_listing_append(&text, "\"");
      }
    } else if (!strcmp(format, "panamatik")) {
      char keys[32] = "";
      size_t used = 0;
      /* The HP-97 goes into an HP-67 file, where only the names apply. */
      for (int j = 0; strcmp(model, "97") && j < c.count && used < sizeof keys; j++)
        /* The emulators read a key code only as two characters. */
        used += (size_t)snprintf(keys + used, sizeof keys - used, "%s%s%s", j ? " " : "",
                                 strlen(c.key[j]) == 1 ? "0" : "", c.key[j]);
      bool wide = !strcmp(model, "34c") || !strcmp(model, "67") || !strcmp(model, "97");
      if (!np_format_panamatik_name(model, name, words, sizeof words)) reason = "it has no name in the file";
      else if (*keys)
        ok = np_listing_append(&text, "%0*d  %-9s%s%s\n", wide ? 3 : 2, i + 1, keys,
                               strlen(keys) >= 9 ? " " : "", words);
      else ok = np_listing_append(&text, "%0*d  %s\n", wide ? 3 : 2, i + 1, words);
    } else if (!strcmp(format, "hp41uc")) {
      if (!hp41uc_line(name, words, sizeof words)) reason = "it has no text form";
      else ok = np_listing_append(&text, "%s\r\n", words);
    }
    if (reason) {
      snprintf(error, size, "%s cannot hold step %d (%s): %s.", program, i + 1, name, reason);
      free(text.s);
      return NULL;
    }
  }
  if (ok && !strcmp(format, "manz") && !starts(model, "15c")) ok = np_listing_append(&text, "\r\n# End.\r\n");
  else if (ok && !strcmp(format, "manz")) ok = np_listing_append(&text, "\r\n" MANZ_RULE);
  else if (ok && !strcmp(format, "rlm")) ok = np_listing_append(&text, "\n  }\n}\n");
  else if (ok && !strcmp(format, "panamatik")) ok = np_listing_append(&text, "\nEND\n");
  if (ok) return text.s;
  free(text.s);
  snprintf(error, size, "Not enough memory to export this program.");
  return NULL;
}
