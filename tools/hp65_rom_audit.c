/* SPDX-License-Identifier: GPL-2.0-or-later */
/* Compare HP-65 cards with ROM-keyed HP-67/97 translations. This is a
   standalone audit for prepared ROMs, not a release-suite sweep. */
#include "app.h"
#include "card_library.h"
#include "debug_record.h"
#include "display_value.h"
#include "hp65_card.h"
#include "program_translate.h"
#include <ctype.h>
#include <float.h>
#include <inttypes.h>
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

enum { WORDS = NP_HP65_PROGRAM_STEPS, TRACE_MAX = 8192, MAX_SNAPSHOT = 1024 };
typedef struct {
  chip_t *chip;
  int reg, index;
  uint64_t value;
} saved_value;
typedef struct {
  saved_value values[MAX_SNAPSHOT];
  size_t count;
} snapshot;
typedef struct {
  char name[48];
  int width;
} source_command;

typedef struct {
  uint64_t base, exponent, result;
  unsigned visits;
  bool returned;
} power_call;
typedef struct trial trial;

struct trial {
  np_app *app;
  const np_program *program;
  bool hp65, r8_index;
  snapshot initial;
  uint64_t fetch;
  int trace[TRACE_MAX], length, last_step, key;
  bool complete, fault, trace_full;
  unsigned stop, flags, display_digits, register_reads, wait_cycles;
  char display[64], number_display[64];
  unsigned displayed_places;
  uint64_t values[14];
  const source_command *commands;
  power_call power[WORDS];
  int pending_power;
  snapshot *entry;
  void (*observe)(trial *, int);
  void *observer;
};

static void collect_source(trial *run, int line);
static void reset_source(trial *run);

static bool card_source(const char *path, np_program *program, char *text, size_t size) {
  FILE *file = fopen(path, "rb");
  if (!file) return false;
  size_t length = fread(text, 1, size - 1, file);
  bool ok = !ferror(file) && feof(file);
  if (fclose(file) || !ok) return false;
  text[length] = 0;
  return !memchr(text, 0, length) && np_hp65_card_program(text, program);
}

typedef struct {
  const np_program *program;
  source_command *commands;
} decoder;

static bool decode(const char *name, const np_prog_step *steps, int count, void *arg) {
  decoder *d = arg;
  for (int i = 0; i + count <= d->program->count; i++) {
    source_command *out = &d->commands[i];
    if (count <= out->width) continue;
    int j = 0;
    for (; j < count; j++) {
      const np_prog_step *input = &d->program->step[i+j];
      if (input->count != steps[j].count) break;
      int k = 0;
      for (; k < input->count && !strcmp(input->code[k], steps[j].code[k]); k++) {}
      if (k < input->count) break;
    }
    if (j == count) {
      out->width = count;
      snprintf(out->name, sizeof out->name, "%s", name);
    }
  }
  return true;
}

static unsigned read_registers(const source_command commands[WORDS]) {
  unsigned reads = 0;
  for (int i = 0; i < WORDS; i++) {
    const char *name = commands[i].name;
    size_t length = strlen(name);
    if (!strcmp(name, "DSZ:SKIP2")) reads |= 1u << 12;
    if (!(length == 4 && !strncmp(name, "RCL", 3)) &&
        !(length == 5 && !strncmp(name, "STO", 3))) continue;
    char reg = name[length - 1];
    if (reg >= '1' && reg <= '9') reads |= 1u << (reg - '1' + 5);
  }
  return reads;
}

static int listing(const np_program *program, bool print, int *added_labels) {
  source_command commands[NP_PROG_MAX_STEPS] = {0};
  np_program_visit_commands(program->model, decode, &(decoder){program, commands});
  int instructions = 0;
  for (int i = 0; i < program->count; i += commands[i].width ? commands[i].width : 1) {
    const char *name = commands[i].name;
    if (strcmp(name, "NOP")) instructions++;
    if (added_labels && !strncmp(name, "LBL", 3) && !program->step[i].line) (*added_labels)++;
    if (print && strcmp(name, "NOP")) printf("%d\t%s\n", i + 1, name);
  }
  return instructions;
}

static uint64_t cpu(np_app *app, const char *name) {
  chip_t *chip = sim_get_next_chip(app->sim, NULL);
  uint64_t value = 0;
  int reg = sim_find_register(app->sim, chip, (char *)name);
  if (reg >= 0) sim_read_register(app->sim, chip, reg, 0, &value);
  return value;
}

static uint64_t ram(np_app *app, int address) {
  uint64_t value = 0;
  sim_read_ram(app->sim, address, &value);
  return value;
}

static int storage_address(const trial *run, int reg) {
  if (run->hp65) return reg * 10;
  return reg == 8 && run->r8_index ? 15 : reg;
}

static void fetch(sim_t *sim, void *arg) {
  trial *run = arg;
  sim_debug_record *debug = sim_record_current(sim);
  if (!debug || debug->fetch_cycle == run->fetch) return;
  run->fetch = debug->fetch_cycle;
  int step = (int)debug->current_step.number;
  if (step < 1) return;
  if (!run->hp65)
    step = step <= run->program->count ? run->program->step[step - 1].line : 0;
  if (run->observe) run->observe(run, step);
  if (run->pending_power && step != run->pending_power) {
    power_call *power = &run->power[run->pending_power - 1];
    power->result = cpu(run->app, "b");
    power->returned = true;
    run->pending_power = 0;
  }
  if (step <= 0) return;
  if (step != run->last_step) {
    if (run->length == TRACE_MAX) run->trace_full = true;
    else run->trace[run->length++] = step;
    if (!run->hp65 && step <= WORDS && !strcmp(run->commands[step - 1].name, "Y^X")) {
      /* At the 67/97 fetch hook the program pointer is in C and X is in B. */
      power_call *power = &run->power[step - 1];
      power->visits++;
      power->base = cpu(run->app, "y");
      power->exponent = cpu(run->app, "b");
      power->returned = false;
      run->pending_power = step;
    }
  }
  run->last_step = step;
}

static bool read_display_number(const char *display, char *out, size_t size) {
  if (np_value_number(display, '.', true, out, size)) return true;
  /* A full-width scientific mantissa fills the gap before a negative
     exponent on these LED displays. */
  const char *minus = strrchr(display, '-');
  if (!minus || minus == display || strspn(minus + 1, "0123456789") != 2 ||
      strspn(minus + 3, " ") != strlen(minus + 3))
    return false;
  char scientific[64];
  int written = snprintf(scientific, sizeof scientific, "%.*sE%s",
                         (int)(minus - display), display, minus);
  return written > 0 && (size_t)written < sizeof scientific &&
         np_value_number(scientific, '.', true, out, size);
}

