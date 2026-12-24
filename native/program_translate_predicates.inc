/* SPDX-License-Identifier: GPL-2.0-or-later */

typedef struct {
  const command *test, *swap;
  int yes, no;
  int words;
} comparison_branch;

/* These comparisons never perform arithmetic. Swapping back on every
   branch preserves all four stack registers and LAST X. */
static bool comparison_recipe(const command *choices, size_t count, const char *name,
                              int yes, int no, comparison_branch *plan) {
  const command *swap = find_command(choices, count, "X<>Y");
  const command *go = command_width(choices, count, "GTO@1");
  if (!swap || swap->count != 1 || !go || go->count != 1) return false;
  static const struct { const char *original, *swapped; } swapped[] = {
    {"X>Y?", "X<Y?"}, {"X<Y?", "X>Y?"}, {"X<=Y?", "X>=Y?"}, {"X>=Y?", "X<=Y?"},
  };
  for (size_t i = 0; i < sizeof swapped / sizeof swapped[0]; i++) {
    if (strcmp(name, swapped[i].original)) continue;
    const command *test = find_command(choices, count, swapped[i].swapped);
    if (test && test->count == 1) {
      *plan = (comparison_branch){test, swap, yes, no, 7};
      return true;
    }
  }
  bool unequal = !strcmp(name, "X!=Y?");
  if (!unequal && strcmp(name, "X=Y?")) return false;
  const command *test = find_command(choices, count, "X<=Y?");
  if (!test) test = find_command(choices, count, "X>=Y?");
  if (!test || test->count != 1) return false;
  *plan = (comparison_branch){test, swap, unequal ? no : yes, unequal ? yes : no, 10};
  return true;
}

static bool comparison_jump(np_prog_step *step, const command *choices, size_t count, int address) {
  char name[24];
  snprintf(name, sizeof name, "GTO@%d", address);
  const command *entry = find_command(choices, count, name);
  if (!entry || entry->count != 1) return false;
  *step = entry->steps[0];
  return true;
}

static bool emit_comparison(np_program *output, int at, const int positions[],
                            const command *choices, size_t count, const comparison_branch *plan) {
  np_prog_step *step = output->step + at;
  int yes = plan->yes ? positions[plan->yes - 1] : 0;
  int no = plan->no ? positions[plan->no - 1] : 0;
  if ((plan->yes && !yes) || (plan->no && !no)) return false;
  if (plan->words == 7) {
    step[0] = step[3] = step[5] = plan->swap->steps[0];
    step[1] = plan->test->steps[0];
    return comparison_jump(step + 2, choices, count, at + 6) &&
           comparison_jump(step + 4, choices, count, no) &&
           comparison_jump(step + 6, choices, count, yes);
  }
  step[0] = step[4] = plan->test->steps[0];
  step[3] = step[6] = step[8] = plan->swap->steps[0];
  return comparison_jump(step + 1, choices, count, at + 4) &&
         comparison_jump(step + 2, choices, count, no) &&
         comparison_jump(step + 5, choices, count, at + 9) &&
         comparison_jump(step + 7, choices, count, no) &&
         comparison_jump(step + 9, choices, count, yes);
}

static bool append_named(command_sequence *sequence, const command *choices,
                         size_t count, const char *name) {
  return add_sequence(sequence, find_command(choices, count, name));
}

static bool append_transfer(command_sequence *sequence, const command *choices,
                             size_t count, const char *prefix, const char *label) {
  char name[MAX_NAME];
  snprintf(name, sizeof name, "%s%s", prefix, label);
  return append_named(sequence, choices, count, name);
}

static bool restore_value(command_sequence *sequence, const command *choices, size_t count, int scratch) {
  return append_named(sequence, choices, count, "CLX") &&
         add_register_command(sequence, choices, count, "RCL", scratch);
}

static bool plan_absolute_value(const command *choices, size_t count, int scratch,
                                command_sequence *sequence) {
  /* FRAC records the original X in LAST X. Reuse the scratch register
     for Y after restoring X, and compare X to zero before changing sign. */
  return add_register_command(sequence, choices, count, "STO", scratch) &&
         append_named(sequence, choices, count, "FRAC") &&
         restore_value(sequence, choices, count, scratch) &&
         append_named(sequence, choices, count, "X<>Y") &&
         add_register_command(sequence, choices, count, "STO", scratch) &&
         append_named(sequence, choices, count, "CLX") &&
         append_named(sequence, choices, count, "X<>Y") &&
         append_named(sequence, choices, count, "X<=Y?") &&
         add_sequence(sequence, command_width(choices, count, "CHS")) &&
         append_named(sequence, choices, count, "X<>Y") &&
         restore_value(sequence, choices, count, scratch) &&
         append_named(sequence, choices, count, "X<>Y");
}

/* The test takes the branch when X is at least Y. A target with only
   X<=Y? can test the same condition after exchanging the operands. */
