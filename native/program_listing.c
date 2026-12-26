/* SPDX-License-Identifier: GPL-2.0-or-later */
#include "program_listing.h"

#include <ctype.h>
#include <stdarg.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <stdint.h>
#include <strings.h>

bool np_listing_append(np_listing_text *text, const char *format, ...) {
  va_list args;
  va_start(args, format);
  int n = vsnprintf(NULL, 0, format, args);
  va_end(args);
  if (n < 0)
    return false;
  size_t need = text->used + (size_t)n + 1;
  if (need > text->cap) {
    size_t capacity = need + need / 2;
    char *next = realloc(text->s, capacity);
    if (!next)
      return false;
    text->s = next;
    text->cap = capacity;
  }
  va_start(args, format);
  vsnprintf(text->s + text->used, text->cap - text->used, format, args);
  va_end(args);
  text->used += n;
  return true;
}

static size_t encode_utf8(uint32_t value, char *out) {
  if (value < 0x80) {
    out[0] = (char)value;
    return 1;
  }
  size_t n = value < 0x800 ? 2 : value < 0x10000 ? 3 : 4;
  for (size_t i = n - 1; i; i--) {
    out[i] = (char)(0x80 | (value & 63));
    value >>= 6;
  }
  out[0] = (char)((n == 2 ? 0xc0 : n == 3 ? 0xe0 : 0xf0) | value);
  return n;
}

static unsigned utf16_word(const unsigned char *at, bool little) {
  return little ? at[0] | at[1] << 8 : at[0] << 8 | at[1];
}

char *np_listing_decode(const void *bytes, size_t length, char *error, size_t size) {
  const unsigned char *input = bytes;
  if (!bytes || length > 1024 * 1024) {
    snprintf(error, size, "Program listing exceeds 1 MiB.");
    return NULL;
  }
  bool little = length >= 2 && input[0] == 0xff && input[1] == 0xfe;
  bool utf16 = little || (length >= 2 && input[0] == 0xfe && input[1] == 0xff);
  size_t at = utf16 ? 2 : length >= 3 && !memcmp(input, "\xef\xbb\xbf", 3) ? 3 : 0;
  char *out = malloc(length * (utf16 ? 2 : 1) + 1);
  if (!out) {
    snprintf(error, size, "Out of memory.");
    return NULL;
  }
  size_t used = 0;
  bool previous_cr = false;
  int line = 1;
  while (at < length) {
    uint32_t value;
    if (utf16) {
      if (length - at < 2) goto invalid;
      value = utf16_word(input + at, little);
      at += 2;
      if (value >= 0xd800 && value <= 0xdbff) {
        if (length - at < 2) goto invalid;
        unsigned low = utf16_word(input + at, little);
        if (low < 0xdc00 || low > 0xdfff) goto invalid;
        value = 0x10000 + ((value - 0xd800) << 10) + low - 0xdc00;
        at += 2;
      }
    } else {
      value = input[at++];
      if (value >= 0x80) {
        size_t extra = value < 0xe0 ? 1 : value < 0xf0 ? 2 : 3;
        if (value < 0xc2 || value > 0xf4 || length - at < extra) goto invalid;
        value &= (1u << (6 - extra)) - 1;
        for (size_t i = 0; i < extra; i++) {
          unsigned byte = input[at++];
          if ((byte & 0xc0) != 0x80) goto invalid;
          value = (value << 6) | (byte & 63);
        }
        if (value < (extra == 1 ? 0x80u : extra == 2 ? 0x800u : 0x10000u)) goto invalid;
      }
    }
    if (!value || value > 0x10ffff || (value >= 0xd800 && value <= 0xdfff)) goto invalid;
    if (!(value == '\n' && previous_cr)) {
      used += encode_utf8(value == '\r' ? '\n' : value, out + used);
      if (value == '\r' || value == '\n') line++;
    }
    previous_cr = value == '\r';
  }
  out[used] = 0;
  return out;
invalid:
  snprintf(error, size, "Line %d: invalid Unicode in program listing.", line);
  free(out);
  return NULL;
}

