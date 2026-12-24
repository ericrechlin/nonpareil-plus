/* SPDX-License-Identifier: GPL-2.0-or-later */

/* The destination is a stored-word index. A computed transfer can select
   a label or an absolute/relative step according to the target ROM. */
static int stack_destination(const np_program *p, const flow_step flow[], int at) {
  const char *name = flow[at].name;
  bool call = !strncmp(name, "GSB", 3);
  if (!is_hp95c(p->model))
    return flow_destination(flow, p->count, at, call && is_hp65(p->model));

  bool slot_jump = !strncmp(name, "JUMP", 4);
  const char *operand = name + (slot_jump ? 4 : 3);
  unsigned slot = source_slot(&p->step[at]);
  unsigned dest = *operand >= 'A' && *operand <= 'D' ? *operand++ - 'A' : slot;
  int first = 0;
  while (first < p->count && source_slot(&p->step[first]) != dest) first = flow[first].next;
  if (first == p->count || !*operand) return first;
  int next = flow[at].next;
  int start = !slot_jump && next < p->count && source_slot(&p->step[next]) == dest ? next : first;
  int i = start;
  do {
    if (!strncmp(flow[i].name, "LBL", 3) && !strcmp(flow[i].name + 3, operand)) return i;
    i = flow[i].next;
    if (i == p->count || source_slot(&p->step[i]) != dest) i = first;
  } while (i != start);
  return -1;
}

static bool stack_edge(const flow_step flow[], int count, int depth[], int destination, int levels) {
  if (destination < 0 || destination >= count || !flow[destination].next ||
      depth[destination] >= levels) return false;
  depth[destination] = levels;
  return true;
}

static bool computed_transfer(const char *name) {
  return (!strncmp(name, "GTO", 3) || !strncmp(name, "GSB", 3)) &&
         (!strcmp(name + 3, "I") || !strcmp(name + 3, "(I)"));
}

/* Each step can be selected from the keyboard at depth zero. A call's
   continuation keeps the caller's depth; the destination needs one more
   frame. Follow both outcomes of every conditional and keep the largest
   pending depth at each instruction. Prefer the deepest call so straight-line
   leaves can be removed even when several levels need to be saved. */
static int overflowing_call(const np_program *p, const flow_step flow[], int limit, int source_limit, bool *source_overflow) {
  int depth[NP_PROG_MAX_STEPS] = {0}, deepest = limit - 1, overflow = -1;
  bool slots = is_hp95c(p->model);
  bool changed;
  do {
    changed = false;
    int computed_jump_depth = 0;
    for (int i = 0; i < p->count; i = flow[i].next) {
      const char *name = flow[i].name;
      bool call = !strncmp(name, "GSB", 3);
      bool jump = !strncmp(name, "GTO", 3) || !strncmp(name, "JUMP", 4);
      if (call || jump) {
        if (computed_transfer(name)) {
          /* With no bound on the selector, a computed call can call its
             own entry again. A computed jump keeps every pending frame. */
          if (call) return i;
          if (depth[i] > computed_jump_depth) computed_jump_depth = depth[i];
        } else {
          int dest = stack_destination(p, flow, i);
          if (call && dest >= 0 && dest < p->count && depth[i] > deepest) {
            if (depth[i] == source_limit) {
              *source_overflow = true;
              return i;
            }
            deepest = depth[i];
            overflow = i;
          }
          changed |= stack_edge(flow, p->count, depth, dest, depth[i] + call);
        }
      }
      if (jump || !strcmp(name, "RTN")) continue;
      int next = flow[i].next;
      if (next == p->count || (slots && source_slot(&p->step[i]) != source_slot(&p->step[next])))
        continue;
      changed |= stack_edge(flow, p->count, depth, next, depth[i]);
      if (skips_instruction(name)) {
        int skip = strstr(name, ":SKIP2") ? next + 2 : flow[next].next;
        if (skip < p->count && (!slots || source_slot(&p->step[i]) == source_slot(&p->step[skip])))
          changed |= stack_edge(flow, p->count, depth, skip, depth[i]);
      }
    }
    if (computed_jump_depth)
      for (int i = 0; i < p->count; i = flow[i].next)
        changed |= stack_edge(flow, p->count, depth, i, computed_jump_depth);
  } while (changed);
  return overflow;
}

/* Inline one overflowing call on the target. Keeping every original
   routine preserves keyboard entries and calls on shallower paths. */