static bool compare_magnitude(command_sequence *sequence, const command *choices, size_t count,
                              bool swapped, const char *destination) {
  return (!swapped || append_named(sequence, choices, count, "X<>Y")) &&
         append_named(sequence, choices, count, swapped ? "X<=Y?" : "X>=Y?") &&
         append_transfer(sequence, choices, count, "GTO", destination) &&
         (!swapped || append_named(sequence, choices, count, "X<>Y"));
}

static bool prepare_y_limit(command_sequence *sequence, const command *choices, size_t count,
                            bool classic, int reg) {
  return append_named(sequence, choices, count, "CLX") &&
         append_named(sequence, choices, count, "1") &&
         (!classic || (append_named(sequence, choices, count, "EEX") &&
                       append_named(sequence, choices, count, "1") &&
                       append_named(sequence, choices, count, "0"))) &&
         append_named(sequence, choices, count, "X<>Y") &&
         restore_value(sequence, choices, count, reg);
}

static bool plan_counter(const command *choices, size_t count, bool classic, bool increment,
                         int reg, uint64_t occupied, int scratch_limit, slot_plan *spare,
                         char skip_label[4], command_sequence *before, command_sequence *after) {
  int x = statistic_scratch(choices, count, scratch_limit, &occupied);
  int y = statistic_scratch(choices, count, scratch_limit, &occupied);
  const char *op = increment ? "STO+" : "STO-";
  char key[MAX_NAME];
  direct_command(key, op, 4, reg);
  int work = find_command(choices, count, key) ? reg :
             statistic_scratch(choices, count, scratch_limit, &occupied);
  bool swapped = !find_command(choices, count, "X>=Y?");
  char run[4], decrement[4], skip[4];
  slot_plan plan = *spare;
  strcpy(skip, skip_label);
  if (y < 0 || work < 0 || !allocate_label(&plan, choices, count, '0', false, run) ||
      (classic && !allocate_label(&plan, choices, count, '0', false, decrement)) ||
      (!*skip && !allocate_label(&plan, choices, count, '0', false, skip)))
    return false;
  command_sequence prep = *before, finish = *after;
  if (!add_register_command(&prep, choices, count, "STO", x) ||
      !append_named(&prep, choices, count, "X<>Y") ||
      !add_register_command(&prep, choices, count, "STO", y))
    return false;
  if (classic) {
    /* A Classic DSZ leaves a nonzero counter with magnitude below one
       or at least 1e10 unchanged. Zero itself decrements to negative one. */
    if (!prepare_y_limit(&prep, choices, count, true, reg) ||
        !append_named(&prep, choices, count, "X=0?") ||
        !append_transfer(&prep, choices, count, "GTO", decrement) ||
        !append_named(&prep, choices, count, "X<0?") ||
        !append_named(&prep, choices, count, "CHS") ||
        !compare_magnitude(&prep, choices, count, swapped, run) ||
        !append_named(&prep, choices, count, "X<>Y") ||
        !append_named(&prep, choices, count, "CLX") ||
        !append_named(&prep, choices, count, "1") ||
        !append_named(&prep, choices, count, "X<>Y") ||
        !compare_magnitude(&prep, choices, count, swapped, decrement) ||
        !append_transfer(&prep, choices, count, "GTO", run) ||
        !append_transfer(&prep, choices, count, "LBL", decrement))
      return false;
  }
  if ((work != reg && (!restore_value(&finish, choices, count, reg) ||
                       !add_register_command(&finish, choices, count, "STO", work))) ||
      !append_named(&finish, choices, count, "CLX") ||
      !append_named(&finish, choices, count, "1") ||
      !add_register_command(&finish, choices, count, op, work) ||
      !restore_value(&finish, choices, count, work) ||
      (work != reg && !add_register_command(&finish, choices, count, "STO", reg)))
    return false;
  if (classic) {
    if (!append_named(&finish, choices, count, "X!=0?") ||
        !append_transfer(&finish, choices, count, "GTO", run))
      return false;
  } else {
    /* Woodstock and Topcat skip for any result strictly between -1 and
       +1. Test both signs without a math instruction that writes LAST X. */
    if (!append_named(&finish, choices, count, "X<>Y") ||
        !append_named(&finish, choices, count, "CLX") ||
        !append_named(&finish, choices, count, "1") ||
        !append_named(&finish, choices, count, "X<>Y") ||
        !compare_magnitude(&finish, choices, count, swapped, run) ||
        !append_named(&finish, choices, count, "CHS") ||
        !compare_magnitude(&finish, choices, count, swapped, run))
      return false;
  }
  if (!append_named(&finish, choices, count, "X<>Y") ||
      !restore_value(&finish, choices, count, y) ||
      !append_named(&finish, choices, count, "X<>Y") ||
      !restore_value(&finish, choices, count, x) ||
      !append_transfer(&finish, choices, count, "GTO", skip) ||
      !append_transfer(&finish, choices, count, "LBL", run) ||
      !append_named(&finish, choices, count, "X<>Y") ||
      !restore_value(&finish, choices, count, y) ||
      !append_named(&finish, choices, count, "X<>Y") ||
      !restore_value(&finish, choices, count, x))
    return false;
  *spare = plan;
  strcpy(skip_label, skip);
  *before = prep;
  *after = finish;
  return true;
}

