/* SPDX-License-Identifier: GPL-2.0-or-later */

typedef struct {
  const np_program *source;
  np_program *out;
  const flow_step *flow;
  const command *catalog;
  size_t catalog_size;
  int *destinations;
  np_prog_report *report;
  bool number_boundaries;
  int active_at[NP_PROG_MAX_STEPS];
  int active_depth[NP_PROG_MAX_STEPS];
} inline_plan;

static bool inline_error(inline_plan *p, int step, const char *reason) {
  snprintf(p->report->message, sizeof p->report->message, "Inlining at step %d: %s", step + 1, reason);
  return false;
}

/* Keep a source-width transfer in the stream so a test still skips the
   same number of stored words. The target needs only an absolute address. */
static int inline_jump(inline_plan *p, int step, int width) {
  const command *jump = command_width(p->catalog, p->catalog_size, "GTO0");
  if (!jump || (width && jump->count != width)) {
    inline_error(p, step, "the branch cannot preserve the source skip distance.");
    return -1;
  }
  int at = p->out->count;
  if (at + jump->count > NP_PROG_MAX_STEPS) {
    inline_error(p, step, "the expanded listing exceeds program capacity.");
    return -1;
  }
  memcpy(p->out->step + at, jump->steps, (size_t)jump->count * sizeof jump->steps[0]);
  p->out->count += jump->count;
  return at;
}

/* An absolute transfer can terminate digit entry even when the source
   routine no longer has a stored call, label, or return at that boundary. */
static bool inline_number_boundary(inline_plan *p, int step, const char *reason) {
  if (!p->number_boundaries) return inline_error(p, step, reason);
  int jump = inline_jump(p, step, 0);
  if (jump < 0) return false;
  p->destinations[jump] = p->out->count + 1;
  return true;
}

static int inline_skip(const inline_plan *p, int step) {
  int next = p->flow[step].next;
  if (next == p->source->count) return -1;
  return strstr(p->flow[step].name, ":SKIP2") ? next + 2 : p->flow[next].next;
}

/* Both outcomes have the same tail if the conditional only skips ordinary
   complete instructions. Keep that tail once. */
static bool inline_fallthrough(const flow_step flow[], int next, int past) {
  for (int i = next; i < past; i = flow[i].next)
    if (flow[i].next <= i || flow[i].next > past || label_instruction(flow[i].name) ||
        skips_instruction(flow[i].name) || number_entry_step(flow[i].name) ||
        !strcmp(flow[i].name, "R/S") || !strcmp(flow[i].name, "RTN")) return false;
  return true;
}

static bool inline_path(inline_plan *p, int step, int depth);

static bool inline_call(inline_plan *p, int step, int depth) {
  const np_program *source = p->source;
  int dest = flow_destination(p->flow, source->count, step, is_hp65(source->model));
  if (dest < 0 || dest >= source->count)
    return inline_error(p, step, "the call has no known destination.");
  int next = p->flow[dest].next;
  if (depth <= 0)
    return inline_error(p, step, "the calls can exceed the source return stack.");
  if (next >= source->count) return inline_error(p, step, "the call has no routine body.");
  if ((!strcmp(p->flow[next].name, "RTN") || number_entry_step(p->flow[next].name)) &&
      !inline_number_boundary(p, step, "the routine starts inside a number entry.")) return false;
  return inline_path(p, next, depth);
}

/* Clone each conditional outcome through its return. Branches in the
   clone only refer to the clone, while the original keyboard entries
   keep their definitions. */
static bool inline_path(inline_plan *p, int step, int depth) {
  const np_program *source = p->source;
  const flow_step *flow = p->flow;
  if (step < 0 || step >= source->count || !flow[step].next)
    return inline_error(p, step, "a path reaches the end or the middle of a grouped command.");
  if (p->active_at[step]) {
    /* A back edge within this copy keeps the same return point. A call
       that reaches an active copy at a different depth is recursive. */
    if (p->active_depth[step] != depth)
      return inline_error(p, step, "a recursive call needs a return at run time.");
    int jump = inline_jump(p, step, 0);
    if (jump < 0) return false;
    p->destinations[jump] = p->active_at[step];
    return true;
  }
  if (!strcmp(flow[step].name, "RTN")) return true;

  p->active_at[step] = p->out->count + 1;
  p->active_depth[step] = depth;
  bool ok;
  const char *name = flow[step].name;
  int next = flow[step].next;
  if (skips_instruction(name)) {
    int past = inline_skip(p, step);
    int width = strstr(name, ":SKIP2") ? 2 : 1;
    ok = past >= 0 && past < source->count && flow[past].next;
    if (!ok) inline_error(p, step, "the conditional skips outside a complete instruction.");
    int taken = -1, done = -1;
    bool shared = ok && inline_fallthrough(flow, next, past) && !number_entry_step(flow[past].name);
    ok = ok && copy_source_step(source, step, next, p->out, p->report) &&
         (taken = inline_jump(p, step, width)) >= 0;
    if (ok && shared) {
      done = inline_jump(p, step, 0);
      p->destinations[taken] = p->out->count + 1;
      ok = done >= 0 && copy_source_step(source, next, past, p->out, p->report);
      if (ok) {
        p->destinations[done] = p->out->count + 1;
        ok = inline_path(p, past, depth);
      }
    } else if (ok) {
      ok = inline_path(p, past, depth) && (done = inline_jump(p, step, 0)) >= 0;
      if (ok) {
        p->destinations[taken] = p->out->count + 1;
        ok = inline_path(p, next, depth);
        p->destinations[done] = p->out->count + 1;
      }
    }
  } else if (!strncmp(name, "GTO", 3)) {
    int dest = flow_destination(flow, source->count, step, false);
    if (dest < 0 || dest >= source->count)
      ok = inline_error(p, step, "the branch has no known destination.");
    else
      ok = (!number_entry_step(flow[dest].name) ||
            inline_number_boundary(p, step, "the jump separates number entries.")) &&
           inline_path(p, dest, depth);
  } else if (!strncmp(name, "GSB", 3)) {
    ok = inline_call(p, step, depth - 1) && inline_path(p, next, depth);
  } else if (!strncmp(name, "LBL", 3)) {
    bool boundary = next < source->count && number_entry_step(flow[next].name);
    ok = (!boundary || inline_number_boundary(p, step, "removing this label would join two number entries.")) &&
         inline_path(p, next, depth);
  } else {
    bool boundary = next < source->count && !strcmp(flow[next].name, "RTN") && number_entry_step(name);
    ok = copy_source_step(source, step, next, p->out, p->report) &&
         (!boundary || inline_number_boundary(p, step, "the return separates number entries.")) &&
         inline_path(p, next, depth);
  }
  p->active_at[step] = 0;
  return ok;
}

