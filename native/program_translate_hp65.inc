/* SPDX-License-Identifier: GPL-2.0-or-later */
/* HP-65 branches count stored words, including the operands of prefixes.
   Keep those coordinates until every branch destination is known. */
typedef struct {
  const command *source, *target, *skip_branch, *take_branch, *entry, *save_x;
  int destination, skip, number_suffix, clear_entry_line, raw_next;
  unsigned contexts, live_after, angle_modes;
  bool main_path, inline_alt, resume, mark_call, clear_call_mark;
  char rejoin;
  char tail_entry, tail_after;
  const command *tail_target;
  char alias, number_join, local_label;
  bool clear_registers, clear_stack, dsz, tail_call, missing_goto, missing_call, hms_minus, number_prompt;
  bool clear_after_test, clear_before, index_at_entry, index_after_clear, raw_origin;
  unsigned octal;
} hp65_word;

static bool hp65_refuse(np_prog_report *report, int word, const char *reason) {
  report->first_bad_step = word;
  snprintf(report->message, sizeof report->message, "%s (step %d).", reason, word + 1);
  return false;
}

static bool hp65_number_word(const char *name) {
  return (name[0] && !name[1] && strchr("0123456789.", name[0])) ||
         !strcmp(name, "CHS") || !strcmp(name, "EEX");
}

static int hp65_number_end(const hp65_word *words, int start, int count) {
  while (start < count && words[start].main_path && hp65_number_word(words[start].source->name))
    start++;
  return start;
}

static bool hp65_other_entry(const hp65_word *words, int count, int destination, int from) {
  char alias = words[destination].alias;
  for (int i = 0; i < count; i++) {
    const hp65_word *word = &words[i];
    if (!word->source || i == from) continue;
    if (word->skip == destination || word->destination == destination) return true;
    if (alias && (word->tail_after == alias ||
                  word->number_join == alias || word->rejoin == alias)) return true;
  }
  return false;
}

static char hp65_private_label(unsigned *used) {
  static const char names[] = "abcde0123456789";
  for (unsigned i = 0; i < sizeof names - 1; i++) {
    if (*used & (1u << i)) continue;
    *used |= 1u << i;
    return names[i];
  }
  return 0;
}

static const command *hp65_label_command(const command *catalog, size_t count,
                                         const char *operation, char label) {
  char name[5];
  snprintf(name, sizeof name, "%.3s%c", operation, label);
  return find_command(catalog, count, name);
}

static int hp65_label_word(const hp65_word *words, int count, int start, char label) {
  for (int i = start, checked = 0; checked < count; checked++, i = (i + 1) % count) {
    const command *entry = words[i].source;
    if (entry && !strncmp(entry->name, "LBL", 3) && entry->name[3] == label)
      return i;
  }
  return -1;
}

static bool hp65_scratch_r9(const char *name) {
  static const char *const names[] = {
    "SIN", "COS", "TAN", "SIN^-1", "COS^-1", "TAN^-1", "R->P", "R<-P",
  };
  for (size_t i = 0; i < sizeof names / sizeof names[0]; i++)
    if (!strcmp(name, names[i])) return true;
  return false;
}

static bool hp65_comparison(const char *name) {
  return name[0] == 'X' && strstr(name, ":SKIP2");
}

static unsigned hp65_used_flag(const char *name) {
  if ((!strncmp(name, "SF", 2) || !strncmp(name, "CF", 2)) &&
      (name[2] == '1' || name[2] == '2'))
    return 1u << (name[2] - '1');
  if ((!strncmp(name, "FS?", 3) || !strncmp(name, "FC?", 3)) &&
      (name[3] == '1' || name[3] == '2'))
    return 1u << (name[3] - '1');
  return 0;
}

static bool hp65_reads_r9(const char *name) {
  return !strcmp(name, "RCL9") ||
         (!strncmp(name, "STO", 3) && strchr("+-*/", name[3]) && name[4] == '9');
}

enum { HP65_TOP = NP_HP65_PROGRAM_STEPS, HP65_STATES = HP65_TOP * (HP65_TOP + 1) };
typedef struct {
  int next, skip, read;
  unsigned live;
  bool reached, keyboard;
} hp65_flow;

enum {
  HP65_X = 1, HP65_Y = 2, HP65_Z = 4, HP65_T = 8, HP65_LAST_X = 16,
  HP65_STACK = 15, HP65_LIVE_ALL = 31,
};

/* Work backwards from a visible result, storage write or branch. A slot
   moved by RPN stack lift/drop is live only if its new slot is live. */
static unsigned hp65_stack_before(const char *name, unsigned after) {
  unsigned upper = after & (HP65_Y | HP65_Z | HP65_T);
  unsigned last = after & HP65_LAST_X;
  if (hp65_comparison(name)) return after | HP65_X | HP65_Y;
  if (!strncmp(name, "STO", 3)) return after | HP65_X;
  if (!strcmp(name, "ENTER")) return last | (upper >> 1) | (after & HP65_X);
  if (!strcmp(name, "CLX")) return after & ~HP65_X;
  if (!strcmp(name, "CLSTK")) return last;
  if (!strcmp(name, "X<>Y"))
    return (after & ~(HP65_X | HP65_Y)) | ((after & HP65_X) << 1) | ((after & HP65_Y) >> 1);
  if (!strcmp(name, "RDOWN")) return last | ((after & (HP65_X | HP65_Y | HP65_Z)) << 1) | (upper >> 3);
  if (!strcmp(name, "RUP")) return last | (upper >> 1) | ((after & HP65_X) << 3);
  if (!strcmp(name, "LASTX")) return upper | (upper >> 1) | last | ((after & HP65_X) ? HP65_LAST_X : 0);
  if (!strncmp(name, "RCL", 3) || !strcmp(name, "PI"))
    return upper | (upper >> 1) | last;
  if (hp65_number_word(name)) return after | (upper >> 1);
  if (strlen(name) == 1 && strchr("+-*/", name[0]))
    return HP65_X | HP65_Y | (upper << 1 & HP65_STACK) | (upper & HP65_T);
  if (!strcmp(name, "Y^X") || !strcmp(name, "H.MS+") || !strcmp(name, "H.MS-"))
    return HP65_X | HP65_Y | (upper << 1 & HP65_STACK) | (upper & HP65_T);
  if (!strcmp(name, "R->P") || !strcmp(name, "R<-P")) return HP65_X | HP65_Y | upper | last;
  static const char *const unary[] = {
    "SIN", "COS", "TAN", "SIN^-1", "COS^-1", "TAN^-1", "E^X", "10^X", "LN", "LOG",
    "ABS", "INT", "FRAC", "SQRT", "X^2", "FACT", "INV", "H->H.MS", "H<-H.MS",
  };
  for (size_t i = 0; i < sizeof unary / sizeof unary[0]; i++)
    if (!strcmp(name, unary[i])) return HP65_X | upper | last;
  if (!strncmp(name, "LBL", 3) || !strncmp(name, "GTO", 3) || !strncmp(name, "GSB", 3) ||
      !strncmp(name, "FIX", 3) || !strncmp(name, "SCI", 3) || !strncmp(name, "SF", 2) ||
      !strncmp(name, "CF", 2) || strstr(name, ":SKIP2") || !strcmp(name, "CLREG") ||
      !strcmp(name, "RTN") || !strcmp(name, "R/S") || !strcmp(name, "NOP") ||
      !strcmp(name, "DEG") || !strcmp(name, "RAD") || !strcmp(name, "GRD"))
    return after;
  return HP65_LIVE_ALL;
}