static bool json_hex_word(const char **input, unsigned *value) {
  *value = 0;
  for (int i = 0; i < 4; i++) {
    unsigned char c = (unsigned char)**input;
    if (!isxdigit(c)) return false;
    (*input)++;
    *value = (*value << 4) | (isdigit(c) ? (unsigned)(c - '0') : (unsigned)(tolower(c) - 'a' + 10));
  }
  return true;
}

bool np_listing_json_string(const char **input, np_listing_text *value) {
  const char *p = *input;
  if (*p++ != '"') return false;
  while (*p && *p != '"') {
    unsigned char c = (unsigned char)*p++;
    if (c < 32) return false;
    if (c != '\\') {
      if (value && !np_listing_append(value, "%c", c)) return false;
      continue;
    }
    const char *escapes = "\\\"/bfnrt";
    const char *escape = *p ? strchr(escapes, *p) : NULL;
    if (escape) {
      if (value && !np_listing_append(value, "%c", "\\\"/\b\f\n\r\t"[escape - escapes])) return false;
      p++;
      continue;
    }
    if (*p++ != 'u') return false;
    unsigned scalar;
    if (!json_hex_word(&p, &scalar)) return false;
    if (scalar >= 0xd800 && scalar <= 0xdbff) {
      unsigned low;
      if (strncmp(p, "\\u", 2)) return false;
      p += 2;
      if (!json_hex_word(&p, &low) || low < 0xdc00 || low > 0xdfff) return false;
      scalar = 0x10000 + ((scalar - 0xd800) << 10) + low - 0xdc00;
    }
    if (!scalar || (scalar >= 0xdc00 && scalar <= 0xdfff)) return false;
    char utf8[4];
    int count = (int)encode_utf8(scalar, utf8);
    if (value && !np_listing_append(value, "%.*s", count, utf8)) return false;
  }
  if (*p != '"') return false;
  *input = p + 1;
  return true;
}

bool np_listing_has_model_header(const char *text) {
  if (!text)
    return false;
  if (!strncmp(text, "\xef\xbb\xbf", 3))
    text += 3;
  for (;;) {
    text += strspn(text, " \t\r\n");
    if (*text != '#') return false;
    size_t length = strcspn(text, "\r\n"), value_length;
    if (np_listing_field_value(text, length, "model", &value_length)) return true;
    text += length;
  }
}

bool np_listing_hash_comment(const char *line) {
  return *line == '#' && (strncasecmp(line, "#B", 2) ||
                         (line[2] && !isspace((unsigned char)line[2])));
}

const char *np_listing_first_code(const char *text) {
  for (;;) {
    text += strspn(text, " \t\r\n");
    if (!np_listing_hash_comment(text) && *text != ';') return text;
    text += strcspn(text, "\n");
  }
}

bool np_listing_field(np_listing_text *text, const char *field, const char *value) {
  return !strpbrk(value, "\r\n") && np_listing_append(text, "# %s: %s\n", field, value);
}

bool np_listing_json_field(np_listing_text *text, const char *field, const char *value) {
  if (!np_listing_append(text, "# %s: \"", field)) return false;
  for (const unsigned char *p = (const unsigned char *)value; *p; p++) {
    const char *escape = *p == '"' ? "\\\"" : *p == '\\' ? "\\\\" :
                         *p == '\n' ? "\\n" : *p == '\r' ? "\\r" :
                         *p == '\t' ? "\\t" : NULL;
    if (escape ? !np_listing_append(text, "%s", escape) :
        *p < 32 ? !np_listing_append(text, "\\u%04x", *p) : !np_listing_append(text, "%c", *p))
      return false;
  }
  return np_listing_append(text, "\"\n");
}

