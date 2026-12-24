/* SPDX-License-Identifier: GPL-2.0-or-later */
/* The one-way study uses the shared stored-command catalog. */
typedef struct {
  np_app *app;
  uint8_t *bytes;
  size_t count;
  int registers;
  bool number;
  bool failed;
  int first;
  char why[240];
  char *caveats;
} hp41_conversion;

static void caveat(hp41_conversion *t, const char *what) {
  if (strstr(t->caveats, what)) return;
  size_t used = strlen(t->caveats);
  snprintf(t->caveats + used, NP_HP41_CAVEATS - used, "%s%s", used ? "\n" : "", what);
}

static void refuse(hp41_conversion *t, const char *name, int step, int line, const char *reason) {
  if (t->failed) return;
  t->failed = true;
  t->first = step;
  snprintf(t->why, sizeof t->why, "Step %d (line %d), %s. %s.", step, line, name, reason);
}

static void emit(hp41_conversion *t, uint8_t byte) {
  if (t->count < NP_HP41_BRIDGE_BYTES)
    t->bytes[t->count++] = byte;
  else if (!t->failed)
    refuse(t, "program length", 0, 0, "The assembled program exceeds HP-41 program memory");
}

/* Assemble just the forms emitted by the one-way rules, using the same
   ROM-derived one-byte opcode table as the program viewer. */
static void add(hp41_conversion *t, const char *text, int line, const char *from) {
  if (t->failed) return;
  bool print_stack = !strcmp(text, "PRSTK");
  if (print_stack || !strcmp(text, "PRX")) {
    int function = print_stack ? 19 : 20;
    if (!np_module_xrom_named(t->app, 29, function, text)) {
      refuse(t, from, t->first, line,
             "Install a printer module providing PRX (82143A, 82160A with printer ROM, or 82242A)");
      return;
    }
    emit(t, 0xa7);
    emit(t, 0x40 + function);
    if (!print_stack)
      caveat(t, "PRTX uses the installed HP-41 PRX function. Number entry may print differently.");
    t->number = false;
  } else if (strchr(text, '"')) {
    const char *label = strchr(text, '"') + 1;
    size_t n = strcspn(label, "\"");
    if (!strncmp(text, "LBL", 3)) {
      emit(t, 0xc0);
      emit(t, 0);
      emit(t, 0xf1 + n);
      emit(t, 0);
    } else {
      emit(t, 0x1d);
      emit(t, 0xf0 + n);
    }
    for (size_t i = 0; i < n; i++) emit(t, label[i]);
  } else if (!strcmp(from, "number")) {
    if (t->number) emit(t, 0);
    for (const char *p = text; *p; p++) {
      if (*p == '-') emit(t, 0x1c);
      else if (*p == 'E') emit(t, 0x1b);
      else if (*p == '.') emit(t, 0x1a);
      else emit(t, 0x10 + *p - '0');
    }
    t->number = true;
    return;
  } else {
    for (unsigned i = 1; i < 256; i++) {
      if (strcmp(text, hp41_canonical[i])) continue;
      emit(t, i);
      int required = i >= 0x20 && i <= 0x3f ? (i & 15) + 1 : 0;
      if (!strcmp(text, "SIGMA+") || !strcmp(text, "SIGMA-") || !strcmp(text, "CLSIGMA") ||
          !strcmp(text, "MEAN") || !strcmp(text, "SDEV")) {
        required = 17;
        caveat(t, "Use the default HP-41 statistics block beginning at R11.");
      }
      if (required > t->registers) t->registers = required;
      t->number = false;
      return;
    }
    static const struct { const char *name; uint8_t op; } operands[] = {
      {"RCL", 0x90}, {"STO", 0x91}, {"ST+", 0x92}, {"ST-", 0x93}, {"ST*", 0x94}, {"ST/", 0x95},
      {"X<>", 0xce}, {"SIGMAREG", 0x99}, {"FIX", 0x9c}, {"SCI", 0x9d}, {"ENG", 0x9e}, {"SF", 0xa8}, {"CF", 0xa9}, {"FS?C", 0xaa}, {"FS?", 0xac},
      {"LBL", 0xcf}, {"XEQ", 0xe0}, {"GTO", 0xd0},
    };
    const char *arg = strchr(text, ' ');
    for (size_t i = 0; arg && i < sizeof operands / sizeof operands[0]; i++) {
      size_t prefix = (size_t)(arg - text);
      if (strlen(operands[i].name) != prefix || strncmp(operands[i].name, text, prefix)) continue;
      bool indirect = !strncmp(arg + 1, "IND ", 4);
      int n = atoi(arg + (indirect ? 5 : 1));
      uint8_t op = operands[i].op;
      if (indirect && (op == 0xd0 || op == 0xe0)) {
        emit(t, 0xae);
        emit(t, n | (op == 0xe0 ? 128 : 0));
      } else if (op == 0xd0 && n <= 14) {
        emit(t, 0xb1 + n);
        emit(t, 0);
      } else if (op == 0xcf && n <= 14) {
        emit(t, 1 + n);
      } else {
        emit(t, op);
        if (op == 0xd0 || op == 0xe0) emit(t, 0);
        emit(t, n | (indirect ? 128 : 0));
      }
      if (((op >= 0x90 && op <= 0x95) || op == 0xce || indirect) && n + 1 > t->registers)
        t->registers = n + 1;
      t->number = false;
      return;
    }
    refuse(t, from, t->first, line, "The mapped HP-41 instruction could not be assembled");
  }
  t->number = false;
}

static int hp41_local_label(const char *name) {
  if (!label_instruction(name)) return -1;
  const char *operand = name + 3;
  if (operand[0] == '.' && isdigit((unsigned char)operand[1]) && !operand[2])
    return 20 + operand[1] - '0';
  if (!operand[0] || operand[1]) return -1;
  if (isdigit((unsigned char)*operand)) return *operand - '0';
  if (*operand >= 'A' && *operand <= 'E') return 10 + *operand - 'A';
  if (*operand >= 'a' && *operand <= 'e') return 15 + *operand - 'a';
  return -1;
}

static void hp41_show(hp41_conversion *t, const char *name, int line,
                      const char *previous, bool lift_dead, bool guarded) {
  bool stack = shows_stack(name);
  const char *print = stack ? "PRSTK" : "PRX";
  if (np_module_xrom_named(t->app, 29, stack ? 19 : 20, print)) {
    add(t, print, line, name);
    return;
  }
  bool entered = !strcmp(previous, "ENTER");
  bool cleared = !strcmp(previous, "CLX");
  bool restore = !enables_lift(previous) && strcmp(previous, "X<>Y") && !lift_dead;
  if (restore && !entered && !cleared) {
    refuse(t, name, t->first, line, "an HP-41 pause would enable stack lift on an unknown path");
    return;
  }
  if (guarded && (stack || restore)) {
    refuse(t, name, t->first, line, "the source test skips one instruction and the display needs several");
    return;
  }
  for (int i = 0; i < (stack ? 4 : 1); i++) {
    add(t, "PSE", line, name);
    if (stack) add(t, "RDN", line, name);
  }
  if (restore && entered) {
    add(t, "RDN", line, name);
    add(t, "ENTER^", line, name);
  } else if (restore) {
    add(t, "CLX", line, name);
  }
  caveat(t, stack ? "Stack values are shown one at a time, starting with X."
                  : "The program briefly displays X in place of printing.");
}

/* The HP-41 mnemonic of a universal command name: the byte compiler's spelling. NULL when the
   HP-41 has no such command; "" for one that becomes nothing (NOP). */
