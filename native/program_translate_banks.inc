/* SPDX-License-Identifier: GPL-2.0-or-later */

enum { PRIMARY_BANK = 1, SECONDARY_BANK = 2, BOTH_BANKS = 3 };
enum { BANK_RETURN_BITS = 10, BANK_STATE_LIMIT = 8192 };

typedef struct {
  uint64_t seen[BANK_STATE_LIMIT];
  uint64_t queue[BANK_STATE_LIMIT / 2];
  size_t end;
} bank_work;

static bool follow_bank(bank_work *work, unsigned step, uint64_t returns, unsigned bank) {
  uint64_t state = ((returns << BANK_RETURN_BITS) | step) * 2 + (bank == SECONDARY_BANK);
  uint64_t key = state + 1;
  size_t index = ((key ^ (key >> 19) ^ (key >> 9)) * UINT64_C(2654435761)) % BANK_STATE_LIMIT;
  while (work->seen[index] && work->seen[index] != key)
    index = (index + 1) % BANK_STATE_LIMIT;
  if (work->seen[index]) return true;
  if (work->end == sizeof work->queue / sizeof work->queue[0]) return false;
  work->seen[index] = key;
  work->queue[work->end++] = state;
  return true;
}

static bool bank_keyboard_entries(bank_work *work, const flow_step flow[], int count, unsigned bank) {
  if (!follow_bank(work, 0, 0, bank)) return false;
  for (int i = 0; i < count; i = flow[i].next)
    if (!strncmp(flow[i].name, "LBL", 3) && flow[i].name[3] && !flow[i].name[4] &&
        strchr("ABCDEabcde", flow[i].name[3]) && !follow_bank(work, i, 0, bank))
      return false;
  return true;
}

/* Follow actual return addresses. Seeding just the initial bank at every
   entry misses a later letter-key run or R/S with the banks exchanged. */
static bool topcat_bank_states(const flow_step flow[], int count, unsigned char bank_at[],
                               unsigned *keyboard_banks) {
  bank_work *work = calloc(1, sizeof *work);
  if (!work) return false;
  const unsigned mask = (1u << BANK_RETURN_BITS) - 1;
  *keyboard_banks = PRIMARY_BANK;
  bool ok = bank_keyboard_entries(work, flow, count, PRIMARY_BANK);
  for (size_t head = 0; ok && head < work->end; head++) {
    uint64_t state = work->queue[head];
    unsigned bank = state & 1 ? SECONDARY_BANK : PRIMARY_BANK;
    int at = (state >> 1) & mask;
    uint64_t returns = state >> (BANK_RETURN_BITS + 1);
    if (!flow[at].next) {
      ok = false;
      break;
    }
    bank_at[at] |= bank;
    const char *name = flow[at].name;
    int next = flow[at].next;
    bool call = !strncmp(name, "GSB", 3);
    if (call || !strncmp(name, "GTO", 3)) {
      int destination = flow_destination(flow, count, at, false);
      if (destination < 0 || (call && (returns >> (2 * BANK_RETURN_BITS)))) {
        ok = false;
        break;
      }
      if (call) returns = (returns << BANK_RETURN_BITS) | (next + 1);
      ok = follow_bank(work, destination, returns, bank);
      continue;
    }
    if (!strcmp(name, "P<>S")) bank ^= BOTH_BANKS;
    bool returned = !strcmp(name, "RTN");
    if (returned && returns) {
      next = (returns & mask) - 1;
      returns >>= BANK_RETURN_BITS;
    }
    bool stop = (returned && !(state >> (BANK_RETURN_BITS + 1))) || !strcmp(name, "R/S") || next == count;
    if (stop && !(*keyboard_banks & bank)) {
      *keyboard_banks |= bank;
      ok = bank_keyboard_entries(work, flow, count, bank);
    }
    if (ok) ok = follow_bank(work, next % count, returns, bank);
    if (ok && skips_instruction(name))
      ok = follow_bank(work, (next + 1) % count, returns, bank);
  }
  free(work);
  return ok;
}

/* A flag written by the listing survives an ordinary stop. Flag 3 can
   also change through keyboard input, so a pause or stop invalidates it. */
