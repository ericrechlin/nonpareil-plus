/* SPDX-License-Identifier: GPL-2.0-or-later */
#include "program_loader.h"
#include "program_listing.h"
#include "program_translate.h"
#include "firmware.h"
#include "hp65_card.h"
#include "keymap.h"
#include "mode_switch.h"
#include "panamatik.h"
#include "paper_text.h"
#include "power_switch.h"
#include "debug_record.h"
#include "calcdef.h"
#include "arch.h"
#include "user_registers.h"
#include <ctype.h>
#include <stdarg.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

/* ---- Model profiles --------------------------------------------------
   Keycodes are the KML user keycodes, which are the row/column codes the
   handbooks print. Sequences are space-separated codes; "0".."9" and "."
   name the digit and decimal-point keys. */
typedef struct {
  const char *models;     /* space-separated KML model ids */
  int prgm_switch;        /* switch index for PRGM/RUN, -1 = key toggle */
  int prgm_pos, run_pos;
  const char *pr_key;     /* key sequence toggling PRGM/RUN (switchless) */
  const char *clear;      /* CLEAR PRGM, pressed in PRGM mode */
  const char *top;        /* go to step 0 */
  bool top_in_run;        /* "top" is pressed in RUN mode */
  const char *sst;        /* single step, pressed in PRGM mode */
  const char *digit_ops;  /* "|"-separated code prefixes whose operand is a
                             step number typed digit by digit (GTO nn) */
  int max_steps;          /* program memory, 0 = depends on memory use */
  unsigned hold, gap;     /* pacing in cycles: about 4x the shortest hold and 3x
                             the shortest gap with which the model's
                             full-memory program still loads
                             (tests/program_loader.c --calibrate) */
  bool dot_step;          /* HP-55: "01.  01", one key per step, no CLEAR PRGM */
  const char *dash_code;  /* HP-55: a "-nn" display code is one GTO step with a
                             two-digit address: the GTO key, then the digits */
  bool letter_steps;      /* HP-95C: steps are numbered per program ("A-001");
                             the display shows the program letter, and "top"
                             (GTO . X) takes the listing's program letter */
} np_prog_profile;

static const np_prog_profile profiles[] = {
  /* Woodstock */
  {"25 25c", 1, 0, 1, NULL, "14 32", "13 0 0", true, "11", "13", 49, 32, 1000, false, NULL, false},
  {"29c", 1, 0, 1, NULL, "14 32", "13 . 0 0", true, "11", "", 98, 32, 1750, false, NULL, false},
  /* Sting */
  {"19c", 1, 0, 1, NULL, "16 22", "14 . 0 0", true, "15", "", 98, 32, 2250, false, NULL, false},
  /* Spice */
  {"33e 33c", 1, 0, 1, NULL, "14 32", "13 0 0", true, "11", "13|12", 49, 32, 1450, false, NULL, false},
  {"34c", 1, 0, 1, NULL, "14 32", "25 12", true, "25 24", "", 210, 32, 1500, false, NULL, false},
  {"38e 38c", -1, 0, 0, "25 41", "25 34", "25 42 0 0", true, "25 44", "25 7", 99, 32, 1150, false, NULL, false},
  /* Voyager */
  {"11c", -1, 0, 0, "43 31", "42 33", "22 . 0 0 0", false, "21", "", 203, 128, 2850, false, NULL, false},
  {"15c 15c-192", -1, 0, 0, "43 31", "42 33", "22 16 0 0 0", false, "21", "", 0, 128, 2950, false, NULL, false},
  {"16c 16c-extended", -1, 0, 0, "43 31", "42 33", "22 48 0 0 0", false, "32", "", 0, 128, 3300, false, NULL, false},
  {"12c", -1, 0, 0, "42 31", "42 33", "43 33 0 0", true, "32", "43 33", 99, 128, 2300, false, NULL, false},
  {"10c", -1, 0, 0, "43", "42 33", "22 0 0", true, "32", "22", 79, 128, 2250, false, NULL, false},
  /* HP-95C (Topcat): PRGM/RUN is switch 2 (0 = PRGM). There is no CL PRGM:
     each of the four programs is cleared by g CLEAR A-D in PRGM mode, so the
     clear sequence clears all four. GTO . X (PRGM) positions at program X's
     marker; step numbers are per program and the display shows "A-001". */
  {"95c", 2, 0, 1, NULL, NULL, "63 66", false, "54", "", 200, 32, 4000, false, NULL, true},
  /* Classic */
  {"55", 1, 1, 2, NULL, NULL, "35 0 0", true, "25", "", 49, 32, 850, true, "35", false},
  /* HP-67 (W/PRGM-RUN switch 1) and HP-97 (switch 2): f CL PRGM in W/PRGM,
     h RTN / RTN in RUN goes to step 000. The 97's lower keypad prints and
     shows negative keycodes (-21 ENTER). */
  {"67", 1, 0, 1, NULL, "31 44", "35 22", true, "25", "", 224, 2000, 20000, false, NULL, false},
  {"97", 2, 0, 1, NULL, "16 -54", "24", true, "26", "", 224, 2000, 20000, false, NULL, false},
};

static bool word_in(const char *list, const char *word) {
  size_t n = strlen(word);
  for (const char *p = list; *p;) {
    size_t w = strcspn(p, " ");
    if (w == n && !strncmp(p, word, n)) return true;
    p += w;
    while (*p == ' ') p++;
  }
  return false;
}
static const np_prog_profile *profile_for(const char *model) {
  if (!model) return NULL;
  for (unsigned i = 0; i < sizeof profiles / sizeof profiles[0]; i++)
    if (word_in(profiles[i].models, model)) return &profiles[i];
  return NULL;
}
size_t np_program_list_models(char (*models)[32], size_t capacity) {
  size_t count = 0;
  for (size_t i = 0; i < sizeof profiles / sizeof profiles[0]; i++) {
    for (const char *name = profiles[i].models; *name;) {
      size_t length = strcspn(name, " ");
      if (count < capacity)
        snprintf(models[count], sizeof models[count], "%.*s", (int)length, name);
      count++;
      name += length;
      while (*name == ' ') name++;
    }
  }
  if (count < capacity) strcpy(models[count], "65");
  count++;
  return count;
}
bool np_program_model_supported(const char *model) { return profile_for(model) != NULL; }
bool np_program_model_accepts(const char *calculator, const char *listing) {
  const np_prog_profile *pf = profile_for(calculator);
  if (!pf || !listing) return false;
  if (!strcmp(calculator, listing)) return true;
  /* A listing for an extended-memory model (the 15C-192, the 16C Extended)
     needs that memory: it is not offered on the plain model. */
  if (word_in("15c-192 16c-extended", listing)) return false;
  return profile_for(listing) == pf && word_in(pf->models, listing);
}

/* ---- Listing parser --------------------------------------------------- */
static void fail(char *error, size_t size, const char *fmt, ...) {
  if (!error || !size) return;
  va_list ap; va_start(ap, fmt); vsnprintf(error, size, fmt, ap); va_end(ap);
}
static bool hex_register_model(const char *model) {
  return word_in("16c 16c-extended", model);
}
static bool code_token(const char *t, size_t n, bool hex_registers) {
  if (!n || n > 3) return false;
  if (t[0] == '-') {               /* HP-97 lower keypad: "-21" */
    if (n != 3) return false;
    return isdigit((unsigned char)t[1]) && isdigit((unsigned char)t[2]);
  }
  if (t[0] == '.') {               /* ".1" register/label after a decimal point */
    if (n < 2) return false;
    if (hex_registers && n == 2 && isxdigit((unsigned char)t[1])) return true;
    for (size_t i = 1; i < n; i++) if (!isdigit((unsigned char)t[i])) return false;
    return true;
  }
  if (n == 1 && strchr("ABCDEFabcdef", t[0])) return true;   /* the 16C prints b and d in lower case */
  /* HP-95C JUMP: the target program's letter and the label as one display
     group ("62 63 b5", as the program display shows a JUMP). */
  if (n == 2 && strchr("ABCDEFabcdef", t[0]) && isdigit((unsigned char)t[1])) return true;
  if (n > 2) return false;
  for (size_t i = 0; i < n; i++) if (!isdigit((unsigned char)t[i])) return false;
  return true;
}
static char *trim(char *s) {
  while (isspace((unsigned char)*s)) s++;
  char *e = s + strlen(s);
  while (e > s && isspace((unsigned char)e[-1])) *--e = 0;
  return s;
}
void np_program_translation_comment(np_program *program, const char *comment) {
  if (!strcmp(comment, "keyboard-statistics: yes"))
    program->keyboard_statistics = true;
  static const char clear_flags[] = "SET STATUS: flags 0-3 off";
  if (!strncmp(comment, clear_flags, sizeof clear_flags - 1) &&
      strchr(",;.", comment[sizeof clear_flags - 1])) {
    program->source_flags_known = 7;
    program->source_flags = 0;
  }
  if (!strncmp(comment, "Data card", 9)) {
    const char *data = strchr(comment, ':');
    if (data)
      for (const char *at = data + 1; *at; at++)
        if (at[0] == 'R' && isspace((unsigned char)at[-1]) &&
            isdigit((unsigned char)at[1]) && isspace((unsigned char)at[2]))
          program->data_card_registers |= 1u << (at[1] - '0');
  }
  static const char prefix[] = "indirect-index-max: ";
  if (!strncmp(comment, prefix, sizeof prefix - 1)) {
    const char *value = comment + sizeof prefix - 1;
    if (*value >= '1' && *value <= '9' && !value[1])
      program->indirect_index_max = (unsigned)(*value - '0');
  }
}