static const char *hp41_spelling(const char *name, char out[48]) {
  static const struct { const char *universal, *hp41; } table[] = {
    {"+", "+"}, {"-", "-"}, {"*", "*"}, {"/", "/"},
    {"X<Y?", "X<Y?"}, {"X>Y?", "X>Y?"}, {"X<=Y?", "X<=Y?"}, {"X=Y?", "X=Y?"}, {"X!=Y?", "X#Y?"},
    {"X<0?", "X<0?"}, {"X>0?", "X>0?"}, {"X=0?", "X=0?"}, {"X!=0?", "X#0?"}, {"X<=0?", "X<=0?"},
    {"SIGMA+", "SIGMA+"}, {"SIGMA-", "SIGMA-"}, {"H.MS+", "HMS+"}, {"H.MS-", "HMS-"},
    {"DELTA%", "%CH"}, {"%", "%"}, {"R->P", "R-P"}, {"R<-P", "P-R"},
    {"LN", "LN"}, {"X^2", "X^2"}, {"SQRT", "SQRT"}, {"Y^X", "Y^X"}, {"CHS", "CHS"}, {"E^X", "E^X"},
    {"LOG", "LOG"}, {"10^X", "10^X"}, {"SIN", "SIN"}, {"COS", "COS"}, {"TAN", "TAN"},
    {"SIN^-1", "ASIN"}, {"COS^-1", "ACOS"}, {"TAN^-1", "ATAN"}, {"INV", "1/X"}, {"ABS", "ABS"},
    {"FACT", "FACT"}, {"INT", "INT"}, {"FRAC", "FRC"}, {"D->R", "D-R"}, {"D<-R", "R-D"},
    {"H->H.MS", "HMS"}, {"H<-H.MS", "HR"}, {"RND", "RND"}, {"DEG", "DEG"}, {"RAD", "RAD"},
    {"GRD", "GRAD"}, {"ENTER", "ENTER^"}, {"R/S", "STOP"}, {"RTN", "RTN"}, {"PSE", "PSE"},
    {"CLREG", "CLRG"}, {"CL.R", "CLRG"}, {"CLSIGMA", "CLSIGMA"}, {"X<>Y", "X<>Y"}, {"PI", "PI"},
    {"CLSTK", "CLST"}, {"RDOWN", "RDN"}, {"RUP", "R^"}, {"LASTX", "LASTX"}, {"CLX", "CLX"},
    {"PRTX", "PRX"}, {"MEAN", "MEAN"}, {"STDDEV", "SDEV"}, {"NOP", ""},
    /* The HP-67 and 97 storage registers A-E are renamed R30-R34: clear of the HP-41's
       statistics registers (R11-R16 by default), as the dotted registers below are. */
    {"STOA", "STO 30"}, {"STOB", "STO 31"}, {"STOC", "STO 32"}, {"STOD", "STO 33"}, {"STOE", "STO 34"},
    {"RCLA", "RCL 30"}, {"RCLB", "RCL 31"}, {"RCLC", "RCL 32"}, {"RCLD", "RCL 33"}, {"RCLE", "RCL 34"},
  };
  static const struct { const char *universal, *hp41; } operands[] = {
    {"RCL", "RCL"}, {"STO", "STO"}, {"STO+", "ST+"}, {"STO-", "ST-"}, {"STO*", "ST*"}, {"STO/", "ST/"},
    {"FIX", "FIX"}, {"SCI", "SCI"}, {"ENG", "ENG"}, {"SF", "SF"}, {"CF", "CF"}, {"F?", "FS?"},
  };
  int local = hp41_local_label(name);
  if (local >= 0) {
    snprintf(out, 48, "%.3s %02d", !strncmp(name, "GSB", 3) ? "XEQ" : name, local);
    return out;
  }
  for (size_t i = 0; i < sizeof table / sizeof table[0]; i++)
    if (!strcmp(name, table[i].universal)) {
      snprintf(out, 48, "%s", table[i].hp41);
      return out;
    }
  size_t n = strlen(name);
  for (size_t i = 0; i < sizeof operands / sizeof operands[0]; i++) {
    size_t len = strlen(operands[i].universal);
    if (strncmp(name, operands[i].universal, len)) continue;
    /* Register n is R 0n; a dotted register .n (a second bank of ten on the 55, 19C, 29C, 34C,
       11C, 15C and 95C) is renamed R 2n, clear of R11-R16, where the HP-41 keeps its sums. */
    if (n == len + 1 && isdigit((unsigned char)name[len])) {
      /* A register, a label, a jump or a flag takes two digits (R 05, LBL 05, SF 05); the
         display functions one (FIX 4), as the HP-41 shows them. */
      snprintf(out, 48, i >= 6 && i <= 8 ? "%s %c" : "%s 0%c", operands[i].hp41, name[len]);
      return out;
    }
    if (n == len + 2 && name[len] == '.' && isdigit((unsigned char)name[len + 1])) {
      snprintf(out, 48, "%s 2%c", operands[i].hp41, name[len + 1]);
      return out;
    }
  }
  /* The HP-67 and 97 spellings: F0? is the flag test. */
  if (n == 3 && name[0] == 'F' && isdigit((unsigned char)name[1]) && name[2] == '?') {
    snprintf(out, 48, "%s 0%c", name[1] == '2' ? "FS?C" : "FS?", name[1]);
    return out;
  }
  return NULL;
}

static bool number_part(const char *name) {
  return !strcmp(name, "EEX") || (name[0] && !name[1] && (isdigit((unsigned char)name[0]) || name[0] == '.'));
}

/* A number in the making, as keystroke steps build it. */
typedef struct {
  char text[64];
  bool active, exponent, exp_sign;
  int line;
} number;

static void flush(hp41_conversion *t, number *n) {
  if (!n->active) return;
  add(t, n->text, n->line, "number");
  memset(n, 0, sizeof *n);
}

/* One digit, '.' or EEX step; CHS only while a number is in the making (after an operation it
   is the CHS function, which the caller has already dealt with). The HP-41 stores a number's
   exponent sign after its digits; the compiler writes that from "1.5E-3". */
static void number_step(hp41_conversion *t, number *n, const char *model, const char *name, int line) {
  if (strlen(n->text) >= sizeof n->text - 2) {
    refuse(t, name, t->first, line, "Numeric entry is too long");
    return;
  }
  if (!strcmp(name, "EEX") && n->exponent) flush(t, n);     /* EEX twice: a new number */
  if (!n->active) {
    memset(n, 0, sizeof *n);
    n->active = true;
    n->line = line;
  }
  if (!strcmp(name, "EEX")) {
    n->exponent = true;
    strcat(n->text, "E");
  } else if (!strcmp(name, "CHS")) {
    char *sign = n->exponent ? strchr(n->text, 'E') + 1 : n->text;
    if (*sign == '-')
      memmove(sign, sign + 1, strlen(sign));
    else
      memmove(sign + 1, sign, strlen(sign) + 1), *sign = '-';
  } else if (name[0] == '.' && !n->exponent && strchr(n->text, '.')) {
    if (!strcmp(model, "25") || !strcmp(model, "25c")) return;
    flush(t, n);
    number_step(t, n, model, name, line);
  } else
    strcat(n->text, name);
}

/* The name the catalog gives the command at step I, how many steps it takes and its label. */
static bool name_command(const np_program *p, int i, const command *source_choices, size_t source_size,
                         char name[MAX_NAME], char label[72], int *used) {
  const np_prog_step *step = &p->step[i];
  label[0] = name[0] = 0;
  *used = 1;
  const command *hp65 = is_hp65(p->model) ? hp65_decode(source_choices, source_size, step, p->count - i) : NULL;
  bool known = hp65 ? true : is_hp55(p->model) ? hp55_group(step, p->count - i, used, label)
                   : is_hp95c(p->model) ? np_hp95c_label(step, label)
                   : hp6797_group(p->model, step, p->count - i, used, label) ? true
                   : picker_label(p->model, step, label);
  if (hp65) {
    *used = hp65->count;
    snprintf(label, 72, "%.71s", hp65->name);
    snprintf(name, MAX_NAME, "%s", hp65->name);
    return true;
  }
  return known && make_name(p->model, step, label, name);
}

/* ---- Statistics registers ---------------------------------------------------------------
   Where each model's ROM keeps the sums of SUM+ (registers named as the catalog names their
   operands: "4", ".5", "A"), read off the emulated ROMs with "np-hp41-one-way stats" (two
   SUM+ pairs on a cleared calculator, then every register recalled: the registers that
   changed are the block). Where each sum sits, in block order n, sum x, sum x^2, sum y,
   sum y^2, sum xy: HP-25 R3-R7 (sum x^2 not shown apart: the 25 has five registers for six
   sums); 33E R2-R7; 38E R1-R6; 10C and 11C R0-R5; 12C R1-R6; 29C and 19C R.0-R.5; 34C R0-R5;
   15C R2-R7; HP-41 R11-R16 at the manual's default SUMREG 11. A listing that accumulates
   statistics and reads or writes one of these by number would read something else on the
   HP-41: it is refused. Where the block was not located (67, 97: not in R0-R9 or A-E, and
   the secondary registers did not answer the script keys; 16C: SUM+ left no sum; 95C and
   15C-192: no plain KML to probe), every register counts until it is. */
/* Not located: every register the catalog can name. */
#define ALL_PRIMARY "0 1 2 3 4 5 6 7 8 9 A B C D E"
#define ALL_REGISTERS ALL_PRIMARY " .0 .1 .2 .3 .4 .5 .6 .7 .8 .9 I"
static const struct { const char *model, *registers; } statistics_registers[] = {
  {"25", "3 4 5 6 7"}, {"25c", "3 4 5 6 7"},
  {"33e", "2 3 4 5 6 7"}, {"33c", "2 3 4 5 6 7"}, {"38e", "1 2 3 4 5 6"}, {"38c", "1 2 3 4 5 6"},
  {"10c", "0 1 2 3 4 5"}, {"12c", "1 2 3 4 5 6"},
  {"29c", ".0 .1 .2 .3 .4 .5"}, {"19c", ".0 .1 .2 .3 .4 .5"}, {"34c", "0 1 2 3 4 5"},
  {"11c", "0 1 2 3 4 5"}, {"15c", "2 3 4 5 6 7"},
  {"55", ".0 .1 .2 .3 .4 .5"},
  {"41c", "11 12 13 14 15 16"}, {"41cv", "11 12 13 14 15 16"}, {"41cx", "11 12 13 14 15 16"},
  /* Not located on the ROM: every register counts until the block is. */
  {"67", ALL_PRIMARY}, {"97", ALL_PRIMARY},
  {"16c", ALL_REGISTERS}, {"16c-extended", ALL_REGISTERS}, {"95c", ALL_REGISTERS}, {"15c-192", ALL_REGISTERS},
};

/* The register a command names (RCL4 -> "4", STO+.5 -> ".5", STOA -> "A"), or NULL. */
static const char *register_of(const char *name, char out[16]) {
  static const char *const prefixes[] = {"STO+", "STO-", "STO*", "STO/", "RCL", "STO", "X<>"};
  for (size_t i = 0; i < sizeof prefixes / sizeof prefixes[0]; i++) {
    size_t len = strlen(prefixes[i]);
    if (strncmp(name, prefixes[i], len) || !name[len] || strlen(name) - len >= 16) continue;
    snprintf(out, 16, "%s", name + len);
    return out;
  }
  return NULL;
}

static bool statistics_register(const char *model, const char *name) {
  char reg[16];
  if (!register_of(name, reg)) return false;
  for (size_t i = 0; i < sizeof statistics_registers / sizeof statistics_registers[0]; i++) {
    if (strcmp(model, statistics_registers[i].model)) continue;
    const char *p = statistics_registers[i].registers;
    while (*p) {
      size_t n = strcspn(p, " ");
      if (n == strlen(reg) && !strncmp(p, reg, n)) return true;
      p += n;
      while (*p == ' ') p++;
    }
  }
  return false;
}

