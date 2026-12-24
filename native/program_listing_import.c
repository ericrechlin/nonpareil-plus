/* SPDX-License-Identifier: GPL-2.0-or-later */
#include "program_listing.h"
#include "program_formats.h"
#include "program_loader.h"
#include "program_mnemonic_catalog.h"
#include "hp65_card.h"

#include <ctype.h>
#include <stdarg.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <strings.h>

#include "program_commands_95c.inc"

typedef struct {
  np_prog_step step;
  char name[128];
  char codes[32];
} instruction;

static void diagnostic(char *out, size_t size, const char *format, ...) {
  if (!out || !size) return;
  va_list args;
  va_start(args, format);
  vsnprintf(out, size, format, args);
  va_end(args);
}

static char *trim(char *line) {
  while (isspace((unsigned char)*line)) line++;
  size_t n = strlen(line);
  while (n && isspace((unsigned char)line[n - 1])) line[--n] = 0;
  return line;
}

static bool catalog_row(const char *model, size_t index, np_progmem_step *step) {
  const char *code = NULL, *name = NULL;
  if (!strcmp(model, "95c")) {
    code = hp95c_commands[index].codes;
    name = hp95c_commands[index].name;
  } else if (!strcmp(model, "65")) {
    code = np_hp65_card_keycode((unsigned)index);
    if (!index) name = "NOP";
  } else
    return np_progmem_mnemonic_catalog_step(model, index, step);
  if (!code) return false;
  *step = (np_progmem_step){0};
  step->count = sscanf(code, "%3s %3s %3s", step->code[0], step->code[1], step->code[2]);
  if (name) {
    snprintf(step->mnemonic, sizeof step->mnemonic, "%s", name);
    return true;
  }
  const char *codes[] = {step->code[0], step->code[1]};
  return np_progmem_mnemonic(model, codes, step->count, step->mnemonic, sizeof step->mnemonic);
}

static instruction *catalog(const char *model, size_t *count) {
  size_t size = !strcmp(model, "95c") ? sizeof hp95c_commands / sizeof *hp95c_commands :
                !strcmp(model, "65") ? NP_HP65_CODE_COUNT : np_progmem_mnemonic_catalog_count(model);
  instruction *entries = size ? calloc(size, sizeof *entries) : NULL;
  *count = 0;
  for (size_t i = 0; entries && i < size; i++) {
    np_progmem_step stored;
    if (!catalog_row(model, i, &stored))
      continue;
    instruction *entry = &entries[(*count)++];
    entry->step.count = stored.count;
    entry->step.user = stored.user;
    for (int j = 0; j < stored.count; j++) {
      strcpy(entry->step.code[j], stored.code[j]);
      if (j) strcat(entry->codes, " ");
      strcat(entry->codes, stored.code[j]);
    }
    if (stored.user) strcat(entry->codes, " u");
    np_listing_name(model, stored.mnemonic, entry->name, sizeof entry->name);
  }
  return entries;
}

/* The ROMs distinguish letters and dotted/signed operands. Leading zeroes
   in an unsigned decimal code group are presentation. */
static bool same_token(const char *left, const char *right) {
  while (left[0] == '0' && isdigit((unsigned char)left[1])) left++;
  while (right[0] == '0' && isdigit((unsigned char)right[1])) right++;
  return !strcasecmp(left, right);
}

static bool same_code(const np_prog_step *a, const np_prog_step *b) {
  if (a->count != b->count || a->user != b->user) return false;
  for (int i = 0; i < a->count; i++)
    if (!same_token(a->code[i], b->code[i])) return false;
  return true;
}

typedef struct {
  const char *from, *end;
} word;

typedef struct {
  const instruction *code, *named;
  int score, number;
  char slot;
  bool ambiguous, same_name, name_ambiguous;
  char name[128];
} reading;

static bool key_group(const char *s, size_t n) {
  if (!n || n > 3) return false;
  if (*s == '-' || *s == '.') {
    if (n == 1) return false;
    s++;
    n--;
  }
  if (isalpha((unsigned char)*s))
    return n <= 2 && strchr("ABCDEFabcdef", *s) && (n == 1 || isdigit((unsigned char)s[1]));
  for (size_t i = 0; i < n; i++)
    if (!isdigit((unsigned char)s[i])) return false;
  return true;
}

static const instruction *match_code(const instruction *list, size_t count, const word *first,
                                     const word *last) {
  np_prog_step given = {0};
  if (first < last && last[-1].end - last[-1].from == 1 && *last[-1].from == 'u')
    given.user = true, last--;
  while (first < last) {
    size_t n = (size_t)(first->end - first->from);
    if (n && first->from[n - 1] == ':') n--;
    if (given.count == NP_PROG_MAX_CODES || !key_group(first->from, n)) return NULL;
    memcpy(given.code[given.count++], first->from, n);
    first++;
  }
  for (size_t i = 0; given.count && i < count; i++)
    if (same_code(&given, &list[i].step)) return &list[i];
  /* The HP-16C's hexadecimal keys are the key codes 11 to 16: a file may write 43,22 11 for g LBL A
     (the other programs' converters do), where the calculator's own display and ours give A. */
  bool hex = false;
  for (int j = 0; j < given.count; j++) {
    const char *code = given.code[j];
    while (code[0] == '0' && isdigit((unsigned char)code[1])) code++;
    if (code[0] == '1' && code[1] >= '1' && code[1] <= '6' && !code[2]) {
      static const char letter[] = "AbCdEF";
      given.code[j][0] = letter[code[1] - '1'];
      given.code[j][1] = 0;
      hex = true;
    }
  }
  for (size_t i = 0; hex && i < count; i++)
    if (same_code(&given, &list[i].step)) return &list[i];
  return NULL;
}

