/* SPDX-License-Identifier: GPL-2.0-or-later */
/* Headless mode: load optional HP-41 modules and program files, type faceplate
   keys or raw kNN keycodes, and print or check the display. The Qt and Win32
   frontends enter this when flags such as --keys are given. */
#include "headless.h"
#include "app.h"
#include "program_editor.h"
#include "firmware.h"
#include "hp41_ports.h"
#include "keymap.h"
#include "panamatik.h"
#include "win32_calculators.h"
#include "elapsed_time_us.h"
#include "arch.h"
#include "platform.h"
#include <ctype.h>
#include <errno.h>
#include <limits.h>
#include <stdarg.h>
#include <stdint.h>
#include <stdlib.h>
#include <string.h>
#ifdef _WIN32
#include <windows.h>
#define strcasecmp _stricmp
#define strncasecmp _strnicmp
#else
#include <strings.h>
#include <sys/stat.h>
#include <unistd.h>
#endif

#define KEY_HOLD_S 0.15
#define DEFAULT_TIMEOUT_S 60
#define MAX_MODS 16
#define MAX_PROGRAMS 16
#define MAX_SWITCHES 16
#define MAX_KEY_SEQ 512
#define LCD_BUF 80

/* Windows paths and arguments use the local code page. A pipe or file gets
   UTF-8, like the display (all of whose characters are ASCII). */
static void headless_error(const char *format, ...) {
  va_list args;
  va_start(args, format);
#ifdef _WIN32
  DWORD type = GetFileType(GetStdHandle(STD_ERROR_HANDLE));
  if (GetACP() != CP_UTF8 && (type == FILE_TYPE_DISK || type == FILE_TYPE_PIPE)) {
    char local[9216], utf8[3 * sizeof local];
    wchar_t wide[sizeof local];
    vsnprintf(local, sizeof local, format, args);
    if (MultiByteToWideChar(CP_ACP, 0, local, -1, wide, sizeof wide / sizeof *wide) &&
        WideCharToMultiByte(CP_UTF8, 0, wide, -1, utf8, sizeof utf8, NULL, NULL))
      fputs(utf8, stderr);
    else fputs(local, stderr);
  } else
#endif
    vfprintf(stderr, format, args);
  va_end(args);
}

typedef struct {
  const char *name;
  int user_keycode;
  int shift_keycode;
} key_name_t;

typedef struct {
  const char *name;
  int digits[10];
  int dot_keycode;
  int chs_keycode;
  bool has_alpha;
  bool has_modules;
  int clear_error_keycode;
  const key_name_t *model_keys;
  size_t n_model_keys;
  const key_name_t *shared_keys;
  size_t n_shared_keys;
} key_profile_t;

typedef struct {
  char *path;
  int port;
} mod_arg_t;

typedef struct {
  int number;
  int pos;
} switch_arg_t;

typedef struct {
  int keycode;
  int shift_keycode;
  int host; /* HP-75C host key; 0 means user keycode */
} key_step_t;

#define ARRAY_LEN(a) (sizeof(a) / sizeof((a)[0]))

static const key_name_t key_names_41c[] = {
    {"ON", 1, 0},      {"USER", 2, 0},     {"PRGM", 3, 0},    {"ALPHA", 4, 0},
    {"SIGMA+", 11, 0}, {"S+", 11, 0},      {"1/X", 12, 0},    {"SQRT", 13, 0},
    {"LOG", 14, 0},    {"LN", 15, 0},      {"SIGMA-", 11, 31},{"S-", 11, 31},
    {"Y^X", 12, 31},   {"YX", 12, 31},     {"X^2", 13, 31},   {"X2", 13, 31},
    {"10^X", 14, 31},  {"10X", 14, 31},    {"E^X", 15, 31},   {"EX", 15, 31},
    {"X<>Y", 21, 0},   {"XY", 21, 0},      {"RDOWN", 22, 0},  {"RDN", 22, 0},
    {"SIN", 23, 0},    {"COS", 24, 0},     {"TAN", 25, 0},    {"CLSIGMA", 21, 31},
    {"CLS", 21, 31},   {"%", 22, 31},      {"ASIN", 23, 31},  {"SIN-1", 23, 31},
    {"ACOS", 24, 31},  {"COS-1", 24, 31},  {"ATAN", 25, 31},  {"TAN-1", 25, 31},
    {"SHIFT", 31, 0},  {"XEQ", 32, 0},     {"STO", 33, 0},    {"RCL", 34, 0},
    {"SST", 35, 0},    {"ASN", 32, 31},    {"LBL", 33, 31},   {"GTO", 34, 31},
    {"BST", 35, 31},   {"ASTO", 33, 31},   {"ARCL", 34, 31},  {"ENTER", 41, 0},
    {"CHS", 42, 0},    {"EEX", 43, 0},     {"BSP", 44, 0},    {"<-", 44, 0},
    {"BACK", 44, 0},   {"CATALOG", 41, 31},{"CAT", 41, 31},   {"ISG", 42, 31},
    {"RTN", 43, 31},   {"CLX", 44, 31},    {"CLA", 44, 31},   {"-", 51, 0},
    {"7", 52, 0},      {"8", 53, 0},       {"9", 54, 0},      {"X=Y?", 51, 31},
    {"SF", 52, 31},    {"CF", 53, 31},     {"FS?", 54, 31},   {"+", 61, 0},
    {"4", 62, 0},      {"5", 63, 0},       {"6", 64, 0},      {"X<=Y?", 61, 31},
    {"BEEP", 62, 31},  {"P->R", 63, 31},   {"R->P", 64, 31},  {"*", 71, 0},
    {"X", 71, 0},      {"1", 72, 0},       {"2", 73, 0},      {"3", 74, 0},
    {"X>Y?", 71, 31},  {"FIX", 72, 31},    {"SCI", 73, 31},   {"ENG", 74, 31},
    {"/", 81, 0},      {"0", 82, 0},       {".", 83, 0},      {"RS", 84, 0},
    {"R/S", 84, 0},    {"X=0?", 81, 31},   {"PI", 82, 31},    {"LASTX", 83, 31},
    {"LSTX", 83, 31},  {"VIEW", 84, 31},
};

static const key_name_t key_names_voyager[] = {
    {"/", 10, 0},     {"CHS", 16, 0},   {"*", 20, 0},    {"X", 20, 0},
    {"EEX", 26, 0},   {"-", 30, 0},     {"R/S", 31, 0},  {"RS", 31, 0},
    {"RDN", 33, 0},   {"RDOWN", 33, 0}, {"X<>Y", 34, 0},
    {"ENTER", 36, 0}, {"+", 40, 0},     {"ON", 41, 0},
    {"F", 42, 0},     {"STO", 44, 0},   {"RCL", 45, 0},
    {".", 48, 0},
};