static bool display_rounds_x(const trial *run);

static void settled(trial *run) {
  np_app *app = run->app;
  sim_t *sim = app->sim;
  if (run->hp65) {
    addr_t pc;
    int ticks = 0;
    while (sim_current_pc(sim, &pc) && pc != 00534 && ticks++ < 4096)
      sim_advance(sim, 1);
  }
  run->values[0] = cpu(app, "c");
  run->values[1] = cpu(app, run->hp65 ? "d" : "y");
  run->values[2] = cpu(app, run->hp65 ? "e" : "z");
  run->values[3] = cpu(app, run->hp65 ? "f" : "t");
  run->values[4] = run->hp65 ? ram(app, 0) : cpu(app, "m2");
  for (int i = 1; i <= 9; i++)
    run->values[i+4] = ram(app, storage_address(run, i));
  uint64_t flags = run->hp65 ? cpu(app, "hp65_flags") : ram(app, 0x3e);
  run->flags = run->hp65 ? ((flags >> 4) & 1) | ((flags >> 5) & 2)
                        : ((flags >> 8) & 1) | ((flags >> 11) & 2);
  run->display_digits = (unsigned)(flags >> 24) & 15;
  run->stop = sim_program_position_now(sim).number;
  if (!run->hp65 && run->stop > 1 && run->stop <= (unsigned)run->program->count + 1)
    run->stop = (unsigned)run->program->step[run->stop - 2].line;
  const char *shown = np_display_text(app);
  for (int i = 0; ; i++) {
    const char *point = strchr(shown, '.');
    run->displayed_places = point ? (unsigned)strspn(point + 1, "0123456789") : 0;
    if ((read_display_number(shown, run->number_display, sizeof run->number_display) &&
         display_rounds_x(run)) || !strncmp(shown, "Error", 5) ||
        run->fault || !run->complete || i == 24) break;
    sim_advance(sim, 257);
    shown = np_display_text(app);
  }
  size_t at = 0;
  for (const char *p = shown; *p && at < sizeof run->display - 1; p++)
    if (*p != ' ') run->display[at++] = *p;
  run->display[at] = 0;
}

/* Save the same chip registers and RAM as the state writer. Keep the
   already opened ROM in memory while replaying independent scenarios. */
static bool checkpoint(trial *run, snapshot *state, bool restore) {
  sim_t *sim = run->app->sim;
  if (restore) {
    sim_reset(sim);
    sim_event(sim,NULL,event_restore_starting,0,0,NULL);
    for (size_t i = 0; i < state->count; i++) {
      saved_value *v = &state->values[i];
      if (v->chip ? !sim_write_register(sim,v->chip,v->reg,v->index,&v->value)
                  : !sim_write_snapshot_ram(sim,v->index,&v->value)) return false;
    }
    sim_event(sim,NULL,event_restore_completed,0,0,NULL);
    return true;
  }

  state->count = 0;
  for (chip_t *chip = sim_get_next_chip(sim,NULL); chip; chip = sim_get_next_chip(sim,chip)) {
    const chip_info_t *info = sim_get_chip_info(sim,chip);
    for (int reg = info->multiple ? 1 : 0; reg < sim_get_reg_count(sim,chip); reg++) {
      const reg_info_t *r = sim_get_register_info(sim,chip,reg);
      for (int index = 0; index < r->array_element_count; index++) {
        if (state->count == MAX_SNAPSHOT) return false;
        saved_value *v = &state->values[state->count++];
        *v = (saved_value){.chip=chip,.reg=reg,.index=index};
        if (!sim_read_register(sim,chip,reg,index,&v->value)) return false;
      }
    }
  }
  for (addr_t address = 0; address < sim_get_max_ram_addr(sim); address++) {
    uint64_t value;
    if (!sim_read_snapshot_ram(sim,address,&value)) continue;
    if (state->count == MAX_SNAPSHOT) return false;
    state->values[state->count++] = (saved_value){.index=address,.value=value};
  }
  return true;
}

static bool execute(trial *run, const char *input, int key, bool restore) {
  sim_t *sim = run->app->sim;
  if (restore && !checkpoint(run,&run->initial,true)) return false;
  char script[512];
  int written = snprintf(script, sizeof script, "model: %s\nkeys: %s\n", run->program->model, input);
  if (written < 0 || (size_t)written >= sizeof script) return false;
  if (*input && np_script_run(run->app, script, NULL) != NP_PROG_OK) return false;
  run->key = key;
  if (run->entry && !checkpoint(run, run->entry, false)) return false;
  if (run->observe == collect_source) reset_source(run);
  sim_debug_record *debug = sim_program_open(sim);
  if (!debug) return false;
  debug->program_view = true;
  debug->program_executing = false;
  debug->fetch_cycle = 0;
  run->fetch = 0;
  run->last_step = run->length = 0;
  run->pending_power = 0;
  memset(run->power, 0, sizeof run->power);
  run->trace_full = false;
  sim_set_instruction_hook(sim, fetch, run);
  if (key >= 0) {
    sim_key(sim, key, true);
    sim_advance(sim, 2000);
    sim_key(sim, key, false);
  }
  run->fault = false;
  unsigned cycles = run->wait_cycles > 500000 ? run->wait_cycles : 500000;
  for (unsigned time = 0; time < cycles; time += 2048) {
    sim_advance(sim, 2048);
    addr_t pc;
    /* The 65 blinks X in its ROM error loop. The debugger's ordinary
       program-idle address is never reached on this path. */
    if ((run->hp65 && sim_current_pc(sim,&pc) && pc >= 00451 && pc <= 00456 &&
         (cpu(run->app,"s") & 0x20)) ||
        (!run->hp65 && !strncmp(np_display_text(run->app),"Error",5))) {
      run->fault = true;
      break;
    }
    if (!debug->program_executing && time >= 8192) break;
  }
  run->complete = !debug->program_executing || run->fault;
  sim_set_instruction_hook(sim, NULL, NULL);
  debug->program_view = false;
  debug->program_executing = false;
  settled(run);
  if (run->pending_power && run->complete && !run->fault) {
    power_call *power = &run->power[run->pending_power - 1];
    power->result = run->values[0];
    power->returned = true;
  }
  if (run->fault) strcpy(run->display,"Error");
  return true;
}

static bool approximate(const char *name) {
  static const char *const math[] = {
    "Y^X", "E^X", "10^X", "FACT", "SIN", "COS", "TAN", "SIN^-1",
    "COS^-1", "TAN^-1", "R->P", "R<-P",
  };
  for (size_t i = 0; i < sizeof math / sizeof math[0]; i++)
    if (!strcmp(name, math[i])) return true;
  return false;
}