static bool same_name(const char *left, const char *right) {
  if (!strcmp(left, right)) return true;
  /* Preserve index/indirect and small-label operands. Compare zero
     padding only on a final numeric operand. */
  const char *a = strrchr(left, ' '), *b = strrchr(right, ' ');
  if (!a || !b || a - left != b - right || strncmp(left, right, (size_t)(a - left))) return false;
  a++; b++;
  return isdigit((unsigned char)*a) && isdigit((unsigned char)*b) && same_token(a, b);
}

static bool aligned(const word *left, const word *right) {
  return right->from - left->end >= 2 || (right->from > left->end && *left->end == '\t');
}

static void consider(reading *best, const instruction *list, size_t count, const instruction *code,
                     const word *start, const word *end, int score, int number, char slot,
                     const np_prog_step *previous, const char *model, bool allow_unknown_name) {
  reading candidate = {.code = code, .score = score, .number = number, .slot = slot};
  if (start < end) {
    size_t n = (size_t)(end[-1].end - start->from);
    if (n && start->from[n - 1] == ':') n--;
    if (n >= sizeof candidate.name) return;
    memcpy(candidate.name, start->from, n);
    char normalized[128];
    bool recognized_form = np_listing_name(model, candidate.name, normalized, sizeof normalized);
    for (size_t i = 0; recognized_form && i < count; i++) {
      const char *label = list[i].name;
      char shifted[96], formatted[128];
      if (previous && !strcmp(model, "55") &&
          np_progmem_hp55_shift_label(list[i].codes, previous->code[0], shifted, sizeof shifted) &&
          np_listing_ascii_name(shifted, formatted, sizeof formatted))
        label = formatted;
      if (!same_name(label, normalized))
        continue;
      if (candidate.named && candidate.named != &list[i])
        candidate.name_ambiguous = true;
      if (!candidate.named || &list[i] == code) candidate.named = &list[i];
      if (&list[i] == code) candidate.same_name = true;
    }
    if (!code && !candidate.named) return;
    if (code) {
      if (candidate.same_name) candidate.score += 48;
      else if (candidate.named) candidate.score += 22;
      else {
        if (!allow_unknown_name) return;
        /* An unknown text field can accompany a valid code. An entirely
           numeric field is only a name when the layout marks a column. */
        bool has_text = false;
        for (const unsigned char *p = (const unsigned char *)candidate.name; *p; p++)
          if (isalpha(*p) || *p >= 128) {
            has_text = true;
            break;
          }
        if (!has_text && score % 4 < 2) return;
        candidate.score += 12 + code->step.count;
      }
    } else candidate.score += 30;
  } else if (code)
    candidate.score += 30;
  else return;
  const instruction *value = code ? code : candidate.named;
  const instruction *old = best->code ? best->code : best->named;
  if (!old || candidate.score > best->score)
    *best = candidate;
  else if (candidate.score == best->score &&
           (old != value || candidate.slot != best->slot || candidate.number != best->number))
    best->ambiguous = true;
}

static bool ordinal(const word *token, int *number, char *slot, bool *marked) {
  const char *s = token->from, *end = token->end;
  *slot = 0;
  *marked = false;
  if (end - s >= 3 && strchr("ABCDabcd", *s) && s[1] == '-') {
    *slot = (char)toupper((unsigned char)*s);
    *marked = true;
    s += 2;
  }
  if (end > s && (end[-1] == '.' || end[-1] == '-' || end[-1] == ':')) {
    *marked = true;
    end--;
  }
  if (end <= s || end - s > 4) return false;
  *number = 0;
  for (; s < end; s++) {
    if (!isdigit((unsigned char)*s)) return false;
    *number = *number * 10 + *s - '0';
  }
  return true;
}

static bool manz_header_model(const char *comment, const char *selected, char *model, size_t size) {
  const char *made = strstr(comment, "Program produced by"), *name = NULL;
  if (made) {
    const char *hp = strstr(made, "for the HP-"), *jrpn = strstr(made, "by JRPN ");
    name = hp ? hp + 11 : jrpn ? jrpn + 8 : NULL;
  } else if (strstr(comment, "HP-15C Simulator program"))
    name = "15C";
  if (!name || !isdigit((unsigned char)*name)) return false;
  char read[8] = "";
  size_t n = 0;
  while (n < sizeof read - 1 && isalnum((unsigned char)name[n])) {
    read[n] = (char)tolower((unsigned char)name[n]);
    n++;
  }
  /* Keep a variant of the model that the calculator in use already is. */
  bool variant = selected && !strncmp(selected, read, n) && (!selected[n] || selected[n] == '-');
  snprintf(model, size, "%s", variant ? selected : read);
  return true;
}