static bool parse_listing(const char *text, np_program *out, char *error, size_t size,
                          bool allow_empty) {
  if (!text || !out) return false;
  memset(out, 0, sizeof *out);
  int lineno = 0;
  const char *p = text;
  if ((unsigned char)p[0] == 0xef && (unsigned char)p[1] == 0xbb && (unsigned char)p[2] == 0xbf) p += 3;
  while (*p) {
    char line[512];
    size_t n = strcspn(p, "\n");
    lineno++;
    if (n >= sizeof line) { fail(error, size, "line %d is too long", lineno); return false; }
    memcpy(line, p, n); line[n] = 0;
    p += n; if (*p) p++;
    char *s = trim(line);
    if (*s == '#' && !out->count)
      np_program_translation_comment(out, trim(s + 1));
    char *hash = strchr(s, '#');
    /* The HP-16C prints "g #B" before the number-of-bits keycodes. */
    if (hash && hex_register_model(out->model) && hash > line &&
        hash[1] == 'B' && isspace((unsigned char)hash[2])) {
      char *shift = hash;
      while (shift > line && isspace((unsigned char)shift[-1])) shift--;
      const char *start = line + strspn(line, " \t");
      if ((isdigit((unsigned char)*start) || (shift > line && start == shift - 1)) &&
          shift > line && shift[-1] == 'g' &&
          (shift == line + 1 || isspace((unsigned char)shift[-2])))
        hash = strchr(hash + 2, '#');
    }
    if (hash) *hash = 0;
    s = trim(s);
    if (!*s) continue;
    char *colon = strchr(s, ':');
    if (colon && colon > s && isalpha((unsigned char)s[0])) {
      size_t k = (size_t)(colon - s);
      char *value = trim(colon + 1);
      if (k == 5 && !strncmp(s, "model", 5)) {
        snprintf(out->model, sizeof out->model, "%s", value);
        for (char *c = out->model; *c; c++) *c = (char)tolower((unsigned char)*c);
        continue;
      }
      if (k == 5 && !strncmp(s, "title", 5)) { snprintf(out->title, sizeof out->title, "%s", value); continue; }
      if (k == 6 && !strncmp(s, "source", 6)) {
        if (out->sources < NP_PROG_MAX_SOURCES)
          snprintf(out->source[out->sources++], sizeof out->source[0], "%s", value);
        continue;
      }
      fail(error, size, "line %d: unknown header \"%.*s\"", lineno, (int)k, s);
      return false;
    }
    if (!out->model[0]) { fail(error, size, "line %d: the listing must start with \"model:\"", lineno); return false; }
    if (out->count >= NP_PROG_MAX_STEPS) { fail(error, size, "line %d: more than %d steps", lineno, NP_PROG_MAX_STEPS); return false; }
    np_prog_step *st = &out->step[out->count];
    st->line = lineno; st->number = -1;
    /* Tokenize on spaces, tabs and commas, remembering the whitespace gap
       before each token (a tab counts as two spaces). */
    char *tok[64]; int gap[64]; int nt = 0;
    int g = 0;
    for (char *c = s; *c;) {
      if (*c == ' ' || *c == '\t' || *c == ',') {
        g += *c == '\t' ? 2 : *c == ' ';
        *c++ = 0;
        continue;
      }
      if (nt == 64) { fail(error, size, "line %d: too many fields", lineno); return false; }
      gap[nt] = g; tok[nt++] = c; g = 0;
      while (*c && *c != ' ' && *c != '\t' && *c != ',') c++;
    }
    /* HP-15C: a trailing "u" marks a step keyed in USER mode ("44,15,u"). */
    if (nt > 1 && !strcmp(tok[nt - 1], "u")) { st->user = true; nt--; }
    int first = 0;
    /* Leading step number: "01", "001", "07-", "7.", or the HP-95C's
       per-program "A-001" (the letter is the program the step is in). */
    if (nt > 1) {
      char *t0 = tok[0]; size_t k = strlen(t0);
      while (k && (t0[k - 1] == '-' || t0[k - 1] == '.')) t0[--k] = 0;
      bool letter = k > 2 && strchr("ABCDabcd", t0[0]) && t0[1] == '-';
      if (letter) {
        bool digits = true;
        for (size_t i = 2; i < k; i++) digits &= isdigit((unsigned char)t0[i]) != 0;
        if (digits) { st->program = (char)toupper((unsigned char)t0[0]); st->number = atoi(t0 + 2); first = 1; }
      } else {
        bool digits = k > 0;
        for (size_t i = 0; i < k; i++) digits &= isdigit((unsigned char)t0[i]) != 0;
        if (digits) { st->number = atoi(t0); first = 1; }
      }
    }
    /* Keycodes: the tokens after the last gap of two or more spaces, when
       they all look like codes (columns are separated that way); otherwise
       the trailing run of code-like tokens. */
    int last = -1;
    bool hex_registers = hex_register_model(out->model);
    for (int i = nt - 1; i > first; i--) {
      bool codes = true;
      for (int j = i; j < nt; j++) codes &= code_token(tok[j], strlen(tok[j]), hex_registers);
      if (!codes) break;
      if (gap[i] >= 2) { last = i; break; }
    }
    if (last < 0) {
      last = nt;
      while (last > first && code_token(tok[last - 1], strlen(tok[last - 1]), hex_registers)) last--;
    }
    int count = nt - last;
    if (!count) { fail(error, size, "line %d: no keycodes", lineno); return false; }
    if (count > NP_PROG_MAX_CODES) { fail(error, size, "line %d: more than %d keycodes", lineno, NP_PROG_MAX_CODES); return false; }
    st->count = count;
    for (int i = 0; i < count; i++) snprintf(st->code[i], sizeof st->code[i], "%s", tok[last + i]);
    char *m = st->mnemonic; size_t room = sizeof st->mnemonic;
    for (int i = first; i < last && room > 1; i++) {
      int w = snprintf(m, room, "%s%s", i > first ? " " : "", tok[i]);
      if (w < 0 || (size_t)w >= room) break;
      m += w; room -= (size_t)w;
    }
    out->count++;
  }
  if (!out->model[0]) { fail(error, size, "the listing has no \"model:\" line"); return false; }
  if (!allow_empty && !out->count) {
    fail(error, size, "the listing has no steps");
    return false;
  }
  return true;
}
static bool modern_listing(const char *text) {
  if (!text) return false;
  if (!strncmp(text, "\xef\xbb\xbf", 3)) text += 3;
  text += strspn(text, " \t\r\n");
  return np_listing_has_model_header(text) ||
         !strncmp(text, "#!", 2) || !strncmp(text, "PROG", 4) || *text == '{';
}

bool np_program_parse(const char *text, np_program *out, char *error, size_t size) {
  return modern_listing(text) ? np_program_read_listing(text, NULL, false, out, error, size) :
                               parse_listing(text, out, error, size, false);
}
bool np_program_parse_draft(const char *text, np_program *out, char *error, size_t size) {
  return modern_listing(text) ? np_program_read_listing(text, NULL, true, out, error, size) :
                               parse_listing(text, out, error, size, true);
}
bool np_program_parse_draft_for(const char *text, const char *model, np_program *out,
                               char *error, size_t size) {
  return np_program_read_listing(text, model, true, out, error, size);
}
bool np_program_read_file(const char *path, const char *model, np_program *out, char *error, size_t size) {
  FILE *f = path ? fopen(path, "rb") : NULL;
  if (!f) { fail(error, size, "cannot open %s", path ? path : "(null)"); return false; }
  char *buf = malloc(1 << 20);
  if (!buf) { fclose(f); fail(error, size, "out of memory"); return false; }
  size_t n = fread(buf, 1, (1 << 20) - 1, f);
  bool big = !feof(f);
  fclose(f);
  char *decoded = big ? NULL : np_listing_decode(buf, n, error, size);
  bool ok = decoded && (model ? np_program_read_listing(decoded, model, false, out, error, size) :
                                np_program_parse(decoded, out, error, size));
  free(decoded);
  if (big) fail(error, size, "%s is larger than 1 MiB", path);
  free(buf);
  return ok;
}

bool np_program_parse_file(const char *path, np_program *out, char *error, size_t size) {
  return np_program_read_file(path, NULL, out, error, size);
}

/* ---- Keys -------------------------------------------------------------- */
typedef struct {
  np_app *a;
  const np_prog_profile *pf;
  const np_keymap_layout *map;
  unsigned hold, gap;
  unsigned keys;
  unsigned long long start;
  bool broken;
} loader;

static unsigned entry_keys(np_app *a, int code, int keys[2]) {
  if (np_lp_present(a->sim))
    return np_lp_model_keys(a->sim, code, keys);
  keys[0] = code;
  return 1;
}

static bool button(np_app *a, int code) {
  for (unsigned i = 0; i < KML_MAX_BUTTON; i++)
    if (a->kml->button[i] && a->kml->button[i]->user_keycode == code) return true;
  return false;
}
static bool entry_button(np_app *a, int code) {
  int keys[2];
  unsigned count = entry_keys(a, code, keys);
  return count && button(a, keys[0]) && (count == 1 || button(a, keys[1]));
}

static int legend_key(const np_keymap_layout *map, const char *legend) {
  if (!map) return NP_NO_KEY;
  for (unsigned i = 0; i < map->count; i++)
    if (!strcmp(map->keys[i].legend, legend)) return map->keys[i].code;
  return NP_NO_KEY;
}
static int digit_key(loader *l, int d) {
  char s[2] = {(char)('0' + d), 0};
  return legend_key(l->map, s);
}
static int point_key(loader *l) {
  int k = legend_key(l->map, ".");
  return k == NP_NO_KEY ? legend_key(l->map, "•") : k;
}
/* Step coverage (tools/step_coverage.c): while a sampler is set, advance() runs in short slices and calls it after each. */
static np_loader_sampler_fn sampler_fn;
static void *sampler_ctx;
static unsigned sampler_slice;
static np_loader_key_observer_fn key_observer;
static void *key_observer_ctx;
void np_loader_set_key_observer(np_loader_key_observer_fn fn, void *ctx) {
  key_observer = fn;
  key_observer_ctx = ctx;
}
void np_loader_set_sampler(np_loader_sampler_fn fn, void *ctx, unsigned slice) {
  sampler_fn = fn; sampler_ctx = ctx; sampler_slice = slice ? slice : 4;
}
static bool advance(loader *l, unsigned cycles) {
  if (sampler_fn) {
    while (cycles) {
      unsigned c = cycles < sampler_slice ? cycles : sampler_slice;
      sim_advance(l->a->sim, c);
      sampler_fn(l->a, sampler_ctx);
      cycles -= c;
      if (!sim_running(l->a->sim)) break;
    }
  } else
    sim_advance(l->a->sim, cycles);
  if (!sim_running(l->a->sim)) { l->broken = true; return false; }
  return true;
}
static unsigned cycles_per_second(np_app *a);

static bool press(loader *l, int code) {
  if (l->broken || code == NP_NO_KEY || !entry_button(l->a, code)) {
    l->broken = true;
    return false;
  }
  if (key_observer) key_observer(code, key_observer_ctx);
  sim_t *sim = l->a->sim;
  int keys[2];
  unsigned count = entry_keys(l->a, code, keys);
  unsigned hold = l->hold;
  if (np_lp_running(sim) > 11 && code >= 11 && code <= 15)
    hold = cycles_per_second(l->a) * 3 / 2;
  sim_key(sim, keys[0], true);
  bool ok = true;
  if (count == 2) {
    ok = advance(l, hold);
    sim_key(sim, keys[1], true);
  }
  ok = ok && advance(l, hold);
  if (count == 2) {
    sim_key(sim, keys[1], false);
    ok = ok && advance(l, hold);
  }
  sim_key(sim, keys[0], false);
  l->keys++;
  return ok && advance(l, l->gap);
}
/* Press a profile sequence: codes, "0".."9" digits and "." */
static bool sequence(loader *l, const char *seq) {
  for (const char *p = seq; p && *p;) {
    while (*p == ' ') p++;
    if (!*p) break;
    char t[8]; size_t n = strcspn(p, " ");
    if (n >= sizeof t) return false;
    memcpy(t, p, n); t[n] = 0; p += n;
    int code = !strcmp(t, ".") ? point_key(l) : (n == 1 && isdigit((unsigned char)t[0])) ? digit_key(l, t[0] - '0') : atoi(t);
    if (!press(l, code)) return false;
  }
  return true;
}

static bool clear_95c(loader *l, unsigned slots) {
  /* CLEAR compacts program memory one step at a time. A full 200-step
     program took about 104,000 cycles before the keyboard was ready. */
  const unsigned clear_gap = 160000;
  for (int key = 31; key <= 34; key++) {
    if (slots && !(slots & (1u << (key - 31))))
      continue;
    if (!press(l, 62) || !press(l, key)) return false;  /* g CLEAR A–D */
    if (l->gap < clear_gap && !advance(l, clear_gap - l->gap)) return false;
  }
  return true;
}

static unsigned cycles_per_second(np_app *a) {
  calcdef_t *c = sim_get_calcdef(a->sim);
  return (unsigned)(calcdef_get_clock_frequency(c) /
                    get_arch_info(calcdef_get_arch(c))->word_length);
}

/* ---- Program display --------------------------------------------------- */
typedef struct { int step; int count; char code[NP_PROG_MAX_CODES + 2][4]; bool user; char program; } shown_step;

