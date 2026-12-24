/* SPDX-License-Identifier: GPL-2.0-or-later */
/* ROM state at a user instruction fetch. Classic X is in M and Woodstock X
   in B at these sites. The ROM retains its own PC and private return state. */
enum { LOCK_VALUES = 14 };
typedef struct {
  uint64_t values[LOCK_VALUES], returns;
  unsigned line, flags, angle_mode;
  bool lift;
} lockstep_state;

typedef struct {
  lockstep_state frames[TRACE_MAX];
  const uint8_t *live;
  unsigned size, flags;
  int operand, end, last;
  bool number, full, verbose;
} lockstep_trace;

typedef enum {
  REPLAY_NONE, REPLAY_MATCH, REPLAY_ROUNDING, REPLAY_EDGE, REPLAY_DIFFERENT, REPLAY_UNKNOWN
} replay_status;
typedef struct {
  replay_status status;
  unsigned steps, word;
  uint64_t difference, source, target, input_x, input_y;
  const char *cause;
} replay_result;

typedef struct {
  const lockstep_trace *source;
  const trial *reference;
  replay_result result;
  unsigned at, angle_mode;
  int last;
  bool number, rounded;
  double largest;
} replay_state;

static const char *replay_name(replay_status status) {
  static const char *const names[] = {"", "match", "rounding", "arithmetic edge", "step differs", "incomplete"};
  return names[status];
}

static unsigned lockstep_used_flags(const source_command commands[WORDS]) {
  unsigned flags = 0;
  for (int i = 0; i < WORDS; i++) {
    const char *name = commands[i].name;
    const char *digit = (!strncmp(name, "FS?", 3) || !strncmp(name, "FC?", 3)) ? name + 3 : "";
    if (*digit == '1' || *digit == '2') flags |= 1u << (*digit - '1');
  }
  return flags;
}

static lockstep_state lockstep_read(trial *run, unsigned line, bool fetched) {
  lockstep_state state = {.line = line};
  state.values[0] = cpu(run->app, fetched ? (run->hp65 ? "m" : "b") : "c");
  state.values[1] = cpu(run->app, run->hp65 ? "d" : "y");
  state.values[2] = cpu(run->app, run->hp65 ? "e" : "z");
  state.values[3] = cpu(run->app, run->hp65 ? "f" : "t");
  state.values[4] = run->hp65 ? ram(run->app, 0) : cpu(run->app, "m2");
  for (int i = 1; i <= 9; i++) state.values[i + 4] = ram(run->app, storage_address(run, i));
  if (run->hp65) {
    /* At the program-fetch site C[0] is 0 for RAD, 1 for DEG, 2 for GRD. */
    unsigned angle = cpu(run->app, "c") & 15;
    state.angle_mode = angle < 2 ? 1 - angle : angle;
    uint64_t flags = cpu(run->app, "hp65_flags");
    state.flags = ((flags >> 4) & 1) | ((flags >> 5) & 2);
    state.lift = (flags & 2) != 0;
    /* The marker is the continuation in source word coordinates. */
    if (cpu(run->app, "hp65_length") == 103) {
      sim_t *sim = run->app->sim;
      chip_t *chip = sim_get_next_chip(sim, NULL);
      int reg = sim_find_register(sim, chip, "hp65_program");
      for (int i = 1; reg >= 0 && i < 103; i++) {
        uint64_t word;
        if (!sim_read_register(sim, chip, reg, i, &word)) break;
        if (word == 61) { state.returns = (unsigned)(i - 1); break; }
      }
    }
  } else {
    uint64_t flags = ram(run->app, 0x3e);
    state.flags = ((flags >> 8) & 1) | ((flags >> 11) & 2);
    state.lift = (cpu(run->app, "s") & 0x200) != 0;
    state.returns = (ram(run->app, 0x3d) >> 12) & UINT64_C(0xfffffffff);
  }
  return state;
}

static unsigned return_word(const np_program *program, unsigned pointer) {
  unsigned reg = pointer & 255, byte = (pointer >> 8) & 15;
  if (!pointer || reg > 0x2f || byte >= 7) return 0;
  unsigned step = (0x2f - reg)*7 + 7 - byte;
  return step <= (unsigned)program->count ? (unsigned)program->step[step - 1].line : 0;
}

