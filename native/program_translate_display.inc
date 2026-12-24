/* SPDX-License-Identifier: GPL-2.0-or-later */

enum { DISPLAY_DIGITS = 11, DISPLAY_UNKNOWN_DIGIT = 10 };

static int display_mode(const char *name) {
  for (unsigned i = 0; i < sizeof hp6797_modes / sizeof hp6797_modes[0]; i++)
    if (!strncmp(name, hp6797_modes[i], 3)) return (int)i;
  return -1;
}

static bool dsp_digit(const char *name) {
  return !strncmp(name, "DSP", 3) && isdigit((unsigned char)name[3]) && !name[4];
}

static bool join_display(uint64_t *slot, uint64_t value) {
  uint64_t joined = *slot | value;
  if (joined == *slot) return false;
  *slot = joined;
  return true;
}

static uint64_t display_effect(const char *name, uint64_t state) {
  const unsigned mask = (1u << DISPLAY_DIGITS) - 1;
  int mode = display_mode(name);
  if (mode >= 0 && !name[3]) {
    unsigned digits = (unsigned)(state | state >> DISPLAY_DIGITS | state >> (2 * DISPLAY_DIGITS)) & mask;
    return (uint64_t)digits << (mode * DISPLAY_DIGITS);
  }
  if (!dsp_digit(name) && strcmp(name, "DSPI")) return state;
  unsigned digit = dsp_digit(name) ? name[3] - '0' : DISPLAY_UNKNOWN_DIGIT;
  uint64_t result = 0;
  for (int i = 0; i < 3; i++)
    if ((state >> (i * DISPLAY_DIGITS)) & mask)
      result |= UINT64_C(1) << (i * DISPLAY_DIGITS + digit);
  return result;
}

/* Use raw Topcat words. A conditional can skip the mode word and still
   execute the DSP word of what the catalog normally decodes as a pair. */
static bool topcat_display_states(const np_program *program, uint64_t states[], bool any_entry_mode,
                                  const int *inlined_jumps) {
  int count = program->count;
  flow_step *words = calloc((size_t)count, sizeof *words);
  if (!words) return false;
  int destinations[NP_PROG_MAX_STEPS];
  bool returns[NP_PROG_MAX_STEPS] = {0};
  for (int i = 0; i < count; i++) {
    char label[72];
    words[i].next = i + 1;
    if (inlined_jumps && inlined_jumps[i])
      snprintf(words[i].name, sizeof words[i].name, "GTO@%d",
               inlined_jumps[i] < 0 ? 0 : inlined_jumps[i]);
    else if (picker_label(program->model, &program->step[i], label))
      make_name(program->model, &program->step[i], label, words[i].name);
  }
  for (int i = 0; i < count; i++) {
    bool call = !strncmp(words[i].name, "GSB", 3);
    bool jump = !strncmp(words[i].name, "GTO", 3);
    destinations[i] = call || jump ? flow_destination(words, count, i, false) : -1;
    if (call) returns[(i + 1) % count] = true;
  }

  const uint64_t all = (UINT64_C(1) << (3 * DISPLAY_DIGITS)) - 1;
  uint64_t keyboard = any_entry_mode ? all : UINT64_C(1) << 2;  /* FIX 2 at power-on. */
  uint64_t return_modes = 0;
  bool changed;
  do {
    changed = join_display(&states[0], keyboard);
    for (int i = 0; i < count; i++) {
      const char *name = words[i].name;
      if (!strncmp(name, "LBL", 3)) changed |= join_display(&states[i], keyboard);
      if (returns[i]) changed |= join_display(&states[i], return_modes);
      if (!states[i]) continue;
      uint64_t next = *name ? display_effect(name, states[i]) : all;
      if (destinations[i] >= 0 && destinations[i] < count) {
        changed |= join_display(&states[destinations[i]], next);
      } else if (!strcmp(name, "GTOI") || !strcmp(name, "GSBI")) {
        /* A negative selector can enter at any stored word. */
        for (int j = 0; j < count; j++) changed |= join_display(&states[j], all);
      } else if (!strcmp(name, "GTO@0")) {
        changed |= join_display(&keyboard, next);
      } else if (!strcmp(name, "RTN")) {
        changed |= join_display(&keyboard, next);
        changed |= join_display(&return_modes, next);
      } else if (!strncmp(name, "GTO", 3) || !strncmp(name, "GSB", 3)) {
        changed |= join_display(&keyboard, all);
        changed |= join_display(&return_modes, all);
      } else {
        if (!strcmp(name, "R/S") && any_entry_mode) next = all;
        if (!strcmp(name, "R/S") || i + 1 == count) changed |= join_display(&keyboard, next);
        changed |= join_display(&states[(i + 1) % count], next);
        if (skips_instruction(name))
          changed |= join_display(&states[(i + 2) % count], next);
      }
    }
  } while (changed);
  free(words);
  return true;
}

static bool topcat_display_operand(const char *name, uint64_t states, char out[8]) {
  unsigned known = 0;
  int mode = display_mode(name);
  if (dsp_digit(name)) {
    for (int i = 0; i < 3; i++)
      if ((states >> (i * DISPLAY_DIGITS)) & ((1u << DISPLAY_DIGITS) - 1)) known |= 1u << i;
    if (!known || (known & (known - 1))) return false;
    for (int i = 0; i < 3; i++)
      if (known == (1u << i)) snprintf(out, 8, "%s%c", hp6797_modes[i], name[3]);
    return true;
  }
  if (mode >= 0 && !name[3]) {
    for (int i = 0; i < 3; i++) known |= (unsigned)(states >> (i * DISPLAY_DIGITS));
    known &= (1u << DISPLAY_DIGITS) - 1;
    if (!known || (known & (known - 1)) || known == (1u << DISPLAY_UNKNOWN_DIGIT)) return false;
    for (int i = 0; i < DISPLAY_UNKNOWN_DIGIT; i++)
      if (known == (1u << i)) snprintf(out, 8, "%s%d", hp6797_modes[mode], i);
    return true;
  }
  return false;
}

static bool simple_scientific(const char *model) {
  return !strcmp(model, "12c") || !strncmp(model, "38", 2);
}

static bool display_alias(const char *source, const char *target, const char *name, char out[8]) {
  if (!strncmp(source, "16c", 3) && strlen(name) == 6 && !strncmp(name, "FLOAT", 5)) {
    if (name[5] == '.') strcpy(out, "SCI6");
    else snprintf(out, 8, "FIX%c", name[5]);
    return true;
  }
  if (simple_scientific(source) && !strcmp(name, "SCI")) {
    strcpy(out, "SCI6");
    return true;
  }
  if (!strncmp(target, "16c", 3) && strlen(name) == 4 && !strncmp(name, "FIX", 3)) {
    snprintf(out, 8, "FLOAT%c", name[3]);
    return true;
  }
  if (!strcmp(name, "SCI6")) {
    if (!strncmp(target, "16c", 3)) strcpy(out, "FLOAT.");
    else if (simple_scientific(target)) strcpy(out, "SCI");
    else return false;
    return true;
  }
  return false;
}