static const key_name_t key_names_16c_shared[] = {
    {"/", 10, 0},     {"*", 20, 0},     {"X", 20, 0},     {"-", 30, 0},
    {"R/S", 31, 0},   {"RS", 31, 0},    {"RDN", 33, 0},   {"RDOWN", 33, 0},
    {"X<>Y", 34, 0},  {"BSP", 35, 0},   {"CLX", 35, 43},  {"ENTER", 36, 0},
    {"+", 40, 0},     {"ON", 41, 0},    {"F", 42, 0},     {"G", 43, 0},
    {"STO", 44, 0},   {"RCL", 45, 0},   {".", 48, 0},     {"CHS", 49, 0},
    {"EEX", 49, 42},
};

static const key_name_t key_names_12c[] = {
    {"N", 11, 0},       {"AMORT", 11, 42}, {"12X", 11, 43},  {"I", 12, 0},
    {"INT", 12, 42},    {"12/", 12, 43},   {"12DIV", 12, 43},{"PV", 13, 0},
    {"NPV", 13, 42},    {"CF0", 13, 43},   {"PMT", 14, 0},   {"RND", 14, 42},
    {"CFJ", 14, 43},    {"FV", 15, 0},     {"IRR", 15, 42},  {"NJ", 15, 43},
    {"DATE", 16, 43},   {"BEG", 17, 43},   {"END", 18, 43},  {"MEM", 19, 43},
    {"Y^X", 21, 0},     {"YX", 21, 0},     {"PRICE", 21, 42},{"SQRT", 21, 43},
    {"1/X", 22, 0},     {"YTM", 22, 42},   {"E^X", 22, 43},  {"EX", 22, 43},
    {"%T", 23, 0},      {"SL", 23, 42},    {"LN", 23, 43},   {"D%", 24, 0},
    {"DELTA%", 24, 0},  {"SOYD", 24, 42},  {"FRAC", 24, 43}, {"%", 25, 0},
    {"DB", 25, 42},     {"INTG", 25, 43},  {"DDYS", 26, 43}, {"D.MY", 27, 43},
    {"M.DY", 28, 43},   {"XW", 29, 43},    {"WMEAN", 29, 43},{"P/R", 31, 42},
    {"PSE", 31, 43},    {"SST", 32, 0},    {"CLSIGMA", 32, 42},{"CLPRGM", 33, 42},
    {"GTO", 33, 43},    {"BST", 32, 43},   {"CLFIN", 34, 42},{"FIN", 34, 42},
    {"X<=Y", 34, 43},   {"CLREG", 35, 42}, {"REG", 35, 42},  {"X=0", 35, 43},
    {"CLPREFIX", 36, 42},{"PREFIX", 36, 42},{"LSTX", 36, 43}, {"LASTX", 36, 43},
    {"N!", 39, 43},     {"FACT", 39, 43},  {"MEAN", 47, 43}, {"S", 48, 43},
    {"STDEV", 48, 43},  {"SIGMA+", 49, 0}, {"S+", 49, 0},    {"SIGMA-", 49, 43},
    {"S-", 49, 43},
};

static const key_name_t key_names_11c[] = {
    {"PI", 16, 42},
};
static const key_name_t key_names_15c[] = {
    {"PI", 26, 43},
};
static const key_name_t key_names_11c_15c[] = {
    {"SQRT", 11, 0},    {"X^2", 11, 43},   {"E^X", 12, 0},    {"EX", 12, 0},
    {"LN", 12, 43},     {"10^X", 13, 0},   {"LOG", 13, 43},   {"Y^X", 14, 0},
    {"YX", 14, 0},      {"%", 14, 43},     {"1/X", 15, 0},    {"ABS", 16, 43},
    {"FIX", 17, 42},    {"DEG", 17, 43},   {"SCI", 18, 42},   {"RAD", 18, 43},
    {"ENG", 19, 42},    {"GRD", 19, 43},   {"SST", 21, 0},    {"LBL", 21, 42},
    {"BST", 21, 43},    {"GTO", 22, 0},    {"SIN", 23, 0},    {"ASIN", 23, 43},
    {"COS", 24, 0},     {"ACOS", 24, 43},  {"TAN", 25, 0},    {"ATAN", 25, 43},
    {"CLX", 35, 43},    {"PSE", 31, 42},   {"P/R", 31, 43},   {"GSB", 32, 0},
    {"CLSIGMA", 32, 42},{"RTN", 32, 43},   {"CLPRGM", 33, 42},{"RUP", 33, 43},
    {"CLREG", 34, 42},  {"RND", 34, 43},   {"CLPREFIX", 35, 42},{"LSTX", 36, 43},
    {"LASTX", 36, 43},  {"FRAC", 44, 42},  {"INT", 44, 43},   {"USER", 45, 42},
    {"MEM", 45, 43},    {"X!", 47, 42},    {"FACT", 47, 42},  {"MEAN", 47, 43},
    {"SIGMA+", 49, 0},  {"SIGMA-", 49, 43},
};

static const key_name_t key_names_16c[] = {
    {"A", 11, 0},       {"B", 12, 0},      {"C", 13, 0},      {"D", 14, 0},
    {"E", 15, 0},       {"FHEX", 16, 0},   {"HEX", 23, 0},    {"DEC", 24, 0},
    {"OCT", 25, 0},     {"BIN", 26, 0},    {"XOR", 10, 42},   {"AND", 20, 42},
    {"NOT", 30, 42},    {"OR", 40, 42},    {"CLPRGM", 33, 42},{"CLREG", 34, 42},
    {"CLPREFIX", 35, 42},{"LSTX", 36, 43}, {"LASTX", 36, 43}, {"WSIZE", 44, 42},
    {"FLOAT", 45, 42},  {"MEM", 47, 42},   {"STATUS", 48, 42},
};

static const key_name_t key_names_topcat[] = {
    {"ENTER", -21, 0}, {"CHS", -22, 0}, {"/", -24, 0}, {"*", -35, 0},
    {"X", -35, 0},     {"-", -45, 0},   {"CLX", -51, 0}, {"+", -55, 0},
    {".", -62, 0},
};

static const key_name_t key_names_91[] = {
    {"F", 44, 0}, {"EEX", -23, 0}, {"STO", -31, 0}, {"RCL", -41, 0},
};
static const key_name_t key_names_92[] = {
    {"F", 41, 0}, {"G", 42, 0}, {"EEX", -22, 41}, {"STO", -31, 0}, {"RCL", -41, 0},
};
static const key_name_t key_names_97[] = {
    {"F", 16, 0}, {"STO", 35, 0}, {"RCL", 36, 0}, {"EEX", -23, 0},
};

static const key_profile_t profile_41c = {
    "41C", {82, 72, 73, 74, 62, 63, 64, 52, 53, 54}, 83, 42, true, true, 41,
    key_names_41c, ARRAY_LEN(key_names_41c), NULL, 0};
static const key_profile_t profile_voyager = {
    "Voyager", {47, 37, 38, 39, 27, 28, 29, 17, 18, 19}, 48, 16, false, false, 35,
    NULL, 0, key_names_voyager, ARRAY_LEN(key_names_voyager)};
static const key_profile_t profile_12c = {
    "12C", {47, 37, 38, 39, 27, 28, 29, 17, 18, 19}, 48, 16, false, false, 35,
    key_names_12c, ARRAY_LEN(key_names_12c), key_names_voyager, ARRAY_LEN(key_names_voyager)};