static bool step_row(np_program *out, const instruction *list, size_t count, char *line,
                     int lineno, bool numbered, char current_slot, int *positions,
                     int *warnings, char *error, size_t size) {
  word fields[64];
  /* Typography in pasted handbook and forum columns means whitespace here.
     BASIC and quoted Alpha are processed by their own readers. */
  char *write = line;
  for (const char *read = line; *read;) {
    if (!strncmp(read, "\xc2\xa0", 2)) {
      *write++ = ' ';
      read += 2;
    } else if (!strncmp(read, "\xe2\x80\x89", 3) || !strncmp(read, "\xe2\x80\xaf", 3)) {
      *write++ = ' ';
      read += 3;
    } else
      *write++ = *read++;
  }
  *write = 0;
  size_t n = 0;
  for (const char *p = line; *p;) {
    p += strspn(p, " \t,");
    if (!*p) break;
    if (n == sizeof fields / sizeof *fields) {
      diagnostic(error, size, "Line %d: too many listing fields.", lineno);
      return false;
    }
    const char *end = p + strcspn(p, " \t,");
    if (!strcmp(out->model, "97") && end - p == 5 && p[2] == '-' &&
        isdigit((unsigned char)p[0]) && isdigit((unsigned char)p[1]) &&
        isdigit((unsigned char)p[3]) && isdigit((unsigned char)p[4]))
      end = p + 2;
    fields[n++] = (word){p, end};
    p = end;
  }
  if (!n) return true;
  const np_prog_step *previous = out->count ? &out->step[out->count - 1] : NULL;
  reading best = {0};
  int address;
  char slot;
  bool marked;
  bool has_address = ordinal(&fields[0], &address, &slot, &marked);
  bool is95 = !strcmp(out->model, "95c");
  if (has_address && slot && !is95) has_address = false;
  if (!slot) slot = current_slot;
  int position = positions[slot ? slot - 'A' : 0] + 1;
  bool have_number = has_address && n > 1;
  bool explicit_number = have_number && (marked || (aligned(fields, fields + 1) && address == position));
  for (size_t first = explicit_number ? 1 : 0; first < n && first <= (size_t)have_number; first++) {
    int number = first ? address : -1;
    if (first && !numbered && !marked && address != position && n == 2) continue;
    int rank = !first ? 0 : explicit_number ? 16 : numbered && address == position ? 12 :
               address == position ? 4 : 0;
    const word *start = fields + first, *end = fields + n;
    consider(&best, list, count, match_code(list, count, start, end), end, end,
             rank, number, slot, previous, out->model, true);
    consider(&best, list, count, NULL, start, end, rank, number, slot, previous, out->model, true);
    for (const word *split = start + 1; split < end; split++) {
      int priority = rank + (aligned(split - 1, split) ? 2 : 0);
      const instruction *leading = match_code(list, count, start, split);
      const instruction *trailing = match_code(list, count, split, end);
      if (leading)
        consider(&best, list, count, leading, split, end, priority, number, slot, previous, out->model, true);
      /* An operand can look like a keycode. For an unknown name, require
         distinct columns on a numbered row or two possible code fields. */
      if (trailing)
        consider(&best, list, count, trailing, start, split, priority, number, slot, previous, out->model,
                 (first || leading) && aligned(split - 1, split));
    }
  }
  if (!best.code && !best.named) {
    diagnostic(error, size, "Line %d: no keycode or mnemonic recognized for HP-%s.", lineno, out->model);
    return false;
  }
  if (best.ambiguous || (!best.same_name && best.name_ambiguous)) {
    diagnostic(error, size, "Line %d: ambiguous listing. Use a step number or mark the code and mnemonic columns with a tab.", lineno);
    return false;
  }
  if (best.code && best.named && !best.same_name) {
    diagnostic(error, size,
               "Line %d: listing has keycode %s, which is %s, but the mnemonic %s, which is keycode %s, was given instead.",
               lineno, best.code->codes, best.code->name, best.name, best.named->codes);
    return false;
  }
  if (best.number >= 0 && best.number != position) {
    diagnostic(error, size, "Line %d: expected step %d, found %d.", lineno, position, best.number);
    return false;
  }
  const instruction *chosen = best.code ? best.code : best.named;
  if (best.code && !best.named && best.name[0]) {
    if (!(*warnings)++)
      diagnostic(out->warning, sizeof out->warning, "Line %d: unrecognized mnemonic %s. Used keycode %s (%s).",
                 lineno, best.name, chosen->codes, chosen->name);
  }
  if (out->count == NP_PROG_MAX_STEPS) {
    diagnostic(error, size, "Line %d: listing exceeds %d steps.", lineno, NP_PROG_MAX_STEPS);
    return false;
  }
  np_prog_step *step = &out->step[out->count++];
  *step = chosen->step;
  step->line = lineno;
  step->number = best.number;
  step->program = best.slot;
  snprintf(step->mnemonic, sizeof step->mnemonic, "%.63s", chosen->name);
  positions[best.slot ? best.slot - 'A' : 0]++;
  return true;
}

/* The first line of a Panamatik emulator's program file names the calculator. */
static const char *panamatik_header(const char *line, const char *selected) {
  static const struct { const char *header, *model, *other; } list[] = {
    {"HP25", "25", "25c"}, {"HP29", "29c", "19c"}, {"HP29C", "29c", "19c"}, {"HP19", "19c", "29c"},
    {"HP19C", "19c", "29c"}, {"HP33", "33e", "33c"},
    {"HP33E", "33e", "33c"}, {"HP34", "34c", NULL}, {"HP34C", "34c", NULL}, {"HP38", "38e", "38c"},
    {"HP38C", "38c", "38e"}, {"HP65", "65", NULL}, {"HP67", "67", "97"}, {"HP97", "97", NULL},
  };
  for (size_t i = 0; i < sizeof list / sizeof *list; i++)
    if (!strcasecmp(line, list[i].header))
      return list[i].other && selected && !strcmp(selected, list[i].other) ? list[i].other
                                                                           : list[i].model;
  return NULL;
}