bool np_listing_card_field(np_listing_text *text, const char *line, uint32_t *fields) {
  static const char *const keys[] = {
    "card", "card.id", "card.title", "card.edge-code", "card.help",
    "card.key.A.normal", "card.key.B.normal", "card.key.C.normal", "card.key.D.normal", "card.key.E.normal",
    "card.key.A.shifted", "card.key.B.shifted", "card.key.C.shifted", "card.key.D.shifted", "card.key.E.shifted"
  };
  size_t length = strlen(line), field = 0, n;
  const char *value = NULL;
  for (; field < sizeof keys / sizeof *keys; field++)
    if ((value = np_listing_field_value(line, length, keys[field], &n))) break;
  if (!value || (*fields & (1u << field)) || (field && !(*fields & 1)))
    return false;
  *fields |= 1u << field;
  if (!field) return !strcmp(value, "hp65") && (!text || np_listing_field(text, keys[field], value));
  if (field == 3) {
    char *end;
    long code = strtol(value, &end, 10);
    return !*end && isdigit((unsigned char)*value) && code >= 1 && code <= 799 &&
           (!text || np_listing_append(text, "# card.edge-code: %ld\n", code));
  }
  np_listing_text decoded = {0};
  bool ok = np_listing_json_string(&value, text ? &decoded : NULL) &&
            !value[strspn(value, " \t")] &&
            (!text || np_listing_json_field(text, keys[field], decoded.s ? decoded.s : ""));
  free(decoded.s);
  return ok;
}

bool np_listing_header(np_listing_text *text, const char *model) {
  return np_listing_field(text, "model", model);
}

const char *np_listing_field_value(const char *line, size_t line_length, const char *field,
                                   size_t *value_length) {
  size_t length = strlen(field);
  if (line_length < length + 3 || strncmp(line, "# ", 2) ||
      strncmp(line + 2, field, length) || line[length + 2] != ':')
    return NULL;
  size_t start = length + 3;
  while (start < line_length && (line[start] == ' ' || line[start] == '\t'))
    start++;
  *value_length = line_length - start;
  return line + start;
}

int np_listing_code_width(const char *model) {
  if (!strcmp(model, "97"))
    return 9;
  if (!strcmp(model, "55"))
    return 3;
  if (!strcmp(model, "65"))
    return 5;
  if (!strncmp(model, "41", 2) || !strncmp(model, "75", 2))
    return 0;
  if (!strcmp(model, "10c") || !strcmp(model, "33e") || !strcmp(model, "33c"))
    return 7;
  return 8;
}

static bool comma_model(const char *model) {
  return !strcmp(model, "11c") || !strncmp(model, "15c", 3) || !strncmp(model, "16c", 3);
}

static int step_width(const char *model, int total) {
  if (!strncmp(model, "41", 2) || !strcmp(model, "65"))
    return total < 100 ? 2 : 3;
  return comma_model(model) || !strcmp(model, "67") || !strcmp(model, "97") ||
         !strcmp(model, "34c") || !strcmp(model, "95c") ? 3 : 2;
}

void np_listing_step_number(char *out, size_t size, const char *model, char slot, int step, int total) {
  char prefix[3] = {slot, slot ? '-' : 0};
  snprintf(out, size, "%s%0*d", prefix, step_width(model, total), step);
}

/* Word processors, web pages and PDFs print the same key symbol in many ways.
   Each variant reads as the one the spellings below know. A vinculum over the x
   of a square root is part of the root, not a mean. */