static const key_profile_t profile_11c_15c = {
    "11C/15C", {47, 37, 38, 39, 27, 28, 29, 17, 18, 19}, 48, 16, false, false, 35,
    key_names_11c_15c, ARRAY_LEN(key_names_11c_15c), key_names_voyager,
    ARRAY_LEN(key_names_voyager)};
static const key_profile_t profile_16c = {
    "16C", {47, 37, 38, 39, 27, 28, 29, 17, 18, 19}, 48, 49, false, false, 35,
    key_names_16c, ARRAY_LEN(key_names_16c), key_names_16c_shared,
    ARRAY_LEN(key_names_16c_shared)};
static const key_profile_t profile_91 = {
    "91", {-61, -52, -53, -54, -42, -43, -44, -32, -33, -34}, -62, -22, false, false,
    -51, key_names_91, ARRAY_LEN(key_names_91), key_names_topcat, ARRAY_LEN(key_names_topcat)};
static const key_profile_t profile_92 = {
    "92", {-61, -52, -53, -54, -42, -43, -44, -32, -33, -34}, -62, -22, false, false,
    -51, key_names_92, ARRAY_LEN(key_names_92), key_names_topcat, ARRAY_LEN(key_names_topcat)};
static const key_profile_t profile_97 = {
    "97", {-61, -52, -53, -54, -42, -43, -44, -32, -33, -34}, -62, -22, false, false,
    -51, key_names_97, ARRAY_LEN(key_names_97), key_names_topcat, ARRAY_LEN(key_names_topcat)};

static const int digit_keycodes_41[10] = {82, 72, 73, 74, 62, 63, 64, 52, 53, 54};

static const char *flag_name(const char *arg) {
  if (!arg || !*arg) return arg;
#ifndef _WIN32
  if (arg[0] == '/') {
    /* Keep the Windows spelling of known options unless this is a file. */
    static const char *const options[] = {"model", "faceplates", "mod", "program", "switch", "keys",
                                           "show", "expect", "timeout", "no-sound", "debug-pacs", "help"};
    const char *name = arg + 1;
    size_t n = strcspn(name, ":=");
    for (size_t i = 0; i < ARRAY_LEN(options); i++)
      if (strlen(options[i]) == n && !strncasecmp(name, options[i], n))
        return access(arg, F_OK) == 0 ? NULL : name;
    return NULL;
  }
#endif
  if (arg[0] == '/' || arg[0] == '-') {
    const char *name = arg + 1;
    if (arg[0] == '-' && arg[1] == '-') name = arg + 2;
    return name;
  }
  return NULL;
}

static bool flag_eq(const char *arg, const char *want) {
  const char *name = flag_name(arg);
  if (!name) return false;
  size_t n = strcspn(name, ":=");
  return strlen(want) == n && !strncasecmp(name, want, n);
}

bool np_headless_requested(int argc, char *const *argv) {
  for (int i = 1; i < argc; i++)
    if (flag_eq(argv[i], "switch") || flag_eq(argv[i], "keys") ||
        flag_eq(argv[i], "show") || flag_eq(argv[i], "expect") || flag_eq(argv[i], "timeout"))
      return true;
  return false;
}

void np_headless_usage(FILE *f) {
  fprintf(f, "startup (window or headless):\n");
  fprintf(f, "   --mod <path[:port]>   (repeatable, 41C family only)\n");
  fprintf(f, "   --program <path>      (repeatable, Program Memory Import files)\n");
  fprintf(f, "headless mode (no window):\n");
  fprintf(f, "   --switch <n>=<pos>    (repeatable, override the default switch)\n");
  fprintf(f, "   --keys <name...>      (space-separated key labels or k<NN>)\n");
  fprintf(f, "   --show                (print the display before exit)\n");
  fprintf(f, "   --expect <value>      (error if the display is not this at end)\n");
  fprintf(f, "   --timeout <seconds>\n");
}

static void run_seconds(np_app *a, double seconds) {
  /* np_tick advances at most 0.1 s of emulated time per call. */
  while (seconds > 0) {
    double slice = seconds > 0.05 ? 0.05 : seconds;
    np_tick(a, slice);
    seconds -= slice;
  }
}

static void copy_display(np_app *a, char *buf, size_t size) {
  const char *text = np_display_text(a);
  snprintf(buf, size, "%s", text ? text : "");
}

static bool blank_display(const char *s) {
  while (*s) {
    if (!isspace((unsigned char)*s)) return false;
    s++;
  }
  return true;
}

static void trim_copy(const char *in, char *out, size_t size) {
  while (*in && isspace((unsigned char)*in)) in++;
  size_t n = strlen(in);
  while (n && isspace((unsigned char)in[n - 1])) n--;
  if (n >= size) n = size - 1;
  memcpy(out, in, n);
  out[n] = 0;
}

static bool chip_flag(sim_t *sim, const char *reg_name) {
  for (chip_t *chip = sim_get_next_chip(sim, NULL); chip; chip = sim_get_next_chip(sim, chip)) {
    int reg = sim_find_register(sim, chip, (char *)reg_name);
    uint64_t val = 0;
    if (reg >= 0 && sim_read_register(sim, chip, reg, 0, &val)) return val != 0;
  }
  return false;
}

static bool nut_awake(sim_t *sim) { return chip_flag(sim, "awake"); }

static bool display_enabled(sim_t *sim) {
  arch_t arch = (arch_t)calcdef_get_arch(sim_get_calcdef(sim));
  if (arch == ARCH_CLASSIC || arch == ARCH_WOODSTOCK) return chip_flag(sim, "display_enable");
  if (arch == ARCH_CRICKET) return chip_flag(sim, "display_on");
  return true;
}

static bool timed_out(uint64_t start, int timeout_s) {
  return get_elapsed_time_us() - start > (uint64_t)timeout_s * 1000000ULL;
}

static bool hp95c_model(np_app *a) {
  return a->kml && a->kml->model && !strcmp(a->kml->model, "95c");
}

/* PAUSE lights the display in the middle of a program. The original ROMs
   keep the execution flag in S1 on the 25/25C and S2 on the 67/97. */
static bool program_running(np_app *a) {
  const char *model = np_active_model(a);
  unsigned bit;
  if (!strcmp(model, "25") || !strcmp(model, "25c")) bit = 1;
  else if (!strcmp(model, "67") || !strcmp(model, "97")) bit = 2;
  else return false;
  chip_t *cpu = sim_get_next_chip(a->sim, NULL);
  int reg = cpu ? sim_find_register(a->sim, cpu, "s") : -1;
  uint64_t status;
  return reg >= 0 && sim_read_register(a->sim, cpu, reg, 0, &status) && (status & (1u << bit));
}