/* "05  23 51 01", "001-42,21,11", "03- 14 3", "00", and the HP-95C's
   "A-000   1b1  A" (the program's letter before the step number; the
   marker line's codes are the marker's own). False in RUN mode. */
static bool parse_shown_as(const char *text, shown_step *s, bool dot, bool letter, bool dot_separators) {
  memset(s, 0, sizeof *s);
  const char *p = text;
  size_t lead = 0;
  while (*p == ' ') p++, lead++;
  if (letter) {
    /* The 95C shows the program letter and a hyphen before the step number;
       requiring it keeps a RUN-mode number out ("0.00" never parses). */
    if (!*p || !strchr("ABCDabcd", *p) || p[1] != '-') return false;
    s->program = (char)toupper((unsigned char)*p);
    p += 2;
  }
  size_t n = 0;
  while (isdigit((unsigned char)p[n])) n++;
  if (n < 2 || n > 4) return false;
  char num[5]; memcpy(num, p, n); num[n] = 0; s->step = atoi(num);
  p += n;
  if (dot) {
    /* HP-55: the step number is right of centre and followed by a point;
       a RUN-mode "12." starts at the left. */
    if (lead < 4 || *p != '.') return false;
    p++;
  } else {
    /* The 15C shows a raised u instead of the hyphen for a USER-mode step. */
    if (*p == 'u') { s->user = true; p++; }
    else if (*p && *p != '-' && *p != ' ') return false;
    else if (*p == '-') p++;
  }
  while (*p) {
    while (*p == ' ' || *p == ',' ||
           (dot_separators && *p == '.' &&
            (p[1] == ' ' || (isdigit((unsigned char)p[1]) && isdigit((unsigned char)p[2])))))
      p++;
    if (!*p) break;
    size_t k = strcspn(p, " ,");
    /* The 97 shows "16-55" (f, then a lower-keypad code) without a space:
       a '-' after the first character starts the next code. */
    const char *minus = k > 1 ? memchr(p + 1, '-', k - 1) : NULL;
    if (minus) k = (size_t)(minus - p);
    /* The 34C lights the point on the code before a ".n" operand:
       STO .0 shows "23.0", which is the codes 23 and .0. */
    const char *dot = memchr(p, '.', k);
    if (dot && dot > p) k = (size_t)(dot - p);
    if (k > 3 || s->count >= NP_PROG_MAX_CODES + 2) return false;
    memcpy(s->code[s->count], p, k); s->code[s->count][k] = 0;
    for (size_t i = 0; i < k; i++)
      if (!isxdigit((unsigned char)p[i]) && p[i] != '.' && !(i == 0 && p[i] == '-' && k == 3)) return false;
    s->count++; p += k;
  }
  return true;
}
static bool parse_shown(loader *l, const char *text, shown_step *s) {
  const np_prog_profile *profile = l->pf;
  /* The Woodstock LEDs use periods for the 34C's comma separators. A
     period before one unpadded digit still denotes a dotted register. */
  bool dot_separators = profile && !strcmp(profile->models, "34c") && np_lp_present(l->a->sim);
  return parse_shown_as(text, s, profile && profile->dot_step, profile && profile->letter_steps,
                        dot_separators);
}
/* Codes compare by value: "03" == "3", ".1" == ".1", "A" == "A". */
static void norm(const char *t, char out[4]) {
  if (t[0] != '.' && isdigit((unsigned char)t[0]) && strlen(t) <= 2)
    snprintf(out, 4, "%d", atoi(t));
  else
    snprintf(out, 4, "%s", t);
  /* Hex digits in direct and dotted registers compare in either case. */
  if (out[0] && !out[1]) out[0] = (char)toupper((unsigned char)out[0]);
  if (out[0] == '.' && out[1] && !out[2])
    out[1] = (char)toupper((unsigned char)out[1]);
}
static bool same_codes(const np_prog_step *st, const shown_step *sh) {
  if (st->count != sh->count || st->user != sh->user) return false;
  for (int i = 0; i < st->count; i++) {
    char a[4], b[4];
    norm(st->code[i], a); norm(sh->code[i], b);
    if (strcmp(a, b)) return false;
  }
  return true;
}
static void shown_text(const shown_step *sh, char *out, size_t size) {
  int w = sh->program ? snprintf(out, size, "%c-%03d ", sh->program, sh->step)
                      : snprintf(out, size, "%02d ", sh->step);
  for (int i = 0; i < sh->count && w > 0 && (size_t)w < size; i++)
    w += snprintf(out + w, size - (size_t)w, " %s", sh->code[i]);
  if (sh->user && w > 0 && (size_t)w < size) snprintf(out + w, size - (size_t)w, " u");
}
/* The key sequence that toggles USER mode, on the models whose listings may
   carry USER-mode steps (HP-15C: f USER on the RCL key; it records no step). */
static const char *user_toggle(const char *model) {
  return word_in("15c 15c-192", model) ? "42 45" : NULL;
}
/* Read the program display, giving slow firmware (the 16C after ENTER) up
   to one emulated second to show it. */
static bool settle_shown(loader *l, shown_step *sh) {
  unsigned second = cycles_per_second(l->a);
  for (int i = 0; i < 50; i++) {
    if (parse_shown(l, np_display_text(l->a), sh)) return true;
    if (!advance(l, second / 50)) return false;
  }
  return false;
}
static bool in_prgm(loader *l) {
  shown_step s;
  return parse_shown(l, np_display_text(l->a), &s);
}

/* Switched off (blank display) or showing an error: press ON, then clear. */
static bool blank(np_app *a) {
  const char *t = np_display_text(a);
  return strspn(t, " ") == strlen(t);
}
static void ready(loader *l) {
  sim_t *sim = l->a->sim;
  if (np_lp_present(sim)) {
    if (!np_lp_powered(sim)) {
      sim_set_switch(sim, 0, 1);
      advance(l, l->gap);
    } else if (np_lp_asleep(sim)) {
      /* The divide key is wired to wake the sleeping board. */
      sim_key(sim, 71, true);
      advance(l, l->hold);
      sim_key(sim, 71, false);
      advance(l, l->gap);
    }
    /* The firmware ignores normal program entry during its startup banner. */
    unsigned tick = cycles_per_second(l->a) / 20;
    for (int i = 0; i < 80 && !l->broken; i++) {
      if (!blank(l->a) && !strstr(np_display_text(l->a), "HP-")) break;
      advance(l, tick);
    }
  } else if (blank(l->a)) {
    int on = legend_key(l->map, "ON");
    if (on != NP_NO_KEY) press(l, on);
    /* Power-on can take longer than one gap (the 15C checks its memory). */
    unsigned second = cycles_per_second(l->a);
    for (int i = 0; i < 20 && blank(l->a) && !l->broken; i++) advance(l, second / 20);
  }
  /* An error display: "Error" (or the 95C's "SEE n", whose seven-segment
     rendering reads "5EE" - a fresh 95C powers up showing SEE 1). */
  const char *error_display = np_display_text(l->a);
  if (strstr(error_display, "Error") || (l->pf && l->pf->letter_steps && strstr(error_display, "5EE"))) {
    int k = legend_key(l->map, "←");
    if (k == NP_NO_KEY) k = legend_key(l->map, "BSP");
    if (k == NP_NO_KEY) k = legend_key(l->map, "CLx");
    if (k != NP_NO_KEY) press(l, k);
  }
}

/* ---- Modes ------------------------------------------------------------- */
static bool set_mode(loader *l, bool prgm) {
  const np_prog_profile *pf = l->pf;
  if (pf->prgm_switch >= 0) {
    sim_t *sim = l->a->sim;
    if (np_lp_present(sim)) {
      if (np_lp_program_mode(sim) != prgm && np_lp_run_slide_right(sim) == !prgm) {
        np_lp_run_slide(sim, prgm);
        if (!advance(l, l->gap * 4)) return false;
      }
      np_lp_run_slide(sim, !prgm);
      l->a->dirty = true;
      return advance(l, l->gap * 4) && np_lp_program_mode(sim) == prgm;
    }
    np_mode_switch at = {pf->prgm_switch, pf->prgm_pos, pf->run_pos};
    np_mode_switch_find(l->a, &at);
    sim_set_switch(l->a->sim, (uint8_t)at.number, (uint8_t)(prgm ? at.prgm : at.run));
    l->a->dirty = true;
    return advance(l, l->gap * 4) && in_prgm(l) == prgm;
  }
  if (in_prgm(l) == prgm) return true;
  return sequence(l, pf->pr_key) && advance(l, l->gap) && in_prgm(l) == prgm;
}

/* ---- Keying one listing step ------------------------------------------- */
static bool step_keys(loader *l, const np_prog_step *st, int *keys, int *count) {
  *count = 0;
  const char *ops = l->pf->digit_ops;
  bool digits = false;
  char prefix[32] = "";
  /* The HP-97 displays flag 4 like flags 0-3, but the shifted flag
     keys only accept 0-3. In PRGM mode GTO . 8 E / GTO . 6 E store the
     flag-4 bytes directly using the ROM's instruction entry path. */
  bool flag4 = !strcmp(l->a->kml->model, "97") && st->count == 3 &&
               !strcmp(st->code[0], "16") &&
               (!strcmp(st->code[1], "21") || !strcmp(st->code[1], "22")) &&
               (!strcmp(st->code[2], "4") || !strcmp(st->code[2], "04"));
  if (flag4) {
    keys[(*count)++] = 22;   /* GTO */
    keys[(*count)++] = point_key(l);
    keys[(*count)++] = digit_key(l, st->code[1][1] == '1' ? 8 : 6);
    keys[(*count)++] = legend_key(l->map, "E");
  }
  for (int i = 0; !flag4 && i < st->count; i++) {
    const char *t = st->code[i];
    if (*count > 12) return false;
    if (digits || t[0] == '.') {
      if (t[0] == '.') {
        keys[(*count)++] = point_key(l);
        t++;
        if (t[0] && !t[1] && isalpha((unsigned char)t[0]) &&
            isxdigit((unsigned char)t[0]) && hex_register_model(l->a->kml->model)) {
          char hex[2] = {(char)toupper((unsigned char)t[0]), 0};
          keys[(*count)++] = legend_key(l->map, hex);
          continue;
        }
      }
      for (; *t; t++) {
        if (!isdigit((unsigned char)*t)) return false;
        keys[(*count)++] = digit_key(l, *t - '0');
      }
      continue;
    }
    if (isalpha((unsigned char)t[0])) {          /* hex digit A-F (16C) */
      char hex[2] = {(char)toupper((unsigned char)t[0]), 0};
      keys[(*count)++] = legend_key(l->map, hex);
      /* HP-95C JUMP: the display group is the target program's letter and the
         label digit ("62 63 b5"): the B key, then the digit. */
      if (t[1] && isdigit((unsigned char)t[1])) {
        if (!l->pf->letter_steps || t[2]) return false;
        keys[(*count)++] = digit_key(l, t[1] - '0');
      }
    } else if (t[0] == '-' && l->pf->dash_code) {
      /* HP-55: "-00" is one GTO step with a two-digit address. */
      if (!isdigit((unsigned char)t[1]) || !isdigit((unsigned char)t[2])) return false;
      keys[(*count)++] = atoi(l->pf->dash_code);
      keys[(*count)++] = digit_key(l, t[1] - '0');
      keys[(*count)++] = digit_key(l, t[2] - '0');
    } else {
      int v = atoi(t);
      keys[(*count)++] = v >= 0 && v < 10 ? digit_key(l, v) : v;
    }
    /* After a GTO-like prefix, the operand is a step number. */
    size_t pl = strlen(prefix);
    snprintf(prefix + pl, sizeof prefix - pl, "%s%d", pl ? " " : "", atoi(t));
    for (const char *o = ops; o && *o;) {
      size_t w = strcspn(o, "|");
      if (w == strlen(prefix) && !strncmp(o, prefix, w)) digits = true;
      o += w; if (*o == '|') o++;
    }
  }
  for (int i = 0; i < *count; i++)
    if (keys[i] == NP_NO_KEY || !entry_button(l->a, keys[i])) return false;
  return true;
}