/* Classic tests for an exact zero. The native instructions use the
   integer part, so an explicitly fractional counter needs emulation. */
static bool hp65_fractional_store(const hp65_word *words, int store) {
  int previous = store - 1;
  while (previous >= 0 && !words[previous].main_path) previous--;
  while (previous >= 0 && hp65_number_word(words[previous].source->name)) {
    const char *name = words[previous].source->name;
    if (!strcmp(name, ".") || !strcmp(name, "EEX")) return true;
    do { previous--; } while (previous >= 0 && !words[previous].main_path);
  }
  return previous >= 0 && (!strcmp(words[previous].source->name, "/") ||
                           !strcmp(words[previous].source->name, "FRAC"));
}

/* Keep execution at each source word separate for each live return marker.
   At a stop, storage survives both R/S and a new keyboard entry. */
static bool hp65_register_flow(hp65_word *words, const command *target, size_t target_count,
                               bool *wrap, unsigned entry_mode, bool raw_start, np_prog_report *report) {
  hp65_flow *flow = calloc(HP65_STATES, sizeof *flow);
  if (!flow) {
    snprintf(report->message, sizeof report->message, "Out of memory analyzing program flow.");
    return false;
  }
  int queue[HP65_STATES], head = 0, tail = 0;
  int entries[HP65_TOP], entry_count = 0;
  for (int i = 0; i < HP65_TOP; i++) {
    if (!words[i].source) continue;
    const char *name = words[i].source->name;
    if (i && (strncmp(name, "LBL", 3) || name[3] < 'A' || name[3] > 'E')) continue;
    int state = HP65_TOP * HP65_TOP + i;
    entries[entry_count++] = state;
    queue[tail++] = state;
    flow[state].reached = true;
  }
  bool ok = true;
  while (head < tail && ok) {
    int state = queue[head++];
    int i = state % HP65_TOP, ret = state / HP65_TOP;
    hp65_word *word = &words[i];
    if (!word->source) continue;
    const char *name = word->source->name;
    int next = (i + word->source->count) % HP65_TOP;
    word->contexts |= ret == HP65_TOP ? 1 : 2;
    hp65_flow *node = &flow[state];
    bool top_return = !strcmp(name, "RTN") && ret == HP65_TOP;
    node->keyboard = !strcmp(name, "R/S") || top_return;
    node->skip = word->skip < 0 ? -1 : ret * HP65_TOP + word->skip;
    if (word->missing_call) {
      if (word->destination < 0) {
        ok = hp65_refuse(report, i, "The program calls a subroutine label it does not define");
        break;
      }
      /* An unsuccessful mark-and-search leaves the primary pointer at
         the calling position. It cancels an existing secondary pointer. */
      node->next = HP65_TOP * HP65_TOP + (ret == HP65_TOP ? next : ret);
    } else if (!strncmp(name, "GSB", 3)) {
      /* Mark-and-search replaces the active subroutine marker but
         leaves the original main marker. The nested callee returns
         directly to that main position, skipping this continuation. */
      word->tail_call |= ret != HP65_TOP;
      node->next = (ret == HP65_TOP ? next : ret) * HP65_TOP + word->destination;
    } else if (!strcmp(name, "RTN") && ret != HP65_TOP) {
      node->next = HP65_TOP * HP65_TOP + ret;
    } else {
      if (word->missing_goto) {
        node->next = HP65_TOP * HP65_TOP + (ret == HP65_TOP ? 0 : ret);
      } else if (top_return && !word->resume) {
        node->next = -1;
      } else {
        node->next = ret * HP65_TOP + (word->destination >= 0 ? word->destination : next);
        if (next == 0 && word->destination < 0) *wrap = true;
      }
    }
    int edges[] = {node->next, node->skip};
    for (int e = 0; e < 2; e++) {
      int edge = edges[e];
      if (edge < 0 || flow[edge].reached) continue;
      flow[edge].reached = true;
      queue[tail++] = edge;
    }
  }

  /* Initialize I only at an entry or clear that can reach a count
     before another clear. The source cannot otherwise change I. */
  if (ok) {
    bool has_dsz = false;
    for (int i = 0; i < HP65_TOP; i++) has_dsz |= words[i].dsz;
    for (int q = 0; has_dsz && q < tail; q++) {
      int state = queue[q], i = state % HP65_TOP;
      hp65_word *word = &words[i];
      bool clear = word->clear_registers;
      bool entry = state / HP65_TOP == HP65_TOP &&
          (i == 0 || (!strncmp(word->source->name, "LBL", 3) &&
                       word->source->name[3] >= 'A' && word->source->name[3] <= 'E'));
      if (!clear && !entry) continue;
      bool visited[HP65_STATES] = {0};
      int scan[HP65_STATES], read = 0, write = 0;
      int start = clear ? flow[state].next : state;
      if (start < 0) continue;
      scan[write++] = start;
      visited[start] = true;
      while (read < write) {
        int at = scan[read++], word_index = at % HP65_TOP;
        if (words[word_index].clear_registers) continue;
        if (words[word_index].dsz) {
          if (clear) word->index_after_clear = true;
          else word->index_at_entry = true;
          break;
        }
        int edges[] = {flow[at].next, flow[at].skip};
        for (int e = 0; e < 2; e++) {
          int next = edges[e];
          if (next < 0 || visited[next]) continue;
          visited[next] = true;
          scan[write++] = next;
        }
      }
    }

    unsigned modes[HP65_STATES] = {0};
    for (int e = 0; e < entry_count; e++) modes[entries[e]] = entry_mode;
    bool mode_changed;
    do {
      mode_changed = false;
      for (int q = 0; q < tail; q++) {
        int state = queue[q];
        if (!modes[state]) continue;
        hp65_word *word = &words[state % HP65_TOP];
        word->angle_modes |= modes[state];
        const char *name = word->source->name;
        unsigned after = !strcmp(name, "RAD") ? 2u :
                         !strcmp(name, "DEG") || !strcmp(name, "GRD") ? 1u : modes[state];
        int edges[] = {flow[state].next, flow[state].skip};
        for (int e = 0; e < 2; e++) {
          int next = edges[e];
          if (next < 0) continue;
          mode_changed |= (modes[next] & after) != after;
          modes[next] |= after;
        }
      }
    } while (mode_changed);
  }

  /* R/S from the top, and a failed GTO search while a secondary
     marker is active, can run through the next main RTN on Classic. */
  if (ok) {
    bool visited[HP65_STATES] = {0};
    int scan[HP65_STATES], read = 0, write = 0;
    if (raw_start) {
      scan[write++] = HP65_TOP * HP65_TOP;
      visited[HP65_TOP * HP65_TOP] = true;
    }
    for (int q = 0; q < tail; q++) {
      int state = queue[q], ret = state / HP65_TOP;
      hp65_word *word = &words[state % HP65_TOP];
      if (!word->missing_goto || ret == HP65_TOP) continue;
      word->raw_origin = true;
      int next = HP65_TOP * HP65_TOP + ret;
      if (visited[next]) continue;
      scan[write++] = next;
      visited[next] = true;
    }
    while (read < write) {
      int state = scan[read++], i = state % HP65_TOP;
      hp65_word *word = &words[i];
      const char *name = word->source->name;
      if (!strcmp(name, "RTN") && state / HP65_TOP == HP65_TOP) {
        int next = (i + 1) % HP65_TOP;
        while (next && !strcmp(words[next].source->name, "NOP")) next = (next + 1) % HP65_TOP;
        word->raw_next = next;
        continue;
      }
      if (!strcmp(name, "R/S")) continue;
      int edges[] = {flow[state].next, flow[state].skip};
      for (int e = 0; e < 2; e++) {
        int next = edges[e];
        if (next < 0 || visited[next]) continue;
        visited[next] = true;
        scan[write++] = next;
      }
    }
  }

  bool mark_return[HP65_TOP] = {0}, plain_return[HP65_TOP] = {0};
  for (int q = 0; q < tail; q++) {
    int state = queue[q], ret = state / HP65_TOP;
    hp65_word *word = &words[state % HP65_TOP];
    flow[state].read = -1;
    if (!word->source || ret == HP65_TOP) continue;
    if (!strcmp(word->source->name, "RTN")) {
      if (word->resume && word->contexts == 3) mark_return[ret] = true;
      else plain_return[ret] = true;
    }
    if (word->tail_call && word->contexts == 3) mark_return[ret] = true;
    if (word->missing_goto || word->missing_call) {
      if (word->contexts == 3) mark_return[ret] = true;
      else plain_return[ret] = true;
    }
  }
  for (int i = 0; i < HP65_TOP; i++) {
    hp65_word *word = &words[i];
    if (!word->source || !(word->contexts & 1) || word->missing_call ||
        strncmp(word->source->name, "GSB", 3)) continue;
    int ret = (i + word->source->count) % HP65_TOP;
    word->mark_call = mark_return[ret];
    word->clear_call_mark = word->mark_call && plain_return[ret];
  }
  bool changed;
  do {
    changed = false;
    int keyboard_read = -1;
    unsigned keyboard_live = 0;
    for (int e = 0; e < entry_count; e++) {
      if (flow[entries[e]].read >= 0) keyboard_read = flow[entries[e]].read;
      keyboard_live |= flow[entries[e]].live;
    }
    for (int q = tail - 1; ok && q >= 0; q--) {
      int state = queue[q], i = state % HP65_TOP;
      hp65_flow *node = &flow[state];
      const char *name = words[i].source->name;
      unsigned live = node->next >= 0 ? flow[node->next].live : 0;
      if (node->skip >= 0) live |= flow[node->skip].live;
      if (node->keyboard) live |= keyboard_live | HP65_X;
      words[i].live_after |= live;
      live = hp65_stack_before(name, live);
      changed |= live != node->live;
      node->live = live;
      if (node->read >= 0) continue;
      if (hp65_reads_r9(name)) node->read = i;
      else if (hp65_comparison(name) || hp65_scratch_r9(name) ||
               !strcmp(name, "STO9") || !strcmp(name, "CLREG")) continue;
      else if (node->next >= 0 && flow[node->next].read >= 0) node->read = flow[node->next].read;
      else if (node->skip >= 0 && flow[node->skip].read >= 0) node->read = flow[node->skip].read;
      else if (node->keyboard) node->read = keyboard_read;
      changed |= node->read >= 0;
    }
  } while (changed);
  for (int q = 0; ok && q < tail; q++) {
    int state = queue[q], i = state % HP65_TOP;
    hp65_flow *node = &flow[state];
    hp65_word *word = &words[i];
    if (!word->source) continue;
    const char *name = word->source->name;
    int read = node->next >= 0 ? flow[node->next].read : -1;
    if (read < 0 && node->skip >= 0) read = flow[node->skip].read;
    if (read >= 0 && hp65_comparison(name)) {
      word->save_x = find_command(target, target_count, "STO9");
    }
  }
  free(flow);
  return ok;
}