static bool project_return(trial *run, unsigned source_return) {
  uint64_t control = ram(run->app, 0x3d);
  unsigned saved = (control >> 12) & 0xfff;
  if (!source_return || return_word(run->program, saved) != source_return)
    return true;
  /* A regular GSB saves the caller's mapped program address. Encode
     that return address in the target register while preserving any
     outer adapter frames and the running PC. */
  unsigned index = (0x2f - (saved & 255))*7 + 6 - (saved >> 8);
  uint64_t translated = ((6 - index % 7) << 8) | (0x2f - index / 7);
  uint64_t value = (control & ~UINT64_C(0xfff000)) | (translated << 12);
  return sim_write_ram(run->app->sim, 0x3d, &value);
}

static bool lockstep_write(trial *run, const lockstep_state *state, unsigned flags) {
  static const char *const registers[] = {"b", "y", "z", "t", "m2"};
  sim_t *sim = run->app->sim;
  chip_t *chip = sim_get_next_chip(sim, NULL);
  for (int i = 0; i < LOCK_VALUES; i++) {
    uint64_t value = state->values[i];
    if (zero(value)) value = 0;
    if (i < 5 && !isfinite(number(value))) return false;
    if (i < 5) {
      int reg = sim_find_register(sim, chip, (char *)registers[i]);
      if (reg < 0 || !sim_write_register(sim, chip, reg, 0, &value)) return false;
    } else if (!sim_write_ram(sim, storage_address(run, i - 4), &value)) return false;
  }
  if (flags) {
    uint64_t mask = ((flags & 1) << 8) | ((flags & 2) << 11);
    unsigned selected = state->flags & flags;
    uint64_t value = (ram(run->app, 0x3e) & ~mask) | ((selected & 1) << 8) | ((selected & 2) << 11);
    if (!sim_write_ram(sim, 0x3e, &value)) return false;
  }
  /* Classic F1 gates stack lift at den12. Woodstock uses S9. */
  int status = sim_find_register(sim, chip, "s");
  uint64_t state_bits = (cpu(run->app, "s") & ~UINT64_C(0x200)) | (state->lift ? 0x200 : 0);
  if (status < 0 || !sim_write_register(sim, chip, status, 0, &state_bits)) return false;
  /* Tail jumps and private flags also implement source returns. Their
     actual successor must agree with the source at the next boundary. */
  return project_return(run, (unsigned)state->returns);
}

static bool lockstep_boundary(trial *run, int line, int *last, bool *number_open) {
  if (line <= 0 || line > WORDS) return false;
  const char *command = run->commands[line - 1].name;
  if (!strncmp(command, "LBL", 3) || !strcmp(command, "NOP")) return false;
  if (!run->hp65 && line == *last) return false;
  bool digit = (command[0] && !command[1] && strchr("0123456789.", command[0])) ||
      !strcmp(command, "EEX") || (*number_open && !strcmp(command, "CHS"));
  bool continued = *number_open && digit && *last > 0 &&
      line == *last + run->commands[*last - 1].width;
  *last = line;
  *number_open = digit;
  return !continued;
}

static void reset_source(trial *run) {
  lockstep_trace *trace = run->observer;
  trace->size = 0;
  trace->last = trace->operand = trace->end = 0;
  trace->number = trace->full = false;
  trace->flags = lockstep_used_flags(run->commands);
}

static void collect_source(trial *run, int line) {
  lockstep_trace *trace = run->observer;
  if (line < 1 || line > WORDS) return;
  if (line == trace->operand && line < trace->end) { trace->operand++; return; }
  trace->operand = line + 1;
  trace->end = line + run->commands[line - 1].width;
  if (!lockstep_boundary(run, line, &trace->last, &trace->number)) return;
  if (trace->size == TRACE_MAX) { trace->full = true; return; }
  trace->frames[trace->size++] = lockstep_read(run, (unsigned)line, true);
}

