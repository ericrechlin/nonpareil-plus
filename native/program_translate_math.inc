/* SPDX-License-Identifier: GPL-2.0-or-later */

/* The keyboard can still inspect the entire stack at a stop or return.
   Keep it live at those boundaries, as well as at calls, jumps and
   instructions whose effects have not been established. */
static unsigned math_live_before(const char *name, unsigned after) {
  unsigned upper = after & (HP65_Y | HP65_Z | HP65_T);
  unsigned last = after & HP65_LAST_X;
  if (strlen(name) == 1 && strchr("+-*/", name[0]))
    return HP65_X | HP65_Y | ((upper << 1) & HP65_STACK) | (upper & HP65_T);
  if (!strcmp(name, "Y^X")) return HP65_X | HP65_Y | ((upper << 1) & HP65_STACK) | (upper & HP65_T);
  if (!strcmp(name, "X<>Y") || !strcmp(name, "ENTER") || !strcmp(name, "CLX") ||
      !strcmp(name, "RUP") || !strcmp(name, "RDOWN") || !strcmp(name, "LASTX"))
    return hp65_stack_before(name, after);
  if (!strncmp(name, "STO", 3)) return after | HP65_X;
  if (number_entry_step(name)) return after | (upper >> 1) | HP65_X;
  if (!strncmp(name, "RCL", 3) || !strcmp(name, "PI"))
    return after | (upper >> 1);
  if (name[0] == 'X' && strchr(name, '?')) return after | HP65_X | HP65_Y;
  if (!strncmp(name, "LBL", 3) || !strncmp(name, "DSP", 3) || display_mode(name) >= 0 ||
      !strcmp(name, "NOP") || !strcmp(name, "CHS")) return after;
  if (!strcmp(name, "INT") || !strcmp(name, "FRAC") || !strcmp(name, "X^2") ||
      !strcmp(name, "ABS") || !strcmp(name, "SQRT") || !strcmp(name, "RND"))
    return HP65_X | upper | last;
  return HP65_LIVE_ALL;
}

static void math_liveness(const np_program *program, const flow_step flow[], unsigned after[]) {
  unsigned before[NP_PROG_MAX_STEPS] = {0};
  for (int i = program->count - 1; i >= 0; i--) {
    int next = flow[i].next;
    if (!next) continue;
    bool end = next == program->count ||
               (is_hp95c(program->model) && source_slot(&program->step[i]) != source_slot(&program->step[next]));
    after[i] = end ? HP65_LIVE_ALL : before[next];
    if (!end && skips_instruction(flow[i].name)) {
      int skip = strstr(flow[i].name, ":SKIP2") ? next + 2 : next + 1;
      after[i] |= skip < program->count && flow[skip].next ? before[skip] : HP65_LIVE_ALL;
    }
    before[i] = math_live_before(flow[i].name, after[i]);
  }
}

static bool append_commands(command_sequence *sequence, const command *choices, size_t count,
                            const char *const commands[], size_t length) {
  for (size_t i = 0; i < length; i++)
    if (!append_named(sequence, choices, count, commands[i])) return false;
  return true;
}

static bool finish_math(command_sequence *sequence, const command *choices, size_t count,
                        int old_x, int result) {
  if (old_x < 0) return true;
  /* FRAC records its input in LAST X. Its output is discarded. */
  return result >= 0 &&
         add_register_command(sequence, choices, count, "STO", result) &&
         restore_value(sequence, choices, count, old_x) &&
         append_named(sequence, choices, count, "FRAC") &&
         restore_value(sequence, choices, count, result);
}

static bool plan_hours_sum(const command *choices, size_t count, uint64_t used, int limit,
                           unsigned live, command_sequence *sequence) {
  static const char *const conversions[] = {"H<-H.MS", "X<>Y", "H<-H.MS", "+", "H->H.MS"};
  bool saves_last_x = (live & HP65_LAST_X) != 0;
  int x = saves_last_x ? statistic_scratch(choices, count, limit, &used) : -1;
  int result = saves_last_x ? statistic_scratch(choices, count, limit, &used) : -1;
  return (!saves_last_x || (x >= 0 && add_register_command(sequence, choices, count, "STO", x))) &&
         append_commands(sequence, choices, count, conversions, sizeof conversions / sizeof conversions[0]) &&
         finish_math(sequence, choices, count, x, result);
}

typedef enum { MATH_PERCENT, MATH_PERCENT_CHANGE, MATH_PERCENT_TOTAL } percentage_op;

typedef struct {
  int where[7], target[7];
  unsigned count;
} math_jumps;

typedef struct {
  char names[4][4];
  int positions[4];
  unsigned destinations[7];
  math_jumps jumps;
} math_branches;

static bool start_math_branches(math_branches *branches, unsigned size, const command *choices,
                                size_t count, slot_plan *labels) {
  if (command_width(choices, count, "GTO@1")) return true;
  for (unsigned i = 0; i < size; i++)
    if (!allocate_label(labels, choices, count, '0', false, branches->names[i])) return false;
  return true;
}