static void hp65_append(np_program *output, const command *entry, int line) {
  if (!entry) return;
  for (int i = 0; i < entry->count; i++) {
    if (output->count < np_program_max_steps(output->model)) {
      output->step[output->count] = entry->steps[i];
      output->step[output->count].line = line;
    }
    output->count++;
  }
}

static void hp65_append_names(np_program *output, const command *target, size_t count,
                              const char *const *names, size_t length, int line) {
  for (size_t i = 0; i < length; i++)
    hp65_append(output, find_command(target, count, names[i]), line);
}

static void hp65_init_dsz_index(np_program *output, const command *target, size_t count) {
  static const char *const set_index[] = {"X<>I", "CLX", "8", "X<>I"};
  hp65_append_names(output, target, count, set_index, sizeof set_index / sizeof set_index[0], 0);
}

static bool hp65_radian_hms(const hp65_word *word) {
  return word->angle_modes == 2 &&
         (!strcmp(word->source->name, "H->H.MS") || !strcmp(word->source->name, "H<-H.MS"));
}

enum { HP65_STAGED_ENTRY = 128u };

/* Convert one digit at a time in the secondary bank. Keep the primary
   registers, the rest of the RPN stack and I intact. */
static void hp65_append_octal(np_program *output, const command *target, size_t count,
                             const char entry[2], char common, char loop, char invalid) {
  char go_common[] = "GTO0", go_loop[] = "GTO0", go_invalid[] = "GTO0";
  go_common[3] = common;
  go_loop[3] = loop;
  go_invalid[3] = invalid;
  for (int direction = 0; direction < 2; direction++) {
    if (!entry[direction]) continue;
    hp65_append(output, hp65_label_command(target, count, "LBL", entry[direction]), 0);
    const char *const setup[] = {"P<>S", "STO1", "CLX", direction ? "8" : "1"};
    hp65_append_names(output, target, count, setup, sizeof setup / sizeof setup[0], 0);
    if (!direction) hp65_append(output, find_command(target, count, "0"), 0);
    hp65_append(output, find_command(target, count, "STO5"), 0);
    if (!direction && entry[1]) hp65_append(output, find_command(target, count, go_common), 0);
  }
  if (common) hp65_append(output, hp65_label_command(target, count, "LBL", common), 0);
  const char *const save[] = {
    "RDOWN", "STO7", "RDOWN", "STO8", "RDOWN", "STO9",
    "1", "8", "RCL5", "-", "STO6", "RCL1", "ABS", "STO2", "FRAC", "X!=0?", go_invalid,
    "1", "STO3", "0", "STO4",
  };
  hp65_append_names(output, target, count, save, sizeof save / sizeof save[0], 0);
  hp65_append(output, hp65_label_command(target, count, "LBL", loop), 0);
  const char *const convert[] = {
    "RCL2", "RCL2", "RCL5", "/", "INT", "STO2", "RCL5", "*", "-",
    "RCL3", "*", "STO+4", "RCL6", "STO*3", "RCL2", "X!=0?", go_loop,
    "RCL1", "X=0?", "1", "ENTER", "ABS", "/", "RCL4", "*", "STO4",
    "RCL1", "ABS", "RCL9", "RCL8", "RCL7", "RCL4", "P<>S", "RTN",
  };
  hp65_append_names(output, target, count, convert, sizeof convert / sizeof convert[0], 0);
  hp65_append(output, hp65_label_command(target, count, "LBL", invalid), 0);
  const char *const error[] = {"P<>S", "1", "ENTER", "0", "/", "RTN"};
  hp65_append_names(output, target, count, error, sizeof error / sizeof error[0], 0);
}