static void plain_symbols(const char *name, char *out, size_t size) {
  static const struct { const char *from, *to; } variants[] = {
    {"√x̅", "√x"}, {"√X̅", "√x"}, {"√x̄", "√x"}, {"√X̄", "√x"},
    {"x̅", "x̄"}, {"x‾", "x̄"}, {"x¯", "x̄"}, {"X̄", "x̄"}, {"X̅", "x̄"},
    {"⬇", "↓"}, {"⇩", "↓"}, {"▼", "↓"}, {"⇓", "↓"},
    {"⬆", "↑"}, {"⇧", "↑"}, {"▲", "↑"}, {"⇑", "↑"},
    {"➡", "→"}, {"➔", "→"}, {"➜", "→"}, {"⇒", "→"}, {"⟶", "→"}, {"▶", "→"}, {"►", "→"},
    {"⬅", "←"}, {"⇐", "←"}, {"⟵", "←"}, {"◀", "←"},
    {"⇆", "↔"}, {"⇋", "↔"}, {"⇌", "↔"}, {"⟷", "↔"}, {"≶", "↔"},
    {"–", "−"}, {"‒", "−"}, {"‐", "−"}, {"‑", "−"}, {"－", "−"},
    {"✕", "×"}, {"✖", "×"}, {"⨯", "×"}, {"∕", "÷"}, {"⁄", "÷"}, {"➗", "÷"},
    {"\xef\xb8\x8e", ""}, {"\xef\xb8\x8f", ""}, /* text and emoji presentation */
  };
  size_t used = 0;
  while (*name && used + 8 < size) {
    size_t i = 0, n = 0;
    for (; i < sizeof variants / sizeof *variants; i++) {
      n = strlen(variants[i].from);
      if (!strncmp(name, variants[i].from, n)) break;
    }
    if (i < sizeof variants / sizeof *variants) {
      size_t length = strlen(variants[i].to);
      memcpy(out + used, variants[i].to, length);
      used += length;
      name += n;
    } else
      out[used++] = *name++;
  }
  out[used] = 0;
}

static bool ascii_name(const char *name, char *out, size_t size) {
  static const struct { const char *from, *to; } spelling[] = {
    {"ENTER ↑", "ENTER"}, {"ENTER↑", "ENTER"}, {"ENT↑", "ENTER"},
    {"R↑", "R^"}, {"R↓", "Rv"}, {"√X", "SQRT"}, {"√x", "SQRT"},
    {"√", "SQRT"}, {"x⇄y", "X<>Y"}, {"x↔y", "X<>Y"},
    {"x<>y", "X<>Y"}, {"x²", "X^2"}, {"yˣ", "Y^X"}, {"eˣ", "E^X"},
    {"x̄", "MEAN"}, {"x̂", "XHAT"}, {"ŷ", "YHAT"}, {"ŷ", "YHAT"},
    {"÷", "/"}, {"×", "*"}, {"−", "-"}, {"⇄", "<>"}, {"↔", "<>"},
    {"≷", "<>"}, {"→", "->"}, {"←", "<-"}, {"≠", "!="}, {"≤", "<="},
    {"≥", ">="}, {"Σ", "SIGMA"}, {"π", "PI"}, {"∆", "DELTA"}, {"Δ", "DELTA"},
    {"²", "^2"}, {"ˣ", "^X"}, {"⁻¹", "^-1"}, {"¹", "1"}, {"•", "."},
    {" ", " "}, {" ", " "}, {"°", ""}, {"₀", "0"}, {"ⱼ", "J"},
  };
  /* Keyboard displays often identify the physical shift before the name. */
  if (*name && name[1] == ' ' && strchr("fgh", *name))
    name += 2;
  char plain[256];
  plain_symbols(name, plain, sizeof plain);
  name = plain;
  size_t used = 0;
  while (*name) {
    const char *replacement = name;
    size_t consumed = 1, length = 1;
    for (size_t i = 0; i < sizeof spelling / sizeof *spelling; i++) {
      size_t n = strlen(spelling[i].from);
      if (!strncmp(name, spelling[i].from, n)) {
        consumed = n;
        replacement = spelling[i].to;
        length = strlen(replacement);
        break;
      }
    }
    if ((unsigned char)*replacement >= 128 || used + length >= size)
      return false;
    memcpy(out + used, replacement, length);
    used += length;
    name += consumed;
  }
  if (!used || used >= size)
    return false;
  out[used] = 0;
  return true;
}