static bool panamatik_state(const char *line) {
  if (!strcasecmp(line, "DEG") || !strcasecmp(line, "RAD") || !strcasecmp(line, "GRD")) return true;
  if ((!strncasecmp(line, "FIX ", 4) || !strncasecmp(line, "SCI ", 4) || !strncasecmp(line, "ENG ", 4)) &&
      isdigit((unsigned char)line[4]) && !line[5])
    return true;
  int flags[4], used = 0;
  return sscanf(line, "F %1d %1d %1d %1d%n", &flags[0], &flags[1], &flags[2], &flags[3], &used) == 4 &&
         !line[used];
}

/* Spellings in Panamatik's program collections that the emulators also read. */
static const char *panamatik_alias(const char *model, const char *line, char *out, size_t size) {
  static const struct { const char *models, *typed, *saved; } alias[] = {
    {"*", ":", "/"}, {"*", "x", "*"}, {"33 34", "y", "y^"}, {"33 34", "^y", "y^"},
    {"34", "ROLL UP", "R^"}, {"34", "SUM 0", "INTEG 0"}, {"34", "SUM 1", "INTEG 1"},
    {"34", "SUM 2", "INTEG 2"}, {"34", "SUM 3", "INTEG 3"}, {"34", "LBL a", "LBL A"},
  };
  const char *name = line + strspn(line, "0123456789");
  if (name == line || !isspace((unsigned char)*name)) return line;
  name += strspn(name, " \t");
  int number = (int)(name - line);
  for (size_t i = 0; i < sizeof alias / sizeof *alias; i++)
    if (!strcmp(name, alias[i].typed) &&
        (*alias[i].models == '*' || (strstr(alias[i].models, "34") && !strncmp(model, "34", 2)) ||
         (strstr(alias[i].models, "33") && !strncmp(model, "33", 2)))) {
      snprintf(out, size, "%.*s%s", number, line, alias[i].saved);
      return out;
    }
  /* Storage arithmetic typed with the same two signs. */
  if ((!strncmp(name, "STO ", 4) || !strncmp(name, "RCL ", 4)) && (name[4] == 'x' || name[4] == ':') &&
      name[5] == ' ') {
    snprintf(out, size, "%.*s%.4s%c%s", number, line, name, name[4] == 'x' ? '*' : '/', name + 5);
    return out;
  }
  return line;
}

static bool absolute_target(const np_program *out, const np_prog_step *step) {
  const char *codes[NP_PROG_MAX_CODES];
  for (int i = 0; i < step->count; i++) codes[i] = step->code[i];
  int first, count;
  if (np_program_step_target(out->model, codes, step->count, &first, &count)) return true;
  if (!strcmp(out->model, "55") && step->code[0][0] == '-') return true;
  if (!strncmp(out->model, "15c", 3) || !strcmp(out->model, "11c") || !strcmp(out->model, "34c"))
    return !strcasecmp(step->mnemonic, "GTO I") || !strcasecmp(step->mnemonic, "GSB I");
  return false;
}

static void json_space(const char **at) {
  *at += strspn(*at, " \t\n");
}

static bool json_take(const char **at, char token) {
  json_space(at);
  if (**at != token) return false;
  (*at)++;
  return true;
}

static bool json_skip(const char **at, unsigned depth) {
  json_space(at);
  if (depth > 20) return false;
  if (**at == '"') return np_listing_json_string(at, NULL);
  if (**at == '{' || **at == '[') {
    bool object = *(*at)++ == '{';
    char close = object ? '}' : ']';
    if (json_take(at, close)) return true;
    do {
      json_space(at);
      if (object && (!np_listing_json_string(at, NULL) || !json_take(at, ':'))) return false;
      if (!json_skip(at, depth + 1)) return false;
    } while (json_take(at, ','));
    return json_take(at, close);
  }
  const char *start = *at;
  while (**at && !strchr(",]} \t\n", **at)) (*at)++;
  size_t size = (size_t)(*at - start);
  if ((size == 4 && (!strncmp(start, "true", 4) || !strncmp(start, "null", 4))) ||
      (size == 5 && !strncmp(start, "false", 5))) return true;
  if (*start == '-') start++, size--;
  return size && isdigit((unsigned char)*start) && strspn(start, "0123456789.eE+-") == size;
}

static bool rlm_program(const char **at, char rows[][32]) {
  if (!json_take(at, '{')) return false;
  if (json_take(at, '}')) return true;
  do {
    np_listing_text key = {0}, code = {0};
    json_space(at);
    bool ok = np_listing_json_string(at, &key) && key.used && key.used <= 3 &&
              strspn(key.s, "0123456789") == key.used && json_take(at, ':');
    int step = ok ? atoi(key.s) : -1;
    if (ok) {
      json_space(at);
      ok = step <= NP_PROG_MAX_STEPS && !rows[step][0] && np_listing_json_string(at, &code) &&
           code.used < sizeof rows[0] && (step == 0 ? !code.used : code.used != 0);
    }
    if (ok && step) {
      for (char *p = code.s; *p; p++)
        if (*p == '|') *p = ' ';
      strcpy(rows[step], code.s);
    }
    free(key.s);
    free(code.s);
    if (!ok) return false;
  } while (json_take(at, ','));
  return json_take(at, '}');
}