static double number(uint64_t word) {
  if (!word) return 0;
  double magnitude = 0;
  for (int nibble = 12; nibble >= 3; nibble--) {
    unsigned digit = (word >> (4*nibble)) & 15;
    if (digit > 9) return NAN;
    magnitude = 10*magnitude + digit;
  }
  if (!magnitude) return 0;
  unsigned sign = word >> 52, hundreds = (word >> 8) & 15;
  unsigned tens = (word >> 4) & 15, ones = word & 15;
  if ((sign && sign != 9) || (hundreds && hundreds != 9) || tens > 9 || ones > 9)
    return NAN;
  int exp = (int)(hundreds * 100 + tens * 10 + ones);
  if (exp >= 900) exp -= 1000;
  return (sign ? -1 : 1) * magnitude * pow(10.0, exp - 9);
}

static bool near(uint64_t a, uint64_t b) {
  double x = number(a), y = number(b);
  return fabs(x-y) <= 3e-8 * fmax(fabs(x),fabs(y));
}

static bool zero(uint64_t value) {
  return (value & UINT64_C(0x0ffffffffff000)) == 0;
}

typedef struct {
  unsigned taint, equality, live_stack, live_flags;
  bool scratch9;
  int display_digits;
} effects;

static effects trace_effects(const trial *run, const source_command *commands,
                             const uint8_t stack_live_after[WORDS], effects prior) {
  /* These bits follow X/Y/Z/T, LAST X and the nine user registers.
     Entered digits form an exact new X. At a lift, the old X can still
     reach Y. Stack shuffles are handled before arithmetic. */
  effects e = prior;
  e.equality = 0;
  e.live_stack = 31;
  for (int i = 0; i < WORDS; i++) {
    const char *name = commands[i].name;
    char flag = (!strncmp(name, "FS?", 3) || !strncmp(name, "FC?", 3)) ? name[3] : 0;
    if (flag == '1' || flag == '2') e.live_flags |= 1u << (flag - '1');
  }
  bool entry = false;
  for (int j = 0; j < run->length; j++) {
    int word = run->trace[j];
    if (word < 1 || word > WORDS) continue;
    const char *name = commands[word-1].name;
    if ((!strncmp(name, "FIX", 3) || !strncmp(name, "SCI", 3)) &&
        isdigit((unsigned char)name[3]))
      e.display_digits = name[3] - '0';
    unsigned t = e.taint;
    unsigned stack = t & 15, last = t & 16, registers = t & ~31u;
    bool digit = (name[0] && !name[1] && strchr("0123456789.",name[0])) || !strcmp(name,"EEX");
    if (digit) {
      e.taint = registers | last | (entry ? stack : (stack << 1) & 14);
    } else if (!strcmp(name,"CLX")) {
      e.taint &= ~1u;
    } else if (!strcmp(name,"ENTER")) {
      e.taint = registers | last | ((stack << 1) & 14) | (stack & 1);
    } else if (!strcmp(name,"CLSTK")) {
      e.taint &= ~15u;
    } else if (!strcmp(name,"CLREG")) {
      e.taint &= 31u;
      e.scratch9 = false;
    } else if (!strcmp(name,"X<>Y")) {
      e.taint = (t & ~3u) | ((t & 1) << 1) | ((t & 2) >> 1);
    } else if (!strcmp(name,"RDOWN")) {
      e.taint = registers | last | (stack >> 1) | ((stack & 1) << 3);
    } else if (!strcmp(name,"RUP")) {
      e.taint = registers | last | ((stack << 1) & 15) | (stack >> 3);
    } else if (!strncmp(name,"STO",3) || !strncmp(name,"RCL",3)) {
      size_t n = strlen(name);
      char reg = name[n-1];
      if (reg >= '1' && reg <= '9') {
        unsigned mask = 1u << (reg - '1' + 5);
        if (name[0] == 'R')
          e.taint = registers | last | (stack & 14) | ((stack << 1) & 14) | ((t & mask) != 0);
        else {
          e.taint = (t & ~mask) | ((t & 1) || (n == 5 && (t & mask)) ? mask : 0);
          if (reg == '9') e.scratch9 = false;
        }
      }
    } else if (!strcmp(name,"LASTX")) {
      e.taint = registers | last | (stack & 14) | ((stack << 1) & 14) | (last != 0);
    } else if (strstr(name,":SKIP2") && name[0] == 'X') {
      if ((stack & 3) && (!strncmp(name,"X=Y?",4) || !strncmp(name,"X!=Y?",5))) {
        int next = word + commands[word-1].width;
        if (j+1 < run->length) {
          if (run->trace[j+1] == next) e.equality |= 1;
          if (run->trace[j+1] == next + 2) e.equality |= 2;
        }
      }
      e.scratch9 = true;
    } else if (!strcmp(name,"DSZ:SKIP2")) {
      /* The decrement only depends on R8. */
    } else if (approximate(name) || !strcmp(name,"LN") || !strcmp(name,"LOG") ||
               !strcmp(name,"INV") || !strcmp(name,"SQRT") || !strcmp(name,"X^2") ||
               !strcmp(name,"ABS") || !strcmp(name,"INT") || !strcmp(name,"FRAC") ||
               strstr(name,"H.MS") || (name[0] && !name[1] && strchr("+-*/",name[0]))) {
      bool binary = !strcmp(name,"Y^X") || strstr(name,"H.MS+") || strstr(name,"H.MS-") ||
                    (!name[1] && strchr("+-*/",name[0]));
      bool polar = !strcmp(name,"R->P") || !strcmp(name,"R<-P");
      unsigned x = approximate(name) || (stack & (binary || polar ? 3u : 1u));
      if (binary) stack = (stack >> 1) | (stack & 8);
      stack = (stack & ~1u) | x;
      if (polar) stack |= 2;
      e.taint = registers | ((t & 1) << 4) | stack;
      if (polar || strstr(name,"SIN") || strstr(name,"COS") || strstr(name,"TAN"))
        e.scratch9 = true;
    }
    entry = digit;
  }
  if (run->complete && !run->fault && run->length) {
    int stop = run->trace[run->length - 1];
    const char *name = commands[stop - 1].name;
    if (!strcmp(name, "RTN") || !strcmp(name, "R/S"))
      e.live_stack = stack_live_after[stop - 1] | 1;
  }
  return e;
}

static bool error_display(const char *s) {
  return !strncmp(s, "Error", 5) || !strcmp(s, "OF");
}

/* Source digits and prefix operands can be fetched separately. Match
   each handled command by its starting word, omitting nonexecuting
   labels and the cleared NOP padding. */