static bool wait_ready(np_app *a, int timeout_s) {
  sim_t *sim = a->sim;
  uint64_t start = get_elapsed_time_us();
  arch_t arch = (arch_t)calcdef_get_arch(sim_get_calcdef(sim));
  char prev[LCD_BUF], now[LCD_BUF];
  int stable = 0, asleep = 0;
  double waited = 0;
  prev[0] = 0;
  while (!timed_out(start, timeout_s)) {
    run_seconds(a, 0.05);
    waited += 0.05;
    if (np_lp_present(sim)) {
      copy_display(a, now, sizeof now);
      if (strstr(now, "LP")) {
        stable = 0;
        snprintf(prev, sizeof prev, "%s", now);
        continue;
      }
    } else if (arch == ARCH_NUT) {
      if (!nut_awake(sim)) {
        asleep++;
        if (asleep >= 2) return true;
      } else
        asleep = 0;
      continue;
    }
    /* The HP-95C shows SEE 1 while the printer is still bringing the
       calculator up; keys pressed then are ignored. */
    if (hp95c_model(a) && waited < 2.0) {
      stable = 0;
      continue;
    }
    if (!np_is_hp75(a) && !np_lp_present(sim) && arch != ARCH_CAPRICORN &&
        (!display_enabled(sim) || program_running(a))) {
      stable = 0;
      continue;
    }
    copy_display(a, now, sizeof now);
    if (!strcmp(now, prev) && (np_is_hp75(a) || !blank_display(now) || np_lp_present(sim))) {
      if (++stable >= 4) return true;
    } else {
      stable = 0;
      snprintf(prev, sizeof prev, "%s", now);
    }
  }
  return false;
}

static bool press_user(np_app *a, int keycode, int timeout_s) {
  sim_key(a->sim, keycode, true);
  run_seconds(a, KEY_HOLD_S);
  sim_key(a->sim, keycode, false);
  return wait_ready(a, timeout_s);
}

static bool press_host(np_app *a, int host, int timeout_s) {
  np_key(a, host, true);
  run_seconds(a, KEY_HOLD_S);
  np_key(a, host, false);
  return wait_ready(a, timeout_s);
}

static bool press_step(np_app *a, key_step_t step, int timeout_s) {
  if (step.host) return press_host(a, step.host, timeout_s);
  if (step.shift_keycode && !press_user(a, step.shift_keycode, timeout_s)) return false;
  return press_user(a, step.keycode, timeout_s);
}

static int append_step(key_step_t *seq, int *n, int keycode, int shift, int host) {
  if (*n >= MAX_KEY_SEQ) {
    headless_error("headless: --keys sequence too long\n");
    return -1;
  }
  seq[*n].keycode = keycode;
  seq[*n].shift_keycode = shift;
  seq[*n].host = host;
  (*n)++;
  return 0;
}

static const key_name_t *lookup_table(const key_name_t *tab, size_t n, const char *tok) {
  if (!tab) return NULL;
  for (size_t i = 0; i < n; i++)
    if (!strcasecmp(tok, tab[i].name)) return &tab[i];
  return NULL;
}

static bool legend_eq(const char *legend, const char *tok) {
  if (!legend || !tok) return false;
  if (!strcasecmp(legend, tok)) return true;
  /* Keymap legends use the faceplate glyphs; --keys also accepts ASCII names. */
  if ((!strcasecmp(tok, "ENTER") || !strcasecmp(tok, "ENTERUP")) &&
      (!strcmp(legend, "ENTER↑") || !strcmp(legend, "ENTER")))
    return true;
  if ((!strcasecmp(tok, "SQRT") || !strcasecmp(tok, "SQX")) && !strcmp(legend, "√x")) return true;
  if (!strcasecmp(tok, "1/X") && !strcmp(legend, "1/x")) return true;
  if ((!strcasecmp(tok, "X<>Y") || !strcasecmp(tok, "XY")) && !strcmp(legend, "x≷y")) return true;
  if ((!strcasecmp(tok, "RDN") || !strcasecmp(tok, "RDOWN")) && !strcmp(legend, "R↓")) return true;
  if (!strcasecmp(tok, "RUP") && !strcmp(legend, "R↑")) return true;
  if (!strcasecmp(tok, "BSP") && !strcmp(legend, "←")) return true;
  if (!strcasecmp(tok, "*") && !strcmp(legend, "×")) return true;
  if (!strcasecmp(tok, "+") && !strcmp(legend, "+=")) return true;
  if (!strcasecmp(tok, "/") && !strcmp(legend, "÷")) return true;
  if (!strcasecmp(tok, "-") && !strcmp(legend, "−")) return true;
  if ((!strcasecmp(tok, "SIGMA+") || !strcasecmp(tok, "S+")) && !strcmp(legend, "Σ+")) return true;
  if (!strcasecmp(tok, "PI") && !strcmp(legend, "π")) return true;
  if (!strcasecmp(tok, "X^2") && !strcmp(legend, "x²")) return true;
  if (!strcasecmp(tok, "Y^X") && !strcmp(legend, "yˣ")) return true;
  if (!strcasecmp(tok, "E^X") && !strcmp(legend, "eˣ")) return true;
  if (!strcasecmp(tok, "10^X") && !strcmp(legend, "10ˣ")) return true;
  return false;
}

static bool lookup_keymap(const char *model, const char *tok, int *keycode) {
  const np_keymap_layout *layout = np_keymap_find(model);
  if (!layout) return false;
  for (unsigned i = 0; i < layout->count; i++) {
    const np_keymap_key *k = &layout->keys[i];
    if (legend_eq(k->legend, tok) || (k->label && !strcasecmp(k->label, tok))) {
      *keycode = k->code;
      return true;
    }
  }
  return false;
}

static const key_profile_t *select_profile(calcdef_t *calcdef) {
  const char *model = calcdef_get_model_name(calcdef);
  switch ((platform_t)calcdef_get_platform(calcdef)) {
  case PLATFORM_COCONUT:
    return &profile_41c;
  case PLATFORM_VOYAGER:
    if (model && !strcasecmp(model, "12C")) return &profile_12c;
    if (model && !strcasecmp(model, "16C")) return &profile_16c;
    if (model && (!strcasecmp(model, "11C") || !strncasecmp(model, "15C", 3)))
      return &profile_11c_15c;
    return &profile_voyager;
  case PLATFORM_TOPCAT:
    if (model && !strcasecmp(model, "91")) return &profile_91;
    if (model && !strcasecmp(model, "92")) return &profile_92;
    if (model && !strcasecmp(model, "97")) return &profile_97;
    return NULL;
  default:
    return NULL;
  }
}

static int keymap_digit(const char *model, int digit) {
  int code = 0;
  char tok[2] = {(char)('0' + digit), 0};
  return lookup_keymap(model, tok, &code) ? code : 0;
}

static int alpha_keycode(unsigned char ch) {
  if (ch >= 'a' && ch <= 'z') ch = (unsigned char)(ch - 'a' + 'A');
  if (ch >= 'A' && ch <= 'E') return 11 + (ch - 'A');
  if (ch >= 'F' && ch <= 'J') return 21 + (ch - 'F');
  if (ch >= 'K' && ch <= 'M') return 32 + (ch - 'K');
  if (ch == 'N') return 41;
  if (ch == 'O') return 42;
  if (ch == 'P') return 43;
  if (ch >= 'Q' && ch <= 'T') return 51 + (ch - 'Q');
  if (ch >= 'U' && ch <= 'X') return 61 + (ch - 'U');
  if (ch == 'Y') return 71;
  if (ch == 'Z') return 72;
  if (ch == '=') return 73;
  if (ch == '?') return 74;
  if (ch == ' ') return 82;
  if (ch >= '0' && ch <= '9') return digit_keycodes_41[ch - '0'];
  if (ch == ',') return 83;
  return -1;
}