static unsigned arithmetic_outputs(const char *name) {
  size_t length = strlen(name);
  if (!strcmp(name, "R->P") || !strcmp(name, "R<-P")) return 3;
  if (approximate(name) || !strcmp(name, "LN") || !strcmp(name, "LOG") ||
      !strcmp(name, "INV") || !strcmp(name, "SQRT") || !strcmp(name, "X^2") ||
      strstr(name, "H.MS") || (length == 1 && strchr("+-*/", *name))) return 1;
  if (length == 5 && !strncmp(name, "STO", 3) && strchr("+-*/", name[3]) &&
      name[4] >= '1' && name[4] <= '9') return 1u << (name[4] - '1' + 5);
  return 0;
}

static bool reads_lift(const char *command) {
  return (command[0] && !command[1] && strchr("0123456789.", *command)) ||
      !strcmp(command, "EEX") || !strcmp(command, "PI") || !strcmp(command, "LASTX") ||
      !strncmp(command, "RCL", 3);
}

static bool within_accuracy(const char *name, unsigned field,
                            const lockstep_state *before, unsigned mode, uint64_t classic,
                            uint64_t topcat) {
  oracle_op op = oracle_command(name);
  if (op != ORACLE_COUNT)
    return oracle_agrees(op, field, before->values[0], before->values[1], mode, topcat);
  return near(classic, topcat);
}

static bool forward_arithmetic_edge(const char *name, const lockstep_state *before,
                                    unsigned mode, const lockstep_state *after, bool source_error) {
  long double x = decimal_word(before->values[0]), y = decimal_word(before->values[1]), answer;
  oracle_op op = oracle_command(name);
  if (!isfinite(x) || !isfinite(y) || op == ORACLE_RP || op == ORACLE_PR) return false;
  if (op == ORACLE_POWER && ((!y && source_error) || (y < 0 && x == truncl(x)))) {
    if (oracle_agrees(op, 0, before->values[0], before->values[1], mode, after->values[0]))
      return true;
  }
  if (op < ORACLE_HMS) answer = oracle_value(op, 0, x, y, mode);
  else if (!strcmp(name, "/") && x) answer = y/x;
  else if (!strcmp(name, "INV") && x) answer = 1/x;
  else if (!strcmp(name, "X^2")) answer = x*x;
  else if (!strcmp(name, "*")) answer = x*y;
  else return false;
  if (!isfinite(answer)) return false;
  /* Round a nonzero result outside the ROM's exponent range to zero.
     Do not confuse an undefined operation with underflow. */
  return ((answer && fabsl(answer) < 1e-99L) ||
          (answer == 0 && (op == ORACLE_EXP || op == ORACLE_EXP10 || (op == ORACLE_POWER && y)))) &&
      zero(after->values[0]);
}