static bool reduce_call_stack(np_program *p, const flow_step flow[], int at,
                              const command *choices, size_t count, int max, np_prog_report *report) {
  int dest = stack_destination(p, flow, at);
  if (dest < 0 || dest >= p->count || computed_transfer(flow[at].name)) {
    snprintf(report->message, sizeof report->message,
             "The computed subroutine destination at step %d cannot be bounded.", at + 1);
    return false;
  }
  int start = dest;
  if (!strncmp(flow[dest].name, "LBL", 3) ||
      (!strncmp(flow[dest].name, "GTO@", 4) && atoi(flow[dest].name + 4) == flow[dest].next + 1))
    start = flow[dest].next;
  int end = start, last = start;
  bool slots = is_hp95c(p->model);
  while (end < p->count && (!slots || source_slot(&p->step[end]) == source_slot(&p->step[dest]))) {
    const char *name = flow[end].name;
    if (!strcmp(name, "RTN") || !strncmp(name, "LBL", 3) || !strncmp(name, "GSB", 3) ||
        !strncmp(name, "GTO", 3) || !strncmp(name, "JUMP", 4) ||
        !strcmp(name, "R/S") || skips_instruction(name)) break;
    last = end;
    end = flow[end].next;
  }
  if (end == start || end == p->count || strcmp(flow[end].name, "RTN") ||
      (slots && source_slot(&p->step[end]) != source_slot(&p->step[dest]))) {
    snprintf(report->message, sizeof report->message,
             "Call at step %d cannot be inlined as a straight-line routine.", at + 1);
    return false;
  }
  if (number_entry_step(flow[start].name) || number_entry_step(flow[last].name)) {
    snprintf(report->message, sizeof report->message,
             "Inlining the call at step %d would change a number-entry boundary.", at + 1);
    return false;
  }

  int next = flow[at].next, width = end - start, growth = width - (next - at);
  int total = p->count + growth;
  if (total > max || total > NP_PROG_MAX_STEPS) {
    snprintf(report->message, sizeof report->message,
             "Inlining needs %d program steps. The target holds %d.", total, max);
    return false;
  }
  if (growth)
    for (int i = 0; i < p->count; i = flow[i].next) {
      int following = flow[i].next;
      if (skips_instruction(flow[i].name) && following <= at &&
          (strstr(flow[i].name, ":SKIP2") ? following + 2 : flow[following].next) > at) {
        snprintf(report->message, sizeof report->message,
                 "A conditional before the call at step %d would skip part of the inlined routine.", at + 1);
        return false;
      }
      if (computed_transfer(flow[i].name)) {
        snprintf(report->message, sizeof report->message,
                 "Inlining the call would move steps selected by a computed branch.");
        return false;
      }
    }

  np_prog_step body[NP_PROG_MAX_STEPS];
  memcpy(body, p->step + start, (size_t)width * sizeof body[0]);
  for (int i = 0; i < width; i++) {
    body[i].program = p->step[at].program;
    body[i].line = p->step[at].line;
  }
  memmove(p->step + at + width, p->step + next, (size_t)(p->count - next) * sizeof body[0]);
  memcpy(p->step + at, body, (size_t)width * sizeof body[0]);

  /* A numeric branch to the call still enters the replacement. Later
     destinations move with their original instruction. */
  for (int i = 0; growth && i < p->count; i = flow[i].next) {
    const char *name = flow[i].name;
    if (i == at || (strncmp(name, "GTO@", 4) && strncmp(name, "GSB@", 4))) continue;
    int address = atoi(name + 4);
    if (address <= at + 1) continue;
    char moved[24];
    snprintf(moved, sizeof moved, "%.4s%d", name, address + growth);
    const command *branch = command_width(choices, count, moved);
    if (address < next + 1 || !branch || branch->count != flow[i].next - i) {
      snprintf(report->message, sizeof report->message,
               "The branch at step %d cannot be relocated after inlining.", i + 1);
      return false;
    }
    int moved_at = i + (i >= next ? growth : 0);
    for (int j = 0; j < branch->count; j++) {
      p->step[moved_at + j].count = branch->steps[j].count;
      memcpy(p->step[moved_at + j].code, branch->steps[j].code, sizeof body[0].code);
    }
  }
  if (growth && np_program_step_targets(p->model))
    for (size_t j = 0; j < sizeof p->entry_labels / sizeof p->entry_labels[0]; j++) {
      int address = atoi(p->entry_labels[j].label);
      if (!p->entry_labels[j].source_label[0] || address <= at + 1) continue;
      unsigned moved = (unsigned)(address + growth);
      if (moved > 999) {
        snprintf(report->message, sizeof report->message,
                 "Inlining would move a keyboard entry beyond the target address range.");
        return false;
      }
      snprintf(p->entry_labels[j].label, sizeof p->entry_labels[j].label, "%u", moved);
    }
  p->count = total;
  report->requires_clear = true;
  return true;
}

static bool fit_call_stack(np_program *output, const command *choices, size_t count,
                           int limit, int source_limit, int max, np_prog_report *report) {
  for (;;) {
    flow_step flow[NP_PROG_MAX_STEPS] = {0};
    if (!describe_flow(output, flow)) {
      snprintf(report->message, sizeof report->message, "Cannot verify the translated subroutine nesting.");
      break;
    }
    bool source_overflow = false;
    int at = overflowing_call(output, flow, limit, source_limit, &source_overflow);
    if (at < 0) return true;
    if (source_overflow)
      snprintf(report->message, sizeof report->message,
               "The call path at step %d can exceed even the source's %d nested calls.",
               at + 1, source_limit);
    else if (reduce_call_stack(output, flow, at, choices, count, max, report))
      continue;
    char reason[sizeof report->message];
    strcpy(reason, report->message);
    snprintf(report->message, sizeof report->message,
             "The target supports %d nested subroutine call%s. %.*s",
             limit, limit == 1 ? "" : "s", (int)sizeof report->message - 64, reason);
    break;
  }
  report->status = NP_PROG_MODEL_MISMATCH;
  return false;
}