/* Full instruction aliases. Keep mode changes distinct from unit conversions. */
static const struct { const char *alias, *name; } names[] = {
  {"LASTX", "LASTX"}, {"LSTX", "LASTX"}, {"1/X", "1/X"}, {"INV", "1/X"},
  {"PAUSE", "PSE"}, {"PSE", "PSE"}, {"ENTER^", "ENTER"}, {"ENT", "ENTER"},
  {"RD", "Rv"}, {"RDN", "Rv"}, {"ROLL", "Rv"}, {"RV", "Rv"}, {"RDOWN", "Rv"}, {"RUP", "R^"},
  {"SIN-1", "ASIN"}, {"SIN^-1", "ASIN"}, {"COS-1", "ACOS"}, {"COS^-1", "ACOS"},
  {"TAN-1", "ATAN"}, {"TAN^-1", "ATAN"}, {"SQRTX", "SQRT"},
  {"CLSIGMA", "CLSIGMA"}, {"CLEARSIGMA", "CLSIGMA"}, {"CLS", "CLSIGMA"},
  {"CLREG", "CLREG"}, {"CLEARREG", "CLREG"}, {"CLRREG", "CLREG"}, {"CLRG", "CLREG"},
  {"CLSTK", "CLSTK"}, {"CLEARSTACK", "CLSTK"}, {"CLST", "CLSTK"},
  {"CLFIN", "CL FIN"}, {"EEX", "EEX"},
  {"N!", "FACT"}, {"X!", "FACT"}, {"FRAC", "FRAC"}, {"FRC", "FRAC"},
  {"INTG", "INT"}, {"INTGR", "INT"}, {"GRD", "GRAD"},
  {"D-R", "D->R"}, {"->RAD", "D->R"}, {"R-D", "R->D"}, {"->DEG", "R->D"},
  {"P-R", "->R"}, {"P->R", "->R"}, {"R-P", "->P"}, {"R->P", "->P"},
  {"HMS", "->H.MS"}, {"->HMS", "->H.MS"}, {"H->H.MS", "->H.MS"},
  {"HR", "->H"}, {"HMS->", "->H"}, {"H.MS->H", "->H"},
  {"HMS+", "H.MS+"}, {"HMS-", "H.MS-"}, {"S+", "SIGMA+"}, {"S-", "SIGMA-"},
  {"SREG", "SIGMAREG"}, {"SDEV", "STD DEV"}, {"STDDEV", "STD DEV"}, {"S", "STD DEV"},
  {"MEANW", "WEIGHTED MEAN"}, {"DELTADYS", "DELTADAYS"}, {"%CH", "DELTA%"},
  {"PRINTX", "PRT X"}, {"PRTX", "PRT X"}, {"PRINTREG", "PRT REG"}, {"PRTREG", "PRT REG"},
  {"PRINTSTACK", "PRT STK"}, {"PRTSTK", "PRT STK"},
  {"PRINTSIGMA", "PRT SIGMA"}, {"PRTSIGMA", "PRT SIGMA"},
  {"HYP-1SIN", "HYP ASIN"}, {"HYP-1COS", "HYP ACOS"}, {"HYP-1TAN", "HYP ATAN"},
  {"X#Y?", "X!=Y?"}, {"X#0?", "X!=0?"}, {"X<>Y?", "X!=Y?"}, {"X<>0?", "X!=0?"},
  {"X<>0", "X!=0?"}, {"X#0", "X!=0?"},
  {"XHAT,R", "XHAT, R"}, {"YHAT,R", "YHAT, R"}, {"LINEST,R", "LIN EST, R"},
  {"DISPLAY->", "DISP ->"}, {"DISP->", "DISP ->"}, {"DISP<-", "DISP <-"},
  {"BONDPRICE", "BOND PRICE"}, {"BONDYTM", "BOND YTM"},
  {"DEPRDB", "DEPR DB"}, {"DEPRSL", "DEPR SL"}, {"DEPRSOYD", "DEPR SOYD"},
  {"SIMPLEINTEREST", "SIMPLE INTEREST"}, {"SHOWBIN", "SHOW BIN"},
  {"SHOWDEC", "SHOW DEC"}, {"SHOWHEX", "SHOW HEX"}, {"SHOWOCT", "SHOW OCT"},
  {"DBLMULT", "DBL MULT"}, {"DBLDIV", "DBL DIV"},
};

