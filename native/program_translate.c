/* SPDX-License-Identifier: GPL-2.0-or-later */
#include "program_translate.h"
#include "program_mnemonic_catalog.h"
#include "hp65_card.h"
#include "module_info.h"
#include "hp41_display_table.h"
#include "user_registers.h"
#include "sha-256.h"
#include <ctype.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "program_commands_95c.inc"

enum {
  MAX_STORED = 3, MAX_NAME = 96,
  /* Per digit: STO, RCL, FIX, two dotted operands, four STO operators. */
  HP55_OPERAND_COMMANDS = 10 * 10,
  /* FIX, SCI and ENG each with DSP 0 through 9. */
  HP6797_OPERAND_COMMANDS = 3 * 10,
};

typedef struct {
  char name[MAX_NAME];
  np_prog_step steps[MAX_STORED];
  int count;
} command;

static bool is_hp55(const char *model) {
  return !strcmp(model, "55");
}

static const char *without_shift(const char *name) {
  return name[0] && name[1] == ' ' && strchr("fgh", name[0]) ? name + 2 : name;
}

static bool canonical(const char *name, char out[MAX_NAME]) {
  static const struct { const char *glyph, *ascii; } symbols[] = {
    {"÷", "/"}, {"×", "*"}, {"−", "-"}, {"√", "SQRT"},
    {"⇄", "<>"}, {"↔", "<>"}, {"≷", "<>"}, {"→", "->"}, {"←", "<-"},
    {"↑", "UP"}, {"↓", "DOWN"}, {"≠", "!="}, {"≤", "<="}, {"≥", ">="},
    {"Σ", "SIGMA"}, {"π", "PI"}, {"∆", "DELTA"}, {"Δ", "DELTA"},
    {"²", "^2"}, {"ˣ", "^X"}, {"⁻¹", "^-1"}, {"¹", "1"}, {"•", "."},
    {" ", ""}, {"°", ""}, {"x̄", "MEAN"}, {"x̂", "XHAT"}, {"ŷ", "YHAT"}, {"ŷ", "YHAT"},
    {"₀", "0"}, {"ⱼ", "J"},
  };
  static const struct { const char *from, *to; } aliases[] = {
    {"ENTERUP", "ENTER"}, {"ENTUP", "ENTER"}, {"ENT", "ENTER"}, {"SQRTX", "SQRT"},
    {"N!", "FACT"}, {"X!", "FACT"}, {"1/X", "INV"},
    {"DSE", "DSEI"}, {"ISG", "ISGI"},
    {"SIN-1", "SIN^-1"}, {"COS-1", "COS^-1"}, {"TAN-1", "TAN^-1"},
    {"INTG", "INT"}, {"INTGR", "INT"}, {"DELTADYS", "DELTADAYS"},
    {"RD", "RDOWN"}, {"RDN", "RDOWN"}, {"R^", "RUP"},
    {"X2", "X^2"},
    {"LSTX", "LASTX"},
    {"->RAD", "D->R"}, {"->DEG", "D<-R"}, {"R->D", "D<-R"},
    {"->H.MS", "H->H.MS"}, {"->HMS", "H->H.MS"},
    {"->H", "H<-H.MS"}, {"H.MS->H", "H<-H.MS"}, {"HMS->", "H<-H.MS"},
    {"->P", "R->P"}, {"->R", "R<-P"},
    {"SDEV", "STDDEV"}, {"S", "STDDEV"}, {"PAUSE", "PSE"},
    {"PRINTX", "PRTX"}, {"PRINTREG", "PRTREG"}, {"PRINTSTACK", "PRTSTK"},
    {"PRINTSIGMA", "PRTSIGMA"}, {"CLEARREG", "CLREG"}, {"CLEARSIGMA", "CLSIGMA"},
    {"HMS+", "H.MS+"}, {"HMS-", "H.MS-"}, {"FRC", "FRAC"}, {"CLRG", "CLREG"},
    {"GRAD", "GRD"}, {"%CH", "DELTA%"},
    {"CLRREG", "CLREG"}, {"CLEARSTACK", "CLSTK"},
  };
  const char *p = without_shift(name);
  const char *condition = !strncmp(p, "TEST ", 5) ? strchr(p, '(') : NULL;
  if (condition) p = condition + 1;
  size_t len = 0;
  for (; *p && (!condition || *p != ')');) {
    bool found = false;
    for (size_t i = 0; i < sizeof symbols / sizeof symbols[0]; i++) {
      size_t n = strlen(symbols[i].glyph);
      if (strncmp(p, symbols[i].glyph, n)) continue;
      size_t add = strlen(symbols[i].ascii);
      if (len + add >= MAX_NAME) return false;
      memcpy(out + len, symbols[i].ascii, add);
      len += add;
      p += n;
      found = true;
      break;
    }
    if (found) continue;
    if ((unsigned char)*p >= 128) return false;
    if (!isspace((unsigned char)*p)) {
      if (len + 1 >= MAX_NAME) return false;
      out[len++] = (char)toupper((unsigned char)*p);
    }
    p++;
  }
  if (condition && (*p != ')' || p[1])) return false;
  out[len] = 0;
  /* Printed conditions can omit the question mark while keeping the
     comparison operator and its X/Y or X/0 operands. */
  static const char *const conditions[] = {
    "X=0", "X!=0", "X<0", "X>0", "X<=0", "X>=0",
    "X=Y", "X!=Y", "X<Y", "X>Y", "X<=Y", "X>=Y",
  };
  for (size_t i = 0; i < sizeof conditions / sizeof conditions[0]; i++) {
    if (strcmp(out, conditions[i])) continue;
    out[len++] = '?';
    out[len] = 0;
    break;
  }
  for (size_t i = 0; i < sizeof aliases / sizeof aliases[0]; i++)
    if (!strcmp(out, aliases[i].from)) {
      strcpy(out, aliases[i].to);
      break;
    }
  return len != 0;
}

static bool jump_name(const char *model, const np_prog_step *step,
                      const char *label, char name[MAX_NAME]) {
  const char *p = without_shift(label);
  if (strncmp(p, "GTO ", 4) && strncmp(p, "GSB ", 4)) return false;
  const char *tokens[NP_PROG_MAX_CODES];
  for (int i = 0; i < step->count; i++) tokens[i] = step->code[i];
  int first, count;
  if (is_hp55(model) && step->count == 1 && step->code[0][0] == '-') {
    snprintf(name, MAX_NAME, "GTO@%d", atoi(step->code[0] + 1));
    return true;
  }
  if (!np_program_step_target(model, tokens, step->count, &first, &count)) return false;
  int address = 0;
  for (int i = first; i < first + count; i++) {
    for (const char *t = tokens[i]; *t; t++) {
      if (!isdigit((unsigned char)*t) || address > NP_PROG_MAX_STEPS) return false;
      address = address * 10 + *t - '0';
    }
  }
  snprintf(name, MAX_NAME, "%.3s@%d", p, address);
  return true;
}

static bool make_name(const char *model, const np_prog_step *step,
                      const char *label, char out[MAX_NAME]) {
  if (jump_name(model, step, label, out)) return true;
  const char *name = without_shift(label);
  bool classic = !strcmp(model, "67") || !strcmp(model, "97");
  bool financial = !strcmp(model, "12c") || !strcmp(model, "12c-improved") ||
                   !strcmp(model, "38e") || !strcmp(model, "38c");
  if (financial && (!strcmp(name, "STO i") || !strcmp(name, "RCL i"))) {
    snprintf(out, MAX_NAME, "%.3sINTEREST", name);
    return true;
  }
  if (financial && !strcmp(label, "f INT")) {
    strcpy(out, "SIMPLEINTEREST");
    return true;
  }
  if (!canonical(label, out)) return false;
  if (!strcmp(name, "STO i") || !strcmp(name, "RCL i")) {
    snprintf(out, MAX_NAME, "%.3s(I)", name);
  } else if (!strcmp(model, "67") && !strcmp(out, "SPACE")) {
    /* The same stored byte feeds paper on the 97 and has no printer
       effect on the 67. */
    strcpy(out, "SPACE:NO-PRINT");
  } else if (classic && (!strcmp(name, "DSZi") || !strcmp(name, "ISZi"))) {
    snprintf(out, MAX_NAME, "%.3s(I)", name);
  } else if (classic && strlen(name) == 5 && name[3] == ' ' &&
             name[4] >= 'a' && name[4] <= 'e' &&
             (!strncmp(name, "LBL", 3) || !strncmp(name, "GTO", 3) || !strncmp(name, "GSB", 3))) {
    /* These models have separate A–E and a–e labels. */
    out[3] = name[4];
  }
  return true;
}

static bool is_hp95c(const char *model) {
  return !strcmp(model, "95c");
}

static const size_t hp95c_count = sizeof hp95c_commands / sizeof hp95c_commands[0];

static np_prog_step hp95c_step(size_t index) {
  np_prog_step step = {.number = -1};
  const char *p = hp95c_commands[index].codes;
  while (*p && step.count < NP_PROG_MAX_CODES) {
    size_t len = strcspn(p, " ");
    if (len >= sizeof step.code[0]) return (np_prog_step){0};
    memcpy(step.code[step.count++], p, len);
    p += len;
    if (*p) p++;
  }
  return step;
}

bool np_hp95c_label(const np_prog_step *step, char label[72]) {
  for (size_t i = 0; i < hp95c_count; i++) {
    np_prog_step candidate = hp95c_step(i);
    if (candidate.count != step->count) continue;
    int token = 0;
    while (token < step->count && !strcmp(step->code[token], candidate.code[token])) token++;
    if (token == step->count) {
      snprintf(label, 72, "%s", hp95c_commands[i].name);
      return true;
    }
  }
  return false;
}

static bool picker_label(const char *model, const np_prog_step *step,
                         char label[72]) {
  np_progmem_step choice = {.count = step->count, .user = step->user};
  for (int t = 0; t < step->count; t++) strcpy(choice.code[t], step->code[t]);
  size_t index;
  if (!np_progmem_mnemonic_catalog_find(model, &choice, &index) ||
      !np_progmem_mnemonic_catalog_step(model, index, &choice)) return false;
  strcpy(label, choice.mnemonic);
  return true;
}

static bool convert_choice(const np_progmem_step *choice, np_prog_step *step) {
  *step = (np_prog_step){.count = choice->count, .user = choice->user, .number = -1};
  for (int i = 0; i < choice->count; i++) {
    if (strlen(choice->code[i]) >= sizeof step->code[i]) return false;
    strcpy(step->code[i], choice->code[i]);
  }
  return true;
}

static np_prog_step single(const char *code) {
  np_prog_step step = {.count = 1, .number = -1};
  snprintf(step.code[0], sizeof step.code[0], "%s", code);
  return step;
}

static int hp55_digit(const np_prog_step *step) {
  const char *code = step->code[0];
  if (step->count != 1) return -1;
  if (code[0] == '0' && code[1]) code++;
  return isdigit((unsigned char)code[0]) && !code[1] ? code[0] - '0' : -1;
}

static const char *hp55_arithmetic(const char *code) {
  static const char *const keys[] = {"61", "51", "71", "81"};
  static const char *const operators[] = {"+", "-", "*", "/"};
  for (size_t i = 0; i < sizeof keys / sizeof keys[0]; i++)
    if (!strcmp(code, keys[i])) return operators[i];
  return NULL;
}

/* The 55 stores shift, register, and format operands as separate steps. */
static bool hp55_group(const np_prog_step *steps, int left, int *used, char label[72]) {
  if (steps[0].count != 1) return false;
  const char *first = steps[0].code[0];
  const char *next = left > 1 && steps[1].count == 1 ? steps[1].code[0] : "";
  if (!strcmp(first, "31") || !strcmp(first, "32")) {
    if (!*next || !np_progmem_hp55_shift_label(next, first, label, 72)) return false;
    *used = 2;
    if (strcmp(label, "f SCI")) return true;
    int digit = left > 2 ? hp55_digit(&steps[2]) : -1;
    if (digit < 0) return false;
    snprintf(label, 72, "SCI %d", digit);
    *used = 3;
    return true;
  }
  const char *operation = !strcmp(first, "33") ? "STO" :
                          !strcmp(first, "34") ? "RCL" :
                          !strcmp(first, "24") ? "FIX" : NULL;
  if (!operation) return picker_label("55", steps, label);
  const char *math = !strcmp(operation, "STO") ? hp55_arithmetic(next) : NULL;
  int at = math ? 2 : 1;
  bool dotted = !math && strcmp(operation, "FIX") && left > at &&
                steps[at].count == 1 && !strcmp(steps[at].code[0], "83");
  if (dotted) at++;
  int digit = left > at ? hp55_digit(&steps[at]) : -1;
  if (digit < 0) return false;
  snprintf(label, 72, "%s %s%d", operation, math ? math : dotted ? "." : "", digit);
  *used = at + 1;
  return true;
}

static bool add_command(command *entries, size_t *count, const char *model,
                         const char *label, const np_prog_step *steps, int n) {
  command *entry = &entries[*count];
  if (!make_name(model, steps, label, entry->name)) return false;
  memcpy(entry->steps, steps, n * sizeof *steps);
  entry->count = n;
  (*count)++;
  return true;
}

static void hp55_choices(command *entries, size_t *count, const np_prog_step *step) {
  if (step->count != 1 || !strcmp(step->code[0], "31") || !strcmp(step->code[0], "32")) return;
  for (int shift = 31; shift <= 32; shift++) {
    char prefix[4], label[72];
    snprintf(prefix, sizeof prefix, "%d", shift);
    if (!np_progmem_hp55_shift_label(step->code[0], prefix, label, sizeof label)) continue;
    if (strstr(label, "GTO ") || !strcmp(label, "f SCI")) continue;
    np_prog_step steps[] = {single(prefix), *step};
    add_command(entries, count, "55", label, steps, 2);
  }
}

static void hp55_operands(command *entries, size_t *count) {
  static const char *const prefixes[] = {"33", "34", "24", "31"};
  static const char *const operations[] = {"STO", "RCL", "FIX", "SCI"};
  static const char *const math_codes[] = {"61", "51", "71", "81"};
  for (int digit = 0; digit < 10; digit++) {
    char token[4], label[72];
    snprintf(token, sizeof token, "0%d", digit);
    for (size_t i = 0; i < sizeof prefixes / sizeof prefixes[0]; i++) {
      np_prog_step steps[MAX_STORED] = {single(prefixes[i]), single(token)};
      int length = 2;
      if (!strcmp(operations[i], "SCI")) {
        steps[1] = single("24");
        steps[2] = single(token);
        length = 3;
      }
      snprintf(label, sizeof label, "%s %d", operations[i], digit);
      add_command(entries, count, "55", label, steps, length);
      if (i < 2) {                      /* STO .n and RCL .n */
        steps[1] = single("83");
        steps[2] = single(token);
        snprintf(label, sizeof label, "%s .%d", operations[i], digit);
        add_command(entries, count, "55", label, steps, 3);
      }
    }
    for (size_t i = 0; i < sizeof math_codes / sizeof math_codes[0]; i++) {
      const char *operator = hp55_arithmetic(math_codes[i]);
      np_prog_step steps[] = {single("33"), single(math_codes[i]), single(token)};
      snprintf(label, sizeof label, "STO %s %d", operator, digit);
      add_command(entries, count, "55", label, steps, 3);
    }
  }
}

static const command *find_command(const command *choices, size_t count, const char *name) {
  for (size_t i = 0; i < count; i++)
    if (!strcmp(name, choices[i].name)) return &choices[i];
  return NULL;
}

static bool is_hp6797(const char *model) {
  return model && (!strcmp(model, "67") || !strcmp(model, "97"));
}

/* The 67 and 97 store a display format as a digitless mode step (f FIX,
   g SCI, h ENG) with the decimal count in a following DSP step. Grouped,
   the two are the one command FIX n, SCI n or ENG n every other model
   stores in a single instruction. */
static const char *const hp6797_modes[] = {"FIX", "SCI", "ENG"};

static void hp6797_operands(command *entries, size_t *count) {
  for (size_t m = 0; m < sizeof hp6797_modes / sizeof hp6797_modes[0]; m++) {
    const command *mode = find_command(entries, *count, hp6797_modes[m]);
    if (!mode || mode->count != 1) continue;
    for (int digit = 0; digit < 10; digit++) {
      char name[8];
      snprintf(name, sizeof name, "DSP%d", digit);
      const command *dsp = find_command(entries, *count, name);
      if (!dsp || dsp->count != 1) continue;
      np_prog_step steps[MAX_STORED];
      memset(steps, 0, sizeof steps);
      steps[0] = mode->steps[0];
      steps[1] = dsp->steps[0];
      char label[72];
      snprintf(label, sizeof label, "f %s %d", hp6797_modes[m], digit);
      add_command(entries, count, "67", label, steps, 2);
    }
  }
}

static bool hp6797_group(const char *model, const np_prog_step *steps, int left,
                         int *used, char label[72]) {
  if (!is_hp6797(model) || left < 2) return false;
  char first[72], second[72], name[MAX_NAME], next[MAX_NAME];
  if (!picker_label(model, &steps[0], first) ||
      !make_name(model, &steps[0], first, name)) return false;
  size_t m = 0;
  while (m < sizeof hp6797_modes / sizeof hp6797_modes[0] &&
         strcmp(name, hp6797_modes[m])) m++;
  if (m == sizeof hp6797_modes / sizeof hp6797_modes[0]) return false;
  if (!picker_label(model, &steps[1], second) ||
      !make_name(model, &steps[1], second, next) ||
      strncmp(next, "DSP", 3) || !isdigit((unsigned char)next[3]) || next[4])
    return false;
  snprintf(label, 72, "f %s %c", hp6797_modes[m], next[3]);
  *used = 2;
  return true;
}

/* Branch encoding is selected after all translated positions are known. */
static const command *command_width(const command *choices, size_t count, const char *name) {
  if (strlen(name) < 4 || name[3] != '@') return find_command(choices, count, name);
  char probe[6];
  snprintf(probe, sizeof probe, "%.4s1", name);
  return find_command(choices, count, probe);
}

static void report_missing(np_prog_report *r, const char *label, int step) {
  const char *prefix = "Target calculator does not provide ";
  if (r->first_bad_step >= 0) prefix = "; ";
  else r->first_bad_step = step;
  size_t offset = strlen(r->message);
  if (offset + strlen(label) + 36 < sizeof r->message)
    snprintf(r->message + offset, sizeof r->message - offset,
             "%s%s (step %d)", prefix, label, step + 1);
}

static bool is_hp65(const char *model) {
  return !strcmp(model, "65");
}

static const struct {
  const char *name, *prefix, *key;
} hp65_functions[] = {
  /* HP-65 Owner's Handbook (00065-90200), functions and programming.
     These prefixes are separate stored steps. */
  {"X<>Y", "35", "07"}, {"OCTALTODECIMAL", "32", "00"}, {"DECIMALTOOCTAL", "31", "00"},
  {"R->P", "31", "01"}, {"R<-P", "32", "01"},
  {"H.MS+", "31", "02"}, {"H.MS-", "32", "02"},
  {"H->H.MS", "31", "03"}, {"H<-H.MS", "32", "03"},
  {"SIN", "31", "04"}, {"SIN^-1", "32", "04"},
  {"COS", "31", "05"}, {"COS^-1", "32", "05"},
  {"TAN", "31", "06"}, {"TAN^-1", "32", "06"},
  {"LN", "31", "07"}, {"E^X", "32", "07"},
  {"LOG", "31", "08"}, {"10^X", "32", "08"},
  {"SQRT", "31", "09"}, {"X^2", "32", "09"},
  {"INT", "31", "83"}, {"FRAC", "32", "83"},
  {"CLSTK", "31", "42"}, {"CLREG", "31", "43"},
  {"SF1", "31", "51"}, {"CF1", "32", "51"},
  {"SF2", "31", "71"}, {"CF2", "32", "71"},
  {"PI", "35", "02"}, {"FACT", "35", "03"}, {"INV", "35", "04"},
  {"Y^X", "35", "05"}, {"ABS", "35", "06"},
  {"DEG", "35", "41"}, {"RAD", "35", "42"}, {"GRD", "35", "43"},
  /* The 65 skips two stored words. One logical command can occupy a
     different number of words, so keep these distinct in the matrix. */
  {"FS?1:SKIP2", "31", "61"}, {"FC?1:SKIP2", "32", "61"},
  {"FS?2:SKIP2", "31", "81"}, {"FC?2:SKIP2", "32", "81"},
  {"DSZ:SKIP2", "35", "83"},
};

static void hp65_commands(command *entries, size_t *count) {
  for (unsigned i = 0; i < NP_HP65_CODE_COUNT; i++) {
    const char *code = np_hp65_card_keycode(i);
    if (!code) continue;
    np_prog_step step = {.number = -1};
    step.count = sscanf(code, "%3s %3s", step.code[0], step.code[1]);
    char shown[72];
    const char *tokens[] = {step.code[0], step.code[1]};
    if (!np_progmem_mnemonic("65", tokens, step.count, shown, sizeof shown)) continue;
    const char *label = shown;
    if (step.count == 1 && (!strcmp(step.code[0], "21") || !strcmp(step.code[0], "22") ||
        !strcmp(step.code[0], "23") || !strcmp(step.code[0], "31") ||
        !strcmp(step.code[0], "32") || !strcmp(step.code[0], "33") ||
        !strcmp(step.code[0], "34") || !strcmp(step.code[0], "35")))
      continue;
    char call[5] = "GSBA";
    if (label[0] >= 'A' && label[0] <= 'E' && !label[1]) {
      call[3] = label[0];
      label = call;
    } else if (!strcmp(step.code[0], "71")) label = "*";
    else if (!strcmp(label, "g X≠Y")) label = "X!=Y?:SKIP2";
    else if (!strcmp(label, "g X≤Y")) label = "X<=Y?:SKIP2";
    else if (!strcmp(label, "g X=Y")) label = "X=Y?:SKIP2";
    else if (!strcmp(label, "g X>Y")) label = "X>Y?:SKIP2";
    add_command(entries, count, "65", label, &step, 1);
  }
  for (size_t i = 0; i < sizeof hp65_functions / sizeof hp65_functions[0]; i++) {
    np_prog_step steps[] = {single(hp65_functions[i].prefix), single(hp65_functions[i].key)};
    add_command(entries, count, "65", hp65_functions[i].name, steps, 2);
  }
  for (int i = 0; i < 15; i++) {
    char code[3], name[5];
    snprintf(code, sizeof code, "%02d", i < 10 ? i : i + 1);
    const char letter = i < 10 ? '0' + i : 'A' + i - 10;
    np_prog_step steps[] = {single("23"), single(code)};
    snprintf(name, sizeof name, "LBL%c", letter);
    add_command(entries, count, "65", name, steps, 2);
    steps[0] = single("22");
    snprintf(name, sizeof name, "GTO%c", letter);
    add_command(entries, count, "65", name, steps, 2);
    if (i >= 10) continue;
    steps[0] = single("21");
    snprintf(name, sizeof name, "SCI%d", i);
    add_command(entries, count, "65", name, steps, 2);
    np_prog_step fixed[] = {steps[0], single("83"), steps[1]};
    snprintf(name, sizeof name, "FIX%d", i);
    add_command(entries, count, "65", name, fixed, 3);
  }
  const char *const math[] = {"61", "51", "71", "81"};
  for (int i = 1; i <= 9; i++) {
    char code[3], name[8];
    snprintf(code, sizeof code, "%02d", i);
    if (i == 9) {
      np_prog_step steps[] = {single("33"), single(code)};
      add_command(entries, count, "65", "STO9", steps, 2);
      steps[0] = single("34");
      add_command(entries, count, "65", "RCL9", steps, 2);
    }
    for (size_t m = 0; m < sizeof math / sizeof math[0]; m++) {
      np_prog_step steps[] = {single("33"), single(math[m]), single(code)};
      snprintf(name, sizeof name, "STO%c%d", "+-*/"[m], i);
      add_command(entries, count, "65", name, steps, 3);
    }
  }
}

static const command *hp65_decode(const command *choices, size_t count,
                                   const np_prog_step *steps, int left) {
  const command *best = NULL;
  for (size_t i = 0; i < count; i++) {
    const command *entry = &choices[i];
    if (entry->count > left || (best && entry->count <= best->count)) continue;
    int n = 0;
    while (n < entry->count && steps[n].count == entry->steps[n].count && !steps[n].user) {
      int k = 0;
      while (k < steps[n].count && !strcmp(steps[n].code[k], entry->steps[n].code[k])) k++;
      if (k != steps[n].count) break;
      n++;
    }
    if (n == entry->count) best = entry;
  }
  return best;
}

/* Build all complete commands the Program Library can emit on this
   model. The exported cross-reference walks these same entries. */
static bool build_catalog(const char *target, command **out, size_t *out_count) {
  bool to55 = is_hp55(target), to95 = is_hp95c(target), to65 = is_hp65(target);
  size_t target_count = to65 ? NP_HP65_CODE_COUNT : to95 ? hp95c_count :
                        np_progmem_mnemonic_catalog_count(target);
  if (!target_count) return false;
  command *choices = calloc(target_count * (to55 ? 3 : 1) +
                            (to55 ? HP55_OPERAND_COMMANDS : 0) +
                            (is_hp6797(target) ? HP6797_OPERAND_COMMANDS : 0) +
                            (to65 ? sizeof hp65_functions / sizeof hp65_functions[0] + 30 + 20 + 38 : 0),
                            sizeof *choices);
  if (!choices) return false;
  size_t count = 0;
  if (to65) {
    hp65_commands(choices, &count);
    *out = choices;
    *out_count = count;
    return true;
  }
  for (size_t i = 0; i < target_count; i++) {
    np_progmem_step choice;
    np_prog_step step;
    const char *label;
    if (to95) {
      step = hp95c_step(i);
      if (!step.count) continue;
      label = hp95c_commands[i].name;
    } else {
      if (!np_progmem_mnemonic_catalog_step(target, i, &choice) ||
          !convert_choice(&choice, &step)) continue;
      if (to55) hp55_choices(choices, &count, &step);
      label = choice.mnemonic;
    }
    /* A 55 prefix key alone (f, g, FIX, STO, RCL) is never a complete
       stored command: its operand is the following step. Offering it as
       one would write a dangling prefix into the 55's memory. */
    bool dangling_55_prefix = to55 && step.count == 1 &&
      (!strcmp(step.code[0], "31") || !strcmp(step.code[0], "32") ||
       !strcmp(step.code[0], "24") || !strcmp(step.code[0], "33") ||
       !strcmp(step.code[0], "34"));
    if (!dangling_55_prefix) add_command(choices, &count, target, label, &step, 1);
  }
  if (to55) hp55_operands(choices, &count);
  if (is_hp6797(target)) hp6797_operands(choices, &count);
  *out = choices;
  *out_count = count;
  return true;
}

bool np_program_visit_commands(const char *model, np_program_command_visitor visit, void *context) {
  command *choices = NULL;
  size_t count = 0;
  if (!build_catalog(model, &choices, &count)) return false;
  bool ok = true;
  for (size_t i = 0; i < count && ok; i++)
    ok = visit(choices[i].name, choices[i].steps, choices[i].count, context);
  free(choices);
  return ok;
}

static int label_index(const char *operand);
static const command *step_label(const command *choices, size_t count,
                                 unsigned *next, unsigned *reserved);

/* HP-25 absolute branches can use fresh labels on the HP-34C.
   The source cannot declare labels, and the target library load clears
   program memory before installing them. */
static const command *hp25_label_branch(const command *choices, size_t count,
                                        int address, int listed,
                                        const command **labels, unsigned *next, unsigned *reserved) {
  if (address == 0 || address > listed) {
    /* Cleared HP-25 program memory contains GTO 00. A top-level HP-34C
       RTN stops and returns to step 000, including on the next R/S. */
    return find_command(choices, count, "RTN");
  }
  char name[8];
  if (!labels[address - 1]) {
    labels[address - 1] = step_label(choices, count, next, reserved);
    if (!labels[address - 1]) return NULL;
  }
  snprintf(name, sizeof name, "GTO%s", labels[address - 1]->name + 3);
  return find_command(choices, count, name);
}