static void normalize(trial *run, const source_command *commands) {
  int size = 0;
  int operand = 0, end = 0;
  for (int i = 0; i < run->length; i++) {
    int line = run->trace[i];
    if (line < 1 || line > WORDS) continue;
    if (run->hp65 && line == operand && operand < end) {
      operand++;
      continue;
    }
    const source_command *cmd = &commands[line - 1];
    operand = line + 1;
    end = line + cmd->width;
    if (!strncmp(cmd->name,"LBL",3) || !strcmp(cmd->name,"NOP")) continue;
    run->trace[size++] = line;
  }
  run->length = size;
}

static bool correct_power(const trial *target, int word) {
  if (word < 1 || word > WORDS) return false;
  const power_call *power = &target->power[word - 1];
  if (power->visits != 1 || !power->returned) return false;
  double base = number(power->base), exponent = number(power->exponent);
  if ((base == 0 && exponent <= 0) || (base < 0 && exponent != trunc(exponent))) return false;
  double expected = pow(base, exponent), actual = number(power->result);
  return isfinite(expected) && (expected || !base) &&
         fabs(expected - actual) <= fabs(expected) * 3e-8;
}

#include "hp65_math_oracle.inc"
#include "hp65_lockstep.inc"
#include "hp65_math_calibration.inc"

static bool display_rounds_x(const trial *run) {
  if (!run->number_display[0]) return false;
  const char *scientific = strchr(run->number_display, 'E');
  int exponent = scientific ? (int)strtol(scientific + 1, NULL, 10) : 0;
  double shown = strtod(run->number_display, NULL);
  double x = number(run->values[0]);
  return fabs(shown - x) <= 0.5000001 * pow(10, exponent - (int)run->displayed_places);
}

enum { NATIVE_FORMAT = 1, EXTENDED_POWER = 2, CANCELLATION = 4, DEAD_STACK = 8 };

static unsigned compare(const trial *a, const trial *b, effects e, bool *rounded, unsigned *allowed) {
  if (a->trace_full || b->trace_full) return 1u << 21;
  size_t count = (size_t)(a->length < b->length ? a->length : b->length);
  bool same_prefix = !memcmp(a->trace,b->trace,count * sizeof *a->trace);
  bool ae = error_display(a->display), be = error_display(b->display);
  bool same_path = same_prefix && a->length == b->length;
  unsigned flags = same_path ? 0 : 1u << 19;
  if (ae && be) return flags;
  if (ae != be) {
    if (ae && b->complete && a->length && a->length <= b->length && same_prefix &&
        !strcmp(a->commands[a->trace[a->length - 1] - 1].name, "Y^X") &&
        correct_power(b, a->trace[a->length - 1])) {
      *allowed |= EXTENDED_POWER;
      return 0;
    }
    return 2;
  }
  if (!a->complete || !b->complete)
    return !a->complete && !b->complete && count >= 32 && same_prefix ? 1u << 20 : 1;
  flags |= (a->stop != b->stop ? 4 : 0) | (((a->flags ^ b->flags) & e.live_flags) ? 8 : 0);
  bool same_visible_number = display_rounds_x(a) && display_rounds_x(b) &&
      strtod(a->number_display, NULL) == strtod(b->number_display, NULL);
  bool matching_x = false;
  for (int i = 0; i < 14; i++) {
    if (i >= 5 && (!(a->register_reads & (1u << i)) || (i == 13 && e.scratch9))) continue;
    if (a->values[i] == b->values[i] || (zero(a->values[i]) && zero(b->values[i]))) {
      if (!i) matching_x = true;
      continue;
    }
    if ((e.taint & (1u << i)) && near(a->values[i], b->values[i])) {
      *rounded = true;
      if (!i) matching_x = true;
    } else if (!i && (e.taint & 1) && same_visible_number) {
      *allowed |= CANCELLATION;
      *rounded = matching_x = true;
    } else if (i < 5 && !flags && !(e.live_stack & (1u << i))) {
      *allowed |= DEAD_STACK;
    } else {
      flags |= 16u << i;
    }
  }
  if (e.display_digits >= 0 && (unsigned)e.display_digits != b->display_digits)
    flags |= 1u << 18;
  if (strcmp(a->display, b->display)) {
    if (matching_x)
      *allowed |= NATIVE_FORMAT;
    else
      flags |= 1u << 18;
  }
  return flags;
}

typedef struct {
  const char *path;
  int entry;
  const char *input[3];
} directed_case;

enum { MODELS = 3, MAX_RESUMES = 12, MAX_RECIPES = 18, STABLE_RECIPES = 3 };
typedef struct {
  bool instruction[MODELS][WORDS];
  unsigned char branch[MODELS][WORDS];
  bool expected[WORDS];
  unsigned progress, full_runs, prompts, prompt_visits, recipes, capped;
  unsigned post_error;
} coverage;

static bool executable(const source_command *cmd) {
  return cmd->width && strncmp(cmd->name, "LBL", 3) && strcmp(cmd->name, "NOP");
}

static void expect_path(coverage *covered, const source_command commands[WORDS], int start) {
  for (int step = start; step < WORDS && !covered->expected[step]; ) {
    const source_command *cmd = &commands[step];
    if (!cmd->width) return;
    covered->expected[step] = true;
    int next = step + cmd->width;
    if (strstr(cmd->name, ":SKIP2")) expect_path(covered, commands, (next + 2) % WORDS);
    step = next;
  }
}

static int next_executable(const source_command commands[WORDS], int step) {
  for (int i = 0; i < WORDS; i++) {
    step %= WORDS;
    if (executable(&commands[step])) return step + 1;
    step += commands[step].width ? commands[step].width : 1;
  }
  return 0;
}

static void cover(coverage *covered, const trial runs[MODELS], const source_command commands[WORDS]) {
  for (int m = 0; m < MODELS; m++) {
    const trial *run = &runs[m];
    for (int i = 0; i < run->length; i++) {
      int word = run->trace[i] - 1;
      if (!covered->instruction[m][word]) {
        covered->instruction[m][word] = true;
        covered->progress++;
      }
      if (i + 1 == run->length || !strstr(commands[word].name, ":SKIP2")) continue;
      int next = word + commands[word].width;
      int take = next_executable(commands, next), skip = next_executable(commands, next + 2);
      if (take == skip) continue;
      int successor = run->trace[i + 1];
      unsigned side = successor == take ? 1 : successor == skip ? 2 : 0;
      if (side && !(covered->branch[m][word] & side)) {
        covered->branch[m][word] |= side;
        covered->progress++;
      }
    }
  }
}