/* Labels 00–14 use short encodings. The ROM also searches local 15–99. */
static int fresh(bool taken[100]) {
  for (int k = 0; k < 100; k++)
    if (!taken[k]) return taken[k] = true, k;
  return -1;
}

static int hp41_mapped_sum(const statistic_registers *layout, const char *name, size_t *prefix) {
  static const int sum_registers[] = {16, 11, 12, 13, 14, 15};
  int operand = numbered_operand(name, prefix);
  if (operand < 0 || !layout) return -1;
  for (int i = 0; i < STAT_SUMS; i++)
    if (layout->sum[i] == operand) return sum_registers[i];
  return -1;
}

static void hp41_register_command(hp41_conversion *t, const char *op, int reg, int line,
                                  const char *name) {
  char command[16];
  snprintf(command, sizeof command, "%s %02d", op, reg);
  add(t, command, line, name);
}

/* MEAN and SDEV on the HP-41 replace X and Y and save the old X.
   Save the levels that the source's push would retain, then rebuild the stack. */
static void hp41_statistic_push(hp41_conversion *t, statistic_stack effect, const int scratch[4],
                               const char *spelling, const char *name, int line) {
  int retained = 4 - effect.results;
  for (int level = 0; level < retained; level++) {
    hp41_register_command(t, "STO", scratch[level], line, name);
    add(t, "RDN", line, name);
  }
  add(t, "LASTX", line, name);
  add(t, spelling, line, name);
  hp41_register_command(t, "STO", scratch[retained], line, name);
  if (effect.results == 2) {
    add(t, "X<>Y", line, name);
    hp41_register_command(t, "STO", scratch[retained + 1], line, name);
  }
  for (int level = retained - 1; level >= 0; level--)
    hp41_register_command(t, "RCL", scratch[level], line, name);
  for (int level = 3; level >= retained; level--)
    hp41_register_command(t, "RCL", scratch[level], line, name);
}

static void hp41_restore_x(hp41_conversion *t, int saved, int line, const char *name) {
  add(t, "CLX", line, name);
  hp41_register_command(t, "RCL", saved, line, name);
}

/* Topcat SDEV takes square roots of the absolute variances. The 41
   rejects a negative variance, even in the unused component. Repair
   only a negative component, then restore both original second moments. */
static void hp41_repair_variance(hp41_conversion *t, int sum, int squares, int n,
                                 int done, int line) {
  const char *name = "SDEV";
  hp41_restore_x(t, sum, line, name);
  add(t, "X^2", line, name);
  hp41_register_command(t, "RCL", n, line, name);
  add(t, "/", line, name);
  hp41_register_command(t, "RCL", squares, line, name);
  add(t, "X<>Y", line, name);
  add(t, "X<=Y?", line, name);
  hp41_register_command(t, "GTO", done, line, name);
  add(t, "2", line, "number");
  add(t, "*", line, name);
  add(t, "X<>Y", line, name);
  add(t, "-", line, name);
  hp41_register_command(t, "STO", squares, line, name);
  hp41_register_command(t, "LBL", done, line, name);
}

static void hp41_banked_sdev(hp41_conversion *t, int base, bool relocated, bool taken[],
                            int line) {
  const char *name = "SDEV";
  int x_done = fresh(taken), y_done = fresh(taken), restore = fresh(taken);
  if (x_done < 0 || y_done < 0 || restore < 0) {
    refuse(t, name, t->first, line, "no local label is free for the statistics variance");
    return;
  }
  for (int level = 0; level < 4; level++) {
    hp41_register_command(t, "STO", 41 + level, line, name);
    add(t, "RDN", line, name);
  }
  hp41_restore_x(t, base + 1, line, name);
  hp41_register_command(t, "STO", 45, line, name);
  hp41_restore_x(t, base + 3, line, name);
  hp41_register_command(t, "STO", 46, line, name);
  add(t, "CLX", line, name);
  add(t, "1", line, "number");
  hp41_register_command(t, "RCL", base + 5, line, name);
  add(t, "X<=Y?", line, name);
  hp41_register_command(t, "GTO", restore, line, name);
  hp41_repair_variance(t, base, base + 1, base + 5, x_done, line);
  hp41_repair_variance(t, base + 2, base + 3, base + 5, y_done, line);
  hp41_register_command(t, "LBL", restore, line, name);
  for (int level = 3; level >= 0; level--)
    hp41_register_command(t, "RCL", 41 + level, line, name);
  if (relocated) hp41_register_command(t, "SIGMAREG", base, line, name);
  add(t, name, line, name);
  hp41_register_command(t, "STO", 41, line, name);
  hp41_restore_x(t, 45, line, name);
  hp41_register_command(t, "STO", base + 1, line, name);
  hp41_restore_x(t, 46, line, name);
  hp41_register_command(t, "STO", base + 3, line, name);
  hp41_restore_x(t, 41, line, name);
}

static void hp41_bank_swap(hp41_conversion *t, unsigned pairs, const int map[], int line) {
  hp41_register_command(t, "STO", 36, line, "P<>S");
  for (int reg = 0; reg < 10; reg++) {
    if (!(pairs & (1u << reg))) continue;
    hp41_restore_x(t, map[reg], line, "P<>S");
    hp41_register_command(t, "X<>", map[SECONDARY_REGISTERS + reg], line, "P<>S");
    hp41_register_command(t, "STO", map[reg], line, "P<>S");
  }
  hp41_restore_x(t, 36, line, "P<>S");
}

static bool hp41_counter(const char *model, const char *name) {
  return (is_hp6797(model) && (!strcmp(name, "ISZI") || !strcmp(name, "DSZI"))) ||
         ((counter_uses_r0(model) || is_hp95c(model)) &&
          (!strcmp(name, "ISZ") || !strcmp(name, "DSZ")));
}

/* Topcat and Woodstock counters skip when the result has magnitude below one. */
static void hp41_counter_step(hp41_conversion *t, const char *model, const char *name,
                              int next, int past, int negative, int run, int refresh, int line) {
  int counter = counter_uses_r0(model) ? 0 : 35;
  hp41_register_command(t, "STO", 36, line, name);
  add(t, "X<>Y", line, name);
  hp41_register_command(t, "STO", 37, line, name);
  add(t, "X<>Y", line, name);
  add(t, "CLX", line, name);
  add(t, "1", line, "number");
  hp41_register_command(t, name[0] == 'I' ? "ST+" : "ST-", counter, line, name);
  if (refresh >= 0) hp41_register_command(t, "XEQ", refresh, line, name);
  add(t, "X<>Y", line, name);
  hp41_restore_x(t, counter, line, name);
  add(t, "X<Y?", line, name);
  hp41_register_command(t, "GTO", negative, line, name);
  hp41_register_command(t, "GTO", run, line, name);
  hp41_register_command(t, "LBL", negative, line, name);
  add(t, "X<>Y", line, name);
  add(t, "CLX", line, name);
  add(t, "-1", line, "number");
  add(t, "X<>Y", line, name);
  add(t, "X<=Y?", line, name);
  hp41_register_command(t, "GTO", run, line, name);
  add(t, "X<>Y", line, name);
  hp41_restore_x(t, 37, line, name);
  add(t, "X<>Y", line, name);
  hp41_restore_x(t, 36, line, name);
  hp41_register_command(t, "GTO", past, line, name);
  hp41_register_command(t, "LBL", run, line, name);
  add(t, "X<>Y", line, name);
  hp41_restore_x(t, 37, line, name);
  add(t, "X<>Y", line, name);
  hp41_restore_x(t, 36, line, name);
  hp41_register_command(t, "GTO", next, line, name);
}

/* The Classic subtracts one from R8, except for nonzero fractions
   below one and magnitudes at least 1e10. Only an exact zero skips. */
static void hp41_classic_dsz(hp41_conversion *t, int past, int small, int decrement,
                            int nonzero, int line) {
  const char *name = "DSZ:SKIP2";
  hp41_register_command(t, "STO", 36, line, name);
  add(t, "X<>Y", line, name);
  hp41_register_command(t, "STO", 37, line, name);
  add(t, "CLX", line, name);
  add(t, "1E10", line, "number");
  add(t, "X<>Y", line, name);
  hp41_restore_x(t, 8, line, name);
  add(t, "X=0?", line, name);
  hp41_register_command(t, "GTO", decrement, line, name);
  add(t, "X<0?", line, name);
  add(t, "CHS", line, name);
  add(t, "X<Y?", line, name);
  hp41_register_command(t, "GTO", small, line, name);
  hp41_register_command(t, "GTO", nonzero, line, name);
  hp41_register_command(t, "LBL", small, line, name);
  add(t, "X<>Y", line, name);
  add(t, "CLX", line, name);
  add(t, "1", line, "number");
  add(t, "X<>Y", line, name);
  add(t, "X<Y?", line, name);
  hp41_register_command(t, "GTO", nonzero, line, name);
  hp41_register_command(t, "LBL", decrement, line, name);
  add(t, "CLX", line, name);
  add(t, "1", line, "number");
  hp41_register_command(t, "ST-", 8, line, name);
  hp41_restore_x(t, 8, line, name);
  add(t, "X#0?", line, name);
  hp41_register_command(t, "GTO", nonzero, line, name);
  add(t, "X<>Y", line, name);
  hp41_restore_x(t, 37, line, name);
  add(t, "X<>Y", line, name);
  hp41_restore_x(t, 36, line, name);
  hp41_register_command(t, "GTO", past, line, name);
  hp41_register_command(t, "LBL", nonzero, line, name);
  add(t, "X<>Y", line, name);
  hp41_restore_x(t, 37, line, name);
  add(t, "X<>Y", line, name);
  hp41_restore_x(t, 36, line, name);
}

