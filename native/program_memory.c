/* SPDX-License-Identifier: GPL-2.0-or-later */
#include "lite_features.h"
#include "program_memory.h"
#include "program_listing.h"
#include "program_mnemonic_catalog.h"
#include "program_translate.h"
#include "firmware.h"
#include "hp41_program.h"
#include "hp41_listing.h"
#include "hp65_card.h"
#include "keymap.h"
#include "panamatik.h"
#include "progmem_tables.h"
#include <ctype.h>
#include <stdarg.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "program_mnemonic_woodstock.inc"
#include "program_mnemonic_spice.inc"
#include "program_mnemonic_sting_classic.inc"

#define NP_PROGMEM_READBACK (NP_PROG_MAX_STEPS * 24)

static const np_pm_layout *layout_for(const char *model) {
  if (!model) return NULL;
  for (unsigned i = 0; i < NP_PM_LAYOUT_COUNT; i++) {
    const np_pm_layout *l = &np_pm_layouts[i];
    size_t n = strlen(model);
    for (const char *p = l->models; *p;) {
      size_t w = strcspn(p, " ");
      if (w == n && !strncmp(p, model, n)) return l;
      p += w;
      while (*p == ' ') p++;
    }
  }
  return NULL;
}

bool np_progmem_caps_for(const char *model, np_progmem_caps *out) {
  if (!out) return false;
  memset(out, 0, sizeof *out);
  const np_pm_layout *l = layout_for(model);
  if (!l || !np_program_model_supported(model)) {
    out->supported = false;
    out->family = l ? l->models : "";
    out->note = !l ? "This model has no program-memory keyboard table."
                   : "This model keeps its programs in cards or modules; "
                     "its own windows handle them.";
    return l != NULL;
  }
  out->supported = true;
  out->family = l->models;
  out->max_steps = np_program_max_steps(model);
  out->merged = strcmp(model, "55") != 0;
  out->branches = np_program_step_targets(model) ? "absolute step numbers"
                                                 : "labels";
  out->note = "";
  if (!strcmp(model, "55"))
    out->note = "Applying a program fills unused HP-55 steps with GTO 00.";
  else if (!strcmp(model, "67") || !strcmp(model, "97"))
    out->note = "Branches are by label; the 97 shows its lower keypad with "
                "negative key codes.";
  return true;
}

const char *np_progmem_filler(const char *model, const char **name) {
  static const struct { const char *model, *codes, *name; } fillers[] = {
    {"25", "13 00", "GTO 00"},  {"25c", "13 00", "GTO 00"}, {"33e", "13 00", "GTO 00"},
    {"33c", "13 00", "GTO 00"}, {"38e", "25 7 00", "GTO 00"}, {"38c", "25 7 00", "GTO 00"},
    {"10c", "22 00", "GTO 00"}, {"12c", "43 33 00", "GTO 00"}, {"55", "-00", "GTO 00"},
    {"19c", "64", "R/S"},       {"29c", "74", "R/S"},       {"67", "84", "R/S"},
    {"97", "51", "R/S"},        {"65", "35 01", "NOP"}};
  for (size_t i = 0; model && i < sizeof fillers / sizeof *fillers; i++)
    if (!strcmp(model, fillers[i].model)) {
      if (name) *name = fillers[i].name;
      return fillers[i].codes;
    }
  return NULL;
}

np_progmem_catalog_kind np_progmem_catalog_for(const np_app *a) {
  if (!a || !a->sim || !a->kml || !a->kml->model)
    return NP_PROGMEM_NO_CATALOG;
  if (
#ifdef NP_LITE_CORE
      np_lite_hp41 &&
#endif
      !strncmp(a->kml->model, "41", 2))
    return NP_PROGMEM_HP41_CATALOG;
  if (!strcmp(a->kml->model, "95c"))
    return NP_PROGMEM_HP95C_SLOTS;
  if (!strcmp(a->kml->model, "65"))
    return NP_PROGMEM_HP65_MEMORY;
  return NP_PROGMEM_NO_CATALOG;
}

size_t np_progmem_catalog(np_app *a, np_program_info *items, size_t capacity) {
  switch (np_progmem_catalog_for(a)) {
    case NP_PROGMEM_HP41_CATALOG:
      return np_hp41_programs(a, items, capacity);
    case NP_PROGMEM_HP95C_SLOTS:
      for (size_t i = 0; items && i < capacity && i < 4; i++) {
        items[i] = (np_program_info){0};
        items[i].name[0] = (char)('A' + i);
      }
      return 4;
    case NP_PROGMEM_HP65_MEMORY:
      if (items && capacity)
        items[0] = (np_program_info){.name = "All steps"};
      return 1;
    default:
      return 0;
  }
}

