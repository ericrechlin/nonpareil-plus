/* SPDX-License-Identifier: GPL-2.0-or-later
 * HP 82153-90019, Creating Your Own HP-41 Bar Code (March 1981),
 * pp. 8-12, 43-44 and 50-54. Only the wand ROM interprets a row. */
#include "hp41_wand.h"
#include <string.h>
#include "hp41_display_table.h"
#include "hp41_listing_tables.inc"
#include "hp41_module_browser.h"
#include "hp41_program.h"
#include "module_info.h"
#include "paper_text.h"
#include <stdlib.h>
#include <strings.h>

np_wand_row np_wand_digit(unsigned value) {
  if (value > 13) return (np_wand_row){0};
  unsigned byte = value;
  for (unsigned bit = 0; bit < 4; bit++)
    byte |= ((value >> bit) & 1) << (7 - bit);
  return (np_wand_row){{byte}, 1};
}

/* End-around carry, on three nibbles for paper keys or whole bytes for data. */
static unsigned add(unsigned sum, unsigned value, unsigned bits) {
  unsigned total = sum + value;
  return (total & ((1u << bits) - 1)) + (total >> bits);
}

static np_wand_row paper(unsigned group, unsigned value) {
  unsigned sum = add(add(group, value >> 4, 4), value & 15, 4);
  return (np_wand_row){{(sum << 4) | group, value}, 2};
}

np_wand_row np_wand_key(unsigned group, unsigned value) {
  switch (group) {
  case NP_WAND_FUNCTION:
    if (value > 255) return (np_wand_row){0};
    break;
  case NP_WAND_CHAR:
    if (value > 127) return (np_wand_row){0};
    value += value & 0x70;
    break;
  case NP_WAND_IND:
    value = 0x80;
    break;
  case NP_WAND_NONPROG:
    if (value > 15) return (np_wand_row){0};
    break;
  default: return (np_wand_row){0};
  }
  return paper(group, value);
}

np_wand_row np_wand_xrom(unsigned id, unsigned function) {
  if (id > 31 || function > 63) return (np_wand_row){0};
  return paper(8 | (id >> 2), ((id & 3) << 6) | function);
}

static np_wand_row checked(np_wand_row row) {
  for (unsigned i = 1; i < row.count; i++)
    row.bytes[0] = add(row.bytes[0], row.bytes[i], 8);
  return row;
}

np_wand_row np_wand_direct(unsigned opcode, const uint8_t *args, size_t length) {
  if (opcode > 255 || length > 11 || (length && !args)) return (np_wand_row){0};
  np_wand_row row = {{0, 0x40, opcode}, 3 + length};
  if (length) memcpy(row.bytes + 3, args, length);
  return checked(row);
}

np_wand_row np_wand_text(const uint8_t *text, size_t length, bool append) {
  if (!text || !length || length > 14) return (np_wand_row){0};
  np_wand_row row = {{0, (append ? 0x80 : 0x70) | length}, 2 + length};
  memcpy(row.bytes + 2, text, length);
  return checked(row);
}

/* A type 6 row can encode the individual characters of an unfinished
   number. Only offer a scan for a complete number in the HP-41's range. */
static bool numeric_input(const char *p, const char *end) {
  if (*p == '+' || *p == '-') p++;
  int digits = 0, first = -1, point = -1;
  while ((*p >= '0' && *p <= '9') || (*p == '.' && point < 0)) {
    if (*p == '.') point = digits;
    else {
      if (first < 0 && *p != '0') first = digits;
      digits++;
    }
    p++;
  }
  if (!digits) return false;
  int exponent = 0;
  if (*p == 'e' || *p == 'E') {
    p++;
    bool negative = *p == '-';
    if (*p == '+' || negative) p++;
    if (*p < '0' || *p > '9') return false;
    exponent = *p++ - '0';
    if (*p >= '0' && *p <= '9') exponent = 10 * exponent + *p++ - '0';
    if (negative) exponent = -exponent;
  }
  if (first >= 0) exponent += (point < 0 ? digits : point) - first - 1;
  return p == end && exponent >= -99 && exponent <= 99;
}

np_wand_row np_wand_number(const char *number) {
  static const char digits[] = "0123456789 .+-E";
  static const char spaces[] = " \t\r\n\f\v";
  if (!number) return (np_wand_row){0};
  number += strspn(number, spaces);
  size_t n = strlen(number);
  while (n && strchr(spaces, number[n - 1])) n--;
  if (!n || n > 29 || !numeric_input(number, number + n)) return (np_wand_row){0};
  /* Pad with nulls to a whole byte and a minimum of three bytes. */
  size_t count = n == 1 ? 3 : n | 1;
  np_wand_row row = {{0, 0x60}, 2 + count / 2};
  for (size_t i = 0; i < count; i++) {
    char ch = i < n ? number[i] : ' ';
    const char *digit = strchr(digits, ch == 'e' ? 'E' : ch);
    if (!digit || (i < n && ch == ' ')) return (np_wand_row){0};
    row.bytes[(3 + i) / 2] |= (digit - digits) << (i % 2 ? 4 : 0);
  }
  return checked(row);
}