static void report(np_prog_report *r, int status, const char *fmt, ...) {
  r->status = status;
  va_list ap; va_start(ap, fmt); vsnprintf(r->message, sizeof r->message, fmt, ap); va_end(ap);
}

void np_program_entry_notice(const np_program *p, np_prog_report *r) {
  if (!p->entry_labels[0].step) return;
  size_t used = strlen(r->message);
  const char *prefix = " To start an entry, use its new GTO operand, then R/S.";
  for (size_t i = 0; i < sizeof p->entry_labels / sizeof p->entry_labels[0]; i++) {
    if (!p->entry_labels[i].step) break;
    char original[8];
    if (p->entry_labels[i].source_label[0])
      snprintf(original, sizeof original, "%s", p->entry_labels[i].source_label);
    else
      snprintf(original, sizeof original, "%d", p->entry_labels[i].step);
    int n = snprintf(r->message + used, sizeof r->message - used, "%s %s=%s",
                     prefix, original, p->entry_labels[i].label);
    if (n < 0 || (size_t)n >= sizeof r->message - used) {
      r->message[used] = 0;
      break;
    }
    used += (size_t)n;
    prefix = ",";
  }
}

typedef struct {
  char program;
  int step;
} program_position;

/* HP-95C slots have independent numbering. Within a listing, each slot
   is one contiguous block. Unqualified steps follow the current slot. */
static bool listing_positions(const np_program *p, bool letter_steps,
                              program_position positions[], np_prog_report *r) {
  char program = 0;
  if (letter_steps) {
    program = 'A';
    for (int i = 0; i < p->count; i++) {
      if (p->step[i].program) { program = p->step[i].program; break; }
    }
  }
  unsigned seen = 0;
  int step = 0;
  for (int i = 0; i < p->count; i++) {
    const np_prog_step *st = &p->step[i];
    if (letter_steps) {
      char next = st->program ? st->program : program;
      if (next < 'A' || next > 'D' ||
          (i > 0 && next != program && (seen & (1u << (next - 'A'))))) {
        r->first_bad_step = i;
        report(r, NP_PROG_BAD_CODE, "Listing line %d: each HP-95C program A through D must occupy a single block.", st->line);
        return false;
      }
      if (next != program) step = 0;
      program = next;
      seen |= 1u << (program - 'A');
    }
    step++;
    if (st->number >= 0 && st->number != step) {
      r->first_bad_step = i;
      report(r, NP_PROG_BAD_CODE, "Listing line %d: step number %d, expected %d.", st->line, st->number, step);
      return false;
    }
    positions[i] = (program_position){program, step};
  }
  return true;
}

static bool select_program_position(loader *l, char program) {
  if (!l->pf->letter_steps) return sequence(l, l->pf->top);
  char top[16];
  snprintf(top, sizeof top, "%s %d", l->pf->top, 31 + program - 'A');
  return sequence(l, top);
}

static bool at_position(const shown_step *shown, program_position position) {
  return shown->step == position.step && shown->program == position.program;
}

static bool leave_at_start(loader *l, char program) {
  if (l->pf->letter_steps) {
    /* In RUN, GTO A–D selects a slot at its start without running it. */
    return set_mode(l, false) && press(l, 63) && press(l, 31 + program - 'A');
  }
  if (l->pf->top_in_run)
    return set_mode(l, false) && select_program_position(l, program);

  /* The verification pass ends in PRGM at the last verified step. */
  shown_step shown;
  bool reset = select_program_position(l, program) &&
               settle_shown(l, &shown) && at_position(&shown, (program_position){program, 0});
  return set_mode(l, false) && reset;
}

static bool verify_step(loader *l, const np_prog_step *step, program_position position,
                        shown_step *shown) {
  if (!np_lp_present(l->a->sim))
    return settle_shown(l, shown) && at_position(shown, position) && same_codes(step, shown);
  /* The PIC scans the digits one at a time. Reading in the middle of a
     refresh can yield a valid step number with only some of its keycodes. */
  unsigned tick = cycles_per_second(l->a) / 250;
  for (int i = 0; i < 50; i++) {
    if (parse_shown(l, np_display_text(l->a), shown) &&
        at_position(shown, position) && same_codes(step, shown))
      return true;
    if (!advance(l, tick)) return false;
  }
  return false;
}

/* Key-in cannot change the installed hardware. Keep RAM, chip registers and
   switches in memory so a failed book load can restore the same simulator,
   including on frontends without a writable working directory. */
typedef struct {
  chip_t *chip;    /* NULL for RAM */
  int reg, index;
  uint64_t value;
} saved_word;

typedef struct {
  uint8_t switches[KML_MAX_SWITCH];
  size_t count;
  saved_word words[];
} keyin_snapshot;

static keyin_snapshot *save_keyin(sim_t *sim) {
  unsigned ram_end = sim_get_max_ram_addr(sim);
  size_t capacity = ram_end;
  for (chip_t *chip = sim_get_next_chip(sim, NULL); chip; chip = sim_get_next_chip(sim, chip))
    for (int reg = 0; reg < sim_get_reg_count(sim, chip); reg++)
      capacity += sim_get_register_info(sim, chip, reg)->array_element_count;
  keyin_snapshot *saved = malloc(sizeof *saved + capacity * sizeof *saved->words);
  if (!saved) return NULL;
  saved->count = 0;
  for (unsigned i = 0; i < KML_MAX_SWITCH; i++)
    if (!sim_get_switch(sim, i, &saved->switches[i])) saved->switches[i] = UINT8_MAX;
  sim_event(sim, NULL, event_save_starting, 0, 0, NULL);
  bool ok = true;
  for (chip_t *chip = sim_get_next_chip(sim, NULL); chip && ok; chip = sim_get_next_chip(sim, chip)) {
    /* Register zero identifies the address of a multiple-instance chip. */
    int first = sim_get_chip_info(sim, chip)->multiple ? 1 : 0;
    for (int reg = first; reg < sim_get_reg_count(sim, chip) && ok; reg++) {
      const reg_info_t *info = sim_get_register_info(sim, chip, reg);
      for (int i = 0; i < info->array_element_count && ok; i++) {
        saved_word *w = &saved->words[saved->count++];
        *w = (saved_word){.chip = chip, .reg = reg, .index = i};
        ok = sim_read_register(sim, chip, reg, i, &w->value);
      }
    }
  }
  for (unsigned i = 0; ok && i < ram_end; i++) {
    uint64_t value;
    if (sim_read_ram(sim, i, &value))
      saved->words[saved->count++] = (saved_word){.index = i, .value = value};
  }
  sim_event(sim, NULL, event_save_completed, 0, 0, NULL);
  if (ok) return saved;
  free(saved);
  return NULL;
}

static bool restore_keyin(sim_t *sim, keyin_snapshot *saved) {
  bool ok = true;
  sim_event(sim, NULL, event_restore_starting, 0, 0, NULL);
  for (unsigned i = 0; i < KML_MAX_SWITCH; i++)
    if (saved->switches[i] != UINT8_MAX) ok &= sim_set_switch(sim, i, saved->switches[i]);
  for (size_t i = 0; i < saved->count; i++) {
    saved_word *w = &saved->words[i];
    if (w->chip) ok &= sim_write_register(sim, w->chip, w->reg, w->index, &w->value);
    else ok &= sim_write_ram(sim, w->index, &w->value);
  }
  sim_event(sim, NULL, event_restore_completed, 0, 0, NULL);
  return ok;
}

int np_program_15c_bytes(const np_program *program) {
  int bytes = program->count;
  for (int i = 0; i < program->count; i++) {
    const np_prog_step *step = &program->step[i];
    if (step->count < 2) continue;
    int first = atoi(step->code[0]);
    int second = atoi(step->code[1]);
    bool dotted = step->code[step->count - 1][0] == '.';
    if (step->count == 2) {
      bool dotted_branch = (first == 22 || first == 32) && dotted;
      bool user_matrix = (first == 44 || first == 45) && step->user &&
                         second >= 11 && second <= 15;
      bytes += dotted_branch || user_matrix;
    } else if (step->count == 3) {
      int operand = atoi(step->code[2]);
      /* These key families use a prefix byte for operations without a
         compact opcode. The display still shows one program line. */
      if (first == 42)
        bytes += (second >= 4 && second <= 6 &&
                  (dotted || (operand >= 2 && operand <= 15))) ||
                 (second >= 7 && second <= 10) || second == 16 || second == 20 ||
                 (second == 21 && dotted);
      else if (first == 43)
        bytes += second >= 4 && second <= 6;
      else if (first == 44 || first == 45)
        bytes += second == 10 || second == 20 || second == 30 || second == 40 ||
                 (first == 44 && second == 16) || (second == 43 && operand == 24);
    }
  }
  return bytes;
}