char *np_progmem_view(np_app *a, size_t index) {
  np_progmem_catalog_kind kind = np_progmem_catalog_for(a);
  if (kind == NP_PROGMEM_HP65_MEMORY)
    return index == 0 ? np_hp65_program_view(a) : NULL;
  if (kind == NP_PROGMEM_HP95C_SLOTS && index < 4) {
    size_t size = (size_t)np_program_max_steps("95c") * 24 + 1;
    char *text = malloc(size);
    if (text && np_hp95c_read_program(a, (char)('A' + index), text, size) < 0) {
      free(text);
      return NULL;
    }
    return text;
  }
  if (kind != NP_PROGMEM_HP41_CATALOG)
    return NULL;

  np_hp41_listing *listing = malloc(sizeof *listing);
  if (!listing) return NULL;
  int count = np_hp41_read_program(a, index, listing);
  size_t size = count >= 0 ? (size_t)count * (sizeof listing->step[0].display + 16) + 1 : 0;
  char *text = size ? malloc(size) : NULL;
  if (text) {
    size_t at = 0;
    text[0] = 0;
    for (int i = 0; i < count; i++)
      at += (size_t)snprintf(text + at, size - at, "%d  %s\n",
                             listing->step[i].number, listing->step[i].display);
  }
  free(listing);
  return text;
}

/* ---- Mnemonics ----------------------------------------------------------- */

/* A comparison-test legend gets the question mark the books print. */
static bool question_mark(const char *s) {
  if (!s || strncmp(s, "x", 1) != 0) return false;
  s++;
  if (!strchr("<>=!", *s)) return false;
  s++;
  return (*s == 'y' || *s == '0') && s[1] == 0;
}

static const np_pm_key *key_of(const np_pm_layout *l, const char *token) {
  if (!isdigit((unsigned char)token[0])) return NULL;
  int v = atoi(token);
  for (unsigned i = 0; i < l->key_count; i++)
    if (l->keys[i].code == v) return &l->keys[i];
  return NULL;
}

/* The layout key a displayed token names: by its key code, or - the
   displays print digit keys as their digit - by the keymap legend. */
static const np_pm_key *token_key(const np_pm_layout *l,
                                  const np_keymap_layout *map,
                                  const char *token) {
  const np_pm_key *k = key_of(l, token);
  if (k || !map || !token[0]) return k;
  char legend[8] = "";
  if (isdigit((unsigned char)token[0]) && atoi(token) < 10)
    snprintf(legend, sizeof legend, "%d", atoi(token));   /* "02" -> "2" */
  for (unsigned i = 0; i < map->count; i++)
    if (!strcmp(map->keys[i].legend, legend[0] ? legend : token)) {
      for (unsigned j = 0; j < l->key_count; j++)
        if (l->keys[j].code == map->keys[i].code) return &l->keys[j];
    }
  return NULL;
}

/* Compose the mnemonic the way tools/progmem_tables.py does, so the
   cross-checked listings and the windows agree. */