static int shifted_alpha_keycode(unsigned char ch) {
  static const struct {
    unsigned char ch;
    int keycode;
  } tab[] = {{'-', 51}, {'+', 61}, {'*', 71}, {'/', 81}, {'%', 22},
             {'<', 24}, {'>', 25}, {'^', 41}, {'$', 43}, {'.', 83}};
  for (size_t i = 0; i < ARRAY_LEN(tab); i++)
    if (tab[i].ch == ch) return tab[i].keycode;
  return -1;
}

static int append_alpha_string(key_step_t *seq, int *n, const char *s) {
  const unsigned char *p = (const unsigned char *)s;
  if (append_step(seq, n, 4, 0, 0) < 0) return -1;
  while (*p) {
    int kc = shifted_alpha_keycode(*p);
    if (kc >= 0) {
      if (append_step(seq, n, kc, 31, 0) < 0) return -1;
      p++;
      continue;
    }
    kc = alpha_keycode(*p);
    if (kc < 0) {
      headless_error("headless: unsupported alpha character '%c'\n", *p);
      return -1;
    }
    if (append_step(seq, n, kc, (*p >= '0' && *p <= '9') ? 31 : 0, 0) < 0) return -1;
    p++;
  }
  return append_step(seq, n, 4, 0, 0);
}

static int hp75_named_host(const char *tok) {
  static const struct {
    const char *name;
    int host;
  } tab[] = {{"RTN", 13},     {"ENTER", 13}, {"ATTN", 27},     {"BACK", 8},
             {"RUN", 0x1008}, {"CLR", 0x1006},{"TIME", 0x1002},{"EDIT", 0x1004},
             {"FETCH", 0x1005},{"OFF", 0x1201}};
  for (size_t i = 0; i < ARRAY_LEN(tab); i++)
    if (!strcasecmp(tok, tab[i].name)) return tab[i].host;
  return 0;
}

static int parse_raw_keycode(calcdef_t *calcdef, const char *tok, int *out) {
  const char *p = tok;
  char *end;
  long val;
  hw_keycode_t hw;
  chip_t *chip = NULL, *extra = NULL;
  int ret_line = 0, extra_ret = 0;
  if (p[0] != 'k' && p[0] != 'K') return 0;
  p++;
  if (*p == '-') p++;
  if (!isdigit((unsigned char)*p)) return 0;
  errno = 0;
  val = strtol(tok + 1, &end, 10);
  if (*end || errno == ERANGE || val < INT_MIN || val > INT_MAX) return 0;
  if (!calcdef_get_key(calcdef, (int)val, &hw, &chip, &ret_line, &extra, &extra_ret)) {
    headless_error("headless: no mapping for user keycode %ld\n", val);
    return -1;
  }
  *out = (int)val;
  return 1;
}

static int append_number(const key_profile_t *prof, const char *model, key_step_t *seq, int *n,
                         const char *tok) {
  const char *p = tok;
  bool neg = false, seen_dot = false, seen_digit = false;
  int digits[10], dot, chs;
  if (prof) {
    memcpy(digits, prof->digits, sizeof digits);
    dot = prof->dot_keycode;
    chs = prof->chs_keycode;
  } else {
    for (int d = 0; d < 10; d++) digits[d] = keymap_digit(model, d);
    if (!lookup_keymap(model, ".", &dot)) dot = 0;
    if (!lookup_keymap(model, "CHS", &chs) && !lookup_keymap(model, "C", &chs)) chs = 0;
  }
  if (*p == '-') {
    neg = true;
    p++;
  }
  while (*p) {
    if (*p >= '0' && *p <= '9') seen_digit = true;
    else if (*p == '.' && !seen_dot) seen_dot = true;
    else return 0;
    p++;
  }
  if (!seen_digit) return 0;
  if (seen_dot && !dot) {
    headless_error("headless: this model has no decimal point key\n");
    return -1;
  }
  if (neg && !chs) {
    headless_error("headless: this model has no CHS key\n");
    return -1;
  }
  p = neg ? tok + 1 : tok;
  while (*p) {
    int kc = (*p == '.') ? dot : digits[*p - '0'];
    if (!kc || append_step(seq, n, kc, 0, 0) < 0) return -1;
    p++;
  }
  if (neg && append_step(seq, n, chs, 0, 0) < 0) return -1;
  return 1;
}

static int parse_keys(np_app *a, const key_profile_t *prof, const char *text, key_step_t *seq,
                      int *n) {
  calcdef_t *calcdef = sim_get_calcdef(a->sim);
  const char *model = a->kml && a->kml->model ? a->kml->model : "";
  const char *p = text;
  *n = 0;
  if (np_is_hp75(a)) {
    while (*p) {
      while (*p && isspace((unsigned char)*p)) p++;
      if (!*p) break;
      if (*p == '"') {
        p++;
        while (*p && *p != '"') {
          if (append_step(seq, n, 0, 0, (unsigned char)*p) < 0) return -1;
          p++;
        }
        if (*p != '"') {
          headless_error("headless: unterminated string in --keys\n");
          return -1;
        }
        p++;
        continue;
      }
      const char *start = p;
      char tok[64];
      while (*p && !isspace((unsigned char)*p) && *p != '"') p++;
      size_t len = (size_t)(p - start);
      if (len >= sizeof tok) {
        headless_error("headless: key token too long\n");
        return -1;
      }
      memcpy(tok, start, len);
      tok[len] = 0;
      int host = hp75_named_host(tok);
      if (host) {
        if (append_step(seq, n, 0, 0, host) < 0) return -1;
        continue;
      }
      for (size_t i = 0; tok[i]; i++)
        if (append_step(seq, n, 0, 0, (unsigned char)tok[i]) < 0) return -1;
    }
    return 0;
  }
  while (*p) {
    while (*p && isspace((unsigned char)*p)) p++;
    if (!*p) break;
    if (*p == '"') {
      const char *start;
      if (!prof || !prof->has_alpha) {
        headless_error("headless: this model does not support ALPHA strings\n");
        return -1;
      }
      p++;
      start = p;
      while (*p && *p != '"') p++;
      if (*p != '"') {
        headless_error("headless: unterminated string in --keys\n");
        return -1;
      }
      {
        char str[256];
        size_t len = (size_t)(p - start);
        if (len >= sizeof str) {
          headless_error("headless: ALPHA string too long\n");
          return -1;
        }
        memcpy(str, start, len);
        str[len] = 0;
        p++;
        if (append_alpha_string(seq, n, str) < 0) return -1;
      }
      continue;
    }
    {
      const char *start = p;
      char tok[64];
      const key_name_t *kn = NULL;
      int raw = 0, rc, mapped = 0;
      while (*p && !isspace((unsigned char)*p) && *p != '"') p++;
      size_t len = (size_t)(p - start);
      if (len >= sizeof tok) {
        headless_error("headless: key token too long\n");
        return -1;
      }
      memcpy(tok, start, len);
      tok[len] = 0;
      if (prof) {
        kn = lookup_table(prof->model_keys, prof->n_model_keys, tok);
        if (!kn && prof == &profile_11c_15c) {
          if (!strcasecmp(model, "11c"))
            kn = lookup_table(key_names_11c, ARRAY_LEN(key_names_11c), tok);
          else
            kn = lookup_table(key_names_15c, ARRAY_LEN(key_names_15c), tok);
        }
        if (!kn) kn = lookup_table(prof->shared_keys, prof->n_shared_keys, tok);
      }
      if (kn) {
        if (append_step(seq, n, kn->user_keycode, kn->shift_keycode, 0) < 0) return -1;
        continue;
      }
      if (lookup_keymap(model, tok, &mapped)) {
        if (append_step(seq, n, mapped, 0, 0) < 0) return -1;
        continue;
      }
      rc = parse_raw_keycode(calcdef, tok, &raw);
      if (rc < 0) return -1;
      if (rc > 0) {
        if (append_step(seq, n, raw, 0, 0) < 0) return -1;
        continue;
      }
      rc = append_number(prof, model, seq, n, tok);
      if (rc < 0) return -1;
      if (rc > 0) continue;
      headless_error("headless: unknown key '%s'\n", tok);
      return -1;
    }
  }
  return 0;
}