static bool hp65_to_hp6797(const np_program *program, np_program *output,
                            const command *source, size_t source_count,
                            const command *target, size_t target_count,
                            np_prog_report *report, uint8_t *stack_live_after, unsigned entry_keys) {
  static const struct { const char *name, *test, *inverse; } tests[] = {
    {"X!=Y?:SKIP2", "X!=Y?", "X=Y?"}, {"X=Y?:SKIP2", "X=Y?", "X!=Y?"},
    {"X<=Y?:SKIP2", "X<=Y?", "X>Y?"}, {"X>Y?:SKIP2", "X>Y?", "X<=Y?"},
    {"FS?1:SKIP2", "F1?", NULL}, {"FC?1:SKIP2", NULL, "F1?"},
    {"FS?2:SKIP2", "F0?", NULL}, {"FC?2:SKIP2", NULL, "F0?"},
  };
  const int count = NP_HP65_PROGRAM_STEPS;
  if (program->count > count) {
    report->status = NP_PROG_TOO_LONG;
    snprintf(report->message, sizeof report->message, "The HP-65 holds %d program steps.", count);
    return false;
  }
  hp65_word words[NP_HP65_PROGRAM_STEPS] = {0};
  unsigned used = 0, defined_keys = 0;
  int last = 0, padding = 0;
  for (int i = 0; i < count;) {
    const command *decoded = i < program->count
        ? hp65_decode(source, source_count, &program->step[i], program->count - i)
        : find_command(source, source_count, "NOP");
    if (!decoded) return hp65_refuse(report, i, "Unrecognized HP-65 instruction");
    words[i] = (hp65_word){.source = decoded, .destination = -1, .skip = -1, .raw_next = -1, .main_path = true};
    const char *name = decoded->name;
    if (!strncmp(name, "LBL", 3)) {
      if (isdigit((unsigned char)name[3])) used |= 1u << (5 + name[3] - '0');
      else defined_keys |= 1u << (name[3] - 'A');
    }
    if (strcmp(name, "NOP")) padding = i + decoded->count;
    last = i;
    i += decoded->count;
  }

  bool unlabeled_start = strncmp(words[0].source->name, "LBL", 3) != 0 && padding;
  unsigned letter_keys = entry_keys & 31u;
  unsigned start_keys = unlabeled_start ? (letter_keys ? letter_keys : 1) & ~defined_keys : 0;

  /* A false branch can enter an operand as a fresh instruction. Decode
     from that word up to the next already decoded boundary. Emit these
     paths out of line so ordinary execution still uses the grouped word. */
  bool decoded_alternative;
  do {
    decoded_alternative = false;
    for (int i = 0; i < count; i++) {
      const command *cmd = words[i].source;
      if (!cmd || !strstr(cmd->name, ":SKIP2")) continue;
      int skip = (i + cmd->count + 2) % count;
      for (int at = skip; !words[at].source;) {
        const command *alt = hp65_decode(source, source_count, &program->step[at], program->count - at);
        if (!alt) return hp65_refuse(report, at, "The skip reaches an unrecognized HP-65 instruction");
        words[at] = (hp65_word){.source = alt, .destination = -1, .skip = -1, .raw_next = -1};
        decoded_alternative = true;
        at = (at + alt->count) % count;
      }
    }
  } while (decoded_alternative);

  /* A NOP can separate two chunks of digit entry. Keep that boundary
     with an unreferenced label when deleting it would join two numbers. */
  char nop = 0;
  bool entering_number = false;
  unsigned octal_modes = 0;
  bool r8_index = true, fractional_count = false;
  for (int i = 0; i < count; i++) {
    hp65_word *word = &words[i];
    if (!word->source) continue;
    const char *name = word->source->name, *mapped = name;
    char branch[5];
    if (word->main_path && strcmp(name, "NOP"))
      entering_number = hp65_number_word(name);
    if (!strncmp(name, "STO", 3) && strlen(name) == 5 && name[4] == '8') r8_index = false;
    if (!strcmp(name, "STO/8") || (!strncmp(name, "STO", 3) &&
        strlen(name) >= 4 && name[strlen(name) - 1] == '8' && hp65_fractional_store(words, i)))
      fractional_count = true;
    if (!strcmp(name, "RTN")) {
      int next = i + 1;
      while (next < padding && words[next].source && !strcmp(words[next].source->name, "NOP")) next++;
      word->resume = next < padding && words[next].source && strncmp(words[next].source->name, "LBL", 3);
    }
    if (strstr(name, ":SKIP2")) {
      int next = (i + word->source->count) % count;
      word->skip = (next + 2) % count;
      if (next <= i || word->skip <= next)
        return hp65_refuse(report, i, "A conditional crosses the end of HP-65 memory");
      word->dsz = !strcmp(name, "DSZ:SKIP2");
      continue;
    }
    if (!strcmp(name, "NOP")) {
      int next = i + 1;
      while (next < padding && !strcmp(words[next].source->name, "NOP")) next++;
      if (word->main_path && entering_number && next < padding &&
          hp65_number_word(words[next].source->name)) {
        if (!nop) nop = hp65_private_label(&used);
        word->target = nop ? hp65_label_command(target, target_count, "LBL", nop) : NULL;
        if (!word->target) return hp65_refuse(report, i, "No free label to separate two numeric entries");
        entering_number = false;
      }
      continue;
    }
    if (!strncmp(name, "GSB", 3) || !strncmp(name, "GTO", 3)) {
      bool call = name[1] == 'S';
      int next = (i + word->source->count) % count;
      int destination = hp65_label_word(words, count, call ? 0 : next, name[3]);
      bool start_letter = destination < 0 && unlabeled_start && name[3] >= 'A' && name[3] <= 'E';
      if (start_letter) {
        start_keys |= 1u << (name[3] - 'A');
        destination = 0;
        word->missing_goto = !call;
        word->missing_call = call;
      }
      if (destination < 0 && !call) {
        word->missing_goto = true;
        destination = 0;
      }
      if (destination < 0) {
        word->missing_call = true;
        continue;
      }
      word->destination = destination;
      if (call && !start_letter && hp65_label_word(words, count, next, name[3]) != destination) {
        hp65_word *entry = &words[destination];
        if (!entry->alias) entry->alias = hp65_private_label(&used);
        if (!entry->alias) return hp65_refuse(report, i, "No free label for the first subroutine definition");
        snprintf(branch, sizeof branch, "GSB%c", entry->alias);
        mapped = branch;
      }
    }
    if (!strcmp(name, "OCTALTODECIMAL") || !strcmp(name, "DECIMALTOOCTAL")) {
      word->octal = name[0] == 'O' ? 1 : 2;
      octal_modes |= word->octal;
      continue;
    }
    if (!strcmp(name, "H.MS-")) {
      word->hms_minus = true;
      continue;
    }
    if (!strcmp(name, "CLREG") || !strcmp(name, "CLSTK")) {
      word->clear_registers = !strcmp(name, "CLREG");
      word->clear_stack = !word->clear_registers;
      if (word->clear_stack) continue;
    }
    /* Source flags 1 and 2 persist across tests. Target 0 and 1 do
       likewise, while target 2 and 3 are cleared by a test. */
    if (!strcmp(name, "SF2")) mapped = "SF0";
    if (!strcmp(name, "CF2")) mapped = "CF0";
    word->target = find_command(target, target_count, mapped);
    if (!word->target) {
      report_missing(report, name, i);
      return false;
    }
  }

  bool wrap = false;
  unsigned entry_mode = entry_keys & NP_HP65_RADIAN_HMS ? 2u : 3u;
  bool raw_start = (entry_keys & NP_HP65_RAW_START) != 0;
  if (!hp65_register_flow(words, target, target_count, &wrap, entry_mode, raw_start, report)) return false;
  if (entry_keys & HP65_STAGED_ENTRY) {
    for (int i = 0; i < count; i++) {
      const hp65_word *word = &words[i];
      if (!word->contexts || word->angle_modes != 3) continue;
      const char *name = word->source->name;
      if (!strcmp(name, "H->H.MS") || !strcmp(name, "H<-H.MS"))
        return hp65_refuse(report, i, "Set the angle mode before converting between decimal and sexagesimal units");
    }
  }

  bool shared_return = false, dsz = false, needs_start = wrap || raw_start, raw_dispatch = raw_start;
  unsigned tested_flags = 0;
  for (int i = 0; i < count; i++) {
    hp65_word *word = &words[i];
    if (!word->source) continue;
    const char *name = word->source->name;
    if (strstr(name, ":SKIP2")) tested_flags |= hp65_used_flag(name);
    if ((word->missing_call || word->missing_goto) && word->contexts == 3)
      shared_return = true;
    if (word->missing_call && (word->contexts & 1)) {
      if (!nop) nop = hp65_private_label(&used);
      if (!nop) return hp65_refuse(report, i, "No free label to preserve a missing subroutine call");
      word->target = hp65_label_command(target, target_count, "LBL", nop);
    }
    if (!strcmp(name, "RTN") && word->resume) {
      shared_return |= word->contexts == 3;
      if (word->contexts == 1) word->target = find_command(target, target_count, "R/S");
    }
    dsz |= word->dsz;
    needs_start |= word->missing_goto || word->raw_next == 0;
    raw_dispatch |= word->raw_origin;
    shared_return |= word->tail_call && word->contexts == 3;
  }
  bool dsz_native = dsz && !fractional_count;
  if ((entry_keys & HP65_STAGED_ENTRY) && dsz && !dsz_native && (program->data_card_registers & 1u))
    return hp65_refuse(report, 0, "The counter helper would overwrite data card register R0");
  bool dsz_indirect = dsz_native && !r8_index;
  const command *set_sub = find_command(target, target_count, "SF2");
  const command *clear_sub = find_command(target, target_count, "CF2");
  const command *test_sub = find_command(target, target_count, "F2?");
  bool dsz_via_index = dsz && shared_return;
  for (int i = 0; i < count; i++) {
    hp65_word *word = &words[i];
    if (!word->source) continue;
    const char *name = word->source->name;
    if (!strncmp(name, "CF", 2) && !(tested_flags & hp65_used_flag(name))) word->target = NULL;
    if (dsz_native && r8_index && !strcmp(name, "STO8")) word->target = find_command(target, target_count, "STOI");
    if (dsz_native && r8_index && !strcmp(name, "RCL8")) word->target = find_command(target, target_count, "RCLI");
    if (word->alias || strncmp(name, "LBL", 3)) continue;
    if (hp65_label_word(words, count, (i + 1) % count, name[3]) == i)
      word->alias = name[3];
  }
  if (start_keys)
    for (int key = 0; key < 5; key++) {
      if (!(start_keys & (1u << key))) continue;
      words[0].alias = (char)('A' + key);
      break;
    }
  if (needs_start && !words[0].alias) words[0].alias = hp65_private_label(&used);
  if (needs_start && !words[0].alias)
    return hp65_refuse(report, 0, "No free label for the start of HP-65 memory");
  for (int i = 0; i < count; i++) {
    hp65_word *word = &words[i];
    if (!word->source || word->destination < 0) continue;
    hp65_word *dest = &words[word->destination];
    bool call = !strncmp(word->source->name, "GSB", 3);
    if (word->tail_call && word->contexts == 3) {
      hp65_word *following = &words[(i + word->source->count) % count];
      word->tail_entry = hp65_private_label(&used);
      if (!following->alias) following->alias = hp65_private_label(&used);
      word->tail_after = following->alias;
      if (!word->tail_entry || !word->tail_after)
        return hp65_refuse(report, i, "No free labels for a shared tail call");
      const char *branch = word->target->name;
      word->tail_target = hp65_label_command(target, target_count, "GTO",
                                              dest->alias ? dest->alias : branch[3]);
    }
    if (word->missing_goto || word->tail_call) {
      char name = dest->alias ? dest->alias : word->target->name[3];
      bool subroutine = call && (!word->tail_call || word->contexts != 2);
      word->target = hp65_label_command(target, target_count, subroutine ? "GSB" : "GTO", name);
    }
  }

  /* The DSZ helper uses A for X, R0 for the magnitude test, and flag 2
     for the zero result. The stored decrement and recalls leave LAST X
     and the other stack levels alone. */
  char raw_origin = 0;
  for (int i = 0; i < count; i++) {
    hp65_word *word = &words[i];
    if (word->raw_next >= 0) {
      hp65_word *next = &words[word->raw_next];
      if (!next->alias) next->alias = hp65_private_label(&used);
      if (!next->alias) return hp65_refuse(report, i, "No free label for the R/S initialization path");
    }
    if (word->raw_origin && word->contexts == 3 && !raw_origin) {
      raw_origin = hp65_private_label(&used);
      if (!raw_origin) return hp65_refuse(report, i, "No free label for the missing GTO return");
    }
  }
  char octal_entry[] = {0, 0}, octal_shared = 0, octal_loop = 0, octal_invalid = 0;
  if (octal_modes) {
    if (octal_modes & 1) octal_entry[0] = hp65_private_label(&used);
    if (octal_modes & 2) octal_entry[1] = hp65_private_label(&used);
    if (octal_modes == 3) octal_shared = hp65_private_label(&used);
    octal_loop = hp65_private_label(&used);
    octal_invalid = hp65_private_label(&used);
    if (!octal_invalid) return hp65_refuse(report, 0, "No free labels for octal conversion");
    for (int i = 0; i < count; i++)
      if (words[i].octal) words[i].target = hp65_label_command(target, target_count, "GSB", octal_entry[words[i].octal - 1]);
  }
  char counter = 0, decrement = 0, restore = 0;
  if (dsz && !dsz_native) {
    counter = hp65_private_label(&used);
    decrement = hp65_private_label(&used);
    restore = hp65_private_label(&used);
    if (!restore) return hp65_refuse(report, 0, "No free labels for the DSZ helper");
  }

  /* A private label reached by a jump must also be safe to execute on
     ordinary fall-through. A label terminates an unfinished number. */
  bool destinations[NP_HP65_PROGRAM_STEPS] = {0};
  for (int i = 0; i < count; i++)
    if (words[i].source && words[i].skip >= 0) destinations[words[i].skip] = true;
  char local_skip = 0, local_take = 0;
  int last_local_skip = -1, last_local_take = -1;
  for (int i = 0; i < count; i++) {
    hp65_word *word = &words[i];
    if (!word->source || word->skip < 0) continue;
    size_t t = 0;
    while (t < sizeof tests / sizeof tests[0] && strcmp(word->source->name, tests[t].name)) t++;
    if (t == sizeof tests / sizeof tests[0] && !word->dsz)
      return hp65_refuse(report, i, "Unrecognized HP-65 conditional");
    int next = (i + word->source->count) % count;
    hp65_word *following = &words[next];
    /* A single target step can be guarded directly. A trailing source
       NOP can run on either path because the test ends digit entry. */
    bool short_guard = following->source->count == 2 ||
        (following->source->count == 1 && words[next + 1].source &&
         !strcmp(words[next + 1].source->name, "NOP") && !words[next + 1].target);
    const char *test = word->dsz ? (dsz_indirect ? "DSZ(I)" : "DSZI") : tests[t].test;
    const char *inverse = word->dsz ? NULL : tests[t].inverse;
    bool direct = word->main_path && following->main_path && test && following->skip < 0 &&
        short_guard && following->target && following->target->count == 1 &&
        !following->alias && !following->local_label && !destinations[next] && !following->tail_entry &&
        !(following->resume && following->contexts == 3) &&
        !following->mark_call && following->raw_next < 0 &&
        !((following->missing_goto || following->missing_call) && (following->contexts & 2)) &&
        !(dsz_indirect && following->index_after_clear) && !hp65_radian_hms(following) &&
        (!word->dsz || dsz_native);
    if (direct) {
      word->target = find_command(target, target_count, test);
      if (!word->target) return hp65_refuse(report, i, "The target lacks a command needed by the conditional");
    } else {
      hp65_word *dest = &words[word->skip];
      char skip_label = dest->alias;
      if (!skip_label && word->main_path && dest->main_path && i >= last_local_skip &&
          !dest->local_label && !hp65_number_word(dest->source->name)) {
        if (!local_skip) local_skip = hp65_private_label(&used);
        if (local_skip) {
          skip_label = dest->local_label = local_skip;
          last_local_skip = word->skip;
        }
      }
      if (!skip_label) {
        if (!dest->alias) dest->alias = hp65_private_label(&used);
        skip_label = dest->alias;
      }
      if (!skip_label) return hp65_refuse(report, i, "No free label for a conditional destination");
      word->skip_branch = hp65_label_command(target, target_count, "GTO", skip_label);
      if (word->dsz && !dsz_native) continue;
      word->target = find_command(target, target_count, inverse ? inverse : test);
      if (!word->target) return hp65_refuse(report, i, "The target lacks a command needed by the conditional");
      if (!inverse) {
        char take_label = following->alias;
        if (!take_label && word->main_path && following->main_path && i >= last_local_take &&
            !following->local_label) {
          if (!local_take) local_take = hp65_private_label(&used);
          if (local_take) {
            take_label = following->local_label = local_take;
            last_local_take = next;
          }
        }
        if (!take_label) {
          if (!following->alias) following->alias = hp65_private_label(&used);
          take_label = following->alias;
        }
        if (!take_label) return hp65_refuse(report, i, "No free label for a conditional fall-through");
        word->take_branch = hp65_label_command(target, target_count, "GTO", take_label);
      }
    }
  }

  for (int i = 0; i < count; i++) {
    hp65_word *word = &words[i];
    if (!word->source || word->main_path) continue;
    if (!strncmp(word->source->name, "LBL", 3))
      return hp65_refuse(report, i, "A skip decodes an overlapping label");
    int next = (i + word->source->count) % count;
    if (i && i + 1 < count && words[i - 1].main_path && words[i + 1].main_path &&
        word->source->count == 1 && !strncmp(words[i - 1].source->name, "GTO", 3)) {
      /* The merged jump always transfers control before its source operand.
         A skip into that operand can run here and fall through naturally. */
      word->inline_alt = true;
      continue;
    }
    int following = i + 1;
    while (following < count && (!words[following].source || words[following].main_path))
      following++;
    if (next == following) continue;
    if (hp65_number_word(word->source->name) && hp65_number_word(words[next].source->name)) {
      if (!words[next].main_path)
        return hp65_refuse(report, i, "Overlapping skips enter the same number");
      int end = hp65_number_end(words, next, count);
      if (end == count)
        return hp65_refuse(report, i, "A branch enters a number that reaches the end of memory");
      word->number_suffix = next + 1;
      next = end;
    }
    if (!words[next].alias) words[next].alias = hp65_private_label(&used);
    if (!words[next].alias) return hp65_refuse(report, i, "No free label to rejoin the program after a skip");
    word->rejoin = words[next].alias;
  }
  int final_number_word = last;
  while (final_number_word > 0 &&
         !strcmp(words[final_number_word].source->name, "CHS")) {
    do { final_number_word--; } while (!words[final_number_word].main_path);
  }
  bool open_number = hp65_number_word(words[final_number_word].source->name);
  char prompt_drop = 0, prompt_restore = 0;
  for (int i = 0; i < count; i++) {
    hp65_word *word = &words[i];
    if (!word->source) continue;
    if (word->alias) {
      const command *label = hp65_label_command(target, target_count, "LBL", word->alias);
      if (label != word->target) word->entry = label;
      if (word->main_path && open_number && hp65_number_word(word->source->name) && (i || wrap)) {
        if (i == 0)
          return hp65_refuse(report, i, "Digit entry crosses the end of HP-65 memory");
        int end = hp65_number_end(words, i, count);
        if (end == count)
          return hp65_refuse(report, i, "A branch enters a number that reaches the end of memory");
        if (!words[end].alias) words[end].alias = hp65_private_label(&used);
        if (!words[end].alias)
          return hp65_refuse(report, i, "No free label after the branched number");
        word->number_join = words[end].alias;
      }
    }
    /* A direct guarded command cannot acquire a label after the fact. */
    if (word->skip >= 0 && !word->skip_branch &&
        (words[(i + word->source->count) % count].alias ||
         words[(i + word->source->count) % count].local_label))
      return hp65_refuse(report, i, "A branch label would change the guarded instruction");
    const char *name = word->source->name;
    if (!strcmp(name, "R/S") && open_number && word->contexts) {
      word->number_prompt = true;
      if (word->live_after & HP65_T) {
        if (!prompt_restore) prompt_restore = hp65_private_label(&used);
        if (!prompt_restore) return hp65_refuse(report, i, "No free label to restore the stack after a number prompt");
      } else if (word->live_after & (HP65_Y | HP65_Z)) {
        if (!prompt_drop) prompt_drop = hp65_private_label(&used);
        if (!prompt_drop) return hp65_refuse(report, i, "No free label to restore the stack after a number prompt");
      }
    }
    if (word->main_path && strcmp(name, "CHS")) open_number = hp65_number_word(name);
  }

  /* Classic comparisons leave lift disabled after CLX. Woodstock tests
     and the jump into a numeric suffix enable it. CLX can restore the
     open entry on either edge when X is known to be zero. At the suffix,
     place it in the duplicate entry so the ordinary digits still join. */
  const command *lift_off = find_command(target, target_count, "CLX");
  for (int i = 1; lift_off && i < count; i++) {
    hp65_word *word = &words[i];
    if (!word->source || !word->main_path || word->skip < 0 || word->take_branch ||
        !hp65_comparison(word->source->name) || word->alias || destinations[i] ||
        !words[i - 1].source || !words[i - 1].main_path ||
        strcmp(words[i - 1].source->name, "CLX")) continue;
    int next = i + word->source->count, skip = word->skip;
    hp65_word *first = &words[next], *suffix = &words[skip];
    if (!word->skip_branch) {
      if (!strncmp(first->source->name, "GTO", 3) && suffix->main_path &&
          hp65_number_word(suffix->source->name) && !hp65_other_entry(words, count, skip, i))
        suffix->clear_before = true;
      continue;
    }
    if (!first->main_path || !first->source || first->alias || destinations[next] ||
        !isdigit((unsigned char)first->source->name[0]) || first->source->name[1] ||
        !suffix->number_join || hp65_other_entry(words, count, skip, i)) continue;
    word->clear_after_test = true;
    suffix->clear_entry_line = program->step[i].line;
  }

  char raw_start_label = raw_start ? hp65_private_label(&used) : 0;
  if (raw_start && !raw_start_label)
    return hp65_refuse(report, 0, "No free label for the R/S initialization path");
  if (raw_start) {
    hp65_append(output, find_command(target, target_count, "SF3"), 0);
    hp65_append(output, hp65_label_command(target, target_count, "GTO", raw_start_label), 0);
  }
  if (words[0].alias >= 'A' && words[0].alias <= 'E')
    start_keys &= ~(1u << (words[0].alias - 'A'));
  for (int key = 0; key < 5; key++)
    if (start_keys & (1u << key))
      hp65_append(output, hp65_label_command(target, target_count, "LBL", (char)('A' + key)), 0);
  for (int pass = 0; pass < 2; pass++) {
    for (int i = 0; i < count; i++) {
      int line = i < program->count ? program->step[i].line : 0;
      const hp65_word *word = &words[i];
      if (!word->source || (word->main_path || word->inline_alt) != (pass == 0)) continue;
      /* Padding can still name a destination on the way to a wraparound. */
      if (i >= padding && !word->entry && !word->local_label) continue;
      if (word->local_label)
        hp65_append(output, hp65_label_command(target, target_count, "LBL", word->local_label), 0);
      if (!word->number_join) hp65_append(output, word->entry, 0);
      if (word->clear_before) hp65_append(output, lift_off, 0);
      const char *name = word->source->name;
      bool label = !strncmp(name, "LBL", 3);
      if (label) hp65_append(output, word->target, line);
      if (raw_dispatch && ((label && name[3] >= 'A' && name[3] <= 'E') ||
                           (!i && words[0].alias >= 'A' && words[0].alias <= 'E')))
        hp65_append(output, find_command(target, target_count, "CF3"), 0);
      if (i == 0 && raw_start)
        hp65_append(output, hp65_label_command(target, target_count, "LBL", raw_start_label), 0);
      if (dsz_indirect && word->index_at_entry)
        hp65_init_dsz_index(output, target, target_count);
      bool resumed_return = word->resume && word->contexts == 3;
      if (resumed_return) {
        hp65_append(output, test_sub, line);
        hp65_append(output, find_command(target, target_count, "RTN"), line);
      }
      if (word->dsz && !dsz_native) {
        hp65_append(output, hp65_label_command(target, target_count, "GSB", counter), line);
        hp65_append(output, find_command(target, target_count, dsz_via_index ? "DSZI" : "F2?"), line);
      }
      if (word->tail_entry) {
        hp65_append(output, test_sub, line);
        hp65_append(output, hp65_label_command(target, target_count, "GTO", word->tail_entry), line);
      }
      if (word->mark_call) hp65_append(output, set_sub, line);
      hp65_append(output, word->save_x, line);
      if (word->hms_minus) {
        /* Preserve the original operand in LAST X when a later step reads it. */
        if (!(word->live_after & HP65_LAST_X)) {
          hp65_append(output, find_command(target, target_count, "CHS"), line);
          hp65_append(output, find_command(target, target_count, "H.MS+"), line);
        } else {
          static const char *const sequence[] = {
            "STOA", "CHS", "H.MS+", "STOB", "CLX", "RCLA", "ABS", "CLX", "RCLB",
          };
          for (size_t j = 0; j < sizeof sequence / sizeof sequence[0]; j++)
            hp65_append(output, find_command(target, target_count, sequence[j]), line);
        }
      }
      if (word->clear_stack) {
        const command *clear_x = find_command(target, target_count, "CLX");
        const command *enter = find_command(target, target_count, "ENTER");
        hp65_append(output, clear_x, line);
        for (int j = 0; j < 3; j++) hp65_append(output, enter, line);
      }
      char prompt = 0;
      if (word->number_prompt) {
        if (word->live_after & HP65_T) {
          static const char *const save[] = {"RUP", "STOB", "RDOWN"};
          hp65_append_names(output, target, target_count, save, sizeof save / sizeof save[0], 0);
          prompt = prompt_restore;
        } else if (word->live_after & (HP65_Y | HP65_Z)) {
          prompt = prompt_drop;
        }
        if (prompt) hp65_append(output, find_command(target, target_count, "CF3"), 0);
      }
      bool radian_hms = hp65_radian_hms(word);
      bool preserves_hms_last = radian_hms && (word->live_after & HP65_LAST_X);
      if (preserves_hms_last)
        hp65_append(output, find_command(target, target_count, "STOA"), 0);
      if (radian_hms && !strcmp(name, "H->H.MS"))
        hp65_append(output, find_command(target, target_count, "D<-R"), line);
      bool missing_branch = word->missing_goto || word->missing_call;
      if (word->raw_next >= 0) {
        hp65_append(output, find_command(target, target_count, "F3?"), line);
        hp65_append(output, hp65_label_command(target, target_count, "GTO", words[word->raw_next].alias), line);
      }
      if (missing_branch && word->contexts == 2) {
        if (word->raw_origin) hp65_append(output, find_command(target, target_count, "SF3"), line);
        hp65_append(output, find_command(target, target_count, "RTN"), line);
      } else {
        if (missing_branch && word->contexts == 3) {
          hp65_append(output, test_sub, line);
          hp65_append(output, word->raw_origin ? hp65_label_command(target, target_count, "GTO", raw_origin)
                                                 : find_command(target, target_count, "RTN"), line);
        }
        if (!label)
          hp65_append(output, resumed_return ? find_command(target, target_count, "R/S") : word->target, line);
      }
      if (prompt) {
        hp65_append(output, find_command(target, target_count, "F3?"), 0);
        hp65_append(output, hp65_label_command(target, target_count, "GSB", prompt), 0);
      }
      if (radian_hms && !strcmp(name, "H<-H.MS"))
        hp65_append(output, find_command(target, target_count, "D->R"), line);
      if (preserves_hms_last) {
        static const char *const restore_x[] = {"STOB", "CLX", "RCLA", "ABS", "CLX", "RCLB"};
        hp65_append_names(output, target, target_count, restore_x, sizeof restore_x / sizeof restore_x[0], 0);
      }
      if (dsz_indirect && word->index_after_clear)
        hp65_init_dsz_index(output, target, target_count);
      if (word->clear_call_mark) hp65_append(output, clear_sub, 0);
      if (word->tail_entry) {
        hp65_append(output, hp65_label_command(target, target_count, "GTO", word->tail_after), 0);
        hp65_append(output, hp65_label_command(target, target_count, "LBL", word->tail_entry), 0);
        /* The test consumed the marker. Keep it live across the tail jump. */
        hp65_append(output, set_sub, 0);
        hp65_append(output, word->tail_target, line);
      }
      hp65_append(output, word->take_branch, line);
      hp65_append(output, word->skip_branch, line);
      if (word->clear_after_test) hp65_append(output, lift_off, line);
      if (word->number_suffix) {
        int start = word->number_suffix - 1;
        int end = hp65_number_end(words, start, count);
        for (int digit = start; digit < end; digit++)
          hp65_append(output, words[digit].target, program->step[digit].line);
      }
      if (word->rejoin)
        hp65_append(output, hp65_label_command(target, target_count, "GTO", word->rejoin), 0);
    }
    if (pass == 0 && wrap)
      hp65_append(output, hp65_label_command(target, target_count, "GTO", words[0].alias), 0);
  }
  for (int i = 0; i < count; i++) {
    const hp65_word *word = &words[i];
    if (!word->number_join) continue;
    hp65_append(output, word->entry, 0);
    if (word->clear_entry_line) hp65_append(output, lift_off, word->clear_entry_line);
    int end = hp65_number_end(words, i, count);
    for (int digit = i; digit < end; digit++)
      hp65_append(output, words[digit].target, program->step[digit].line);
    hp65_append(output, hp65_label_command(target, target_count, "GTO", word->number_join), 0);
  }
  if (raw_origin) {
    hp65_append(output, hp65_label_command(target, target_count, "LBL", raw_origin), 0);
    hp65_append(output, find_command(target, target_count, "SF3"), 0);
    hp65_append(output, find_command(target, target_count, "RTN"), 0);
  }
  if (prompt_drop) {
    static const char *const fix[] = {"X<>Y", "RDOWN", "RTN"};
    hp65_append(output, hp65_label_command(target, target_count, "LBL", prompt_drop), 0);
    hp65_append_names(output, target, target_count, fix, sizeof fix / sizeof fix[0], 0);
  }
  if (prompt_restore) {
    static const char *const fix[] = {"X<>Y", "CLX", "RCLB", "RDOWN", "RTN"};
    hp65_append(output, hp65_label_command(target, target_count, "LBL", prompt_restore), 0);
    hp65_append_names(output, target, target_count, fix, sizeof fix / sizeof fix[0], 0);
  }
  if (dsz && !dsz_native) {
    char start[] = "LBL0", dec[] = "LBL0", done[] = "LBL0";
    char go_dec[] = "GTO0", go_done[] = "GTO0";
    start[3] = counter;
    dec[3] = go_dec[3] = decrement;
    done[3] = go_done[3] = restore;
    const char *const helper[] = {
      "CLX", "RCL8", "X=0?", go_dec,
      "X<0?", "CHS", "STO0", "CLX", "1", "STO-0", "CLX", "RCL0",
      "X<0?", go_done, "CLX", "RCL8", "X<0?", "CHS", "STO0",
      "CLX", "1", "EEX", "1", "0", "STO-0", "CLX", "RCL0",
      "X<0?", go_dec, go_done,
      dec, "CLX", "1", "STO-8", "CLX", "RCL8", "X=0?", dsz_via_index ? "ISZI" : "SF2",
      done, "CLX", "RCLA", "RTN",
    };
    hp65_append(output, find_command(target, target_count, start), 0);
    hp65_append(output, find_command(target, target_count, "STOA"), 0);
    if (dsz_via_index) {
      hp65_append(output, find_command(target, target_count, "CLX"), 0);
      hp65_append(output, find_command(target, target_count, "1"), 0);
      hp65_append(output, find_command(target, target_count, "STOI"), 0);
    } else {
      hp65_append(output, find_command(target, target_count, "CF2"), 0);
    }
    for (size_t i = 0; i < sizeof helper / sizeof helper[0]; i++) {
      const command *entry = find_command(target, target_count, helper[i]);
      if (!entry) return hp65_refuse(report, 0, "The target lacks a command needed by DSZ");
      hp65_append(output, entry, 0);
    }
  }
  if (octal_modes) hp65_append_octal(output, target, target_count, octal_entry, octal_shared, octal_loop, octal_invalid);
  int max = np_program_max_steps(output->model);
  if (output->count > max) {
    report->status = NP_PROG_TOO_LONG;
    snprintf(report->message, sizeof report->message,
             "The translated listing needs %d steps. The target holds %d.", output->count, max);
    return false;
  }
  report->requires_clear = true;
  if (dsz_native && r8_index)
    snprintf(report->message, sizeof report->message, "HP-65 register R8 moved to index register I for DSZ.");
  if (stack_live_after)
    for (int i = 0; i < program->count; i++)
      stack_live_after[i] = (words[i].contexts ? words[i].live_after : HP65_LIVE_ALL) |
          (words[i].number_prompt ? NP_HP65_NUMBER_PROMPT : 0);
  return true;
}