static size_t compose(const np_pm_layout *l, const np_keymap_layout *map,
                      const char *const *codes, int count, char *out,
                      size_t size) {
  size_t used = 0;
  bool ok = true;
  const char *base = NULL, *prefix = NULL;
  int rest_at = 1;
  const np_pm_key *key = NULL;
  if (count >= 2 && codes[0] && atoi(codes[0]) == l->f_code && l->f_code) {
    key = token_key(l, map, codes[1]);
    base = key && key->f[0] ? key->f : NULL;
    prefix = "f";
    rest_at = 2;
  } else if (count >= 2 && codes[0] && atoi(codes[0]) == l->g_code && l->g_code) {
    key = token_key(l, map, codes[1]);
    base = key && key->g[0] ? key->g : NULL;
    prefix = "g";
    rest_at = 2;
  } else if (count >= 2 && codes[0] && l->h_code && atoi(codes[0]) == l->h_code) {
    key = token_key(l, map, codes[1]);
    base = key && key->h[0] ? key->h : NULL;
    prefix = "h";
    rest_at = 2;
  } else {
    key = codes[0] ? token_key(l, map, codes[0]) : NULL;
    base = key && key->cap[0] ? key->cap : NULL;
  }
  if (!base) {
    /* The documented tables have no row: fall back on the key legends, so a
       step is never shown without words. */
    for (int i = 0; i < count; i++) {
      const char *legend = NULL;
      if (isdigit((unsigned char)codes[i][0]) && atoi(codes[i]) < 10) {
        static char digit[2] = "0";
        digit[0] = (char)(atoi(codes[i]) + '0');
        legend = digit;
      } else if (map) {
        for (unsigned k = 0; k < map->count; k++)
          if (map->keys[k].code == atoi(codes[i])) legend = map->keys[k].legend;
      }
      int n = snprintf(out + used, size - used, "%s%s", used ? " " : "",
                       legend ? legend : codes[i]);
      if (n < 0 || (size_t)n >= size - used) { ok = false; break; }
      used += (size_t)n;
    }
    return ok ? used : 0;
  }
  if (question_mark(base)) {
    static char q[24];
    snprintf(q, sizeof q, "%s?", base);
    base = q;
  }
  bool label_operand = !strncmp(base, "GTO", 3) || !strncmp(base, "GSB", 3) ||
                       !strncmp(base, "LBL", 3) || !strncmp(base, "XEQ", 3) ||
                       !strcmp(base, "SOLVE") || !strcmp(base, "INTEGRATE");
  /* The HP-25/25C and HP-33E/33C name absolute step addresses with
     two digits, including the GTO 00 that fills cleared program memory. */
  bool step_address = (l->keys == np_pm_keys_25 || l->keys == np_pm_keys_33e) &&
                      (!strcmp(base, "GTO") || !strcmp(base, "GSB"));
  bool hyperbolic = !strcmp(base, "HYP") || !strcmp(base, "HYP-1");
  int n = snprintf(out, size, "%s%s%s", prefix ? prefix : "",
                   prefix ? " " : "", base);
  if (n < 0 || (size_t)n >= size) return 0;
  used = (size_t)n;
  for (int i = rest_at; i < count; i++) {
    const char *token = codes[i];
    char value[8] = "";
    const np_pm_key *k = token_key(l, map, token);
    const np_keymap_key *mk = NULL;
    if (map)
      for (unsigned j = 0; j < map->count; j++)
        if (map->keys[j].code == atoi(token)) mk = &map->keys[j];
    if (isdigit((unsigned char)token[0]) && atoi(token) < 10)
      snprintf(value, sizeof value, step_address ? "%02d" : "%d", atoi(token));
    const char *part = value;
    if (!part[0] && label_operand) {
      /* A branch operand is a label letter or a step number - never an
         operator key cap (GTO 41 on the 25 is step 41, not the - key). */
      if (mk && mk->label) part = mk->label;
      else part = token;
    } else if (!part[0] && hyperbolic && k &&
               (!strcmp(k->cap, "SIN") || !strcmp(k->cap, "COS") || !strcmp(k->cap, "TAN"))) {
      part = k->cap;
    } else if (!part[0]) {
      if (k && k->f[0] && (!strcmp(k->f, "I") || !strcmp(k->f, "(i)")))
        part = k->f;                       /* an indirect-register operand */
      else if (k && k->cap[0] &&
               (strchr("+-*/", k->cap[0]) || !strcmp(k->cap, "−") ||
                !strcmp(k->cap, "×") || !strcmp(k->cap, "÷")))
        part = k->cap;                                      /* an operator */
      else part = token;
    }
    n = snprintf(out + used, size - used, " %s", part);
    if (n < 0 || (size_t)n >= size - used) return 0;
    used += (size_t)n;
  }
  return used;
}

static bool hp6797_mnemonic_model(const char *model) {
  return model && (!strcmp(model, "67") || !strcmp(model, "97"));
}

const char *np_progmem_exact_picker_code(const char *model, size_t index) {
  const np_pm_layout *layout = layout_for(model);
  if (!layout) return NULL;
  if (layout->keys == np_pm_keys_25)
    return index < sizeof hp25_picker_codes / sizeof hp25_picker_codes[0]
             ? hp25_picker_codes[index] : NULL;
  if (layout->keys == np_pm_keys_29c)
    return index < sizeof hp29c_picker_codes / sizeof hp29c_picker_codes[0]
             ? hp29c_picker_codes[index] : NULL;
  if (layout->keys == np_pm_keys_33e)
    return index < sizeof hp33_picker_codes / sizeof hp33_picker_codes[0]
             ? hp33_picker_codes[index] : NULL;
  if (layout->keys == np_pm_keys_34c)
    return index < sizeof hp34c_picker_codes / sizeof hp34c_picker_codes[0]
             ? hp34c_picker_codes[index] : NULL;
  if (layout->keys == np_pm_keys_38e)
    return index < sizeof hp38_picker_codes / sizeof hp38_picker_codes[0]
             ? hp38_picker_codes[index] : NULL;
  if (layout->keys == np_pm_keys_19c)
    return index < sizeof hp19c_picker_codes / sizeof hp19c_picker_codes[0]
             ? hp19c_picker_codes[index] : NULL;
  if (layout->keys == np_pm_keys_55)
    return index < sizeof hp55_picker_codes / sizeof hp55_picker_codes[0]
             ? hp55_picker_codes[index] : NULL;
  return hp6797_mnemonic_model(model) && index < layout->exact_count
           ? layout->exact[index].codes : NULL;
}