static bool append_math_jump(command_sequence *body, const command *choices, size_t count,
                             math_branches *branches, unsigned destination) {
  if (branches->names[destination][0])
    return append_transfer(body, choices, count, "GTO", branches->names[destination]);
  unsigned i = branches->jumps.count;
  if (i == sizeof branches->destinations / sizeof branches->destinations[0]) return false;
  branches->jumps.where[i] = body->count;
  branches->destinations[i] = destination;
  branches->jumps.count++;
  return add_sequence(body, command_width(choices, count, "GTO@1"));
}

static bool mark_math_destination(command_sequence *body, const command *choices, size_t count,
                                  math_branches *branches, unsigned destination) {
  branches->positions[destination] = body->count;
  return !branches->names[destination][0] ||
         append_transfer(body, choices, count, "LBL", branches->names[destination]);
}

static const command *one_word_padding(const command *choices, size_t count, slot_plan *spare) {
  char operand[4], name[MAX_NAME];
  if (!allocate_label(spare, choices, count, '0', false, operand)) return NULL;
  snprintf(name, sizeof name, "LBL%s", operand);
  const command *entry = command_width(choices, count, name);
  return entry && entry->count == 1 ? entry : NULL;
}

/* The HP-55 stores a separate condition word immediately before GTO. */
static const command hp55_le = {.name = "X<=Y?", .count = 1, .steps = {{.number = -1, .count = 1, .code = {"31"}}}};
static const command hp55_eq = {.name = "X=Y?", .count = 1, .steps = {{.number = -1, .count = 1, .code = {"32"}}}};

/* Test the sign with either CHS and the opposite strict comparison, or
   a two-register comparison against zero. Restore Y and preserve LAST X
   before either path resumes the source listing. */
static bool plan_sign_test(const command *choices, size_t count, const char *name,
                           uint64_t occupied, int limit, bool to55, slot_plan *spare, char skip_label[4],
                           int skip, math_jumps *jumps, command_sequence *body) {
  enum { TAKEN, DONE, PAST };
  bool positive = !strcmp(name, "X>0?");
  const command *test = command_width(choices, count, positive ? "X<0?" : "X>0?");
  bool negate = test != NULL;
  bool inverse = false, swap = false, skip2 = false;
  int y = -1;
  if (!test) {
    test = to55 ? &hp55_le : command_width(choices, count, "X<=Y?");
    inverse = true;
    swap = !positive;
    if (!test) {
      test = command_width(choices, count, "X>Y?:SKIP2");
      inverse = false;
      swap = !positive;
      skip2 = test != NULL;
    }
    y = statistic_scratch(choices, count, limit, &occupied);
    if (!test || y < 0) return false;
  }
  slot_plan labels = *spare;
  math_branches branches = {0};
  bool labelled = !command_width(choices, count, "GTO@1");
  if (!start_math_branches(&branches, 2, choices, count, &labels)) return false;
  if (labelled) {
    strcpy(branches.names[PAST], skip_label);
    if (!branches.names[PAST][0] &&
        !allocate_label(&labels, choices, count, '0', false, branches.names[PAST])) return false;
  }
  if (negate) {
    if (!append_named(body, choices, count, "CHS")) return false;
  } else if (!append_named(body, choices, count, "X<>Y") ||
             !add_register_command(body, choices, count, "STO", y) ||
             !append_named(body, choices, count, "CLX") ||
             (!swap && !append_named(body, choices, count, "X<>Y"))) {
    return false;
  }
  if (!add_sequence(body, test) ||
      !append_math_jump(body, choices, count, &branches, TAKEN) ||
      (skip2 && !append_named(body, choices, count, "NOP"))) return false;
  for (int taken = 0; taken <= 1; taken++) {
    if (taken && !mark_math_destination(body, choices, count, &branches, TAKEN)) return false;
    if (negate) {
      if (!append_named(body, choices, count, "CHS")) return false;
    } else if ((!swap && !append_named(body, choices, count, "X<>Y")) ||
               !restore_value(body, choices, count, y) ||
               !append_named(body, choices, count, "X<>Y")) {
      return false;
    }
    if (!(taken ^ inverse)) {
      if (!append_math_jump(body, choices, count, &branches, PAST)) return false;
    } else if (!taken && !append_math_jump(body, choices, count, &branches, DONE)) {
      return false;
    }
  }
  if (!mark_math_destination(body, choices, count, &branches, DONE)) return false;
  branches.positions[PAST] = -skip;
  for (unsigned i = 0; i < branches.jumps.count; i++)
    branches.jumps.target[i] = branches.positions[branches.destinations[i]];
  *jumps = branches.jumps;
  *spare = labels;
  strcpy(skip_label, branches.names[PAST]);
  return true;
}