static const command *step_label(const command *choices, size_t count,
                                 unsigned *next, unsigned *reserved) {
  static const char *const operands[] = {
    "0", "1", "2", "3", "4", "5", "6", "7", "8", "9",
    "A", "B", "C", "D", "E", "a", "b", "c", "d", "e",
    ".0", ".1", ".2", ".3", ".4", ".5", ".6", ".7", ".8", ".9",
  };
  while (*next < sizeof operands / sizeof operands[0]) {
    const char *operand = operands[(*next)++];
    unsigned bit = 1u << label_index(operand);
    if (*reserved & bit) continue;
    char name[8];
    snprintf(name, sizeof name, "LBL%s", operand);
    const command *entry = find_command(choices, count, name);
    snprintf(name, sizeof name, "GTO%s", operand);
    if (entry && find_command(choices, count, name)) {
      *reserved |= bit;
      return entry;
    }
  }
  return NULL;
}

static const command *label_jump(const command *choices, size_t count,
                                 const char *verb, const command *label) {
  char name[MAX_NAME];
  snprintf(name, sizeof name, "%.3s%s", verb, label->name + 3);
  return find_command(choices, count, name);
}

static const command *opposite_test(const command *choices, size_t count, const char *name) {
  static const char *const comparisons[] = {"=", "!=", "<", ">=", ">", "<="};
  for (size_t i = 0; i < sizeof comparisons / sizeof comparisons[0]; i++) {
    size_t length = strlen(comparisons[i]);
    const char *operand = name + 1 + length;
    if (*name != 'X' || strncmp(name + 1, comparisons[i], length) ||
        (*operand != '0' && *operand != 'Y') || strcmp(operand + 1, "?")) continue;
    char opposite[8];
    snprintf(opposite, sizeof opposite, "X%s%c?", comparisons[i ^ 1], *operand);
    return find_command(choices, count, opposite);
  }
  return NULL;
}

/* Phase-one printer loads use the same source decoder as the command
   catalog. Keep the accepted subset to single-program instructions that
   use primary registers and numeric local labels. */
static bool hp41_print_name(const np_program *p, int i, char name[MAX_NAME],
                            char label[72], int *used) {
  const np_prog_step *step = &p->step[i];
  bool known = is_hp95c(p->model) ? np_hp95c_label(step, label) :
               hp6797_group(p->model, step, p->count - i, used, label) ||
               picker_label(p->model, step, label);
  return known && make_name(p->model, step, label, name);
}

static int hp41_print_instruction(const char *name, bool number, uint8_t code[3]) {
  /* HP-41 byte codes from the ROM-derived tools/hp41_opcodes.tsv.
     The coordinate conversion names follow the direction of the data. */
  static const struct { const char *name; uint8_t byte; } simple[] = {
    {"+", 0x40}, {"-", 0x41}, {"*", 0x42}, {"/", 0x43},
    {"X<Y?", 0x44}, {"X>Y?", 0x45}, {"X<=Y?", 0x46},
    {"X!=0?", 0x63}, {"X>0?", 0x64}, {"X<0?", 0x66}, {"X=0?", 0x67},
    {"X=Y?", 0x78}, {"X!=Y?", 0x79}, {"X<=0?", 0x7b},
    {"H.MS+", 0x49}, {"H.MS-", 0x4a}, {"%", 0x4c}, {"DELTA%", 0x4d},
    {"R<-P", 0x4e}, {"R->P", 0x4f}, {"LN", 0x50}, {"X^2", 0x51},
    {"SQRT", 0x52}, {"Y^X", 0x53}, {"CHS", 0x54}, {"E^X", 0x55},
    {"LOG", 0x56}, {"10^X", 0x57}, {"SIN", 0x59}, {"COS", 0x5a}, {"TAN", 0x5b},
    {"SIN^-1", 0x5c}, {"COS^-1", 0x5d}, {"TAN^-1", 0x5e}, {"INV", 0x60},
    {"ABS", 0x61}, {"FACT", 0x62}, {"INT", 0x68}, {"FRAC", 0x69},
    {"D->R", 0x6a}, {"D<-R", 0x6b}, {"H->H.MS", 0x6c}, {"H<-H.MS", 0x6d},
    {"RND", 0x6e}, {"X<>Y", 0x71}, {"PI", 0x72}, {"RUP", 0x74}, {"RDOWN", 0x75},
    {"LASTX", 0x76}, {"CLX", 0x77}, {"DEG", 0x80}, {"RAD", 0x81}, {"GRD", 0x82},
    {"ENTER", 0x83}, {"R/S", 0x84}, {"RTN", 0x85}, {"PSE", 0x89},
  };
  if (!strcmp(name, "PRTX")) {
    code[0] = 0xa7;
    code[1] = 0x54;                 /* PRX, XROM 29,20 */
    return 2;
  }
  if (name[0] && !name[1] && (isdigit((unsigned char)name[0]) || name[0] == '.')) {
    code[0] = name[0] == '.' ? 0x1a : 0x10 + name[0] - '0';
    return 1;
  }
  if (number && (!strcmp(name, "CHS") || !strcmp(name, "EEX"))) {
    code[0] = !strcmp(name, "CHS") ? 0x1c : 0x1b;
    return 1;
  }
  size_t len = strlen(name);
  if (len >= 4 && isdigit((unsigned char)name[len - 1])) {
    static const struct {
      const char *name;
      uint8_t opcode;
      int size;
    } operands[] = {
      {"RCL", 0x20, 1}, {"STO", 0x30, 1}, {"LBL", 0x01, 1},
      {"GTO", 0xb1, 2}, {"GSB", 0xe0, 3},
      {"STO+", 0x92, 2}, {"STO-", 0x93, 2}, {"STO*", 0x94, 2}, {"STO/", 0x95, 2},
      {"FIX", 0x9c, 2}, {"SCI", 0x9d, 2}, {"ENG", 0x9e, 2},
    };
    unsigned digit = name[len - 1] - '0';
    for (size_t i = 0; i < sizeof operands / sizeof operands[0]; i++) {
      if (strlen(operands[i].name) != len - 1 || strncmp(name, operands[i].name, len - 1))
        continue;
      code[0] = operands[i].opcode;
      code[1] = code[2] = 0;
      if (operands[i].size == 1 || code[0] == 0xb1)
        code[0] += digit;
      else
        code[operands[i].size - 1] = digit;
      return operands[i].size;
    }
  }
  for (size_t i = 0; i < sizeof simple / sizeof simple[0]; i++) {
    if (strcmp(name, simple[i].name)) continue;
    code[0] = simple[i].byte;
    return 1;
  }
  return 0;
}

size_t np_program_translate_hp41_print(const np_program *p, np_app *a,
                                      uint8_t out[NP_HP41_PRINT_BYTES], int *registers,
                                      np_prog_report *r) {
  if (!np_program_check_translation(p, "41cx", r)) return 0;
  if (strcmp(p->model, "19c") && strcmp(p->model, "95c") && strcmp(p->model, "97"))
    return 0;
  int print_step = -1;
  for (int i = 0, used = 1; i < p->count; i += used) {
    char name[MAX_NAME], label[72];
    used = 1;
    if (hp41_print_name(p, i, name, label, &used) && !strcmp(name, "PRTX")) {
      print_step = i;
      break;
    }
  }
  if (print_step < 0) return 0;

  r->status = NP_PROG_MODEL_MISMATCH;
  if (!np_module_xrom_named(a, 29, 20, "PRX")) {
    r->first_bad_step = print_step;
    snprintf(r->message, sizeof r->message,
             "PRTX (step %d) needs PRX. Install an HP 82143A Printer, 82160A HP-IL "
             "Module with its printer ROM, or 82242A Infrared Printer Module.",
             print_step + 1);
    return 0;
  }
  size_t len = 0;
  bool number = false, test = false, guarded_number = false;
  unsigned labels = 0;
  int references[10] = {0};
  int required = 0;
  for (int i = 0, used = 1; i < p->count; i += used) {
    char name[MAX_NAME], label[72] = "";
    uint8_t code[3];
    used = 1;
    bool known = hp41_print_name(p, i, name, label, &used);
    int n = known ? hp41_print_instruction(name, number, code) : 0;
    if (!n || p->step[i].user || p->step[i].program != p->step[0].program) {
      r->first_bad_step = i;
      snprintf(r->message, sizeof r->message,
               "HP-41 printer translation cannot convert %s (step %d).",
               *label ? label : p->step[i].code[0], i + 1);
      return 0;
    }
    int reg = -1;
    if (code[0] >= 0x20 && code[0] <= 0x3f) reg = code[0] & 0x0f;
    else if (code[0] >= 0x92 && code[0] <= 0x95) reg = code[1];
    if (reg >= required) required = reg + 1;
    bool digit_entry = code[0] >= 0x10 && code[0] <= 0x1c;
    if ((guarded_number && digit_entry) || (test && used > 1)) {
      r->first_bad_step = i;
      snprintf(r->message, sizeof r->message,
               "HP-41 would skip more than one source step at step %d.", i + 1);
      return 0;
    }
    guarded_number = test && digit_entry;
    test = strchr(name, '?') != NULL;
    number = digit_entry;
    if (code[0] >= 1 && code[0] <= 10)
      labels |= 1u << (code[0] - 1);
    if (code[0] >= 0xb1 && code[0] <= 0xba)
      references[code[0] - 0xb1] = i + 1;
    else if (code[0] == 0xe0)
      references[code[2]] = i + 1;
    memcpy(out + len, code, (size_t)n);
    len += (size_t)n;
  }
  for (int label = 0; label < 10; label++) {
    int step = references[label];
    if (!step || (labels & (1u << label))) continue;
    r->first_bad_step = step - 1;
    snprintf(r->message, sizeof r->message, "Step %d refers to missing local label %d.", step, label);
    return 0;
  }
  if (test) {
    r->first_bad_step = p->count - 1;
    snprintf(r->message, sizeof r->message, "A conditional at the last step would skip the HP-41 END.");
    return 0;
  }
  out[len++] = 0xc0;
  out[len++] = 0x00;
  out[len++] = 0x0d;
  *registers = required;
  return len;
}

#include "program_translate_hp65.inc"

enum {
  LETTER_REGISTERS = 20, INDEX_REGISTER = 25, SECONDARY_REGISTERS = 26,
  DATA_REGISTERS = 36, STAT_SUMS = 6
};

typedef struct {
  const char *model;
  int sum[STAT_SUMS]; /* count, x, x², y, y², xy; -1 means absent or internal */
  int registers;
} statistic_registers;

static const statistic_registers *statistics_for(const char *model) {
  static const statistic_registers models[] = {
    {"25", {3, 7, 6, 4, -1, 5}, 8}, {"25c", {3, 7, 6, 4, -1, 5}, 8},
    {"33e", {2, 3, 4, 5, 6, 7}, 8}, {"33c", {2, 3, 4, 5, 6, 7}, 8},
    {"19c", {10, 11, 12, 13, 14, 15}, 16}, {"29c", {10, 11, 12, 13, 14, 15}, 16},
    {"55", {10, 11, 12, 13, 14, 15}, 20}, {"95c", {10, 11, 12, 13, 14, 15}, 16},
    {"10c", {0, 1, 2, 3, 4, 5}, 10}, {"11c", {0, 1, 2, 3, 4, 5}, 20},
    {"34c", {0, 1, 2, 3, 4, 5}, 20},
    {"12c", {1, 2, 3, 4, 5, 6}, 20}, {"38c", {1, 2, 3, 4, 5, 6}, 20},
    {"38e", {1, 2, 3, 4, 5, 6}, 20},
    {"15c", {2, 3, 4, 5, 6, 7}, 20}, {"15c-192", {2, 3, 4, 5, 6, 7}, 20},
    {"67", {35, 30, 31, 32, 33, 34}, DATA_REGISTERS},
    {"97", {35, 30, 31, 32, 33, 34}, DATA_REGISTERS},
  };
  for (size_t i = 0; i < sizeof models / sizeof models[0]; i++)
    if (!strcmp(model, models[i].model)) return &models[i];
  return NULL;
}

/* Register operands in the command catalog. The Topcat secondary bank
   has no direct operands, so we give it separate indices for allocation. */
static int numbered_operand(const char *name, size_t *prefix) {
  if (strncmp(name, "RCL", 3) && strncmp(name, "STO", 3) && strncmp(name, "X<>", 3))
    return -1;
  const char *operand = name + 3;
  if (*operand && strchr("+-*/", *operand)) operand++;
  *prefix = (size_t)(operand - name);
  if (*operand && !operand[1]) {
    if (*operand >= 'A' && *operand <= 'E') return LETTER_REGISTERS + *operand - 'A';
    if (*operand == 'I') return INDEX_REGISTER;
  }
  int bank = 0;
  if (*operand == '.') { bank = 10; operand++; }
  return isdigit((unsigned char)*operand) && !operand[1] ? bank + *operand - '0' : -1;
}

static void direct_command(char out[MAX_NAME], const char *name, size_t prefix, int reg) {
  if (reg >= SECONDARY_REGISTERS) reg -= SECONDARY_REGISTERS;
  if (reg >= LETTER_REGISTERS)
    snprintf(out, MAX_NAME, "%.*s%c", (int)prefix, name,
             reg == INDEX_REGISTER ? 'I' : 'A' + reg - LETTER_REGISTERS);
  else
    snprintf(out, MAX_NAME, "%.*s%s%d", (int)prefix, name, reg >= 10 ? "." : "", reg % 10);
}

typedef struct {
  unsigned access[DATA_REGISTERS];
  uint64_t written, read_before_write;
  bool statistics;
  bool indirect;
  bool indirect_branch;
  bool selector_arithmetic;
  bool stored_call;
  bool clears_registers;
  bool swaps_banks;
  bool branched;
  bool implicit_counter;
  bool index_counter;
  bool counter_clear_pending;
  bool counter_clear_observable;
} register_use;

static const char *const direct_ops[] = {"STO", "RCL", "STO+", "STO-", "STO*", "STO/",
                                       "RCL+", "RCL-", "RCL*", "RCL/", "X<>"};

static bool indirect_store_arithmetic(const char *name);
static bool counter_uses_r0(const char *model);

static bool inspect_registers(const char *name, const np_prog_step *step, int width, void *context) {
  (void)step;
  (void)width;
  register_use *use = context;
  if (!name) {
    use->counter_clear_observable |= use->counter_clear_pending;
    return true;
  }
  use->statistics |= !strncmp(name, "SIGMA", 5) || !strcmp(name, "CLSIGMA") ||
                     !strcmp(name, "STDDEV") || !strcmp(name, "MEAN") ||
                     !strcmp(name, "WEIGHTEDMEAN") || !strcmp(name, "L.R.") ||
                     !strncmp(name, "XHAT", 4) || !strncmp(name, "YHAT", 4) ||
                     !strcmp(name, "RCLSIGMA+") || !strcmp(name, "PRTSIGMA");
  use->indirect |= strstr(name, "(I)") != NULL;
  use->selector_arithmetic |= indirect_store_arithmetic(name);
  use->indirect_branch |= !strcmp(name, "GSBI") || !strcmp(name, "GTOI");
  use->stored_call |= !strncmp(name, "GSB", 3);
  use->swaps_banks |= !strcmp(name, "P<>S");
  use->branched |= ((!strncmp(name, "GTO", 3) && strcmp(name, "GTO@0")) ||
                    !strncmp(name, "GSB", 3) || strchr(name, '?') ||
                    !strcmp(name, "ISZ") || !strcmp(name, "DSZ"));
  use->implicit_counter |= !strcmp(name, "ISZ") || !strcmp(name, "DSZ");
  if (!strcmp(name, "DSZ:SKIP2")) {
    use->access[8] |= 3u;
    if (!(use->written & (UINT64_C(1) << 8))) use->read_before_write |= UINT64_C(1) << 8;
  }
  use->index_counter |= !strcmp(name, "ISZI") || !strcmp(name, "DSZI") ||
                        !strcmp(name, "ISGI") || !strcmp(name, "DSEI");
  size_t prefix;
  int reg = numbered_operand(name, &prefix);
  if (!strcmp(name, "CLREG")) {
    use->clears_registers = true;
    use->counter_clear_pending = true;
  } else if (!strcmp(name, "STO0")) {
    use->counter_clear_pending = false;
  } else if (use->counter_clear_pending &&
             (reg == 0 || strchr(name, '?') || !strncmp(name, "GTO", 3) ||
              !strncmp(name, "GSB", 3) || !strncmp(name, "LBL", 3) ||
              !strcmp(name, "RTN") || !strcmp(name, "R/S") ||
              !strcmp(name, "ISZ") || !strcmp(name, "DSZ"))) {
    use->counter_clear_observable = true;
  }
  if (reg >= 0) {
    uint64_t bit = UINT64_C(1) << reg;
    if (!strncmp(name, "STO", 3) && prefix == 3) use->written |= bit;
    else if (!(use->written & bit)) use->read_before_write |= bit;
    for (size_t i = 0; i < sizeof direct_ops / sizeof direct_ops[0]; i++)
      if (strlen(direct_ops[i]) == prefix && !strncmp(name, direct_ops[i], prefix))
        use->access[reg] |= 1u << i;
  }
  return true;
}

static bool can_address(const command *choices, size_t count, unsigned access, int reg) {
  for (size_t i = 0; i < sizeof direct_ops / sizeof direct_ops[0]; i++) {
    if (!(access & (1u << i))) continue;
    char name[MAX_NAME];
    direct_command(name, direct_ops[i], strlen(direct_ops[i]), reg);
    if (!command_width(choices, count, name)) return false;
  }
  return true;
}

bool np_program_has_shared_registers(const char *model) {
  return !strcmp(model, "34c") || !strcmp(model, "10c") || !strcmp(model, "11c") ||
         !strcmp(model, "12c") || !strncmp(model, "15c", 3) || !strncmp(model, "16c", 3);
}

typedef struct {
  const np_register_place *places;
  size_t count;
  const statistic_registers *statistics;
  const np_program *program;
  np_prog_report *report;
  unsigned program_start;
  int floating_registers;
  int numbered_registers;
} register_capacity;

/* These ROMs give program memory a register at a time, seven steps per
   register. The 34C skips the separate I register in the numbered bank. */
static int translated_numbered_registers(const char *model, int steps) {
  int blocks = (steps + 6) / 7;
  if (!strcmp(model, "10c")) return 10 - (steps - 3) / 7;
  if (!strcmp(model, "12c") || !strcmp(model, "38c") || !strcmp(model, "38e"))
    return 20 - (steps - 2) / 7;
  if (!strcmp(model, "11c")) return blocks <= 9 ? 20 : 29 - blocks;
  if (!strcmp(model, "34c")) return blocks <= 10 ? 20 : 30 - blocks;
  return -1;
}

static bool have_register(register_capacity *capacity, const char *operand,
                          const np_prog_step *step) {
  char label[8];
  snprintf(label, sizeof label, "R%.2s", operand);
  if (capacity->numbered_registers >= 0) {
    bool dotted = *operand == '.';
    const char *digit = operand + dotted;
    if (isdigit((unsigned char)*digit) && !digit[1]) {
      int needed = *digit - '0' + (dotted ? 10 : 0) + 1;
      if (needed <= capacity->numbered_registers) return true;
      capacity->report->status = NP_PROG_TOO_LONG;
      capacity->report->first_bad_step = (int)(step - capacity->program->step);
      snprintf(capacity->report->message, sizeof capacity->report->message,
               "The %d-step listing needs %d registers to reach %s at step %d. The target has %d available.",
               capacity->program->count, needed, label, capacity->report->first_bad_step + 1,
               capacity->numbered_registers);
      return false;
    }
  } else if (capacity->floating_registers >= 0) {
    bool dotted = *operand == '.';
    const char *digit = operand + dotted;
    if (isxdigit((unsigned char)*digit) && !digit[1]) {
      int address = (int)strtol(digit, NULL, 16) + (dotted ? 16 : 0);
      if (address < capacity->floating_registers) return true;
      if (!capacity->places) {
        capacity->report->status = NP_PROG_TOO_LONG;
        capacity->report->first_bad_step = (int)(step - capacity->program->step);
        snprintf(capacity->report->message, sizeof capacity->report->message,
                 "The listing needs %d registers in floating-point mode to reach %s. The target has %d available.",
                 address + 1, label, capacity->floating_registers);
        return false;
      }
    }
  } else {
    for (size_t i = 0; i < capacity->count; i++) {
      const np_register_place *place = &capacity->places[i];
      if (place->kind != 'R' || !place->segments || strcmp(place->label, label)) continue;
      if (!capacity->program_start || place->segment[0].address < capacity->program_start)
        return true;
    }
  }
  capacity->report->status = NP_PROG_TOO_LONG;
  capacity->report->first_bad_step = (int)(step - capacity->program->step);
  snprintf(capacity->report->message, sizeof capacity->report->message,
           "The loaded program would leave no room for register %s, used at step %d.",
           label, capacity->report->first_bad_step + 1);
  return false;
}

static bool check_register(const char *name, const np_prog_step *step, int width, void *context) {
  (void)width;
  if (!name) return true;
  register_capacity *capacity = context;
  size_t prefix;
  int reg = numbered_operand(name, &prefix);
  if (reg >= 0 && reg < LETTER_REGISTERS)
    return have_register(capacity, name + prefix, step);
  if (capacity->program->indirect_index_max && strstr(name, "(I)")) {
    unsigned limit = capacity->program->indirect_index_max;
    for (unsigned index = 1; index <= limit; index++) {
      char operand[] = {(char)('0' + index), 0};
      if (!have_register(capacity, operand, step)) return false;
    }
  }
  if (!strncmp(capacity->program->model, "16c", 3) &&
      (!strncmp(name, "STO", 3) || !strncmp(name, "RCL", 3) || !strncmp(name, "X<>", 3))) {
    const char *operand = name + prefix;
    const char *hex = *operand == '.' ? operand + 1 : operand;
    if (isxdigit((unsigned char)*hex) && !hex[1]) return have_register(capacity, operand, step);
  }
  register_use use = {0};
  inspect_registers(name, step, width, &use);
  if (use.statistics && capacity->statistics)
    for (int i = 0; i < STAT_SUMS; i++) {
      int reg = capacity->statistics->sum[i];
      if (reg < 0) continue;
      char operand[4];
      snprintf(operand, sizeof operand, "%s%d", reg >= 10 ? "." : "", reg % 10);
      if (!have_register(capacity, operand, step)) return false;
    }
  return true;
}

static bool find_float_format(const char *name, const np_prog_step *step, int width, void *context) {
  (void)step;
  (void)width;
  bool *uses_float = context;
  *uses_float |= name && !strncmp(name, "FLOAT", 5);
  return true;
}

bool np_program_check_registers(np_app *app, const np_program *program, np_prog_report *report) {
  register_capacity capacity = {.statistics = statistics_for(program->model),
                                .program = program, .report = report, .floating_registers = -1,
                                .numbered_registers = -1};
  /* On the HP-11C FE tracks the program boundary. FF moves with GTO. */
  uint64_t end;
  if (!strcmp(program->model, "11c") && sim_read_ram(app->sim, 0xfe, &end)) {
    unsigned address = end & 255;
    if (address >= 0xe0 && address <= 0xfd) capacity.program_start = address;
  }
  if (!strncmp(program->model, "16c", 3)) {
    bool uses_float = false;
    np_program_visit_listing(program, find_float_format, &uses_float);
    /* FE is the end of program memory. FF can be zero at the top of
       the listing and moves as the program runs. */
    if (uses_float && sim_read_ram(app->sim, 0xfe, &end)) {
      const char *firmware = calcdef_get_model_name(sim_get_calcdef(app->sim));
      int base = strstr(firmware, "extended") ? 0x4d : 0xe0;
      int boundary = end & 255;
      if (!boundary) boundary = 0xfd;
      if (boundary >= base && boundary <= 0xfd)
        capacity.floating_registers = boundary - base;
    }
  }
  capacity.places = np_register_places(app, &capacity.count);
  bool ok = capacity.places && np_program_visit_listing(program, check_register, &capacity);
  free((void *)capacity.places);
  if (!ok && !report->message[0]) {
    report->status = NP_PROG_BAD_CODE;
    snprintf(report->message, sizeof report->message, "Could not check the program's data registers.");
  }
  return ok;
}

static bool map_statistic_registers(const np_program *program, const char *target,
                                    const command *choices, size_t count, int map[DATA_REGISTERS],
                                    uint64_t *occupied,
                                    np_prog_report *report) {
  for (int reg = 0; reg < DATA_REGISTERS; reg++) map[reg] = reg;
  const statistic_registers *source = statistics_for(program->model), *dest = statistics_for(target);
  register_use use = {0};
  if (!np_program_visit_listing(program, inspect_registers, &use)) {
    snprintf(report->message, sizeof report->message, "Could not check the statistics registers.");
    return false;
  }
  use.statistics |= program->keyboard_statistics;
  for (int reg = 0; reg < DATA_REGISTERS; reg++)
    if (use.access[reg]) *occupied |= UINT64_C(1) << reg;
  if (use.indirect || use.swaps_banks) *occupied = UINT64_MAX;
  if (is_hp6797(target) && use.implicit_counter) *occupied |= UINT64_C(1) << INDEX_REGISTER;
  if (dest && use.statistics)
    for (int i = 0; i < STAT_SUMS; i++)
      if (dest->sum[i] >= 0) *occupied |= UINT64_C(1) << dest->sum[i];
  if (!source || !dest || !memcmp(source->sum, dest->sum, sizeof source->sum)) return true;
  if (!use.statistics) return true;
  if (use.indirect || use.swaps_banks) {
    snprintf(report->message, sizeof report->message,
             "The calculators store statistics in different registers, and the listing uses indirect or banked addressing.");
    return false;
  }
  uint64_t reserved = 0, sums = 0;
  for (int i = 0; i < STAT_SUMS; i++) {
    int from = source->sum[i], to = dest->sum[i];
    if (to >= 0) reserved |= UINT64_C(1) << to;
    if (from < 0) continue;
    if (to < 0 && !use.branched && !(use.read_before_write & (UINT64_C(1) << from)))
      continue; /* A write before the first read makes this a working register. */
    sums |= UINT64_C(1) << from;
    map[from] = to;
  }
  for (int reg = 0; reg < DATA_REGISTERS; reg++) {
    uint64_t bit = UINT64_C(1) << reg;
    if (!use.access[reg] || (sums & bit) || (reserved & bit)) continue;
    reserved |= bit;
    map[reg] = reg;
  }
  uint64_t target_sums = 0;
  for (int i = 0; i < STAT_SUMS; i++)
    if (dest->sum[i] >= 0) target_sums |= UINT64_C(1) << dest->sum[i];
  if (is_hp6797(target) && use.implicit_counter) reserved |= UINT64_C(1) << INDEX_REGISTER;
  for (int reg = 0; reg < DATA_REGISTERS; reg++) {
    if (!use.access[reg]) continue;
    uint64_t bit = UINT64_C(1) << reg;
    if (!(sums & bit) && (target_sums & bit)) {
      map[reg] = -1;
      for (int spare = 0; spare < dest->registers; spare++) {
        uint64_t spare_bit = UINT64_C(1) << spare;
        if ((reserved & spare_bit) || !can_address(choices, count, use.access[reg], spare)) continue;
        reserved |= spare_bit;
        map[reg] = spare;
        break;
      }
    }
    if (map[reg] < 0 || (map[reg] != reg && !can_address(choices, count, use.access[reg], map[reg]))) {
      snprintf(report->message, sizeof report->message,
               "The statistics layout leaves no usable replacement for register R%s%d%s.",
               reg >= 10 ? "." : "", reg % 10,
               (sums & bit) && map[reg] < 0 ? " (the target lacks this statistics accumulator)" : "");
      return false;
    }
  }
  *occupied = reserved;
  return true;
}