bool np_progmem_mnemonic(const char *model, const char *const *codes,
                         int count, char *out, size_t size) {
  if (!out || !size) return false;
  out[0] = 0;
  const np_pm_layout *l = layout_for(model);
  if (!l || !codes || count <= 0) return false;
  if (l->keys == np_pm_keys_55 && count == 1 &&
      np_progmem_hp55_shift_label(codes[0], NULL, out, size))
    return true;
  /* Exact rows first (the HP-65 card codes, the 67/97 ROM spellings). */
  char joined[32] = "";
  size_t used = 0;
  bool pad_digits = hp6797_mnemonic_model(model);
  for (int i = 0; i < count && used + 4 < sizeof joined; i++) {
    bool pad = pad_digits && isdigit((unsigned char)codes[i][0]) && !codes[i][1];
    int n = snprintf(joined + used, sizeof joined - used, "%s%s%s",
                     used ? " " : "", pad ? "0" : "", codes[i]);
    if (n < 0) return false;
    used += (size_t)n;
  }
  for (unsigned i = 0; i < l->exact_count; i++)
    if (!strcmp(l->exact[i].codes, joined)) {
      snprintf(out, size, "%s", l->exact[i].mnemonic);
      return true;
    }
  const np_keymap_layout *map = np_keymap_find(model);
  used = compose(l, map, codes, count, out, size);
  return used > 0;
}

/* ---- Reading -------------------------------------------------------------- */

static void report_fill(np_progmem_report *r, int status, const char *fmt, ...)
    __attribute__((format(printf, 3, 4)));
static void report_fill(np_progmem_report *r, int status, const char *fmt, ...) {
  if (!r) return;
  memset(r, 0, sizeof *r);
  r->status = status;
  r->first_bad_step = -1;
  va_list ap;
  va_start(ap, fmt);
  vsnprintf(r->message, sizeof r->message, fmt, ap);
  va_end(ap);
}

int np_progmem_read(np_app *a, np_progmem_program *out, np_progmem_report *r) {
  static char text[NP_PROGMEM_READBACK * 2];
  if (!out) return -1;
  memset(out, 0, sizeof *out);
  if (!a || !a->sim || !a->kml) {
    report_fill(r, NP_PROG_UNSUPPORTED, "No calculator is loaded.");
    return -1;
  }
  snprintf(out->model, sizeof out->model, "%s", np_active_model(a));
  np_progmem_caps caps;
  if (np_lp_hp55_without_ram(a->sim)) {
    report_fill(r, NP_PROG_UNSUPPORTED, "This HP-55E firmware has no program memory.");
    return -1;
  }
  if (!np_progmem_caps_for(np_firmware_listing_model(a), &caps) || !caps.supported) {
    report_fill(r, NP_PROG_UNSUPPORTED,
                "This model keeps its programs in cards or modules; the "
                "Program Memory window does not apply to it.");
    return -1;
  }
  if (!sim_running(a->sim)) {
    report_fill(r, NP_PROG_NOT_RUNNING,
                "Resume the calculator before reading program memory.");
    return -1;
  }
  int got = np_program_snapshot_readback(a, NP_PROG_MAX_STEPS + 1, text, sizeof text);
  if (got > NP_PROG_MAX_STEPS) {
    report_fill(r, NP_PROG_TOO_LONG,
                "Program memory exceeds the editor's %d-step limit.", NP_PROG_MAX_STEPS);
    return -1;
  }
  if (got < 0) {
    report_fill(r, NP_PROG_MODE,
                NP_PROGMEM_UNREAD);
    return -1;
  }
  int count = 0;
  char *line = text;
  while (line && *line && count < NP_PROG_MAX_STEPS) {
    char *end = strchr(line, '\n');
    if (end) *end = 0;
    /* "nn  codes", shown_text's own notation; the codes are authoritative. */
    int number = 0;
    char codes[64] = "";
    if (sscanf(line, "%d %63[^\r\n]", &number, codes) != 2 || number != count + 1)
      break;
    np_progmem_step *s = &out->step[count];
    s->number = number;
    char *tok = codes, *save = NULL;
    while ((tok = strtok_r(tok, " ,", &save)) && s->count < NP_PROG_MAX_CODES + 2) {
      if (!strcmp(tok, "u")) {
        s->user = true;
        break;
      }
      if (strlen(tok) < sizeof s->code[0])
        snprintf(s->code[s->count++], sizeof s->code[0], "%s", tok);
      tok = NULL;
    }
    if (s->count > NP_PROG_MAX_CODES) break;   /* defensive; the display fits */
    const char *ptrs[NP_PROG_MAX_CODES + 2];
    for (int k = 0; k < s->count; k++) ptrs[k] = s->code[k];
    /* The tables compose every mnemonic; the keymap legends cover the rest. */
    np_progmem_mnemonic(out->model, ptrs, s->count, s->mnemonic,
                        sizeof s->mnemonic);
    count++;
    line = end ? end + 1 : NULL;
  }
  out->count = count;
  if (r) report_fill(r, NP_PROG_OK, "%d steps.", count);
  return count;
}