static bool parse_mod_arg(const char *arg, mod_arg_t *out) {
  const char *colon = strrchr(arg, ':');
  char *end;
  long port;
  out->port = 0;
  out->path = NULL;
  if (colon && colon > arg && !(colon == arg + 1 && isalpha((unsigned char)arg[0]) &&
                              (colon[1] == '\\' || colon[1] == '/'))) {
    errno = 0;
    port = strtol(colon + 1, &end, 10);
    if (*end || end == colon + 1 || errno == ERANGE || port < 1 || port > 4) return false;
    size_t n = (size_t)(colon - arg);
    out->port = (int)port;
    out->path = malloc(n + 1);
    if (!out->path) return false;
    memcpy(out->path, arg, n);
    out->path[n] = 0;
    return true;
  }
  out->path = malloc(strlen(arg) + 1);
  if (!out->path) return false;
  strcpy(out->path, arg);
  return true;
}

static bool parse_switch_arg(const char *arg, switch_arg_t *out) {
  const char *eq = strchr(arg, '=');
  char *end1, *end2;
  long num, pos;
  if (!eq || eq == arg || !eq[1]) return false;
  errno = 0;
  num = strtol(arg, &end1, 10);
  if (end1 != eq || errno == ERANGE || num < 0 || num > UINT8_MAX) return false;
  pos = strtol(eq + 1, &end2, 10);
  if (*end2 || end2 == eq + 1 || errno == ERANGE || pos < 0 || pos > UINT8_MAX) return false;
  out->number = (int)num;
  out->pos = (int)pos;
  return true;
}

static int next_free_port(sim_t *sim) {
  for (int port = 1; port <= 4; port++)
    if (!plugin_module_get_by_port(sim, port)) return port;
  return -1;
}

static bool path_is_file(const char *path) {
  FILE *f = fopen(path, "rb");
  if (!f) return false;
  fclose(f);
  return true;
}

static const char *path_leaf(const char *path) {
  const char *base = path;
  for (const char *p = path; *p; p++)
    if (*p == '/' || *p == '\\') base = p + 1;
  return base;
}

static bool resolve_mod_path(const char *faces, char **path) {
  char cand[4096], parent[4096];
  const char *leaf;
  if (path_is_file(*path)) return true;
  leaf = path_leaf(*path);
  /* Only a bare name may select a bundled module. */
  if (leaf != *path) return false;
  if (faces && *faces) {
    int n = snprintf(cand, sizeof cand, "%s/modules/%s", faces, leaf);
    if (n >= 0 && (size_t)n < sizeof cand && path_is_file(cand)) {
      free(*path);
      *path = malloc(strlen(cand) + 1);
      if (!*path) return false;
      strcpy(*path, cand);
      return true;
    }
    n = snprintf(parent, sizeof parent, "%s", faces);
    if (n < 0 || (size_t)n >= sizeof parent) return false;
    char *slash = strrchr(parent, '/');
    if (!slash) slash = strrchr(parent, '\\');
    if (slash) {
      *slash = 0;
      n = snprintf(cand, sizeof cand, "%s/modules/%s", parent, leaf);
      if (n >= 0 && (size_t)n < sizeof cand && path_is_file(cand)) {
        free(*path);
        *path = malloc(strlen(cand) + 1);
        if (!*path) return false;
        strcpy(*path, cand);
        return true;
      }
    }
  }
  return false;
}

static bool resolve_calculator(const char *faces, const char *name, char *kml, size_t kml_size,
                               char *firmware, size_t fw_size) {
  firmware[0] = 0;
  if (!name || !*name) return false;
  const char *ext = strrchr(name, '.');
  if (ext && !strcasecmp(ext, ".kml") && path_is_file(name)) {
#ifndef _WIN32
    char *resolved = realpath(name, NULL);
    if (resolved) {
      int n = snprintf(kml, kml_size, "%s", resolved);
      free(resolved);
      return n >= 0 && (size_t)n < kml_size;
    }
#endif
    if (strlen(name) >= kml_size) return false;
    snprintf(kml, kml_size, "%s", name);
    return true;
  }
  if (!faces || !*faces) return false;
  np_known_calculators catalog;
  np_known_scan(faces, &catalog);
  char want[64];
  snprintf(want, sizeof want, "%s", name);
  for (char *c = want; *c; c++) *c = (char)tolower((unsigned char)*c);
  const np_known_calculator *item = np_known_folder(&catalog, want);
  if (!item) item = np_known_find(&catalog, want);
  if (!item && want[0] == 'h' && want[1] == 'p') {
    const char *rest = want + 2 + (want[2] == '-' || want[2] == '_');
    item = np_known_folder(&catalog, rest);
    if (!item) item = np_known_find(&catalog, rest);
  }
  if (item) {
    snprintf(kml, kml_size, "%s", item->path);
    return true;
  }
  /* Firmware names such as 15c-192 or 25c-lp open the parent face. */
  char parent[64];
  snprintf(parent, sizeof parent, "%s", want);
  while (strrchr(parent, '-')) {
    *strrchr(parent, '-') = 0;
    item = np_known_find(&catalog, parent);
    if (item) {
      snprintf(kml, kml_size, "%s", item->path);
      snprintf(firmware, fw_size, "%s", want);
      return true;
    }
  }
  return false;
}

