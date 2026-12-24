/* SPDX-License-Identifier: GPL-2.0-or-later */
#include "lite_features.h"
#include "hp41_listing.h"
#include "program_listing.h"
#include <ctype.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <strings.h>
#include "hp41_listing_tables.inc"
#define COUNT(a) (sizeof(a) / sizeof((a)[0]))

static char *trim(char *s) {
  while (isspace((unsigned char)*s))
    s++;
  size_t n = strlen(s);
  while (n && isspace((unsigned char)s[n - 1]))
    s[--n] = 0;
  return s;
}

static int operand(const char *s) {
  size_t n = strlen(s);
  if (n && n <= 2 && strspn(s, "0123456789") == n)
    return atoi(s);
  if (!strcmp(s, "|-"))
    return 0x7a;
  if (n != 1)
    return -1;
  const char *names = "ABCDEFGHIJTZYXLMNOPQ";
  const char *p = strchr(names, *s);
  if (p)
    return 0x66 + (int)(p - names);
  return *s >= 'a' && *s <= 'e' ? 0x7b + *s - 'a' : -1;
}

static int quoted(const char *p, uint8_t *out, int limit) {
  if (*p++ != '"')
    return -1;
  int n = 0;
  while (*p && !(p[0] == '"' && !p[1])) {
    if (n == limit)
      return -1;
    unsigned c = (unsigned char)*p++;
    if (c == '\\' && *p == 'x' && isxdigit((unsigned char)p[1]) && isxdigit((unsigned char)p[2])) {
      char byte[] = {p[1], p[2], 0};
      c = strtoul(byte, NULL, 16);
      p += 3;
    } else if (c >= 128) {
      p--;
      static const struct {
        const char *s;
        unsigned byte;
      } alphabet[] = {{"↑", 94}, {"Σ", 126}, {"≠", 29}, {"∡", 13}, {"Δ", 13}};
      size_t i = 0;
      for (; i < COUNT(alphabet); i++)
        if (!strncmp(p, alphabet[i].s, strlen(alphabet[i].s)))
          break;
      if (i < COUNT(alphabet)) {
        c = alphabet[i].byte;
        p += strlen(alphabet[i].s);
      } else if (((unsigned char)*p == 0xc2 || (unsigned char)*p == 0xc3) &&
                 ((unsigned char)p[1] & 0xc0) == 0x80) {
        c = (((unsigned char)*p & 3) << 6) | ((unsigned char)p[1] & 63);
        p += 2;
      } else
        return -1;
    }
    out[n++] = c;
  }
  return *p == '"' ? n : -1;
}