/* ---- Applying -------------------------------------------------------------- */

int np_progmem_apply(np_app *a, const np_progmem_program *p,
                     const char *snapshot_path, np_progmem_report *r) {
  static np_progmem_report scratch;
  static np_program program;
  if (!r) r = &scratch;
  report_fill(r, NP_PROG_UNSUPPORTED, "No calculator is loaded.");
  if (!a || !a->sim || !a->kml || !p) return r->status;
  np_progmem_caps caps;
  if (np_lp_hp55_without_ram(a->sim)) {
    report_fill(r, NP_PROG_UNSUPPORTED, "This HP-55E firmware has no program memory.");
    return r->status;
  }
  if (!np_progmem_caps_for(np_firmware_listing_model(a), &caps) || !caps.supported) {
    report_fill(r, NP_PROG_UNSUPPORTED,
                "This model keeps its programs in cards or modules.");
    return r->status;
  }
  if (p->model[0] && !np_program_model_accepts(np_firmware_listing_model(a), p->model)) {
    report_fill(r, NP_PROG_MODEL_MISMATCH, "The calculator model changed. Reload program memory.");
    return r->status;
  }
  if (!sim_running(a->sim)) {
    report_fill(r, NP_PROG_NOT_RUNNING,
                "Resume the calculator before applying program memory.");
    return r->status;
  }
  int max_steps = caps.max_steps;
  if (max_steps && p->count > max_steps) {
    report_fill(r, NP_PROG_TOO_LONG,
                "The program has %d steps; this model holds %d.", p->count,
                max_steps);
    return r->status;
  }
  /* Translate the steps into the loader's program.  A branch operand that
     the display shows as one token ("13 22": GTO 22) is keyed digit by
     digit, exactly as a listing writes it. */
  memset(&program, 0, sizeof program);
  snprintf(program.model, sizeof program.model, "%s", np_active_model(a));
  for (int i = 0; i < p->count; i++) {
    const np_progmem_step *s = &p->step[i];
    if (s->count < 1 || s->count > NP_PROG_MAX_CODES) {
      report_fill(r, NP_PROG_BAD_CODE, "Step %d has %d key codes.", i + 1, s->count);
      return r->status;
    }
    np_prog_step *d = &program.step[program.count];
    d->number = program.count + 1;
    d->line = i + 1;
    d->user = s->user;
    for (int k = 0; k < s->count; k++) {
      if (strlen(s->code[k]) >= sizeof d->code[0]) {
        report_fill(r, NP_PROG_BAD_CODE, "Step %d has an unknown key code.", i + 1);
        return r->status;
      }
      snprintf(d->code[d->count], sizeof d->code[0], "%s", s->code[k]);
      d->count++;
    }
    /* A branch operand stays exactly as the display shows it ("13 00"):
       the loader's own digit_ops translation expands it digit by digit
       while comparing it as written. */
    program.count++;
  }
  /* Snapshot, then key the program in through the calculator's keyboard.
     Any failure restores the snapshot: the running program survives. */
  if (!snapshot_path || !np_state_save(a, snapshot_path)) {
    report_fill(r, NP_PROG_SNAPSHOT,
                "Could not save a recovery snapshot. The program was not changed.");
    return r->status;
  }
  np_prog_report load;
  np_prog_options options = {true, 0, 0};       /* CLEAR PRGM, measured pacing */
  int status = np_program_load(a, &program, &options, &load);
  r->status = status;
  r->steps_loaded = load.steps_loaded;
  r->steps_verified = load.steps_verified;
  r->first_bad_step = load.first_bad_step;
  r->keys = load.keys;
  r->cycles = load.cycles;
  snprintf(r->readback, sizeof r->readback, "%s", load.readback);
  r->restored = false;
  if (status == NP_PROG_OK) {
    snprintf(r->message, sizeof r->message, "Loaded and verified %d steps.", load.steps_verified);
    remove(snapshot_path);
    return status;
  }
  if (np_state_restore(a, snapshot_path)) {
    remove(snapshot_path);
    r->restored = true;
    snprintf(r->message, sizeof r->message,
             "%s The previous program was restored.", load.message);
  } else {
    r->snapshot_retained = true;
    snprintf(r->message, sizeof r->message,
             "Could not restore the previous program. Recovery snapshot: %s",
             snapshot_path);
  }
  return status;
}

/* ---- Branch renumbering ---------------------------------------------------- */