static bool rlm_model(const char *value, char model[32]) {
  for (const char *p = value; *p; p++)
    if (!strncasecmp(p, "11c", 3) || !strncasecmp(p, "12c", 3) || !strncasecmp(p, "15c", 3)) {
      if (model[0] && strncasecmp(model, p, 3)) return false;
      snprintf(model, 32, "%c%cc", p[0], p[1]);
    }
  return true;
}

static bool read_rlm(const char *input, const char *selected, bool draft, np_program *out,
                     char *error, size_t size) {
  char (*rows)[32] = calloc(NP_PROG_MAX_STEPS + 1, sizeof *rows);
  char model[32] = "";
  const char *p = input;
  bool ok = rows && json_take(&p, '{'), seen = false, identified = false, state = false;
  while (ok && !json_take(&p, '}')) {
    np_listing_text key = {0}, value = {0};
    ok = np_listing_json_string(&p, &key) && key.used && json_take(&p, ':');
    if (ok) {
      json_space(&p);
      if (!strcmp(key.s, "PRG")) {
        ok = !seen && rlm_program(&p, rows);
        seen = true;
      } else if (!strcmp(key.s, "ID") || !strcmp(key.s, "TYPE") || !strcmp(key.s, "LOGIC")) {
        identified = true;
        if (*p == '"')
          ok = np_listing_json_string(&p, &value) && rlm_model(value.s ? value.s : "", model);
        else
          ok = json_skip(&p, 0);
      } else {
        state = true;
        ok = json_skip(&p, 0);
      }
    }
    free(key.s);
    free(value.s);
    if (ok && json_take(&p, '}')) break;
    if (ok && !json_take(&p, ',')) ok = false;
    json_space(&p);
    if (*p == '}') ok = false;
  }
  json_space(&p);
  if (!*model && selected && (!strcmp(selected, "11c") || !strcmp(selected, "12c") ||
                             !strncmp(selected, "15c", 3)))
    snprintf(model, sizeof model, "%.3s", selected);
  np_listing_text listing = {0};
  ok = ok && !*p && seen && identified && *model && np_listing_header(&listing, model);
  for (int i = 1; ok && i <= NP_PROG_MAX_STEPS; i++)
    if (rows[i][0]) ok = np_listing_append(&listing, "%03d  %s\n", i, rows[i]);
  if (!ok)
    diagnostic(error, size, "Invalid RLM program. Expected a supported Voyager model and a PRG object with numbered key codes.");
  else
    ok = np_program_read_listing(listing.s, selected, draft, out, error, size);
  if (ok && state && !out->warning[0])
    diagnostic(out->warning, sizeof out->warning, "Read the RLM program. Register and mode data were left in the file.");
  free(listing.s);
  free(rows);
  return ok;
}

static bool read_hp65_legacy(char *input, int line_number, const char *selected, bool draft,
                             np_program *out, char *error, size_t size) {
  if (selected && strcmp(selected, "65")) {
    diagnostic(error, size, "The PROG listing is for the HP-65.");
    return false;
  }
  char warning[sizeof out->warning] = "";
  if (!np_listing_hp65_legacy_notes(input, NULL, warning, sizeof warning)) {
    diagnostic(error, size, "%s", warning[0] ? warning : "Could not read HP-65 card comments.");
    return false;
  }

  /* Adapt the archive envelope before handing its words to the card reader. */
  char *count = input + 4;
  char *digits = count + strspn(count, " \t\r\n");
  for (const char *p = count; p < digits; p++)
    if (*p == '\n') line_number++;
  memset(count, ' ', (size_t)(digits - count));
  int lines[NP_HP65_PROGRAM_STEPS], steps = 0;
  np_listing_text code = {0};
  bool ok = np_listing_append(&code, "%.*s\n", (int)strcspn(input, "\n"), input);
  for (char *line = strchr(digits, '\n'); line; line = strchr(line + 1, '\n')) {
    char *body = line + 1 + strspn(line + 1, " \t");
    line_number++;
    if (!ok || (!strncmp(body, "END", 3) && (!body[3] || isspace((unsigned char)body[3])))) break;
    size_t length = strcspn(body, "\n");
    if (!length || *body == '#' || *body == ';') continue;
    for (size_t i = 1; i < length; i++)
      if (isspace((unsigned char)body[i - 1]) &&
          (body[i] == ';' || (body[i] == '#' && isspace((unsigned char)body[i + 1])))) {
        length = i;
        break;
      }
    ok = np_listing_append(&code, "%.*s\n", (int)length, body);
    if (steps < NP_HP65_PROGRAM_STEPS) lines[steps++] = line_number;
  }
  if (ok && draft) {
    int words[NP_HP65_PROGRAM_STEPS];
    int count = np_hp65_editor_codes(code.s, words);
    ok = count >= 0;
    if (ok) {
      strcpy(out->model, "65");
      out->count = count;
      for (int i = 0; i < count; i++) {
        np_prog_step *step = &out->step[i];
        step->number = i + 1;
        step->count = sscanf(np_hp65_card_keycode(words[i]), "%3s %3s", step->code[0], step->code[1]);
      }
    }
  } else if (ok)
    ok = np_hp65_card_program(code.s, out);
  free(code.s);
  if (ok) {
    for (int i = 0; i < out->count && i < steps; i++)
      out->step[i].line = lines[i];
    snprintf(out->warning, sizeof out->warning, "%s", warning);
  } else
    diagnostic(error, size, "Invalid HP-65 PROG listing or program count.");
  return ok;
}

