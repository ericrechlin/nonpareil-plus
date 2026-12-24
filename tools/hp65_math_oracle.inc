/* SPDX-License-Identifier: GPL-2.0-or-later */
/* Independent math for the audit, evaluated beyond the ROMs' ten digits.
   --calibrate measures the normalized error of each target ROM. */
typedef enum {
  ORACLE_SIN, ORACLE_COS, ORACLE_TAN, ORACLE_ASIN, ORACLE_ACOS, ORACLE_ATAN,
  ORACLE_RP, ORACLE_PR, ORACLE_LN, ORACLE_LOG, ORACLE_EXP, ORACLE_EXP10, ORACLE_POWER,
  ORACLE_HMS, ORACLE_HOURS, ORACLE_HMS_ADD, ORACLE_HMS_SUB, ORACLE_COUNT
} oracle_op;

static const char *const oracle_names[] = {
  "SIN", "COS", "TAN", "SIN^-1", "COS^-1", "TAN^-1", "R->P", "R<-P",
  "LN", "LOG", "E^X", "10^X", "Y^X", "H->H.MS", "H<-H.MS", "H.MS+", "H.MS-"
};

static oracle_op oracle_command(const char *name) {
  for (int op = 0; op < ORACLE_COUNT; op++)
    if (!strcmp(name, oracle_names[op])) return (oracle_op)op;
  return ORACLE_COUNT;
}

static long double decimal_word(uint64_t word) {
  if (!isfinite(number(word))) return NAN;
  uint64_t mantissa = 0;
  for (int nibble = 12; nibble >= 3; nibble--)
    mantissa = 10*mantissa + ((word >> (4*nibble)) & 15);
  if (!mantissa) return 0;
  int exponent = 10*((word >> 4) & 15) + (word & 15) - ((word & 0x900) ? 100 : 0);
  /* Dividing the integer mantissa keeps exactly integral exponents
     integral when testing whether a negative base has a real power. */
  long double value = exponent < 9 ? mantissa / powl(10, 9 - exponent) :
      mantissa * powl(10, exponent - 9);
  return (word >> 52) ? -value : value;
}

static long double hms_seconds(long double packed) {
  long double absolute = fabsl(packed);
  long double hours = floorl(absolute);
  long double minutes = (absolute - hours)*100;
  /* Correct only binary decoding noise at an exact decimal boundary. */
  long double minute = roundl(minutes);
  if (fabsl(minutes - minute) <= 400*LDBL_EPSILON*absolute) minutes = minute;
  long double whole = floorl(minutes);
  return copysignl(hours*3600 + whole*60 + (minutes - whole)*100, packed);
}

static long double oracle_angle(unsigned mode) {
  long double pi = acosl(-1);
  return mode == 1 ? 1 : pi / (mode == 2 ? 200 : 180);
}

static void oracle_sincos(long double angle, unsigned mode, long double *s, long double *c) {
  int quadrant;
  long double quarter = mode == 1 ? acosl(-1)/2 : mode == 2 ? 100 : 90;
  long double rest = remquol(angle, quarter, &quadrant)*oracle_angle(mode);
  long double sine = sinl(rest), cosine = cosl(rest);
  switch ((quadrant % 4 + 4) % 4) {
    case 0: *s = sine; *c = cosine; break;
    case 1: *s = cosine; *c = -sine; break;
    case 2: *s = -sine; *c = -cosine; break;
    default: *s = -cosine; *c = sine; break;
  }
}

static long double oracle_value(oracle_op op, unsigned field, long double x, long double y,
                                unsigned mode) {
  long double s, c;
  switch (op) {
    case ORACLE_SIN: case ORACLE_COS: case ORACLE_TAN: case ORACLE_PR:
      /* Beyond this range, small errors in the ROM's angle reduction can
         dominate. Leave those arguments for a separate check. */
      if (op == ORACLE_PR) {
        if (fabsl(y)*oracle_angle(mode) > 1800) return NAN;
        oracle_sincos(y, mode, &s, &c);
        return x*(field ? s : c);
      }
      if (fabsl(x)*oracle_angle(mode) > 1800) return NAN;
      oracle_sincos(x, mode, &s, &c);
      if (op == ORACLE_SIN) return s;
      if (op == ORACLE_COS) return c;
      return c ? s/c : NAN;
    case ORACLE_ASIN: return asinl(x) / oracle_angle(mode);
    case ORACLE_ACOS: return acosl(x) / oracle_angle(mode);
    case ORACLE_ATAN: return atanl(x) / oracle_angle(mode);
    case ORACLE_RP:
      return field ? (x || y ? atan2l(y, x) / oracle_angle(mode) : 0) : hypotl(x, y);
    case ORACLE_LN: return logl(x);
    case ORACLE_LOG: return log10l(x);
    case ORACLE_EXP: return expl(x);
    case ORACLE_EXP10: return powl(10, x);
    case ORACLE_POWER:
      if ((y < 0 && x != truncl(x)) || (!y && x <= 0)) return NAN;
      return powl(y, x);
    case ORACLE_HMS: return x*3600;
    case ORACLE_HOURS: return hms_seconds(x)/3600;
    case ORACLE_HMS_ADD: return hms_seconds(y) + hms_seconds(x);
    case ORACLE_HMS_SUB: return hms_seconds(y) - hms_seconds(x);
    default: return NAN;
  }
}