/* Reserve a checked copy of I for indirect register operations.
   HP-41 IND uses an absolute, truncated address, as the Topcat does.
   An out-of-range selector names a nonexistent register on the HP-41
   so the error occurs at the indirect instruction, not at STO I. */
static void hp41_checked_index(hp41_conversion *t, const int labels[6]) {
  const char *name = "indirect register";
  hp41_register_command(t, "STO", 39, 0, name);
  add(t, "X<>Y", 0, name);
  hp41_register_command(t, "STO", 40, 0, name);
  add(t, "CLX", 0, name);
  add(t, "26", 0, "number");
  add(t, "X<>Y", 0, name);
  hp41_restore_x(t, 35, 0, name);
  add(t, "X<Y?", 0, name);
  hp41_register_command(t, "GTO", labels[0], 0, name);
  hp41_register_command(t, "GTO", labels[1], 0, name);
  hp41_register_command(t, "LBL", labels[0], 0, name);
  add(t, "X<>Y", 0, name);
  add(t, "CLX", 0, name);
  add(t, "-26", 0, "number");
  add(t, "X<>Y", 0, name);
  add(t, "X>Y?", 0, name);
  hp41_register_command(t, "GTO", labels[2], 0, name);
  hp41_register_command(t, "LBL", labels[1], 0, name);
  add(t, "CLX", 0, name);
  add(t, "9999", 0, "number");
  hp41_register_command(t, "LBL", labels[2], 0, name);
  hp41_register_command(t, "STO", 38, 0, name);
  /* Keep the established HP-41 locations for the letter registers
     and I. Source indices 20–25 become R30–R35. */
  add(t, "CLX", 0, name);
  add(t, "20", 0, "number");
  add(t, "X<>Y", 0, name);
  hp41_restore_x(t, 38, 0, name);
  add(t, "X<Y?", 0, name);
  hp41_register_command(t, "GTO", labels[3], 0, name);
  add(t, "CLX", 0, name);
  add(t, "10", 0, "number");
  hp41_register_command(t, "ST+", 38, 0, name);
  hp41_register_command(t, "GTO", labels[5], 0, name);
  hp41_register_command(t, "LBL", labels[3], 0, name);
  add(t, "X<>Y", 0, name);
  add(t, "CLX", 0, name);
  add(t, "-20", 0, "number");
  add(t, "X<>Y", 0, name);
  add(t, "X<=Y?", 0, name);
  hp41_register_command(t, "GTO", labels[4], 0, name);
  hp41_register_command(t, "GTO", labels[5], 0, name);
  hp41_register_command(t, "LBL", labels[4], 0, name);
  add(t, "CLX", 0, name);
  add(t, "10", 0, "number");
  hp41_register_command(t, "ST-", 38, 0, name);
  hp41_register_command(t, "LBL", labels[5], 0, name);
  add(t, "X<>Y", 0, name);
  hp41_restore_x(t, 40, 0, name);
  add(t, "X<>Y", 0, name);
  hp41_restore_x(t, 39, 0, name);
  add(t, "RTN", 0, name);
}

static bool hp41_data_indirect(const char *name) {
  return !strcmp(name, "RCL(I)") || !strcmp(name, "STO(I)") || indirect_store_arithmetic(name);
}

/* The helper's checked selector can persist across R/S, but a cold
   keyboard entry must establish it before use. */
static bool hp41_initialized_index(const flow_step flow[], int count) {
  bool marked[NP_PROG_MAX_STEPS] = {0};
  int queue[NP_PROG_MAX_STEPS], end = 0;
  queue_flow(0, count, marked, queue, &end);
  for (int i = 0; i < count; i = flow[i].next) {
    if (!strncmp(flow[i].name, "LBL", 3) && flow[i].name[3] &&
        strchr("ABCDEabcde", flow[i].name[3]))
      queue_flow(i, count, marked, queue, &end);
  }
  for (int at = 0; at < end; at++) {
    int i = queue[at];
    if (!strcmp(flow[i].name, "STOI") || !strcmp(flow[i].name, "CLREG")) continue;
    if (hp41_data_indirect(flow[i].name) ||
        !flow_successors(flow, count, i, true, true, marked, queue, &end)) return false;
  }
  return true;
}

typedef struct {
  char names[NP_PROG_MAX_STEPS][MAX_NAME];
  char conditions[NP_PROG_MAX_STEPS][MAX_NAME];
} hp41_source_commands;

static int hp41_conditional_number_end(const flow_step flow[], const int labels[], int at, int count) {
  bool decimal = false;
  int end = at;
  for (; end < count && flow[end].next == end + 1 && labels[end + 1] < 0; end++) {
    const char *name = flow[end].name;
    if (name[1] || (!isdigit((unsigned char)name[0]) && strcmp(name, "."))) break;
    if (name[0] == '.') {
      if (decimal) return at;
      decimal = true;
    }
  }
  if (end < at + 2 || (end < count && number_entry_step(flow[end].name))) return at;
  return end;
}

static bool hp41_show_preserves_input(const char *name) {
  return printer_spacing(name) || !strcmp(name, "NOP") || display_mode(name) >= 0 ||
         dsp_digit(name) || !strcmp(name, "DEG") || !strcmp(name, "RAD") || !strcmp(name, "GRD") ||
         !strncmp(name, "STO", 3) || !strncmp(name, "SF", 2) || !strncmp(name, "CF", 2);
}

static void hp41_slot_exit(hp41_conversion *t, unsigned slot, const char *last) {
  if (strcmp(last, "RTN")) add(t, "RTN", 0, "slot end");
  char jump[16];
  snprintf(jump, sizeof jump, "GTO %02u", slot + 10);
  add(t, jump, 0, "slot restart");
}