/* "LINE  KEY  KEY CODE", "Step Keystrokes Keycode" and the like: nothing but heading words. */
static bool column_headings(const char *line) {
  static const char *const words[] = {"line", "step", "key", "keys", "code", "codes", "keycode",
                                      "keycodes", "keystroke", "keystrokes", "instruction", "display"};
  int found = 0;
  for (const char *p = line; *(p += strspn(p, " \t|"));) {
    size_t n = strcspn(p, " \t|"), i = 0;
    while (i < sizeof words / sizeof *words && (strlen(words[i]) != n || strncasecmp(p, words[i], n))) i++;
    if (i == sizeof words / sizeof *words) return false;
    found++;
    p += n;
  }
  return found >= 2;
}

bool np_program_read_listing(const char *text, const char *selected, bool draft,
                             np_program *out, char *error, size_t size) {
  if (!text || !out) return false;
  memset(out, 0, sizeof *out);
  if (error && size) error[0] = 0;
  char *input = np_listing_decode(text, strlen(text), error, size);
  if (!input) return false;
  trim(input);
  char *start = (char *)np_listing_first_code(input);
  if (*start == '{') {
    bool ok = read_rlm(start, selected, draft, out, error, size);
    free(input);
    return ok;
  }
  if (!strncmp(start, "PROG", 4) && (!start[4] || isspace((unsigned char)start[4]))) {
    int first_line = 1;
    for (const char *p = input; p < start; p++)
      if (*p == '\n') first_line++;
    bool ok = read_hp65_legacy(start, first_line, selected, draft, out, error, size);
    free(input);
    return ok;
  }
  instruction *list = NULL;
  size_t count = 0;
  bool model_header = np_listing_has_model_header(input);
  bool tagged = false, seen = false, started = false, ok = true;
  bool nutem = false, manz = false, panamatik = false, program = false;
  bool numbered_steps = false;
  int warnings = 0, positions[4] = {0};
  char current_slot = 0;
  uint32_t card_fields = 0;
  int lineno = 0;
  for (char *line = input; line && ok; ) {
    char *next = strchr(line, '\n');
    if (next) *next++ = 0;
    lineno++;
    char *s = trim(line);
    line = next;
    if (!*s) continue;
    /* A printed table's column headings and the rule under them. */
    if (!started && (strspn(s, "-=_ \t") == strlen(s) || column_headings(s))) continue;
    if (!seen && !strncmp(s, "#!", 2)) {
      char model[32];
      if (sscanf(s + 2, "%31s", model) == 1 && strstr(s, "NutEm/PC")) {
        snprintf(out->model, sizeof out->model, "%s", model);
        for (char *p = out->model; *p; p++) *p = (char)tolower((unsigned char)*p);
        nutem = tagged = true;
        seen = true;
        continue;
      }
    }
    if (!seen) {
      const char *value = panamatik_header(s, selected);
      if (value) {
        snprintf(out->model, sizeof out->model, "%s", value);
        panamatik = tagged = seen = true;
        continue;
      }
    }
    if (panamatik) {
      char *rest = s + strcspn(s, " \t");
      size_t first = (size_t)(rest - s);
      rest += strspn(rest, " \t");
      if (first == 7 && !strncasecmp(s, "PROGRAM", 7) && !program &&
          strspn(rest, "0123456789") == strlen(rest)) {
        program = true;
        continue;
      }
      if (first == 4 && !strncasecmp(s, "NAME", 4) && !started) {
        /* The writer's placeholder for a program without a title. */
        if (strcmp(rest, "PROGRAM")) snprintf(out->title, sizeof out->title, "%s", rest);
        continue;
      }
      if (!strcasecmp(s, "END")) {
        if (line && (strstr(line, "DATA") || strstr(line, "MODE") || strstr(line, "PROGRAM")))
          diagnostic(out->warning, sizeof out->warning,
                     "Read the first Panamatik program. Its other programs, registers and modes were left in the file.");
        break;
      }
      if (!strncasecmp(s, "DATA", 4) || !strncasecmp(s, "MODE", 4)) {
        diagnostic(out->warning, sizeof out->warning,
                   "Read the Panamatik program. Register and mode data were left in the file.");
        break;
      }
      /* Unnumbered state lines follow the numbered steps of a saved file. */
      if (numbered_steps && panamatik_state(s)) {
        diagnostic(out->warning, sizeof out->warning,
                   "Read the Panamatik program. Its mode settings were left in the file.");
        continue;
      }
      if (isdigit((unsigned char)*s) && rest != s + first && *rest) numbered_steps = true;
      if (*s == ';') continue;
      if (!program) {
        diagnostic(error, size, "Line %d: expected a Panamatik PROGRAM block.", lineno);
        ok = false;
        break;
      }
    }
    seen = true;
    bool comment = np_listing_hash_comment(s);
    char *field = comment ? trim(s + 1) : s;
    if (!strncasecmp(field, "model:", 6) && (comment || !model_header)) {
      const char *value = trim(field + 6);
      if (started || tagged || !*value || strlen(value) >= sizeof out->model) {
        diagnostic(error, size, "Line %d: expected one model identifier before the program.", lineno);
        ok = false;
        break;
      }
      tagged = true;
      strcpy(out->model, value);
      for (char *p = out->model; *p; p++) *p = (char)tolower((unsigned char)*p);
      continue;
    }
    if (!strncasecmp(field, "title:", 6) && (comment || !model_header)) {
      snprintf(out->title, sizeof out->title, "%s", trim(field + 6));
      continue;
    }
    if (!strncasecmp(field, "source:", 7) && (comment || !model_header)) {
      if (out->sources < NP_PROG_MAX_SOURCES)
        snprintf(out->source[out->sources++], sizeof out->source[0], "%s", trim(field + 7));
      continue;
    }
    if (comment && !strncasecmp(field, "slot:", 5)) {
      const char *value = trim(field + 5);
      if (!*value || value[1] || !strchr("ABCDabcd", *value) ||
          strcmp(out->model[0] ? out->model : selected ? selected : "", "95c")) {
        diagnostic(error, size, "Line %d: expected an HP-95C slot A through D.", lineno);
        ok = false;
      } else current_slot = (char)toupper((unsigned char)*value);
      continue;
    }
    if (comment && (!strncmp(field, "card:", 5) || !strncmp(field, "card.", 5))) {
      if (strcmp(out->model[0] ? out->model : selected ? selected : "", "65") ||
          !np_listing_card_field(NULL, s, &card_fields)) {
        diagnostic(error, size, "Line %d: invalid, duplicate or unknown HP-65 card field.", lineno);
        ok = false;
      }
      continue;
    }
    if (comment) {
      /* The Torsten Manz format names its model in a comment: ours and JRPN's say who produced
         the program for which calculator, the HP-15C Simulator's names itself. */
      if (!started && !tagged && !out->model[0] && manz_header_model(field, selected, out->model,
                                                                     sizeof out->model)) {
        manz = true;
        continue;
      }
      if (!started) np_program_translation_comment(out, field);
      if (!started && s[1] && (s[2] == ':' || s[2] == '0')) manz = true;
      continue;
    }
    if (nutem) {
      char *dash = s + strspn(s, "0123456789");
      if (dash > s && *dash == '-') *dash = '\t';
      if (!strcmp(trim(s), "000") || !strcmp(trim(s), "00")) continue;
    }
    if ((*s == '*' || *s == '|') && nutem) continue;
    if (*s == ';') continue;
    if (!out->model[0] && selected)
      snprintf(out->model, sizeof out->model, "%s", selected);
    char *open = strchr(s, '{'), *close = open ? strchr(open + 1, '}') : NULL;
    if (!started && open && close && !tagged) {
      if (!out->model[0]) strcpy(out->model, "15c");   /* Manz's own files; JRPN's header named its model */
      manz = true;
    }
    if (open && close && manz) {
      /* The simulator reads only the key codes. Its mnemonics are notes, and
         with a decimal comma a digit after the point is written ",1". */
      *open = ' ';
      *close = 0;
      for (char *p = open + 1; *p; p++)
        if (*p == ',') *p = '.';
      char *field_start = s + strspn(s, "0123456789");
      if (field_start == s + 3 && !strncmp(s, "000", 3) && !*trim(field_start)) continue;
    }
    if (!out->model[0]) {
      diagnostic(error, size, "Line %d: choose a calculator model or provide a model header.", lineno);
      ok = false;
      break;
    }
    if (!started) {
      list = catalog(out->model, &count);
      /* Their files are matched against their own spellings. */
      for (size_t i = 0; panamatik && i < count; i++) {
        char theirs[128];
        if (np_format_panamatik_name(out->model, list[i].name, theirs, sizeof theirs))
          np_listing_name(out->model, theirs, list[i].name, sizeof list[i].name);
      }
      if (!count) {
        diagnostic(error, size, "Line %d: no keyboard listing catalog for HP-%s.", lineno, out->model);
        ok = false;
        break;
      }
      started = true;
    }
    for (char *p = s; *p; p++)
      if ((*p == '#' || *p == ';') && p > s && isspace((unsigned char)p[-1]) &&
          (*p == ';' || isspace((unsigned char)p[1]))) {
        *p = 0;
        break;
      }
    int before = out->count;
    char aliased[96];
    const char *row = trim(s);
    if (panamatik && strlen(row) < sizeof aliased - 8)
      row = panamatik_alias(out->model, row, aliased, sizeof aliased);
    ok = step_row(out, list, count, (char *)row, lineno, model_header || nutem || manz, current_slot,
                  positions, &warnings, error, size);
    if (ok && out->count > before && out->step[before].program)
      current_slot = out->step[before].program;
  }
  if (ok && !out->model[0] && selected) snprintf(out->model, sizeof out->model, "%s", selected);
  if (ok && (!out->model[0] || (!draft && !out->count))) {
    diagnostic(error, size, "The listing has no %s.", out->model[0] ? "steps" : "model header");
    ok = false;
  }
  int limit = np_program_max_steps(out->model);
  if (ok && limit && out->count > limit) {
    diagnostic(error, size, "The listing has %d steps; HP-%s holds %d.", out->count, out->model, limit);
    ok = false;
  }
  bool unnumbered[4] = {0};
  for (int i = 0; ok && i < out->count; i++) {
    np_prog_step *step = &out->step[i];
    if (step->number < 0) unnumbered[step->program ? step->program - 'A' : 0] = true;
  }
  for (int i = 0; ok && i < out->count; i++) {
    np_prog_step *step = &out->step[i];
    if (unnumbered[step->program ? step->program - 'A' : 0] && absolute_target(out, step)) {
      diagnostic(error, size, "Line %d: %s can target an absolute step. Keep the original step numbers.",
                 step->line, step->mnemonic);
      ok = false;
    }
  }
  if (ok && warnings > 1) {
    size_t used = strlen(out->warning);
    snprintf(out->warning + used, sizeof out->warning - used, " %d more unrecognized mnemonic(s).", warnings - 1);
  }
  free(list);
  free(input);
  return ok;
}