static bool percent_operands(command_sequence *body, const command *choices, size_t count,
                             int x, int y) {
  return restore_value(body, choices, count, x) &&
         append_named(body, choices, count, "X<>Y") &&
         restore_value(body, choices, count, y);
}

static bool plan_percentage(const command *choices, size_t count, uint64_t used, int limit,
                            unsigned live, percentage_op op, slot_plan *spare,
                            math_jumps *jumps, command_sequence *body) {
  static const char *const hundred[] = {"1", "EEX", "2"};
  bool saves_last_x = (live & HP65_LAST_X) != 0;
  int y = statistic_scratch(choices, count, limit, &used);
  int x = saves_last_x || op == MATH_PERCENT_TOTAL ? statistic_scratch(choices, count, limit, &used) : -1;
  if (y < 0 || ((saves_last_x || op == MATH_PERCENT_TOTAL) &&
                (x < 0 || !add_register_command(body, choices, count, "STO", x))))
    return false;
  slot_plan labels = *spare;
  math_branches branches = {0};
  if (op == MATH_PERCENT) {
    if (!append_named(body, choices, count, "X<>Y") ||
        !add_register_command(body, choices, count, "STO", y) ||
        !append_named(body, choices, count, "CLX") ||
        !append_commands(body, choices, count, hundred, sizeof hundred / sizeof hundred[0]) ||
        !append_named(body, choices, count, "/") ||
        !add_register_command(body, choices, count, "RCL", y) ||
        !append_named(body, choices, count, "*"))
      return false;
  } else if (op == MATH_PERCENT_CHANGE) {
    enum { NEGATIVE, RATIO, DELTA, FINISH };
    /* Subtract first to preserve small changes between nearby values.
       For opposite signs, divide first so the subtraction cannot overflow. */
    if (!start_math_branches(&branches, 4, choices, count, &labels) ||
        !append_named(body, choices, count, "X<0?") ||
        !append_math_jump(body, choices, count, &branches, NEGATIVE) ||
        !append_named(body, choices, count, "X<>Y") ||
        !append_named(body, choices, count, "X<0?") ||
        !append_math_jump(body, choices, count, &branches, RATIO) ||
        !append_math_jump(body, choices, count, &branches, DELTA) ||
        !mark_math_destination(body, choices, count, &branches, NEGATIVE) ||
        !append_named(body, choices, count, "X<>Y") ||
        !append_named(body, choices, count, "X<0?") ||
        !append_math_jump(body, choices, count, &branches, DELTA) ||
        !mark_math_destination(body, choices, count, &branches, RATIO) ||
        !add_register_command(body, choices, count, "STO", y) ||
        !append_named(body, choices, count, "/") ||
        !append_named(body, choices, count, "1") ||
        !append_named(body, choices, count, "-") ||
        !append_math_jump(body, choices, count, &branches, FINISH) ||
        !mark_math_destination(body, choices, count, &branches, DELTA) ||
        !add_register_command(body, choices, count, "STO", y) ||
        !append_named(body, choices, count, "-") ||
        !add_register_command(body, choices, count, "RCL", y) ||
        !append_named(body, choices, count, "/") ||
        !mark_math_destination(body, choices, count, &branches, FINISH) ||
        !append_commands(body, choices, count, hundred, sizeof hundred / sizeof hundred[0]) ||
        !append_named(body, choices, count, "*"))
      return false;
  } else {
    enum { LARGE, FINISH };
    static const char *const threshold[] = {"1", "EEX", "9", "7"};
    bool swapped = !find_command(choices, count, "X<=Y?");
    /* Scale X before dividing to retain small nonzero percentages.
       If scaling could overflow, dividing first is safe from underflow. */
    if (!start_math_branches(&branches, 2, choices, count, &labels) ||
        !append_named(body, choices, count, "X<>Y") ||
        !add_register_command(body, choices, count, "STO", y) ||
        !append_named(body, choices, count, "X<>Y") ||
        !append_named(body, choices, count, "ABS") ||
        !append_named(body, choices, count, "X<>Y") ||
        !append_named(body, choices, count, "CLX") ||
        !append_commands(body, choices, count, threshold, sizeof threshold / sizeof threshold[0]) ||
        (swapped && !append_named(body, choices, count, "X<>Y")) ||
        !append_named(body, choices, count, swapped ? "X>=Y?" : "X<=Y?") ||
        !append_math_jump(body, choices, count, &branches, LARGE) ||
        !percent_operands(body, choices, count, x, y) ||
        !append_named(body, choices, count, "CLX") ||
        !append_commands(body, choices, count, hundred, sizeof hundred / sizeof hundred[0]) ||
        !append_named(body, choices, count, "*") ||
        !add_register_command(body, choices, count, "RCL", y) ||
        !append_named(body, choices, count, "/") ||
        !append_math_jump(body, choices, count, &branches, FINISH) ||
        !mark_math_destination(body, choices, count, &branches, LARGE) ||
        !percent_operands(body, choices, count, x, y) ||
        !append_named(body, choices, count, "/") ||
        !append_commands(body, choices, count, hundred, sizeof hundred / sizeof hundred[0]) ||
        !append_named(body, choices, count, "*") ||
        !mark_math_destination(body, choices, count, &branches, FINISH))
      return false;
  }
  /* Restore Y and lift the original Z and T back into place. */
  if (!add_register_command(body, choices, count, "RCL", y) ||
      !append_named(body, choices, count, "X<>Y") ||
      !finish_math(body, choices, count, saves_last_x ? x : -1, y))
    return false;
  for (unsigned i = 0; i < branches.jumps.count; i++)
    branches.jumps.target[i] = branches.positions[branches.destinations[i]];
  *jumps = branches.jumps;
  *spare = labels;
  return true;
}