int np_program_load(np_app *a, const np_program *p, const np_prog_options *o,
                    np_prog_report *r) {
  static np_prog_report scratch;
  if (!r) r = &scratch;
  memset(r, 0, sizeof *r);
  r->first_bad_step = -1;
  if (!a || !a->sim || !a->kml || !p) { report(r, NP_PROG_UNSUPPORTED, "No calculator is loaded."); return r->status; }
  const char *model = np_active_model(a);
  if (np_lp_hp55_without_ram(a->sim)) {
    report(r, NP_PROG_UNSUPPORTED, "This HP-55E firmware has no program memory.");
    return r->status;
  }
  if (!strcmp(model, "65")) {
    if (o && !o->clear) {
      report(r, NP_PROG_UNSUPPORTED, "An HP-65 listing replaces program memory.");
      return r->status;
    }
    int status = np_hp65_load_program(a, p, r);
    if (status == NP_PROG_OK && p->warning[0]) {
      size_t used = strlen(r->message);
      snprintf(r->message + used, sizeof r->message - used, " Warning: %s", p->warning);
    }
    return status;
  }
  const np_prog_profile *pf = profile_for(model);
  if (!pf) { report(r, NP_PROG_UNSUPPORTED, "Program listings are not supported on this model (%s).", model); return r->status; }
  /* A 15C or 16C face running Max or Extended takes that firmware's listing
     (15c-192, 16c-extended): the firmware, not the face, sets the memory. */
  const char *running = np_firmware_listing_model(a);
  if (!np_program_model_accepts(model, p->model) &&
      !np_program_model_accepts(running, p->model)) {
    report(r, NP_PROG_MODEL_MISMATCH, "The listing is for model %s, but the calculator is %s.", p->model, model);
    return r->status;
  }
  if (pf->max_steps && p->count > pf->max_steps) {
    report(r, NP_PROG_TOO_LONG, "The listing has %d steps; this model holds %d.", p->count, pf->max_steps);
    return r->status;
  }
  if (!sim_running(a->sim)) { report(r, NP_PROG_NOT_RUNNING, "Resume the calculator before loading a program."); return r->status; }
  if (!strcmp(model, "15c") && (!o || o->clear)) {
    uint64_t partition;
    /* The low byte is the end of the last matrix, or of the data registers
       when none are allocated. CLEAR PRGM retains that partition. */
    if (sim_read_ram(a->sim, 0x15, &partition) && (partition >> 48)) {
      unsigned end = partition & 255;
      int available = end ? (256 - (int)end) * 7 : 0;
      int needed = np_program_15c_bytes(p);
      if (needed > available) {
        report(r, NP_PROG_TOO_LONG, "The listing needs %d program bytes. The target has %d available.",
               needed, available);
        return r->status;
      }
    }
  }
  loader l = {a, pf, np_keymap_find(model), 0, 0, 0, sim_get_cycle_count(a->sim), false};
  unsigned per_second = cycles_per_second(a);
  /* Measured pacing with a 3x margin over the full-memory minimum
     (tests/program_loader.c --calibrate); else a safe 50 ms hold and 200 ms gap. */
  l.hold = o && o->hold ? o->hold : pf->hold ? pf->hold : per_second / 20;
  l.gap = o && o->gap ? o->gap : pf->gap ? pf->gap : per_second / 5;
  /* Panamatik scans and debounces its keyboard on the PIC, independently of
     the original CPU's keyboard timing. */
  if (np_lp_present(a->sim)) {
    if (!o || !o->hold) l.hold = per_second / 5;
    if (!o || !o->gap) l.gap = per_second / 2;
  }
  bool clear = !o || o->clear;
  /* The HP-55 has no CLEAR PRGM. Restore unused steps to the power-on
     instruction, GTO 00, without cycling power or touching data registers. */
  const np_prog_step filler = {.count = 1, .code = {"-00"}};
  int stored_steps = clear && pf->dot_step ? pf->max_steps : p->count;

  /* Translate every step before touching the calculator. */
  int keys[NP_PROG_MAX_STEPS][16];
  int counts[NP_PROG_MAX_STEPS];
  for (int i = 0; i < p->count; i++)
    if (!step_keys(&l, &p->step[i], keys[i], &counts[i])) {
      r->first_bad_step = i;
      report(r, NP_PROG_BAD_CODE, "Listing line %d: keycodes %s%s%s%s are not keys on the %s.",
             p->step[i].line, p->step[i].code[0], p->step[i].count > 1 ? " " : "",
             p->step[i].count > 1 ? p->step[i].code[1] : "", p->step[i].count > 2 ? " ..." : "",
             model);
      return r->status;
    }
  const char *toggle = user_toggle(model);
  for (int i = 0; i < p->count; i++)
    if (p->step[i].user && !toggle) {
      r->first_bad_step = i;
      report(r, NP_PROG_BAD_CODE, "Listing line %d: a USER-mode step (\"u\") is only possible on the HP-15C.", p->step[i].line);
      return r->status;
    }
  program_position positions[NP_PROG_MAX_STEPS] = {{0}};
  if (!listing_positions(p, pf->letter_steps, positions, r)) return r->status;
  for (int i = p->count; i < stored_steps; i++) {
    positions[i].step = i + 1;
    if (!step_keys(&l, &filler, keys[i], &counts[i])) {
      report(r, NP_PROG_BAD_CODE, "Cannot enter GTO 00 to clear unused program steps.");
      return r->status;
    }
  }
  char first_program = p->count ? positions[0].program : (o ? o->replace_slot : 0);
  unsigned slots = 0;
  if (pf->letter_steps && o && o->replace_slot) {
    if (o->replace_slot < 'A' || o->replace_slot > 'D') {
      report(r, NP_PROG_BAD_CODE, "Select a program slot A through D.");
      return r->status;
    }
    unsigned selected = 1u << (o->replace_slot - 'A');
    for (int i = 0; i < p->count; i++)
      slots |= 1u << (positions[i].program - 'A');
    if (!slots || o->clear_empty_slot)
      slots |= selected;
    if (!(slots & selected)) {
      report(r, NP_PROG_BAD_CODE, "Select a slot named in the listing.");
      return r->status;
    }
  }

  const bool check_registers = p->translated && np_program_has_shared_registers(p->model);
  const bool initialize_flags = p->translated &&
      (p->initial_flag_register[0][0] || p->initial_flag_register[1][0] || p->initial_flag_register[2][0]);
  keyin_snapshot *saved = NULL;
  if (check_registers || initialize_flags || (o && o->recover)) {
    if (a->card_busy) {
      report(r, NP_PROG_MODE, "Wait for the card transport to finish before loading a program.");
      return r->status;
    }
    saved = save_keyin(a->sim);
    if (!saved) {
      report(r, NP_PROG_SNAPSHOT, "Could not save calculator memory before loading the program.");
      return r->status;
    }
  }

  /* CLEAR PRGM on the HP-67/97 also resets the angle mode. A listing
     can be the next card in a workflow that has already selected RAD. */
  bool topcat = !strcmp(model, "67") || !strcmp(model, "97");
  chip_t *cpu = topcat ? sim_get_next_chip(a->sim, NULL) : NULL;
  int status_reg = cpu ? sim_find_register(a->sim, cpu, "s") : -1;
  uint64_t original_status;
  bool have_angle = status_reg >= 0 &&
                    sim_read_register(a->sim, cpu, status_reg, 0, &original_status);

  np_release(a);
  /* PRGM mode at step 0, optionally clearing program memory. */
  ready(&l);
  bool ok = set_mode(&l, false) || set_mode(&l, false);
  ready(&l);
  if (ok && pf->top_in_run) ok = select_program_position(&l, first_program);
  ok = ok && set_mode(&l, true);
  if (ok && clear && (pf->clear || pf->letter_steps))
    ok = pf->letter_steps ? clear_95c(&l, slots) : sequence(&l, pf->clear);
  if (ok && !pf->top_in_run) ok = select_program_position(&l, first_program);
  shown_step sh = {0};
  if (!ok || !parse_shown(&l, np_display_text(a), &sh) ||
      !at_position(&sh, (program_position){first_program, 0})) {
    set_mode(&l, false);
    report(r, NP_PROG_MODE, "Could not reach program step 0 in PRGM mode (display \"%s\").", np_display_text(a));
    r->cycles = sim_get_cycle_count(a->sim) - l.start; r->keys = l.keys;
    goto finish;
  }

  /* Key in each step and check the step the calculator shows. USER mode is
     on exactly while USER-mode steps are keyed, then returned to its initial setting. */
  bool initial_user = toggle && (a->display[2] & SEGMENT_ANN);
  bool user_on = initial_user;
  int bad_step = -1;
  for (int i = 0; i < stored_steps; i++) {
    const np_prog_step *step = i < p->count ? &p->step[i] : &filler;
    if (i > 0 && positions[i].program != positions[i - 1].program &&
        (!select_program_position(&l, positions[i].program) ||
         !parse_shown(&l, np_display_text(a), &sh) ||
         !at_position(&sh, (program_position){positions[i].program, 0}))) {
      bad_step = i;
      break;
    }
    if (step->user != user_on) { sequence(&l, toggle); user_on = !user_on; }
    for (int k = 0; k < counts[i] && !l.broken; k++) press(&l, keys[i][k]);
    if (l.broken) break;
    if (i < p->count) r->steps_loaded = i + 1;
    if (!verify_step(&l, step, positions[i], &sh)) {
      bad_step = i;
      break;
    }
  }

  if (user_on != initial_user && !l.broken) sequence(&l, toggle);
  /* Read the whole program back from the top. */
  size_t used = 0;
  if (!l.broken && bad_step < 0) {
    if (pf->top_in_run)
      ok = set_mode(&l, false) && select_program_position(&l, first_program) && set_mode(&l, true);
    else
      ok = select_program_position(&l, first_program);
    if (!ok) bad_step = 0;
    for (int i = 0; ok && i < stored_steps; i++) {
      bad_step = i;
      const np_prog_step *step = i < p->count ? &p->step[i] : &filler;
      if (i > 0 && positions[i].program != positions[i - 1].program &&
          !select_program_position(&l, positions[i].program)) { ok = false; break; }
      if (!sequence(&l, pf->sst)) { ok = false; break; }
      bool readable = np_lp_present(a->sim) ? verify_step(&l, step, positions[i], &sh)
                                           : settle_shown(&l, &sh);
      if (!readable) { ok = false; break; }
      if (i < p->count) {
        char line[64]; shown_text(&sh, line, sizeof line);
        int w = snprintf(r->readback + used, sizeof r->readback - used, "%s\n", line);
        if (w > 0 && used + (size_t)w < sizeof r->readback) used += (size_t)w;
      }
      if (!at_position(&sh, positions[i]) || !same_codes(step, &sh)) break;
      if (i < p->count) r->steps_verified = i + 1;
      bad_step = -1;
    }
  }
  /* Leave RUN mode at the top of program memory. */
  bool positioned = !l.broken && leave_at_start(&l, first_program);
  r->keys = l.keys;
  r->cycles = sim_get_cycle_count(a->sim) - l.start;
  a->dirty = true;
  if (l.broken) {
    report(r, NP_PROG_NOT_RUNNING, "The calculator stopped (paused or at a breakpoint) after %d steps.", r->steps_loaded);
  } else if (bad_step >= p->count) {
    if (stored_steps > p->count)
      report(r, NP_PROG_MISMATCH, "Could not verify GTO 00 at unused program step %d.", bad_step + 1);
    else
      report(r, NP_PROG_MODE, "Could not return to the start to verify program memory.");
  } else if (bad_step >= 0) {
    r->first_bad_step = bad_step;
    const np_prog_step *st = &p->step[bad_step];
    char shown[64]; shown_text(&sh, shown, sizeof shown);
    report(r, NP_PROG_MISMATCH, "Step %d (listing line %d) did not load correctly: the calculator shows \"%s\".",
           r->first_bad_step + 1, st->line, shown);
  } else if (!positioned) {
    report(r, NP_PROG_MODE, "The listing was verified, but the calculator could not return to its start.");
  } else {
    if (check_registers && !np_program_check_registers(a, p, r)) goto finish;
    if (initialize_flags)
      for (unsigned flag = 0; flag < 3; flag++) {
        if (!p->initial_flag_register[flag][0]) continue;
        char label[5], reason[128];
        snprintf(label, sizeof label, "R%.3s", p->initial_flag_register[flag]);
        if (!np_register_set(a, 'R', label, p->source_flags & (1u << flag) ? "1" : "0",
                             reason, sizeof reason)) {
          report(r, NP_PROG_BAD_CODE, "Could not set the initial flag %u in %s. %s", flag, label, reason);
          goto finish;
        }
      }
    report(r, NP_PROG_OK, "Loaded and verified %d steps (%u keys).", p->count, l.keys);
  }
finish:
  if (r->status == NP_PROG_OK) np_program_entry_notice(p, r);
  if (r->status == NP_PROG_OK && r->register_warning[0]) {
    size_t used = strlen(r->message);
    snprintf(r->message + used, sizeof r->message - used, " Warning: %s", r->register_warning);
  }
  if (r->status == NP_PROG_OK && p->warning[0]) {
    size_t used = strlen(r->message);
    snprintf(r->message + used, sizeof r->message - used, " Warning: %s", p->warning);
  }
  if (have_angle && r->status == NP_PROG_OK) {
    const uint64_t angle_mask = (UINT64_C(1) << 14) | 1;
    uint64_t status;
    if (sim_read_register(a->sim, cpu, status_reg, 0, &status) &&
        ((status ^ original_status) & angle_mask)) {
      status = (status & ~angle_mask) | (original_status & angle_mask);
      sim_write_register(a->sim, cpu, status_reg, 0, &status);
    }
  }
  if (saved && r->status != NP_PROG_OK) {
    size_t used = strlen(r->message);
    bool restored = restore_keyin(a->sim, saved);
    snprintf(r->message + used, sizeof r->message - used, "%s",
             restored ? " The previous program was restored." : " Could not fully restore calculator memory.");
    a->dirty = true;
  }
  free(saved);
  return r->status;
}