static void coverage_report(const char *path, const coverage *covered, const source_command commands[WORDS]) {
  fprintf(stderr, "%s\tcoverage\t%u\t%u\t%u\t%u\t%u", path, covered->full_runs,
          covered->prompts, covered->prompt_visits, covered->recipes, covered->capped);
  fputc('\t', stderr);
  for (int i = 0; i < WORDS; i++)
    if (covered->expected[i] && executable(&commands[i]))
      fprintf(stderr, "%d,", i + 1);
  fputc('\t', stderr);
  for (int i = 0; i < WORDS; i++)
    if (covered->expected[i] && strstr(commands[i].name, ":SKIP2"))
      fprintf(stderr, "%d,", i + 1);
  for (int m = 0; m < MODELS; m++) {
    fputc('\t', stderr);
    for (int i = 0; i < WORDS; i++)
      if (covered->instruction[m][i]) fprintf(stderr, "%d,", i + 1);
    fputc('\t', stderr);
    for (int i = 0; i < WORDS; i++)
      if (covered->branch[m][i]) fprintf(stderr, "%d:%u,", i + 1, covered->branch[m][i]);
  }
  fputc('\n', stderr);
}

static void inspect_post_error(const char *path, size_t set, const char *phase, trial runs[MODELS],
                               coverage *covered) {
  unsigned stops = 0;
  for (int m = 0; m < MODELS; m++) {
    if (error_display(runs[m].display) || fabs(number(runs[m].values[0])) >= 9.999999999e99)
      stops |= 1u << m;
  }
  if (!stops || (covered->post_error & (1u << stops))) return;
  covered->post_error |= 1u << stops;
  fprintf(stderr, "%s\tpost-error R/S\t%s\t%zu\t%x", path, phase, set, stops);
  for (int m = 0; m < MODELS; m++) {
    trial probe = runs[m];
    probe.observe = NULL;
    probe.observer = NULL;
    probe.entry = NULL;
    snapshot before;
    bool saved = checkpoint(&probe, &before, false);
    bool observed = saved && execute(&probe, "", m == 2 ? 51 : 84, false);
    bool restored = saved && checkpoint(&probe, &before, true);
    fprintf(stderr, "\t%s@%u/%s", observed && restored ? probe.display : "incomplete",
            observed && restored ? probe.stop : 0, observed && restored && probe.complete ? "stopped" : "open");
  }
  fputc('\n', stderr);
}

static bool report_trial(const char *path, const char *input, int entry, size_t set,
                         trial runs[3], const source_command commands[WORDS],
                         const uint8_t stack_live_after[WORDS], const char *phase,
                         const char *expected, coverage *covered, effects *prior) {
  for (int m = 0; m < 3; m++) normalize(&runs[m],commands);
  cover(covered, runs, commands);
  effects e = trace_effects(&runs[0],commands,stack_live_after,*prior);
  *prior = e;
  bool rounded = false;
  unsigned allowed67 = 0, allowed97 = 0;
  unsigned diff67 = compare(&runs[0],&runs[1],e,&rounded,&allowed67);
  unsigned diff97 = compare(&runs[0],&runs[2],e,&rounded,&allowed97);
  if ((allowed67 & allowed97 & EXTENDED_POWER) &&
      compare(&runs[1],&runs[2],e,&rounded,&allowed67))
    diff67 |= 2;
  replay_result replay[2] = {0};
  if (runs[0].observer) {
    if (allowed67 & EXTENDED_POWER) diff67 |= 2;
    if (allowed97 & EXTENDED_POWER) diff97 |= 2;
  }
  if (runs[0].observer && (diff67 || diff97 || expected || !strcmp(phase, "directed"))) {
    lockstep_trace *source = runs[0].observer;
    if (source->verbose)
      fprintf(stderr, "%s\tlockstep\t%s\t%zu\t%c\t%s\n",
              path, phase, set, entry < 0 ? 'K' : entry < 5 ? 'A'+entry : 'R', input);
    for (int model = 1; model < 3; model++)
      replay[model - 1] = replay_target(source, &runs[0], &runs[model]);
  }
  printf("%s\t%s\t%c\t%zu\t%x\t%x\t%d\t%u",path,input,entry < 0 ? 'K' : entry < 5 ? 'A'+entry : 'R',
         set,diff67,diff97,rounded,e.equality);
  for (int m = 0; m < 3; m++) {
    trial *r = &runs[m];
    printf("\t%s@%u/%x",r->display,r->stop,r->flags);
    for (int i = 0; i < 14; i++) printf(",%014" PRIx64,r->values[i]);
    putchar('\t');
    for (int i = 0; i < r->length; i++) printf("%s%d",i ? "," : "",r->trace[i]);
  }
  int last = runs[0].length ? runs[0].trace[runs[0].length - 1] : 0;
  bool clean = last && !strcmp(commands[last - 1].name, "RTN");
  if (last && !strcmp(commands[last - 1].name, "R/S")) {
    /* A final explicit stop also completes a run, even when the
       program has no RTN before its cleared padding. */
    clean = true;
    for (int i = last; clean && i < WORDS; i += commands[i].width ? commands[i].width : 1)
      clean = !executable(&commands[i]);
  }
  for (int m = 0; clean && m < MODELS; m++)
    clean = runs[m].complete && !error_display(runs[m].display);
  if (clean && !diff67 && !diff97) covered->full_runs++;
  printf("\t%x\t%x\t%s\t%d", allowed67, allowed97, phase, clean);
  for (int model = 0; model < 2; model++) {
    replay_result *r = &replay[model];
    printf("\t%s\t%u\t%u\t%" PRIx64 "\t%014" PRIx64 "/%014" PRIx64 "\t%s\t%014" PRIx64 "/%014" PRIx64 "\t%s",
           replay_name(r->status), r->steps, r->word, r->difference, r->source, r->target,
           r->word ? commands[r->word - 1].name : "", r->input_x, r->input_y, r->cause ? r->cause : "");
  }
  printf("\t%s", expected ? expected : "");
  for (int m = 0; m < MODELS; m++)
    printf("\t%s", display_rounds_x(&runs[m]) ? runs[m].number_display : "");
  putchar('\n');
  if (runs[0].observer && (diff67 || diff97) && strcmp(phase, "directed"))
    inspect_post_error(path, set, phase, runs, covered);
  return !diff67 && !diff97;
}

static bool defined_entry(const source_command commands[WORDS], unsigned entry_keys, int entry) {
  if (entry == 5) return true;
  if (strncmp(commands[0].name, "LBL", 3) &&
      ((entry_keys ? entry_keys : 1) & (1u << entry))) return true;
  for (int i = 0; i < WORDS; i += commands[i].width ? commands[i].width : 1)
    if (!strncmp(commands[i].name, "LBL", 3) && commands[i].name[3] == 'A' + entry)
      return true;
  return false;
}