static bool counter_restore_stack(command_sequence *body, const command *choices,
                                  size_t count, int x, int y) {
  return append_named(body, choices, count, "X<>Y") &&
         restore_value(body, choices, count, y) &&
         append_named(body, choices, count, "X<>Y") &&
         restore_value(body, choices, count, x);
}

/* The flag is zero when clear. Restore X on either path and branch over
   the entire translated instruction for the clear case. */
static bool plan_flag_address(const command *choices, size_t count, unsigned flag, int reg, int x,
                              int skip, math_jumps *jumps, command_sequence *body) {
  enum { CLEAR, PAST, DONE };
  math_branches branches = {0};
  if (!add_register_command(body, choices, count, "STO", x) ||
      !restore_value(body, choices, count, reg) ||
      !append_named(body, choices, count, "X=0?") ||
      !append_math_jump(body, choices, count, &branches, CLEAR) ||
      (flag >= 2 && !store_flag(body, choices, count, reg, false)) ||
      !restore_value(body, choices, count, x) ||
      !append_math_jump(body, choices, count, &branches, DONE) ||
      !mark_math_destination(body, choices, count, &branches, CLEAR) ||
      !restore_value(body, choices, count, x) ||
      !append_math_jump(body, choices, count, &branches, PAST) ||
      !mark_math_destination(body, choices, count, &branches, DONE))
    return false;
  branches.positions[PAST] = -skip;
  for (unsigned i = 0; i < branches.jumps.count; i++)
    branches.jumps.target[i] = branches.positions[branches.destinations[i]];
  *jumps = branches.jumps;
  return true;
}

/* Use a second scratch register when the target tests Y against X
   instead of comparing X directly with zero. */
static bool plan_flag_pair_test(const command *choices, size_t count, bool to55, unsigned flag,
                                int reg, int x, int y, slot_plan *spare, char skip_label[4],
                                int skip, math_jumps *jumps, command_sequence *body) {
  enum { CLEAR, DONE, PAST };
  math_branches branches = {0};
  slot_plan labels = *spare;
  if (y < 0 || !start_math_branches(&branches, 2, choices, count, &labels)) return false;
  if (!to55) {
    strcpy(branches.names[PAST], skip_label);
    if (!branches.names[PAST][0] &&
        !allocate_label(&labels, choices, count, '0', false, branches.names[PAST])) return false;
  }
  const command *test = to55 ? &hp55_eq : command_width(choices, count, "X=Y?:SKIP2");
  if (!add_register_command(body, choices, count, "STO", x) ||
      !append_named(body, choices, count, "X<>Y") ||
      !add_register_command(body, choices, count, "STO", y) ||
      !append_named(body, choices, count, "CLX") ||
      !append_named(body, choices, count, "X<>Y") ||
      !restore_value(body, choices, count, reg) ||
      !add_sequence(body, test) ||
      !append_math_jump(body, choices, count, &branches, CLEAR) ||
      (!to55 && !append_named(body, choices, count, "NOP")) ||
      (flag >= 2 && !store_flag(body, choices, count, reg, false)) ||
      !counter_restore_stack(body, choices, count, x, y) ||
      !append_math_jump(body, choices, count, &branches, DONE) ||
      !mark_math_destination(body, choices, count, &branches, CLEAR) ||
      !counter_restore_stack(body, choices, count, x, y) ||
      !append_math_jump(body, choices, count, &branches, PAST) ||
      !mark_math_destination(body, choices, count, &branches, DONE)) return false;
  branches.positions[PAST] = -skip;
  for (unsigned i = 0; i < branches.jumps.count; i++)
    branches.jumps.target[i] = branches.positions[branches.destinations[i]];
  *jumps = branches.jumps;
  *spare = labels;
  strcpy(skip_label, branches.names[PAST]);
  return true;
}

/* The compact calculators have no local labels. Use the same tests and
   stack restoration on both outgoing paths, with absolute word offsets. */