static int clear_keycode(np_app *a, const key_profile_t *prof) {
  int code = 0;
  if (prof && prof->clear_error_keycode) return prof->clear_error_keycode;
  const char *model = a->kml && a->kml->model ? a->kml->model : "";
  if (lookup_keymap(model, "CLx", &code) || lookup_keymap(model, "CLX", &code) ||
      lookup_keymap(model, "CLR", &code) || lookup_keymap(model, "CE", &code) ||
      lookup_keymap(model, "C", &code))
    return code;
  return 0;
}

static bool same_module_file(const char *left, const char *right) {
  if (!left || !right) return false;
  if (!strcmp(left, right)) return true;
#ifdef _WIN32
  char x[4096], y[4096];
  DWORD nx = GetFullPathNameA(left, sizeof x, x, NULL);
  DWORD ny = GetFullPathNameA(right, sizeof y, y, NULL);
  return nx && nx < sizeof x && ny && ny < sizeof y && !strcasecmp(x, y);
#else
  struct stat x, y;
  return !stat(left, &x) && !stat(right, &y) && x.st_dev == y.st_dev && x.st_ino == y.st_ino;
#endif
}

/* The command line requests a configuration. Unlike the port editor, it must
   neither replace another module nor move one that came back with a state. */
static bool install_module(np_app *a, const mod_arg_t *mod, char *why, size_t size, bool window) {
  for (int port = 1; port <= 4; port++) {
    plugin_module_t *m = plugin_module_get_by_port(a->sim, port);
    if (!m || !same_module_file(plugin_module_get_path(m), mod->path)) continue;
    if (!mod->port || mod->port == port) return true;
  }
  int port = mod->port ? mod->port : next_free_port(a->sim);
  if (port >= 1 && port <= 4 && plugin_module_get_by_port(a->sim, port)) {
    if (why && size) snprintf(why, size, "Port %d is already in use.", port);
    return false;
  }
  if (port < 1) return false;
  return window ? np_module_install_startup(a, mod->path, port, why, size)
                : np_module_install(a, mod->path, port, why, size);
}

bool np_mod_install(np_app *a, const char *faces, const char *spec, char *why, size_t size) {
  mod_arg_t mod;
  memset(&mod, 0, sizeof mod);
  if (why && size)
    why[0] = 0;
  if (!a || !spec || !parse_mod_arg(spec, &mod)) {
    if (why && size)
      snprintf(why, size, "Bad --mod argument.");
    return false;
  }
  if (!resolve_mod_path(faces, &mod.path)) {
    if (why && size)
      snprintf(why, size, "Cannot find module '%s'.", spec);
    free(mod.path);
    return false;
  }
  bool ok = install_module(a, &mod, why, size, true);
  if (!ok && why && size && !why[0])
    snprintf(why, size, "Failed to load module '%s'.", spec);
  free(mod.path);
  return ok;
}

bool np_startup_can_load(np_app *a) {
  if (!a || !a->sim) return false;
  calcdef_t *def = sim_get_calcdef(a->sim);
  if (!np_used(a)) {
    /* A new HP-41 needs its ROM to lay out RAM for the RAW importer. */
    if (calcdef_get_platform(def) == PLATFORM_COCONUT) run_seconds(a, 1.5);
    return true;
  }
  /* The listing loader can power up a dark calculator and clear an error.
     Leave the resumed calculator alone in these cases. */
  const char *lcd = np_display_text(a);
  return lcd && !blank_display(lcd) && !strstr(lcd, "Error") && !strstr(lcd, "ERROR") &&
         !strstr(lcd, "SEE 1") && !strstr(lcd, "5EE 1") &&
         !program_running(a) && !(calcdef_get_arch(def) == ARCH_NUT && nut_awake(a->sim));
}

static bool np_calculator_ready(np_app *a, int timeout_s) {
  if (!a || !a->sim)
    return false;
  calcdef_t *calcdef = sim_get_calcdef(a->sim);
  const key_profile_t *prof = select_profile(calcdef);
  char lcd[LCD_BUF];
  if (!wait_ready(a, timeout_s))
    return false;
  copy_display(a, lcd, sizeof lcd);
  if (np_lp_present(a->sim) &&
      (np_lp_asleep(a->sim) || strstr(lcd, "LP") || strstr(lcd, "LEEP"))) {
    int wake = clear_keycode(a, prof);
    if (!wake) lookup_keymap(a->kml->model, "CLx", &wake);
    if (!wake || !press_user(a, wake, timeout_s))
      return false;
    copy_display(a, lcd, sizeof lcd);
  }
  if (np_is_hp75(a)) {
    uint64_t start = get_elapsed_time_us();
    while (lcd[0] != '>' && !timed_out(start, timeout_s)) {
      run_seconds(a, 0.05);
      copy_display(a, lcd, sizeof lcd);
    }
    if (lcd[0] != '>')
      return false;
  }
  if (calcdef_get_platform(calcdef) == PLATFORM_VOYAGER && blank_display(lcd)) {
    if (!press_user(a, 41, timeout_s))
      return false;
    copy_display(a, lcd, sizeof lcd);
  }
  {
    int clear = clear_keycode(a, prof);
    if (clear && !np_is_hp75(a) &&
        (strstr(lcd, "MEMORY LOST") || strstr(lcd, "Error") || strstr(lcd, "ERROR") ||
         strstr(lcd, "5EE 1") || strstr(lcd, "SEE 1"))) {
      for (int tries = 0; tries < 5; tries++) {
        if (!press_user(a, clear, timeout_s))
          return false;
        copy_display(a, lcd, sizeof lcd);
        if (!strstr(lcd, "MEMORY LOST") && !strstr(lcd, "Error") && !strstr(lcd, "ERROR") &&
            !strstr(lcd, "5EE 1") && !strstr(lcd, "SEE 1"))
          break;
      }
      if (strstr(lcd, "MEMORY LOST") || strstr(lcd, "Error") || strstr(lcd, "ERROR") ||
          strstr(lcd, "5EE 1") || strstr(lcd, "SEE 1"))
        return false;
    }
  }
  return wait_ready(a, timeout_s);
}