static bool resume_at(const source_command commands[WORDS], int line) {
  if (line < 1 || line > WORDS) return false;
  if (!strcmp(commands[line - 1].name, "R/S")) return true;
  if (strcmp(commands[line - 1].name, "RTN")) return false;
  for (int i = line; i < WORDS; i += commands[i].width ? commands[i].width : 1) {
    if (!strcmp(commands[i].name, "NOP")) continue;
    return strncmp(commands[i].name, "LBL", 3) != 0;
  }
  return false;
}

static int entry_key(int model, int entry) {
  return entry < 0 ? -1 : entry < 5 ? 11 + entry : model == 2 ? 51 : 84;
}

static bool preload(trial *run, unsigned seed) {
  static const uint64_t values[] = {
    0, UINT64_C(0x01000000000000), UINT64_C(0x02500000000999),
    UINT64_C(0x93000000000000), UINT64_C(0x05000000000001), UINT64_C(0x09000000000000),
  };
  np_app *app = run->app;
  if (!checkpoint(run, &run->initial, true)) return false;
  unsigned flags = seed % 4;
  if (run->hp65) {
    chip_t *chip = sim_get_next_chip(app->sim, NULL);
    int reg = sim_find_register(app->sim, chip, "hp65_flags");
    uint64_t state = cpu(app, "hp65_flags");
    state = (state & ~UINT64_C(0x50)) | ((flags & 1) << 4) | ((flags & 2) << 5);
    if (reg < 0 || !sim_write_register(app->sim, chip, reg, 0, &state)) return false;
  } else {
    uint64_t state = ram(app, 0x3e);
    state = (state & ~UINT64_C(0x1100)) | ((flags & 1) << 8) | ((flags & 2) << 11);
    if (!sim_write_ram(app->sim, 0x3e, &state)) return false;
  }
  for (int i = 1; i <= 9; i++) {
    uint64_t value = values[seed ? (seed + i) % (sizeof values / sizeof values[0]) : 0];
    if (i == 8 && run->r8_index) value = (uint64_t)(seed % 6) << 48;
    if (!sim_write_ram(app->sim, storage_address(run, i), &value)) return false;
  }
  return true;
}

static effects typed_input(effects prior) {
  /* New X is exact. Lift can move an older value into one of the higher
     stack levels. The keypad can also replace X with lift disabled. */
  prior.taint = (prior.taint & ~1u) | ((prior.taint << 1) & 14u);
  return prior;
}

static bool sequence(const char *path, trial runs[MODELS], const source_command commands[WORDS],
                     const uint8_t stack_live_after[WORDS], coverage *covered, unsigned recipe, unsigned entry_keys) {
  static const char *const values[] = {
    "0", "1", "2.5", "3 CHS", "12", "30", "45", "60", "90", "100", "360", "0.01",
  };
  snapshot before_resume[MODELS];
  snapshot before_next_entry[MODELS];
  effects prior = {.display_digits = -1};
  for (int m = 0; m < MODELS; m++)
    if (!preload(&runs[m], recipe)) return false;
  for (int index = 0; index < MODELS + 3; index++) {
    int entry = (index + (recipe >= 6 ? recipe - 5 : 0)) % 6;
    if (entry == 5 || !defined_entry(commands, entry_keys, entry)) continue;
    const char *input = values[(recipe * 3 + index) % (sizeof values / sizeof values[0])];
    prior = typed_input(prior);
    for (int m = 0; m < MODELS; m++)
      if (!execute(&runs[m], input, entry_key(m, entry), false)) return false;
    bool matched = report_trial(path, input, entry, recipe, runs, commands, stack_live_after,
                                "sequence", NULL, covered, &prior);
    if (!matched || error_display(runs[0].display) || error_display(runs[1].display) ||
        error_display(runs[2].display) || !runs[0].complete || !runs[1].complete || !runs[2].complete)
      break;
    for (int m = 0; m < MODELS; m++)
      if (!checkpoint(&runs[m], &before_next_entry[m], false)) return false;
    effects next_entry = prior;
    bool resumed[WORDS] = {0};
    for (int depth = 0; ; depth++) {
      int last = runs[0].length ? runs[0].trace[runs[0].length - 1] : 0;
      bool resume = matched && resume_at(commands, last);
      for (int m = 0; resume && m < MODELS; m++)
        resume = runs[m].complete && !error_display(runs[m].display);
      if (!resume || resumed[last - 1]) break;
      if (depth == MAX_RESUMES) {
        covered->capped++;
        break;
      }
      resumed[last - 1] = true;
      for (int m = 0; m < MODELS; m++)
        if (!checkpoint(&runs[m], &before_resume[m], false)) return false;
      effects before = prior;
      /* Explore both from the exact stop state. Alternate which run
         continues the recipe, so both can reach later prompts. */
      for (int branch = 0; branch < 2; branch++) {
        if (branch)
          for (int m = 0; m < MODELS; m++)
            if (!checkpoint(&runs[m], &before_resume[m], true)) return false;
        bool typed = (branch + recipe + depth) % 2 != 0;
        const char *value = typed ? values[(recipe + depth + index + 1) % (sizeof values / sizeof values[0])] : "";
        prior = typed ? typed_input(before) : before;
        for (int m = 0; m < MODELS; m++)
          if (!execute(&runs[m], value, entry_key(m, 5), false)) return false;
        matched = report_trial(path, value, 5, recipe, runs, commands, stack_live_after,
                               typed ? "resume with input" : "resume", NULL, covered, &prior);
        if (stack_live_after[last - 1] & NP_HP65_NUMBER_PROMPT) covered->prompt_visits++;
      }
    }
    /* Continue the A–E workflow from its own stop after both resume
       alternatives, keeping values stored by earlier entries. */
    for (int m = 0; m < MODELS; m++)
      if (!checkpoint(&runs[m], &before_next_entry[m], true)) return false;
    prior = next_entry;
  }
  return true;
}

/* A recipe line contains the card path, a new-sequence marker, an entry
   key and the keystrokes immediately preceding it on each calculator. */