static bool topcat_sets_flag(const flow_step flow[], int count, unsigned flag, bool initialized) {
  bank_work *work = calloc(1, sizeof *work);
  if (!work) return false;
  const unsigned mask = (1u << BANK_RETURN_BITS) - 1;
  bool ok = bank_keyboard_entries(work, flow, count, initialized ? SECONDARY_BANK : PRIMARY_BANK);
  for (size_t head = 0; ok && head < work->end; head++) {
    uint64_t state = work->queue[head];
    unsigned known = state & 1 ? SECONDARY_BANK : PRIMARY_BANK;
    int at = (state >> 1) & mask;
    uint64_t returns = state >> (BANK_RETURN_BITS + 1);
    const char *name = flow[at].name;
    int next = flow[at].next;
    if (!next) { ok = false; break; }
    unsigned operand;
    flag_op op = topcat_flag(name, &operand);
    if (op && operand == flag) {
      if (op == FLAG_TEST && known == PRIMARY_BANK) { ok = false; break; }
      known = SECONDARY_BANK;
    }
    bool call = !strncmp(name, "GSB", 3);
    if (call || !strncmp(name, "GTO", 3)) {
      int destination = flow_destination(flow, count, at, false);
      ok = destination >= 0 && destination < count && !(call && returns >> (2 * BANK_RETURN_BITS));
      if (ok) {
        if (call) returns = (returns << BANK_RETURN_BITS) | (next + 1);
        ok = follow_bank(work, destination, returns, known);
      }
      continue;
    }
    if (!strcmp(name, "RTN") && returns) {
      next = (returns & mask) - 1;
      returns >>= BANK_RETURN_BITS;
    } else if (!strcmp(name, "CLREG") ||
               (flag == 3 && (!strcmp(name, "RTN") || !strcmp(name, "R/S") ||
                              !strcmp(name, "PSE") || shows_x(name) || shows_stack(name)))) {
      known = PRIMARY_BANK;
    }
    ok = follow_bank(work, next % count, returns, known);
    if (ok && skips_instruction(name))
      ok = follow_bank(work, (next + 1) % count, returns, known);
  }
  free(work);
  return ok;
}

static bool bank_statistics(const char *name) {
  register_use use = {0};
  inspect_registers(name, NULL, 1, &use);
  return use.statistics;
}

/* The statistics ROM uses physical S4 through S9. P<>S exchanges the
   values in those registers with R4 through R9, including the sums. */
static int bank_register(int reg, unsigned bank) {
  if (bank == SECONDARY_BANK) {
    if (reg < 10) return SECONDARY_REGISTERS + reg;
    if (reg >= SECONDARY_REGISTERS) return reg - SECONDARY_REGISTERS;
  }
  return reg;
}

typedef struct {
  unsigned char state[NP_PROG_MAX_STEPS];
  unsigned stats_bank;
  unsigned pairs;
  uint64_t used;
  bool swaps;
  bool resolved;
  bool drop_index;
} bank_plan;

/* Track small exact integers. Values outside this range, fractional
   arithmetic and unsupported stack operations lose their precision. */
enum { SELECTOR_LIMIT = 1000000, SELECTOR_UNKNOWN = SELECTOR_LIMIT + 1 };
typedef enum { ENTRY_CLOSED, ENTRY_AFTER_ENTER, ENTRY_INTEGER, ENTRY_UNKNOWN } selector_entry;
typedef struct {
  uint64_t destination;
  int x, y, index;
  selector_entry entry;
} selector_state;

typedef struct {
  selector_state queue[BANK_STATE_LIMIT / 2];
  unsigned seen[BANK_STATE_LIMIT];
  unsigned end;
} selector_work;

static bool follow_selector(selector_work *work, unsigned step, uint64_t returns,
                            selector_state state) {
  state.destination = (returns << BANK_RETURN_BITS) | step;
  uint64_t key = state.destination ^ (state.destination >> 20);
  key = key * 31 + state.x;
  key = key * 31 + state.y;
  key = key * 31 + state.index;
  size_t bucket = (key * 31 + state.entry) % BANK_STATE_LIMIT;
  while (work->seen[bucket]) {
    const selector_state *seen = &work->queue[work->seen[bucket] - 1];
    if (seen->destination == state.destination && seen->x == state.x && seen->y == state.y &&
        seen->index == state.index && seen->entry == state.entry) return true;
    bucket = (bucket + 1) % BANK_STATE_LIMIT;
  }
  if (work->end == sizeof work->queue / sizeof work->queue[0]) return false;
  work->queue[work->end++] = state;
  work->seen[bucket] = work->end;
  return true;
}