/* An archived CARD block is decorative. Keep its literal content when its
   legend placement is unclassified, rather than assigning it to a key row. */
static bool archive_text(np_listing_text *out, const char *line) {
  static const struct { const char *key, *value; } entity[] = {
    {"&delta;", "δ"}, {"&alpha;", "α"}, {"&beta;", "β"}, {"&sigma;", "σ"},
    {"&lt;", "<"}, {"&gt;", ">"}, {"&amp;", "&"}, {"&nbsp;", " "}, {"<br>", " "},
  };
  static const char *const subscripts[] = {"₀", "₁", "₂", "₃", "₄", "₅", "₆", "₇", "₈", "₉"};
  while (*line) {
    if (!strncmp(line, "<sub>", 5) && isdigit((unsigned char)line[5]) &&
        !strncmp(line + 6, "</sub>", 6)) {
      if (!np_listing_append(out, "%s", subscripts[line[5] - '0'])) return false;
      line += 12;
      continue;
    }
    size_t n = 0, i = 0;
    for (; i < sizeof entity / sizeof *entity; i++) {
      n = strlen(entity[i].key);
      if (!strncmp(line, entity[i].key, n)) break;
    }
    if (i == sizeof entity / sizeof *entity) {
      if (!np_listing_append(out, "%c", *line++)) return false;
    } else {
      if (!np_listing_append(out, "%s", entity[i].value)) return false;
      line += n;
    }
  }
  return true;
}