bool np_listing_ascii_name(const char *name, char *out, size_t size) {
  char ascii[128], identity[128], formatted[128];
  if (!ascii_name(name, ascii, sizeof ascii))
    return false;
  char *start = ascii;
  /* The HP-97 printer prefixes labels with an asterisk. */
  if (!strncasecmp(start, "*LBL", 4))
    start++;
  char compact[128];
  size_t length = 0, flat = 0;
  for (const char *p = start; *p; p++) {
    if (*p == '[' || *p == ']')
      continue;
    if (isspace((unsigned char)*p)) {
      if (length && compact[length - 1] != ' ')
        compact[length++] = ' ';
    } else {
      compact[length++] = *p;
      identity[flat++] = (char)toupper((unsigned char)*p);
    }
  }
  if (length && compact[length - 1] == ' ') length--;
  compact[length] = identity[flat] = 0;
  if (length > 2 && compact[1] == ' ' && strchr("fghFGH", compact[0]))
    return np_listing_ascii_name(compact + 2, out, size);
  if (!length)
    return false;
  /* The HP-11C and 15C number their tests; a listing may spell one out. */
  static const char *const tests[] = {
    "X!=0", "X>0", "X<0", "X>=0", "X<=0", "X=Y", "X!=Y", "X>Y", "X<Y", "X>=Y",
  };
  for (unsigned i = 0; !strncmp(identity, "TEST", 4) && i < sizeof tests / sizeof *tests; i++) {
    size_t n = strlen(tests[i]);
    bool bare = identity[4] == (char)('0' + i) && !identity[5];
    if (!bare && (strncmp(identity + 4, tests[i], n) || (identity[4 + n] && strcmp(identity + 4 + n, "?"))))
      continue;
    char numbered[32];
    snprintf(numbered, sizeof numbered, "TEST %u (%s?)", i, tests[i]);
    return np_listing_ascii_name(numbered, out, size);
  }
  const char *result = NULL;
  for (size_t i = 0; i < sizeof names / sizeof *names; i++)
    if (!strcmp(identity, names[i].alias)) {
      result = names[i].name;
      break;
    }

  static const struct { const char *prefix, *operation; } operands[] = {
    {"ST+", "STO +"}, {"ST-", "STO -"}, {"ST*", "STO *"}, {"ST/", "STO /"},
    {"DSZ", "DSZ"}, {"ISZ", "ISZ"}, {"GOTO", "GTO"}, {"LBL", "LBL"},
    {"GTO", "GTO"}, {"GSB", "GSB"}, {"XEQ", "XEQ"}, {"STO", "STO"}, {"RCL", "RCL"},
    {"FIX", "FIX"}, {"SCI", "SCI"}, {"ENG", "ENG"}, {"DSP", "DSP"},
    {"DSE", "DSE"}, {"ISG", "ISG"}, {"SF", "SF"}, {"CF", "CF"}, {"FS?C", "FS?C"},
    {"FC?C", "FC?C"}, {"FS?", "FS?"}, {"FC?", "FC?"}, {"F?", "F?"}, {"X<>", "X<>"},
    {"RLC", "RLC"}, {"RRC", "RRC"},
    {"RL", "RL"}, {"RR", "RR"},
  };
  if (!result && flat == 3 && identity[0] == 'F' && isdigit((unsigned char)identity[1]) &&
      identity[2] == '?') {
    snprintf(formatted, sizeof formatted, "F? %c", identity[1]);
    result = formatted;
  }
  if (!result && identity[0] == 'X' && strpbrk(identity, "=!<>") &&
      strcmp(identity, "X<>Y") && strcmp(identity, "X<>I")) {
    size_t comparison = strspn(identity + 1, "=!<>");
    const char *arg = identity + 1 + comparison;
    if (comparison && (*arg == '0' || *arg == 'Y') && (!arg[1] || !strcmp(arg + 1, "?"))) {
      snprintf(formatted, sizeof formatted, "%.*s?", (int)(arg - identity + 1), identity);
      result = formatted;
    }
  }
  for (size_t i = 0; !result && i < sizeof operands / sizeof *operands; i++) {
    size_t prefix = strlen(operands[i].prefix);
    if (strncasecmp(compact, operands[i].prefix, prefix)) continue;
    const char *arg = compact + prefix;
    bool separated = *arg == ' ';
    if (separated) arg++;
    if (!*arg || (!separated && !strchr("0123456789.ABCDEFIiabcde(+-*/", *arg)))
      continue;
    /* CFJ is a financial instruction. Compact CF followed by digits is a
       flag operation. Whole labels and distinct indirect/index forms keep case. */
    if ((!strcmp(operands[i].prefix, "CF") || !strcmp(operands[i].prefix, "SF")) &&
        !separated && !isdigit((unsigned char)*arg))
      continue;
    char operand[128];
    size_t n = 0;
    for (; *arg && n + 1 < sizeof operand; arg++) {
      if (*arg == ' ' && (!n || operand[n - 1] == '.')) continue;
      if (strchr("+-*/", *arg) && !n && arg[1] && arg[1] != ' ')
        operand[n++] = *arg, operand[n++] = ' ';
      else
        operand[n++] = *arg;
    }
    operand[n] = 0;
    bool small_label = (!strcmp(operands[i].operation, "LBL") || !strcmp(operands[i].operation, "GTO") ||
                        !strcmp(operands[i].operation, "GSB")) && n == 1 &&
                       operand[0] >= 'a' && operand[0] <= 'e';
    if (!small_label)
      for (size_t j = 0; j < n; j++)
        if (operand[j] != 'i' && !(operand[j] == 'g' && j == 0 && operand[1] == ' '))
          operand[j] = (char)toupper((unsigned char)operand[j]);
    const char *digits = operand;
    if ((!strcmp(operands[i].operation, "CF") || !strcmp(operands[i].operation, "SF") ||
         !strcmp(operands[i].operation, "F?") || !strcmp(operands[i].operation, "FS?") ||
         !strcmp(operands[i].operation, "FC?") || !strcmp(operands[i].operation, "FS?C") ||
         !strcmp(operands[i].operation, "FC?C")) &&
        strspn(digits, "0123456789") == strlen(digits))
      while (digits[0] == '0' && isdigit((unsigned char)digits[1])) digits++;
    int count = snprintf(formatted, sizeof formatted, "%s %s", operands[i].operation, digits);
    if (count < 0 || (size_t)count >= sizeof formatted) return false;
    result = formatted;
  }
  if (!result) {
    for (size_t i = 0; i <= length; i++)
      formatted[i] = (char)toupper((unsigned char)compact[i]);
    result = formatted;
  }
  size_t n = strlen(result);
  if (n >= size) return false;
  memcpy(out, result, n + 1);
  return true;
}