/* A single instruction. Fixed bound follows the maximum accepted source line. */
static int encode_native(const char *line, uint8_t out[1024], bool *number) {
  char ascii[1024];
  size_t used = 0;
  bool in_quotes = false;
  *number = false;
  for (const char *p = line; *p;) {
    const char *s = p;
    size_t input = 1, output = 1;
    for (size_t i = 0; i < COUNT(glyphs); i++) {
      if (in_quotes && strcmp(glyphs[i].ascii, "|-") && strcmp(glyphs[i].ascii, "\""))
        continue;
      size_t n = strlen(glyphs[i].printed);
      if (!strncmp(p, glyphs[i].printed, n)) {
        s = glyphs[i].ascii;
        input = n;
        output = strlen(s);
        break;
      }
    }
    if (used + output >= sizeof ascii)
      return -1;
    if (*s == '"')
      in_quotes = !in_quotes;
    memcpy(ascii + used, s, output);
    used += output;
    p += input;
  }
  ascii[used] = 0;
  char *s = trim(ascii);
  if (!strncmp(s, "◆", 3) || !strncmp(s, "♦", 3))
    s = trim(s + 3);
  if (!strncmp(s, "BYTES ", 6)) {
    char *save = NULL;
    int n = 0;
    for (char *t = strtok_r(s + 6, " \t", &save); t; t = strtok_r(NULL, " \t", &save)) {
      if (strlen(t) != 2 || strspn(t, "0123456789abcdefABCDEF") != 2)
        return -1;
      out[n++] = (uint8_t)strtoul(t, NULL, 16);
    }
    return n ? n : -1;
  }
  if (!strcasecmp(s, "END") || !strcasecmp(s, ".END.")) {
    memcpy(out, "\xc0\x00\x0d", 3);
    return 3;
  }
  /* HP41UC writes the append mark as ">". */
  bool other = !strncmp(s, ">\"", 2);
  bool append = other || !strncmp(s, "|-", 2);
  if (*s == '"' || append) {
    if (append)
      s = trim(s + (other ? 1 : 2));
    if (!strncmp(s, "\"|-", 3)) {
      s += 2;
      *s = '"';
      append = true;
    }
    int n = quoted(s, out + 1 + append, 15 - append);
    if (n < 0 || n + append == 0)
      return -1;
    if (append)
      out[1] = 0x7f;
    out[0] = 0xf0 + n + append;
    return n + 1 + append;
  }
  for (size_t i = 0; i < COUNT(commands); i++)
    if (!strcasecmp(s, commands[i].name)) {
      memcpy(out, commands[i].bytes, commands[i].n);
      return commands[i].n;
    }
  if (strspn(s, "0123456789.Ee- \t") == strlen(s) && strpbrk(s, "0123456789.")) {
    int n = 0;
    bool exponent = false, point = false, digit = false;
    for (const char *p = s; *p; p++) {
      char c = *p;
      if (isspace((unsigned char)c))
        continue;
      if (c == '-' && (n == 0 || out[n - 1] == 0x1b))
        out[n++] = 0x1c;
      else if (isdigit((unsigned char)c)) {
        out[n++] = 0x10 + c - '0';
        digit = true;
      } else if (c == '.' && !point && !exponent) {
        out[n++] = 0x1a;
        point = true;
      } else if ((c == 'E' || c == 'e') && !exponent) {
        out[n++] = 0x1b;
        exponent = true;
      } else
        return -1;
    }
    *number = true;
    return digit || point ? n : -1;
  }
  char *arg = strpbrk(s, " \t");
  char name[16];
  if (arg) {
    *arg++ = 0;
    arg = trim(arg);
  } else {
    /* Printed listings also run a two-digit operand into its function, as in ST+10 and SF09. */
    size_t n = strlen(s);
    if (n < 4 || n - 2 >= sizeof name || !isdigit((unsigned char)s[n - 2]) ||
        !isdigit((unsigned char)s[n - 1]))
      return -1;
    memcpy(name, s, n - 2);
    name[n - 2] = 0;
    arg = s + n - 2;
    s = name;
  }
  bool label = !strcasecmp(s, "LBL"), go = !strcasecmp(s, "GTO"), call = !strcasecmp(s, "XEQ");
  if ((label || go || call) && *arg == '"') {
    int prefix = label ? 4 : 2;
    int n = quoted(arg, out + prefix, label ? 7 : 15);
    if (n <= 0)
      return -1;
    if (label) {
      out[0] = 0xc0;
      out[1] = 0;
      out[2] = 0xf1 + n;
      out[3] = 0;
    } else {
      out[0] = go ? 0x1d : 0x1e;
      out[1] = 0xf0 + n;
    }
    return prefix + n;
  }
  if (!strcasecmp(s, "XROM")) {
    unsigned m, f;
    char extra;
    if (sscanf(arg, "%u , %u %c", &m, &f, &extra) != 2 || m > 31 || f > 63)
      return -1;
    out[0] = 0xa0 + (m >> 2);
    out[1] = ((m & 3) << 6) | f;
    return 2;
  }
  if (!strcasecmp(s, "SREG")) s = "SIGMAREG";
  bool ind = !strncasecmp(arg, "IND", 3) && isspace((unsigned char)arg[3]);
  int r = operand(ind ? trim(arg + 3) : arg);
  if (r < 0)
    return -1;
  if (label && !ind) {
    if (r <= 14) {
      out[0] = 1 + r;
      return 1;
    }
    out[0] = 0xcf;
    out[1] = r;
    return 2;
  }
  if (go || call) {
    if (ind) {
      out[0] = 0xae;
      out[1] = r | (call ? 128 : 0);
      return 2;
    }
    if (go && r <= 14) {
      out[0] = 0xb1 + r;
      out[1] = 0;
      return 2;
    }
    out[0] = go ? 0xd0 : 0xe0;
    out[1] = 0;
    out[2] = r;
    return 3;
  }
  for (size_t i = 0; i < COUNT(operands); i++)
    if (!strcasecmp(s, operands[i].name)) {
      int op = operands[i].code;
      if (!ind && r <= 15 && (op == 0x90 || op == 0x91)) {
        out[0] = (op == 0x90 ? 0x20 : 0x30) + r;
        return 1;
      }
      if (!ind && op >= 0x9c && op <= 0x9f && r > 9)
        return -1;
      out[0] = op;
      out[1] = r | (ind ? 128 : 0);
      return 2;
    }
  return -1;
}