static bool map_topcat_registers(const np_program *program, const char *target,
                                 const command *choices, size_t count, int map[DATA_REGISTERS],
                                 uint64_t *occupied, np_prog_report *report) {
  if (!is_hp6797(program->model) || strncmp(target, "15c", 3) || program->count <= 1)
    return true;
  /* On the 15C, STO/RCL A–E address matrices. Find scalar storage
     for any letter register the statistics mapper has not moved. */
  register_use use = {0};
  np_program_visit_listing(program, inspect_registers, &use);
  for (int reg = LETTER_REGISTERS; reg < INDEX_REGISTER; reg++) {
    if (!use.access[reg] || map[reg] != reg) continue;
    int spare = 0;
    for (; spare < LETTER_REGISTERS; spare++) {
      if ((*occupied & (UINT64_C(1) << spare)) ||
          !can_address(choices, count, use.access[reg], spare)) continue;
      break;
    }
    if (spare == LETTER_REGISTERS) {
      snprintf(report->message, sizeof report->message,
               "HP-15C register %c names a matrix. The listing leaves no safe scalar register for R%c.",
               'A' + reg - LETTER_REGISTERS, 'A' + reg - LETTER_REGISTERS);
      return false;
    }
    map[reg] = spare;
    *occupied |= UINT64_C(1) << spare;
  }
  return true;
}

static bool map_missing_registers(const np_program *program, const char *target,
                                  const command *choices, size_t count,
                                  const register_use *use, int map[DATA_REGISTERS],
                                  uint64_t *occupied, np_prog_report *report) {
  if (program->count <= 1 || use->indirect || use->indirect_branch || use->swaps_banks ||
      (counter_uses_r0(program->model) && use->selector_arithmetic))
    return true;
  const statistic_registers *layout = statistics_for(target);
  const statistic_registers *source = statistics_for(program->model);
  int limit = layout && layout->registers < LETTER_REGISTERS ? layout->registers : LETTER_REGISTERS;
  for (int reg = 0; reg < SECONDARY_REGISTERS; reg++) {
    unsigned access = use->access[reg];
    if (!access || map[reg] != reg || can_address(choices, count, access, reg)) continue;
    /* Counter instructions and keyboard mode can use these registers
       through operands other than the direct register instructions. */
    if ((use->implicit_counter && reg == 0) ||
        (reg == INDEX_REGISTER && (use->index_counter || use->implicit_counter ||
                                   !strncmp(program->model, "15c", 3))) ||
        (reg >= LETTER_REGISTERS && reg < INDEX_REGISTER && !is_hp6797(program->model)))
      continue;
    /* A statistics accumulator read before the listing writes it can
       receive keyboard samples. A spare register cannot follow Σ+. */
    if (source && (use->read_before_write & (UINT64_C(1) << reg))) {
      bool accumulator = false;
      for (int sum = 0; sum < STAT_SUMS; sum++) accumulator |= source->sum[sum] == reg;
      if (accumulator) {
        char operand[MAX_NAME];
        direct_command(operand, "", 0, reg);
        snprintf(report->message, sizeof report->message,
                 "Register R%s can contain keyboard statistics; moving it would miss new samples.", operand);
        return false;
      }
    }
    int spare = 0;
    bool supported = false;
    for (; spare < limit; spare++) {
      if (!can_address(choices, count, access, spare)) continue;
      supported = true;
      if (!(*occupied & (UINT64_C(1) << spare))) break;
    }
    if (!supported) continue;
    if (spare == limit) {
      char operand[MAX_NAME];
      direct_command(operand, "", 0, reg);
      snprintf(report->message, sizeof report->message,
               "There is no free target register for R%s with all of its storage operations.", operand);
      return false;
    }
    map[reg] = spare;
    *occupied |= UINT64_C(1) << spare;
  }
  return true;
}

typedef struct {
  char name[MAX_NAME];
  int next;
} flow_step;

static bool name_command(const np_program *program, int i, const command *source_choices,
                         size_t source_size, char name[MAX_NAME], char label[72], int *used);

static bool describe_flow(const np_program *program, flow_step flow[NP_PROG_MAX_STEPS]) {
  command *source = NULL;
  size_t size = 0;
  if (is_hp65(program->model) && !build_catalog(program->model, &source, &size)) return false;
  bool ok = true;
  for (int i = 0; i < program->count;) {
    int width;
    char label[72];
    if (!name_command(program, i, source, size, flow[i].name, label, &width)) {
      ok = false;
      break;
    }
    flow[i].next = i + width;
    i += width;
  }
  free(source);
  return ok;
}

static bool skips_instruction(const char *name);

static int find_source_label(const flow_step flow[], int count, int start, const char *operand) {
  int i = start;
  do {
    if (!strncmp(flow[i].name, "LBL", 3) && !strcmp(flow[i].name + 3, operand))
      return i + 1;
    i = flow[i].next == count ? 0 : flow[i].next;
  } while (i != start);
  return -1;
}

static bool skips_instruction(const char *name) {
  return strchr(name, '?') || strstr(name, ":SKIP2") || !strncmp(name, "ISZ", 3) ||
         !strncmp(name, "DSZ", 3) || !strncmp(name, "ISG", 3) || !strncmp(name, "DSE", 3);
}

static bool number_entry_step(const char *name) {
  return (name[0] && !name[1] && (isdigit((unsigned char)name[0]) || name[0] == '.')) ||
         !strcmp(name, "EEX") || !strcmp(name, "CHS");
}

static bool printer_spacing(const char *name) {
  return !strcmp(name, "SPACE") || !strcmp(name, "SPACE:NO-PRINT");
}

static int call_limit(const char *target) {
  if (is_hp6797(target) || is_hp95c(target) || !strcmp(target, "19c") ||
      !strcmp(target, "29c") || !strncmp(target, "33", 2)) return 3;
  if (is_hp65(target)) return 1;
  if (!strcmp(target, "11c") || !strncmp(target, "16c", 3)) return 4;
  if (!strcmp(target, "34c")) return 6;
  if (!strncmp(target, "15c", 3)) return 7;
  return 0;
}

static int flow_destination(const flow_step flow[], int count, int i, bool first) {
  const char *operand = flow[i].name + 3;
  if (*operand == '@') return atoi(operand + 1) - 1;
  if (!*operand || (!isdigit((unsigned char)*operand) && !strchr(".ABCDEFabcde", *operand))) return -1;
  return find_source_label(flow, count, first ? 0 : flow[i].next % count, operand) - 1;
}

/* Follow both outcomes of a test. A call adds a level at the callee;
   continuation from that call keeps the caller's level. */
static bool may_exceed_calls(const flow_step flow[], int count, int limit, bool first_call) {
  int depth[NP_PROG_MAX_STEPS] = {0};
  bool changed;
  do {
    changed = false;
    for (int i = 0; i < count; i = flow[i].next) {
      const char *name = flow[i].name;
      bool call = !strncmp(name, "GSB", 3);
      bool jump = !strncmp(name, "GTO", 3);
      if (call || jump) {
        int destination = flow_destination(flow, count, i, call && first_call);
        int levels = depth[i] + call;
        if (destination >= 0 && destination < count && flow[destination].next &&
            depth[destination] < levels) {
          if (levels > limit) return true;
          depth[destination] = levels;
          changed = true;
        }
      }
      if (jump || !strcmp(name, "RTN")) continue;
      int next = flow[i].next;
      int skip = next < count && skips_instruction(name) ? flow[next].next : count;
      if (next < count && depth[next] < depth[i]) {
        depth[next] = depth[i];
        changed = true;
      }
      if (skip < count && depth[skip] < depth[i]) {
        depth[skip] = depth[i];
        changed = true;
      }
    }
  } while (changed);
  return false;
}

static bool fit_call_stack(np_program *output, const command *choices, size_t count,
                           int limit, int source_limit, int max, np_prog_report *report);

static void queue_flow(int position, int count, bool marked[], int queue[], int *end) {
  if (position == count) position = 0;
  if (position < 0 || position >= count || marked[position]) return;
  marked[position] = true;
  queue[(*end)++] = position;
}

static bool branch_entries(const flow_step flow[], int count, const char *operand,
                           bool first_definition, bool marked[], int queue[], int *end) {
  if (*operand == '@' && isdigit((unsigned char)operand[1])) {
    int step = atoi(operand + 1);
    if (step > count) return false;
    queue_flow(step ? step - 1 : 0, count, marked, queue, end);
    return true;
  }
  bool found = false;
  for (int i = 0; i < count; i++) {
    if (strncmp(flow[i].name, "LBL", 3) || strcmp(flow[i].name + 3, operand)) continue;
    queue_flow(i, count, marked, queue, end);
    if (first_definition) return true;
    found = true;
  }
  return found;
}

static bool flow_successors(const flow_step flow[], int count, int i,
                            bool follow_calls, bool wraps, bool marked[], int queue[], int *end) {
  const char *name = flow[i].name;
  if (!*name) return false;  /* A branch reached a word inside a grouped instruction. */
  if (!strncmp(name, "GTO", 3))
    return branch_entries(flow, count, name + 3, false, marked, queue, end);
  if (follow_calls && (!strncmp(name, "GSB", 3) || !strncmp(name, "XEQ", 3)) &&
      !branch_entries(flow, count, name + 3, false, marked, queue, end))
    return false;
  if (!wraps && flow[i].next == count) return true;
  queue_flow(flow[i].next, count, marked, queue, end);
  if (skips_instruction(name)) {
    int next = flow[i].next % count;
    int skip = strstr(name, ":SKIP2") ? (next + 2) % count : next + 1;
    if (wraps || skip < count) queue_flow(skip, count, marked, queue, end);
  }
  return true;
}

static bool mark_subroutines(const flow_step flow[], int count, const bool redirected[128],
                             bool wraps, bool first_call_definition, bool marked[]) {
  int queue[NP_PROG_MAX_STEPS], end = 0;
  for (int i = 0; i < count; i++) {
    const char *name = flow[i].name;
    if (strncmp(name, "GSB", 3) && strncmp(name, "XEQ", 3)) continue;
    unsigned label = (unsigned char)name[3];
    if (label < 128 && !name[4] && redirected[label]) continue;
    if (!branch_entries(flow, count, name + 3, first_call_definition, marked, queue, &end))
      return false;
  }
  for (int at = 0; at < end; at++) {
    int i = queue[at];
    if (strcmp(flow[i].name, "RTN") &&
        !flow_successors(flow, count, i, false, wraps, marked, queue, &end))
      return false;
  }
  return true;
}

/* A Topcat negative I jumps backwards from the branch. A Voyager
   negative I instead selects an absolute step. Resolve a constant signed
   displacement when every path to the branch initializes I. */
static int constant_relative_index(const flow_step flow[], int count, const register_use *use) {
  if (use->access[INDEX_REGISTER] & ~3u || use->clears_registers || use->indirect) return 0;
  int store = -1, displacement = 0, digits = 0, previous = -1;
  bool negative = false;
  for (int i = 0; i < count; i = flow[i].next) {
    const char *name = flow[i].name;
    if (!strcmp(name, "ISZI") || !strcmp(name, "DSZI") || !strcmp(name, "GSBI")) return 0;
    if (!strcmp(name, "STOI")) {
      if (store >= 0 || !negative || !digits || digits >= count) return 0;
      store = i;
      displacement = -digits;
    }
    if (isdigit((unsigned char)name[0]) && !name[1]) {
      const char *prior = previous >= 0 ? flow[previous].name : "";
      bool unsafe_start = !digits && (!*prior || skips_instruction(prior) ||
                                      !strcmp(prior, ".") || !strcmp(prior, "EEX") ||
                                      !strcmp(prior, "CHS"));
      digits = unsafe_start || negative || digits >= count ? count : 10 * digits + name[0] - '0';
      negative = false;
    } else if (!strcmp(name, "CHS") && digits && !negative) {
      negative = true;
    } else {
      digits = 0;
      negative = false;
    }
    previous = i;
  }
  if (store < 0) return 0;

  bool marked[NP_PROG_MAX_STEPS] = {0};
  int queue[NP_PROG_MAX_STEPS], end = 0;
  queue_flow(0, count, marked, queue, &end);
  for (int i = 0; i < count; i = flow[i].next)
    if (!strncmp(flow[i].name, "LBL", 3)) queue_flow(i, count, marked, queue, &end);
  for (int at = 0; at < end; at++) {
    int i = queue[at];
    if (i == store) continue;
    if (!strcmp(flow[i].name, "GTOI") ||
        !flow_successors(flow, count, i, true, true, marked, queue, &end))
      return 0;
  }
  return displacement;
}

/* A Topcat program can choose a label by writing a positive number to
   I. Resolve only an adjacent CLX, digits, STO I, transfer sequence.
   A remaining computed transfer could enter the middle of that sequence. */
static bool resolve_literal_selectors(flow_step flow[], int count, char resolved[]) {
  int value = -1, selector = -1, previous = -1;
  bool have_digit = false, found = false;
  for (int i = 0; i < count; previous = i, i = flow[i].next) {
    const char *name = flow[i].name;
    if (!strcmp(name, "GTOI") || !strcmp(name, "GSBI")) {
      if (selector < 0) return false;
      resolved[i] = "0123456789ABCDEabcde"[selector];
      found = true;
    }
    selector = !strcmp(name, "STOI") && have_digit ? value : -1;
    if (!strcmp(name, "CLX") && (previous < 0 || !skips_instruction(flow[previous].name))) {
      value = 0;
      have_digit = false;
    } else if (value >= 0 && name[0] && !name[1] && isdigit((unsigned char)*name)) {
      value = value * 10 + *name - '0';
      if (value > 19) value = -1;
      have_digit = true;
    } else {
      value = -1;
      have_digit = false;
    }
  }
  if (!found) return false;
  for (int i = 0; i < count; i = flow[i].next)
    if (resolved[i]) flow[i].name[3] = resolved[i];
  return true;
}

static bool counter_clear_is_dead(const flow_step flow[], int count) {
  bool marked[NP_PROG_MAX_STEPS] = {0};
  int queue[NP_PROG_MAX_STEPS], end = 0;
  for (int i = 0; i < count; i++)
    if (!strcmp(flow[i].name, "CLREG"))
      queue_flow(flow[i].next, count, marked, queue, &end);
  for (int at = 0; at < end; at++) {
    int i = queue[at];
    const char *name = flow[i].name;
    if (!strcmp(name, "STO0")) continue;
    size_t prefix;
    if (numbered_operand(name, &prefix) == 0 || strstr(name, "(I)") ||
        !strcmp(name, "RTN") || !strcmp(name, "R/S") ||
        !strcmp(name, "ISZ") || !strcmp(name, "DSZ") ||
        !flow_successors(flow, count, i, true, true, marked, queue, &end))
      return false;
  }
  return true;
}

/* The 19C/29C branches enter at labels. An unskippable literal followed
   by STO 0 gives an indirect access an index without relying on keyboard
   input, earlier calls, or the value of R0 at entry. */
static bool bounded_woodstock_index(const flow_step flow[], int count, int limit, int indices[]) {
  int previous = -1, constant = -1;
  bool literal = false, stored = false, skips = false;
  for (int i = 0; i < count; i = flow[i].next) {
    const char *name = flow[i].name;
    const char *indirect = strstr(name, "(I)");
    if (indirect) {
      if ((strcmp(name, "RCL(I)") && strcmp(name, "STO(I)")) || !stored || constant >= limit)
        return false;
      indices[i] = constant;
    }
    if (isdigit((unsigned char)name[0]) && !name[1]) {
      constant = skips ? limit : literal ? (constant < limit ? 10 * constant + name[0] - '0' : limit)
                                         : name[0] - '0';
      if (!literal && previous >= 0 &&
          (!strcmp(flow[previous].name, ".") || !strcmp(flow[previous].name, "EEX") ||
           !strcmp(flow[previous].name, "CHS")))
        constant = limit;
      literal = true;
      stored = false;
    } else {
      stored = !strcmp(name, "STO0") && literal && !skips;
      literal = false;
    }
    skips = skips_instruction(name);
    previous = i;
  }
  return true;
}

enum { EXTRA_STEPS = 56 };

typedef struct {
  const command *steps[EXTRA_STEPS];
  unsigned used;
  int count;
} command_sequence;

static bool add_sequence(command_sequence *sequence, const command *entry) {
  if (!entry || sequence->used == EXTRA_STEPS) return false;
  sequence->steps[sequence->used++] = entry;
  sequence->count += entry->count;
  return true;
}

static void emit_sequence(np_program *output, int *at, const command_sequence *sequence) {
  for (unsigned i = 0; i < sequence->used; i++) {
    const command *entry = sequence->steps[i];
    for (int j = 0; j < entry->count; j++) output->step[(*at)++] = entry->steps[j];
  }
}

static bool shows_x(const char *name) {
  return !strcmp(name, "PRTX") || !strcmp(name, "-X-");
}

static bool shows_stack(const char *name) {
  return !strcmp(name, "PRTSTK") || !strcmp(name, "STK");
}

static bool enables_lift(const char *name) {
  static const char *const operations[] = {
    "+", "-", "*", "/", "INV", "X^2", "SQRT", "PI", "Y^X", "LN", "LOG", "E^X", "10^X",
    "SIN", "COS", "TAN", "SIN^-1", "COS^-1", "TAN^-1", "ABS", "INT", "FRAC", "%",
    "RDOWN", "RUP", "LASTX", "P<>S"
  };
  if (!strncmp(name, "RCL", 3)) return true;
  for (size_t i = 0; i < sizeof operations / sizeof operations[0]; i++)
    if (!strcmp(name, operations[i])) return true;
  return false;
}

/* These instructions do not use the incoming lift and determine the next
   lift themselves. Recalls and literals are deliberately excluded. */
static bool overwrites_lift(const char *name) {
  if (!strncmp(name, "RCL", 3) || !strcmp(name, "PI") || !strcmp(name, "LASTX")) return false;
  return enables_lift(name) || !strcmp(name, "ENTER") || !strcmp(name, "CLX") ||
         !strcmp(name, "X<>Y");
}

static void translation_warning(np_program *program, const char *text) {
  if (strstr(program->warning, text)) return;
  size_t at = strlen(program->warning);
  snprintf(program->warning + at, sizeof program->warning - at, "%s%s", at ? " " : "", text);
}

static const command *show_command(const char *name, const char *target, const char *previous,
                                   const char *following, bool lift_safe,
                                   const command *choices, size_t count, command_sequence *after, np_program *out, const char **reason) {
  bool stack = shows_stack(name);
  const command *native = find_command(choices, count, stack ? "PRTSTK" : "PRTX");
  if (!native) native = find_command(choices, count, stack ? "STK" : "-X-");
  if (native) return native;

  const command *pause = find_command(choices, count, "PSE");
  bool manual = !pause;
  if (manual) pause = find_command(choices, count, "R/S");
  if (!pause) return NULL;
  bool changes_lift = stack || !strcmp(target, "29c");
  if (changes_lift && !lift_safe && !enables_lift(previous) &&
      strcmp(following, "ENTER") && strcmp(following, "CLX")) {
    /* ENTER left X and Y equal. Dropping X and duplicating Y puts all
       four original values back and restores the disabled lift. */
    if (!strcmp(previous, "ENTER")) {
      if (!add_sequence(after, find_command(choices, count, "RDOWN")) ||
          !add_sequence(after, find_command(choices, count, "ENTER"))) return NULL;
    } else if (!strcmp(previous, "CLX")) {
      if (!add_sequence(after, find_command(choices, count, "CLX"))) return NULL;
    } else {
      *reason = "Showing the value would leave the stack lift in a different state";
      return NULL;
    }
  }
  if (stack) {
    command_sequence restore = *after;
    *after = (command_sequence){0};
    const command *roll = find_command(choices, count, "RDOWN");
    for (int i = 0; i < 4; i++) {
      if (i && !add_sequence(after, pause)) return NULL;
      if (!add_sequence(after, roll)) return NULL;
    }
    for (unsigned i = 0; i < restore.used; i++)
      if (!add_sequence(after, restore.steps[i])) return NULL;
  }
  if (manual && is_hp65(target) && number_entry_step(following) &&
      !add_sequence(after, find_command(choices, count, "NOP"))) return NULL;
  if (manual) translation_warning(out, "The program stops to show values. Press R/S to continue at each display stop before entering a value or choosing another routine.");
  if (stack) translation_warning(out, "Stack values are shown one at a time, starting with X.");
  return pause;
}

typedef struct {
  int results, tail;
  bool saves_x;
} statistic_stack;

/* See the ROM comparison of statistics commands in the pair audit.
   tail is the first old stack level, numbered from X, that survives. */
static statistic_stack statistic_effect(const char *model, const char *name) {
  bool mean_or_s = !strcmp(name, "MEAN") || !strcmp(name, "STDDEV");
  bool regression = !strcmp(name, "L.R.") || !strcmp(name, "RCLSIGMA+");
  bool estimate = !strcmp(name, "XHAT") || !strcmp(name, "YHAT");
  bool correlation = !strcmp(name, "XHAT,R") || !strcmp(name, "YHAT,R");
  bool replaces_two = !strcmp(model, "19c") || !strcmp(model, "29c") || is_hp95c(model) ||
                      is_hp6797(model) || is_hp55(model);
  if (mean_or_s && (!strcmp(model, "25") || !strcmp(model, "25c")))
    return (statistic_stack){1, 0, false};
  if (mean_or_s || regression)
    return (statistic_stack){2, replaces_two ? 2 : 0, replaces_two};
  if (estimate || correlation)
    return (statistic_stack){correlation ? 2 : 1, 1, true};
  return (statistic_stack){0};
}

static bool add_register_command(command_sequence *sequence, const command *choices,
                                 size_t count, const char *op, int reg) {
  char name[MAX_NAME];
  direct_command(name, op, strlen(op), reg);
  const command *exchange = find_command(choices, count, "P<>S");
  return (reg < SECONDARY_REGISTERS || add_sequence(sequence, exchange)) &&
         add_sequence(sequence, find_command(choices, count, name)) &&
         (reg < SECONDARY_REGISTERS || add_sequence(sequence, exchange));
}

static int statistic_scratch(const command *choices, size_t count, int limit, uint64_t *used) {
  for (int reg = 0; reg < limit; reg++) {
    uint64_t bit = UINT64_C(1) << reg;
    if ((*used & bit) || !can_address(choices, count, 3, reg)) continue;
    *used |= bit;
    return reg;
  }
  return -1;
}

static bool plan_statistic_clear(const char *target, const command *choices, size_t count,
                                  uint64_t occupied, command_sequence *before,
                                  command_sequence *after) {
  const statistic_registers *layout = statistics_for(target);
  if (!layout) return false;
  int scratch = statistic_scratch(choices, count, layout->registers, &occupied);
  if (scratch < 0 || !add_register_command(before, choices, count, "STO", scratch)) return false;
  /* The translated command clears X. Zero the six sums individually and
     recall old X with stack lift disabled. LAST X is preserved. */
  for (int i = 0; i < STAT_SUMS; i++)
    if (!add_register_command(after, choices, count, "STO", layout->sum[i])) return false;
  return add_sequence(after, find_command(choices, count, "CLX")) &&
         add_register_command(after, choices, count, "RCL", scratch);
}

static bool plan_statistic_stack(const char *source, const char *target, const char *name,
                                 const command *entry, const command *choices, size_t count,
                                 uint64_t occupied, command_sequence *before,
                                 command_sequence *after) {
  statistic_stack from = statistic_effect(source, name);
  statistic_stack to = statistic_effect(target, entry->name);
  if (!from.results || !to.results ||
      (from.results == to.results && from.tail == to.tail && from.saves_x == to.saves_x))
    return true;
  if (from.results > to.results) return false;
  const statistic_registers *registers = statistics_for(target);
  if (!registers) return false;
  const command *roll = find_command(choices, count, "RDOWN");
  const command *swap = find_command(choices, count, "X<>Y");
  const command *last_x = find_command(choices, count, "LASTX");
  bool reads_x = from.tail == 1;
  if (reads_x && from.saves_x != to.saves_x) return false;

  if (from.results == 2 && to.results == 2 && from.tail == 2 && to.tail == 0) {
    /* FRAC saves X without changing the other levels. Put old Z and T
       in X and Y so the target's two pushes move them back to Z and T. */
    const command *fraction = find_command(choices, count, "FRAC");
    if (fraction)
      return add_sequence(before, fraction) && add_sequence(before, roll) &&
             add_sequence(before, roll);
  }
  if (from.tail == 0 && to.results == 2 && to.tail == 2) {
    /* The replacement command saves the input X as LAST X. Feeding it
       the original LAST X preserves that value across the operation. */
    if (from.results == 2)
      return add_sequence(before, swap) && add_sequence(before, swap) &&
             add_sequence(before, last_x) &&
             add_sequence(before, find_command(choices, count, "ENTER"));
    int scratch = statistic_scratch(choices, count, registers->registers, &occupied);
    return scratch >= 0 && add_register_command(before, choices, count, "STO", scratch) &&
           add_sequence(before, roll) && add_sequence(before, roll) &&
           add_sequence(before, roll) && add_sequence(before, roll) &&
           add_sequence(before, last_x) && add_sequence(after, swap) &&
           add_sequence(after, roll) &&
           add_register_command(after, choices, count, "RCL", scratch) &&
           add_sequence(after, swap);
  }

  if (from.results == 1 && from.tail == 0 && to.results == 2 && to.tail == 0 &&
      !from.saves_x && !to.saves_x) {
    /* Save X and roll the old Y and Z into the two levels that survive
       the target command. Discard its Y result and restore the old X. */
    int scratch = statistic_scratch(choices, count, registers->registers, &occupied);
    return scratch >= 0 && add_register_command(before, choices, count, "STO", scratch) &&
           add_sequence(before, roll) &&
           add_sequence(after, swap) && add_sequence(after, roll) &&
           add_register_command(after, choices, count, "RCL", scratch) &&
           add_sequence(after, swap);
  }

  /* Save the stack levels that should survive. Four rolls put the original
     X back before the statistics operation. None of these moves sets LAST X. */
  int keep[4] = {-1, -1, -1, -1};
  for (int level = 0; level < 4; level++) {
    if (level >= from.tail && level < from.tail + 4 - from.results) {
      keep[level] = statistic_scratch(choices, count, registers->registers, &occupied);
      if (keep[level] < 0 || !add_register_command(before, choices, count, "STO", keep[level]))
        return false;
    }
    if (!add_sequence(before, roll)) return false;
  }
  if (!from.saves_x && to.saves_x &&
      !add_sequence(before, last_x)) return false;
  if (from.saves_x && !to.saves_x &&
      (!add_sequence(before, find_command(choices, count, "ENTER")) ||
       !add_sequence(before, find_command(choices, count, "-")))) return false;

  int result[2];
  for (int level = 0; level < from.results; level++) {
    result[level] = statistic_scratch(choices, count, registers->registers, &occupied);
    if (result[level] < 0 ||
        (level && !add_sequence(after, swap)) ||
        !add_register_command(after, choices, count, "STO", result[level])) return false;
  }
  for (int level = 3; level >= 0; level--)
    if (keep[level] >= 0 && !add_register_command(after, choices, count, "RCL", keep[level]))
      return false;
  for (int level = from.results - 1; level >= 0; level--)
    if (!add_register_command(after, choices, count, "RCL", result[level])) return false;
  return true;
}

static void record_register_redirect(np_program *program, int from, int to) {
  if (from >= NP_PROG_DIRECT_REGISTERS) return;
  char *operand = program->register_redirect[from];
  if (to >= SECONDARY_REGISTERS) {
    operand[0] = 'S';
    operand[1] = '0' + (to - SECONDARY_REGISTERS);
    operand[2] = '\0';
  } else if (to >= LETTER_REGISTERS)
    snprintf(operand, 4, "%c", to == INDEX_REGISTER ? 'I' : 'A' + to - LETTER_REGISTERS);
  else
    snprintf(operand, 4, "%s%d", to >= 10 ? "." : "", to % 10);
}

static bool return_resumes_here(const char *model) {
  return is_hp6797(model) || is_hp95c(model) || !strncmp(model, "33", 2) ||
         !strcmp(model, "19c") || !strcmp(model, "29c");
}

static bool counter_uses_r0(const char *model) {
  return !strcmp(model, "19c") || !strcmp(model, "29c");
}

static bool indirect_store_arithmetic(const char *name) {
  return strlen(name) == 5 && !strncmp(name, "STO", 3) &&
         strchr("+-*/", name[3]) && name[4] == 'I';
}

static const char *shorter_index_bank(const char *source, const char *target) {
  if (is_hp95c(target) && !is_hp95c(source))
    return "The HP-95C can address only R0 through R.5 indirectly.";
  if (!strcmp(target, "11c") && !strncmp(source, "15c", 3))
    return "The HP-11C cannot address the larger HP-15C register bank indirectly.";
  return NULL;
}