static int selector_integer(int64_t value) {
  return value < -SELECTOR_LIMIT || value > SELECTOR_LIMIT ? SELECTOR_UNKNOWN : (int)value;
}

static int selector_arithmetic(char op, int y, int x) {
  if (x == SELECTOR_UNKNOWN || y == SELECTOR_UNKNOWN) return SELECTOR_UNKNOWN;
  switch (op) {
    case '+': return selector_integer((int64_t)y + x);
    case '-': return selector_integer((int64_t)y - x);
    case '*': return selector_integer((int64_t)y * x);
    case '/': return x && y % x == 0 ? y / x : SELECTOR_UNKNOWN;
  }
  return SELECTOR_UNKNOWN;
}

static bool topcat_indirect_data(const char *name) {
  return strstr(name, "(I)") || indirect_store_arithmetic(name);
}

static int topcat_selector_register(int index) {
  int reg = abs(index);
  if (reg > INDEX_REGISTER) return -1;
  return reg >= 10 && reg < LETTER_REGISTERS ? SECONDARY_REGISTERS + reg - 10 : reg;
}

static void apply_selector_step(selector_state *state, const char *name, int reg) {
  int x = state->x, y = state->y;
  selector_entry entry = state->entry;
  if (isdigit((unsigned char)name[0]) && !name[1]) {
    state->x = (entry == ENTRY_CLOSED || entry == ENTRY_AFTER_ENTER) ? name[0] - '0' :
               entry == ENTRY_INTEGER && x != SELECTOR_UNKNOWN ?
               selector_integer((int64_t)x * 10 + (x < 0 ? -1 : 1) * (name[0] - '0')) :
               SELECTOR_UNKNOWN;
    if (entry != ENTRY_INTEGER && entry != ENTRY_AFTER_ENTER) state->y = SELECTOR_UNKNOWN;
    state->entry = entry == ENTRY_UNKNOWN ? ENTRY_UNKNOWN : ENTRY_INTEGER;
    return;
  }
  if (!strcmp(name, "CHS")) {
    state->x = x == SELECTOR_UNKNOWN || (entry == ENTRY_INTEGER && !x) ? SELECTOR_UNKNOWN : -x;
    return;
  }
  if (printer_spacing(name)) return;
  state->entry = ENTRY_CLOSED;
  if (number_entry_step(name)) {
    state->entry = ENTRY_UNKNOWN;
    state->x = state->y = SELECTOR_UNKNOWN;
  } else if (!strcmp(name, "STOI") || (reg == INDEX_REGISTER && !strcmp(name, "STO(I)"))) {
    state->index = x;
  } else if (reg == INDEX_REGISTER && indirect_store_arithmetic(name)) {
    state->index = selector_arithmetic(name[3], state->index, x);
  } else if (!strcmp(name, "RCLI") || (reg == INDEX_REGISTER && !strcmp(name, "RCL(I)"))) {
    state->x = state->index;
    state->y = SELECTOR_UNKNOWN;
  } else if (!strcmp(name, "X<>I")) {
    state->x = state->index;
    state->index = x;
  } else if (!strcmp(name, "CLREG")) {
    state->index = 0;
  } else if (!strcmp(name, "ISZI") || !strcmp(name, "DSZI")) {
    state->index = selector_arithmetic(name[0] == 'I' ? '+' : '-', state->index, 1);
  } else if (!strcmp(name, "CLX")) {
    state->x = 0;
  } else if (!strcmp(name, "ENTER")) {
    state->y = x;
    state->entry = ENTRY_AFTER_ENTER;
  } else if (!strcmp(name, "X<>Y")) {
    state->x = y;
    state->y = x;
  } else if (name[0] && !name[1] && strchr("+-*/", name[0])) {
    state->x = selector_arithmetic(name[0], y, x);
    state->y = SELECTOR_UNKNOWN;
  } else if (label_instruction(name) || !strncmp(name, "GTO", 3) || !strncmp(name, "GSB", 3) ||
             !strcmp(name, "RTN") || !strncmp(name, "STO", 3) || strchr(name, '?') ||
             !strcmp(name, "P<>S")) {
    /* These operations leave the values already on the stack intact. */
  } else {
    state->entry = enables_lift(name) ? ENTRY_CLOSED : ENTRY_UNKNOWN;
    state->x = state->y = SELECTOR_UNKNOWN;
  }
}