/* Read the first `steps` program steps back through the program display,
   whatever put them into program memory (a keyed-in listing, a restored
   state, or registers written directly), as "nn  codes" lines in the
   loader's notation. Leaves RUN mode at the top of program memory. Returns
   the number of steps read (fewer than asked when the program display shows
   no further step), or -1 if the calculator could not be put in PRGM mode at
   step 0 or paused/stopped while reading. steps = 0 only powers it on. */
static int readback(np_app *a, char slot, int steps, unsigned offset, char *out, size_t size) {
  if (!a || !a->sim || !a->kml || !out || !size) return -1;
  out[0] = 0;
  const np_prog_profile *pf = profile_for(np_active_model(a));
  if (!pf || np_lp_hp55_without_ram(a->sim) || !sim_running(a->sim)) return -1;
  np_release(a);
  loader l = {a, pf, np_keymap_find(np_active_model(a)), 0, 0, 0, sim_get_cycle_count(a->sim), false};
  unsigned per_second = cycles_per_second(a);
  l.hold = pf->hold ? pf->hold : per_second / 20;
  l.gap = pf->gap ? pf->gap : per_second / 5;
  if (np_lp_present(a->sim)) {
    /* A listing read only uses navigation keys. Allow time for the board's
       scan and debounce, then several complete LED refreshes. */
    l.hold = per_second / 25;
    l.gap = per_second * 3 / 40;
  }
  ready(&l);
  if (steps <= 0) { a->dirty = true; return l.broken ? -1 : 0; }
  bool ok = set_mode(&l, false) || set_mode(&l, false);
  ready(&l);
  if (ok && pf->top_in_run) ok = select_program_position(&l, slot);
  ok = ok && set_mode(&l, true);
  if (ok && !pf->top_in_run) ok = select_program_position(&l, slot);
  shown_step sh;
  /* As np_program_load: the program display must show step 0 at the top. */
  char program = pf->letter_steps ? slot : 0;
  ok = ok && parse_shown(&l, np_display_text(a), &sh) &&
       at_position(&sh, (program_position){program, 0});
  int n = 0;
  size_t used = 0;
  for (; ok && n < steps; n++) {
    if (!sequence(&l, pf->sst) || !settle_shown(&l, &sh) ||
        !at_position(&sh, (program_position){program, n + 1})) break;
    char line[64];
    sh.step += offset;
    shown_text(&sh, line, sizeof line);
    int w = snprintf(out + used, size - used, "%s\n", line);
    if (w < 0 || used + (size_t)w >= size) break;
    used += (size_t)w;
  }
  if (!l.broken) {
    set_mode(&l, false);
    if (pf->top_in_run) select_program_position(&l, slot);
  }
  a->dirty = true;
  /* A pause or breakpoint is a failure, even after a partial read. */
  return ok && !l.broken ? n : -1;
}

int np_program_readback(np_app *a, int steps, char *out, size_t size) {
  return readback(a, 'A', steps, 0, out, size);
}

static void readback_display(void *ref, int count, segment_bitmap_t *segments) {
  np_app *a = ref;
  memset(a->display, 0, sizeof a->display);
  for (int i = 0; i < count && i < 15; i++)
    a->display[i] = segments[i];
}

/* Run the ROM's program-display routines in an independent, already
 * booted simulator. Installing the snapshot after boot preserves memory
 * even on models that clear it on power-up. */
static bool readback_open(np_app *a, np_app *view) {
  *view = (np_app) {.kml = a->kml, .pressed = NP_NO_KEY, .slide = {.sw = -1}};
  view->sim = sim_init(a->ncd, readback_display, view);
  if (!view->sim) return false;
  if (np_lp_present(a->sim)) {
    /* Woodstock's host-side RAM is idle on this board. The program lives in
       the PIC's ACT workspace and can also be backed by the board flash. */
    if (np_lp_copy_for_readback(view->sim, a->sim)) {
      np_lp_display(view->sim, view->display);
      sim_start(view->sim);
      return true;
    }
    sim_quit(view->sim);
    return false;
  }
  sim_reset(view->sim);
  for (int i = 0; i < KML_MAX_SWITCH; i++)
    if (view->kml->kswitch[i])
      sim_set_switch(view->sim, i, view->kml->kswitch[i]->default_position);
  np_power_switch_sync(view->sim);
  sim_start(view->sim);
  char unused[2];
  if (readback(view,'A',0,0,unused,sizeof unused) == 0) return true;
  sim_quit(view->sim);
  return false;
}

/* The 15.2 display wraps after 999 and shows the top-of-program legend
 * at 1000. Present the tail as a short program to the scratch ROM, so
 * even that line is decoded by its own firmware. */
static int readback_max15(np_app *view,unsigned limit,char *out,size_t size) {
  uint64_t end;
  if (!sim_read_ram(view->sim,0x16,&end)) return -1;
  unsigned length=(255-(end&255))*7+((end>>8)&15);
  if (!(end&0xfff) || length<=999) return readback(view,'A',limit,0,out,size);
  uint8_t bytes[256*7];
  if (length>sizeof bytes) return -1;
  for (unsigned at=0;at<length;) {
    uint64_t word;
    if (!sim_read_ram(view->sim,255-at/7,&word)) return -1;
    for (unsigned b=0;b<7 && at<length;b++,at++) bytes[at]=word>>(8*b);
  }
  const unsigned page=650;
  int count=readback(view,'A',page,0,out,size);
  if (count!=(int)page) return count;
  unsigned start=0;
  for (unsigned i=0;i<page && start<length;i++)
    start+=(bytes[start]&15)==15 ? 2 : 1;
  if (start>=length) return count;
  unsigned remaining=length-start;
  for (unsigned at=0;at<remaining;) {
    unsigned reg=255-at/7;
    uint64_t word=0;
    for (unsigned b=0;b<7 && at<remaining;b++,at++) word|=(uint64_t)bytes[start+at]<<(8*b);
    if (!sim_write_ram(view->sim,reg,&word)) return -1;
  }
  uint64_t last=(255-(remaining-1)/7) | (((remaining-1)%7+1)<<8),top=0;
  if (!sim_write_ram(view->sim,0x16,&last) || !sim_write_ram(view->sim,0x17,&top)) return -1;
  size_t used=strlen(out);
  int tail=readback(view,'A',limit-page,page,out+used,size-used);
  return tail<0 ? -1 : count+tail;
}

int np_program_snapshot_readback(np_app *a, unsigned limit, char *out, size_t size) {
  if (!a || !a->sim || !out || !size) return -1;
  out[0] = 0;
  if (!limit) return 0;
  np_app view;
  if (!readback_open(a, &view)) return -1;
  if (np_lp_present(a->sim)) {
    int count = readback(&view, 'A', limit, 0, out, size);
    sim_quit(view.sim);
    return count;
  }
  bool voyager = calcdef_get_arch(sim_get_calcdef(a->sim)) == ARCH_NUT;
  bool copied = true;
  for (addr_t reg=0; reg<sim_get_max_ram_addr(a->sim); reg++) {
    uint64_t value;
    if (sim_read_ram(a->sim, reg, &value))
      copied &= sim_write_ram(view.sim, reg, &value);
  }
  /* On Voyagers, the display bitmap resides in RAM and the keyboard
     mode also depends on CPU registers. Restore them together. */
  if (voyager) {
    chip_t *from = sim_get_next_chip(a->sim, NULL);
    chip_t *to = sim_get_next_chip(view.sim, NULL);
    sim_event(view.sim, NULL, event_restore_starting, 0, 0, NULL);
    for (; from && to; from = sim_get_next_chip(a->sim, from), to = sim_get_next_chip(view.sim, to)) {
      for (int reg = 0; reg < sim_get_reg_count(a->sim, from); reg++) {
        int count = sim_get_register_info(a->sim, from, reg)->array_element_count;
        for (int i = 0; i < count; i++) {
          uint64_t value;
          copied &= sim_read_register(a->sim, from, reg, i, &value) &&
                    sim_write_register(view.sim, to, reg, i, &value);
        }
      }
    }
    sim_event(view.sim, NULL, event_restore_completed, 0, 0, NULL);
  }
  bool max15 = limit > 999 && !strcmp(calcdef_get_model_name(sim_get_calcdef(view.sim)), "15C-192");
  int count = !copied ? -1 : max15 ? readback_max15(&view, limit, out, size) :
    readback(&view, 'A', limit, 0, out, size);
  sim_quit(view.sim);
  return count;
}

char *np_program_debug_readback(np_app *a, unsigned limit) {
  if (!limit) return NULL;
  size_t size = (size_t)limit*64+1;
  char *rows = malloc(size);
  if (rows && np_program_snapshot_readback(a, limit, rows, size) < 0) {
    free(rows);
    return NULL;
  }
  return rows;
}

int np_hp95c_read_program(np_app *a, char slot, char *out, size_t size) {
  if (!out || !size) return -1;
  out[0] = 0;
  if (!a || !a->sim || !a->kml || strcmp(a->kml->model, "95c") ||
      slot < 'A' || slot > 'D') return -1;

  /* Use the live ROM's display routine without switching or advancing the
     live calculator. Boot a separate simulator before copying program RAM
     so its power-on initialization cannot clear the snapshot. */
  np_app view;
  if (!readback_open(a,&view)) return -1;
  bool ok = true;
  /* Packed program steps at 0x13..0x2f and the four slot lengths,
     as defined by the firmware in ncd/95c/95c-prog.asm. GTO . A–D
     recomputes the scratch simulator's position from those lengths. */
  const addr_t lengths[] = {0x31, 0x32, 0x39, 0x3c};
  uint64_t data;
  for (addr_t reg = 0x13; ok && reg <= 0x2f; reg++)
    ok = sim_read_ram(a->sim, reg, &data) && sim_write_ram(view.sim, reg, &data);
  int expected = 0, total = 0;
  const int max = np_program_max_steps("95c");
  for (unsigned i = 0; ok && i < sizeof lengths / sizeof lengths[0]; i++) {
    ok = sim_read_ram(a->sim, lengths[i], &data) &&
         sim_write_ram(view.sim, lengths[i], &data);
    if (!ok) break;
    unsigned ones = data & 0xf, tens = (data >> 4) & 0xf, hundreds = (data >> 8) & 0xf;
    int length = (int)(100 * hundreds + 10 * tens + ones);
    total += length;
    ok = ones <= 9 && tens <= 9 && total <= max;
    if ('A' + (int)i == slot) expected = length;
  }
  int count = ok ? readback(&view, slot, max, 0, out, size) : -1;
  sim_quit(view.sim);
  if (count != expected) {
    out[0] = 0;
    return -1;
  }
  return count;
}

int np_program_max_steps(const char *model) {
  const np_prog_profile *pf = profile_for(model);
  return pf ? pf->max_steps : 0;
}

bool np_program_step_targets(const char *model) {
  const np_prog_profile *pf = profile_for(model);
  return pf && (pf->dash_code || (pf->digit_ops && pf->digit_ops[0]));
}