typedef struct {
  char entry[4][4];
  char label[4][10][4];
  char first_jump[4][10][4];
  int first_at[4][10];
  unsigned definitions[4][10];
  unsigned allocated;
  bool reuse_entry[4];
} slot_plan;

static const char label_choices[] = "ABCDE0123456789abcdefghijklmno";

static int label_index(const char *operand) {
  size_t length = strlen(operand);
  if (length == 2 && *operand == '.' && isdigit((unsigned char)operand[1]))
    return 15 + operand[1] - '0';
  if (length != 1) return -1;
  if (*operand >= 'a' && *operand <= 'e') return 25 + *operand - 'a';
  const char *at = strchr(label_choices, *operand);
  return at && at - label_choices < 15 ? (int)(at - label_choices) : -1;
}

static bool label_instruction(const char *name) {
  return !strncmp(name, "LBL", 3) || !strncmp(name, "GTO", 3) || !strncmp(name, "GSB", 3);
}

static unsigned source_slot(const np_prog_step *step) {
  return step->program >= 'A' && step->program <= 'D' ? step->program - 'A' : 0;
}

static bool allocate_label(slot_plan *plan, const command *choices, size_t count,
                           char preferred, bool needs_call, char out[4]) {
  for (size_t i = 0; i < sizeof label_choices - 1; i++) {
    size_t index = (i + (strchr(label_choices, preferred) - label_choices)) % (sizeof label_choices - 1);
    if (plan->allocated & (1u << index)) continue;
    char operand[4] = {label_choices[index]};
    if (index >= 25) {
      operand[0] = 'a' + (char)(index - 25);
    } else if (index >= 15) {
      operand[0] = '.';
      operand[1] = '0' + (char)(index - 15);
    }
    char name[MAX_NAME];
    snprintf(name, sizeof name, "LBL%s", operand);
    if (!command_width(choices, count, name)) continue;
    if (needs_call) {
      snprintf(name, sizeof name, "GSB%s", operand);
      if (!command_width(choices, count, name)) continue;
    }
    snprintf(name, sizeof name, "GTO%s", operand);
    if (!command_width(choices, count, name)) continue;
    strcpy(out, operand);
    plan->allocated |= 1u << index;
    return true;
  }
  return false;
}

static bool allocate_slot_label(slot_plan *plan, const command *choices, size_t count,
                                char preferred, char out[4]) {
  return allocate_label(plan, choices, count, preferred, true, out);
}

static bool plan_slots(const np_program *program, const command *choices, size_t count,
                       slot_plan *plan, np_prog_report *report) {
  /* A single stored instruction may be a keypad conversion. It has no
     body to give a slot entry label. */
  if (program->count == 1) return true;
  unsigned slots = 0;
  char first_label[4] = {0};
  bool branches_to_slot = false;
  for (int i = 0; i < program->count; i++) {
    unsigned slot = source_slot(&program->step[i]);
    bool first = !(slots & (1u << slot));
    slots |= 1u << slot;
    char label[72], name[MAX_NAME];
    if (!np_hp95c_label(&program->step[i], label) || !canonical(label, name)) continue;
    if (strlen(name) == 4 && !strncmp(name, "LBL", 3) && isdigit((unsigned char)name[3])) {
      unsigned number = name[3] - '0';
      if (!plan->definitions[slot][number]++) plan->first_at[slot][number] = i + 1;
      if (first) first_label[slot] = name[3];
    }
    branches_to_slot |= (strlen(name) == 4 && name[3] >= 'A' && name[3] <= 'D' &&
                         (!strncmp(name, "GTO", 3) || !strncmp(name, "GSB", 3))) ||
                        !strncmp(name, "JUMP", 4);
  }
  if (!(slots & (slots - 1)) && !branches_to_slot) return true;
  if (!command_width(choices, count, "RTN")) {
    snprintf(report->message, sizeof report->message,
             "This calculator cannot return from an HP-95C program slot.");
    return false;
  }
  /* Keep the program's numeric entry keys when possible. A target without
     letter labels must use a free number for the slot itself. */
  for (unsigned slot = 0; slot < 4; slot++)
    for (int label = 0; label < 10; label++)
      if (plan->definitions[slot][label] &&
          !allocate_slot_label(plan, choices, count, '0' + label, plan->label[slot][label])) {
        snprintf(report->message, sizeof report->message,
                 "There is no free label for HP-95C slot %c, label %d.", 'A' + slot, label);
        return false;
      }
  for (unsigned slot = 0; slot < 4; slot++)
    if ((slots & (1u << slot)) &&
        !allocate_slot_label(plan, choices, count, 'A' + slot, plan->entry[slot])) {
      if (first_label[slot] && plan->definitions[slot][first_label[slot] - '0'] == 1) {
        strcpy(plan->entry[slot], plan->label[slot][first_label[slot] - '0']);
        plan->reuse_entry[slot] = true;
        continue;
      }
      snprintf(report->message, sizeof report->message,
               "There is no free entry label for HP-95C slot %c.", 'A' + slot);
      return false;
    }
  for (int i = 0; i < program->count; i++) {
    char label[72], name[MAX_NAME];
    if (!np_hp95c_label(&program->step[i], label) || !canonical(label, name) ||
        strncmp(name, "JUMP", 4) || strlen(name) != 6 ||
        name[4] < 'A' || name[4] > 'D' || !isdigit((unsigned char)name[5])) continue;
    unsigned slot = name[4] - 'A', number = name[5] - '0';
    char *alias = plan->first_jump[slot][number];
    if (*alias || plan->definitions[slot][number] < 2 || slot == source_slot(&program->step[i])) continue;
    /* JUMP searches from the top of the selected slot. Keep the ordinary
       label for GTO within the slot, which searches from its current step. */
    if (first_label[slot] == name[5]) strcpy(alias, plan->entry[slot]);
    else if (!allocate_slot_label(plan, choices, count, name[5], alias)) {
      snprintf(report->message, sizeof report->message,
               "No free label can preserve the first occurrence of label %c in slot %c.", name[5], name[4]);
      return false;
    }
  }
  return true;
}

static bool map_slot_branch(const slot_plan *plan, unsigned slot, char name[MAX_NAME]) {
  const char *operand = NULL;
  size_t length = strlen(name);
  bool label = !strncmp(name, "LBL", 3);
  bool branch = !strncmp(name, "GTO", 3) || !strncmp(name, "GSB", 3);
  if (length == 4 && (label || branch) && isdigit((unsigned char)name[3]))
    operand = plan->label[slot][name[3] - '0'];
  else if (length == 4 && branch && name[3] >= 'A' && name[3] <= 'D')
    operand = plan->entry[name[3] - 'A'];
  else if (length == 6 && !strncmp(name, "JUMP", 4) &&
           name[4] >= 'A' && name[4] <= 'D' && isdigit((unsigned char)name[5])) {
    unsigned target = name[4] - 'A', label_number = name[5] - '0';
    if (plan->definitions[target][label_number] == 1)
      operand = plan->label[target][label_number];
    else if (target != slot)
      operand = plan->first_jump[target][label_number];
    else
      return false;
    memcpy(name, "GTO", 3);
  }
  if (!operand) return true;
  if (!*operand) return false;
  strcpy(name + 3, operand);
  return true;
}

typedef struct {
  const np_program *program;
  char defined_at[NP_PROG_MAX_STEPS];
  char alias_at[NP_PROG_MAX_STEPS][4];
  unsigned definitions[128];
  slot_plan spare;
  bool restructure;
} repeated_labels;

static bool inspect_labels(const char *name, const np_prog_step *step, int width, void *context) {
  (void)width;
  if (!name || (strncmp(name, "LBL", 3) && strncmp(name, "GTO", 3) && strncmp(name, "GSB", 3)))
    return true;
  const char *operand = name + 3;
  repeated_labels *labels = context;
  int index = label_index(operand);
  if (!labels->restructure && index >= 25) index -= 10;
  if (index >= 0) labels->spare.allocated |= 1u << index;
  if (strlen(operand) == 1 && !strncmp(name, "LBL", 3) && (unsigned char)*operand < 128) {
    labels->defined_at[step - labels->program->step] = *operand;
    labels->definitions[(unsigned char)*operand]++;
  }
  return true;
}

/* Consecutive, singly defined labels identify the same routine. A jump
   or call into either label reaches the same first non-label instruction. */
static int adjacent_label_end(const flow_step flow[], int count, int at) {
  while (at < count && !strncmp(flow[at].name, "LBL", 3)) at = flow[at].next;
  return at;
}

static bool share_adjacent_label(const np_program *program, const flow_step flow[],
                                 const command *choices, size_t count, int index, bool needs_call,
                                 const int defined[], const int missing[], const int definitions[],
                                 char aliases[][4]) {
  if (definitions[index] != 1) return false;
  int end = adjacent_label_end(flow, program->count, defined[index] - 1);
  for (int other = 0; other < 30; other++) {
    if (other == index || definitions[other] != 1 || (missing[other] && !aliases[other][0]) ||
        adjacent_label_end(flow, program->count, defined[other] - 1) != end) continue;
    const char *operand = aliases[other][0] ? aliases[other] : flow[defined[other] - 1].name + 3;
    char command[MAX_NAME];
    snprintf(command, sizeof command, "GTO%s", operand);
    if (!command_width(choices, count, command)) continue;
    snprintf(command, sizeof command, "GSB%s", operand);
    if (needs_call && !command_width(choices, count, command)) continue;
    strcpy(aliases[index], operand);
    return true;
  }
  return false;
}

/* Preserve labels the target already implements, including otherwise
   unused keyboard entries. */
static bool remap_labels(const np_program *program, const flow_step flow[],
                         const command *choices, size_t count, repeated_labels *repeated,
                         np_program *output, char aliases[][4], bool flexible, bool coalesce,
                         np_prog_report *report) {
  int missing[30] = {0}, defined[30] = {0}, definitions[30] = {0};
  unsigned used = 0, calls = 0;
  bool computed_branch = false;
  for (int i = 0; i < program->count; i = flow[i].next) {
    const char *name = flow[i].name;
    if (!label_instruction(name)) continue;
    int index = label_index(name + 3);
    if (index < 0) {
      computed_branch |= name[3] == 'I' || !strcmp(name + 3, "(I)");
      continue;
    }
    used |= 1u << index;
    if (!strncmp(name, "GSB", 3)) calls |= 1u << index;
    if (!strncmp(name, "LBL", 3) && !definitions[index]++) defined[index] = i + 1;
    if (!command_width(choices, count, name) && !missing[index]) missing[index] = i + 1;
  }
  slot_plan spare = {0};
  for (int index = 0; index < 30; index++)
    if (!missing[index]) spare.allocated |= used & (1u << index);
  size_t entries = 0;
  /* Labels with stored calls have fewer choices. Assign them first so
     keyboard entries and jumps can use operands the target cannot call. */
  for (int pass = 0; pass < 2; pass++) for (int index = 0; index < 30; index++) {
    bool needs_call = !flexible || (calls & (1u << index)) != 0;
    if (!missing[index] || needs_call != (pass == 0)) continue;
    const char *operand = flow[missing[index] - 1].name + 3;
    if (computed_branch) {
      snprintf(report->message, sizeof report->message,
               "A computed branch can still select label %s after it is renamed.", operand);
      return false;
    }
    if (!defined[index]) {
      snprintf(report->message, sizeof report->message,
               "Label %s at step %d has no definition in the source listing.", operand, missing[index]);
      return false;
    }
    if (!(coalesce && share_adjacent_label(program, flow, choices, count, index, needs_call,
                                           defined, missing, definitions, aliases)) &&
        !allocate_label(&spare, choices, count, '0', needs_call, aliases[index])) {
      snprintf(report->message, sizeof report->message,
               "No free label can replace source label %s at step %d.", operand, defined[index]);
      return false;
    }
    output->entry_labels[entries].step = defined[index];
    strcpy(output->entry_labels[entries].source_label, operand);
    strcpy(output->entry_labels[entries++].label, aliases[index]);
  }
  if (entries) repeated->spare.allocated = spare.allocated;
  return entries != 0;
}

typedef struct {
  const command *label, *call;
  int start, end;
} subroutine_copy;

/* Give stored calls their own copy of a shared routine, leaving the
   keyboard entry in place so its RTN can stop and resume in sequence. */
static bool split_shared_returns(const flow_step flow[], int count, repeated_labels *labels,
                                 const command *choices, size_t size, bool marked[],
                                 subroutine_copy copies[128], bool numeric_entries) {
  int last = 0, before_last = 0;
  for (int i = flow[0].next, prior = 0; i < count; prior = i, i = flow[i].next) {
    if (!numeric_entries && !strcmp(flow[i].name, "NOP")) continue;
    before_last = prior;
    last = i;
  }
  bool needs_end_return = strcmp(flow[last].name, "RTN") != 0;
  if (needs_end_return ?
      (!numeric_entries || marked[last] || skips_instruction(flow[last].name) ||
       !strncmp(flow[last].name, "GTO", 3)) :
      (numeric_entries && skips_instruction(flow[before_last].name))) return false;
  bool copied = false;
  bool redirected[128] = {0};
  for (int i = 0; i < count; i = flow[i].next) {
    const char *entry = flow[i].name;
    unsigned name = (unsigned char)entry[3];
    bool public_label = numeric_entries ? isdigit(name) : name >= 'A' && name <= 'E';
    if (strncmp(entry, "LBL", 3) || !public_label || entry[4] || !marked[i]) continue;
    if (labels->definitions[name] != 1 &&
        (numeric_entries || find_source_label(flow, count, 0, entry + 3) != i + 1)) continue;
    int end = flow[i].next;
    int entries[16] = {i}, entries_count = 1;
    bool previous_skips = false, can_wrap = numeric_entries;
    for (; end < last; end = flow[end].next) {
      const char *op = flow[end].name;
      if (!strcmp(op, "RTN") || !strncmp(op, "GTO", 3) ||
          (!numeric_entries && (skips_instruction(op) || !strncmp(op, "GSB", 3))))
        break;
      if (!strncmp(op, "LBL", 3)) {
        unsigned inner = (unsigned char)op[3];
        if (!numeric_entries || !isdigit(inner) || op[4] || !marked[end] ||
            labels->definitions[inner] != 1) break;
        entries[entries_count++] = end;
      }
      previous_skips = skips_instruction(op);
      can_wrap &= strcmp(op, "R/S") && strncmp(op, "GSB", 3);
    }
    if (end >= last || !marked[end] || previous_skips || strcmp(flow[end].name, "RTN") ||
        !strcmp(flow[flow[end].next].name, "NOP")) continue;
    bool still_called[NP_PROG_MAX_STEPS] = {0};
    bool trial[128];
    memcpy(trial, redirected, sizeof trial);
    for (int n = 0; n < entries_count; n++)
      trial[(unsigned char)flow[entries[n]].name[3]] = true;
    if (!mark_subroutines(flow, count, trial, true, !numeric_entries, still_called) ||
        still_called[end]) continue;

    slot_plan spare = labels->spare;
    const command *entry_labels[16];
    int n = 0;
    for (; n < entries_count; n++) {
      char operand[4], label[MAX_NAME];
      char original = flow[entries[n]].name[3];
      if (!allocate_slot_label(&spare, choices, size, original, operand)) break;
      snprintf(label, sizeof label, "LBL%s", operand);
      entry_labels[n] = find_command(choices, size, label);
    }
    if (n < entries_count) continue;
    for (n = 0; n < entries_count; n++) {
      int entry_step = entries[n];
      unsigned original = (unsigned char)flow[entry_step].name[3];
      const command *call = NULL;
      if (entries_count == 1 && can_wrap) {
        char name[MAX_NAME];
        snprintf(name, sizeof name, "GSB%s", entry_labels[n]->name + 3);
        call = find_command(choices, size, name);
      }
      copies[original] = (subroutine_copy){entry_labels[n], call, flow[entry_step].next, n ? -1 : end};
    }
    labels->spare = spare;
    memcpy(redirected, trial, sizeof redirected);
    memcpy(marked, still_called, sizeof still_called);
    copied = true;
  }
  return copied && needs_end_return;
}

/* A fixed alias changes internal control flow while retaining the public
   label and its original keyboard entry. */
static bool resolve_repeated_branch(repeated_labels *map, bool first_definition, int i, int width,
                                    char name[MAX_NAME], const command *choices, size_t count) {
  if (strlen(name) != 4 || strncmp(name, first_definition ? "GSB" : "GTO", 3) ||
      (unsigned char)name[3] >= 128 || map->definitions[(unsigned char)name[3]] < 2)
    return true;
  const int size = map->program->count;
  int destination = first_definition ? 0 : (i + width) % size;
  while (map->defined_at[destination] != name[3])
    destination = (destination + 1) % size;
  char *alias = map->alias_at[destination];
  if (!*alias && !allocate_slot_label(&map->spare, choices, count, '0', alias)) return false;
  strcpy(name + 3, alias);
  return true;
}

static bool hp25_conditional(const np_prog_step *step) {
  if (step->count != 2) return false;
  const char *shift = step->code[0], *key = step->code[1];
  bool f = !strcmp(shift, "14"), g = !strcmp(shift, "15");
  return (g && !strcmp(key, "41")) ||
         ((f || g) && (!strcmp(key, "61") || !strcmp(key, "71")));
}

void np_program_hp25_wrap(np_program *p) {
  const int limit = np_program_max_steps("29c");
  /* On the HP-25, GTO 00 stops at the top, and also fills the unused
     program steps. A stored HP-29C RTN at top level stops at its current
     position. An R/S at the last step advances back to the top, so jump
     to the reserved label just before it. Preserve source step numbers
     and provide a second exit when a final conditional can skip one. */
  const np_prog_step *last = &p->step[p->count - 1];
  bool last_is_exit = last->count == 2 && !strcmp(last->code[0], "13") &&
                      !strcmp(last->code[1], "9");
  int before_exit = p->count - 1 - last_is_exit;
  bool can_skip = before_exit >= 0 && hp25_conditional(&p->step[before_exit]);
  int exits = 1 + can_skip - last_is_exit;
  while (p->count < limit) {
    np_prog_step *step = &p->step[p->count++];
    if (exits > 0) {
      *step = (np_prog_step){.number = -1, .count = 2, .code = {"13", "9"}};
      exits--;
    } else if (p->count == limit - 1) {
      *step = (np_prog_step){.number = -1, .count = 3, .code = {"15", "13", "9"}};
    } else {
      *step = single("74");
    }
    step->line = last->line;
  }
}

#include "program_translate_predicates.inc"
#include "program_translate_display.inc"

/* A straight tail at the end can be a subroutine and a keyboard
   continuation. Its label is the one entry into the shared body. */
static int shared_return_tail(const flow_step flow[], int count, const bool in_subroutine[]) {
  int start = -1;
  for (int i = 0; i < count; i = flow[i].next) {
    const char *name = flow[i].name;
    if (!strncmp(name, "LBL", 3)) {
      start = in_subroutine[i] ? i : -1;
    } else if (label_instruction(name) || skips_instruction(name) ||
               !strcmp(name, "R/S") || !strcmp(name, "RTN")) {
      start = -1;
    }
  }
  for (int i = 0; start >= 0 && i < start; i = flow[i].next) {
    if (!in_subroutine[i]) continue;
    const char *name = flow[i].name;
    if (!strncmp(name, "GTO", 3)) {
      if (flow_destination(flow, count, i, false) == start) return -1;
    } else if (strcmp(name, "RTN") &&
               (flow[i].next == start ||
                (skips_instruction(name) && flow[i].next + 1 == start))) {
      return -1;
    }
  }
  return start;
}

static bool print_lift_is_dead(const flow_step flow[], int count, int first) {
  if (first >= count) return false;
  int queue[NP_PROG_MAX_STEPS], end = 0;
  bool marked[NP_PROG_MAX_STEPS] = {0};
  queue_flow(first, count, marked, queue, &end);
  for (int head = 0; head < end; head++) {
    int step = queue[head];
    const char *name = flow[step].name;
    if (overwrites_lift(name)) continue;
    /* A stop, return or call can expose the state to keyboard input.
       Stores and display-format changes do not consume lift. */
    bool transparent = (label_instruction(name) && strncmp(name, "GSB", 3)) ||
                       skips_instruction(name) || !strncmp(name, "STO", 3) ||
                       printer_spacing(name) || shows_x(name) || shows_stack(name) ||
                       !strcmp(name, "NOP") || display_mode(name) >= 0 || dsp_digit(name) ||
                       !strncmp(name, "SF", 2) || !strncmp(name, "CF", 2);
    if (!flow[step].next || !transparent) return false;
    if ((!strncmp(name, "GTO", 3) && !strcmp(name, "GTO@0")) ||
        (strncmp(name, "GTO", 3) && flow[step].next == count) ||
        !flow_successors(flow, count, step, false, false, marked, queue, &end)) return false;
    if (skips_instruction(name)) {
      int next = flow[step].next;
      int past = strstr(name, ":SKIP2") ? next + 2 : next + 1;
      if (past >= count) return false;
    }
  }
  return true;
}
#include "program_translate_math.inc"
#include "program_translate_banks.inc"

enum { RESTRUCTURE = 1u, FLEX_LABELS = 2u, BUILD_PREDICATES = 4u, SHARE_LABELS = 8u,
       RESOLVE_SELECTOR = 16u, TRY_BANK_COPIES = 32u, BANK_FLAG = 64u, COMPACT_LABELS = 128u,
       RESOLVE_DATA_INDEX = 256u };