/* In the tracked range an integral counter skips exactly at zero.
   Known comparisons also remove paths that the ROM cannot take. */
static int selector_test(const char *name, selector_state state) {
  if (!strcmp(name, "ISZI") || !strcmp(name, "DSZI"))
    return state.index == SELECTOR_UNKNOWN ? -1 : state.index != 0;
  if (state.x == SELECTOR_UNKNOWN) return -1;
  if (!strcmp(name, "X=0?")) return state.x == 0;
  if (!strcmp(name, "X!=0?")) return state.x != 0;
  if (!strcmp(name, "X>0?")) return state.x > 0;
  if (!strcmp(name, "X<0?")) return state.x < 0;
  if (state.y == SELECTOR_UNKNOWN) return -1;
  if (!strcmp(name, "X=Y?")) return state.x == state.y;
  if (!strcmp(name, "X!=Y?")) return state.x != state.y;
  if (!strcmp(name, "X>Y?")) return state.x > state.y;
  if (!strcmp(name, "X<=Y?")) return state.x <= state.y;
  return -1;
}

/* Explore from fresh keyboard entries and across stops and real return
   addresses. A direct operand is safe only if every path selects the
   same physical register. The bounded work list also limits loops
   that generate a different selector each time around. */
typedef enum { INDEX_RESOLVED, INDEX_UNPROVEN, INDEX_VARIES, INDEX_OUT_OF_RANGE,
               INDEX_INDIRECT_COUNTER } index_resolution;

static index_resolution resolve_bank_indices(const flow_step flow[], int count, int indices[],
                                             bool allow_multiple, int *unresolved_step) {
  selector_work *work = calloc(1, sizeof *work);
  if (!work) return INDEX_UNPROVEN;
  const unsigned mask = (1u << BANK_RETURN_BITS) - 1;
  const selector_state keyboard = {.x = SELECTOR_UNKNOWN, .y = SELECTOR_UNKNOWN,
                                  .index = SELECTOR_UNKNOWN, .entry = ENTRY_UNKNOWN};
  bool ok = follow_selector(work, 0, 0, keyboard);
  for (int i = 0; i < count; i = flow[i].next) {
    indices[i] = -1;
    if (label_instruction(flow[i].name) && flow[i].name[3] && !flow[i].name[4] &&
        strchr("ABCDEabcde", flow[i].name[3]))
      ok = ok && follow_selector(work, i, 0, keyboard);
  }
  index_resolution issue = INDEX_UNPROVEN;
  for (unsigned head = 0; ok && head < work->end; head++) {
    selector_state state = work->queue[head];
    int at = state.destination & mask;
    uint64_t returns = state.destination >> BANK_RETURN_BITS;
    const char *name = flow[at].name;
    int next = flow[at].next, reg = -1;
    if (!next) {
      ok = false;
      break;
    }
    if (topcat_indirect_data(name)) {
      *unresolved_step = at + 1;
      reg = topcat_selector_register(state.index);
      if (state.index == SELECTOR_UNKNOWN) break;
      if (reg < 0) { issue = INDEX_OUT_OF_RANGE; break; }
      if (!strcmp(name, "DSZ(I)") || !strcmp(name, "ISZ(I)")) {
        issue = INDEX_INDIRECT_COUNTER;
        break;
      }
      if (indices[at] == -1) indices[at] = reg;
      if (indices[at] != reg) {
        if (!allow_multiple) { issue = INDEX_VARIES; break; }
        indices[at] = -2;
      }
      *unresolved_step = 0;
    }
    apply_selector_step(&state, name, reg);
    bool call = !strncmp(name, "GSB", 3);
    if (call || !strncmp(name, "GTO", 3)) {
      int destination = flow_destination(flow, count, at, false);
      ok = destination >= 0 && destination < count && !(call && returns >> (2 * BANK_RETURN_BITS));
      if (ok) {
        if (call) returns = (returns << BANK_RETURN_BITS) | (next + 1);
        ok = follow_selector(work, destination, returns, state);
      }
      continue;
    }
    if (!strcmp(name, "RTN") && returns) {
      next = (returns & mask) - 1;
      returns >>= BANK_RETURN_BITS;
    } else if (!strcmp(name, "RTN") || !strcmp(name, "R/S") ||
               !strcmp(name, "PSE") || shows_x(name) || shows_stack(name)) {
      state = keyboard;
    }
    bool skips = skips_instruction(name);
    int test = skips ? selector_test(name, state) : 1;
    if (test != 0)
      ok = follow_selector(work, next % count, returns, next == count ? keyboard : state);
    if (ok && test != 1)
      ok = follow_selector(work, (next + 1) % count, returns, state);
  }
  free(work);
  if (*unresolved_step || !ok) return issue;
  for (int i = 0; i < count; i = flow[i].next)
    if (topcat_indirect_data(flow[i].name) && indices[i] == -1) {
      *unresolved_step = i + 1;
      return INDEX_UNPROVEN;
    }
  return INDEX_RESOLVED;
}