static long double oracle_error(oracle_op op, unsigned field, long double x, long double y,
                                unsigned mode, uint64_t result) {
  long double answer = oracle_value(op, field, x, y, mode), actual = decimal_word(result);
  if (!isfinite(answer) || !isfinite(actual) || fabsl(answer) >= 1e100L) return INFINITY;
  if (answer && fabsl(answer) < 1e-99L && op < ORACLE_HMS)
    return actual == 0 ? 0 : INFINITY;
  long double scale = fabsl(answer);
  switch (op) {
    case ORACLE_SIN: case ORACLE_COS:
      scale = 1; break;
    case ORACLE_TAN:
      /* Use angular error near a pole, but require the correct side and
         reject a large relative error even with a small angular error. */
      if (fabsl(answer) > 1 && fabsl(actual/answer - 1) > 0.01L) return INFINITY;
      scale = fmaxl(1, answer*answer); break;
    case ORACLE_ASIN: case ORACLE_ACOS: case ORACLE_ATAN:
      scale = fmaxl(1, fabsl(answer)*oracle_angle(mode))/oracle_angle(mode); break;
    case ORACLE_RP:
      if (field) scale = 1/oracle_angle(mode);
      break;
    case ORACLE_PR: scale = fabsl(x); break;
    case ORACLE_LN: case ORACLE_LOG: scale = fmaxl(1, scale); break;
    case ORACLE_HMS: case ORACLE_HMS_ADD: case ORACLE_HMS_SUB:
      actual = hms_seconds(actual);
      scale = fmaxl(3600, scale);
      if (op != ORACLE_HMS) scale = fmaxl(scale, fabsl(hms_seconds(y)));
      break;
    case ORACLE_HOURS: scale = fmaxl(1, scale); break;
    default: break;
  }
  return scale ? fabsl(actual - answer)/scale : actual == answer ? 0 : INFINITY;
}

/* Both ROM grids gave the same maxima. Round four times the observed
   maximum upward to allow room between sampled points. These are
   normalized errors, using the function's scale in oracle_error. */
static const long double oracle_bounds[ORACLE_COUNT] = {
  [ORACLE_SIN] = 2.2e-10L, [ORACLE_COS] = 6.4e-10L, [ORACLE_TAN] = 1.6e-9L,
  [ORACLE_ASIN] = 1.6e-9L, [ORACLE_ACOS] = 1.7e-9L, [ORACLE_ATAN] = 8.3e-10L,
  [ORACLE_RP] = 3.3e-9L, [ORACLE_PR] = 6.4e-10L,
  [ORACLE_LN] = 1.1e-9L, [ORACLE_LOG] = 3.1e-10L,
  [ORACLE_EXP] = 1.6e-9L, [ORACLE_EXP10] = 4.7e-10L, [ORACLE_POWER] = 2e-9L,
  [ORACLE_HMS] = 7.2e-9L, [ORACLE_HOURS] = 1.8e-9L,
  [ORACLE_HMS_ADD] = 3.8e-9L, [ORACLE_HMS_SUB] = 3.8e-9L
};

static bool oracle_agrees(oracle_op op, unsigned field, uint64_t x,
                          uint64_t y, unsigned mode, uint64_t result) {
  if (op == ORACLE_COUNT || field > (unsigned)(op == ORACLE_RP || op == ORACLE_PR)) return false;
  return oracle_error(op, field, decimal_word(x), decimal_word(y), mode, result) <=
      oracle_bounds[op];
}

static unsigned target_angle_mode(trial *run) {
  uint64_t status = cpu(run->app, "s");
  return status & 1 ? 1 : status & (1u << 14) ? 2 : 0;
}