static bool plan_listing(np_program *program, const char *target, np_prog_report *report,
                                        uint8_t *stack_live_after, unsigned entry_keys, unsigned rewrite,
                                        const int *inlined_jumps) {
  bool restructure = (rewrite & RESTRUCTURE) != 0;
  size_t source_count = is_hp65(program->model) ? NP_HP65_CODE_COUNT :
                        is_hp95c(program->model) ? hp95c_count :
                        np_progmem_mnemonic_catalog_count(program->model);
  size_t target_count = is_hp65(target) ? NP_HP65_CODE_COUNT :
                        is_hp95c(target) ? hp95c_count :
                        np_progmem_mnemonic_catalog_count(target);
  report->status = NP_PROG_MODEL_MISMATCH;
  report->first_bad_step = -1;
  report->message[0] = 0;
  report->requires_clear = false;
  if (!source_count || !target_count) {
    snprintf(report->message, sizeof report->message,
             "Keystroke conversion is unavailable for this calculator pair. "
             "Switch to the calculator named in the listing to load it.");
    return false;
  }

  bool from55 = is_hp55(program->model), to55 = is_hp55(target);
  bool from95 = is_hp95c(program->model), to95 = is_hp95c(target);
  bool from65 = is_hp65(program->model);
  bool hp25_to_hp34c = (!strcmp(program->model, "25") || !strcmp(program->model, "25c")) &&
                      !strcmp(target, "34c");
  bool label_addresses = np_program_step_targets(program->model) &&
                         !np_program_step_targets(target) && !hp25_to_hp34c;
  bool address_labels = np_program_step_targets(target) && !np_program_step_targets(program->model);
  bool address_slots = address_labels && from95;
  command *choices = NULL;
  size_t count = 0;
  np_program *output = malloc(sizeof *output);
  if (!output || !build_catalog(target, &choices, &count)) {
    free(output);
    snprintf(report->message, sizeof report->message, "Out of memory translating the listing.");
    return false;
  }
  command *source_choices = NULL;
  size_t source_size = 0;
  if (from65 && !build_catalog(program->model, &source_choices, &source_size)) {
    free(choices);
    free(output);
    snprintf(report->message, sizeof report->message, "Out of memory translating the listing.");
    return false;
  }
  *output = *program;
  output->count = 0;
  memset(output->register_redirect, 0, sizeof output->register_redirect);
  memset(output->initial_flag_register, 0, sizeof output->initial_flag_register);
  memset(output->software_flag_register, 0, sizeof output->software_flag_register);
  output->software_flag_scratch[0] = 0;
  memset(output->entry_labels, 0, sizeof output->entry_labels);
  if (from65 && is_hp6797(target)) {
    snprintf(output->model, sizeof output->model, "%s", target);
    bool ok = hp65_to_hp6797(program, output, source_choices, source_size, choices, count,
                            report, stack_live_after, entry_keys);
    if (ok) {
      *program = *output;
      report->status = NP_PROG_OK;
    }
    free(source_choices);
    free(choices);
    free(output);
    return ok;
  }
  int register_map[DATA_REGISTERS];
  uint64_t occupied = 0;
  register_use direct_use = {0};
  np_program_visit_listing(program, inspect_registers, &direct_use);
  bool flatten_banks = is_hp6797(program->model) && direct_use.swaps_banks &&
                       !find_command(choices, count, "P<>S");
  for (int reg = 0; reg < DATA_REGISTERS; reg++) register_map[reg] = reg;
  bool resolve_data = is_hp6797(program->model) && !is_hp6797(target) &&
                      (direct_use.indirect || direct_use.selector_arithmetic) &&
                      (flatten_banks || (rewrite & RESOLVE_DATA_INDEX));
  if (!flatten_banks && !resolve_data &&
      (!map_statistic_registers(program, target, choices, count, register_map, &occupied, report) ||
       !map_topcat_registers(program, target, choices, count, register_map, &occupied, report))) {
    free(source_choices);
    free(choices);
    free(output);
    return false;
  }
  if ((is_hp65(target) || program->hp65_entry_hints) && is_hp6797(program->model))
    occupied |= program->data_card_registers;
  slot_plan slots = {0};
  if (from95 && !to95 && !address_slots && !plan_slots(program, choices, count, &slots, report)) {
    free(source_choices);
    free(choices);
    free(output);
    return false;
  }
  bool flatten_slots = slots.allocated != 0;
  int slot_start[4] = {0}, slot_end[4] = {0};
  unsigned slot_count = 0;
  if (address_slots)
    for (int i = 0; i < program->count; i++) {
      unsigned slot = source_slot(&program->step[i]);
      if (!slot_start[slot]) {
        slot_start[slot] = i + 1;
        slot_count++;
      }
      slot_end[slot] = i + 1;
    }
  const command *slot_return = from95 && !to95 && (flatten_slots || program->count > 1)
                               ? command_width(choices, count, "RTN") : NULL;
  if (slot_count > 1 && !slot_return) {
    snprintf(report->message, sizeof report->message,
             "The target has no RTN to preserve the separate ends of the HP-95C program slots.");
    free(source_choices);
    free(choices);
    free(output);
    return false;
  }
  bool single_slot_return = slot_return && !flatten_slots;
  memcpy(output->slot_label, slots.entry, sizeof output->slot_label);
  register_use counter = {0};
  const char *smaller_index = shorter_index_bank(program->model, target);
  bool from_woodstock = counter_uses_r0(program->model);
  bool reassign_counter = from_woodstock && (to95 || is_hp6797(target));
  bool native_index = from_woodstock && !counter_uses_r0(target) &&
                      command_width(choices, count, "STOI");
  bool native_voyager_search = is_hp6797(program->model) &&
                               (!strcmp(target, "11c") || !strncmp(target, "15c", 3));
  bool classic_to_spice = from65 && !strcmp(target, "34c");
  if (smaller_index || reassign_counter || native_index || native_voyager_search || classic_to_spice || restructure)
    counter = direct_use;
  /* A declared selector stays in the primary bank and cannot alias R0
     or name a negative absolute branch destination. */
  bool relocate_index = native_index && program->indirect_index_max &&
                        (counter.indirect || counter.indirect_branch) &&
                        (!counter.statistics || !counter.indirect) &&
                        !counter.clears_registers && !counter.swaps_banks &&
                        !counter.implicit_counter && !(counter.access[0] & ~3u) &&
                        !counter.access[INDEX_REGISTER];
  bool preserve_resume = (return_resumes_here(program->model) || from65) &&
                         (!strcmp(target, "11c") || !strncmp(target, "15c", 3) ||
                          !strncmp(target, "16c", 3) ||
                          (is_hp65(target) && (is_hp6797(program->model) || label_addresses)) ||
                          ((from_woodstock || from95 || label_addresses || from65 ||
                            is_hp6797(program->model)) && !strcmp(target, "34c")));
  bool no_target_return = restructure && address_labels && !command_width(choices, count, "RTN");
  bool source_resets_on_return = !strncmp(program->model, "1", 1) || !strcmp(program->model, "34c");
  bool reset_on_return = address_labels && !strncmp(target, "33", 2) &&
                         source_resets_on_return &&
                         !return_resumes_here(program->model);
  bool implicit_return = !strcmp(program->model, "11c") && is_hp6797(target);
  bool classic_tail = !strcmp(program->model, "11c") && is_hp65(target);
  flow_step flow[NP_PROG_MAX_STEPS] = {0};
  bool described = (preserve_resume || single_slot_return || (reassign_counter && to95) ||
                    implicit_return || classic_tail || address_labels || label_addresses || restructure ||
                    (native_index && counter.indirect) || flatten_banks || resolve_data) &&
                   describe_flow(program, flow);
  if (inlined_jumps && described)
    for (int i = 0; i < program->count; i = flow[i].next)
      if (inlined_jumps[i])
        snprintf(flow[i].name, MAX_NAME, "GTO@%d", inlined_jumps[i] < 0 ? 0 : inlined_jumps[i]);
  int bank_index[NP_PROG_MAX_STEPS];
  int unresolved_step = 0;
  index_resolution resolution = resolve_data && described ?
      resolve_bank_indices(flow, program->count, bank_index, false, &unresolved_step) : INDEX_UNPROVEN;
  const int *resolved_bank = resolution == INDEX_RESOLVED ? bank_index : NULL;
  if (resolve_data && !resolved_bank) {
    const char *reason = resolution == INDEX_OUT_OF_RANGE ? "I is outside the source register range" :
                         resolution == INDEX_VARIES ? "different paths set I to different registers" :
                         resolution == INDEX_INDIRECT_COUNTER ? "the target cannot count through I with these banks" :
                         "the listing does not establish which register I selects";
    if (unresolved_step)
      snprintf(report->message, sizeof report->message, "Indirect register at step %d: %s.",
               unresolved_step, reason);
    else
      snprintf(report->message, sizeof report->message,
               "Could not follow all paths to the indirect register. Set I before using it.");
    report->first_bad_step = unresolved_step - 1;
    free(source_choices);
    free(choices);
    free(output);
    return false;
  }
  bool map_banks = flatten_banks || resolved_bank;
  int indirect_index[NP_PROG_MAX_STEPS] = {0};
  bool bounded_index = native_index && counter.indirect && described &&
                       (to95 || !counter.implicit_counter) &&
                       bounded_woodstock_index(flow, program->count, to95 ? 16 : 10, indirect_index);
  if (smaller_index && counter.indirect && !bounded_index && !relocate_index && !resolved_bank) {
    snprintf(report->message, sizeof report->message,
             "%s %s The listing can obtain its register number at run time.", smaller_index,
             counter_uses_r0(program->model) && to95 ? "The source accepts indices through 29." : "");
    free(source_choices);
    free(choices);
    free(output);
    return false;
  }
  bool counter_to_index = relocate_index || (reassign_counter && counter.implicit_counter);
  bool needs_counter_clear = counter_to_index && to95 &&
                             (counter.counter_clear_pending || counter.counter_clear_observable) &&
                             !(described && counter_clear_is_dead(flow, program->count));
  if (counter_to_index && !relocate_index && ((counter.indirect && !bounded_index) ||
                           (counter.access[0] & ~3u) || counter.access[INDEX_REGISTER])) {
    snprintf(report->message, sizeof report->message,
             "The source counts in R0. Its %s cannot share the target's I register with the count.",
             counter.indirect && !bounded_index ? "indirect addressing" :
             counter.access[INDEX_REGISTER] ? "existing use of I" : "register arithmetic on R0");
    free(source_choices);
    free(choices);
    free(output);
    return false;
  }
  output->counter_in_index = counter_to_index;
  if (counter_to_index) occupied |= UINT64_C(1) << INDEX_REGISTER;
  bool index_to_r0 = is_hp6797(program->model) && counter_uses_r0(target) &&
                     direct_use.index_counter && !direct_use.access[0] &&
                     !direct_use.indirect && !direct_use.indirect_branch &&
                     !direct_use.swaps_banks && !direct_use.clears_registers;
  if (index_to_r0) {
    register_map[INDEX_REGISTER] = 0;
    occupied |= 1;
    record_register_redirect(output, INDEX_REGISTER, 0);
  }
  if (restructure && is_hp6797(program->model) && direct_use.index_counter &&
      !index_to_r0 && !direct_use.indirect && !direct_use.selector_arithmetic &&
      !direct_use.indirect_branch && !direct_use.swaps_banks && !direct_use.clears_registers &&
      !command_width(choices, count, "STOI") && !command_width(choices, count, "RCLI")) {
    const statistic_registers *layout = statistics_for(target);
    int limit = layout && layout->registers < LETTER_REGISTERS ? layout->registers : LETTER_REGISTERS;
    for (int reg = 0; reg < limit; reg++) {
      uint64_t bit = UINT64_C(1) << reg;
      if ((occupied & bit) ||
          !can_address(choices, count, direct_use.access[INDEX_REGISTER] | 3u, reg)) continue;
      if (address_labels && !can_address(choices, count, 0xcu, reg)) continue;
      register_map[INDEX_REGISTER] = reg;
      occupied |= bit;
      record_register_redirect(output, INDEX_REGISTER, reg);
      break;
    }
  }
  bank_plan banks = {0};
  if ((map_banks && (!described ||
                         !plan_bank_states(program, flow, &direct_use, resolved_bank, &banks, report) ||
                         !allocate_banked_registers(program, target, flow, &direct_use, resolved_bank, choices,
                                                    count, &banks, register_map, &occupied, report))) ||
      !map_missing_registers(program, target, choices, count, &direct_use, register_map, &occupied, report)) {
    if (!report->message[0])
      snprintf(report->message, sizeof report->message, "Could not follow the source register banks.");
    free(source_choices);
    free(choices);
    free(output);
    return false;
  }
  if (flatten_banks && banks.swaps && (rewrite & TRY_BANK_COPIES)) {
    snprintf(report->message, sizeof report->message, "Multiple bank states reach the same code.");
    free(source_choices);
    free(choices);
    free(output);
    return false;
  }
  int bank_flag = -1;
  if ((rewrite & BANK_FLAG) && flatten_banks && banks.swaps && banks.resolved &&
      !direct_use.statistics && !direct_use.clears_registers)
    bank_flag = spare_bank_flag(flow, program->count, choices, count);
  if (bank_flag >= 0) {
    char message[106];
    snprintf(message, sizeof message,
             "Clear flag %d before the first run. Keep it between runs to retain the selected register bank.",
             bank_flag);
    translation_warning(output, message);
  }
  if (map_banks)
    for (int reg = 0; reg < SECONDARY_REGISTERS; reg++)
      if (register_map[reg] != reg) record_register_redirect(output, reg, register_map[reg]);
  if (banks.drop_index)
    translation_warning(output, "The listing uses fixed register numbers in place of I.");
  if (flatten_banks && bank_flag < 0)
    translation_warning(output, banks.swaps ?
        "Program bank exchanges preserve their state between runs. Keep the spare bank registers." :
        "Bank registers are assigned from a primary-bank start. Use the program to exchange banks.");
  int flag_register[4] = {-1, -1, -1, -1}, flag_x = -1, flag_y = -1;
  bool flags_in_registers = false;
  bool known_flag[4] = {0}, initialize_flag[4] = {0};
  bool translate_flags = is_hp6797(program->model) && !is_hp6797(target) && program->count > 1;
  bool flag_labels = translate_flags && described && restructure && !address_labels && !label_addresses &&
                     !direct_use.indirect_branch;
  bool flag_addresses = translate_flags && described && restructure && address_labels &&
                        !direct_use.indirect_branch;
  bool flag_pair_test = to55 || is_hp65(target);
  bool software_flags = flag_addresses ||
                        (flag_labels && (flag_pair_test || !strcmp(target, "11c") ||
                                         !strcmp(target, "29c") || !strcmp(target, "19c")));
  bool flag_storage_safe = ((!direct_use.indirect && !direct_use.selector_arithmetic) || resolved_bank) &&
                           (!direct_use.swaps_banks || flatten_banks);
  if (translate_flags && described) {
    bool needed[4] = {0}, tested[4] = {0};
    for (int i = 0; i < program->count; i = flow[i].next) {
      unsigned flag;
      flag_op op = topcat_flag(flow[i].name, &flag);
      if (op) needed[flag] = true;
      if (op == FLAG_TEST) tested[flag] = true;
    }
    const statistic_registers *layout = statistics_for(target);
    int limit = layout && layout->registers < LETTER_REGISTERS ? layout->registers : LETTER_REGISTERS;
    for (unsigned flag = 0; flag < 4; flag++) {
      if (!needed[flag]) continue;
      known_flag[flag] = topcat_sets_flag(flow, program->count, flag, false);
      initialize_flag[flag] = !known_flag[flag] && flag < 3 && !is_hp65(target) &&
                              (program->source_flags_known & (1u << flag)) &&
                              (!direct_use.clears_registers || topcat_sets_flag(flow, program->count, flag, true));
      known_flag[flag] |= initialize_flag[flag];
      if (!software_flags || !flag_storage_safe || !known_flag[flag] ||
          native_flag_test(choices, count, flag)) continue;
      if (flag_x < 0) flag_x = statistic_scratch(choices, count, limit, &occupied);
      bool needs_y = flag_pair_test && tested[flag];
      if (needs_y && flag_y < 0) flag_y = statistic_scratch(choices, count, limit, &occupied);
      if (flag_x >= 0 && (!needs_y || flag_y >= 0))
        flag_register[flag] = statistic_scratch(choices, count, limit, &occupied);
    }
  }
  /* Woodstock's STO arithmetic through i reads the selector in R0.
     These targets take it from I. Keep R0 as a working register because
     the listing can change the selector with register arithmetic. */
  const command *exchange_r0 = command_width(choices, count, "X<>0");
  bool sync_arithmetic_index = native_index && program->indirect_index_max &&
                               !counter.statistics && !counter.indirect &&
                               !counter.indirect_branch &&
                               /* Bits 2–5 of direct_ops are the four STO arithmetic forms. */
                               !(counter.access[INDEX_REGISTER] & ~0x3cu);
  int index_scratch = -1;
  if (sync_arithmetic_index && is_hp6797(target)) {
    for (int reg = (int)program->indirect_index_max + 1; reg < 10; reg++) {
      if (occupied & (UINT64_C(1) << reg)) continue;
      index_scratch = reg;
      break;
    }
  }
  if (from_woodstock && direct_use.selector_arithmetic) {
    /* The existing selector synchronisation can reserve a register above
       its declared index bound. Other rewrites must also respect that
       bound, or leave the entire bank alone for a computed index. */
    unsigned bound = program->indirect_index_max;
    occupied |= bound ? (UINT64_C(1) << (bound + 1)) - 1 : UINT64_MAX;
  }
  int positions[NP_PROG_MAX_STEPS] = {0}, jumps[NP_PROG_MAX_STEPS];
  int skip_jumps[NP_PROG_MAX_STEPS] = {0};
  int conditions[NP_PROG_MAX_STEPS] = {0};
  comparison_branch comparisons[NP_PROG_MAX_STEPS] = {0};
  unsigned slot_returns[NP_PROG_MAX_STEPS] = {0};
  const command *mapped[NP_PROG_MAX_STEPS] = {0}, *predicates[NP_PROG_MAX_STEPS] = {0};
  const command *labels[NP_PROG_MAX_STEPS] = {0};
  const command *guard_entry[NP_PROG_MAX_STEPS] = {0}, *guard_skip[NP_PROG_MAX_STEPS] = {0};
  bool skips_next[NP_PROG_MAX_STEPS] = {0};
  int math_skip_at[NP_PROG_MAX_STEPS] = {0};
  bool math_skip_label[NP_PROG_MAX_STEPS] = {0};
  math_jumps math_transfers[NP_PROG_MAX_STEPS] = {0};
  unsigned math_live[NP_PROG_MAX_STEPS] = {0};
  bool have_math_flow = described, have_math_liveness = false;
  /* Expanded recipes can exceed the Web build's stack limit when kept
     in two full-size arrays alongside the other translation plans. */
  size_t steps = program->count > 0 ? (size_t)program->count : 1;
  command_sequence *before = calloc(2 * steps, sizeof *before);
  if (!before) {
    snprintf(report->message, sizeof report->message, "Out of memory planning the translated listing.");
    free(source_choices);
    free(choices);
    free(output);
    return false;
  }
  command_sequence *after = before + steps;
  bool added_branches = false;
  bool planned_skips = false;
  bool expanded_classic_counter = false, classic_counter_exit = false;
  bool fixed_repeated_labels = false;
  bool search_from_first = from65;
  bool cleared_steps_stop = !strncmp(program->model, "33", 2) || !strncmp(program->model, "38", 2);
  bool restart_at_end =
      ((counter_uses_r0(target) || is_hp6797(target)) &&
       (cleared_steps_stop || !strcmp(program->model, "12c"))) ||
      (cleared_steps_stop && is_hp65(target)) ||
      ((!strcmp(target, "19c") || is_hp6797(target) || is_hp65(target)) &&
       (!strcmp(program->model, "25") || !strcmp(program->model, "25c")));
  bool only_modes = true;
  bool repeat_hp65 = from65 && to95 && program->count > 1;
  unsigned next_label = 0;
  const command *exit_label = NULL, *exit_stop = NULL, *exit_restart = NULL;
  const command *padding_label = NULL;
  bool keyboard_entry[NP_PROG_MAX_STEPS] = {true};
  bool relabeled = false;
  bool resume_at_end = false;
  int max = is_hp65(target) ? NP_HP65_PROGRAM_STEPS : np_program_max_steps(target);
  /* The stock 15C starts with 322 steps. DIM can make more room on an
     individual calculator, but conversion must fit the fresh partition. */
  if (!strcmp(target, "15c")) max = NP_HP15C_FRESH_PROGRAM_BYTES;
  if (!strcmp(target, "16c")) max = 203;
  if (!max || max > NP_PROG_MAX_STEPS) max = NP_PROG_MAX_STEPS;
  repeated_labels repeated = {.program = program, .restructure = restructure};
  bool scanned_labels = search_from_first || native_voyager_search || implicit_return || restructure ||
                        (from_woodstock && preserve_resume);
  if (scanned_labels) np_program_visit_listing(program, inspect_labels, &repeated);
  char selectors[NP_PROG_MAX_STEPS] = {0};
  bool resolved_selectors = (rewrite & RESOLVE_SELECTOR) && described && is_hp6797(program->model) &&
                            resolve_literal_selectors(flow, program->count, selectors);
  char label_aliases[30][4] = {{0}};
  bool renamed_labels = restructure && described && !address_labels && !label_addresses &&
                        !from95 && remap_labels(program, flow, choices, count, &repeated,
                                                output, label_aliases, (rewrite & FLEX_LABELS) != 0,
                                                (rewrite & SHARE_LABELS) != 0, report);
  bool label_plan_failed = report->message[0] != 0;
  int relative_index = !resolved_selectors && native_voyager_search && described && counter.indirect_branch
                       ? constant_relative_index(flow, program->count, &counter) : 0;
  if (relative_index) {
    repeated_labels relocated = repeated;
    for (int i = 0; i < program->count; i = flow[i].next) {
      if (!strcmp(flow[i].name, "GTOI")) {
        int destination = i + relative_index;
        if (destination <= 0 || !flow[destination].next) {
          relative_index = 0;
          break;
        }
        char *alias = relocated.alias_at[destination];
        if (!*alias && !allocate_slot_label(&relocated.spare, choices, count, '0', alias)) {
          relative_index = 0;
          break;
        }
      }
    }
    if (relative_index) {
      /* This pass also checks destinations earlier than their branches. */
      for (int i = 0; i < program->count; i = flow[i].next) {
        if (flow[i].next < program->count && relocated.alias_at[flow[i].next][0] &&
            skips_instruction(flow[i].name))
          relative_index = 0;
      }
    }
    if (relative_index) {
      repeated = relocated;
      for (int i = 0; i < program->count; i = flow[i].next)
        if (!strcmp(flow[i].name, "GTOI"))
          snprintf(flow[i].name, MAX_NAME, "GTO@%d", i + relative_index + 1);
    }
  }
  /* Keep returns reachable with a pending call. HP-65 stored calls use the
     first definition, so a later label can still have a keyboard return. */
  bool in_subroutine[NP_PROG_MAX_STEPS] = {0};
  bool no_redirects[128] = {0};
  bool subroutines_known = (preserve_resume || reset_on_return || no_target_return ||
                            single_slot_return || implicit_return || classic_tail ||
                            (to95 && label_addresses && !strncmp(program->model, "33", 2))) && described &&
                           mark_subroutines(flow, program->count, no_redirects,
                                            preserve_resume && !single_slot_return && !label_addresses,
                                            search_from_first, in_subroutine);
  int shared_end = -1;
  if (address_labels && !strcmp(program->model, "11c") && subroutines_known &&
      !direct_use.indirect_branch && command_width(choices, count, "GSB@1") &&
      command_width(choices, count, "RTN"))
    shared_end = shared_return_tail(flow, program->count, in_subroutine);
  bool stop_for_return = subroutines_known && preserve_resume;
  subroutine_copy copies[128] = {0};
  bool copy_end_return = stop_for_return && (from65 || from_woodstock) && program->count < max &&
                         split_shared_returns(flow, program->count, &repeated, choices, count,
                                              in_subroutine, copies, from_woodstock);

  /* On the HP-65, searching for an undefined label zero runs through the
     start of program memory. Give the jump an explicit destination on
     ROMs that signal a missing label instead. */
  if (from65 && described && flow[0].next < program->count && !repeated.definitions['0'] &&
      (!strcmp(target, "34c") || !strcmp(target, "11c") ||
       !strncmp(target, "15c", 3))) {
    for (int i = 0; i < program->count; i = flow[i].next) {
      if (strcmp(flow[i].name, "GTO0")) continue;
      add_sequence(&before[0], find_command(choices, count, "LBL0"));
      break;
    }
  }

  bool previous_skips = false;
  int previous_step = -1;
  int skip_words_until = 0;
  int explicit_skip_until = 0, rewritten_test_arm_end = 0;
  bool omitted_steps = false;
  bool floating_math = flatten_banks && !strncmp(target, "16c", 3);
  if (floating_math) translation_warning(output, "Select floating-point mode before running this program.");
  bool inspected_print_flow = false;
  bool computed_print_entry = false;
  bool previous_may_be_skipped = false;
  bool reads_last_x = false;
  int polar_scratch = -1;
  if (classic_to_spice && described)
    for (int i = 0; i < program->count; i = flow[i].next)
      reads_last_x |= !strcmp(flow[i].name, "LASTX");
  char previous_name[MAX_NAME] = "";
  uint64_t display_states[NP_PROG_MAX_STEPS] = {0};
  bool have_display_states = false;
  uint64_t rounding_modes[NP_PROG_MAX_STEPS] = {0};
  bool have_rounding_modes = false;
  static const command omitted = {.name = "NOP"};
  bool ends_in_transfer = false;
  for (int i = 0; !label_plan_failed && i < program->count;) {
    const np_prog_step *step = &program->step[i];
    char label[72] = "", name[MAX_NAME] = "";
    int used = 1;
    const command *hp65 = from65 ? hp65_decode(source_choices, source_size, step, program->count - i) : NULL;
    bool known = from65 ? hp65 != NULL
                        : from55 ? hp55_group(step, program->count - i, &used, label)
                        : from95 ? np_hp95c_label(step, label)
                        : hp6797_group(program->model, step, program->count - i, &used, label)
                                  ? true : picker_label(program->model, step, label);
    if (hp65) {
      used = hp65->count;
      snprintf(label, sizeof label, "%.*s", (int)sizeof label - 1, hp65->name);
      snprintf(name, sizeof name, "%s", hp65->name);
    }
    bool named = known && (hp65 || make_name(program->model, step, label, name));
    if (named && inlined_jumps && inlined_jumps[i])
      snprintf(name, sizeof name, "%s", flow[i].name);
    if (repeat_hp65) {
      if (i + used == program->count)
        repeat_hp65 = !strcmp(name, "RTN");
      else if (!named || !strncmp(name, "LBL", 3) || !strncmp(name, "GTO", 3) ||
               !strncmp(name, "GSB", 3) || !strcmp(name, "RTN") || !strcmp(name, "R/S") ||
               skips_instruction(name))
        repeat_hp65 = false;
    }
    if (named && resolved_selectors && selectors[i]) name[3] = selectors[i];
    if (named && relative_index && !strcmp(name, "GTOI"))
      snprintf(name, sizeof name, "GTO%s", repeated.alias_at[i + relative_index]);
    if (named && bounded_index && !relocate_index && strstr(name, "(I)")) {
      char direct[MAX_NAME];
      direct_command(direct, name, 3, indirect_index[i]);
      strcpy(name, direct);
    }
    if (named && strncmp(name, "FIX", 3) && strncmp(name, "SCI", 3) &&
        strncmp(name, "ENG", 3) && strcmp(name, "DEG") && strcmp(name, "RAD") && strcmp(name, "GRD"))
      only_modes = false;
    if (restart_at_end && (!named || !strncmp(name, "GTO", 3) || !strncmp(name, "GSB", 3) ||
                           !strncmp(name, "LBL", 3) || !strcmp(name, "RTN") || strchr(name, '?')))
      restart_at_end = false;
    unsigned call_label = (unsigned char)name[3];
    if (named && !strncmp(name, "GSB", 3) && call_label < 128 &&
        !name[4] && copies[call_label].label)
      strcpy(name + 3, copies[call_label].label->name + 3);
    else if (named && !address_labels && (search_from_first || native_voyager_search) &&
        !resolve_repeated_branch(&repeated, search_from_first, i, used, name, choices, count)) {
      report->first_bad_step = i;
      snprintf(report->message, sizeof report->message,
               "There is no free label to preserve the destination of %s at step %d.", label, i + 1);
      break;
    }
    if (renamed_labels && named && label_instruction(name)) {
      int index = label_index(name + 3);
      if (index >= 0 && label_aliases[index][0]) strcpy(name + 3, label_aliases[index]);
    }
    if (named && is_hp6797(program->model) && !is_hp6797(target) &&
        indirect_store_arithmetic(name) && program->count > used && !resolved_bank) {
      report->first_bad_step = i;
      snprintf(report->message, sizeof report->message,
               "Step %d (%s) uses I to select a Topcat data register at run time.", i + 1, label);
      break;
    }
    if (named && counter_to_index) {
      if (!strcmp(name, "RCL0") || !strcmp(name, "STO0")) name[3] = 'I';
      if (!to95 && (!strcmp(name, "ISZ") || !strcmp(name, "DSZ"))) strcat(name, "I");
    }
    if (named && index_to_r0 && (!strcmp(name, "DSZI") || !strcmp(name, "ISZI")))
      name[3] = 0;
    if (named && from95 && counter_uses_r0(target) &&
        (!strcmp(name, "ISZ") || !strcmp(name, "DSZ"))) {
      report->first_bad_step = i;
      snprintf(report->message, sizeof report->message,
               "The loop at step %d counts I, but this calculator's loop counts register R0.", i + 1);
      break;
    }
    unsigned slot = flatten_slots || address_slots ? source_slot(step) : 0;
    if (named && flatten_slots && !strncmp(name, "LBL", 3) && !name[4] && isdigit((unsigned char)name[3])) {
      unsigned number = name[3] - '0';
      const char *alias = slots.first_jump[slot][number];
      if (*alias && slots.first_at[slot][number] == i + 1 && strcmp(alias, slots.entry[slot])) {
        char command_name[MAX_NAME];
        snprintf(command_name, sizeof command_name, "LBL%s", alias);
        if (!add_sequence(&before[i], command_width(choices, count, command_name))) {
          report_missing(report, label, i);
          break;
        }
      }
    }
    if (named && flatten_slots && !map_slot_branch(&slots, slot, name)) {
      report_missing(report, label, i);
      break;
    }
    bool banked = false;
    int guarded_bank_reg = -1;
    char guarded_bank_op[5] = "";
    if (named) {
      size_t prefix;
      int indexed = resolved_bank ? resolved_bank[i] : -1;
      int reg = bank_operand(name, indexed, &prefix);
      if (reg >= 0 && map_banks) {
        bool depends_on_bank = reg < 10 || reg >= SECONDARY_REGISTERS;
        if (bank_flag >= 0 && banks.state[i] == BOTH_BANKS && depends_on_bank) {
          guarded_bank_reg = reg;
          snprintf(guarded_bank_op, sizeof guarded_bank_op, "%.*s", (int)prefix, name);
        } else if (!banks.swaps || bank_flag >= 0) {
          reg = bank_register(reg, banks.state[i]);
        }
      }
      if (reg >= 0 && register_map[reg] >= 0 && (register_map[reg] != reg || indexed >= 0)) {
        char remapped[MAX_NAME];
        direct_command(remapped, name, prefix, register_map[reg]);
        strcpy(name, remapped);
        banked = register_map[reg] >= SECONDARY_REGISTERS;
        record_register_redirect(output, reg, register_map[reg]);
      }
    }
    bool next_in_slot = i + used < program->count &&
                        ((!flatten_slots && !address_slots) || slot == source_slot(step + used));
    if (named && from_woodstock && native_index && indirect_store_arithmetic(name)) {
      if (sync_arithmetic_index && exchange_r0) {
        if (!add_sequence(&before[i], exchange_r0) ||
            !add_sequence(&before[i], command_width(choices, count, "STOI")) ||
            !add_sequence(&before[i], exchange_r0)) {
          report_missing(report, "Copying R0 to the indirect selector I", i);
          break;
        }
        snprintf(name + 4, sizeof name - 4, "(I)");
      } else if (index_scratch >= 0) {
        char save[MAX_NAME], restore[MAX_NAME];
        direct_command(save, "STO", 3, index_scratch);
        direct_command(restore, "RCL", 3, index_scratch);
        const command *clx = command_width(choices, count, "CLX");
        if (!add_sequence(&before[i], command_width(choices, count, save)) ||
            !add_sequence(&before[i], clx) ||
            !add_sequence(&before[i], command_width(choices, count, "RCL0")) ||
            !add_sequence(&before[i], command_width(choices, count, "STOI")) ||
            !add_sequence(&before[i], clx) ||
            !add_sequence(&before[i], command_width(choices, count, restore))) {
          report_missing(report, "Copying R0 to I without changing the stack", i);
          break;
        }
      } else if (program->count > 1) {
        snprintf(output->warning, sizeof output->warning,
                 "This target does not use R0 to select the register for indirect store arithmetic.");
      }
    }
    bool terminal_return = label_addresses && !strncmp(program->model, "33", 2) &&
                           program->count > 1 && !next_in_slot && !strcmp(name, "RTN");
    bool terminal_needs_stop = terminal_return && (preserve_resume || to95);
    if (named && ((stop_for_return && next_in_slot) || terminal_needs_stop) &&
        subroutines_known && !in_subroutine[i] && !strcmp(name, "RTN")) {
      const command *next = from65 ? hp65_decode(source_choices, source_size, step + used,
                                                program->count - i - used) : NULL;
      if (!from65 || (next && strcmp(next->name, "NOP")))
        strcpy(name, "R/S");
    }
    if (terminal_return && (!terminal_needs_stop || !strcmp(name, "R/S")))
      resume_at_end = relabeled = true;
    if (terminal_needs_stop && !resume_at_end && !output->warning[0])
      snprintf(output->warning, sizeof output->warning,
               "A final subroutine return used from the keyboard can restart sooner on this target.");
    const command *entry = named ? command_width(choices, count, name) : NULL;
    bool single_command = i == 0 && used == program->count;
    if (is_hp6797(program->model) && !is_hp6797(target) && previous_skips && used == 2 &&
        display_mode(name) >= 0 && !single_command) {
      /* The next raw word still executes when the mode word is skipped. */
      used = 1;
      named = picker_label(program->model, step, label) && make_name(program->model, step, label, name);
      entry = NULL;
    }
    if (named && !single_command) {
      char format[8], target_format[8];
      bool topcat_format = is_hp6797(program->model) && !is_hp6797(target) &&
                           (dsp_digit(name) || (display_mode(name) >= 0 && !name[3]));
      bool adapted_format = false;
      if (topcat_format) {
        if (!have_display_states) have_display_states = topcat_display_states(program, display_states, false, inlined_jumps);
        if (!have_display_states || !topcat_display_operand(name, display_states[i], format)) {
          snprintf(report->message, sizeof report->message,
                   "Step %d (%s) can be reached with different display settings.", i + 1, label);
          report->first_bad_step = i;
          break;
        }
        adapted_format = true;
      } else if (!entry || (simple_scientific(program->model) && !strcmp(name, "SCI") &&
                            !simple_scientific(target))) {
        adapted_format = display_alias(program->model, target, name, format);
      }
      if (adapted_format) {
        const char *mapped_format = display_alias("", target, format, target_format) ? target_format : format;
        entry = find_command(choices, count, mapped_format);
        if (!entry) {
          snprintf(report->message, sizeof report->message,
                   "Target calculator does not provide %s (step %d).", format, i + 1);
          report->first_bad_step = i;
          break;
        }
        if (previous_skips && entry->count > 1 && !label_addresses) {
          snprintf(report->message, sizeof report->message,
                   "The display change at step %d needs more words than the preceding test can skip.", i + 1);
          report->first_bad_step = i;
          break;
        }
      }
    }
    if (no_target_return && !entry && !strcmp(name, "RTN")) {
      if (!subroutines_known || in_subroutine[i]) {
        report_missing(report, "RTN with a pending call on a target with no subroutine return", i);
        break;
      }
      if (!source_resets_on_return && (from65 || return_resumes_here(program->model)))
        entry = command_width(choices, count, "R/S");
    }
    /* A clear can precede a sample update or a return that displays the
       current result. The 95C can also store a new sample after a resume. */
    const char *following = i + used < program->count ? flow[i + used].name : "";
    unsigned flag;
    bool expanded_flag_test = false;
    flag_op flag_operation = translate_flags ? topcat_flag(name, &flag) : FLAG_NONE;
    if (flag_operation) {
      const command *native = native_flag_test(choices, count, flag);
      /* On the financial models CF0 enters a cash flow. A matching
         catalog spelling alone does not implement a programmable flag. */
      if (!native && flag_operation != FLAG_TEST) entry = NULL;
      if (described && (!native || flag == 3) && !known_flag[flag] && restructure) {
        report->first_bad_step = i;
        snprintf(report->message, sizeof report->message,
                 "The listing can test flag %u before setting it. Its value can come from the keyboard or an earlier card.",
                 flag);
        break;
      }
      if (flag_operation == FLAG_TEST && native && flag < 2) {
        entry = native;
      } else if ((flag_labels || flag_addresses) && !previous_skips && i >= skip_words_until) {
        int execute = i + used, skip = execute + 1;
        if (flag_operation == FLAG_TEST && skip < program->count && flow[skip].next &&
            !skips_instruction(flow[execute].name) &&
            (!number_entry_step(flow[execute].name) || !number_entry_step(flow[skip].name)) &&
            (native || flag_register[flag] >= 0) &&
            (flag != 3 || known_flag[flag])) {
          command_sequence body = {0};
          bool built = flag_pair_test && !native
                       ? plan_flag_pair_test(choices, count, to55, flag, flag_register[flag], flag_x, flag_y,
                                             &repeated.spare, repeated.alias_at[skip], skip + 1,
                                             &math_transfers[i], &body)
                       : flag_labels
                       ? plan_flag_test(choices, count, native, flag, flag_register[flag], flag_x,
                                        &repeated.spare, repeated.alias_at[skip], &body)
                       : !native && plan_flag_address(choices, count, flag, flag_register[flag],
                                                      flag_x, skip + 1, &math_transfers[i], &body);
          if (built) {
            after[i] = body;
            expanded_flag_test = true;
            explicit_skip_until = rewritten_test_arm_end = skip;
            entry = &omitted;
            planned_skips = omitted_steps = true;
            flags_in_registers |= !native;
            if (!native && initialize_flag[flag]) {
              char operand[MAX_NAME];
              direct_command(operand, "", 0, flag_register[flag]);
              snprintf(output->initial_flag_register[flag], sizeof output->initial_flag_register[flag],
                       "%.3s", operand);
              translation_warning(output, "The load sets the starting flags specified by the source.");
            }
          }
        }
      }
      if (!entry && flag_operation != FLAG_TEST && flag_register[flag] >= 0) {
        command_sequence body = {0};
        bool built = add_register_command(&body, choices, count, "STO", flag_x) &&
                     store_flag(&body, choices, count, flag_register[flag], flag_operation == FLAG_SET) &&
                     restore_value(&body, choices, count, flag_x);
        if (built && (previous_skips || i < skip_words_until)) {
          const command *test = previous_step >= 0 ? mapped[previous_step] : NULL;
          int next = i + used;
          bool already_guarded = i < explicit_skip_until && next <= explicit_skip_until;
          bool can_guard = previous_skips && i >= skip_words_until && test && test->count == 1 &&
                           !strcmp(test->name, previous_name) && !before[previous_step].used &&
                           !after[previous_step].used && next < program->count && flow[next].next;
          if (already_guarded) {
            built = true;
          } else if (can_guard && command_width(choices, count, "GTO@1")) {
            math_skip_at[i] = next + 1;
          } else {
            built = can_guard && !address_labels &&
                    plan_math_guard(choices, count, &repeated.spare, repeated.alias_at[next], &before[i]);
            math_skip_label[i] = built;
            planned_skips |= built;
          }
        }
        if (built) {
          after[i] = body;
          entry = &omitted;
          flags_in_registers = omitted_steps = true;
        }
      }
      if (!entry && software_flags && known_flag[flag] && flag_storage_safe &&
          !native && flag_register[flag] < 0) {
        report->status = NP_PROG_TOO_LONG;
        report->first_bad_step = i;
        snprintf(report->message, sizeof report->message,
                 "Capacity: no free register can hold flag %u at step %d.", flag, i + 1);
        break;
      }
    }
    bool classic_counter = !strcmp(name, "DSZ:SKIP2");
    bool scalar_counter = (from_woodstock && (!strcmp(name, "ISZ") || !strcmp(name, "DSZ"))) ||
                          (is_hp6797(program->model) && (!strcmp(name, "ISZI") || !strcmp(name, "DSZI")));
    if (to95 && scalar_counter && is_hp6797(program->model) && !single_command)
      entry = command_width(choices, count, name[0] == 'I' ? "ISZ" : "DSZ");
    bool counter_needs_lift = to95 && scalar_counter &&
                              (previous_may_be_skipped ||
                               (!enables_lift(previous_name) && strncmp(previous_name, "LBL", 3)));
    if (entry && counter_needs_lift && !single_command && !previous_skips && i >= skip_words_until) {
      /* The 95C counter preserves incoming lift. Two exchanges give it
         the Woodstock counter's enabled lift without touching LAST X. */
      const command *exchange = command_width(choices, count, "X<>Y");
      if (add_sequence(&before[i], exchange) && add_sequence(&before[i], exchange))
        counter_needs_lift = false;
    }
    if ((!entry || counter_needs_lift) && !single_command && !previous_skips && i >= skip_words_until &&
        (classic_counter || scalar_counter) && restructure && described &&
        (!address_labels || classic_counter ||
         (is_hp6797(program->model) && register_map[INDEX_REGISTER] != INDEX_REGISTER)) &&
        !label_addresses && !direct_use.indirect_branch) {
      int reg = classic_counter ? register_map[8] : counter_to_index ? INDEX_REGISTER :
                from_woodstock ? register_map[0] : register_map[INDEX_REGISTER];
      int next = i + used;
      int skip = next + (classic_counter ? 2 : 1);
      int prior = next;
      while (prior < program->count && flow[prior].next < skip) prior = flow[prior].next;
      bool lift_ok = !classic_counter ||
                     (!previous_may_be_skipped && (enables_lift(previous_name) || !strcmp(previous_name, "X<>Y"))) ||
                     (print_lift_is_dead(flow, program->count, next) &&
                      print_lift_is_dead(flow, program->count, skip));
      if (lift_ok && skip < program->count && flow[skip].next && !skips_instruction(flow[prior].name) &&
          (!number_entry_step(flow[prior].name) || !number_entry_step(flow[skip].name))) {
        const statistic_registers *layout = statistics_for(target);
        int limit = layout && layout->registers < LETTER_REGISTERS ? layout->registers : LETTER_REGISTERS;
        uint64_t reserved = occupied | (UINT64_C(1) << reg);
        command_sequence body = {0};
        bool short_classic = classic_counter && classic_literal_counter(flow, i) &&
            plan_small_classic_counter(choices, count, reg, reserved, limit, &repeated.spare,
                                       repeated.alias_at[skip], skip + 1, &math_transfers[i], &body);
        bool planned = short_classic;
        if (short_classic) {
          after[i] = body;
        } else if (address_labels) {
          body = (command_sequence){0};
          planned = classic_counter ?
              plan_classic_counter_address(choices, count, reg, reserved, limit, skip + 1,
                                           &math_transfers[i], &body) :
              plan_scalar_counter_address(choices, count, reg, name[0] == 'I', reserved, limit, to55,
                                          skip + 1, &math_transfers[i], &body);
          if (planned) after[i] = body;
        } else {
          planned = plan_counter(choices, count, classic_counter, name[0] == 'I',
                                 reg, reserved, limit, &repeated.spare, repeated.alias_at[skip],
                                 &before[i], &after[i]);
        }
        if (planned) {
          entry = &omitted;
          planned_skips = omitted_steps = true;
          expanded_classic_counter |= classic_counter;
          if (classic_counter && reg != 8) record_register_redirect(output, 8, reg);
          translation_warning(output, "Counter skips use extra steps, which can change the timing.");
        }
      }
    }
    if (counter_needs_lift && entry != &omitted && !single_command) {
      report_missing(report, "DSZ/ISZ with the source stack lift and conditional skip", i);
      break;
    }
    if (entry && reads_last_x && !strcmp(name, "R->P")) {
      if (previous_skips || i < skip_words_until) {
        report_missing(report, "Preserving LAST X across a conditional rectangular-to-polar conversion", i);
        break;
      }
      uint64_t used_registers = occupied;
      int old_x = statistic_scratch(choices, count, 20, &used_registers);
      int radius = statistic_scratch(choices, count, 20, &used_registers);
      const command *clx = find_command(choices, count, "CLX");
      /* The Classic conversion saves its input X. The Spice conversion
         leaves LAST X alone. FRAC records the original X without altering
         the other stack levels, then we put the radius back in X. */
      if (radius < 0 ||
          !add_register_command(&before[i], choices, count, "STO", old_x) ||
          !add_register_command(&after[i], choices, count, "STO", radius) ||
          !add_sequence(&after[i], clx) ||
          !add_register_command(&after[i], choices, count, "RCL", old_x) ||
          !add_sequence(&after[i], find_command(choices, count, "FRAC")) ||
          !add_sequence(&after[i], clx) ||
          !add_register_command(&after[i], choices, count, "RCL", radius)) {
        report_missing(report, "Preserving LAST X after rectangular-to-polar conversion needs two free registers", i);
        break;
      }
      polar_scratch = radius;
    }
    bool collapsed_space_test = false;
    if (restructure && described && scanned_labels && is_hp6797(program->model) &&
        !previous_skips && i >= skip_words_until && i >= explicit_skip_until &&
        !direct_use.indirect_branch && name[0] == 'X' && strchr(name, '?') && printer_spacing(following) && next_in_slot &&
        (!strcmp(target, "11c") || !strcmp(target, "34c") || !strncmp(target, "15c", 3))) {
      /* The comparison enables lift and ends number entry on Topcat.
         Both outcomes continue past SPACE. A label has those stack
         effects on the target without interrupting the next number. */
      if (!padding_label) padding_label = one_word_padding(choices, count, &repeated.spare);
      if (padding_label) {
        entry = padding_label;
        used = flow[i + used].next - i;
        collapsed_space_test = omitted_steps = true;
      }
    }
    char next_print_step[MAX_NAME];
    bool spacing = printer_spacing(name);
    int inert_address = -1;
    if (!entry && !single_command && (spacing || !strcmp(name, "NOP"))) {
      char next_name[MAX_NAME], next_label_text[72];
      int next_width;
      int next = i + used;
      bool next_digit = next < program->count &&
                        name_command(program, next, source_choices, source_size,
                                     next_name, next_label_text, &next_width) &&
                        number_entry_step(next_name);
      bool skipped = previous_skips || i < skip_words_until;
      bool closed_entry = described && (from65 || is_hp6797(program->model)) &&
                          !previous_may_be_skipped && !direct_use.indirect_branch &&
                          !math_absolute_entry(program, flow, i) &&
                          (overwrites_lift(previous_name) || enables_lift(previous_name));
      bool separates_digits = !spacing && next_digit && !closed_entry;
      if (!skipped && !separates_digits) {
        entry = &omitted;
      } else if (spacing) {
        entry = find_command(choices, count, "SPACE:NO-PRINT");
        if (!entry && !next_digit) entry = find_command(choices, count, "NOP");
      }
      if (!entry && (!spacing || !next_digit || closed_entry)) {
        /* A one-word transfer to the next step also ends digit entry. */
        const command *advance = command_width(choices, count, "GTO@1");
        if (advance && advance->count == 1) {
          entry = advance;
          inert_address = next + 1;
        }
      }
      if (!entry && restructure && described && scanned_labels && !direct_use.indirect_branch &&
          (!spacing || !next_digit || closed_entry) &&
          (!strcmp(target, "19c") || !strcmp(target, "29c") || !strcmp(target, "34c") ||
           !strcmp(target, "11c") || !strncmp(target, "15c", 3))) {
        /* These ROMs execute a label as a one-word instruction that
           finishes number entry and enables lift. Reserve a label that
           no branch can name and use it only when that lift is safe. */
        bool lift_ready = !previous_may_be_skipped && !math_absolute_entry(program, flow, i) &&
                          (enables_lift(previous_name) || !strcmp(previous_name, "X<>Y") ||
                           (!spacing && number_entry_step(previous_name) && strcmp(previous_name, "CHS")));
        if (lift_ready || print_lift_is_dead(flow, program->count, next)) {
          if (!padding_label) padding_label = one_word_padding(choices, count, &repeated.spare);
          entry = padding_label;
        }
      }
      omitted_steps |= entry != NULL;
    }
    if (!entry && !single_command && (shows_x(name) || shows_stack(name))) {
      if (!inspected_print_flow) {
        register_use use = {0};
        np_program_visit_listing(program, inspect_registers, &use);
        computed_print_entry = use.indirect_branch;
        inspected_print_flow = true;
      }
      char next_label_text[72];
      int next_width;
      if (!*following && i + used < program->count &&
          name_command(program, i + used, source_choices, source_size,
                       next_print_step, next_label_text, &next_width))
        following = next_print_step;
      const char *previous = previous_may_be_skipped || computed_print_entry ||
                             np_program_step_targets(program->model) ? "" : previous_name;
      const char *reason = NULL;
      int stop = i + used;
      if (described && next_in_slot && !strncmp(following, "STO", 3) &&
          (isdigit((unsigned char)following[3]) || following[3] == '.') &&
          flow[stop].next < program->count)
        stop = flow[stop].next;
      bool shows_at_stop = described && next_in_slot &&
                           (!strcmp(flow[stop].name, "R/S") ||
                            (subroutines_known && !in_subroutine[stop] && !strcmp(flow[stop].name, "RTN")));
      if (is_hp65(target) && is_hp6797(program->model) && shows_x(name) &&
          !previous_may_be_skipped && !previous_skips && i >= skip_words_until && shows_at_stop) {
        /* A direct store preserves X before the program stops. Adding
           R/S would postpone the store until the user presses it again. */
        entry = &omitted;
        omitted_steps = true;
      } else {
        bool lift_safe = is_hp6797(program->model) &&
                         (!strcmp(previous, "X<>Y") ||
                          (described && print_lift_is_dead(flow, program->count, i + used)));
        entry = show_command(name, target, previous, following, lift_safe,
                             choices, count, &after[i], output, &reason);
      }
      if (!entry && reason) {
        report_missing(report, reason, i);
        break;
      }
    }
    bool guarded_math = math_skip_at[i] || math_skip_label[i];
    bool explicit_skip = i < explicit_skip_until && i + used <= explicit_skip_until;
    bool floating = !strncmp(target, "16c", 3);
    bool financial = !strcmp(target, "12c") || !strncmp(target, "38", 2);
    bool roll_up = !strcmp(name, "RUP");
    bool bank_exchange = flatten_banks && !strcmp(name, "P<>S");
    bool bank_clear = map_banks && !strcmp(name, "CLREG");
    bool drop_index = map_banks && banks.drop_index && !strcmp(name, "STOI");
    bool flag_access = guarded_bank_reg >= 0;
    if (bank_clear || drop_index || flag_access) entry = NULL;
    bool square = !strcmp(name, "X^2") && (financial || floating);
    bool absolute = !strcmp(name, "ABS") && strncmp(program->model, "16c", 3) &&
                    (!strcmp(target, "10c") || financial);
    bool hours = !strcmp(name, "H.MS+") && !from65 &&
                 strcmp(target, "25") && strcmp(target, "25c");
    bool pi = !strcmp(name, "PI") && (financial || floating);
    bool can_add_math_labels = !address_labels && !label_addresses && !direct_use.indirect_branch;
    bool math_branchable = !direct_use.indirect_branch && !is_hp65(target);
    bool percent_change = math_branchable && !strcmp(name, "DELTA%") && !floating;
    bool percent_total = math_branchable && !strcmp(name, "%T") && !floating;
    bool percent = !strcmp(name, "%") && is_hp6797(program->model) && is_hp65(target);
    bool round = can_add_math_labels && is_hp6797(program->model) && !strcmp(name, "RND");
    bool integral = can_add_math_labels && floating && strncmp(program->model, "16c", 3) &&
                    (!strcmp(name, "INT") || !strcmp(name, "FRAC"));
    if (!entry && !single_command && (i >= skip_words_until || explicit_skip) &&
        (flag_access || drop_index || bank_clear || bank_exchange || roll_up || square || absolute || hours || pi || percent_change || percent_total || percent ||
         round || integral)) {
      if (!have_math_flow) have_math_flow = describe_flow(program, flow);
      if (have_math_flow && !have_math_liveness) {
        math_liveness(program, flow, math_live);
        have_math_liveness = true;
      }
      unsigned live = have_math_liveness ? math_live[i] : HP65_LIVE_ALL;
      const statistic_registers *layout = statistics_for(target);
      int limit = financial ? 7 : layout && layout->registers < LETTER_REGISTERS ?
                                layout->registers : LETTER_REGISTERS;
      uint64_t used_registers = occupied;
      command_sequence body = {0};
      slot_plan math_labels = repeated.spare;
      if ((flag_access || (bank_exchange && bank_flag >= 0) || round || integral || percent_change || percent_total ||
           (previous_skips && !explicit_skip && !address_labels && !label_addresses)) && !scanned_labels) {
        np_program_visit_listing(program, inspect_labels, &repeated);
        math_labels = repeated.spare;
        scanned_labels = true;
      }
      bool built = false;
      if (flag_access || (bank_exchange && bank_flag >= 0)) {
        built = plan_bank_flag(choices, count, bank_flag, guarded_bank_reg, guarded_bank_op,
                               register_map, &math_labels, &body);
      } else if (drop_index) {
        built = (!previous_may_be_skipped && enables_lift(previous_name)) ||
                append_bank_rotation(choices, count, &body);
      } else if (bank_clear) {
        unsigned bank = banks.swaps ? PRIMARY_BANK : banks.state[i];
        built = plan_bank_clear(choices, count, occupied, limit, &banks, bank, register_map, &body);
      } else if (bank_exchange) {
        built = banks.swaps && banks.pairs ?
                plan_bank_exchange(choices, count, occupied, limit, &banks, register_map, &body) :
                ((!previous_may_be_skipped && enables_lift(previous_name)) ||
                 append_bank_rotation(choices, count, &body));
      } else if (roll_up) {
        built = append_named(&body, choices, count, "RDOWN") &&
                append_named(&body, choices, count, "RDOWN") &&
                append_named(&body, choices, count, "RDOWN");
      } else if (square) {
        built = plan_square(choices, count, used_registers, limit, live, &body);
      } else if (absolute) {
        int scratch = statistic_scratch(choices, count, limit, &used_registers);
        built = scratch >= 0 && plan_absolute_value(choices, count, scratch, &body);
      } else if (hours) {
        built = plan_hours_sum(choices, count, used_registers, limit, live, &body);
      } else if (pi) {
        bool digits = number_entry_step(previous_name) && strcmp(previous_name, "CHS");
        bool known_lift = !strcmp(previous_name, "CLX") || !strcmp(previous_name, "ENTER") ||
                          enables_lift(previous_name);
        built = have_math_flow && !previous_skips && !previous_may_be_skipped &&
                !direct_use.indirect_branch &&
                !math_absolute_entry(program, flow, i) &&
                (digits || known_lift) && plan_pi(choices, count, digits, &body);
      } else if (round) {
        if (!have_rounding_modes) have_rounding_modes = topcat_display_states(program, rounding_modes, true, inlined_jumps);
        for (unsigned digits = 0; have_rounding_modes && digits < 10; digits++) {
          if (rounding_modes[i] != (UINT64_C(1) << digits)) continue;
          built = plan_rounding(choices, count, used_registers, limit, live, digits, &math_labels, &body);
          break;
        }
      } else if (integral) {
        built = plan_integral_math(choices, count, used_registers, limit, live,
                                  !strcmp(name, "FRAC"), &math_labels, &body);
      } else {
        percentage_op op = percent_change ? MATH_PERCENT_CHANGE :
                           percent_total ? MATH_PERCENT_TOTAL : MATH_PERCENT;
        built = (!percent || (!previous_skips && !direct_use.indirect_branch &&
                              have_math_flow && percent_literal(flow, i))) &&
                plan_percentage(choices, count, used_registers, limit, live, op,
                                &math_labels, &math_transfers[i], &body);
      }
      if (built && explicit_skip) guarded_math = true;
      if (built && previous_skips && !label_addresses && !guarded_math) {
        int next = i + used;
        const command *test = mapped[previous_step];
        bool same_test = test && test->count == 1 && !strcmp(test->name, previous_name);
        bool can_guard = have_math_flow && same_test && !is_hp65(target) &&
                         !predicates[previous_step] && !conditions[previous_step] &&
                         !before[previous_step].used && !after[previous_step].used &&
                         next_in_slot && flow[next].next && !direct_use.indirect_branch;
        if (can_guard && command_width(choices, count, "GTO@1")) {
          math_skip_at[i] = next + 1;
          guarded_math = true;
        } else if (can_guard && !address_labels) {
          guarded_math = plan_math_guard(choices, count, &math_labels,
                                        repeated.alias_at[next], &before[i]);
          math_skip_label[i] = guarded_math;
          planned_skips |= guarded_math;
        }
        built = guarded_math;
      }
      if (!built) math_transfers[i].count = 0;
      if (built) {
        repeated.spare = math_labels;
        entry = &omitted;
        omitted_steps = true;
        after[i] = body;
        if (floating && !bank_exchange && !bank_clear && !roll_up) {
          floating_math = true;
          translation_warning(output, "Select floating-point mode before running this program.");
        }
      }
    }
    bool clear_preserves_stack =
        (from_woodstock && (!strcmp(following, "SIGMA+") || !strcmp(following, "SIGMA-"))) ||
        (from95 && i > 0 &&
         ((!strcmp(flow[i - 1].name, "R/S") && !strncmp(following, "STO", 3)) ||
          (!strncmp(flow[i - 1].name, "STO", 3) && !strcmp(following, "RTN"))));
    if (entry && clear_preserves_stack && !strcmp(name, "CLSIGMA") &&
        (!strcmp(target, "11c") || !strncmp(target, "15c", 3))) {
      entry = find_command(choices, count, "CLX");
      if (!entry || !plan_statistic_clear(target, choices, count, occupied, &before[i], &after[i])) {
        report_missing(report, "Clearing statistics without clearing the stack needs a free register", i);
        break;
      }
    }
    if (named && !entry && !single_command && (!strcmp(name, "XHAT") || !strcmp(name, "YHAT"))) {
      char prediction[MAX_NAME];
      snprintf(prediction, sizeof prediction, "%.4s,R", name);
      entry = command_width(choices, count, prediction);
    }
    if (entry && banked) {
      const command *exchange = find_command(choices, count, "P<>S");
      if (!add_sequence(&before[i], exchange) || !add_sequence(&after[i], exchange)) {
        report_missing(report, "P↔S for a secondary register", i);
        break;
      }
    }
    if (entry && needs_counter_clear && !strcmp(name, "CLREG")) {
      /* The 95C clear leaves I alone. R0 is unused by the translated
         listing, so it can hold X while we zero I without lifting. */
      const command *clx = find_command(choices, count, "CLX");
      if (!add_sequence(&after[i], find_command(choices, count, "STO0")) ||
          !add_sequence(&after[i], clx) ||
          !add_sequence(&after[i], find_command(choices, count, "STOI")) ||
          !add_sequence(&after[i], clx) ||
          !add_sequence(&after[i], find_command(choices, count, "RCL0"))) {
        report_missing(report, "Clearing I while preserving the stack", i);
        break;
      }
    }
    if (entry && !single_command &&
        !plan_statistic_stack(program->model, target, name, entry, choices, count, occupied,
                              &before[i], &after[i])) {
      report->first_bad_step = i;
      statistic_stack from = statistic_effect(program->model, name);
      statistic_stack to = statistic_effect(target, entry->name);
      if (from.results > to.results && (!strcmp(target, "25") || !strcmp(target, "25c"))) {
        snprintf(report->message, sizeof report->message,
                 "Step %d (%s) returns two statistics results. The target returns only X%s.",
                 i + 1, name, !strcmp(name, "STDDEV") ?
                 " and lacks the sum of squared Y values needed for the Y result" : "");
      } else {
        snprintf(report->message, sizeof report->message,
                 "The target cannot preserve the results, stack and LAST X of %s at step %d.",
                 name, i + 1);
      }
      break;
    }
    if (previous_skips && (before[i].used || after[i].used) && !label_addresses && !guarded_math) {
      report_missing(report, "Expanding an instruction immediately after a conditional skip", i);
      break;
    }
    int address = name[3] == '@' ? atoi(name + 4) : inert_address;
    if (inlined_jumps && inlined_jumps[i]) {
      entry = command_width(choices, count, "GTO@1");
      planned_skips = true;
    }
    if ((reset_on_return || (no_target_return && source_resets_on_return)) &&
        subroutines_known && !in_subroutine[i] && !single_command && !strcmp(name, "RTN")) {
      entry = command_width(choices, count, "GTO@0");
      address = 0;
    }
    if (address_labels && described && named) {
      if (!strncmp(name, "LBL", 3)) {
        /* The label still occupies a step, including when a predicate skips it. */
        entry = command_width(choices, count, "GTO@1");
        address = address_slots && i + used == slot_end[slot] && slot_return
                    ? -2 : i + used == program->count ? 0 : i + used + 1;
        /* On a step-addressed target the entry map and internal branches
           can both name the first instruction after a removed label. */
        if (i == shared_end ||
            ((rewrite & COMPACT_LABELS) && !address_slots && next_in_slot &&
             !previous_skips && i >= skip_words_until && !number_entry_step(following))) {
          entry = &omitted;
          address = -1;
          omitted_steps = true;
        }
      } else if (!entry && address < 0 &&
                 (!strncmp(name, "GSB", 3) || !strncmp(name, "GTO", 3) || !strncmp(name, "JUMP", 4)) &&
                 (isdigit((unsigned char)name[3]) || name[3] == '.' ||
                  (name[3] >= 'A' && name[3] <= 'E') || (name[3] >= 'a' && name[3] <= 'e') ||
                  !strncmp(name, "JUMP", 4))) {
        bool call = !strncmp(name, "GSB", 3);
        int start = from65 && call ? 0 : (i + used) % program->count;
        if (address_slots) {
          bool slot_jump = !strncmp(name, "JUMP", 4);
          const char *operand = name + (slot_jump ? 4 : 3);
          unsigned destination = *operand >= 'A' && *operand <= 'D' ? *operand++ - 'A' : slot;
          if (slot_start[destination]) {
            if (!*operand) address = slot_start[destination];
            else {
              int first = slot_start[destination] - 1;
              int last = slot_end[destination];
              int at = start >= first && start < last && !slot_jump ? start : first;
              int begin = at;
              do {
                if (!strncmp(flow[at].name, "LBL", 3) && !strcmp(flow[at].name + 3, operand)) {
                  address = at + 1;
                  break;
                }
                at = flow[at].next == last ? first : flow[at].next;
              } while (at != begin);
            }
          }
        } else
          address = find_source_label(flow, program->count, start, name + 3);
        if (address >= 0)
          entry = command_width(choices, count, call ? "GSB@1" : "GTO@1");
      }
    }
    /* A 55 prefix directly on GTO is a combined conditional branch. Other
       models store the predicate and branch as two separate commands. */
    const char *branch_label = from55 && used == 2 ? strstr(label, " GTO ") : NULL;
    if (branch_label) {
      char condition[72], jump[MAX_NAME];
      snprintf(condition, sizeof condition, "%.*s", (int)(branch_label - label), label);
      if (canonical(condition, name) && jump_name("55", step + 1, branch_label + 1, jump)) {
        predicates[i] = find_command(choices, count, name);
        if (predicates[i]) {
          entry = command_width(choices, count, jump);
          address = atoi(jump + 4);
        }
      }
    } else if (to55 && !entry && known && i + 1 < program->count &&
               (!strcmp(name, "X<=Y?") || !strcmp(name, "X=Y?"))) {
      char following[72], jump[MAX_NAME];
      if (picker_label(program->model, step + 1, following) &&
          jump_name(program->model, step + 1, following, jump) && !strncmp(jump, "GTO@", 4)) {
        entry = command_width(choices, count, jump);
        if (entry) {
          address = atoi(jump + 4);
          conditions[i] = !strcmp(name, "X<=Y?") ? 31 : 32;
          used = 2;
        }
      }
    }
    bool skip2 = from65 && strstr(name, ":SKIP2");
    int explicit_skip_next = 0;
    bool expanded_sign_test = false;
    if ((rewrite & BUILD_PREDICATES) && !entry && !previous_skips &&
        described && !address_slots && !to55 && np_program_step_targets(target)) {
      char test[MAX_NAME];
      snprintf(test, sizeof test, "%.*s", (int)strcspn(name, ":"), name);
      int execute = i + used;
      int skip = execute < program->count ? (skip2 ? execute + 2 : flow[execute].next) : -1;
      int yes = execute + 1, no = skip + 1;
      if (branch_label) {
        char branch[MAX_NAME];
        if (jump_name("55", step + 1, branch_label + 1, branch)) {
          yes = atoi(branch + 4);
          no = execute + 1;
        }
      }
      if (yes >= 0 && yes <= program->count && no > 0 && no <= program->count &&
          (!yes || flow[yes - 1].next) && flow[no - 1].next &&
          comparison_recipe(choices, count, test, yes, no, &comparisons[i])) {
        entry = command_width(choices, count, "GTO@1");
        address = -1;
        planned_skips = true;
        if (!branch_label) explicit_skip_next = skip;
      }
    }
    if (restructure && described && !entry && is_hp6797(program->model) &&
        !label_addresses && !direct_use.indirect_branch && !previous_skips && i >= skip_words_until &&
        (!strcmp(name, "X>0?") || !strcmp(name, "X<0?"))) {
      int execute = i + used;
      int skip = execute + 1;
      const statistic_registers *layout = statistics_for(target);
      int limit = layout && layout->registers < LETTER_REGISTERS ? layout->registers : LETTER_REGISTERS;
      command_sequence body = {0};
      if (skip < program->count && flow[skip].next && !skips_instruction(flow[execute].name) &&
          (!number_entry_step(flow[execute].name) || !number_entry_step(flow[skip].name)) &&
          plan_sign_test(choices, count, name, occupied, limit, to55, &repeated.spare, repeated.alias_at[skip],
                         skip + 1, &math_transfers[i], &body)) {
        entry = &omitted;
        after[i] = body;
        omitted_steps = planned_skips = expanded_sign_test = true;
        explicit_skip_next = skip;
      }
    }
    if (restructure && described && !entry && !branch_label && !label_addresses &&
        (skip2 || (name[0] == 'X' && strchr(name, '?')))) {
      char test[MAX_NAME];
      snprintf(test, sizeof test, "%.*s", (int)strcspn(name, ":"), name);
      bool negate_flag = skip2 && !strncmp(test, "FC?", 3);
      if (skip2 && (!strncmp(test, "FS?", 3) || negate_flag))
        snprintf(test, sizeof test, "F?%c", name[3]);
      const command *direct = skip2 ? command_width(choices, count, test) : NULL;
      if (skip2 && !strcmp(test, "DSZ")) {
        report_missing(report, "The HP-65 DSZ decrements the R8 counter and skips two stored words", i);
        break;
      }
      const command *opposite = opposite_test(choices, count, test);
      if (negate_flag) {
        opposite = direct;
        direct = NULL;
      }
      int prefix = 0;
      bool inverse = opposite != NULL;
      if (to55) {
        if (!strcmp(test, "X<=Y?") || !strcmp(test, "X=Y?"))
          prefix = !strcmp(test, "X<=Y?") ? 31 : 32;
        if (!strcmp(test, "X>Y?") || !strcmp(test, "X!=Y?")) {
          prefix = !strcmp(test, "X>Y?") ? 31 : 32;
          inverse = true;
        }
      }
      const command *test_command = opposite ? opposite : direct;
      if (test_command || prefix) {
        int execute = i + used;
        int skip = execute + (skip2 ? 2 : 1);
        if (skip >= program->count || !flow[skip].next) {
          snprintf(report->message, sizeof report->message,
                   "The conditional at step %d skips to step %d outside the listing or inside a grouped instruction.",
                   i + 1, skip + 1);
          break;
        }
        if (np_program_step_targets(target)) {
          entry = command_width(choices, count, "GTO@1");
          if (entry) {
            address = (inverse ? skip : execute) + 1;
            if (!inverse) skip_jumps[i] = skip + 1;
            if (prefix) conditions[i] = prefix;
            else predicates[i] = test_command;
            planned_skips = true;
            explicit_skip_next = skip;
          }
        } else if (!slot_return && (!counter.indirect_branch || resolved_selectors)) {
          int destinations[] = {inverse ? skip : execute, skip};
          int branches = inverse ? 1 : 2;
          for (int j = 0; j < branches; j++) {
            int at = destinations[j];
            char *alias = repeated.alias_at[at];
            int predecessor = 0;
            while (flow[predecessor].next < at) predecessor = flow[predecessor].next;
            if (number_entry_step(flow[predecessor].name) && number_entry_step(flow[at].name)) {
              snprintf(report->message, sizeof report->message,
                       "A conditional branch label at step %d would split a number being entered.", at + 1);
              break;
            }
            char jump[MAX_NAME];
            char existing[4] = "";
            if ((rewrite & SHARE_LABELS) && !*alias && !strncmp(flow[at].name, "LBL", 3)) {
              unsigned operand = (unsigned char)flow[at].name[3];
              int index = label_index(flow[at].name + 3);
              if (operand < 128 && !flow[at].name[4] && repeated.definitions[operand] == 1) {
                const char *label = index >= 0 && label_aliases[index][0] ?
                                    label_aliases[index] : flow[at].name + 3;
                snprintf(jump, sizeof jump, "GTO%s", label);
                if (command_width(choices, count, jump)) strcpy(existing, label);
              }
            }
            if (*existing) alias = existing;
            bool needs_call = (rewrite & FLEX_LABELS) == 0;
            if (!*alias && !allocate_label(&repeated.spare, choices, count, '0', needs_call, alias)) {
              snprintf(report->message, sizeof report->message,
                       "No free label can preserve the conditional at step %d.", i + 1);
              break;
            }
            snprintf(jump, sizeof jump, "GTO%s", alias);
            if (!add_sequence(&after[i], command_width(choices, count, jump))) break;
          }
          if (after[i].used == branches) {
            entry = test_command;
            planned_skips = true;
            explicit_skip_next = skip;
          }
        }
      }
    }
    if (hp25_to_hp34c && !entry && address >= 0 && !strncmp(name, "GTO@", 4) &&
        address <= np_program_max_steps(program->model)) {
      entry = hp25_label_branch(choices, count, address, program->count,
                                labels, &next_label, &repeated.spare.allocated);
      if (!entry) {
        report->first_bad_step = i;
        snprintf(report->message, sizeof report->message,
                 "No free HP-34C label for destination %d (step %d).", address, i + 1);
        break;
      }
      added_branches = true;
      address = -1;
    }
    if (label_addresses && !entry && address >= 0) {
      bool call = !strncmp(name, "GSB", 3);
      const command **destination = &exit_label;
      if (address > 0 && address <= program->count) destination = &labels[address - 1];
      else if (call || address > np_program_max_steps(program->model)) {
        report_missing(report, "A subroutine call or branch beyond the program", i);
        break;
      }
      if (!*destination) *destination = step_label(choices, count, &next_label, &repeated.spare.allocated);
      if (*destination) entry = label_jump(choices, count, call ? "GSB" : "GTO", *destination);
      if (!entry) {
        snprintf(report->message, sizeof report->message,
                 "No free label can encode the branch to step %d from step %d.", address, i + 1);
        report->first_bad_step = i;
        break;
      }
      if (destination == &exit_label && i + used < program->count)
        keyboard_entry[i + used] = true;
      relabeled = true;
      address = -1;
    }
    if (label_addresses && described && !strcmp(flow[i].name, "RTN") && i + used < program->count)
      keyboard_entry[i + used] = true;
    bool inverted_test = false;
    if (label_addresses && !entry && !branch_label && skips_instruction(name)) {
      const command *opposite = opposite_test(choices, count, name);
      if (opposite) {
        int next = i + used;
        if (next < program->count) {
          char next_name[MAX_NAME], next_text[72];
          int width;
          if (!name_command(program, next, source_choices, source_size, next_name, next_text, &width) ||
              width != 1) {
            report_missing(report, "The opposite test cannot skip part of a merged command", i);
            break;
          }
          next += width;
        }
        const command **destination = next >= program->count ? &exit_label : &labels[next];
        if (!*destination) *destination = step_label(choices, count, &next_label, &repeated.spare.allocated);
        if (*destination && add_sequence(&after[i], label_jump(choices, count, "GTO", *destination))) {
          entry = opposite;
          inverted_test = relabeled = true;
        }
      }
    }
    if (label_addresses) skips_next[i + used - 1] = !branch_label && !inverted_test && skips_instruction(name);
    if (hp25_to_hp34c || slot_return)
      skips_next[i] = strchr(name, '?') || !strcmp(name, "ISZ") || !strcmp(name, "DSZ");
    if (!entry) {
      if (!*label) {
        size_t at = 0;
        for (int t = 0; t < step->count && at + 5 < sizeof label; t++)
          at += (size_t)snprintf(label + at, sizeof label - at, "%s%s", at ? " " : "", step->code[t]);
      }
      report_missing(report, label, i);
    } else {
      positions[i] = output->count + 1;
      int prefix_steps = predicates[i] ? predicates[i]->count : (conditions[i] != 0);
      if (flatten_slots && !slots.reuse_entry[slot] && (i == 0 || slot != source_slot(step - 1))) {
        char entry_label[MAX_NAME];
        snprintf(entry_label, sizeof entry_label, "LBL%s", slots.entry[slot]);
        labels[i] = command_width(choices, count, entry_label);
        prefix_steps += labels[i]->count;
      }
      if (prefix_steps) positions[i + 1] = positions[i] + prefix_steps;
      output->count += entry->count + prefix_steps + before[i].count + after[i].count;
      if (i == shared_end) output->count += 2;
      if (comparisons[i].words) output->count += comparisons[i].words - entry->count;
      if (skip_jumps[i]) output->count += entry->count;
      if (math_skip_at[i]) output->count += 2;
      /* Reaching the HP-95C slot's end returns to the pending caller even
         in a listing with only one program slot. */
      if (slot_return && !next_in_slot &&
          (flatten_slots || address_slots || !subroutines_known || in_subroutine[i]) &&
          (strcmp(name, "RTN") || (i > 0 && skips_next[i - 1]))) {
        slot_returns[i] = skips_next[i] ? 2 : 1;
        output->count += slot_returns[i] * slot_return->count;
      }
      mapped[i] = entry;
      jumps[i] = address;
    }
    ends_in_transfer = !previous_skips && !branch_label &&
                       (!strcmp(name, "RTN") || !strncmp(name, "GTO", 3));
    previous_may_be_skipped = previous_skips || i < skip_words_until || i < rewritten_test_arm_end;
    if (from65 && strcmp(name, "NOP"))
      classic_counter_exit = !previous_may_be_skipped && (ends_in_transfer || !strcmp(name, "R/S"));
    previous_step = i;
    snprintf(previous_name, sizeof previous_name, "%s", name);
    previous_skips = !comparisons[i].words && !expanded_flag_test && !expanded_sign_test &&
                     !collapsed_space_test && skips_instruction(name);
    if (strstr(name, ":SKIP2")) skip_words_until = i + used + 2;
    if (explicit_skip_next) explicit_skip_until = explicit_skip_next;
    if (expanded_sign_test) rewritten_test_arm_end = explicit_skip_next;
    i += used;
  }

  if (!report->message[0] && expanded_classic_counter && !classic_counter_exit) {
    snprintf(report->message, sizeof report->message,
             "The HP-65 can wrap through the end of program memory and decrement the counter again. "
             "The translated listing needs an explicit stop or transfer at the end.");
  }

  if (flags_in_registers) {
    char operand[MAX_NAME], message[144] = "Keep the flag registers between runs.";
    direct_command(operand, "", 0, flag_x);
    snprintf(output->software_flag_scratch, sizeof output->software_flag_scratch, "%.3s", operand);
    for (unsigned flag = 0; flag < 4; flag++) {
      if (flag_register[flag] < 0) continue;
      direct_command(operand, "", 0, flag_register[flag]);
      snprintf(output->software_flag_register[flag], sizeof output->software_flag_register[flag],
               "%.3s", operand);
      size_t length = strlen(message);
      snprintf(message + length, sizeof message - length, " Flag %u uses R%s (0 or 1).", flag, operand);
    }
    translation_warning(output, message);
  }
  if (is_hp65(target) && is_hp6797(program->model)) {
    char message[52];
    for (unsigned reg = 0; reg < 10; reg++) {
      if (!output->register_redirect[reg][0]) continue;
      snprintf(message, sizeof message, "Use R%s for the original R%u.",
               output->register_redirect[reg], reg);
      translation_warning(output, message);
    }
  }
  const command *end = NULL;
  int end_count = 0;
  if ((label_addresses || added_branches) && !report->message[0]) {
    for (int i = 1; i < program->count; i++) {
      if (!mapped[i] || !skips_next[i - 1] ||
          (!labels[i] && !before[i].used && !after[i].used && !predicates[i] && mapped[i]->count == 1))
        continue;
      int next = i + 1;
      while (next < program->count && !mapped[next]) next++;
      if (!labels[i]) labels[i] = step_label(choices, count, &next_label, &repeated.spare.allocated);
      if (labels[i]) guard_entry[i] = label_jump(choices, count, "GTO", labels[i]);
      if (added_branches && next == program->count) {
        guard_skip[i] = find_command(choices, count, "RTN");
      } else {
        const command **past = next == program->count ? &exit_label : &labels[next];
        if (!*past) *past = step_label(choices, count, &next_label, &repeated.spare.allocated);
        if (*past) guard_skip[i] = label_jump(choices, count, "GTO", *past);
      }
      if (!guard_entry[i] || !guard_skip[i]) {
        snprintf(report->message, sizeof report->message,
                 "No free label is available to preserve the conditional skip before step %d.", i + 1);
        break;
      }
      if (label_addresses) relabeled = true;
    }
  }
  if (relabeled && !report->message[0]) {
    bool needs_exit = exit_label || resume_at_end || !ends_in_transfer;
    if (needs_exit) {
      const command *start = labels[0];
      if (!start && described && !strncmp(flow[0].name, "GTO@", 4)) {
        int first = flow_destination(flow, program->count, 0, false);
        if (first >= 0 && first < program->count) start = labels[first];
      }
      if (!start) start = labels[0] = step_label(choices, count, &next_label, &repeated.spare.allocated);
      exit_stop = find_command(choices, count, "R/S");
      if (start) exit_restart = label_jump(choices, count, "GTO", start);
    }
    if (needs_exit && (!exit_stop || !exit_restart)) {
      snprintf(report->message, sizeof report->message, "No free label is available to stop and restart the program.");
    } else {
      int extra = 0, entries = 0;
      for (int i = 0; i < program->count; i++) {
        bool splits_number = i && mapped[i - 1] && mapped[i] &&
                             number_entry_step(mapped[i - 1]->name) && number_entry_step(mapped[i]->name);
        if (splits_number && labels[i]) {
          snprintf(report->message, sizeof report->message,
                   "The branch label at step %d would split a number being entered.", i + 1);
          break;
        }
        if (!labels[i] && mapped[i] && keyboard_entry[i] && (i == 0 || (!splits_number && !skips_next[i - 1])))
          labels[i] = step_label(choices, count, &next_label, &repeated.spare.allocated);
        if (!mapped[i]) {
          if (labels[i])
            snprintf(report->message, sizeof report->message,
                     "A branch targets step %d inside a merged command.", i + 1);
          continue;
        }
        positions[i] += extra;
        if (!labels[i]) continue;
        extra += labels[i]->count;
        if (guard_entry[i]) extra += guard_entry[i]->count + guard_skip[i]->count;
        output->entry_labels[entries].step = i + 1;
        strcpy(output->entry_labels[entries++].label, labels[i]->name + 3);
      }
      output->count += extra;
    }
  }
  if (!report->message[0] && (search_from_first || native_voyager_search || planned_skips)) {
    int extra = 0;
    for (int i = 0; i < program->count; i++) {
      if (!mapped[i]) continue;
      positions[i] += extra;
      if (!repeated.alias_at[i][0]) continue;
      char name[MAX_NAME];
      snprintf(name, sizeof name, "LBL%s", repeated.alias_at[i]);
      labels[i] = command_width(choices, count, name);
      extra += labels[i]->count;
    }
    fixed_repeated_labels = extra > 0;
    output->count += extra;
  }
  if (added_branches && !report->message[0]) {
    int extra = 0;
    size_t entries = 0;
    for (int i = 0; i < program->count; i++) {
      positions[i] += extra;
      if (!labels[i]) continue;
      extra += labels[i]->count;
      if (guard_entry[i]) extra += guard_entry[i]->count + guard_skip[i]->count;
      output->entry_labels[entries].step = i + 1;
      strcpy(output->entry_labels[entries++].label, labels[i]->name + 3);
    }
    /* In the original the cleared word after the listing stops execution.
       If the final instruction is a test, it can skip that word. */
    end = find_command(choices, count, "RTN");
    if (end) {
      end_count = skips_next[program->count - 1] ? 2 : 1;
      output->count += extra + end_count * end->count;
    } else {
      report_missing(report, "RTN", program->count - 1);
    }
  }

  if (address_labels && !strcmp(program->model, "11c") &&
      subroutines_known && !report->message[0] && !end && !ends_in_transfer) {
    int last = 0;
    while (flow[last].next < program->count) last = flow[last].next;
    /* The cleared word at the end cannot return to a pending caller. */
    if (in_subroutine[last]) {
      if (shared_end < 0 || !mapped[shared_end] ||
          !strcmp(flow[last].name, "R/S") || previous_skips) {
        snprintf(report->message, sizeof report->message,
                 "An implicit return at the end needs a separate entry for the called routine.");
      } else {
        end = command_width(choices, count, "RTN");
        end_count = 1;
        output->count += end->count;
      }
    }
  }

  if (classic_tail && subroutines_known && !report->message[0] && program->count > 1 &&
      !end && !ends_in_transfer && strcmp(previous_name, "R/S")) {
    int last = 0;
    while (flow[last].next < program->count) last = flow[last].next;
    /* The Voyager stops or returns at the end of the listing. The
       Classic would run through cleared words and into the first routine. */
    end = command_width(choices, count, in_subroutine[last] ? "RTN" : "R/S");
    end_count = previous_skips ? 2 : 1;
    output->count += end_count * end->count;
    omitted_steps = true;
  }

  const command *restart_label = NULL, *restart_stop = NULL, *restart_jump = NULL;
  int restart_size = 0;
  bool restart_return = false;
  if (implicit_return && subroutines_known) {
    int last = 0;
    while (flow[last].next < program->count) last = flow[last].next;
    restart_return = in_subroutine[last] && strcmp(flow[last].name, "RTN") &&
                     strncmp(flow[last].name, "GTO", 3) && !skips_instruction(flow[last].name);
  }
  /* Isolated keypad commands must retain their standalone encoding. */
  if (!report->message[0] && (restart_return || (restart_at_end && !only_modes && program->count > 1))) {
    char operand[4] = {is_hp65(target) ? 'A' : '9'};
    if (restart_return && !allocate_slot_label(&repeated.spare, choices, count, '9', operand)) {
      snprintf(report->message, sizeof report->message,
               "There is no free label to restart after the HP-11C's implicit return.");
    }
    char name[MAX_NAME];
    snprintf(name, sizeof name, "LBL%s", operand);
    restart_label = command_width(choices, count, name);
    restart_stop = command_width(choices, count, restart_return ? "RTN" : "R/S");
    snprintf(name, sizeof name, "GTO%s", operand);
    restart_jump = command_width(choices, count, name);
    if (restart_label && restart_stop && restart_jump)
      restart_size = restart_label->count + restart_stop->count + restart_jump->count;
  }
  const command *copy_return = find_command(choices, count, "RTN");
  int copy_size = copy_end_return ? copy_return->count : 0, removed_steps = 0;
  for (int label = 0; label < 128; label++) {
    const subroutine_copy *copy = &copies[label];
    if (!copy->label || copy->end < 0 || report->message[0]) continue;
    int body = positions[copy->end] - positions[copy->start];
    copy_size += copy->label->count + body + copy_return->count;
    if (copy->call && body > copy->call->count)
      removed_steps += body - copy->call->count;
  }
  const command *repeat_call = repeat_hp65 ? command_width(choices, count, "GSB0") : NULL;
  const command *repeat_label = repeat_hp65 ? command_width(choices, count, "LBL0") : NULL;
  int repeat_size = repeat_call && repeat_label ? repeat_call->count + repeat_label->count : 0;
  const command *stay_stop = NULL, *stay_jump = NULL;
  if (address_labels && described && (!strncmp(target, "33", 2) || no_target_return) &&
      flow[0].next < program->count &&
      !report->message[0] &&
      (is_hp6797(program->model) || from_woodstock) &&
      (!ends_in_transfer || strncmp(flow[program->count - 1].name, "GTO", 3))) {
    char jump[MAX_NAME];
    snprintf(jump, sizeof jump, "GTO@%d", output->count + 1);
    stay_stop = find_command(choices, count, "R/S");
    stay_jump = find_command(choices, count, jump);
    if (!stay_stop || !stay_jump || output->count + stay_stop->count + stay_jump->count > max) {
      stay_stop = stay_jump = NULL;
      if (!output->warning[0])
        snprintf(output->warning, sizeof output->warning,
                 "There is no room for a final stop. Pressing R/S after the program ends can restart it.");
    }
  }
  int stay_size = stay_stop && stay_jump ? stay_stop->count + stay_jump->count : 0;
  int exit_size = exit_stop && !report->message[0]
                   ? (exit_label ? exit_label->count : 0) + exit_stop->count + exit_restart->count : 0;
  int translated_size = output->count + restart_size + copy_size + repeat_size + exit_size + stay_size - removed_steps;
  if (report->first_bad_step < 0 &&
      (translated_size > max || output->count + copy_size > NP_PROG_MAX_STEPS)) {
    report->status = NP_PROG_TOO_LONG;
    snprintf(report->message, sizeof report->message,
             "The translated listing needs %d steps. The target holds %d.",
             translated_size, max);
  }

  bool to34 = !strcmp(target, "34c");
  if (!report->message[0] && from_woodstock && (to34 || !strcmp(target, "11c")) &&
      !counter.statistics && !counter.indirect && !counter.indirect_branch) {
    int available = translated_numbered_registers(target, translated_size);
    for (int reg = available; reg >= 0 && reg < LETTER_REGISTERS; reg++) {
      if (!counter.access[reg]) continue;
      for (int spare = 0; spare < available; spare++) {
        if ((occupied & (UINT64_C(1) << spare)) ||
            !can_address(choices, count, counter.access[reg], spare)) continue;
        register_map[reg] = spare;
        occupied |= UINT64_C(1) << spare;
        record_register_redirect(output, reg, spare);
        break;
      }
    }
    for (int i = 0; i < program->count; i++) {
      if (!mapped[i]) continue;
      size_t prefix;
      int reg = numbered_operand(mapped[i]->name, &prefix);
      if (reg < 0 || reg >= LETTER_REGISTERS || register_map[reg] == reg) continue;
      char name[MAX_NAME];
      direct_command(name, mapped[i]->name, prefix, register_map[reg]);
      mapped[i] = command_width(choices, count, name);
    }
  }

  for (int i = 0; !report->message[0] && i < program->count; i++) {
    const command *entry = mapped[i];
    if (!entry) continue;
    if (labels[i] && (math_skip_at[i] || math_skip_label[i])) {
      report_missing(report, "An entry label inside the guarded arithmetic", i);
      break;
    }
    if (jumps[i] != -1) {
      int branch = jumps[i];
      if (branch == -2) {
        branch = positions[i] + entry->count;
      } else if (branch > program->count) {
        branch += output->count - program->count;
      } else if (branch > 0) {
        bool enters_body = branch == shared_end + 1 && !strncmp(entry->name, "GSB@", 4);
        branch = positions[branch - 1];
        if (branch && enters_body) branch += 2;
        if (!branch) {
          snprintf(report->message, sizeof report->message,
                   "Branch at step %d targets step %d inside a merged command.",
                   i + 1, jumps[i]);
          report->first_bad_step = i;
          break;
        }
      }
      char name[MAX_NAME];
      snprintf(name, sizeof name, "%.4s%d", entry->name, branch);
      const command *encoded = find_command(choices, count, name);
      if (!encoded) {
        char label[72];
        snprintf(label, sizeof label, "%.3s to step %d", entry->name, branch);
        report_missing(report, label, i);
        break;
      }
      entry = encoded;
    }
    int at = positions[i] - 1;
    int begin = at;
    if (i == shared_end) {
      /* A keyboard run or a GTO enters this wrapper. A stored GSB is
         directed to the body so it keeps its original return address. */
      char call[MAX_NAME];
      snprintf(call, sizeof call, "GSB@%d", at + 3);
      const command *wrapper = find_command(choices, count, call);
      if (!wrapper || wrapper->count != 1 ||
          !comparison_jump(output->step + at + 1, choices, count, 0)) {
        report_missing(report, "A return to the top after the shared routine", i);
        break;
      }
      output->step[at] = wrapper->steps[0];
      at += 2;
    }
    if (comparisons[i].words) {
      if (!emit_comparison(output, at, positions, choices, count, &comparisons[i])) {
        report_missing(report, "A comparison branch address", i);
        break;
      }
      for (int j = 0; j < comparisons[i].words; j++) output->step[at + j].line = program->step[i].line;
      continue;
    }
    if (guard_entry[i]) {
      const command *guard[] = {guard_entry[i], guard_skip[i]};
      for (unsigned g = 0; g < sizeof guard / sizeof guard[0]; g++)
        for (int j = 0; j < guard[g]->count; j++) output->step[at++] = guard[g]->steps[j];
    }
    if (labels[i])
      for (int j = 0; j < labels[i]->count; j++) output->step[at++] = labels[i]->steps[j];
    if (conditions[i]) output->step[at++] = single(conditions[i] == 31 ? "31" : "32");
    const command *predicate = predicates[i];
    if (predicate) {
      for (int j = 0; j < predicate->count; j++) output->step[at++] = predicate->steps[j];
    }
    if (math_skip_at[i]) {
      int skip = positions[math_skip_at[i] - 1];
      if (!skip || !comparison_jump(output->step + at, choices, count, at + 3) ||
          !comparison_jump(output->step + at + 1, choices, count, skip)) {
        report_missing(report, "A branch around the expanded arithmetic", i);
        break;
      }
      at += 2;
    }
    emit_sequence(output, &at, &before[i]);
    for (int j = 0; j < entry->count; j++) output->step[at++] = entry->steps[j];
    if (skip_jumps[i]) {
      char name[MAX_NAME];
      snprintf(name, sizeof name, "GTO@%d", positions[skip_jumps[i] - 1]);
      const command *skip = find_command(choices, count, name);
      if (!skip) {
        report_missing(report, "GTO over the skipped steps", i);
        break;
      }
      for (int j = 0; j < skip->count; j++) output->step[at++] = skip->steps[j];
    }
    int after_start = at;
    emit_sequence(output, &at, &after[i]);
    const math_jumps *local = &math_transfers[i];
    for (unsigned j = 0; j < local->count; j++) {
      int target_word = local->target[j];
      int address = target_word < 0 ? positions[-target_word - 1] : after_start + target_word + 1;
      if (!address ||
          !comparison_jump(output->step + after_start + local->where[j], choices, count, address)) {
        report_missing(report, "The branch inside the arithmetic recipe", i);
        break;
      }
    }
    if (slot_returns[i]) {
      for (unsigned n = 0; n < slot_returns[i]; n++)
        for (int j = 0; j < slot_return->count; j++) output->step[at++] = slot_return->steps[j];
    }
    for (int j = begin; j < at; j++) {
      output->step[j].line = program->step[i].line;
      if (to95) output->step[j].program = from95 ? program->step[i].program : 'A';
    }
  }

  bool ok = !report->message[0];
  if (ok) {
    int limit = call_limit(target), source_limit = call_limit(program->model);
    if (limit >= source_limit && limit && (relabeled || address_labels || renamed_labels) &&
        described && !output->warning[0] && may_exceed_calls(flow, program->count, limit, from65))
      snprintf(output->warning, sizeof output->warning,
               "A branch path can exceed this model's %d nested subroutine calls.", limit);
    if (address_labels && described) {
      size_t entry = 0;
      for (unsigned slot = 0; address_slots && slot < 4; slot++) {
        if (!slot_start[slot]) continue;
        output->entry_labels[entry].step = slot_start[slot];
        output->entry_labels[entry].source_label[0] = 'A' + slot;
        unsigned address = (unsigned)positions[slot_start[slot] - 1];
        if (address <= 999)
          snprintf(output->entry_labels[entry++].label, 4, "%u", address);
      }
      for (int i = 0; i < program->count && entry < sizeof output->entry_labels / sizeof output->entry_labels[0];
           i = flow[i].next) {
        const char *name = flow[i].name;
        unsigned address = (unsigned)positions[i];
        if (address_slots || strncmp(name, "LBL", 3) || strlen(name + 3) > 3 || address > 999) continue;
        output->entry_labels[entry].step = i + 1;
        strcpy(output->entry_labels[entry].source_label, name + 3);
        snprintf(output->entry_labels[entry++].label, 4, "%u", address);
      }
    }
    if (exit_size) {
      const command *exit[] = {exit_label, exit_stop, exit_restart};
      for (unsigned i = exit_label ? 0 : 1; i < sizeof exit / sizeof exit[0]; i++)
        for (int j = 0; j < exit[i]->count; j++) {
          output->step[output->count] = exit[i]->steps[j];
          if (to95) output->step[output->count].program = 'A';
          output->count++;
        }
    }
    if (stay_size) {
      for (int j = 0; j < stay_stop->count; j++) output->step[output->count++] = stay_stop->steps[j];
      for (int j = 0; j < stay_jump->count; j++) output->step[output->count++] = stay_jump->steps[j];
    }
    /* Keep normal execution from falling into the copied subroutines. */
    if (copy_end_return)
      for (int j = 0; j < copy_return->count; j++) output->step[output->count++] = copy_return->steps[j];
    for (int label = 0; label < 128; label++) {
      const subroutine_copy *copy = &copies[label];
      if (!copy->label || copy->end < 0) continue;
      for (int j = 0; j < copy->label->count; j++)
        output->step[output->count++] = copy->label->steps[j];
      for (int i = copy->start; i < copy->end; i = flow[i].next) {
        const char *name = flow[i].name;
        if (!strncmp(name, "LBL", 3)) {
          const command *alias = copies[(unsigned char)name[3]].label;
          for (int j = 0; j < alias->count; j++) output->step[output->count++] = alias->steps[j];
        } else {
          for (int j = positions[i] - 1; j < positions[flow[i].next] - 1; j++)
            output->step[output->count++] = output->step[j];
        }
      }
      for (int j = 0; j < copy_return->count; j++)
        output->step[output->count++] = copy_return->steps[j];
    }
    /* A short public entry can call the copied body and stop on return.
       Work backwards so earlier instruction positions stay valid. */
    if (removed_steps) {
      for (int i = program->count - 1; i >= 0; i--) {
        const char *label = flow[i].name;
        if (strncmp(label, "LBL", 3) || !isdigit((unsigned char)label[3]) || label[4]) continue;
        const subroutine_copy *copy = &copies[(unsigned char)label[3]];
        if (!copy->call) continue;
        int start = positions[copy->start] - 1, finish = positions[copy->end] - 1;
        int saved = finish - start - copy->call->count;
        if (saved <= 0) continue;
        memmove(output->step + start + copy->call->count, output->step + finish,
                (size_t)(output->count - finish) * sizeof output->step[0]);
        memcpy(output->step + start, copy->call->steps,
               (size_t)copy->call->count * sizeof output->step[0]);
        output->count -= saved;
      }
    }
    if (end) {
      int at = output->count - end_count * end->count;
      for (int i = 0; i < end_count; i++)
        for (int j = 0; j < end->count; j++) output->step[at++] = end->steps[j];
    }
    if (restart_size) {
      /* A stored stop leaves the next R/S at the jump back to step zero.
         Where the source can end inside a subroutine, RTN instead returns
         to the pending caller and leaves the jump for top-level stops. */
      memmove(output->step + restart_label->count, output->step,
              (size_t)output->count * sizeof output->step[0]);
      memcpy(output->step, restart_label->steps,
             (size_t)restart_label->count * sizeof output->step[0]);
      int at = restart_label->count + output->count;
      memcpy(output->step + at, restart_stop->steps,
             (size_t)restart_stop->count * sizeof output->step[0]);
      at += restart_stop->count;
      memcpy(output->step + at, restart_jump->steps,
             (size_t)restart_jump->count * sizeof output->step[0]);
      output->count += restart_size;
    }
    if (repeat_size) {
      /* A keyboard run meets the HP-65 terminal RTN twice. Return from
         the first pass to the body and let the second RTN stop. */
      memmove(output->step + repeat_size, output->step, (size_t)output->count * sizeof output->step[0]);
      int at = 0;
      const command *prefix[] = {repeat_call, repeat_label};
      for (unsigned i = 0; i < sizeof prefix / sizeof prefix[0]; i++)
        for (int j = 0; j < prefix[i]->count; j++) {
          output->step[at] = prefix[i]->steps[j];
          output->step[at++].program = 'A';
        }
      output->count += repeat_size;
    }
    bool hp25_wrap = program->count > 1 && output->count > 0 &&
                     (!strcmp(program->model, "25") || !strcmp(program->model, "25c")) &&
                     !strcmp(target, "29c");
    if (hp25_wrap) np_program_hp25_wrap(output);
    report->requires_clear = omitted_steps || added_branches || flatten_slots || fixed_repeated_labels ||
                             hp25_wrap || restart_size || copy_size || repeat_size ||
                             relabeled || stay_size || renamed_labels || planned_skips ||
                             (address_labels && output->entry_labels[0].step);
    report->status = NP_PROG_OK;
    output->translated = strcmp(program->model, target) != 0;
    snprintf(output->model, sizeof output->model, "%s", target);
    if (limit && limit < source_limit && program->count > 1)
      ok = fit_call_stack(output, choices, count, limit, source_limit, max, report);
    if (ok && !strcmp(target, "15c")) {
      int bytes = np_program_15c_bytes(output);
      if (bytes > NP_HP15C_FRESH_PROGRAM_BYTES) {
        report->status = NP_PROG_TOO_LONG;
        snprintf(report->message, sizeof report->message,
                 "The listing needs %d program bytes. The target has %d available.",
                 bytes, NP_HP15C_FRESH_PROGRAM_BYTES);
        ok = false;
      }
    }
    if (ok && polar_scratch >= 0) {
      int blocks = (output->count + 6) / 7;
      int available = blocks <= 10 ? 20 : 30 - blocks;
      if (polar_scratch >= available) {
        report->status = NP_PROG_TOO_LONG;
        snprintf(report->message, sizeof report->message,
                 "The translated program leaves too few registers to preserve LAST X after rectangular-to-polar conversion.");
        ok = false;
      }
    }
    int numbered = translated_numbered_registers(target, output->count);
    if (ok && output->translated && numbered >= 0) {
      register_capacity capacity = {.program = output, .report = report,
                                    .statistics = statistics_for(target),
                                    .numbered_registers = numbered};
      ok = np_program_visit_listing(output, check_register, &capacity);
    }
    bool uses_float = floating_math;
    if (ok && !strcmp(target, "16c")) np_program_visit_listing(output, find_float_format, &uses_float);
    if (ok && uses_float && !strcmp(target, "16c")) {
      register_capacity capacity = {.program = output, .report = report,
                                    .numbered_registers = -1,
                                    .floating_registers = 29 - (output->count + 6) / 7};
      ok = np_program_visit_listing(output, check_register, &capacity);
    }
    if (ok) *program = *output;
  }
  free(before);
  free(source_choices);
  free(choices);
  free(output);
  return ok;
}