static int bank_operand(const char *name, int indexed, size_t *prefix) {
  if (indexed < 0) return numbered_operand(name, prefix);
  *prefix = indirect_store_arithmetic(name) ? 4 : 3;
  return indexed;
}

static bool plan_bank_states(const np_program *program, const flow_step flow[],
                             const register_use *use, const int *indices, bank_plan *bank, np_prog_report *report) {
  if (use->indirect && !indices) {
    snprintf(report->message, sizeof report->message,
             "Bank exchange with indirect data access needs the active register contents at run time.");
    return false;
  }
  unsigned keyboard_banks = BOTH_BANKS;
  bool known = topcat_bank_states(flow, program->count, bank->state, &keyboard_banks);
  bank->swaps = !known;
  bank->resolved = known;
  /* Bit zero is STO. Once the indirect operands are fixed, discard a
     write-only I, while keeping any read or implicit use of its value. */
  bank->drop_index = indices && use->access[INDEX_REGISTER] == 1 &&
                     !use->index_counter && !use->indirect_branch;
  if (bank->drop_index)
    for (int i = 0; i < program->count; i = flow[i].next)
      if (indices[i] == INDEX_REGISTER) bank->drop_index = false;
  bank->stats_bank = program->keyboard_statistics ? keyboard_banks : 0;
  for (int i = 0; i < program->count; i = flow[i].next) {
    const char *name = flow[i].name;
    size_t prefix;
    int reg = bank_operand(name, indices ? indices[i] : -1, &prefix);
    if ((reg >= 0 && reg < 10) || reg >= SECONDARY_REGISTERS) {
      bank->pairs |= 1u << (reg >= SECONDARY_REGISTERS ? reg - SECONDARY_REGISTERS : reg);
      if (bank->state[i] == BOTH_BANKS) bank->swaps = true;
    }
    if (bank_statistics(name)) bank->stats_bank |= bank->state[i];
    if (!strcmp(name, "CLREG") && bank->state[i] == BOTH_BANKS) bank->swaps = true;
  }
  if (use->statistics) {
    bank->pairs |= 0x3f0;
    if (bank->stats_bank == BOTH_BANKS) bank->swaps = true;
    if (bank->swaps || !bank->stats_bank) bank->stats_bank = PRIMARY_BANK;
  }
  return true;
}