bool np_program_step_target(const char *model, const char *const *codes,
                            int count, int *first, int *tokens) {
  const np_prog_profile *pf = profile_for(model);
  if (!pf || !codes || count <= 0) return false;
  if (pf->dash_code && count == 1 && codes[0][0] == '-' &&
      strlen(codes[0]) == 3 && strspn(codes[0] + 1, "0123456789") == 2) {
    if (first) *first = 0;
    if (tokens) *tokens = 1;
    return true;
  }
  if (!pf->digit_ops) return false;
  /* The prefix accumulates one normalized token at a time, exactly as
     step_keys builds it while translating; the operand begins with the
     token after the matching prefix. */
  char prefix[32] = "";
  for (int i = 0; i < count; i++) {
    const char *t = codes[i];
    if (!t[0]) return false;
    if (t[0] == '.') return false;             /* a register operand, not a step */
    if (!isdigit((unsigned char)t[0]) && t[0] != '-') return false;
    size_t pl = strlen(prefix);
    int n = snprintf(prefix + pl, sizeof prefix - pl, "%s%d", pl ? " " : "", atoi(t));
    if (n < 0 || (size_t)n >= sizeof prefix - pl) return false;
    for (const char *o = pf->digit_ops; *o;) {
      size_t w = strcspn(o, "|");
      if (w == strlen(prefix) && !strncmp(o, prefix, w)) {
        if (i + 1 >= count) return false;      /* prefix alone: no operand yet */
        if (first) *first = i + 1;
        if (tokens) *tokens = count - i - 1;
        return true;
      }
      o += w;
      if (*o == '|') o++;
    }
  }
  return false;
}

/* ---- Keystroke scripts -------------------------------------------------- */
/* A "=> text" check needs the text unchanged for this many 0.1 s samples. */
#define STEADY_SAMPLES 15
/* A check's display must be steady for this many 0.1 s samples. The HP-67 shows
   PRINTx output in a pause of about 5 s (it has no printer), which a 1.5 s
   window would take for the result; 7 s outlasts it. */
static int steady_samples(np_app *a) {
  return !strcmp(np_active_model(a), "67") ? 70 : STEADY_SAMPLES;
}

/* Printed line `line` of the tape as text (UTF-8), read through the paper
   text decoder (native/paper_text.c), as the paper view draws the built-in
   printers with the printer font (PICK symbols as Unicode, below): each
   7-column step without a character is a space; a cell that does not decode
   is "#"; a line that is not text at all (graphics) is "(graphics)". Runs of
   spaces collapse to one and the ends are trimmed, so a listing typed from a
   book compares by its words. The HP-41's thermal 82143A decodes for these
   checks only: its printouts are the ROM dots on every surface
   (np_paper_font_applies). */
/* PICK printer symbols (HP-97, 19C), which the paper font keeps in lowercase
   slots, as the Unicode a book prints: "ENTER↑", "x⇄y", "√x", "Σ+". */
static const char *pick_symbol(int code) {
  switch (code) {
  case 18: return "⁻¹";  case 20: return "√";  case 23: return "→";
  case 24: return "²";   case 25: return "ˣ";  case 33: return "≠";
  case 35: return "≤";   case 38: return "x̄";  case 39: return "⇄";
  case 40: return "Σ";   case 42: return "!";  case 44: return "÷";
  case 45: return "↑";   case 46: return "↓";  case 47: return "×";
  default: return NULL;
  }
}
static void paper_line_text(const np_app *a, unsigned line, char *out, size_t size) {
  np_paper_cell c[NP_PAPER_TEXT_CELLS];
  int n = np_paper_line_cells(a, line, c, NP_PAPER_TEXT_CELLS);
  bool pick = np_paper_text_kind_of(a) == NP_PAPER_TEXT_PICK;
  size_t k = 0;
  out[0] = 0;
  if (n < 0) { snprintf(out, size, "(graphics)"); return; }
  int at = n ? c[0].column % 7 : 0;
  for (int i = 0; i < n && k + 5 < size; i++) {
    while (at + 7 <= c[i].column && k + 5 < size) { out[k++] = ' '; at += 7; }
    const char *sym = pick && c[i].code >= 0 ? pick_symbol(c[i].code) : NULL;
    uint32_t g = c[i].glyph ? c[i].glyph : '#';
    if (sym) { size_t w = strlen(sym); if (k + w + 5 >= size) break; memcpy(out + k, sym, w); k += w; }
    else if (g < 0x80) out[k++] = (char)g;
    else if (g < 0x800) { out[k++] = (char)(0xc0 | g >> 6); out[k++] = (char)(0x80 | (g & 0x3f)); }
    else if (g < 0x10000) { out[k++] = (char)(0xe0 | g >> 12); out[k++] = (char)(0x80 | ((g >> 6) & 0x3f)); out[k++] = (char)(0x80 | (g & 0x3f)); }
    else { out[k++] = '#'; }
    at = c[i].column + 7;
  }
  out[k] = 0;
}
/* Collapse runs of spaces and trim, in place. */
static char *squeeze(char *s) {
  char *w = s;
  for (char *r = s; *r; r++)
    if (!isspace((unsigned char)*r) || (w > s && w[-1] != ' ')) *w++ = isspace((unsigned char)*r) ? ' ' : *r;
  while (w > s && w[-1] == ' ') w--;
  *w = 0;
  return s;
}
static const struct { const char *alias, *legend; } aliases[] = {
  {"ENTER", "ENTER↑"}, {"ENTER^", "ENTER↑"}, {"SAVE", "SAVE↑"}, {"x<>y", "x≷y"},
  {"X<>Y", "x≷y"}, {"RDN", "R↓"}, {"R!", "R↓"}, {"RUP", "R↑"}, {"SQRT", "√x"},
  {"sqrt", "√x"}, {"y^x", "yˣ"}, {"Y^X", "yˣ"}, {"x^y", "xʸ"}, {"e^x", "eˣ"},
  {"10^x", "10ˣ"}, {"x^2", "x²"}, {"*", "×"}, {"/", "÷"}, {"-", "−"}, {"S+", "Σ+"},
  {"SIGMA+", "Σ+"}, {"<-", "←"}, {"BKSP", "←"}, {"PI", "π"}, {"pi", "π"},
};
static int script_key(loader *l, const char *t) {
  if (t[0] == '#' && (isdigit((unsigned char)t[1]) || (t[1] == '-' && isdigit((unsigned char)t[2]))))
    return atoi(t + 1);                    /* "#nn", or "#-nn" (the HP-97's lower keypad) */
  int k = legend_key(l->map, t);
  if (k != NP_NO_KEY) return k;
  for (unsigned i = 0; i < sizeof aliases / sizeof aliases[0]; i++)
    if (!strcmp(t, aliases[i].alias)) return legend_key(l->map, aliases[i].legend);
  if (l->map && strlen(t) == 1 && isupper((unsigned char)t[0]))   /* label keys A-E */
    for (unsigned i = 0; i < l->map->count; i++)
      if (l->map->keys[i].label && l->map->keys[i].label[0] == t[0]) return l->map->keys[i].code;
  return NP_NO_KEY;
}
static void logf_(np_script_report *r, const char *fmt, ...) {
  size_t used = strlen(r->log);
  if (used + 1 >= sizeof r->log) return;
  va_list ap; va_start(ap, fmt); vsnprintf(r->log + used, sizeof r->log - used, fmt, ap); va_end(ap);
}
int np_script_run(np_app *a, const char *text, np_script_report *r) {
  static np_script_report scratch;
  if (!r) r = &scratch;
  memset(r, 0, sizeof *r);
  if (!a || !a->sim || !a->kml || !text) { r->status = NP_PROG_UNSUPPORTED; snprintf(r->message, sizeof r->message, "No calculator is loaded."); return r->status; }
  if (!sim_running(a->sim)) { r->status = NP_PROG_NOT_RUNNING; snprintf(r->message, sizeof r->message, "Resume the calculator first."); return r->status; }
  const char *model = np_active_model(a);
  const np_prog_profile *pf = profile_for(model);
  loader l = {a, pf, np_keymap_find(model), 0, 0, 0, 0, false};
  unsigned per_second = cycles_per_second(a);
  l.hold = pf && pf->hold ? pf->hold : per_second / 20;
  l.gap = pf && pf->gap ? pf->gap : per_second / 5;
  if (np_lp_present(a->sim)) {
    l.hold = per_second / 5;
    l.gap = per_second / 2;
  }
  ready(&l);
  /* "print:" consumes printed lines in order, from those printed after the
     script started. */
  unsigned paper_seen = a->paper_revision;
  int lineno = 0;
  for (const char *p = text; *p;) {
    char line[512]; size_t n = strcspn(p, "\n"); lineno++;
    if (n >= sizeof line) n = sizeof line - 1;
    memcpy(line, p, n); line[n] = 0; p += strcspn(p, "\n"); if (*p) p++;
    char *hash = strchr(line, '#');
    /* "#nn" and "#-nn" keycodes are allowed in keys; a comment is the first #
       at the start or after a space that is not such a keycode. */
    while (hash && !((hash == line || isspace((unsigned char)hash[-1])) &&
                     !isdigit((unsigned char)hash[1]) && !(hash[1] == '-' && isdigit((unsigned char)hash[2]))))
      hash = strchr(hash + 1, '#');
    if (hash) *hash = 0;
    char *s = trim(line);
    if (!*s) continue;
    if (!strncmp(s, "model:", 6)) {
      char *m = trim(s + 6);
      /* A script for 15c-192 (Max) or 16c-extended runs on the 15C or 16C face running it. */
      if (strcmp(m, model) && strcmp(m, np_firmware_listing_model(a))) {
        r->status = NP_PROG_MODEL_MISMATCH;
        snprintf(r->message, sizeof r->message, "Line %d: script is for %s, calculator is %s.", lineno, m, model);
        return r->status;
      }
      continue;
    }
    if (!strncmp(s, "title:", 6) || !strncmp(s, "source:", 7)) continue;
    if (!strncmp(s, "wait:", 5)) {
      double seconds = atof(s + 5);
      if (seconds > 0 && seconds < 3600) advance(&l, (unsigned)(seconds * per_second));
      continue;
    }
    if (!strncmp(s, "stop:", 5)) {
      /* "stop: [KEY]" (default R/S): stop a running program the way a person
         does, by holding the key until the calculator stops. A running
         program reads the keyboard only now and then (a key that lands in a
         PAUSE is taken as data), so a short press can be missed. The key is
         held until the display is unchanged for 1.5 s (a PAUSE loop keeps
         changing it), up to 30 s, then released. */
      char name[64];
      snprintf(name, sizeof name, "%s", trim(s + 5));
      int k = *name ? script_key(&l, name) : legend_key(l.map, "R/S");
      if (k == NP_NO_KEY || !entry_button(a, k)) {
        r->status = NP_PROG_BAD_CODE;
        snprintf(r->message, sizeof r->message, "Line %d: key \"%s\" is not on the %s.", lineno, *name ? name : "R/S", model);
        return r->status;
      }
      char shown[64] = "", last[64] = "";
      int steady = 0;
      sim_key(a->sim, k, true);
      for (int i = 0; i < 300 && steady < STEADY_SAMPLES; i++) {
        if (!advance(&l, per_second / 10)) break;
        snprintf(shown, sizeof shown, "%s", np_display_text(a));
        squeeze(shown);
        steady = strcmp(shown, last) ? 0 : steady + 1;
        snprintf(last, sizeof last, "%s", shown);
      }
      sim_key(a->sim, k, false);
      l.keys++;
      advance(&l, l.gap);
      continue;
    }
    if (!strncmp(s, "switch:", 7)) {
      /* "switch: S P": switch S (KML numbering) to position P, e.g. the 19C
         print mode, 2 0/1/2 = MAN/TRACE/NORM. */
      int sw = -1, pos = -1;
      if (sscanf(s + 7, "%d %d", &sw, &pos) != 2 || sw < 0 || pos < 0 || sw >= KML_MAX_SWITCH ||
          pos >= KML_MAX_SWITCH_POSITION || !a->kml->kswitch[sw]) {
        r->status = NP_PROG_BAD_CODE;
        snprintf(r->message, sizeof r->message, "Line %d: no switch \"%s\" on the %s.", lineno, trim(s + 7), model);
        return r->status;
      }
      sim_set_switch(a->sim, (uint8_t)sw, (uint8_t)pos);
      advance(&l, l.gap);
      continue;
    }
    if (!strncmp(s, "print:", 6)) {
      /* The next printed line that is not blank; wait up to 30 s for it. */
      char want[256], got[256] = "";
      snprintf(want, sizeof want, "%s", s + 6);
      squeeze(want);
      bool found = false;
      for (int i = 0; i <= 300 && !found; i++) {
        while (a->paper_revision != paper_seen) {
          unsigned fresh = a->paper_revision - paper_seen;
          if (fresh > a->paper_lines) fresh = a->paper_lines;      /* cleared or scrolled */
          paper_seen = a->paper_revision - fresh + 1;
          if (!fresh) { paper_seen = a->paper_revision; break; }
          paper_line_text(a, a->paper_lines - fresh, got, sizeof got);
          squeeze(got);
          if (*got) { found = true; break; }                        /* skip paper advances */
        }
        if (!found && !advance(&l, per_second / 10)) break;
      }
      bool match = found && !strcmp(got, want);
      r->checks++;
      if (match) r->passed++;
      logf_(r, "%s line %d: print %s (printed %s)\n", match ? "PASS" : "FAIL", lineno, want, found ? got : "nothing");
      continue;
    }
    char rewritten[512];
    if (!strncmp(s, "alpha:", 6) || !strncmp(s, "xeq:", 4)) {
      /* HP-41: "alpha: TEXT" keys ALPHA, the text, ALPHA; "xeq: NAME" keys XEQ
         first (a function or program by name). The characters are typed on the
         keys their letters are printed beside (the keyboard map). An "=> text"
         check follows as for keys:. */
      bool x = s[0] == 'x';
      char *body = trim(s + (x ? 4 : 6));
      char *arrow = strstr(body, "=>");
      char expected[256] = "";
      if (arrow) { snprintf(expected, sizeof expected, "%s", arrow); *arrow = 0; body = trim(body); }
      int alpha = legend_key(l.map, "ALPHA"), xeq = legend_key(l.map, "XEQ");
      bool ok = alpha != NP_NO_KEY && (!x || xeq != NP_NO_KEY) && *body;
      if (ok && x) ok = press(&l, xeq);
      ok = ok && press(&l, alpha);
      for (const char *c = body; ok && *c; c++) {
        int code;
        /* The 41's shifted ALPHA layer (the back faceplate): a-e over A-E, % over G,
           < over I, > over J, $ over P, and digits over the numeric keys. */
        static const char shifted_keys[] = "abcde%<>$0123456789.-+*/";
        const char *shifted = strchr(shifted_keys, *c);
        if (shifted && *c) {
          static const char base[] = "ABCDEGIJP0123456789.-+*/";
          char b = base[shifted - shifted_keys];
          int shift = script_key(&l, "shift");
          ok = shift != NP_NO_KEY && np_key_lookup(a, (unsigned char)b, &code) &&
               press(&l, shift) && press(&l, code);
        } else {
          ok = np_key_lookup(a, (unsigned char)*c, &code) && press(&l, code);
        }
      }
      ok = ok && press(&l, alpha);
      if (!ok) {
        r->status = l.broken && !sim_running(a->sim) ? NP_PROG_NOT_RUNNING : NP_PROG_BAD_CODE;
        snprintf(r->message, sizeof r->message, "Line %d: cannot type \"%s\" in ALPHA on the %s.", lineno, body, model);
        return r->status;
      }
      snprintf(rewritten, sizeof rewritten, "keys: %s", expected);
      s = rewritten;
    }
    if (strncmp(s, "keys:", 5)) {
      r->status = NP_PROG_BAD_CODE;
      snprintf(r->message, sizeof r->message, "Line %d: expected \"keys:\", \"alpha:\", \"xeq:\", \"print:\", \"stop:\", \"switch:\", \"wait:\" or a header.", lineno);
      return r->status;
    }
    char *expect = strstr(s, "=>");
    if (expect) { *expect = 0; expect = squeeze(trim(expect + 2)); }
    char keys[256]; snprintf(keys, sizeof keys, "%s", trim(s + 5));
    char *next = NULL;
    for (char *t = strtok_r(keys, " \t", &next); t; t = strtok_r(NULL, " \t", &next)) {
      bool number = isdigit((unsigned char)t[0]) || ((t[0] == '-' || t[0] == '.') && t[1] && (isdigit((unsigned char)t[1]) || t[1] == '.'));
      if (number) {
        bool negative = t[0] == '-';
        for (const char *c = t + negative; *c; c++) {
          int k = *c == '.' ? point_key(&l) : isdigit((unsigned char)*c) ? digit_key(&l, *c - '0') : NP_NO_KEY;
          if (!press(&l, k)) goto bad;
        }
        if (negative && !press(&l, legend_key(l.map, "CHS"))) goto bad;
        continue;
      }
      if (!press(&l, script_key(&l, t))) goto bad;
      continue;
bad:
      r->status = l.broken && !sim_running(a->sim) ? NP_PROG_NOT_RUNNING : NP_PROG_BAD_CODE;
      snprintf(r->message, sizeof r->message, "Line %d: key \"%s\" is not on the %s.", lineno, t, model);
      return r->status;
    }
    if (!expect && !strncmp(model, "41", 2)) {
      /* HP-41: a line with no check still waits, as a person does, until the
         calculator has finished: SIZE reorganises memory and an application
         module's function runs for a while (with an unchanged display), and
         keys pressed meanwhile would be lost. Finished = the CPU asleep
         waiting for a key (its "awake" register clear) for 0.2 s, at most 30 s. */
      chip_t *cpu = sim_get_next_chip(a->sim, NULL);
      int awake = cpu ? sim_find_register(a->sim, cpu, "awake") : -1;
      for (int i = 0, asleep = 0; awake >= 0 && i < 300 && asleep < 2; i++) {
        if (!advance(&l, per_second / 10)) break;
        uint64_t v = 1;
        sim_read_register(a->sim, cpu, awake, 0, &v);
        asleep = v ? 0 : asleep + 1;
      }
    }
    if (expect) {
      /* Wait up to 30 s of emulated time for a running program to stop.
         The check passes only when the display shows the expected text and
         keeps it unchanged for 1.5 s: longer than a PAUSE (about 1 s), so a
         value shown mid-run does not match and the next key cannot land on
         a running program. */
      char shown[64] = "", last[64] = "";
      bool match = false;
      int steady = 0;                       /* samples (0.1 s) unchanged */
      int need = steady_samples(a);
      int limit = 300 + need + (need > STEADY_SAMPLES ? 300 : 0);   /* the 67: up to 60 s, its pauses being longer */
      for (int i = 0; i < limit && !match; i++) {
        const char *d = np_display_text(a);
        while (*d == ' ') d++;
        snprintf(shown, sizeof shown, "%s", d);
        /* Runs of spaces count as one: a book prints "1.2345 03" where the
           display spaces its exponent field out ("1.2345   03"). */
        squeeze(shown);
        steady = strcmp(shown, last) ? 0 : steady + 1;
        snprintf(last, sizeof last, "%s", shown);
        /* The HP-97 shows "Error ." (its decimal point lit) where books print
           "Error" (the HP-67 shows "Error"). */
        bool same = !strcmp(shown, expect) || (!strcmp(expect, "Error") && !strcmp(shown, "Error ."));
        match = same && steady >= need;
        if (!match && !advance(&l, per_second / 10)) break;
      }
      r->checks++;
      if (match) r->passed++;
      logf_(r, "%s line %d: %s => %s (shown %s)\n", match ? "PASS" : "FAIL", lineno, trim(s + 5), expect, shown);
    }
  }
  r->status = r->checks == r->passed ? NP_PROG_OK : NP_PROG_MISMATCH;
  snprintf(r->message, sizeof r->message, "%d of %d checks passed.", r->passed, r->checks);
  return r->status;
}