typedef enum { FLAG_NONE, FLAG_SET, FLAG_CLEAR, FLAG_TEST } flag_op;

static flag_op topcat_flag(const char *name, unsigned *flag) {
  if (name[0] == 'F' && name[1] >= '0' && name[1] <= '3' &&
      name[2] == '?' && !name[3]) {
    *flag = (unsigned)(name[1] - '0');
    return FLAG_TEST;
  }
  if ((!strncmp(name, "SF", 2) || !strncmp(name, "CF", 2)) &&
      name[2] >= '0' && name[2] <= '3' && !name[3]) {
    *flag = (unsigned)(name[2] - '0');
    return name[0] == 'S' ? FLAG_SET : FLAG_CLEAR;
  }
  return FLAG_NONE;
}

static const command *native_flag_test(const command *choices, size_t count, unsigned flag) {
  char name[] = "F?0";
  name[2] += flag;
  return command_width(choices, count, name);
}

/* A software flag must have a known value even when execution starts
   at a keyboard label or resumes after a stop. A call can initialize a
   flag, but its fallthrough remains uninitialized in this analysis. */
static bool flag_initialized(const flow_step flow[], int count, unsigned flag) {
  bool marked[NP_PROG_MAX_STEPS] = {0};
  int queue[NP_PROG_MAX_STEPS], end = 0;
  queue_flow(0, count, marked, queue, &end);
  for (int i = 0; i < count; i = flow[i].next) {
    const char *name = flow[i].name;
    if (!strncmp(name, "LBL", 3)) queue_flow(i, count, marked, queue, &end);
    if (!strcmp(name, "R/S") || !strcmp(name, "RTN"))
      queue_flow(flow[i].next, count, marked, queue, &end);
    if (flag == 3 && (!strcmp(name, "PSE") || shows_x(name) || shows_stack(name)))
      return false;
  }
  for (int at = 0; at < end; at++) {
    int i = queue[at];
    unsigned operand;
    flag_op op = topcat_flag(flow[i].name, &operand);
    if (op && operand == flag) {
      if (op == FLAG_TEST) return false;
      continue;
    }
    if (!flow_successors(flow, count, i, true, true, marked, queue, &end)) return false;
  }
  return true;
}

static bool store_flag(command_sequence *sequence, const command *choices, size_t count,
                       int reg, bool set) {
  return append_named(sequence, choices, count, "CLX") &&
         (!set || append_named(sequence, choices, count, "1")) &&
         add_register_command(sequence, choices, count, "STO", reg);
}

static bool plan_flag_test(const command *choices, size_t count, const command *native,
                           unsigned flag, int reg, int x, slot_plan *spare,
                           char skip_label[4], command_sequence *steps) {
  slot_plan labels = *spare;
  char skip[4], clear[4];
  strcpy(skip, skip_label);
  if ((!*skip && !allocate_label(&labels, choices, count, '0', false, skip)) ||
      !allocate_label(&labels, choices, count, '0', false, clear))
    return false;
  command_sequence plan = *steps;
  if (native) {
    char reset[] = "CF0";
    reset[2] += flag;
    if (!add_sequence(&plan, native) ||
        !append_transfer(&plan, choices, count, "GTO", clear) ||
        !append_transfer(&plan, choices, count, "GTO", skip) ||
        !append_transfer(&plan, choices, count, "LBL", clear) ||
        !append_named(&plan, choices, count, reset))
      return false;
  } else {
    char set[4];
    if (!allocate_label(&labels, choices, count, '0', false, set) ||
        !add_register_command(&plan, choices, count, "STO", x) ||
        !restore_value(&plan, choices, count, reg) ||
        !append_named(&plan, choices, count, "X=0?") ||
        !append_transfer(&plan, choices, count, "GTO", clear) ||
        (flag >= 2 && !store_flag(&plan, choices, count, reg, false)) ||
        !restore_value(&plan, choices, count, x) ||
        !append_transfer(&plan, choices, count, "GTO", set) ||
        !append_transfer(&plan, choices, count, "LBL", clear) ||
        !restore_value(&plan, choices, count, x) ||
        !append_transfer(&plan, choices, count, "GTO", skip) ||
        !append_transfer(&plan, choices, count, "LBL", set))
      return false;
  }
  *spare = labels;
  strcpy(skip_label, skip);
  *steps = plan;
  return true;
}