static bool plan_classic_counter_address(const command *choices, size_t count, int reg, uint64_t occupied,
                                         int limit, int skip, math_jumps *jumps,
                                         command_sequence *body) {
  enum { DECREMENT, NONZERO, ZERO, PAST };
  if (!command_width(choices, count, "GTO@1") || !can_address(choices, count, 3, reg))
    return false;
  int x = statistic_scratch(choices, count, limit, &occupied);
  int y = statistic_scratch(choices, count, limit, &occupied);
  char subtract[MAX_NAME];
  direct_command(subtract, "STO-", 4, reg);
  int work = reg;
  if (!command_width(choices, count, subtract)) {
    for (work = 0; work < limit; work++) {
      char name[MAX_NAME];
      direct_command(name, "STO-", 4, work);
      if (!(occupied & (UINT64_C(1) << work)) && can_address(choices, count, 3, work) &&
          command_width(choices, count, name)) break;
    }
    if (work == limit) return false;
  }
  math_branches branches = {0};
  bool sign_test = command_width(choices, count, "X<0?") != NULL;
  bool exchange_test = !command_width(choices, count, "X>=Y?");
  const char *magnitude = exchange_test ? "X<=Y?" : "X>=Y?";
  if (y < 0 ||
      !add_register_command(body, choices, count, "STO", x) ||
      !append_named(body, choices, count, "X<>Y") ||
      !add_register_command(body, choices, count, "STO", y) ||
      (!sign_test && (!append_named(body, choices, count, "CLX") ||
                      !append_named(body, choices, count, "X<>Y"))) ||
      !restore_value(body, choices, count, reg) ||
      !append_named(body, choices, count, "X=0?") ||
      !append_math_jump(body, choices, count, &branches, DECREMENT) ||
      !append_named(body, choices, count, sign_test ? "X<0?" : "X<=Y?") ||
      !append_named(body, choices, count, "CHS"))
    return false;

  for (int low = 0; low <= 1; low++) {
    /* Move the bound to Y and compare the magnitude left in X. */
    if (!append_named(body, choices, count, "X<>Y") ||
        !append_named(body, choices, count, "CLX") ||
        !append_named(body, choices, count, "1") ||
        (!low && (!append_named(body, choices, count, "EEX") ||
                  !append_named(body, choices, count, "1") ||
                  !append_named(body, choices, count, "0"))) ||
        !append_named(body, choices, count, "X<>Y") ||
        (exchange_test && !append_named(body, choices, count, "X<>Y")) ||
        !append_named(body, choices, count, magnitude) ||
        !append_math_jump(body, choices, count, &branches, low ? DECREMENT : NONZERO) ||
        (!low && exchange_test && !append_named(body, choices, count, "X<>Y")))
      return false;
  }
  if (!append_math_jump(body, choices, count, &branches, NONZERO) ||
      !mark_math_destination(body, choices, count, &branches, DECREMENT) ||
      (work != reg && (!restore_value(body, choices, count, reg) ||
                     !add_register_command(body, choices, count, "STO", work))) ||
      !append_named(body, choices, count, "CLX") ||
      !append_named(body, choices, count, "1") ||
      !add_register_command(body, choices, count, "STO-", work) ||
      !restore_value(body, choices, count, work) ||
      (work != reg && !add_register_command(body, choices, count, "STO", reg)) ||
      !append_named(body, choices, count, "X=0?") ||
      !append_math_jump(body, choices, count, &branches, ZERO) ||
      !append_math_jump(body, choices, count, &branches, NONZERO) ||
      !mark_math_destination(body, choices, count, &branches, ZERO) ||
      !counter_restore_stack(body, choices, count, x, y) ||
      !append_math_jump(body, choices, count, &branches, PAST) ||
      !mark_math_destination(body, choices, count, &branches, NONZERO) ||
      !counter_restore_stack(body, choices, count, x, y))
    return false;
  branches.positions[PAST] = -skip;
  for (unsigned i = 0; i < branches.jumps.count; i++)
    branches.jumps.target[i] = branches.positions[branches.destinations[i]];
  *jumps = branches.jumps;
  return true;
}

/* With a recently stored small integer, Classic DSZ does not need its
   magnitude checks. Keep its exact-zero test and the two-word skip. */