/* Use the physical key and the same model-specific press/release timing
 * as the verified ROM loader, including shifted SST on the Spice models. */
static bool np_program_debug_press(np_app *a, bool single) {
  const np_prog_profile *pf = profile_for(np_active_model(a));
  const np_keymap_layout *map = np_keymap_find(np_active_model(a));
  loader l = {.a=a, .pf=pf, .map=map, .hold=pf ? pf->hold : 0, .gap=pf ? pf->gap : 0};
  unsigned hz = cycles_per_second(a);
  if (!l.hold) l.hold = hz/12;
  if (!l.gap) l.gap = hz/4;
  if (single && pf) return sequence(&l,pf->sst);
  return press(&l,legend_key(map,single ? "SST" : "R/S"));
}

bool np_program_debug_execute(np_app *a, sim_program_command command, sim_program_position target) {
  sim_debug_record *r = sim_program_open(a->sim);
  if (!r) return false;
  bool active = r->program_stopped || r->program_executing;
  bool single_stop=r->program_stopped && r->single_dispatch;
  if (!sim_program_arm(a->sim,command,target)) return false;
  r->resume_sst=single_stop;
  if (!active) {
    bool sst = command == SIM_PROGRAM_INTO;
    r->single_dispatch=sst;
    if (sst) r->program_command = SIM_PROGRAM_RUN; /* the SST key supplies the stop */
    bool ok = np_program_debug_press(a,sst);
    if (!r->program_executing) sim_program_time_stop(a->sim);
    return ok || !sim_running(a->sim);
  }
  return true;
}

/* A calculator key at a user breakpoint resumes the suspended dispatch.
 * Delivering R/S to the ROM at that instant would cancel the running program. */
bool np_program_debug_key(np_app *a, int key) {
  sim_debug_record *r = sim_record_current(a->sim);
  if (!r || !r->step_firmware) return false;
  bool stopped=r->program_stopped && !sim_running(a->sim);
  if (r->program_executing && !stopped) return false;
  const np_keymap_layout *map = np_keymap_find(np_active_model(a));
  const np_prog_profile *pf=profile_for(np_active_model(a));
  int prefix=0, second=0;
  bool sst=key == legend_key(map,"SST");
  if (pf && sscanf(pf->sst,"%d %d",&prefix,&second)==2) {
    if (key==prefix) { r->step_prefix=true; return stopped; }
    sst=r->step_prefix && key==second;
    r->step_prefix=false;
  }
  if (!stopped) {
    r->single_dispatch=sst;
    return false;
  }
  if (key == legend_key(map,"R/S"))
    return np_program_debug_execute(a,SIM_PROGRAM_RUN,(sim_program_position){0});
  if (sst)
    return np_program_debug_execute(a,SIM_PROGRAM_INTO,(sim_program_position){0});
  return false;
}

/* A breakpoint can suspend a physical SST before its one dispatch has
 * finished. Let the ROM return to its keyboard before asking it to run
 * onward. A second dispatch or a different breakpoint cancels this handoff. */
void np_program_debug_continue(np_app *a) {
  sim_debug_record *r=sim_record_current(a->sim);
  if (!r || !r->resume_sst || r->program_executing || !sim_running(a->sim)) return;
  r->resume_sst=false;
  np_program_debug_press(a,false);
}
