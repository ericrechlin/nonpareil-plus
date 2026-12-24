/* SPDX-License-Identifier: GPL-2.0-or-later */
typedef struct {
  const char *name;
  np_program *program;
  bool found;
} calibration_command;

static bool calibration_append(const char *name, const np_prog_step *steps, int count, void *context) {
  calibration_command *command = context;
  if (strcmp(command->name, name)) return true;
  for (int i = 0; i < count; i++) {
    int at = command->program->count++;
    command->program->step[at] = steps[i];
    command->program->step[at].line = at + 1;
  }
  command->found = true;
  return false;
}

typedef struct {
  unsigned line, mode;
  uint64_t x, y;
  bool seen;
} calibration_input;

static void calibration_observe(trial *run, int line) {
  calibration_input *input = run->observer;
  if ((unsigned)line != input->line || input->seen) return;
  input->x = cpu(run->app, "b");
  input->y = cpu(run->app, "y");
  input->mode = target_angle_mode(run);
  input->seen = true;
}

static void calibration_literal(char *text, size_t size, double value) {
  char digits[32];
  snprintf(digits, sizeof digits, "%.10g", fabs(value));
  char *exponent = strchr(digits, 'e');
  int power = exponent ? atoi(exponent + 1) : 0;
  if (exponent) *exponent = 0;
  if (power)
    snprintf(text, size, "%s%s EEX %02d%s", digits, value < 0 ? " CHS" : "",
             abs(power), power < 0 ? " CHS" : "");
  else
    snprintf(text, size, "%s%s", digits, value < 0 ? " CHS" : "");
}