/* Translate one parsed keystroke listing. Returns false only when memory fails. */
static bool translate(const np_program *p, const char *label, hp41_conversion *t) {
  hp41_source_commands *source = calloc(1, sizeof *source);
  if (!source) return false;
  char (*names)[MAX_NAME] = source->names;
  char (*conditions)[MAX_NAME] = source->conditions;
  int used[NP_PROG_MAX_STEPS], target[NP_PROG_MAX_STEPS], calls[NP_PROG_MAX_STEPS], owner[NP_PROG_MAX_STEPS];
  int label_at[NP_PROG_MAX_STEPS + 2], negated[NP_PROG_MAX_STEPS], guard_over[NP_PROG_MAX_STEPS];
  int skip2_over[NP_PROG_MAX_STEPS] = {0};
  bool taken[100] = {false};
  flow_step flow[NP_PROG_MAX_STEPS] = {0};
  int bank_map[DATA_REGISTERS];
  bank_plan banks = {0};
  int bank_routine = -1, index_routine = -1, index_labels[6];
  int counter_run[NP_PROG_MAX_STEPS], classic_decrement[NP_PROG_MAX_STEPS];
  int counter_negative[NP_PROG_MAX_STEPS];
  int number_arm[NP_PROG_MAX_STEPS], number_end[NP_PROG_MAX_STEPS];
  int digit_end[NP_PROG_MAX_STEPS] = {0};
  char skip_format[NP_PROG_MAX_STEPS][8] = {{0}};
  uint64_t entry_modes[NP_PROG_MAX_STEPS] = {0};
  bool have_entry_modes = false;
  for (int i = 0; i < NP_PROG_MAX_STEPS; i++)
    classic_decrement[i] = counter_run[i] = counter_negative[i] = number_arm[i] = number_end[i] = -1;
  command *source_choices = NULL;
  size_t source_size = 0;
  if (is_hp65(p->model) && !build_catalog(p->model, &source_choices, &source_size)) {
    free(source);
    return false;
  }
  for (int i = 0; i < NP_PROG_MAX_STEPS; i++)
    target[i] = calls[i] = owner[i] = negated[i] = guard_over[i] = -1;
  for (int s = 0; s <= NP_PROG_MAX_STEPS + 1; s++) label_at[s] = -1;
  char text[96];
  unsigned slot_mask = 1u << source_slot(&p->step[0]);
  for (int i = 1; i < p->count; i++) slot_mask |= 1u << source_slot(&p->step[i]);
  bool multiple_slots = is_hp95c(p->model) && (slot_mask & (slot_mask - 1));

  /* 1. Name every command. */
  for (int i = 0; i < p->count && i < NP_PROG_MAX_STEPS; i += used[i]) {
    char name[MAX_NAME] = "", label[72] = "";
    int take = 1;
    bool named = name_command(p, i, source_choices, source_size, name, label, &take);
    if (p->step[i].user || (!multiple_slots && p->step[i].program != p->step[0].program)) {
      refuse(t, name, i + 1, p->step[i].line, "the source USER-mode key assignment cannot be preserved");
      free(source_choices);
      free(source);
      return true;
    }
    used[i] = take;
    flow[i].next = i + take;
    snprintf(flow[i].name, sizeof flow[i].name, "%s", name);
    for (int k = i; k < i + take && k < NP_PROG_MAX_STEPS; k++) owner[k] = i;
    conditions[i][0] = 0;
    /* The HP-55 stores a conditional branch as its prefix on GTO: the test, then the jump. */
    const char *branch = named && is_hp55(p->model) && take == 2 ? strstr(label, " GTO ") : NULL;
    if (branch) {
      char condition[72] = "", jump[MAX_NAME] = "";
      snprintf(condition, sizeof condition, "%.*s", (int)(branch - label), label);
      if (canonical(condition, conditions[i]) && jump_name("55", &p->step[i + 1], branch + 1, jump))
        snprintf(name, MAX_NAME, "%s", jump);
      else
        conditions[i][0] = 0;
    }
    snprintf(names[i], MAX_NAME, "%s", named ? name : "");
    target[i] = named && name[3] == '@' ? atoi(name + 4) : -1;
    calls[i] = named && !strncmp(name, "GSB@", 4);
    if (!named)
      /* Unknown to the catalog: the displayed key codes are its name. */
      for (int k = 0; k < p->step[i].count && strlen(names[i]) + 4 < MAX_NAME; k++) {
        if (k) strcat(names[i], " ");
        strcat(names[i], p->step[i].code[k]);
      }
  }

  if (multiple_slots) {
    unsigned seen = 0, previous_slot = 4;
    for (int i = 0; i < p->count; i += used[i]) {
      unsigned slot = source_slot(&p->step[i]);
      if (slot != previous_slot && (seen & (1u << slot)))
        refuse(t, names[i], i + 1, p->step[i].line, "the source slot's steps are out of order");
      seen |= 1u << slot;
      previous_slot = slot;
      int next = i + used[i];
      if (next == p->count || slot != source_slot(&p->step[next])) {
        if (skips_instruction(names[i]) ||
            (!strcmp(names[i], "RTN") && i && skips_instruction(names[owner[i - 1]])))
          refuse(t, names[i], i + 1, p->step[i].line, "a conditional crosses the slot's implicit return");
      }
      if (strncmp(names[i], "JUMP", 4) || strlen(names[i]) != 6 ||
          names[i][4] < 'A' || names[i][4] > 'D' || !isdigit((unsigned char)names[i][5])) continue;
      for (int j = 0; j < p->count; j += used[j])
        if (source_slot(&p->step[j]) == (unsigned)(names[i][4] - 'A') &&
            !strncmp(names[j], "LBL", 3) && names[j][3] == names[i][5] && !names[j][4]) {
          target[i] = j + 1;
          break;
        }
      if (target[i] < 0)
        refuse(t, names[i], i + 1, p->step[i].line, "the destination slot has no such label");
    }
    for (unsigned slot = 0; slot < 4; slot++)
      if (slot_mask & (1u << slot)) taken[10 + slot] = true;
    caveat(t, "HP-95C slots A–D start at HP-41 labels 10–13. Use XEQ with USER off. "
              "Their numeric labels become 20–29, 30–39, 40–49 and 50–59, respectively.");
  }

  /* 1a. The HP-67 and 97 data-entry flag: a program that tests it (F? 3) cannot be run from the
     HP-41's keyboard the way its letter keys are run. The HP-67/97 flag is clear once a program
     has stopped, the HP-41's flag 22 stays set until another key is pressed, and clearing it in
     the program did not restore the HP-67 behaviour in the replay (HP-67 Ohms Law): refused. */
  if (is_hp6797(p->model))
    for (int i = 0; i < p->count; i += used[i])
      if (!strcmp(names[i], "F3?") || !strcmp(names[i], "SF3") || !strcmp(names[i], "CF3"))
        refuse(t, names[i], i + 1, p->step[i].line,
               "the HP-67/97 data-entry flag: the HP-41's flag 22 stays set after a program has stopped, so the next letter key cannot tell a new value from none");

  if (is_hp6797(p->model))
    for (unsigned flag = 0; flag < 3; flag++)
      if (!flag_initialized(flow, p->count, flag)) {
        caveat(t, "Match the source starting flags before running the listing.");
        break;
      }

  const statistic_registers *layout = statistics_for(p->model);
  register_use statistics = {0};
  for (int i = 0; i < p->count; i += used[i])
    inspect_registers(names[i], &p->step[i], used[i], &statistics);
  if (is_hp6797(p->model) && p->hp65_entry_hints)
    for (unsigned reg = 0; reg < 10; reg++)
      if (p->data_card_registers & (1u << reg)) {
        statistics.access[reg] |= 3;
        if ((int)reg >= t->registers) t->registers = (int)reg + 1;
      }
  statistics.statistics |= p->keyboard_statistics;
  bool topcat = is_hp6797(p->model);
  bool has_indirect = topcat && (statistics.indirect || statistics.selector_arithmetic);
  int indices[NP_PROG_MAX_STEPS], unresolved_step = 0;
  bool banked = topcat && statistics.swaps_banks;
  bool contiguous = topcat && statistics.indirect && hp41_initialized_index(flow, p->count);
  bool direct_index = false;
  if (banked && has_indirect && !contiguous &&
      resolve_bank_indices(flow, p->count, indices, true, &unresolved_step) == INDEX_RESOLVED) {
    for (int i = 0; i < p->count; i += used[i])
      if (indices[i] == -2) contiguous = true;
    direct_index = !contiguous && !statistics.statistics;
    if (statistics.statistics) contiguous = true;
  }
  if (contiguous && statistics.indirect_branch) {
    char resolved[NP_PROG_MAX_STEPS] = {0};
    if (resolve_literal_selectors(flow, p->count, resolved)) {
      for (int i = 0; i < p->count; i += used[i])
        if (resolved[i]) names[i][3] = resolved[i];
    }
  }
  for (int reg = 0; reg < DATA_REGISTERS; reg++) {
    bank_map[reg] = reg < 10 ? reg : reg < LETTER_REGISTERS ? 10 + reg :
                    reg < SECONDARY_REGISTERS ? 10 + reg :
                    (contiguous ? 10 : 20) + reg - SECONDARY_REGISTERS;
  }
  if (banked && p->count == 1)
    refuse(t, "P<>S", 1, p->step[0].line, "a complete listing is needed to identify the registers used");
  if (banked) {
    np_prog_report bank_report = {0};
    register_use bank_use = statistics;
    if (contiguous) bank_use.indirect = false;
    if (!plan_bank_states(p, flow, &bank_use, direct_index ? indices : NULL, &banks, &bank_report))
      refuse(t, "P<>S", 1, p->step[0].line,
             "set I to a known register number before each indirect use with a bank exchange");
    if (contiguous) {
      banks.swaps = true;
      banks.pairs = 0x3ff;
    }
    if (statistics.statistics && !contiguous) {
      static const int sums[] = {16, 11, 12, 13, 14, 15};
      for (int i = 0; i < STAT_SUMS; i++)
        bank_map[bank_register(layout->sum[i], banks.stats_bank)] = sums[i];
    }
    caveat(t, banks.swaps ? "The spare bank registers hold the other bank between runs." :
                           "Register banks are mapped from a primary-bank start. Use the program to exchange them.");
  }
  if (contiguous) {
    caveat(t, "Indexed Topcat registers use R00–R19 and R30–R35. The listing initializes I before using it.");
    if (statistics.statistics)
      caveat(t, "This program places the statistics block at R14.");
  }
  if (direct_index)
    for (int i = 0; i < p->count; i += used[i]) {
      int reg = indices[i];
      if (reg >= SECONDARY_REGISTERS) reg -= SECONDARY_REGISTERS;
      if (reg >= 0) statistics.access[reg] |= 3;
    }
  int scratch[4], scratch_count = 0;
  for (int reg = 0; reg < 20 && scratch_count < 4; reg++) {
    /* Dotted operands start at R20, and the statistics block is R11–R16. */
    if ((reg < 11 || reg > 16) && (reg >= 10 || !statistics.access[reg]))
      scratch[scratch_count++] = reg;
  }
  for (int i = 0; i < p->count; i += used[i]) {
    if (!statistics_register(p->model, names[i])) continue;
    if (!banked && statistics.statistics && (!layout || (statistics.indirect && !contiguous)))
      refuse(t, names[i], i + 1, p->step[i].line,
             "the source statistics register cannot be mapped to the HP-41 statistics block");
    if (!statistics.statistics)
      caveat(t, "The listing names a source statistics register. The HP-41 uses R11–R16 at the default ΣREG 11.");
  }

  /* Reserve source operands before allocating labels for rewrites. */
  bool defined[100] = {false};
  for (int i = 0; i < p->count; i += used[i]) {
    int local = hp41_local_label(names[i]);
    if (local < 0) continue;
    if (multiple_slots && local < 10)
      local += 20 + 10 * (int)source_slot(&p->step[i]);
    taken[local] = true;
    if (!strncmp(names[i], "LBL", 3)) defined[local] = true;
    if (local >= 10 && local <= 14)
      caveat(t, "Local letter labels A–E become numeric labels 10–14.");
    if (local >= 15 && local <= 19)
      caveat(t, "Local letter labels a–e become numeric labels 15–19.");
  }
  if (p->count && p->step[0].program >= 'A' && p->step[0].program <= 'D')
    taken[10 + p->step[0].program - 'A'] = true;

  if (banked) {
    bank_routine = fresh(taken);
    if (bank_routine < 0)
      refuse(t, "P<>S", 1, p->step[0].line, "no local label is free for the bank exchange routine");
  }

  if (contiguous) {
    index_routine = fresh(taken);
    for (unsigned i = 0; i < sizeof index_labels / sizeof index_labels[0]; i++) {
      index_labels[i] = fresh(taken);
      if (index_labels[i] < 0)
        refuse(t, "STO I", 1, p->step[0].line, "no label is free to validate the indirect register");
    }
  }

  /* An HP-65 GSB searches from the top. An HP-41 local XEQ searches
     from its current step, so give the first of any repeated labels a
     fixed destination for internal calls. Keep the original labels for
     keyboard entries, which can select the next occurrence. */
  if (is_hp65(p->model)) {
    int first[5] = {0};
    bool repeated[5] = {false};
    for (int i = 0; i < p->count; i += used[i]) {
      const char *name = names[i];
      if (strncmp(name, "LBL", 3) || name[3] < 'A' || name[3] > 'E' || name[4]) continue;
      int letter = name[3] - 'A';
      if (first[letter]) repeated[letter] = true;
      else first[letter] = i + 1;
    }
    for (int i = 0; i < p->count; i += used[i]) {
      const char *name = names[i];
      int local = hp41_local_label(name);
      /* A Classic label search that finds no matching label starts
         executing from the first step. The HP-41 reports NONEXISTENT. */
      if (!strncmp(name, "GTO", 3) && local >= 0 && !defined[local])
        target[i] = 1;
      if (strncmp(name, "GSB", 3) || name[3] < 'A' || name[3] > 'E' || name[4]) continue;
      int letter = name[3] - 'A';
      if (!repeated[letter]) continue;
      target[i] = first[letter];
      calls[i] = true;
    }
  }

  /* 2. A branch by step number needs a label at that step. */
  for (int i = 0; i < p->count; i += used[i]) {
    if (target[i] <= 0 || target[i] > p->count) continue;
    int at = target[i];
    if (owner[at - 1] != at - 1) {
      refuse(t, names[i], i + 1, p->step[i].line, "its destination is inside a command of two steps");
      continue;
    }
    if (number_part(names[at - 1]) && at > 1 && owner[at - 2] == at - 2 && number_part(names[at - 2])) {
      refuse(t, names[i], i + 1, p->step[i].line, "its destination is inside a number");
      continue;
    }
    if (label_at[at] == -1) {
      label_at[at] = fresh(taken);
      if (label_at[at] < 0) {
        refuse(t, names[i], i + 1, p->step[i].line, "no local label is free for its destination (00–99)");
        continue;
      }
    }
  }

  /* The HP-65 skips two stored words. The HP-41 skips one instruction,
     so give each outcome of the test a transfer to its original destination. */
  for (int i = 0; i < p->count; i += used[i]) {
    const char *name = names[i];
    if (!strstr(name, ":SKIP2")) continue;
    int next = i + used[i], past = next + 2;
    bool clear_test = !strncmp(name, "FC?", 3);
    if (past >= p->count || owner[past] != past) {
      refuse(t, name, i + 1, p->step[i].line, "the skip lands outside the listing or inside a grouped instruction");
      continue;
    }
    if (!strcmp(name, "DSZ:SKIP2")) {
      int before = i ? owner[i - 1] : -1;
      int earlier = before > 0 ? owner[before - 1] : -1;
      bool enabled = before >= 0 && (enables_lift(names[before]) || !strcmp(names[before], "X<>Y")) &&
                     (earlier < 0 || !skips_instruction(names[earlier])) && label_at[i + 1] < 0;
      if ((before >= 0 && skips_instruction(names[before])) ||
          (number_entry_step(names[owner[past - 1]]) && number_entry_step(names[past]))) {
        refuse(t, name, i + 1, p->step[i].line, "the counter would split a conditional or number entry");
      } else if (!enabled && !(print_lift_is_dead(flow, p->count, next) &&
                               print_lift_is_dead(flow, p->count, past))) {
        refuse(t, name, i + 1, p->step[i].line, "the counter would enable stack lift on an unknown path");
      } else {
        if (label_at[past + 1] < 0) label_at[past + 1] = fresh(taken);
        counter_negative[i] = fresh(taken);
        classic_decrement[i] = fresh(taken);
        counter_run[i] = fresh(taken);
        if (label_at[past + 1] < 0 || counter_negative[i] < 0 ||
            classic_decrement[i] < 0 || counter_run[i] < 0)
          refuse(t, name, i + 1, p->step[i].line, "no local label is free for the two-word counter skip");
      }
      continue;
    }
    int destinations[] = {past, next};
    for (int j = 0; j < (clear_test ? 1 : 2); j++) {
      int at = destinations[j];
      if (number_entry_step(names[owner[at - 1]]) && number_entry_step(names[at])) {
        refuse(t, name, i + 1, p->step[i].line, "a destination is inside a number entry");
        break;
      }
      if (label_at[at + 1] < 0) label_at[at + 1] = fresh(taken);
      if (label_at[at + 1] < 0) {
        refuse(t, name, i + 1, p->step[i].line, "no local label is free for the two-word skip");
        break;
      }
    }
    skip2_over[i] = past + 1;
  }

  /* 2b. X>=Y? and X>=0? do not exist on the HP-41. The opposite test and a jump over the
     instruction the test guards do the same: x<y jumps past it, x>=y skips the jump. It costs
     a label and two lines. */
  for (int i = 0; i < p->count; i += used[i]) {
    const char *test = conditions[i][0] ? conditions[i] : names[i];
    if (strcmp(test, "X>=Y?") && strcmp(test, "X>=0?")) continue;
    if (!conditions[i][0] && i + used[i] >= p->count) continue;      /* nothing follows to guard */
    negated[i] = fresh(taken);
    if (negated[i] < 0)
      refuse(t, test, i + 1, p->step[i].line, "the HP-41 has no such test, and no local label is free for its two-line rewrite");
    else
      caveat(t, "X>=Y?/X>=0? rewritten as the opposite test and a jump over the next instruction");
  }
  for (int i = 0; i < p->count; i += used[i]) {
    int before = i ? owner[i - 1] : -1;
    if (label_at[i + 1] < 0 || before < 0 || !skips_instruction(names[before]) ||
        negated[before] >= 0 || skip2_over[before]) continue;
    int after = i + used[i] + 1;
    if (label_at[after] < 0) label_at[after] = fresh(taken);
    if (label_at[after] < 0)
      refuse(t, names[i], i + 1, p->step[i].line, "no local label is free to preserve the conditional skip");
    else
      guard_over[i] = label_at[after];
  }

  for (int i = 0; i < p->count; i += used[i]) {
    const char *name = names[i];
    int next = i + used[i];
    if (hp41_counter(p->model, name)) {
      int past = next < p->count ? next + used[next] : next;
      if (next >= p->count || used[next] != 1 || skips_instruction(names[next]) ||
          (number_entry_step(names[next]) && number_entry_step(names[past < p->count ? past : next]))) {
        refuse(t, name, i + 1, p->step[i].line, "the counter skips into a grouped command or number");
        continue;
      }
      if (label_at[next + 1] < 0) label_at[next + 1] = fresh(taken);
      if (label_at[past + 1] < 0) label_at[past + 1] = fresh(taken);
      counter_run[i] = fresh(taken);
      counter_negative[i] = fresh(taken);
      if (label_at[next + 1] < 0 || label_at[past + 1] < 0 || counter_run[i] < 0 ||
          counter_negative[i] < 0)
        refuse(t, name, i + 1, p->step[i].line, "no local label is free for the counter skip");
      if (i && skips_instruction(names[owner[i - 1]]))
        refuse(t, name, i + 1, p->step[i].line, "another conditional guards this expanded counter");
    }
    if (!strchr(name, '?') || skip2_over[i] || negated[i] >= 0 || conditions[i][0] ||
        next >= p->count || (i && skips_instruction(names[owner[i - 1]]))) continue;
    if (used[next] == 1) {
      int end = hp41_conditional_number_end(flow, label_at, next, p->count);
      if (end == next) continue;
      digit_end[i] = end;
    } else if (topcat && used[next] == 2 && display_mode(names[next]) >= 0 &&
               isdigit((unsigned char)names[next][3]) && !names[next][4] &&
               label_at[next + 1] < 0) {
      if (!have_entry_modes) have_entry_modes = topcat_display_states(p, entry_modes, true, NULL);
      char dsp[] = {'D', 'S', 'P', names[next][3], 0};
      if (!have_entry_modes || !topcat_display_operand(dsp, entry_modes[i], skip_format[i])) continue;
    } else {
      continue;
    }
    number_arm[i] = fresh(taken);
    number_end[i] = fresh(taken);
    if (number_arm[i] < 0 || number_end[i] < 0)
      refuse(t, name, i + 1, p->step[i].line, "no local label is free for the conditional number entry");
  }

  for (int i = 0; i < p->count; i += used[i]) {
    int prior = i ? owner[i - 1] : -1;
    const char *name = names[i];
    bool expands = !strcmp(name, "NOP") || printer_spacing(name) ||
                   ((shows_x(name) || shows_stack(name)) &&
                     !np_module_xrom_named(t->app, 29, shows_stack(name) ? 19 : 20,
                                           shows_stack(name) ? "PRSTK" : "PRX")) ||
                   (banked && (!strcmp(name, "CLREG") || !strcmp(name, "STDDEV"))) ||
                   (contiguous && (!strcmp(name, "STOI") ||
                     (hp41_data_indirect(name) && strncmp(name, "RCL", 3)) || bank_statistics(name)));
    if (!expands || prior < 0 || !skips_instruction(names[prior]) || skip2_over[prior] ||
        negated[prior] >= 0 || counter_run[prior] >= 0 || guard_over[i] >= 0)
      continue;
    int past = i + used[i] + 1;
    if (label_at[i + 1] < 0) label_at[i + 1] = fresh(taken);
    if (label_at[past] < 0) label_at[past] = fresh(taken);
    if (label_at[i + 1] < 0 || label_at[past] < 0)
      refuse(t, name, i + 1, p->step[i].line, "no local label is free to skip the expanded command");
    else guard_over[i] = label_at[past];
  }

  /* A false source test skips one stored step. An HP-41 test skips one
     HP-41 instruction, including an entire digit run. */
  bool guarded_exit = false;
  for (int i = 0; i < p->count; i += used[i]) {
    if (conditions[i][0] && (target[i] == 0 || target[i] > p->count))
      guarded_exit = true;
    if (!strchr(names[i], '?') || conditions[i][0] || skip2_over[i] || number_arm[i] >= 0) continue;
    int next = i + used[i];
    if (next < p->count && (target[next] == 0 || target[next] > p->count))
      guarded_exit = true;
    if (next == p->count || used[next] > 1 ||
        ((!strcmp(names[next], "NOP") || printer_spacing(names[next])) && guard_over[next] < 0) ||
        negated[next] >= 0 ||
        (number_part(names[next]) && next + 1 < p->count &&
         (number_part(names[next + 1]) || !strcmp(names[next + 1], "CHS"))))
      refuse(t, names[i], i + 1, p->step[i].line,
             "the HP-41 conditional would skip a different instruction");
  }

  /* 3. Write the HP-41 listing. */
  snprintf(text, sizeof text, "LBL \"%s\"", label);
  add(t, text, 0, "label");
  /* A guarded GTO 00 must be one skippable instruction. Put its STOP
     and restart outside the source steps, jumping over them on entry. */
  int exit_label = -1;
  if (guarded_exit) {
    exit_label = fresh(taken);
    int entry = fresh(taken);
    if (entry < 0) {
      refuse(t, "GTO", 1, p->step[0].line, "two local labels are needed for a conditional exit");
    } else {
      snprintf(text, sizeof text, "GTO %02d", entry);
      add(t, text, 0, "entry");
      snprintf(text, sizeof text, "LBL %02d", exit_label);
      add(t, text, 0, "exit");
      add(t, "STOP", 0, "exit");
      snprintf(text, sizeof text, "GTO \"%s\"", label);
      add(t, text, 0, "exit");
      snprintf(text, sizeof text, "LBL %02d", entry);
      add(t, text, 0, "entry");
    }
  }
  /* An HP-95C program is its letter: "GTO A" and the A key both go to its top, so its letter is
     its first local label (10 for A; a listing cannot label it itself). */
  if (!multiple_slots && p->count && p->step[0].program >= 'A' && p->step[0].program <= 'D') {
    snprintf(text, sizeof text, "LBL 1%d", p->step[0].program - 'A');
    add(t, text, 0, "label");
  }
  number n;
  memset(&n, 0, sizeof n);
  uint64_t display_states[NP_PROG_MAX_STEPS] = {0};
  bool have_display_states = false;
  int pending = -1, guard = -1;       /* the label closing a rewritten test's jump, and the command it guards */
  for (int i = 0; !t->failed && i < p->count; i += used[i]) {
    t->first = i + 1;
    int line = p->step[i].line;
    const char *name = names[i];
    unsigned slot = source_slot(&p->step[i]);
    if (multiple_slots && (!i || slot != source_slot(&p->step[i - 1]))) {
      flush(t, &n);
      if (pending >= 0) {
        snprintf(text, sizeof text, "LBL %02d", pending);
        add(t, text, line, "rewrite");
        pending = -1;
      }
      if (i) hp41_slot_exit(t, source_slot(&p->step[i - 1]), names[owner[i - 1]]);
      snprintf(text, sizeof text, "LBL %02u", 10 + slot);
      add(t, text, line, "slot entry");
    }
    /* A rewritten test's label goes after the instruction the test guards: once a guarded number
       is complete (here), or after a guarded command is written (below). */
    int closing = pending >= 0 && i != guard ? pending : -1;
    if (label_at[i + 1] >= 0) {             /* a branch destination: before whatever the step is */
      flush(t, &n);
      if (guard_over[i] >= 0) {
        snprintf(text, sizeof text, "GTO %02d", label_at[i + 1]);
        add(t, text, line, names[i]);
        snprintf(text, sizeof text, "GTO %02d", guard_over[i]);
        add(t, text, line, names[i]);
      }
      snprintf(text, sizeof text, "LBL %02d", label_at[i + 1]);
      add(t, text, line, names[i]);
      caveat(t, "branches by step number given local labels");
    }
    if (number_part(name) || (!strcmp(name, "CHS") && n.active)) {
      number_step(t, &n, p->model, name, line);
      continue;
    }
    if (printer_spacing(name) && pending < 0 && guard_over[i] < 0) continue;
    flush(t, &n);
    if (closing >= 0) {
      snprintf(text, sizeof text, "LBL %02d", closing);
      add(t, text, line, "rewrite");
      pending = -1;
    }
    do {
      if (number_arm[i] >= 0) {
        int first = i + used[i];
        int end = digit_end[i] ? digit_end[i] : first + used[first];
        const char *test = hp41_spelling(name, text);
        if (!test) {
          refuse(t, name, i + 1, line, "the HP-41 has no equivalent test");
          break;
        }
        add(t, test, line, name);
        hp41_register_command(t, "GTO", number_arm[i], line, name);
        if (skip_format[i][0]) {
          add(t, hp41_spelling(skip_format[i], text), line, name);
        } else {
          for (int digit = first + 1; digit < end; digit++) number_step(t, &n, p->model, names[digit], line);
          flush(t, &n);
        }
        hp41_register_command(t, "GTO", number_end[i], line, name);
        hp41_register_command(t, "LBL", number_arm[i], line, name);
        if (skip_format[i][0]) {
          add(t, hp41_spelling(names[first], text), line, name);
        } else {
          for (int digit = first; digit < end; digit++) number_step(t, &n, p->model, names[digit], line);
          flush(t, &n);
        }
        hp41_register_command(t, "LBL", number_end[i], line, name);
        i = skip_format[i][0] ? first : end - 1;
        break;
      }
      if (classic_decrement[i] >= 0) {
        int past = i + used[i] + 2;
        hp41_classic_dsz(t, label_at[past + 1], counter_negative[i], classic_decrement[i],
                        counter_run[i], line);
        break;
      }
      if (counter_run[i] >= 0) {
        int next = i + used[i];
        hp41_counter_step(t, p->model, name, label_at[next + 1], label_at[next + used[next] + 1],
                          counter_negative[i], counter_run[i], index_routine, line);
        break;
      }
      if (bank_routine >= 0 && !strcmp(name, "P<>S")) {
        hp41_register_command(t, "XEQ", bank_routine, line, name);
        break;
      }
      if (topcat || is_hp95c(p->model) || !strcmp(p->model, "34c") ||
          !strcmp(p->model, "11c") || !strncmp(p->model, "15c", 3)) {
        size_t prefix;
        int indexed = direct_index ? indices[i] : -1;
        int reg = bank_operand(name, indexed, &prefix);
        if ((indexed >= 0 || !indirect_store_arithmetic(name)) &&
            (reg == INDEX_REGISTER || ((banked || contiguous) && reg >= 0))) {
          int mapped = topcat ? bank_map[bank_register(reg, banked && !banks.swaps ?
                                                      banks.state[i] : PRIMARY_BANK)] : 35;
          char operation[5];
          snprintf(operation, sizeof operation, "%.*s", (int)prefix, name);
          if (prefix == 4 && !strncmp(name, "STO", 3)) {
            operation[2] = name[3];
            operation[3] = 0;
          }
          hp41_register_command(t, operation, mapped, line, name);
          if (index_routine >= 0 && !strcmp(name, "STOI"))
            hp41_register_command(t, "XEQ", index_routine, line, name);
          if (reg == INDEX_REGISTER && !contiguous)
            caveat(t, "Use R35 for the source I register.");
          break;
        }
      }
      if (contiguous && (!strcmp(name, "STO(I)") || !strcmp(name, "RCL(I)") ||
                         indirect_store_arithmetic(name))) {
        if (indirect_store_arithmetic(name))
          snprintf(text, sizeof text, "ST%c IND 38", name[3]);
        else
          snprintf(text, sizeof text, "%.3s IND 38", name);
        add(t, text, line, name);
        if (strncmp(name, "RCL", 3)) hp41_register_command(t, "XEQ", index_routine, line, name);
        break;
      }
      if (banked && !strcmp(name, "STDDEV")) {
        hp41_banked_sdev(t, contiguous ? 14 : 11, contiguous, taken, line);
        break;
      }
      if (banked && !strcmp(name, "CLREG")) {
        unsigned bank = banks.swaps ? PRIMARY_BANK : banks.state[i];
        uint64_t mask = bank_clear_registers(bank);
        hp41_register_command(t, "STO", 36, line, name);
        add(t, "CLX", line, name);
        for (int reg = 0; reg < DATA_REGISTERS; reg++)
          if (mask & (UINT64_C(1) << reg))
            hp41_register_command(t, "STO", bank_map[reg], line, name);
        if (index_routine >= 0) hp41_register_command(t, "XEQ", index_routine, line, name);
        hp41_restore_x(t, 36, line, name);
        break;
      }
      if (skip2_over[i]) {
        char predicate[MAX_NAME];
        snprintf(predicate, sizeof predicate, "%.*s", (int)strcspn(name, ":"), name);
        bool clear_test = !strncmp(predicate, "FC?", 3);
        if (clear_test || !strncmp(predicate, "FS?", 3))
          snprintf(predicate, sizeof predicate, "F?%c", name[3]);
        const char *test = hp41_spelling(predicate, text);
        if (!test) {
          refuse(t, name, i + 1, line, "the HP-41 has no equivalent predicate");
          break;
        }
        add(t, test, line, name);
        if (!clear_test) {
          snprintf(text, sizeof text, "GTO %02d", label_at[i + used[i] + 1]);
          add(t, text, line, name);
        }
        snprintf(text, sizeof text, "GTO %02d", label_at[skip2_over[i]]);
        add(t, text, line, name);
        break;
      }
      if (conditions[i][0]) {
        const char *test = hp41_spelling(conditions[i], text);
        if (!test) { refuse(t, conditions[i], i + 1, line, "the HP-41 has no such test"); break; }
        if (negated[i] >= 0) {              /* the HP-55's conditional branch: the jump is the guarded instruction */
          snprintf(text, sizeof text, "X<%c?", conditions[i][3]);
          add(t, text, line, conditions[i]);
          snprintf(text, sizeof text, "GTO %02d", negated[i]);
          add(t, text, line, conditions[i]);
          pending = negated[i];
          guard = i;
        } else
          add(t, test, line, conditions[i]);
      } else if (negated[i] >= 0) {         /* X>=Y? or X>=0?: the opposite test, a jump over the next instruction */
        snprintf(text, sizeof text, "X<%c?", name[3]);
        add(t, text, line, name);
        snprintf(text, sizeof text, "GTO %02d", negated[i]);
        add(t, text, line, name);
        pending = negated[i];
        guard = i + used[i];
        break;
      }
      if (target[i] >= 0) {
        if (target[i] == 0 || target[i] > p->count) {
          /* GTO 00 (or past the end) stops at the top, and the next R/S starts there. On the
             HP-41 that is R/S (which stops) followed by GTO to the program's own label (which
             the next R/S executes, then runs on from the top). RTN alone returns from a program
             started by XEQ and leaves the pointer after itself; GTO alone never stops (replay). */
          if (calls[i]) refuse(t, name, i + 1, line, "a subroutine call to the top or past the program's end");
          else if (exit_label >= 0) {
            snprintf(text, sizeof text, "GTO %02d", exit_label);
            add(t, text, line, name);
          } else {
            add(t, "STOP", line, name);
            snprintf(text, sizeof text, "GTO \"%s\"", label);
            add(t, text, line, name);
            caveat(t, "GTO to the top (or past the end) kept as R/S, then GTO to the program's label");
          }
        } else if (label_at[target[i]] >= 0) {
          snprintf(text, sizeof text, "%s %02d", calls[i] ? "XEQ" : "GTO", label_at[target[i]]);
          add(t, text, line, name);
        }
        break;
      }
      const char *spelling;
      int local = hp41_local_label(name);
      char format[8];
      bool topcat_format = is_hp6797(p->model) &&
                           (dsp_digit(name) || (display_mode(name) >= 0 && !name[3]));
      if (topcat_format) {
        if (!have_display_states) have_display_states = topcat_display_states(p, display_states, false, NULL);
        if (!have_display_states || !topcat_display_operand(name, display_states[i], format)) {
          refuse(t, name, i + 1, line, "the display setting differs across paths to this step");
          break;
        }
      }
      if (shows_x(name) || shows_stack(name)) {
        int previous = i ? owner[i - 1] : -1;
        int before = previous > 0 ? owner[previous - 1] : -1;
        bool skipped = before >= 0 && skips_instruction(names[before]);
        bool guarded = previous >= 0 && skips_instruction(names[previous]) &&
                       !skip2_over[previous] && pending < 0 && guard_over[i] < 0;
        bool can_enter = label_at[i + 1] >= 0 || statistics.indirect_branch;
        const char *prior = previous >= 0 && !skipped && !can_enter ? names[previous] : "";
        if (topcat && (!strncmp(prior, "STO", 3) || strchr(prior, '?') ||
                       hp41_counter(p->model, prior))) prior = "P<>S";
        int following = i + used[i];
        while (following < p->count && hp41_show_preserves_input(names[following]))
          following += used[following];
        bool lift_dead = (following < p->count && overwrites_lift(names[following])) ||
                         (topcat && print_lift_is_dead(flow, p->count, i + used[i]));
        hp41_show(t, name, line, prior, lift_dead, guarded);
        break;
      } else if (printer_spacing(name)) {
        spelling = "";
      } else if (topcat_format || display_alias(p->model, "41cx", name, format)) {
        spelling = hp41_spelling(format, text);
      } else if (multiple_slots && local >= 0 && local < 10) {
        snprintf(text, sizeof text, "%.3s %02u", !strncmp(name, "GSB", 3) ? "XEQ" : name,
                 20 + 10 * slot + (unsigned)local);
        spelling = text;
      } else
        spelling = hp41_spelling(name, text);
      if (!spelling) {
        refuse(t, name, i + 1, line, strchr(name, ' ') ? "the catalog does not name these key codes" : "the HP-41 has no such command");
        break;
      }
      if (*spelling) {
        bool mean_or_s = !strcmp(name, "MEAN") || !strcmp(name, "STDDEV");
        statistic_stack effect = statistic_effect(p->model, name);
        bool pushes = mean_or_s && effect.results && !effect.saves_x;
        size_t prefix;
        int sum = statistics.statistics && !banked && !contiguous ? hp41_mapped_sum(layout, name, &prefix) : -1;
        if (pushes && scratch_count < 4) {
          refuse(t, name, i + 1, line, "four free registers are needed to preserve the statistics stack and LAST X");
          break;
        }
        if (pushes && i > 0 && skips_instruction(names[owner[i - 1]]) && pending < 0) {
          refuse(t, name, i + 1, line, "preserving the statistics stack expands the instruction after a conditional skip");
          break;
        }
        if (contiguous && bank_statistics(name)) {
          add(t, "SIGMAREG 14", line, name);
          caveat(t, "Use R14–R19 for this listing's statistics.");
        }
        if (pushes)
          hp41_statistic_push(t, effect, scratch, spelling, name, line);
        else if (sum >= 0 && !strncmp(spelling, "STO", 3))
          hp41_register_command(t, "STO", sum, line, name);
        else if (sum >= 0 && !strncmp(spelling, "RCL", 3))
          hp41_register_command(t, "RCL", sum, line, name);
        else if (sum >= 0 && prefix == 4 && !strncmp(spelling, "ST", 2)) {
          char op[] = {'S', 'T', name[3], 0};
          hp41_register_command(t, op, sum, line, name);
        } else if (sum >= 0) {
          refuse(t, name, i + 1, line, "the HP-41 cannot address the translated statistics register with this command");
          break;
        } else
          add(t, spelling, line, name);
        if (!strcmp(name, "FACT") && (!strcmp(p->model, "11c") || !strcmp(p->model, "15c")))
          caveat(t, "the factorial of a fraction: the 11C and 15C compute it, the HP-41's takes whole numbers only");
        if (register_of(name, text) && *text == '.') caveat(t, "Dotted registers .0–.9 become R20–R29.");
        if (strlen(name) == 4 && (!strncmp(name, "STO", 3) || !strncmp(name, "RCL", 3)) && name[3] >= 'A' && name[3] <= 'E')
          caveat(t, "HP-67/97 storage registers A–E become R30–R34.");
      }
    } while (false);
    if (pending >= 0 && i == guard) {       /* the guarded instruction is written */
      snprintf(text, sizeof text, "LBL %02d", pending);
      add(t, text, line, "rewrite");
      pending = -1;
    }
  }
  flush(t, &n);
  if (label_at[p->count + 1] >= 0) {
    snprintf(text, sizeof text, "LBL %02d", label_at[p->count + 1]);
    add(t, text, 0, "exit");
  }
  if (pending >= 0) {
    snprintf(text, sizeof text, "LBL %02d", pending);
    add(t, text, p->count ? p->step[p->count - 1].line : 0, "rewrite");
  }
  if (multiple_slots && p->count)
    hp41_slot_exit(t, source_slot(&p->step[p->count - 1]), names[owner[p->count - 1]]);
  if (bank_routine >= 0 || index_routine >= 0) add(t, "RTN", 0, "helper routines");
  if (bank_routine >= 0) {
    hp41_register_command(t, "LBL", bank_routine, 0, "P<>S");
    if (banks.swaps && banks.pairs) {
      hp41_bank_swap(t, banks.pairs, bank_map, 0);
    } else {
      /* The exchange commits number entry and enables stack lift. */
      add(t, "X<>Y", 0, "P<>S");
      add(t, "X<>Y", 0, "P<>S");
    }
    add(t, "RTN", 0, "bank routine");
  }
  if (index_routine >= 0) {
    hp41_register_command(t, "LBL", index_routine, 0, "indirect register");
    hp41_checked_index(t, index_labels);
  }
  free(source_choices);
  free(source);
  emit(t, 0xc0);
  emit(t, 0);
  emit(t, 0x0d);
  return true;
}