static bool shift_branches(const char *model, np_progmem_step *steps,
                           int count, int at, int delta,
                           char *message, size_t size) {
  int max_steps = np_program_max_steps(model);
  for (int i = 0; i < count; i++) {
    np_progmem_step *s = &steps[i];
    const char *ptrs[NP_PROG_MAX_CODES];
    for (int k = 0; k < s->count; k++) ptrs[k] = s->code[k];
    int first = 0, tokens = 0;
    if (!np_program_step_target(model, ptrs, s->count, &first, &tokens))
      continue;
    /* The operand as one number, zero-padded to its printed width. */
    char joined[16] = "";
    for (int k = 0; k < tokens && strlen(joined) + 4 < sizeof joined; k++)
      snprintf(joined + strlen(joined), sizeof joined - strlen(joined), "%s",
               s->code[first + k]);
    bool dash = first == 0 && joined[0] == '-';
    const char *digits = joined + dash;
    int target = atoi(digits);
    int width = (int)strlen(digits);
    if (delta < 0 && target == at) {
      /* The edit removes the step this branch lands on. */
      if (message && size)
        snprintf(message, size,
                 "Step %d branches to step %d, which the edit removes.",
                 i + 1, at);
      return false;
    }
    if (target < at || target <= 0) continue;   /* below the edit: unmoved */
    target += delta;
    if (target < 1 || (max_steps && target > max_steps)) {
      if (message && size)
        snprintf(message, size,
                 "Step %d's branch target becomes %d, outside program "
                 "memory (1..%d).", i + 1, target, max_steps);
      return false;
    }
    if (width < 1) width = 1;
    char op[16];
    snprintf(op, sizeof op, "%s%0*d", dash ? "-" : "", width, target);
    if ((int)strlen(op) >= (int)sizeof s->code[0]) {
      if (message && size)
        snprintf(message, size, "Step %d's branch operand does not fit.",
                 i + 1);
      return false;
    }
    /* The readback shows the operand as one token; keep it that way. */
    snprintf(s->code[first], sizeof s->code[0], "%s", op);
    if (tokens > 1) {
      memmove(&s->code[first + 1], &s->code[first + tokens],
              (s->count - first - tokens) * sizeof s->code[0]);
      s->count -= tokens - 1;
    }
    for (int k = 0; k < s->count; k++) ptrs[k] = s->code[k];
    np_progmem_mnemonic(model, ptrs, s->count, s->mnemonic, sizeof s->mnemonic);
  }
  return true;
}

bool np_progmem_shift_branches(const char *model, np_progmem_step *steps,
                               int count, int at, int delta,
                               char *message, size_t size) {
  if (message && size) message[0] = 0;
  if (!steps || count <= 0 || at < 1 || at > count + 1 || !delta ||
      !np_program_step_targets(model))
    return true;
  size_t bytes = count * sizeof *steps;
  np_progmem_step *draft = malloc(bytes);
  if (!draft) {
    if (message && size) snprintf(message, size, "Could not prepare the program edit.");
    return false;
  }
  memcpy(draft, steps, bytes);
  bool ok = shift_branches(model, draft, count, at, delta, message, size);
  if (ok) memcpy(steps, draft, bytes);
  free(draft);
  return ok;
}

/* ---- Text forms --------------------------------------------------------------- */

size_t np_progmem_listing(const np_progmem_program *p, char *out, size_t size) {
  if (!out || !size) return 0;
  size_t used = 0;
  int n = snprintf(out, size, "model: %s\n", p ? p->model : "");
  if (n < 0) return 0;
  used = (size_t)n < size ? (size_t)n : size - 1;
  if (!p) return used;
  for (int i = 0; i < p->count; i++) {
    const np_progmem_step *s = &p->step[i];
    char codes[8 * 8] = "";
    for (int k = 0; k < s->count; k++)
      snprintf(codes + strlen(codes), sizeof codes - strlen(codes), "%s%s",
               k ? " " : "", s->code[k]);
    n = snprintf(out + used, size - used, "%02d  %s%s%s%s\n", s->number, s->mnemonic,
                 s->mnemonic[0] ? "  " : "", codes, s->user ? " u" : "");
    if (n < 0) return used;
    if (used + (size_t)n >= size) return size - 1;
    used += (size_t)n;
  }
  return used;
}

size_t np_progmem_rows(const np_progmem_program *p, char *out, size_t size) {
  if (!out || !size) return 0;
  out[0] = 0;
  if (!p) return 0;
  size_t used = 0;
  for (int i = 0; i < p->count; i++) {
    const np_progmem_step *s = &p->step[i];
    char codes[8 * 8] = "";
    for (int k = 0; k < s->count; k++)
      snprintf(codes + strlen(codes), sizeof codes - strlen(codes), "%s%s",
               k ? " " : "", s->code[k]);
    int n = snprintf(out + used, size - used, "%d\t%s\t%s%s\n", s->number, codes,
                     s->mnemonic, s->user ? "\tu" : "");
    if (n < 0 || used + (size_t)n >= size) return used;
    used += (size_t)n;
  }
  return used;
}