static void compare_block(trial *run, replay_state *check,
                          const lockstep_state *expected, const lockstep_state *actual) {
  const lockstep_state *before = &check->source->frames[check->at - 1];
  const char *command = run->commands[before->line - 1].name;
  unsigned approximate_bits = arithmetic_outputs(command);
  bool scratch = (command[0] == 'X' && strstr(command, ":SKIP2")) ||
      (arithmetic_outputs(command) == 3 || strstr(command, "SIN") ||
       strstr(command, "COS") || strstr(command, "TAN"));
  unsigned live = run->register_reads | (check->source->live[before->line - 1] & 31u) | 1u;
  if (scratch) live &= ~(1u << 13);
  uint64_t differences = 0;
  if (oracle_command(command) <= ORACLE_PR && before->angle_mode != check->angle_mode)
    differences |= 1u << 18;
  bool precision_only = !differences;
  if ((expected->flags ^ actual->flags) & check->source->flags) differences |= 1u << LOCK_VALUES;
  if (expected->line && expected->lift != actual->lift &&
      reads_lift(run->commands[expected->line - 1].name) &&
      (check->source->live[expected->line - 1] & 14u)) differences |= 1u << 17;
  if (check->source->verbose) {
    fprintf(stderr, "block\t%s\t%u\t%s\t%u\t%" PRIx64 "/%" PRIx64,
            run->program->model, before->line, command, expected->line,
            before->returns, actual->returns);
    for (int i = 0; i < LOCK_VALUES; i++)
      fprintf(stderr, "\t%014" PRIx64 "/%014" PRIx64 "/%014" PRIx64,
              before->values[i], expected->values[i], actual->values[i]);
    fputc('\n', stderr);
  }
  for (int i = 0; i < LOCK_VALUES; i++) {
    uint64_t a = expected->values[i], b = actual->values[i];
    if (!(live & (1u << i)) || a == b || (zero(a) && zero(b))) continue;
    if ((approximate_bits & (1u << i)) && within_accuracy(command, (unsigned)i, before, check->angle_mode, a, b)) {
      double x = number(a), y = number(b);
      double relative = fabs(x - y) / fmax(fabs(x), fabs(y));
      if (relative > check->largest) {
        check->largest = relative;
        check->result.word = before->line;
        check->result.source = a;
        check->result.target = b;
        check->result.input_x = before->values[0];
        check->result.input_y = before->values[1];
      }
      check->rounded = true;
      continue;
    }
    if (!differences) { check->result.source = a; check->result.target = b; }
    differences |= 1u << i;
    precision_only &= (approximate_bits & (1u << i)) != 0;
  }
  if (differences) {
    check->result.word = before->line;
    check->result.difference = differences;
    check->result.input_x = before->values[0];
    check->result.input_y = before->values[1];
    /* If only an arithmetic result differs and the known error bound
       cannot explain it, preserve the evidence without claiming a
       control, storage or stack fault. */
    check->result.status = precision_only && !(differences & ((1u << LOCK_VALUES) | (1u << 17))) ?
        REPLAY_UNKNOWN : REPLAY_DIFFERENT;
    if (check->result.status == REPLAY_UNKNOWN)
      check->result.cause = "Math result outside the measured accuracy";
    else if (differences & (1u << 18))
      check->result.cause = "Calculators used different angle units";
    else if (differences & (1u << 17))
      check->result.cause = "The calculators would handle the next number entry differently";
    else if (differences & (1u << LOCK_VALUES))
      check->result.cause = "A program flag differs";
    else if (differences & ~31u)
      check->result.cause = "A stored register value differs";
    else
      check->result.cause = "A stack value differs";
  } else {
    check->result.steps++;
  }
}

static void record_stop(replay_state *check, const lockstep_state *before, const char *cause) {
  check->result.word = before->line;
  check->result.input_x = before->values[0];
  check->result.input_y = before->values[1];
  check->result.source = check->result.target = 0;
  check->result.cause = cause;
}

static bool record_forward_edge(trial *run, replay_state *check, const lockstep_state *before,
                                const lockstep_state *actual) {
  bool source_error = error_display(check->reference->display);
  /* Classic also stops with a numeric zero on some arithmetic faults,
     without leaving the blinking Error state visible to the runner. */
  if (check->at != check->source->size || !check->reference->complete ||
      (!source_error && !zero(check->reference->values[0])) ||
      !forward_arithmetic_edge(run->commands[before->line - 1].name,
                               before, check->angle_mode, actual, source_error))
    return false;
  record_stop(check, before, "HP-65 stopped and the target computed the expected value");
  check->result.status = REPLAY_EDGE;
  check->result.difference = 0;
  check->result.source = 0;
  check->result.target = actual->values[0];
  return true;
}