static int encode(const char *line, uint8_t out[1024], bool *number) {
  int n = encode_native(line, out, number);
  if (n >= 0 || strchr(line, '"'))
    return n;
  char listing[128], native[128];
  if (!np_listing_ascii_name(line, listing, sizeof listing) ||
      !np_listing_hp41_name(listing, false, native, sizeof native))
    return n;
  if (strcmp(line, native)) {
    n = encode_native(native, out, number);
    if (n >= 0) return n;
  }
  /* Printer/assembler opcodes can have a different name from the shared
     vocabulary. Keep the original opcode bytes when using an alias. */
  for (size_t i = 0; i < COUNT(commands); i++) {
    char canonical[128];
    if (np_listing_ascii_name(commands[i].name, canonical, sizeof canonical) &&
        !strcmp(listing, canonical)) {
      memcpy(out, commands[i].bytes, commands[i].n);
      return commands[i].n;
    }
  }
  return -1;
}

static char *hp41_comment(char *line) {
  bool quoted = false;
  for (char *p = line; *p; p++) {
    if (*p == '"') quoted = !quoted;
    if (!quoted && (*p == ';' || (*p == '#' && (p == line ||
        (isspace((unsigned char)p[-1]) && isspace((unsigned char)p[1]))))))
      return p;
  }
  return NULL;
}

static char *instruction_separator(char *line) {
  bool quoted = false;
  bool xrom = !strncasecmp(line, "XROM", 4);
  for (char *p = line; *p; p++) {
    if (*p == '"') quoted = !quoted;
    if (!quoted && *p == ',') {
      if (xrom) xrom = false;
      else if (isspace((unsigned char)p[1])) return p;
    }
  }
  return NULL;
}

static void byte_text(const uint8_t *bytes, int count, char *out, size_t size) {
  size_t used = 0;
  for (int i = 0; i < count && used + 4 < size; i++) {
    int n = snprintf(out + used, size - used, "%s%02X", i ? " " : "", bytes[i]);
    if (n > 0) used += (size_t)n;
  }
}

static int assemble_row(char *line, uint8_t bytes[1024], bool *number,
                        int lineno, char *error, size_t size) {
  char *code = NULL, *mnemonic = NULL;
  bool quoted = false;
  for (char *p = line; *p; p++) {
    if (*p == '"') quoted = !quoted;
    if (quoted || (*p != ' ' && *p != '\t')) continue;
    char *right = p + strspn(p, " \t");
    if (!strncasecmp(right, "BYTES ", 6)) {
      *p = 0;
      code = right;
      mnemonic = trim(line);
      break;
    }
    if (!strncasecmp(line, "BYTES ", 6) && *right &&
        !(isxdigit((unsigned char)right[0]) && isxdigit((unsigned char)right[1]) &&
          (!right[2] || isspace((unsigned char)right[2])))) {
      *p = 0;
      code = trim(line);
      mnemonic = right;
      break;
    }
  }
  char native[1024];
  if (!np_listing_hp41_name(mnemonic ? mnemonic : line, false, native, sizeof native)) return -1;
  if (!code) return encode(native, bytes, number);
  uint8_t named[1024];
  bool numeric;
  int by_name = encode(native, named, &numeric);
  int by_code = encode(code, bytes, number);
  if (by_code <= 0) return -1;
  char actual[96] = "", expected[96] = "";
  byte_text(bytes, by_code, actual, sizeof actual);
  if (by_name > 0 && (by_code != by_name || memcmp(bytes, named, (size_t)by_code))) {
    byte_text(named, by_name, expected, sizeof expected);
    snprintf(error, size, "Line %d: listing has HP-41 bytes %s, but the mnemonic %s encodes %s.",
             lineno, actual, mnemonic, expected);
    return -2;
  }
  if (by_name < 0)
    snprintf(error, size, "Line %d: unrecognized HP-41 mnemonic %s. Used bytes %s.", lineno, mnemonic, actual);
  else
    *number = numeric;
  return by_code;
}