bool np_listing_name(const char *model, const char *name, char *out, size_t size) {
  if ((!strcmp(model, "38e") || !strcmp(model, "38c")) && !strcasecmp(name, "f INT"))
    name = "SIMPLE INTEREST";
  return np_listing_ascii_name(name, out, size);
}

static bool hp41_alpha_ascii(const char *name, char *out, size_t size) {
  static const struct { const char *glyph; const char *escape; } alpha[] = {
    {"↑", "\\x5E"}, {"Σ", "\\x7E"}, {"≠", "\\x1D"}, {"∡", "\\x0D"}, {"Δ", "\\x0D"},
  };
  size_t used = 0;
  for (const char *p = name; *p;) {
    if ((unsigned char)*p < 128) {
      if (used + 1 >= size) return false;
      out[used++] = *p++;
      continue;
    }
    size_t i = 0;
    while (i < sizeof alpha / sizeof *alpha && strncmp(p, alpha[i].glyph, strlen(alpha[i].glyph))) i++;
    if (i == sizeof alpha / sizeof *alpha || used + 4 >= size) return false;
    memcpy(out + used, alpha[i].escape, 4);
    used += 4;
    p += strlen(alpha[i].glyph);
  }
  if (used >= size) return false;
  out[used] = 0;
  return true;
}