static bool published_sequence(const char *recipe_file, const char *path, trial runs[MODELS],
                               const source_command commands[WORDS],
                               const uint8_t stack_live_after[WORDS], coverage *covered, unsigned entry_keys) {
  if (!recipe_file) return true;
  FILE *file = fopen(recipe_file, "r");
  if (!file) return false;
  char line[2048];
  effects prior = {.display_digits = -1};
  bool ok = true, running = false;
  size_t row = 0;
  while (ok && fgets(line, sizeof line, file)) {
    row++;
    line[strcspn(line, "\r\n")] = 0;
    char *cursor = strchr(line, '\t');
    if (!cursor) continue;
    *cursor++ = 0;
    if (strcmp(line, path)) continue;
    char *field[6] = {cursor};
    for (int i = 1; i < 6; i++) {
      char *tab = strchr(field[i - 1], '\t');
      if (!tab) { ok = false; break; }
      *tab = 0;
      field[i] = tab + 1;
    }
    if (!ok) break;
    bool reset = field[0][0] == '1';
    if (reset) {
      running = true;
      prior = (effects){.display_digits = -1};
    }
    if (!running) continue;
    unsigned wait = 0;
    char *wait_field = strchr(field[5], '\t');
    if (wait_field) {
      *wait_field++ = 0;
      unsigned long value = strtoul(wait_field, NULL, 10);
      if (value > 500000000) { ok = false; break; }
      wait = (unsigned)value;
    }
    int entry = field[1][0] == 'K' ? -1 : field[1][0] == 'R' ? 5 : field[1][0] - 'A';
    if (entry < -1 || entry > 5) { ok = false; break; }
    if (field[2][0]) prior = typed_input(prior);
    for (int m = 0; ok && m < MODELS; m++) {
      bool start = m && entry >= 0 && entry < 5 && !defined_entry(commands, entry_keys, entry);
      char input[512];
      if (start) {
        int len = snprintf(input, sizeof input, "%s %s", m == 1 ? "#35 #22" : "#24", field[m + 2]);
        if (len < 0 || (size_t)len >= sizeof input) { ok = false; break; }
      }
      runs[m].wait_cycles = wait;
      ok = execute(&runs[m], start ? input : field[m + 2], entry_key(m, start ? 5 : entry), reset);
    }
    if (ok) {
      report_trial(path, field[2], entry, row, runs, commands, stack_live_after,
                   "published", field[5], covered, &prior);
      for (int m = 0; m < MODELS; m++) {
        runs[m].wait_cycles = 0;
        running &= runs[m].complete && !error_display(runs[m].display);
      }
    }
  }
  return fclose(file) == 0 && ok;
}

static bool audit(const char *path, const char *dir, const np_program *source,
                  const char *text, np_program translated[2], const uint8_t stack_live_after[WORDS],
                  const directed_case *directed, const char *recipe_file, bool lockstep, bool verbose, bool r8_index, unsigned entry_keys) {
  const char *models[] = {"65","67","97"};
  const char *const inputs[] = {
    "", "0 ENTER 0 ENTER 0 ENTER 0", "1 ENTER 2 ENTER 3 ENTER 4",
    "3 ENTER 4 CHS ENTER 1 ENTER 2 CHS", "0.5 ENTER 1.5 ENTER 2.25 ENTER 0.25",
    "7 ENTER 5 ENTER 2 ENTER 2",
  };
  trial runs[3] = {0};
  source_command commands[WORDS] = {0};
  np_program_visit_commands("65", decode, &(decoder){source, commands});
  for (int i = source->count; i < WORDS; i++)
    commands[i] = (source_command){.name = "NOP", .width = 1};
  coverage covered = {0};
  lockstep_trace *recorded = lockstep ? calloc(1, sizeof *recorded) : NULL;
  snapshot entries[2];
  if (lockstep && !recorded) return false;
  if (recorded) {
    recorded->live = stack_live_after;
    recorded->verbose = verbose;
    runs[0].observer = recorded;
    runs[0].observe = collect_source;
    runs[1].entry = &entries[0];
    runs[2].entry = &entries[1];
  }
  for (int i = 0; i < WORDS; i += commands[i].width ? commands[i].width : 1)
    covered.expected[i] = true;
  for (int i = 0; i < WORDS; i++)
    if (covered.expected[i] && strstr(commands[i].name, ":SKIP2"))
      expect_path(&covered, commands, (i + commands[i].width + 2) % WORDS);
  for (int i = 0; i < source->count; i++)
    covered.prompts += !!(stack_live_after[i] & NP_HP65_NUMBER_PROMPT);
  bool ok = true;
  for (int m = 0; m < 3 && ok; m++) {
    char kml[4096];
    snprintf(kml,sizeof kml,"%s/%s/%s.kml",dir,models[m],models[m]);
    runs[m].program = m ? &translated[m-1] : source;
    runs[m].hp65 = m == 0;
    runs[m].r8_index = r8_index;
    runs[m].commands = commands;
    runs[m].register_reads = read_registers(commands);
    runs[m].app = np_open_for_keyboard(kml);
    if (!runs[m].app) { ok = false; break; }
    sim_advance(runs[m].app->sim, 100000);
    if (!m) {
      char error[256];
      ok = np_hp65_import_text(runs[m].app,text,error,sizeof error);
    } else {
      np_prog_report report = {0};
      ok = np_program_load(runs[m].app,&translated[m-1],&(np_prog_options){.clear = true},&report) == NP_PROG_OK;
      if (!ok) fprintf(stderr,"%s: %s: %s\n", path, models[m], report.message);
    }
    if (ok) ok = checkpoint(&runs[m],&runs[m].initial,false);
  }
  bool has_letter = false;
  for (int entry = 0; entry < 5; entry++) has_letter |= defined_entry(commands, entry_keys, entry);
  int first_entry = directed ? directed->entry : 0, last_entry = directed ? directed->entry : 5;
  for (size_t p = 0; ok && p < (directed ? 1 : sizeof inputs/sizeof inputs[0]); p++) {
    for (int entry = first_entry; ok && entry <= last_entry; entry++) {
      if (!directed && (entry == 5 ? has_letter : !defined_entry(commands, entry_keys, entry))) continue;
      for (int model = 0; ok && model < 3; model++) {
        int key = entry_key(model, entry);
        ok = execute(&runs[model], directed ? directed->input[model] : inputs[p], key, true);
      }
      if (!ok) break;
      effects prior = {.display_digits = -1};
      report_trial(path, directed ? directed->input[0] : inputs[p], entry, p,
                   runs, commands, stack_live_after, directed ? "directed" : "baseline", NULL, &covered, &prior);
    }
  }
  if (!directed) {
    ok = ok && published_sequence(recipe_file, path, runs, commands, stack_live_after, &covered, entry_keys);
    unsigned stable = 0;
    while (ok && covered.recipes < MAX_RECIPES && (covered.recipes < 12 || stable < STABLE_RECIPES)) {
      unsigned progress = covered.progress;
      ok = sequence(path, runs, commands, stack_live_after, &covered, covered.recipes++, entry_keys);
      stable = covered.progress == progress ? stable + 1 : 0;
    }
    if (stable < STABLE_RECIPES) covered.capped++;
    if (ok) coverage_report(path, &covered, commands);
  }
  for (int m = 0; m < 3; m++) {
    if (!runs[m].app) continue;
    np_close(runs[m].app);
  }
  fflush(stdout);
  free(recorded);
  return ok;
}