static bool plan_small_classic_counter(const command *choices, size_t count, int reg,
                                       uint64_t occupied, int limit, slot_plan *spare,
                                       char skip_label[4], int skip, math_jumps *jumps,
                                       command_sequence *body) {
  enum { ZERO, DONE, PAST };
  int x = statistic_scratch(choices, count, limit, &occupied);
  slot_plan labels = *spare;
  math_branches branches = {0};
  bool labelled = !command_width(choices, count, "GTO@1");
  const command *test = command_width(choices, count, "X=0?");
  bool inverse = !test;
  if (inverse) test = command_width(choices, count, "X!=0?");
  if (x < 0 || !test || !start_math_branches(&branches, 2, choices, count, &labels)) return false;
  if (labelled) {
    strcpy(branches.names[PAST], skip_label);
    if (!branches.names[PAST][0] &&
        !allocate_label(&labels, choices, count, '0', false, branches.names[PAST])) return false;
  }
  if (!add_register_command(body, choices, count, "STO", x) ||
      !append_named(body, choices, count, "CLX") ||
      !append_named(body, choices, count, "1") ||
      !add_register_command(body, choices, count, "STO-", reg) ||
      !restore_value(body, choices, count, reg) ||
      !add_sequence(body, test) ||
      !append_math_jump(body, choices, count, &branches, ZERO) ||
      !restore_value(body, choices, count, x) ||
      !append_math_jump(body, choices, count, &branches, inverse ? PAST : DONE) ||
      !mark_math_destination(body, choices, count, &branches, ZERO) ||
      !restore_value(body, choices, count, x) ||
      (!inverse && !append_math_jump(body, choices, count, &branches, PAST)) ||
      !mark_math_destination(body, choices, count, &branches, DONE)) return false;
  branches.positions[PAST] = -skip;
  for (unsigned i = 0; i < branches.jumps.count; i++)
    branches.jumps.target[i] = branches.positions[branches.destinations[i]];
  *jumps = branches.jumps;
  *spare = labels;
  strcpy(skip_label, branches.names[PAST]);
  return true;
}

static bool classic_literal_counter(const flow_step flow[], int counter) {
  int start = -1, digits = 0;
  bool stored = false;
  for (int i = 0; i < counter; i = flow[i].next) {
    const char *name = flow[i].name;
    if (isdigit((unsigned char)name[0]) && !name[1]) {
      digits++;
    } else if (!strcmp(name, "STO8") && digits > 0 && digits < 9) {
      stored = flow[i].next == counter;
      digits = 0;
      if (!stored) start = -1;
    } else {
      stored = false;
      digits = 0;
      start = !strcmp(name, "CLX") || !strcmp(name, "ENTER") ? i : -1;
    }
  }
  if (!stored || start < 0) return false;
  for (int i = 0; i < start; i = flow[i].next) {
    const char *name = flow[i].name;
    if (skips_instruction(name) && flow[i].next + (strstr(name, ":SKIP2") ? 2 : 1) > start)
      return false;
  }
  return true;
}

static bool plan_scalar_counter_address(const command *choices, size_t count, int reg,
                                        bool increment, uint64_t occupied, int limit, bool to55,
                                        int skip, math_jumps *jumps, command_sequence *body) {
  enum { RUN, PAST };
  const char *delta = increment ? "STO+" : "STO-";
  int x = statistic_scratch(choices, count, limit, &occupied);
  int y = statistic_scratch(choices, count, limit, &occupied);
  bool swapped = !command_width(choices, count, "X>=Y?");
  const command *test = to55 ? &hp55_le :
                        command_width(choices, count, swapped ? "X<=Y?" : "X>=Y?");
  math_branches branches = {0};
  if (y < 0 || !add_register_command(body, choices, count, "STO", x) ||
      !append_named(body, choices, count, "X<>Y") ||
      !add_register_command(body, choices, count, "STO", y) ||
      !append_named(body, choices, count, "CLX") ||
      !append_named(body, choices, count, "1") ||
      !add_register_command(body, choices, count, delta, reg) ||
      !restore_value(body, choices, count, reg) ||
      !append_named(body, choices, count, "X<>Y") ||
      !append_named(body, choices, count, "CLX") ||
      !append_named(body, choices, count, "1") ||
      (!swapped && !append_named(body, choices, count, "X<>Y")) ||
      !add_sequence(body, test) ||
      !append_math_jump(body, choices, count, &branches, RUN) ||
      (!swapped && !append_named(body, choices, count, "X<>Y")) ||
      !append_named(body, choices, count, "CHS") ||
      (swapped && !append_named(body, choices, count, "X<>Y")) ||
      !add_sequence(body, test) ||
      !append_math_jump(body, choices, count, &branches, RUN) ||
      !counter_restore_stack(body, choices, count, x, y) ||
      !append_math_jump(body, choices, count, &branches, PAST) ||
      !mark_math_destination(body, choices, count, &branches, RUN) ||
      !counter_restore_stack(body, choices, count, x, y))
    return false;
  branches.positions[PAST] = -skip;
  for (unsigned i = 0; i < branches.jumps.count; i++)
    branches.jumps.target[i] = branches.positions[branches.destinations[i]];
  *jumps = branches.jumps;
  return true;
}

/* PI depends on the predecessor having executed. A numbered branch into
   PI can bypass that predecessor. */
static bool math_absolute_entry(const np_program *program, const flow_step flow[],
                                int at) {
  for (int i = 0; i < program->count; i = flow[i].next) {
    const char *name = flow[i].name;
    if (strncmp(name, "GTO@", 4) && strncmp(name, "GSB@", 4)) continue;
    int destination = atoi(name + 4) - 1;
    if (destination == at) return true;
  }
  return false;
}