static bool allocate_banked_registers(const np_program *program, const char *target,
                                      const flow_step flow[], const register_use *use, const int *indices,
                                      const command *choices, size_t count, bank_plan *bank,
                                      int map[], uint64_t *occupied, np_prog_report *report) {
  const statistic_registers *layout = statistics_for(target);
  const statistic_registers *source = statistics_for(program->model);
  if (bank->drop_index && command_width(choices, count, "RCLI")) bank->drop_index = false;
  int limit = layout && layout->registers < LETTER_REGISTERS ? layout->registers : LETTER_REGISTERS;
  unsigned access[DATA_REGISTERS] = {0};
  for (int i = 0; i < program->count; i = flow[i].next) {
    size_t prefix;
    int indexed = indices ? indices[i] : -1;
    int reg = bank_operand(flow[i].name, indexed, &prefix);
    if (reg < 0 || (bank->drop_index && reg == INDEX_REGISTER)) continue;
    register_use instruction = {0};
    if (indexed >= 0) {
      char direct[MAX_NAME];
      direct_command(direct, flow[i].name, prefix, reg);
      inspect_registers(direct, NULL, 1, &instruction);
      instruction.access[reg] = instruction.access[reg < SECONDARY_REGISTERS ?
                                                  reg : reg - SECONDARY_REGISTERS];
    } else {
      inspect_registers(flow[i].name, NULL, 1, &instruction);
    }
    int physical = bank_register(reg, bank->swaps ? PRIMARY_BANK : bank->state[i]);
    access[physical] |= instruction.access[reg];
  }
  if (bank->swaps)
    for (int reg = 0; reg < 10; reg++)
      if (bank->pairs & (1u << reg)) {
        access[reg] |= 3;
        access[SECONDARY_REGISTERS + reg] |= 3;
      }
  /* First reserve the sums and any register carried by an implicit instruction. */
  uint64_t taken = 0;
  if (use->statistics) {
    for (int i = 0; i < STAT_SUMS; i++) {
      if (!layout || layout->sum[i] < 0) {
        snprintf(report->message, sizeof report->message,
                 "The target lacks this statistics accumulator needed after a bank exchange.");
        return false;
      }
      int reg = bank_register(source->sum[i], bank->stats_bank);
      map[reg] = layout->sum[i];
      taken |= UINT64_C(1) << layout->sum[i];
      if (access[reg] && !can_address(choices, count, access[reg], map[reg])) {
        snprintf(report->message, sizeof report->message,
                 "No free target register can serve the banked accumulator at R%d.", i);
        return false;
      }
    }
  }
  if (use->index_counter) taken |= UINT64_C(1) << INDEX_REGISTER;
  /* Retain existing primary numbers wherever they are usable. Assign the
     other bank from what remains, including real dotted target registers. */
  uint64_t placed = 0;
  if (use->statistics)
    for (int i = 0; i < STAT_SUMS; i++)
      placed |= UINT64_C(1) << bank_register(source->sum[i], bank->stats_bank);
  if (use->index_counter) placed |= UINT64_C(1) << INDEX_REGISTER;
  for (int reg = 0; reg < SECONDARY_REGISTERS; reg++) {
    uint64_t bit = UINT64_C(1) << reg;
    if (!access[reg] || (taken & bit)) continue;
    if (reg >= LETTER_REGISTERS && reg < INDEX_REGISTER && !strncmp(target, "15c", 3)) continue;
    if (can_address(choices, count, access[reg], reg)) {
      taken |= bit;
      placed |= bit;
    }
  }
  for (int reg = 0; reg < DATA_REGISTERS; reg++) {
    if (!access[reg] || (placed & (UINT64_C(1) << reg))) continue;
    int spare = 0;
    while (spare < limit && ((taken & (UINT64_C(1) << spare)) ||
           !can_address(choices, count, access[reg], spare))) spare++;
    if (spare == limit) {
      bool supported = false;
      for (int probe = 0; probe < limit; probe++)
        supported |= can_address(choices, count, access[reg], probe);
      snprintf(report->message, sizeof report->message, supported ?
               "There is no free target register for %s register %d." :
               "The target has no direct instruction for its use of %s register %d.",
               reg >= SECONDARY_REGISTERS ? "secondary" : "primary", reg % SECONDARY_REGISTERS);
      return false;
    }
    map[reg] = spare;
    taken |= UINT64_C(1) << spare;
  }
  for (int reg = 0; reg < DATA_REGISTERS; reg++)
    if (access[reg] || (placed & (UINT64_C(1) << reg))) bank->used |= UINT64_C(1) << reg;
  *occupied = taken;
  return true;
}

static bool append_bank_rotation(const command *choices, size_t count, command_sequence *body) {
  static const char *const rotate[] = {"RDOWN", "RDOWN", "RDOWN", "RDOWN"};
  return append_commands(body, choices, count, rotate, sizeof rotate / sizeof rotate[0]);
}