static size_t assemble(const char *text, uint8_t *code, size_t capacity, char *error, size_t size,
                       bool editor, int *source_lines) {
#ifdef NP_LITE_CORE
  if (!np_lite_hp41) return 0;
#endif
  if (error && size) error[0] = 0;
  size_t used = 0;
  bool previous = false, numbered = false, final_end = false;
  bool model_header = np_listing_has_model_header(text), model_seen = false;
  if (text && !strncmp(text, "\xef\xbb\xbf", 3))
    text += 3;
  int step = 0, line = 0;
  while (text && *text) {
    line++;
    size_t n = strcspn(text, "\n");
    char buf[1024];
    if (n >= sizeof buf)
      goto invalid;
    memcpy(buf, text, n);
    buf[n] = 0;
    text += n + !!text[n];
    char *s = trim(buf);
    if (*s == '#') {
      size_t length;
      const char *model = np_listing_field_value(s, strlen(s), "model", &length);
      if (model) {
        if (step || model_seen || (strcmp(model, "41c") && strcmp(model, "41cv") &&
                                   strcmp(model, "41cx")))
          goto invalid;
        model_seen = true;
      }
      continue;
    }
    char *comment = hp41_comment(s);
    if (comment) *comment = 0;
    s = trim(s);
    if (!*s)
      continue;
    if (model_header && !model_seen)
      goto invalid;
    size_t digits = strspn(s, "0123456789");
    bool has_prefix = digits && digits <= 4 && (isspace((unsigned char)s[digits]) ||
                       s[digits] == ':' || s[digits] == '-');
    if (has_prefix) {
      char *rest = trim(s + digits + (s[digits] == ':' || s[digits] == '-'));
      const char *exponent = rest + (*rest == 'E' || *rest == 'e');
      if (*exponent == '-' || *exponent == '+') exponent++;
      /* "1 E" and "1 E3" are numbers when the listing has no line numbers. */
      bool numeral = (*rest == 'E' || *rest == 'e') &&
                     (*exponent ? strspn(exponent, "0123456789") == strlen(exponent) : !rest[1]);
      int ordinal = atoi(s);
      if (step == 0)
        numbered = ordinal == 1 && (!numeral || digits >= 2);
      bool number_field = !numeral || numbered || (model_header && digits >= 2 && ordinal == step + 1);
      if (number_field && (model_header || numbered || editor || s[digits] == ':')) {
        if (!editor && ordinal != step + 1) goto invalid;
        s = rest;
      }
    }
    while (*s) {
      step++;
      char *separator = instruction_separator(s);
      if (separator) *separator = 0;
      s = trim(s);
      uint8_t bytes[1024];
      bool number;
      bool permanent = (editor || model_header) && !strcasecmp(s, ".END.");
      int length = assemble_row(s, bytes, &number, line, error, size);
      if (length == -2) return 0;
      if (length <= 0) goto invalid;
      if (permanent) bytes[2] = 0x2d;
      final_end = length == 3 && bytes[0] >= 0xc0 && bytes[0] <= 0xcd && bytes[2] < 0xf0;
      size_t join = number && previous;
      if ((size_t)length + join > capacity - used) goto invalid;
      if (join) {
        if (source_lines) source_lines[used] = line;
        code[used++] = 0;
      }
      if (source_lines)
        for (int byte = 0; byte < length; byte++) source_lines[used + byte] = line;
      memcpy(code + used, bytes, length);
      used += length;
      previous = number;
      if (!separator) break;
      s = trim(separator + 1);
      if (!*s) goto invalid;
    }
  }
  if (!used)
    goto invalid;
  if (!final_end && (used < 3 || memcmp(code + used - 3, "\xc0\x00\x0d", 3))) {
    if (capacity - used < 3)
      goto invalid;
    if (source_lines)
      memset(source_lines + used, 0, 3 * sizeof *source_lines);
    memcpy(code + used, "\xc0\x00\x0d", 3);
    used += 3;
  }
  return used;
invalid:
  snprintf(error, size, "Invalid HP-41 listing or insufficient memory at line %d.", line);
  return 0;
}

size_t np_hp41_assemble(const char *text, uint8_t *code, size_t capacity, char *error, size_t size) {
  return assemble(text, code, capacity, error, size, false, NULL);
}

size_t np_hp41_assemble_editor(const char *text, uint8_t *code, size_t capacity, char *error,
                               size_t size) {
  return assemble(text, code, capacity, error, size, true, NULL);
}

size_t np_hp41_assemble_editor_lines(const char *text, uint8_t *code, size_t capacity, char *error,
                                     size_t size, int *source_lines) {
  return assemble(text, code, capacity, error, size, true, source_lines);
}

int np_hp41_encode_row(const char *mnemonic, uint8_t bytes[1024]) {
#ifdef NP_LITE_CORE
  if (!np_lite_hp41) return -1;
#endif
  char line[1024];
  size_t n = strlen(mnemonic);
  if (n >= sizeof line)
    return -1;
  memcpy(line, mnemonic, n);
  line[n] = 0;
  char *comment = hp41_comment(line);
  if (comment) *comment = 0;
  bool number;
  int length = encode(line, bytes, &number);
  if (length == 3 && !strcasecmp(trim(line), ".END."))
    bytes[2] = 0x2d;
  return length;
}

const char *np_hp41_picker_name(size_t index) {
#ifdef NP_LITE_CORE
  if (!np_lite_hp41) return NULL;
#endif
  return index < COUNT(commands) ? commands[index].name : NULL;
}