static bool percent_literal(const flow_step flow[], int i) {
  int at = i, digits = 0, factor = 0, place = 1;
  while (at > 0 && flow[at - 1].next == at &&
         isdigit((unsigned char)flow[at - 1].name[0]) && !flow[at - 1].name[1]) {
    if (++digits > 4) return false;
    factor += place * (flow[--at].name[0] - '0');
    place *= 10;
  }
  /* The HP-65 can disrupt the stack on an underflow. A literal of at
     least 100 keeps Y from underflowing when multiplied by X/100.
     Topcat branches enter through labels. A test immediately before
     the literal could skip its leading digit. */
  return factor >= 100 && (at == 0 || (flow[at - 1].next == at &&
         !number_entry_step(flow[at - 1].name) && !skips_instruction(flow[at - 1].name)));
}

static bool plan_square(const command *choices, size_t count, uint64_t used, int limit,
                        unsigned live, command_sequence *sequence) {
  static const char *const square[] = {"ENTER", "*"};
  if (!(live & HP65_T))
    return append_commands(sequence, choices, count, square, sizeof square / sizeof square[0]);
  static const char *const roll[] = {"RDOWN", "RDOWN", "RDOWN"};
  int t = statistic_scratch(choices, count, limit, &used);
  return t >= 0 && append_commands(sequence, choices, count, roll, sizeof roll / sizeof roll[0]) &&
         add_register_command(sequence, choices, count, "STO", t) &&
         append_named(sequence, choices, count, "RDOWN") &&
         append_commands(sequence, choices, count, square, sizeof square / sizeof square[0]) &&
         add_register_command(sequence, choices, count, "RCL", t) &&
         append_named(sequence, choices, count, "RDOWN");
}

static bool plan_pi(const command *choices, size_t count, bool commits_entry,
                    command_sequence *sequence) {
  static const char *const exchange[] = {"X<>Y", "X<>Y"};
  static const char *const literal[] = {"3", ".", "1", "4", "1", "5", "9", "2", "6", "5", "4"};
  return (!commits_entry || append_commands(sequence, choices, count, exchange, sizeof exchange / sizeof exchange[0])) &&
         append_commands(sequence, choices, count, literal, sizeof literal / sizeof literal[0]) &&
         append_commands(sequence, choices, count, exchange, sizeof exchange / sizeof exchange[0]);
}

/* Restore the stack after temporary number entry. RCL followed by a
   roll-down substitutes T without changing X, Y or Z. */
static bool save_math_tail(command_sequence *body, const command *choices, size_t count,
                           int x, int t) {
  static const char *const roll[] = {"RDOWN", "RDOWN", "RDOWN"};
  return add_register_command(body, choices, count, "STO", x) &&
         (t < 0 || (append_commands(body, choices, count, roll, sizeof roll / sizeof roll[0]) &&
                    add_register_command(body, choices, count, "STO", t) &&
                    append_named(body, choices, count, "RDOWN")));
}

static bool restore_math_tail(command_sequence *body, const command *choices, size_t count,
                              int x, int t, bool last_x) {
  return (!last_x || (add_register_command(body, choices, count, "RCL", x) &&
                      append_named(body, choices, count, "ABS") &&
                      append_named(body, choices, count, "RDOWN"))) &&
         (t < 0 || (add_register_command(body, choices, count, "RCL", t) &&
                    append_named(body, choices, count, "RDOWN")));
}

static bool append_power_of_ten(command_sequence *body, const command *choices, size_t count,
                                unsigned exponent) {
  char digit[] = {(char)('0' + exponent), 0};
  return append_named(body, choices, count, "1") &&
         append_named(body, choices, count, "EEX") &&
         append_named(body, choices, count, digit);
}

static bool restore_sign(command_sequence *body, const command *choices, size_t count, int x,
                         const char *negative, const char *signed_value) {
  return add_register_command(body, choices, count, "RCL", x) &&
         append_named(body, choices, count, "X<0?") &&
         append_transfer(body, choices, count, "GTO", negative) &&
         append_named(body, choices, count, "RDOWN") &&
         append_transfer(body, choices, count, "GTO", signed_value) &&
         append_transfer(body, choices, count, "LBL", negative) &&
         append_named(body, choices, count, "RDOWN") &&
         append_named(body, choices, count, "CHS") &&
         append_transfer(body, choices, count, "LBL", signed_value);
}