typedef struct {
  char name[160], detail[256];
  bool emitted;
} branch;

typedef struct {
  branch parents[2];
  const char *search, *action;
  const char *alias;
  bool superscripts, has_labels, search_context;
  char module[80];
  np_wand_row selected;
  char *out;
  size_t size, used;
  bool failed;
} tree;

static bool matches(const char *s, const char *query) {
  size_t n = strlen(query);
  for (; *s; s++)
    if (!strncasecmp(s, query, n)) return true;
  return false;
}

static void field(char *out, size_t cap, const char *s) {
  snprintf(out, cap, "%s", s);
  for (; *out; out++)
    if (*out == '\t' || *out == '\n' || *out == '\r') *out = ' ';
}

static void heading(tree *t, int depth, const char *name, const char *detail) {
  branch *b = &t->parents[depth];
  field(b->name, sizeof b->name, name);
  field(b->detail, sizeof b->detail, detail);
  b->emitted = false;
}

static void line(tree *t, int depth, const char *name, const char *detail, const char *token) {
  size_t need = t->used + strlen(name) + strlen(detail) + strlen(token) + 6;
  if (t->failed) return;
  if (need > t->size) {
    size_t size = 2 * need + 4096;
    char *p = realloc(t->out, size);
    if (!p) { t->failed = true; return; }
    t->out = p;
    t->size = size;
  }
  t->used += snprintf(t->out + t->used, t->size - t->used, "%d\t%s\t%s\t%s\n", depth, name, detail, token);
}

static void result(tree *t, int depth, const char *name, const char *detail, const char *token) {
  if (t->action) return;
  bool hit = !*t->search || matches(name, t->search) || matches(detail, t->search);
  if (!hit && t->search_context) {
    hit = t->alias && matches(t->alias, t->search);
    for (int i = 0; !hit && i < depth; i++)
      hit = matches(t->parents[i].name, t->search) || matches(t->parents[i].detail, t->search);
  }
  if (!hit) return;
  for (int i = 0; i < depth; i++) {
    branch *b = &t->parents[i];
    if (!b->emitted) line(t, i, b->name, b->detail, "-");
    b->emitted = true;
  }
  line(t, depth, name, detail, token);
}

static void leaf(tree *t, int depth, const char *name, const char *detail, np_wand_row row) {
  if (!row.count) return;
  char key[2 * SIM_WAND_MAX + 1], token[256];
  for (unsigned i = 0; i < row.count; i++)
    snprintf(key + 2*i, 3, "%02X", row.bytes[i]);
  snprintf(token, sizeof token, "%s%s:%s", key, t->module, name);
  if (t->action) {
    if (!strcmp(token, t->action)) t->selected = row;
  } else result(t, depth, name, detail, token);
}

static void label(void *user, const uint8_t *bytes, size_t length) {
  /* The listing's ASCII approximation can turn distinct labels into the
     same command. Keep the original glyphs. Add the bytes for the two
     diamonds and for characters outside the HP-41 printer repertoire. */
  tree *t = user;
  t->has_labels = true;
  char name[32] = "", hex[18] = " [", text[80];
  bool ambiguous = false;
  for (size_t i = 0; i < length; i++) {
    unsigned c = bytes[i];
    if (c == 0 || c == 10 || c >= 128) ambiguous = true;
    strcat(name, np_hp41_alpha_glyph(c));
    snprintf(hex + 2 + 2*i, 3, "%02X", c);
  }
  strcat(hex, "]");
  snprintf(text, sizeof text, "XEQ \"%s\"%s", name, ambiguous ? hex : "");
  leaf(user, 1, text, "Run program", np_wand_direct(0x1e, bytes, length));
  snprintf(text, sizeof text, "GTO \"%s\"%s", name, ambiguous ? hex : "");
  leaf(user, 1, text, "Go to label", np_wand_direct(0x1d, bytes, length));
}