static bool translate_listing_with_jumps(np_program *program, const char *target, np_prog_report *report,
                                         uint8_t *stack_live_after, unsigned entry_keys, unsigned rewrite,
                                         const int *inlined_jumps) {
  bool compact = np_program_step_targets(target) && !np_program_step_targets(program->model);
  bool shared_memory = compact && !strcmp(target, "10c");
  /* On the 10C a listing can fit yet consume registers used from the
     keyboard. Keep as many as possible by omitting redundant transfers. */
  if (shared_memory && plan_listing(program, target, report, stack_live_after, entry_keys,
                                    rewrite | COMPACT_LABELS, inlined_jumps)) return true;
  if (plan_listing(program, target, report, stack_live_after, entry_keys, rewrite, inlined_jumps))
    return true;
  if (compact && !shared_memory && strstr(report->message, "The translated listing needs")) {
    np_prog_report original = *report;
    if (plan_listing(program, target, report, stack_live_after, entry_keys, rewrite | COMPACT_LABELS,
                     inlined_jumps)) return true;
    if (!strstr(report->message, "The translated listing needs")) *report = original;
  }
  return false;
}

static bool translate_listing(np_program *program, const char *target, np_prog_report *report,
                              uint8_t *stack_live_after, unsigned entry_keys, unsigned rewrite) {
  return translate_listing_with_jumps(program, target, report, stack_live_after, entry_keys, rewrite, NULL);
}