bool np_progmem_parse_rows(const char *model, const char *text,
                           np_progmem_program *out, char *error, size_t size) {
  if (error && size) error[0] = 0;
  if (!out) return false;
  memset(out, 0, sizeof *out);
  if (model) snprintf(out->model, sizeof out->model, "%s", model);
  if (!text) return true;
  int line_no = 0;
  const char *line = text;
  while (*line) {
    line_no++;
    const char *end = strchr(line, '\n');
    size_t len = end ? (size_t)(end - line) : strlen(line);
    char buf[256];
    if (len >= sizeof buf) len = sizeof buf - 1;
    memcpy(buf, line, len);
    buf[len] = 0;
    line = end ? end + 1 : line + strlen(line);
    if (!buf[0]) continue;
    char *number = buf;
    char *codes = strchr(number, '\t');
    if (!codes) {
      if (error && size) snprintf(error, size, "Line %d is not a step row.", line_no);
      return false;
    }
    *codes++ = 0;
    char *mnemonic = strchr(codes, '\t');
    if (mnemonic) *mnemonic++ = 0;
    char *user = mnemonic ? strchr(mnemonic, '\t') : NULL;
    if (user) *user++ = 0;
    if (out->count >= NP_PROG_MAX_STEPS) {
      if (error && size)
        snprintf(error, size, "More than %d steps.", NP_PROG_MAX_STEPS);
      return false;
    }
    np_progmem_step *s = &out->step[out->count];
    s->number = atoi(number);
    if (s->number != out->count + 1) {
      if (error && size)
        snprintf(error, size, "Line %d: step number %d, expected %d.", line_no,
                 s->number, out->count + 1);
      return false;
    }
    if (user && !strcmp(user, "u")) s->user = true;
    if (mnemonic) snprintf(s->mnemonic, sizeof s->mnemonic, "%s", mnemonic);
    char *tok = codes, *tsave = NULL;
    while ((tok = strtok_r(tok, " ,", &tsave))) {
      if (s->count >= NP_PROG_MAX_CODES) {
        if (error && size)
          snprintf(error, size, "Line %d: too many key codes.", line_no);
        return false;
      }
      if (strlen(tok) >= sizeof s->code[0]) {
        if (error && size)
          snprintf(error, size, "Line %d: unknown key code %s.", line_no, tok);
        return false;
      }
      snprintf(s->code[s->count++], sizeof s->code[0], "%s", tok);
      tok = NULL;
    }
    if (!s->count) {
      if (error && size) snprintf(error, size, "Line %d has no key codes.", line_no);
      return false;
    }
    out->count++;
  }
  return true;
}

/* Parse into a temporary draft so a bad row cannot discard existing edits. */
bool np_progmem_import_listing(const char *model, const char *text, np_progmem_program *draft,
                               char *error, size_t size) {
  np_program *listing = malloc(sizeof *listing);
  np_progmem_program *next = calloc(1, sizeof *next);
  bool ok = false;
  if (!listing || !next) {
    snprintf(error, size, "Out of memory.");
    goto done;
  }
  if (!np_program_parse_draft_for(text, model, listing, error, size))
    goto done;
  if (!np_program_model_accepts(model, listing->model)) {
    np_prog_report report;
    if (!np_program_translate(listing, model, &report)) {
      snprintf(error, size, "%s", report.message);
      goto done;
    }
  }
  for (unsigned flag = 0; flag < 3; flag++)
    if (listing->initial_flag_register[flag][0]) {
      snprintf(error, size,
               "This translation needs flag %u set at load time. "
               "Program Memory imports steps only. Set that flag in the source before testing it.",
               flag);
      goto done;
    }
  int limit = np_program_max_steps(model);
  if (limit && listing->count > limit) {
    snprintf(error, size, "The listing does not fit the current calculator.");
    goto done;
  }
  snprintf(next->model, sizeof next->model, "%s", model);
  for (int i = 0; i < listing->count; i++) {
    const np_prog_step *source = &listing->step[i];
    np_progmem_step *step = &next->step[i];
    step->number = i + 1;
    step->count = source->count;
    step->user = source->user;
    step->source_line = source->line;
    for (int j = 0; j < step->count; j++)
      strcpy(step->code[j], source->code[j]);
    size_t index;
    if ((source->number != -1 && source->number != i + 1) || source->program ||
        !np_progmem_mnemonic_catalog_find(model, step, &index)) {
      snprintf(error, size, "Line %d has an invalid step number or instruction for this calculator.",
               source->line);
      goto done;
    }
    const char *codes[NP_PROG_MAX_CODES];
    for (int j = 0; j < step->count; j++)
      codes[j] = step->code[j];
    np_progmem_mnemonic(model, codes, step->count, step->mnemonic, sizeof step->mnemonic);
  }
  if (listing->warning[0]) snprintf(error, size, "%s", listing->warning);
  next->count = listing->count;
  *draft = *next;
  ok = true;
done:
  free(listing);
  free(next);
  return ok;
}