static void module(void *user, const np_function_page *source, int fn, const char *name) {
  tree *t = user;
  if (fn < 0) {
    const char *file = source->file;
    char title[160], detail[256] = "";
    snprintf(title, sizeof title, "%X  %s", source->page, name);
    /* The name and XROM alone cannot identify a module after a port change. */
    snprintf(t->module, sizeof t->module, "@%X.%X.%s", source->page, source->bank, source->digest);
    const np_module_info *info = np_module_info_by_file(file);
    if (info) np_module_description_short(info->description, 60, detail, sizeof detail);
    heading(t, 1, title, detail);
  } else {
    char detail[96];
    if (source->first_page != source->page) {
      snprintf(detail, sizeof detail, "XROM %02u,%02d   Module on page %X comes first",
               source->id, fn, source->first_page);
      result(t, 2, name, detail, "!");
    } else {
      snprintf(detail, sizeof detail, "XROM %02u,%02d", source->id, fn);
      leaf(t, 2, name, detail, np_wand_xrom(source->id, fn));
    }
  }
}

typedef struct { const char *name; unsigned code; } function;
static int by_name(const void *a, const void *b) {
  return strcmp(((const function *)a)->name, ((const function *)b)->name);
}

/* Format only unit exponents. The number and the scan token stay unchanged. */
static void unit_text(char *out, size_t size, const char *s) {
  static const char *const powers[] = {"¹", "²", "³", "⁴"};
  for (; *s && size >= 7; s++) {
    if (*s == '^') {
      bool negative = s[1] == '-';
      char exponent = s[1 + negative];
      if (exponent >= '1' && exponent <= '4') {
        int n = snprintf(out, size, "%s%s", negative ? "⁻" : "", powers[exponent - '1']);
        out += n;
        size -= n;
        s += 1 + negative;
        continue;
      }
    }
    *out++ = *s;
    size--;
  }
  *out = 0;
}

static void constants(tree *t) {
  static const struct {
    const char *name, *unit, *number, *source;
  } entries[] = {
#define GROUP(title, edition) {title, edition, NULL, NULL},
#define VALUE(source, name, unit, reference, number) {name, unit, #number, #source},
#include "hp41_constants.inc"
#undef VALUE
#undef GROUP
  };
  heading(t, 0, "Constants", "");
  for (size_t i = 0; i < sizeof entries / sizeof *entries; i++) {
    if (!entries[i].number) {
      heading(t, 1, entries[i].name, entries[i].unit);
      continue;
    }
    char detail[128], formatted[96];
    const char *unit = entries[i].unit;
    unit_text(formatted, sizeof formatted, unit);
    const char *shown = t->superscripts ? formatted : unit;
    t->alias = t->superscripts ? unit : formatted;
    if (!strcmp(unit, "1")) {
      shown = "";
      t->alias = "unitless";
    }
    snprintf(detail, sizeof detail, "%s%s%s%s", entries[i].number, *shown ? " " : "", shown,
             !strcmp(entries[i].source, "ABRIDGED24") ? " (conventional)" : "");
    leaf(t, 2, entries[i].name, detail, np_wand_number(entries[i].number));
    t->alias = NULL;
  }
}

/* The paper keys use the 82143A printer alphabet. See the 82180A
   Extended Functions manual, p. 14, for the smaller LCD alphabet.
   The Wand ROM also treats 000 and 127 specially during ALPHA entry. */
static bool character_as_printed(unsigned c) {
  return c == 12 || c == 13 || c == 29 || (c >= 32 && c <= 101) || c == 126;
}