static bool calibration_grid(trial *run, oracle_op op, unsigned mode) {
  static const double angles[] = {
    -99999, -10000, -720, -270, -135, -90, -45, -1, -0.0001, 0, 1e-12, 1e-8,
    0.000001, 0.001, .25, 1, 15, 30, 45, 60, 89, 89.99, 89.9999, 89.999999,
    90, 90.000001, 90.0001, 90.01, 91, 120, 179.9999, 180, 180.0001, 225, 270,
    359.9999, 360, 360.0001, 450, 720, 1440, 9999, 99999
  };
  static const double ratios[] = {
    -1e90, -1e10, -10, -2, -1, -.999999999, -.9999, -.95, -.75, -.5, -.25, -.01, -1e-8,
    0, 1e-12, 1e-8, .000001, .01, .25, .5, .75, .95, .9999, .999999999, 1, 2, 10, 1e10, 1e90
  };
  static const double logarithms[] = {
    1e-99, 1e-45, 1e-10, .0001234, .001, .01, .1, .25, .5, .75, .95, .99, .9999,
    .999999999, 1, 1.000000001, 1.0001, 1.001, 1.125, 1.5, 2, 5, 9.99, 10, 49, 100, 1e8, 1e40, 1e99
  };
  static const double exponents[] = {
    -250, -230, -228, -120, -100, -99, -98.5, -75.5, -50.5, -25, -13.3, -10, -3,
    -2, -1, -.25, -.001, -1e-8, 0, 1e-8, .001, .25, 1, 2, 3, 7.3, 10, 23.6,
    50, 75.5, 98.5, 99, 100, 120, 200, 225
  };
  static const double times[] = {
    -10000.2345, -24, -5.5, -3.59599999, -3.5959, -1.3045, -.5959, -.000001,
    0, 1e-12, 1e-8, .000001, .00001, .0001, .0001333333333, .01455, .235959999,
    .3333333333, .5, .595999999, .6, .75, 1.000000001, 1.0059, 1.01000001, 1.5,
    1.595999999, 2.3539, 5, 23.5959, 10000.23456
  };
  static const double bases[] = {-10, -2, -.5, 0, .01, .5, .9999, 1, 1.0001, 1.5, 2, 10, 1e9};
  static const char *const modes[] = {"DEG", "RAD", "GRD"};
  const double *grid = angles;
  size_t count = sizeof angles / sizeof angles[0];
  if (op >= ORACLE_ASIN && op <= ORACLE_RP) {
    grid = ratios; count = sizeof ratios / sizeof ratios[0];
  } else if (op == ORACLE_LN || op == ORACLE_LOG) {
    grid = logarithms; count = sizeof logarithms / sizeof logarithms[0];
  } else if (op >= ORACLE_EXP && op <= ORACLE_POWER) {
    grid = exponents; count = sizeof exponents / sizeof exponents[0];
  } else if (op >= ORACLE_HMS) {
    grid = times; count = sizeof times / sizeof times[0];
  }
  np_program program = {.model = "65"};
  const char *const commands[] = {"LBLA", modes[mode], oracle_names[op], "RTN"};
  calibration_input input = {0};
  for (size_t i = 0; i < sizeof commands / sizeof commands[0]; i++) {
    if (i == 2) input.line = (unsigned)program.count + 1;
    calibration_command command = {commands[i], &program, false};
    np_program_visit_commands("65", calibration_append, &command);
    if (!command.found) return false;
  }
  np_prog_report report = {0};
  const char *model = run->app->kml->model;
  if (!np_program_translate(&program, model, &report) ||
      np_program_load(run->app, &program, &(np_prog_options){.clear = true}, &report) != NP_PROG_OK ||
      !checkpoint(run, &run->initial, false)) {
    fprintf(stderr, "Calibration %s %s: %s\n", model, oracle_names[op], report.message);
    return false;
  }
  run->program = &program;
  run->observer = &input;
  run->observe = calibration_observe;
  for (size_t i = 0; i < count; i++) {
    double point = grid[i];
    if (grid == angles && mode != 0) point *= mode == 1 ? acos(-1)/180 : 10.0/9;
    size_t repeats = op == ORACLE_POWER ? sizeof bases / sizeof bases[0] :
        op == ORACLE_RP || op == ORACLE_PR || op >= ORACLE_HMS_ADD ? 4 : 1;
    for (size_t j = 0; j < repeats; j++) {
      double x = point, y = op == ORACLE_POWER ? bases[j] : op == ORACLE_RP || op == ORACLE_PR ?
          (double[]){-1, 0, 1, 1e10}[j] : op >= ORACLE_HMS_ADD ? times[(i + 7*j) % count] : 0;
      if (op == ORACLE_PR) {
        x = y;
        y = point;
      }
      long double expected = oracle_value(op, 0, x, y, mode);
      if (!isfinite(expected) || fabsl(expected) >= 1e100L) continue;
      char keys[160], xkeys[64], ykeys[64];
      calibration_literal(xkeys, sizeof xkeys, x);
      calibration_literal(ykeys, sizeof ykeys, y);
      snprintf(keys, sizeof keys, "%s ENTER %s", ykeys, xkeys);
      input.seen = false;
      if (!execute(run, keys, 11, true) || !input.seen || input.mode != mode) {
        fprintf(stderr, "Calibration input %s %s mode %u (%u): %s\n",
                model, oracle_names[op], mode, input.mode, keys);
        return false;
      }
      unsigned outputs = op == ORACLE_RP || op == ORACLE_PR ? 2 : 1;
      for (unsigned field = 0; field < outputs; field++) {
        long double a = decimal_word(input.x), b = decimal_word(input.y);
        long double error = error_display(run->display) || !run->complete ? INFINITY :
            oracle_error(op, field, a, b, mode, run->values[field]);
        printf("%s\t%s\t%u\t%u\t%.12Lg\t%.12Lg\t%.12Lg\t%.12Lg\t%.12Lg\n",
               model, oracle_names[op], mode, field, a, b, oracle_value(op, field, a, b, mode),
               decimal_word(run->values[field]), error);
      }
    }
  }
  return true;
}

static int calibrate(const char *directory) {
  puts("ROM\tfunction\tmode\tfield\tX\tY\toracle\tROM result\tnormalized error");
  for (const char *model = "67"; model; model = !strcmp(model, "67") ? "97" : NULL) {
    char path[4096];
    snprintf(path, sizeof path, "%s/%s/%s.kml", directory, model, model);
    trial run = {.app = np_open_for_keyboard(path)};
    source_command commands[WORDS] = {0};
    run.commands = commands;
    if (!run.app) return 2;
    sim_advance(run.app->sim, 100000);
    bool ok = true;
    for (oracle_op op = 0; ok && op < ORACLE_COUNT; op++)
      for (unsigned mode = 0; ok && mode < (op <= ORACLE_PR ? 3u : 1u); mode++)
        ok = calibration_grid(&run, op, mode);
    np_close(run.app);
    if (!ok) return 2;
  }
  return 0;
}