int np_headless_run(int argc, char *const *argv, const char *default_faces) {
  const char *model = NULL, *faces = default_faces, *keys_text = NULL, *expect_text = NULL;
  bool show = false;
  int timeout_s = DEFAULT_TIMEOUT_S;
  mod_arg_t mods[MAX_MODS];
  const char *specs[MAX_MODS];
  int nmods = 0;
  const char *programs[MAX_PROGRAMS];
  int nprograms = 0;
  switch_arg_t switches[MAX_SWITCHES];
  int nswitches = 0;
  key_step_t seq[MAX_KEY_SEQ];
  int nseq = 0, status = 0;
  char kml[4096], firmware[64], lcd[LCD_BUF];
  np_app *a = NULL;

  memset(mods, 0, sizeof mods);
  elapsed_time_us_init();

  for (int i = 1; i < argc; i++) {
    const char *arg = argv[i];
    if (flag_eq(arg, "faceplates") || (!strcmp(arg, "-f"))) {
      const char *value = np_option_value(argc, argv, &i);
      if (!value) {
        headless_error("headless: --faceplates needs a folder\n");
        return 2;
      }
      faces = value;
    } else if (flag_eq(arg, "model") || !strcmp(arg, "-m")) {
      const char *value = np_option_value(argc, argv, &i);
      if (!value) {
        headless_error("headless: --model needs a calculator name\n");
        return 2;
      }
      model = value;
    } else if (flag_eq(arg, "mod")) {
      const char *value = np_option_value(argc, argv, &i);
      if (!value) {
        headless_error("headless: --mod needs PATH or PATH:PORT\n");
        return 2;
      }
      if (nmods >= MAX_MODS) {
        headless_error("headless: too many --mod arguments\n");
        return 2;
      }
      specs[nmods++] = value;
    } else if (flag_eq(arg, "program")) {
      const char *value = np_option_value(argc, argv, &i);
      if (!value) {
        headless_error("headless: --program needs a path\n");
        return 2;
      }
      if (nprograms >= MAX_PROGRAMS) {
        headless_error("headless: too many --program arguments\n");
        return 2;
      }
      programs[nprograms++] = value;
    } else if (flag_eq(arg, "switch")) {
      const char *value = np_option_value(argc, argv, &i);
      if (!value) {
        headless_error("headless: --switch needs N=POS\n");
        return 2;
      }
      if (nswitches >= MAX_SWITCHES || !parse_switch_arg(value, &switches[nswitches])) {
        headless_error("headless: bad --switch '%s' (expected N=POS)\n", value);
        return 2;
      }
      nswitches++;
    } else if (flag_eq(arg, "keys")) {
      const char *value = np_option_value(argc, argv, &i);
      if (!value) {
        headless_error("headless: --keys needs a string\n");
        return 2;
      }
      keys_text = value;
    } else if (flag_eq(arg, "show"))
      show = true;
    else if (flag_eq(arg, "expect")) {
      const char *value = np_option_value(argc, argv, &i);
      if (!value) {
        headless_error("headless: --expect needs a string\n");
        return 2;
      }
      expect_text = value;
      show = true;
    } else if (flag_eq(arg, "timeout")) {
      const char *value = np_option_value(argc, argv, &i);
      if (!value) {
        headless_error("headless: --timeout needs seconds\n");
        return 2;
      }
      char *end;
      errno = 0;
      long seconds = strtol(value, &end, 10);
      if (*end || errno == ERANGE || seconds <= 0 || seconds > INT_MAX) {
        headless_error("headless: --timeout must be positive\n");
        return 2;
      }
      timeout_s = (int)seconds;
    } else if (flag_eq(arg, "help") || !strcmp(arg, "-h")) {
      np_headless_usage(stdout);
      return 0;
    } else if (flag_eq(arg, "no-sound") || flag_eq(arg, "debug-pacs")) {
      continue;
    } else if (flag_name(arg)) {
      headless_error("headless: unrecognized option '%s'\n", arg);
      return 2;
    } else if (!model)
      model = arg;
    else {
      headless_error("headless: unexpected argument '%s'\n", arg);
      return 2;
    }
  }

  if (!model) {
    headless_error("headless: name a calculator (e.g. 41cx, 12c, 15c)\n");
    return 2;
  }
  if (!keys_text && !show) {
    headless_error("headless: needs --keys and/or --show\n");
    return 2;
  }
  if (!resolve_calculator(faces, model, kml, sizeof kml, firmware, sizeof firmware)) {
    headless_error("headless: cannot find calculator '%s'\n", model);
    return 2;
  }

  if (!strcmp(model, "75c") || (strlen(model) >= 3 && !strncmp(model, "75c", 3)))
    np_hp75_set_host_clock(true);
  a = np_open_for_keyboard(kml);
  if (!a) {
    headless_error("headless: %s\n", np_open_error());
    status = 2;
    goto done;
  }
  np_set_speed(a, 1);
  if (np_is_hp75(a)) np_hp75_set_host_clock(true);
  if (firmware[0] && !np_firmware_select(a, firmware)) {
    headless_error("headless: cannot select firmware '%s'\n", firmware);
    status = 2;
    goto done;
  }

  calcdef_t *calcdef = sim_get_calcdef(a->sim);
  const key_profile_t *prof = select_profile(calcdef);
  if (nmods && calcdef_get_platform(calcdef) != PLATFORM_COCONUT) {
    headless_error("headless: --mod is for the HP-41 family\n");
    status = 2;
    goto done;
  }
  if (keys_text && parse_keys(a, prof, keys_text, seq, &nseq) < 0) {
    status = 2;
    goto done;
  }

  for (int i = 0; i < nmods; i++) {
    if (!parse_mod_arg(specs[i], &mods[i])) {
      headless_error("headless: bad --mod '%s'\n", specs[i]);
      status = 2;
      goto done;
    }
    char why[160] = "";
    if (!resolve_mod_path(faces, &mods[i].path)) {
      headless_error("headless: cannot find module '%s'\n", mods[i].path ? mods[i].path : "");
      status = 2;
      goto done;
    }
    if (!install_module(a, &mods[i], why, sizeof why, false)) {
      headless_error("headless: failed to load module '%s'%s%s\n", mods[i].path,
              why[0] ? ": " : "", why);
      status = 2;
      goto done;
    }
  }
  for (int i = 0; i < nswitches; i++) {
    if (!sim_set_switch(a->sim, (uint8_t)switches[i].number, (uint8_t)switches[i].pos)) {
      headless_error("headless: invalid switch %d=%d\n", switches[i].number, switches[i].pos);
      status = 2;
      goto done;
    }
  }

  if (!np_calculator_ready(a, timeout_s)) {
    headless_error("headless: timeout waiting for power-on ready\n");
    status = 1;
    goto done;
  }

  for (int i = 0; i < nprograms; i++) {
    char message[256] = "";
    if (!np_program_file_load(a, programs[i], NULL, message, sizeof message)) {
      headless_error("headless: failed to load program '%s'%s%s\n", programs[i],
              message[0] ? ": " : "", message);
      status = 2;
      goto done;
    }
  }

  for (int i = 0; i < nseq; i++) {
    if (!press_step(a, seq[i], timeout_s)) {
      headless_error("headless: timeout waiting for ready after keys\n");
      status = 1;
      goto done;
    }
  }

  if (!wait_ready(a, timeout_s)) {
    headless_error("headless: timeout waiting for ready after keys\n");
    status = 1;
    goto done;
  }
  copy_display(a, lcd, sizeof lcd);
  if (show && (printf("%s\n", lcd) < 0 || fflush(stdout) || ferror(stdout))) {
    headless_error("headless: cannot write the display\n");
    status = 2;
    goto done;
  }
  if (expect_text) {
    char got[LCD_BUF], want[LCD_BUF];
    trim_copy(lcd, got, sizeof got);
    trim_copy(expect_text, want, sizeof want);
    if (strcmp(got, want)) {
      headless_error("headless: expect failed: got %s want %s\n", got, want);
      status = 1;
    }
  }

done:
  if (a) np_close(a);
  for (int i = 0; i < nmods; i++) free(mods[i].path);
  return status;
}