static char *archive_line(char **source) {
  if (!*source) return NULL;
  char *line = *source;
  char *next = strchr(line, '\n');
  if (next) *next++ = 0;
  *source = next;
  return line;
}

static int archive_count(const char *text) {
  if (!text || !*text || strlen(text) > 5 || strspn(text, "0123456789") != strlen(text))
    return -1;
  return atoi(text);
}

bool np_listing_hp65_legacy_notes(const char *input, np_listing_text *out, char *warning, size_t size) {
  const char *start = np_listing_first_code(input);
  if (strncmp(start, "PROG", 4) || !isspace((unsigned char)start[4])) return true;
  char *copy = strdup(start), *rest = copy;
  if (!copy) return false;
  np_listing_text help = {0};
  bool card = false, complete = false, ok = true;
  for (char *line = archive_line(&rest); line && ok; line = archive_line(&rest)) {
    char *s = trim(line);
    if (!strcmp(s, "CARD NP-LABEL")) break;
    if (!strncmp(s, "CARD", 4) && (!s[4] || isspace((unsigned char)s[4]))) {
      if (card) {
        ok = false;
        break;
      }
      card = true;
      char *declared_count = trim(s + 4);
      if (!*declared_count && rest) declared_count = trim(archive_line(&rest));
      int count = archive_count(declared_count);
      ok = count >= 0 && (!out || np_listing_field(out, "card", "hp65"));
      for (int i = 0; ok && i < count; i++) {
        char *field = archive_line(&rest);
        if (!field || !strncmp(field, "HELP", 4) || !strcmp(field, "END")) {
          ok = false;
          break;
        }
        if (!out) continue;
        np_listing_text value = {0};
        bool title = !strncmp(field, "Title:", 6);
        ok = archive_text(&value, title ? trim(field + 6) : field);
        const char *decoded = value.s ? value.s : "";
        if (ok)
          ok = title ? np_listing_json_field(out, "card.title", decoded) :
                       np_listing_append(out, "# Legacy card legend %s\n", decoded);
        free(value.s);
      }
    } else if (!strncmp(s, "HELP", 4) && (!s[4] || isspace((unsigned char)s[4]))) {
      char *declared_count = trim(s + 4);
      if (!*declared_count && rest) declared_count = trim(archive_line(&rest));
      int declared = archive_count(declared_count);
      if (declared < 0) {
        ok = false;
        break;
      }
      int observed = 0;
      for (char *help_line = archive_line(&rest); help_line; help_line = archive_line(&rest)) {
        if (!strcmp(help_line, "END") && (!rest || !*trim(rest))) break;
        if (out && ((observed && !np_listing_append(&help, "\n")) || !archive_text(&help, help_line))) {
          ok = false;
          break;
        }
        observed++;
      }
      if (observed != declared)
        diagnostic(warning, size, "HP-65 HELP declares %d lines; retained all %d lines.", declared, observed);
      ok = ok && (!out || ((card || np_listing_field(out, "card", "hp65")) &&
                           np_listing_json_field(out, "card.help", help.s ? help.s : "")));
      complete = true;
      break;
    } else if (!strcmp(s, "END")) {
      complete = true;
      break;
    }
  }
  if (card && !complete && rest && *trim(rest)) ok = false;
  if (!ok) diagnostic(warning, size, "Malformed HP-65 CARD or HELP metadata.");
  free(help.s);
  free(copy);
  return ok;
}