static bool inline_conditional_call(inline_plan *p, int test, int depth, int *end) {
  const flow_step *flow = p->flow;
  int call = flow[test].next, next = flow[call].next, past = inline_skip(p, test);
  if (past < next || past > p->source->count || (past < p->source->count && !flow[past].next) ||
      (past > next && (!flow[next].next || flow[next].next != past || label_instruction(flow[next].name) ||
       skips_instruction(flow[next].name) || number_entry_step(flow[next].name))))
    return inline_error(p, test, "the skip crosses the inlined call and part of another instruction.");
  int width = strstr(flow[test].name, ":SKIP2") ? 2 : 1;
  *end = past;
  int taken, done;
  if (!copy_source_step(p->source, test, call, p->out, p->report) ||
      (taken = inline_jump(p, test, width)) < 0 ||
      (done = inline_jump(p, test, 0)) < 0) return false;
  p->destinations[taken] = p->out->count + 1;
  if (!inline_call(p, call, depth) ||
      (next != past && !copy_source_step(p->source, next, past, p->out, p->report))) return false;
  p->destinations[done] = p->out->count + 1;
  return true;
}

static bool inline_branching_calls(const np_program *source, np_program *expanded,
                                  int destinations[NP_PROG_MAX_STEPS], const char *target,
                                  bool number_boundaries, np_prog_report *report) {
  flow_step flow[NP_PROG_MAX_STEPS] = {0};
  if (!describe_flow(source, flow)) return false;
  int depth = call_limit(source->model);
  if (!depth) return false;
  bool calls = false;
  for (int i = 0; i < source->count; i = flow[i].next) {
    if (label_instruction(flow[i].name) && label_index(flow[i].name + 3) < 0) return false;
    calls |= !strncmp(flow[i].name, "GSB", 3);
  }
  command *catalog = NULL;
  size_t count;
  if (!calls || !build_catalog(source->model, &catalog, &count)) return false;
  *expanded = *source;
  expanded->count = 0;
  memset(destinations, 0, NP_PROG_MAX_STEPS * sizeof destinations[0]);
  inline_plan plan = {.source = source, .out = expanded, .flow = flow, .catalog = catalog,
                      .catalog_size = count, .destinations = destinations, .report = report,
                      .number_boundaries = number_boundaries};
  bool ok = true;
  /* The HP-25 R/S can leave a typed number open at the first program step. */
  if (number_boundaries && (!strcmp(target, "25") || !strcmp(target, "25c")) &&
      number_entry_step(flow[0].name))
    ok = inline_number_boundary(&plan, 0, "the first step continues keyboard number entry.");
  bool inside_skip[NP_PROG_MAX_STEPS] = {0};
  for (int i = 0; i < source->count; i = flow[i].next) {
    if (!skips_instruction(flow[i].name)) continue;
    int next = flow[i].next, past = inline_skip(&plan, i);
    for (int j = next + 1; j < past && j < source->count; j++)
      inside_skip[j] = true;
  }
  for (int i = 0; ok && i < source->count;) {
    int next = flow[i].next;
    if (skips_instruction(flow[i].name) && next < source->count && !strncmp(flow[next].name, "GSB", 3))
      ok = inline_conditional_call(&plan, i, depth, &next);
    else if (!strncmp(flow[i].name, "GSB", 3))
      ok = !inside_skip[i] ? inline_call(&plan, i, depth) :
           inline_error(&plan, i, "a two-word skip also crosses this call.");
    else
      ok = copy_source_step(source, i, next, expanded, report);
    i = next;
  }
  if (ok)
    for (int i = 0; i < expanded->count; i++)
      if (destinations[i] == expanded->count + 1) destinations[i] = -1;
  free(catalog);
  return ok;
}