static void catalog(np_app *a, tree *t) {
  static const char *const digits[] = {"0","1","2","3","4","5","6","7","8","9",".","EEX","CHS","Backspace"};
  static const char *const special[] = {"CAT", "GTO .", "DEL", "COPY", "CLP", "R/S", "SIZE", "BST",
                                        "SST", "STAYON", "PACK", "DELETE", "ALPHA", "PRGM", "USER", "ASN"};
  heading(t, 0, "My programs", "CAT 1");
  np_hp41_labels(a, label, t);
  /* A search with no matching labels does not mean memory is empty. */
  if (!t->action && !t->has_labels)
    result(t, 1, np_hp41_programs(a, NULL, 0) ? "No global labels in memory" : "No programs in memory", "", "!");
  heading(t, 0, "Module functions", "CAT 2");
  np_module_functions(a, module, t);
  t->module[0] = 0; /* Only CAT 2 actions carry the module identity. */
  heading(t, 0, "Functions", "CAT 3");
  function f[128] = {{"END", 0xc0}, {"LBL", 0xcf}, {"GTO", 0xd0}, {"XEQ", 0xe0}};
  size_t n = 4;
  f[n++] = (function){"GTO/XEQ IND", 0xae};
  for (unsigned i = 0x40; i <= 0x8f; i++)
    f[n++] = (function){hp41_canonical[i], i};
  for (unsigned i = 0; i < sizeof operands / sizeof *operands; i++)
    f[n++] = (function){operands[i].name, operands[i].code};
  qsort(f, n, sizeof *f, by_name);
  for (size_t i = 0; i < n; i++)
    leaf(t, 1, f[i].name, f[i].code >= 0x90 && f[i].code != 0xc0 ? "Takes an argument" : "",
         np_wand_key(NP_WAND_FUNCTION, f[i].code));
  heading(t, 0, "Numbers and keys", "");
  for (unsigned i = 0; i < 14; i++)
    leaf(t, 1, digits[i], "", np_wand_digit(i));
  leaf(t, 1, "ENTER", "", np_wand_key(NP_WAND_FUNCTION, 0x83));
  leaf(t, 1, "R/S", "Run or stop", np_wand_key(NP_WAND_NONPROG, 5));
  leaf(t, 1, "IND", "Indirect", np_wand_key(NP_WAND_IND, 0));
  heading(t, 0, "Characters", "ALPHA");
  /* Keep A first. List keys with a display or editing note last, in code order. */
  for (int pass = 0; pass < 2; pass++) {
    bool plain = pass == 0;
    for (unsigned k = 0; k < 128; k++) {
      unsigned c = plain ? (k + 'A') % 128 : k;
      if (character_as_printed(c) != plain) continue;
      const char *name = c == ' ' ? "Space" : np_hp41_alpha_glyph(c);
      const char *note = "";
      if (c == 0) name = "Backspace";
      else if (c == 127) name = "Append";
      else if (!plain) note = (c == 1 || (c >= 4 && c <= 6)) ? "  LCD figure" : "  LCD star";
      char detail[40];
      snprintf(detail, sizeof detail, "Character %03u%s", c, note);
      leaf(t, 1, name, detail, np_wand_key(NP_WAND_CHAR, c));
    }
  }
  heading(t, 0, "Non-programmable", "");
  for (unsigned i = 0; i < 16; i++)
    leaf(t, 1, special[i], "", np_wand_key(NP_WAND_NONPROG, i));
  leaf(t, 1, "GTO ..", "End of memory", np_wand_direct(1, (const uint8_t[]){15,255}, 2));
  constants(t);
}

char *np_wand_tree(np_app *a, const char *search) {
  return np_wand_tree_for_font(a, search, true);
}

char *np_wand_tree_for_font(np_app *a, const char *search, bool superscripts) {
  if (!a || !sim_wand_present(a->sim)) return NULL;
  tree t = {.search = search ? search : "", .superscripts = superscripts};
  /* Short searches match only the visible row. Count UTF-8 characters,
     not bytes: a single superscript minus takes three bytes. */
  int length = 0;
  for (const char *p = t.search; *p && length < 3; p++)
    if ((*p & 0xc0) != 0x80) length++;
  t.search_context = length >= 3;
  catalog(a, &t);
  if (t.failed) { free(t.out); return NULL; }
  return t.out ? t.out : calloc(1, 1);
}

np_wand_row np_wand_alpha(const char *text, bool append) {
  uint8_t bytes[14];
  size_t n = 0;
  if (!text) return (np_wand_row){0};
  while (*text && n < sizeof bytes) {
    /* A complete glyph can start with an ordinary ASCII letter (x-bar).
       The printer shows 000 and 010 alike. The individual keys retain
       their distinct codes, while a typed diamond selects 000. */
    unsigned code = (unsigned char)*text;
    size_t len = code < 128 ? 1 : 0;
    for (unsigned c = 0; c < 128; c++) {
      const char *glyph = np_hp41_alpha_glyph(c);
      size_t size = strlen(glyph);
      if (size > len && !strncmp(text, glyph, size)) {
        len = size;
        code = c;
      }
    }
    if (!len) return (np_wand_row){0};
    text += len;
    bytes[n++] = code;
  }
  return *text ? (np_wand_row){0} : np_wand_text(bytes, n, append);
}

const char *np_wand_send(np_app *a, const char *action, const char *data) {
  if (!a || !sim_wand_present(a->sim)) return "Plug in the HP 82153A wand.";
  if (!action || !data) return "Choose a scan.";
  np_wand_row row;
  if (!strcmp(action, "number")) {
    row = np_wand_number(data);
    if (!row.count) return "Enter a number of up to 29 characters.";
  } else if (!strcmp(action, "text") || !strcmp(action, "append")) {
    row = np_wand_alpha(data, *action == 'a');
    if (!row.count) return "Enter 1 to 14 HP-41 characters.";
  } else {
    /* A program or module may have gone away since the window was drawn.
       Resolve the same name AND code against the live calculator. */
    tree t = {.action = action};
    catalog(a, &t);
    row = t.selected;
    if (!row.count) return "Choose an entry in the current catalog.";
  }
  return sim_wand_scan(a->sim, row.bytes, row.count) ? "" : "The wand is still reading the previous scan.";
}