static bool plan_bank_exchange(const command *choices, size_t count, uint64_t occupied, int limit,
                               const bank_plan *bank, const int map[], command_sequence *body) {
  int saved = statistic_scratch(choices, count, limit, &occupied);
  if (saved < 0 || !add_register_command(body, choices, count, "STO", saved)) return false;
  int temporary = -1;
  for (int reg = 0; reg < 10; reg++) {
    if (!(bank->pairs & (1u << reg))) continue;
    int primary = map[reg], secondary = map[SECONDARY_REGISTERS + reg];
    if (!restore_value(body, choices, count, primary)) return false;
    char exchange[MAX_NAME];
    direct_command(exchange, "X<>", 3, secondary);
    if (find_command(choices, count, exchange)) {
      if (!add_register_command(body, choices, count, "X<>", secondary)) return false;
    } else {
      if (temporary < 0) temporary = statistic_scratch(choices, count, limit, &occupied);
      if (temporary < 0 || !add_register_command(body, choices, count, "STO", temporary) ||
          !restore_value(body, choices, count, secondary) ||
          !add_register_command(body, choices, count, "STO", primary) ||
          !restore_value(body, choices, count, temporary) ||
          !add_register_command(body, choices, count, "STO", secondary))
        return false;
      continue;
    }
    if (!add_register_command(body, choices, count, "STO", primary)) return false;
  }
  return restore_value(body, choices, count, saved);
}

static uint64_t bank_clear_registers(unsigned bank) {
  uint64_t fixed = ((UINT64_C(1) << SECONDARY_REGISTERS) - 1) &
                   ~((UINT64_C(1) << LETTER_REGISTERS) - 1);
  return fixed | (UINT64_C(0x3ff) << (bank == SECONDARY_BANK ? SECONDARY_REGISTERS : 0));
}

static bool plan_bank_clear(const command *choices, size_t count, uint64_t occupied, int limit,
                            const bank_plan *banks, unsigned bank, const int map[],
                            command_sequence *body) {
  uint64_t clear = banks->used & bank_clear_registers(bank);
  if (!clear) return append_bank_rotation(choices, count, body);
  int saved = statistic_scratch(choices, count, limit, &occupied);
  if (saved < 0 || !add_register_command(body, choices, count, "STO", saved) ||
      !append_named(body, choices, count, "CLX")) return false;
  for (int reg = 0; reg < DATA_REGISTERS; reg++)
    if ((clear & (UINT64_C(1) << reg)) &&
        !add_register_command(body, choices, count, "STO", map[reg])) return false;
  return restore_value(body, choices, count, saved);
}

/* A spare native flag can record the selected bank where a swap cannot
   fit, or the target has no sequence that can exchange register contents. */
static int spare_bank_flag(const flow_step flow[], int steps, const command *choices, size_t count) {
  unsigned used = 0;
  for (int i = 0; i < steps; i = flow[i].next) {
    unsigned flag;
    if (topcat_flag(flow[i].name, &flag) != FLAG_NONE) used |= 1u << flag;
  }
  for (int flag = 3; flag >= 0; flag--) {
    char set[] = {'S', 'F', (char)('0' + flag), 0};
    char clear[] = {'C', 'F', (char)('0' + flag), 0};
    if (!(used & (1u << flag)) && native_flag_test(choices, count, flag) &&
        command_width(choices, count, set) && command_width(choices, count, clear))
      return flag;
  }
  return -1;
}

static bool plan_bank_flag(const command *choices, size_t count, int flag, int reg,
                           const char *op, const int map[], slot_plan *labels,
                           command_sequence *body) {
  char alternate[4], finish[4];
  if (!allocate_label(labels, choices, count, '0', false, alternate) ||
      !allocate_label(labels, choices, count, '0', false, finish))
    return false;
  char set[] = {'S', 'F', (char)('0' + flag), 0};
  char clear[] = {'C', 'F', (char)('0' + flag), 0};
  if (reg < 0 && !append_bank_rotation(choices, count, body)) return false;
  return add_sequence(body, native_flag_test(choices, count, flag)) &&
         append_transfer(body, choices, count, "GTO", alternate) &&
         (reg < 0 ? append_named(body, choices, count, set) :
                    add_register_command(body, choices, count, op, map[reg])) &&
         append_transfer(body, choices, count, "GTO", finish) &&
         append_transfer(body, choices, count, "LBL", alternate) &&
         (reg < 0 ? append_named(body, choices, count, clear) :
                    add_register_command(body, choices, count, op, map[bank_register(reg, SECONDARY_BANK)])) &&
         append_transfer(body, choices, count, "LBL", finish);
}