static bool copy_source_step(const np_program *program, int i, int next,
                             np_program *expanded, np_prog_report *report) {
  int width = next - i;
  if (expanded->count + width > NP_PROG_MAX_STEPS) {
    snprintf(report->message, sizeof report->message, "The listing is too large after inlining its subroutines.");
    return false;
  }
  memcpy(expanded->step + expanded->count, program->step + i, (size_t)width * sizeof program->step[0]);
  expanded->count += width;
  return true;
}

static bool inline_subroutine(const np_program *program, const flow_step flow[], int call,
                              np_program *expanded, int depth_left, np_prog_report *report) {
  if (!depth_left) {
    snprintf(report->message, sizeof report->message,
             "Inlining step %d would exceed the source calculator's verified call depth.", call + 1);
    return false;
  }
  const char *operand = flow[call].name + 3;
  int search = is_hp65(program->model) ? 0 : flow[call].next % program->count;
  int label = find_source_label(flow, program->count, search, operand) - 1;
  if (label < 0) {
    snprintf(report->message, sizeof report->message,
             "The subroutine at step %d calls undefined label %s.", call + 1, operand);
    return false;
  }
  int start = flow[label].next, last = start, i = start;
  for (; i < program->count; i = flow[i].next) {
    const char *name = flow[i].name;
    if (!strcmp(name, "RTN") || !strncmp(name, "GTO", 3) || !strncmp(name, "LBL", 3) ||
        skips_instruction(name) || !strcmp(name, "R/S")) break;
    bool ok = !strncmp(name, "GSB", 3)
                ? inline_subroutine(program, flow, i, expanded, depth_left - 1, report)
                : copy_source_step(program, i, flow[i].next, expanded, report);
    if (!ok) return false;
    last = i;
  }
  if (i == program->count || strcmp(flow[i].name, "RTN")) {
    snprintf(report->message, sizeof report->message,
             "The target has no subroutine return. The call at step %d cannot be inlined as a straight-line routine.", call + 1);
    return false;
  }
  if (start == i || number_entry_step(flow[start].name) || number_entry_step(flow[last].name)) {
    snprintf(report->message, sizeof report->message,
             "Inlining the call at step %d can change number entry at the routine boundary.", call + 1);
    return false;
  }
  return true;
}