static bool plan_integral_math(const command *choices, size_t count, uint64_t used, int limit,
                               unsigned live, bool fraction, slot_plan *spare,
                               command_sequence *body) {
  int x = statistic_scratch(choices, count, limit, &used);
  int t = live & HP65_T ? statistic_scratch(choices, count, limit, &used) : -1;
  slot_plan labels = *spare;
  char large[4], keep[4], sign[4], negative[4], signed_value[4];
  if (x < 0 || ((live & HP65_T) && t < 0) ||
      !allocate_label(&labels, choices, count, '0', false, large) ||
      !allocate_label(&labels, choices, count, '0', false, keep) ||
      !allocate_label(&labels, choices, count, '0', false, sign) ||
      !allocate_label(&labels, choices, count, '0', false, negative) ||
      !allocate_label(&labels, choices, count, '0', false, signed_value))
    return false;
  /* At 1e9 a ten-digit decimal has only integer places. Below that,
     adding and removing 1e9 rounds to units. Subtract one if it rounded up. */
  if (!save_math_tail(body, choices, count, x, t) ||
      !append_named(body, choices, count, "ABS") ||
      !append_power_of_ten(body, choices, count, 9) ||
      !append_named(body, choices, count, "X<=Y?") ||
      !append_transfer(body, choices, count, "GTO", large) ||
      !append_named(body, choices, count, "RDOWN") ||
      !append_power_of_ten(body, choices, count, 9) ||
      !append_named(body, choices, count, "+") ||
      !append_power_of_ten(body, choices, count, 9) ||
      !append_named(body, choices, count, "-") ||
      !add_register_command(body, choices, count, "RCL", x) ||
      !append_named(body, choices, count, "ABS") ||
      !append_named(body, choices, count, "X<>Y") ||
      !append_named(body, choices, count, "X<=Y?") ||
      !append_transfer(body, choices, count, "GTO", keep) ||
      !append_named(body, choices, count, "X<>Y") ||
      !append_named(body, choices, count, "RDOWN") ||
      !append_named(body, choices, count, "1") ||
      !append_named(body, choices, count, "-") ||
      !append_transfer(body, choices, count, "GTO", sign) ||
      !append_transfer(body, choices, count, "LBL", keep) ||
      !append_named(body, choices, count, "X<>Y") ||
      !append_transfer(body, choices, count, "LBL", large) ||
      !append_named(body, choices, count, "RDOWN") ||
      !append_transfer(body, choices, count, "LBL", sign) ||
      !restore_sign(body, choices, count, x, negative, signed_value) ||
      (fraction && (!add_register_command(body, choices, count, "RCL", x) ||
                    !append_named(body, choices, count, "X<>Y") ||
                    !append_named(body, choices, count, "-"))) ||
      !restore_math_tail(body, choices, count, x, t, (live & HP65_LAST_X) != 0))
    return false;
  *spare = labels;
  return true;
}

static bool plan_rounding(const command *choices, size_t count, uint64_t used, int limit,
                          unsigned live, unsigned digits, slot_plan *spare, command_sequence *body) {
  int x = statistic_scratch(choices, count, limit, &used);
  int t = live & HP65_T ? statistic_scratch(choices, count, limit, &used) : -1;
  slot_plan labels = *spare;
  char large[4], sign[4], negative[4], signed_value[4];
  if (x < 0 || ((live & HP65_T) && t < 0) ||
      !allocate_label(&labels, choices, count, '0', false, large) ||
      !allocate_label(&labels, choices, count, '0', false, sign) ||
      !allocate_label(&labels, choices, count, '0', false, negative) ||
      !allocate_label(&labels, choices, count, '0', false, signed_value))
    return false;
  if (!save_math_tail(body, choices, count, x, t) ||
      !append_named(body, choices, count, "ABS") ||
      !append_power_of_ten(body, choices, count, 9 - digits) ||
      !append_named(body, choices, count, "X<=Y?") ||
      !append_transfer(body, choices, count, "GTO", large) ||
      !append_named(body, choices, count, "RDOWN") ||
      !append_power_of_ten(body, choices, count, digits) ||
      !append_named(body, choices, count, "*") ||
      !append_named(body, choices, count, ".") ||
      !append_named(body, choices, count, "5") ||
      !append_named(body, choices, count, "+") ||
      !append_named(body, choices, count, "INT") ||
      !append_power_of_ten(body, choices, count, digits) ||
      !append_named(body, choices, count, "/") ||
      !append_transfer(body, choices, count, "GTO", sign) ||
      !append_transfer(body, choices, count, "LBL", large) ||
      !append_named(body, choices, count, "RDOWN") ||
      !append_transfer(body, choices, count, "LBL", sign) ||
      !restore_sign(body, choices, count, x, negative, signed_value) ||
      !restore_math_tail(body, choices, count, x, t, (live & HP65_LAST_X) != 0))
    return false;
  *spare = labels;
  return true;
}

static bool plan_math_guard(const command *choices, size_t count, slot_plan *spare,
                            char skip_label[4], command_sequence *guard) {
  slot_plan labels = *spare;
  char execute[4], skip[4];
  strcpy(skip, skip_label);
  if (!allocate_label(&labels, choices, count, '0', false, execute) ||
      (!*skip && !allocate_label(&labels, choices, count, '0', false, skip)))
    return false;
  command_sequence sequence = *guard;
  if (!append_transfer(&sequence, choices, count, "GTO", execute) ||
      !append_transfer(&sequence, choices, count, "GTO", skip) ||
      !append_transfer(&sequence, choices, count, "LBL", execute))
    return false;
  *spare = labels;
  *guard = sequence;
  strcpy(skip_label, skip);
  return true;
}