static bool selected_card(const char *selected, const char *path) {
  if (!selected) return true;
  const char *name = strrchr(path, '/');
  name = name ? name + 1 : path;
  size_t length = strlen(name);
  for (const char *p = selected; *p;) {
    size_t size = strcspn(p, " ");
    if (size == length && !strncmp(name, p, size)) return true;
    p += size;
    if (*p) p++;
  }
  return false;
}

int main(int argc,char **argv) {
  if (argc == 3 && !strcmp(argv[1], "--calibrate")) return calibrate(argv[2]);
  bool verbose = argc >= 2 && !strcmp(argv[1], "--lockstep-trace");
  bool lockstep = verbose || (argc >= 2 && !strcmp(argv[1], "--lockstep"));
  if (lockstep) { argc--; argv++; }
  const char *recipe_file = NULL;
  if (argc >= 5 && !strcmp(argv[1], "--recipes")) {
    recipe_file = argv[2];
    argv += 2;
    argc -= 2;
  }
  directed_case test = {0};
  directed_case *directed = NULL;
  if (argc >= 9 && !strcmp(argv[1], "--case")) {
    char entry = argv[3][0];
    if (!entry || argv[3][1] || ((entry < 'A' || entry > 'E') && entry != 'R')) return 2;
    test.path = argv[2];
    test.entry = entry == 'R' ? 5 : entry - 'A';
    test.input[0] = argv[4];
    test.input[1] = argv[5][0] ? argv[5] : argv[4];
    test.input[2] = argv[6][0] ? argv[6] : argv[4];
    directed = &test;
    argc -= 6;
    argv += 6;
  }
  if (argc < 3) {
    fprintf(stderr,"Usage: %s PREPARED_CALCULATORS|--inventory|--listings|--source-words HP65_MANIFEST ...\n",argv[0]);
    fputs("Options: --lockstep or --lockstep-trace, --recipes FILE, --case CARD A|B|C|D|E|R INPUT65 INPUT67 INPUT97\n"
          "NP_HP65_AUDIT_CARD can list selected card filenames separated by spaces.\n", stderr);
    return 2;
  }
  bool inventory = !strcmp(argv[1], "--inventory");
  bool listings = !strcmp(argv[1], "--listings");
  bool source_words = !strcmp(argv[1], "--source-words");
  const char *selected = getenv("NP_HP65_AUDIT_CARD");
  if (inventory)
    puts("pac\tcard\tpath\twords\t67-steps\t97-steps\t67-reason\t97-reason\tinstructions\t67-added-labels\t97-added-labels\tbaseline-entries");
  else if (!listings && !source_words)
    puts("card\tinput\tentry\tset\tdiff67\tdiff97\trounded\tequality\t65-state\t65-path\t67-state\t67-path\t97-state\t97-path\tallowed67\tallowed97\tphase\tfull-run"
         "\tlockstep67\tblocks67\tword67\tfields67\tvalues67\tcommand67\tinputs67\tcause67"
         "\tlockstep97\tblocks97\tword97\tfields97\tvalues97\tcommand97\tinputs97\tcause97\tpublished answer"
         "\t65 displayed number\t67 displayed number\t97 displayed number");
  bool found = false;
  for (int i = 2; i < argc; i++) {
    np_card_library *library = np_card_library_open(argv[i]);
    if (!library) return 2;
    for (size_t k = 0; k < np_card_count(library); k++) {
      np_program source = {0}, translated[2];
      char path[4096], text[65537];
      if (!np_card_data_path(library,k,path,sizeof path)) return 2;
      if (directed && strcmp(path, directed->path)) continue;
      if (!selected_card(selected, path)) continue;
      found = true;
      if (!card_source(path,&source,text,sizeof text)) return 2;
      if (source_words) {
        source_command commands[WORDS] = {0};
        np_program_visit_commands("65", decode, &(decoder){&source, commands});
        for (int word = 0; word < WORDS; word++)
          printf("%s\t%d\t%d\t%s\n", path, word + 1,
                 word < source.count ? commands[word].width : 1,
                 word < source.count ? commands[word].name : "NOP");
        continue;
      }
      translated[0] = translated[1] = source;
      uint8_t stack_live_after[WORDS];
      memset(stack_live_after, 31, sizeof stack_live_after);
      np_prog_report a = {0}, b = {0};
      const np_card_entry *card = np_card_entry_at(library, k);
      unsigned entry_keys = np_card_entry_keys(card);
      unsigned hints = entry_keys | (card->hp65_radian_hms ? NP_HP65_RADIAN_HMS : 0)
                       | (card->hp65_raw_start ? NP_HP65_RAW_START : 0);
      bool can67 = np_program_translate_hp65(&translated[0],"67",&a,stack_live_after,hints);
      bool can97 = np_program_translate_hp65(&translated[1],"97",&b,NULL,hints);
      if (listings) {
        printf("%s\t65\n", path);
        listing(&source, true, NULL);
        if (can67) {
          printf("%s\t67\n", path);
          listing(&translated[0], true, NULL);
        }
        continue;
      }
      if (inventory) {
        int labels67 = 0, labels97 = 0;
        if (can67) listing(&translated[0], false, &labels67);
        if (can97) listing(&translated[1], false, &labels97);
        source_command commands[WORDS] = {0};
        np_program_visit_commands("65", decode, &(decoder){&source, commands});
        char entries[6] = {0};
        int used = 0;
        for (int key = 0; key < 5; key++)
          if (defined_entry(commands, entry_keys, key)) entries[used++] = (char)('A' + key);
        if (!used) entries[used++] = 'R';
        printf("%s\t%s\t%s\t%d\t%d\t%d\t%s\t%s\t%d\t%d\t%d\t%s\n",
            card->pac, card->card, path, source.count,
            can67 ? translated[0].count : 0, can97 ? translated[1].count : 0,
            a.message, b.message, listing(&source, false, NULL), labels67, labels97, entries);
        continue;
      }
      if (!can67 || !can97) {
        fprintf(stderr,"%s\trefused\t%s\n",path,a.message[0] ? a.message : b.message);
        continue;
      }
      if (!audit(path,argv[1],&source,text,translated,stack_live_after,directed,recipe_file,lockstep,verbose,strstr(a.message, "R8 moved") != NULL,entry_keys)) {
        fprintf(stderr,"%s\taudit-error\n",path);
        continue;
      }
      fprintf(stderr,"%s\taudited\n",path);
    }
    np_card_library_close(library);
  }
  return ferror(stdout) || (directed && !found) ? 1 : 0;
}