#include "program_translate_depth.inc"
#include "program_translate_inline.inc"

/* Inline straight-line routines on machines without stored calls. Keep
   the original definitions so the routines can still start at their labels. */
static bool inline_direct_calls(const np_program *program, np_program *expanded, np_prog_report *report) {
  flow_step flow[NP_PROG_MAX_STEPS] = {0};
  if (!describe_flow(program, flow)) return false;
  *expanded = *program;
  expanded->count = 0;
  bool inlined = false;
  int previous = -1, limit = call_limit(program->model);
  /* Keep the existing scope of the fallback for models with no stored calls. */
  if (!strncmp(program->model, "15c", 3) || !strncmp(program->model, "16c", 3)) limit = 1;
  for (int i = 0; i < program->count; previous = i, i = flow[i].next) {
    const char *name = flow[i].name;
    if (label_instruction(name) && label_index(name + 3) < 0) {
      snprintf(report->message, sizeof report->message,
               "A computed destination at step %d can change when a subroutine is inlined.", i + 1);
      return false;
    }
    if (!strncmp(name, "GSB", 3)) {
      if (previous >= 0 && skips_instruction(flow[previous].name)) {
        snprintf(report->message, sizeof report->message,
                 "The conditional before step %d skips a call that would span multiple steps after inlining.", i + 1);
        return false;
      }
      if (!inline_subroutine(program, flow, i, expanded, limit ? limit : 1, report)) return false;
      inlined = true;
    } else if (!copy_source_step(program, i, flow[i].next, expanded, report)) {
      return false;
    }
  }
  return inlined;
}

void np_program_translation_digest(const np_program *program, char hex[65]) {
  struct Sha_256 hash;
  uint8_t digest[32];
  sha_256_init(&hash, digest);
  for (int i = 0; i < program->count; i++) {
    const np_prog_step *step = &program->step[i];
    const uint8_t header[] = {step->program, step->user, step->count};
    sha_256_write(&hash, header, sizeof header);
    for (int j = 0; j < step->count; j++) {
      char code[sizeof step->code[j]];
      const char *input = step->code[j];
      size_t at = 0;
      if (*input == '-') code[at++] = *input++;
      while (input[0] == '0' && isdigit((unsigned char)input[1])) input++;
      while (*input) code[at++] = (char)toupper((unsigned char)*input++);
      code[at] = 0;
      sha_256_write(&hash, code, at + 1);
    }
  }
  sha_256_close(&hash);
  for (unsigned i = 0; i < sizeof digest; i++)
    snprintf(hex + 2 * i, 3, "%02x", digest[i]);
}

static bool find_merge(const char *name, const np_prog_step *steps, int count, void *context) {
  (void)count;
  if (!name || strcmp(name, "MRG")) return true;
  *(const np_prog_step **)context = steps;
  return false;
}

bool np_program_check_translation(const np_program *program, const char *target, np_prog_report *report) {
  if (is_hp6797(program->model) && !is_hp6797(target)) {
    const np_prog_step *merge = NULL;
    np_program_visit_listing(program, find_merge, &merge);
    if (merge) {
      report->status = NP_PROG_MODEL_MISMATCH;
      report->first_bad_step = (int)(merge - program->step);
      snprintf(report->message, sizeof report->message,
               "Step %d can merge a magnetic card while running. The target cannot merge HP-67/97 cards.",
               report->first_bad_step + 1);
      return false;
    }
  }
  if ((is_hp65(program->model) || is_hp6797(program->model)) && !strcmp(target, "95c")) {
    repeated_labels labels = {.program = program};
    if (np_program_visit_listing(program, inspect_labels, &labels)) {
      for (unsigned char letter = 'A'; letter <= 'e'; letter++) {
        if (letter > 'E' && letter < 'a') continue;
        if (labels.definitions[letter] < 2) continue;
        report->status = NP_PROG_MODEL_MISMATCH;
        report->first_bad_step = -1;
        snprintf(report->message, sizeof report->message,
                 "Keyboard label %c has multiple definitions. The target cannot select the same occurrence from the current program position.",
                 letter);
        return false;
      }
    }
  }
  if (!strcmp(program->model, "67") && !strcmp(target, "97")) {
    flow_step flow[NP_PROG_MAX_STEPS] = {0};
    if (describe_flow(program, flow)) {
      for (int i = 0; i < program->count; i = flow[i].next) {
        if (strcmp(flow[i].name, "-X-")) continue;
        int next = flow[i].next;
        while (next < program->count && !strcmp(flow[next].name, "PSE"))
          next = flow[next].next;
        if (next == flow[i].next || next == program->count ||
            !number_entry_step(flow[next].name)) continue;
        report->status = NP_PROG_MODEL_MISMATCH;
        report->first_bad_step = i;
        snprintf(report->message, sizeof report->message,
                 "Step %d starts a timed display before numeric entry. The HP-97 prints X without the HP-67 display hold and can take the next key at a different step.",
                 i + 1);
        return false;
      }
    }
  }
  return true;
}

static bool translate_direct(np_program *program, const char *target, np_prog_report *report) {
  if (!np_program_check_translation(program, target, report)) return false;
  if (translate_listing(program, target, report, NULL, 0, TRY_BANK_COPIES)) return true;
  if (!strcmp(report->message, "Multiple bank states reach the same code.")) {
    np_program *expanded = malloc(sizeof *expanded);
    bool copied = expanded && inline_direct_calls(program, expanded, report) &&
                  translate_listing(expanded, target, report, NULL, 0, RESTRUCTURE | TRY_BANK_COPIES);
    if (copied) {
      *program = *expanded;
      report->requires_clear = true;
    }
    free(expanded);
    if (copied || translate_listing(program, target, report, NULL, 0, 0)) return true;
    np_prog_report swap_report = *report;
    if (translate_listing(program, target, report, NULL, 0, RESTRUCTURE | BANK_FLAG)) return true;
    *report = swap_report;
  }
  if (program->count > 1 && is_hp6797(program->model) && !is_hp6797(target) &&
      (strstr(report->message, "(I)") || strstr(report->message, "indirect") ||
       strstr(report->message, "select a Topcat data register"))) {
    np_prog_report original = *report;
    if (translate_listing(program, target, report, NULL, 0, RESTRUCTURE | RESOLVE_DATA_INDEX))
      return true;
    if (!strstr(report->message, "Indirect register at step") &&
        !strstr(report->message, "Could not follow all paths")) *report = original;
  }
  char message[sizeof report->message];
  snprintf(message, sizeof message, "%.*s", (int)strcspn(report->message, ";"), report->message);
  if (program->count < 2 || (is_hp65(program->model) && is_hp6797(target)) ||
      (!strstr(message, "LBL") && !strstr(message, "GTO") && !strstr(message, "GSB") &&
       !strstr(message, "RTN") && !strchr(message, '?') && !strstr(message, "SKIP2") &&
       !strstr(message, "DSZ") && !strstr(message, "ISZ") &&
       !strstr(message, "STO I") && !strstr(message, "RCL I") &&
       !strstr(message, "P⇄S") &&
       !strstr(message, "NOP") && !strstr(message, "SPACE") &&
       !strstr(message, "SF ") && !strstr(message, "CF ")))
    return false;
  if (translate_listing(program, target, report, NULL, 0, RESTRUCTURE)) return true;
  if (is_hp65(target) && strstr(report->message, "No free label can replace") &&
      translate_listing(program, target, report, NULL, 0, RESTRUCTURE | FLEX_LABELS)) return true;
  if (strstr(report->message, "No free label") &&
      translate_listing(program, target, report, NULL, 0, RESTRUCTURE | FLEX_LABELS | SHARE_LABELS)) return true;
  if (strstr(report->message, "computed branch can still select") &&
      translate_listing(program, target, report, NULL, 0, RESTRUCTURE | FLEX_LABELS |
                        SHARE_LABELS | RESOLVE_SELECTOR)) return true;
  if (np_program_step_targets(target) && strchr(report->message, '?') &&
      translate_listing(program, target, report, NULL, 0, RESTRUCTURE | BUILD_PREDICATES)) return true;
  if (!np_program_step_targets(target) || !strncmp(target, "33", 2) ||
      np_program_step_targets(program->model) || is_hp95c(program->model) ||
      (!strstr(report->message, "GSB") && !strstr(report->message, "RTN")))
    return false;
  np_program *expanded = malloc(sizeof *expanded);
  bool ok = expanded && inline_direct_calls(program, expanded, report) &&
            translate_listing(expanded, target, report, NULL, 0, RESTRUCTURE);
  if (!ok && expanded) {
    int destinations[NP_PROG_MAX_STEPS];
    bool inlined = inline_branching_calls(program, expanded, destinations, target, false, report);
    if (!inlined && (is_hp65(program->model) || is_hp6797(program->model)) &&
        strstr(report->message, "number entr"))
      inlined = inline_branching_calls(program, expanded, destinations, target, true, report);
    if (inlined)
      ok = translate_listing_with_jumps(expanded, target, report, NULL, 0,
                                        RESTRUCTURE | BUILD_PREDICATES, destinations);
  }
  if (ok) {
    *program = *expanded;
    report->requires_clear = true;
  }
  free(expanded);
  return ok;
}

bool np_program_translate_hp65(np_program *program, const char *target,
                               np_prog_report *report, uint8_t *stack_live_after, unsigned entry_keys) {
  return !strcmp(program->model, "65") && is_hp6797(target) &&
         translate_listing(program, target, report, stack_live_after, entry_keys, false);
}

/* Keep the HP-65 word numbers through the intermediate listing. Its
   translator resolves the two-word skips and number boundaries before
   the second translator sees any of the generated labels or commands. */
static bool classic_intermediate(const np_program *source, np_program *middle, bool hp41,
                                 unsigned *initial_flags) {
  if (!is_hp65(source->model) || source->count <= 1) return false;
  /* A card requiring the raw R/S startup uses Topcat flag 3 across an
     entry. Its state does not compose with the targets' entry contracts. */
  if (source->hp65_entry_hints & NP_HP65_RAW_START) return false;
  flow_step flow[NP_PROG_MAX_STEPS] = {0};
  if (!describe_flow(source, flow)) return false;
  unsigned entries = 0;
  int last = 0;
  for (int i = 0; i < source->count; i = flow[i].next) {
    const char *name = flow[i].name;
    if (strcmp(name, "NOP")) last = i;
    if (hp41 && !strncmp(name, "LBL", 3) && name[3] >= 'A' && name[3] <= 'E') {
      unsigned bit = 1u << (name[3] - 'A');
      if (entries & bit) return false;
      entries |= bit;
    }
  }
  for (int i = 0; i < source->count; i = flow[i].next) {
    if (strncmp(flow[i].name, "GSB", 3)) continue;
    int destination = flow_destination(flow, source->count, i, true);
    /* A call into a blank card tail must be filled by the operator. */
    if (destination == last) return false;
  }
  *middle = *source;
  for (int i = 0; i < middle->count; i++) middle->step[i].line = i + 1;
  np_prog_report report = {.first_bad_step = -1};
  unsigned hints = source->hp65_entry_hints;
  if (!(hints & 31u)) hints |= 31u;
  if (!np_program_translate_hp65(middle, "67", &report, NULL, hints | HP65_STAGED_ENTRY))
    return false;
  middle->hp65_entry_hints = hints;
  /* Classic flags 1 and 2 become the persistent Topcat flags 1 and 0.
     Flag 2 on the HP-67 belongs to the code generated by stage one. */
  middle->source_flags_known = (source->source_flags_known & 2u) | ((source->source_flags_known >> 2) & 1u);
  middle->source_flags = (source->source_flags & 2u) | ((source->source_flags >> 2) & 1u);
  /* A stored/data-card value for R8 cannot become an implicit selector. */
  if (strstr(report.message, "R8 moved to index register I") || !describe_flow(middle, flow))
    return false;
  unsigned tested = 0;
  for (int i = 0; i < middle->count; i = flow[i].next) {
    unsigned flag;
    if (topcat_flag(flow[i].name, &flag) == FLAG_TEST) tested |= 1u << flag;
  }
  *initial_flags = 0;
  for (unsigned flag = 0; flag < 4; flag++) {
    if (!(tested & (1u << flag)) || topcat_sets_flag(flow, middle->count, flag, false)) continue;
    if (hp41 || !(middle->source_flags_known & (1u << flag))) return false;
    *initial_flags |= 1u << flag;
  }
  return true;
}

static bool classic_blank_target(const char *target) {
  static const char *const models[] = {"11c", "15c", "15c-192", "19c", "29c", "34c", "95c"};
  for (size_t i = 0; i < sizeof models / sizeof models[0]; i++)
    if (!strcmp(target, models[i])) return true;
  return false;
}

bool np_program_translate(np_program *program, const char *target, np_prog_report *report) {
  if (translate_direct(program, target, report)) return true;
  if (!is_hp65(program->model) || !classic_blank_target(target) ||
      !strstr(report->message, "NOP")) return false;
  np_program *middle = malloc(sizeof *middle);
  if (!middle) return false;
  np_prog_report final = {.first_bad_step = -1};
  unsigned initial_flags;
  bool ok = classic_intermediate(program, middle, false, &initial_flags);
  if (ok) {
    int origins[NP_PROG_MAX_STEPS];
    int count = middle->count;
    for (int i = 0; i < count; i++) origins[i] = middle->step[i].line;
    ok = translate_direct(middle, target, &final);
    for (unsigned flag = 0; ok && flag < 3; flag++)
      if ((initial_flags & (1u << flag)) && !middle->initial_flag_register[flag][0]) ok = false;
    if (ok) {
      for (int i = 0; i < middle->count; i++) {
        int origin = middle->step[i].line;
        if (origin > 0) middle->step[i].line = program->step[origin - 1].line;
      }
      for (size_t i = 0; i < sizeof middle->entry_labels / sizeof middle->entry_labels[0]; i++) {
        int step = middle->entry_labels[i].step;
        if (step > 0 && step <= count)
          middle->entry_labels[i].step = origins[step - 1] ? origins[step - 1] : 1;
      }
      if (program->hp65_entry_hints & NP_HP65_RADIAN_HMS)
        translation_warning(middle, "Set RAD before running the card.");
      *program = *middle;
      final.staged = true;
      final.requires_clear = true;
      *report = final;
    }
  }
  free(middle);
  return ok;
}

#include "program_translate_hp41.inc"

bool np_program_visit_listing(const np_program *program, np_program_command_visitor visit,
                              void *context) {
  command *choices = NULL;
  size_t count = 0;
  if (is_hp65(program->model) && !build_catalog(program->model, &choices, &count)) return false;
  bool ok = true;
  for (int i = 0; ok && i < program->count;) {
    char name[MAX_NAME], label[72];
    int used;
    bool known = name_command(program, i, choices, count, name, label, &used);
    ok = visit(known ? name : NULL, &program->step[i], used, context);
    i += used;
  }
  free(choices);
  return ok;
}