size_t np_program_translate_hp41(const np_program *program, np_app *app, const char *label,
                                uint8_t bytes[NP_HP41_BRIDGE_BYTES], int *registers,
                                char caveats[NP_HP41_CAVEATS], np_prog_report *report) {
  if (!np_program_check_translation(program, "41cx", report)) return 0;
  hp41_conversion conversion = {.app = app, .bytes = bytes, .caveats = caveats};
  caveats[0] = 0;
  if (!translate(program, label, &conversion) || conversion.failed) {
    report->first_bad_step = conversion.first - 1;
    snprintf(report->message, sizeof report->message, "%s",
             conversion.why[0] ? conversion.why : "Could not open the source command catalog.");
    if (is_hp65(program->model) && app && app->kml && !strcmp(app->kml->model, "41cx")) {
      np_program *middle = malloc(sizeof *middle);
      if (!middle) return 0;
      unsigned initial_flags;
      bool ready = classic_intermediate(program, middle, true, &initial_flags);
      if (ready) {
        conversion = (hp41_conversion){.app = app, .bytes = bytes, .caveats = caveats};
        caveats[0] = 0;
        ready = translate(middle, label, &conversion) && !conversion.failed;
      }
      free(middle);
      if (ready) {
        *registers = conversion.registers;
        report->first_bad_step = -1;
        report->message[0] = 0;
        report->staged = true;
        if (program->hp65_entry_hints & NP_HP65_RADIAN_HMS)
          caveat(&conversion, "Set RAD before running the card.");
        return conversion.count;
      }
    }
    return 0;
  }
  *registers = conversion.registers;
  return conversion.count;
}