bool np_listing_hp41_name(const char *name, bool writing, char *out, size_t size) {
  if (writing && strchr(name, '"')) return hp41_alpha_ascii(name, out, size);
  static const struct { const char *native, *listing; } storage[] = {
    {"ST+ ", "STO + "}, {"ST- ", "STO - "}, {"ST* ", "STO * "}, {"ST/ ", "STO / "},
  };
  for (size_t i = 0; i < sizeof storage / sizeof *storage; i++) {
    const char *from = writing ? storage[i].native : storage[i].listing;
    const char *to = writing ? storage[i].listing : storage[i].native;
    size_t length = strlen(from);
    if (!strncasecmp(name, from, length)) {
      int n = snprintf(out, size, "%s%s", to, name + length);
      return n >= 0 && (size_t)n < size;
    }
  }
  if (writing && strncasecmp(name, "BYTES ", 6) &&
      strncasecmp(name, "XROM ", 5) && strspn(name, "0123456789.Ee- +") != strlen(name)) {
    if (!np_listing_ascii_name(name, out, size)) return false;
    const char *arg = strrchr(name, ' ');
    char *written = strrchr(out, ' ');
    /* The HP-41 distinguishes synthetic registers and labels a–e from A–E. */
    if (arg && arg[1] >= 'a' && arg[1] <= 'e' && !arg[2] && written &&
        written[1] == toupper((unsigned char)arg[1]) && !written[2])
      written[1] = arg[1];
    return true;
  }
  size_t length = strlen(name);
  if (length >= size)
    return false;
  memcpy(out, name, length + 1);
  return true;
}

bool np_listing_step(np_listing_text *text, const char *model, char slot, int step, int total,
                     const char *codes, const char *name) {
  char number[24];
  np_listing_step_number(number, sizeof number, model, codes ? slot : 0, step, total);
  if (!codes) {
    char ascii[1024];
    if (!*name || !np_listing_hp41_name(name, true, ascii, sizeof ascii))
      return false;
    for (const unsigned char *p = (const unsigned char *)ascii; *p; p++)
      if (*p < 32 || *p >= 127)
        return false;
    return np_listing_append(text, "%s %s\n", number, ascii);
  }
  char key[32], ascii[128];
  size_t length = strlen(codes);
  if (length >= sizeof key || !np_listing_name(model, name, ascii, sizeof ascii))
    return false;
  memcpy(key, codes, length + 1);
  /* USER is a stored modifier, not a third key. It is included in the
     column width, but does not trigger the Voyager comma rule. */
  bool user = length >= 2 && !strcmp(key + length - 2, " u");
  if (!strncmp(model, "16c", 3))
    for (char *p = key; *p; p++)
      *p = (char)toupper((unsigned char)*p);
  if (user)
    key[length - 2] = 0;
  char *first = strchr(key, ' ');
  char *second = first ? strchr(first + 1, ' ') : NULL;
  if (second && !strchr(second + 1, ' ')) {
    if (comma_model(model))
      *first = *second = ',';
    else if (!strcmp(model, "12c"))
      *first = ',';
  }
  if (user)
    key[length - 2] = ' ';
  int column = np_listing_code_width(model);
  if ((int)length > column)
    return false;
  return np_listing_append(text, "%s %-*s  %s\n", number, column, key, ascii);
}