char *np_progmem_export_text(np_app *a, int index, const np_progmem_program *draft) {
  switch (np_progmem_catalog_for(a)) {
  case NP_PROGMEM_HP41_CATALOG:
    return np_hp41_resident_text(a, index);
  case NP_PROGMEM_HP65_MEMORY: {
    char *listing = NULL;
    return np_hp65_card_text(a, &listing) ? listing : NULL;
  }
  case NP_PROGMEM_HP95C_SLOTS: {
    char *rows = np_progmem_view(a, index);
    if (!rows)
      return NULL;
    size_t cap = strlen(rows) + 32;
    char *text = malloc(cap);
    if (text)
      snprintf(text, cap, "model: 95c\n%s", rows);
    free(rows);
    return text;
  }
  default: {
    /* Resident drafts use the face model, imported ones the listing model. */
    if (!draft || !a || !a->kml || (strcmp(draft->model, np_active_model(a)) &&
                                   strcmp(draft->model, np_firmware_listing_model(a))))
      return NULL;
    size_t cap = 64 + (size_t)draft->count * 160;
    char *text = malloc(cap);
    if (text)
      np_progmem_listing(draft, text, cap);
    return text;
  }
  }
}

bool np_progmem_apply_slots(np_app *a, int index, const char *text, bool clear_empty, char *error,
                            size_t size) {
  if (index < 0 || index > 3)
    return false;
  np_program *listing = malloc(sizeof *listing);
  if (!listing) {
    snprintf(error, size, "Out of memory.");
    return false;
  }
  bool ok = np_program_parse_draft(text, listing, error, size);
  if (ok && strcmp(listing->model, "95c")) {
    snprintf(error, size, "Expected an HP-95C listing.");
    ok = false;
  }
  if (ok) {
    np_prog_options options = {.clear = true,
                               .recover = true,
                               .clear_empty_slot = clear_empty,
                               .replace_slot = (char)('A' + index)};
    for (int i = 0; i < listing->count; i++)
      if (!listing->step[i].program)
        listing->step[i].program = options.replace_slot;
    np_prog_report report;
    ok = np_program_load(a, listing, &options, &report) == NP_PROG_OK;
    snprintf(error, size, "%s", report.message);
  }
  free(listing);
  return ok;
}

bool np_progmem_import_catalog(np_app *a, int index, const char *text, char *error, size_t size) {
  if (!a || !a->sim || !text)
    return false;
  switch (np_progmem_catalog_for(a)) {
  case NP_PROGMEM_HP41_CATALOG: {
    uint8_t bytes[8192];
    char *decoded = np_listing_decode(text, strlen(text), error, size);
    size_t n = decoded ? np_hp41_assemble_editor(decoded, bytes, sizeof bytes, error, size) : 0;
    free(decoded);
    return n && np_hp41_edit_program(a, index, bytes, n, error, size);
  }
  case NP_PROGMEM_HP65_MEMORY: {
    const char *start = !strncmp(text, "\xef\xbb\xbf", 3) ? text + 3 : text;
    start += strspn(start, " \t\r\n");
    bool legacy = !strncmp(start, "PROG", 4) && (!start[4] || isspace((unsigned char)start[4]));
    np_program *listing = malloc(sizeof *listing);
    if (!listing) {
      snprintf(error, size, "Out of memory reading the HP-65 listing.");
      return false;
    }
    bool ok = np_program_read_listing(text, "65", !legacy, listing, error, size);
    if (ok && strcmp(listing->model, "65")) {
      snprintf(error, size, "Expected an HP-65 program listing.");
      ok = false;
    }
    np_listing_text card = {0};
    ok = ok && np_listing_append(&card, "PROG %d\n", listing->count);
    for (int i = 0; ok && i < listing->count; i++) {
      const np_prog_step *step = &listing->step[i];
      ok = np_listing_append(&card, "%s%s%s\n", step->code[0], step->count == 2 ? " " : "",
                             step->count == 2 ? step->code[1] : "");
    }
    ok = ok && np_hp65_import_text(a, card.s, error, size);
    if (ok && listing->warning[0]) snprintf(error, size, "%s", listing->warning);
    free(card.s);
    free(listing);
    return ok;
  }
  case NP_PROGMEM_HP95C_SLOTS:
    return np_progmem_apply_slots(a, index, text, false, error, size);
  default:
    snprintf(error, size, "No program selected.");
    return false;
  }
}