static void observe_target(trial *run, int line) {
  replay_state *check = run->observer;
  if (check->result.status || !lockstep_boundary(run, line, &check->last, &check->number)) return;
  const lockstep_trace *source = check->source;
  if (check->at == source->size || (unsigned)line != source->frames[check->at].line) {
    if (!check->at) {
      check->result.status = REPLAY_UNKNOWN;
      check->result.cause = "First instruction differs";
      return;
    }
    const lockstep_state *before = &source->frames[check->at - 1];
    lockstep_state actual = lockstep_read(run, (unsigned)line, true);
    if (record_forward_edge(run, check, before, &actual)) return;
    record_stop(check, before, "Next instruction differs");
    check->result.status = REPLAY_DIFFERENT;
    check->result.difference = UINT64_C(1) << 15;
    check->result.source = check->at < source->size ? source->frames[check->at].line : 0;
    check->result.target = (unsigned)line;
    return;
  }
  const lockstep_state *expected = &source->frames[check->at];
  if (check->at) {
    lockstep_state actual = lockstep_read(run, (unsigned)line, true);
    compare_block(run, check, expected, &actual);
  }
  if (!check->result.status) {
    /* Register and RAM writes mark an edit in the debugger. Preserve
       the current fetch so that execute() still waits for the ROM's
       actual program stop when an instruction spans a polling interval. */
    sim_debug_record *debug = sim_record_current(run->app->sim);
    sim_program_position step = debug->current_step;
    uint64_t cycle = debug->fetch_cycle;
    bool executing = debug->program_executing;
    bool written = lockstep_write(run, expected, source->flags);
    debug->current_step = step;
    debug->fetch_cycle = cycle;
    debug->program_executing = executing;
    if (!written) {
      check->result.status = REPLAY_UNKNOWN;
      check->result.cause = "Could not copy the HP-65 state";
    }
  }
  check->angle_mode = target_angle_mode(run);
  check->at++;
}

static replay_result replay_target(const lockstep_trace *source, trial *reference, trial *target) {
  replay_state check = {.source = source, .reference = reference};
  if (!source->size || source->full)
    return (replay_result){.status = REPLAY_UNKNOWN, .cause = source->full ?
        "HP-65 instruction recording limit" : "HP-65 reached no executable instruction"};
  snapshot after;
  if (!checkpoint(target, &after, false))
    return (replay_result){.status = REPLAY_UNKNOWN, .cause = "Could not save the target state"};
  trial replay = *target;
  replay.entry = NULL;
  replay.observer = &check;
  replay.observe = observe_target;
  bool ran = checkpoint(&replay, target->entry, true) && execute(&replay, "", target->key, false);
  if (!checkpoint(target, &after, true) || !ran)
    return (replay_result){.status = REPLAY_UNKNOWN, .cause = "Could not run the target replay"};
  if (check.result.status) return check.result;
  if (!check.at)
    return (replay_result){.status = REPLAY_UNKNOWN, .cause = "Target reached no executable instruction"};
  const lockstep_state *before = &source->frames[check.at - 1];
  bool source_error = error_display(reference->display), target_error = error_display(replay.display);
  lockstep_state actual = {.flags = replay.flags};
  memcpy(actual.values, replay.values, sizeof actual.values);
  if (!target_error && replay.complete && record_forward_edge(&replay, &check, before, &actual))
    return check.result;
  if (target_error && !source_error && reference->complete) {
    record_stop(&check, before, "Target stopped with Error where the HP-65 continued");
    check.result.status = REPLAY_DIFFERENT;
    check.result.difference = UINT64_C(1) << 16;
    check.result.source = reference->values[0];
    check.result.target = actual.values[0];
  } else if (!reference->complete || !replay.complete) {
    record_stop(&check, before, "Execution limit reached");
    check.result.status = REPLAY_UNKNOWN;
  } else if (check.at != source->size) {
    record_stop(&check, before, "Target stopped with HP-65 instructions left to compare");
    check.result.status = REPLAY_UNKNOWN;
  } else if (source_error != target_error) {
    record_stop(&check, before, "Could not verify the result after an HP-65 error");
    check.result.status = REPLAY_UNKNOWN;
    check.result.difference = UINT64_C(1) << 16;
  } else if (source_error && target_error) {
    check.result.status = check.rounded ? REPLAY_ROUNDING : REPLAY_MATCH;
  } else {
    lockstep_state expected = {.flags = reference->flags};
    memcpy(expected.values, reference->values, sizeof expected.values);
    compare_block(&replay, &check, &expected, &actual);
    if (!check.result.status) {
      if (reference->stop != replay.stop) {
        record_stop(&check, before, "Calculators stopped at different instructions");
        check.result.status = REPLAY_UNKNOWN;
        check.result.source = reference->stop;
        check.result.target = replay.stop;
      } else {
        check.result.status = check.rounded ? REPLAY_ROUNDING : REPLAY_MATCH;
      }
    }
  }
  return check.result;
}
