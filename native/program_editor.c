/* SPDX-License-Identifier: GPL-2.0-or-later */
#include "program_editor.h"
#include "program_formats.h"
#include "program_listing.h"
#include "firmware.h"
#include "program_mnemonic_catalog.h"
#include "program_translate.h"
#include "hp41_listing.h"
#include "hp41_program.h"
#include "hp65_card.h"
#include "program_commands_95c.inc"
#include <ctype.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#ifdef _WIN32
#include <windows.h>
#define strcasecmp _stricmp
#else
#include <strings.h>
#include <unistd.h>
#endif

static bool add_row(np_editor_draft *d, const char *codes, const char *name) {
  if (d->count == d->capacity) {
    int cap = d->capacity ? 2 * d->capacity : 16;
    np_editor_row *p = realloc(d->row, sizeof *p * cap);
    if (!p)
      return false;
    d->row = p;
    d->capacity = cap;
  }
  np_editor_row r = {strdup(codes), strdup(name)};
  if (!r.codes || !r.mnemonic) {
    free(r.codes);
    free(r.mnemonic);
    return false;
  }
  d->row[d->count++] = r;
  return true;
}

static void clear_draft(np_editor_draft *d) {
  for (int i = 0; i < d->count; i++) {
    free(d->row[i].codes);
    free(d->row[i].mnemonic);
  }
  free(d->row);
  free(d->other_slots);
  np_listing_notes_free(&d->notes);
  *d = (np_editor_draft){0};
}
static void free_revisions(np_editor_draft *d) {
  while (d) {
    np_editor_draft *next = d->next;
    clear_draft(d);
    free(d);
    d = next;
  }
}
void np_editor_close(np_program_editor *e) {
  while (e->draft && e->draft->prev)
    e->draft = e->draft->prev;
  free_revisions(e->draft);
  clear_draft(&e->choices);
  free(e->baseline);
  free(e->errors);
  for (int slot = 0; slot < 4; slot++)
    free(e->slot_baseline[slot]);
  *e = (np_program_editor){0};
}

static bool fail(np_program_editor *e, const char *message) {
  snprintf(e->message, sizeof e->message, "%s", message);
  return false;
}

static bool keyboard_row(np_editor_draft *d, const char *model, const np_progmem_step *s) {
  char codes[64] = "", name[sizeof s->mnemonic];
  for (int j = 0; j < s->count; j++) {
    if (j)
      strcat(codes, " ");
    strcat(codes, s->code[j]);
  }
  if (s->user)
    strcat(codes, " u");
  return add_row(d, codes, np_progmem_mnemonic_label(model, s, name, sizeof name) ? name : s->mnemonic);
}

static bool hp41_row(np_editor_draft *d, const char *name) {
  uint8_t bytes[1024];
  int n = np_hp41_encode_row(name, bytes);
  if (n <= 0)
    return false;
  char codes[3 * sizeof bytes];
  for (int i = 0; i < n; i++)
    snprintf(codes + 3 * i, 3 * sizeof bytes - 3 * i, "%02X%s", bytes[i], i + 1 < n ? " " : "");
  return add_row(d, codes, name);
}

static bool build_choices(np_program_editor *e) {
  np_editor_draft *d = &e->choices;
  switch (e->kind) {
  case NP_PROGMEM_HP41_CATALOG:
    for (int i = 0; np_hp41_picker_name(i); i++)
      if (!hp41_row(d, np_hp41_picker_name(i)))
        return false;
    /* Operand-bearing instructions remain freely editable by mnemonic or bytes. */
    for (int i = 0; i < 100; i++) {
      char name[24];
      const char *ops[] = {"RCL", "STO", "LBL", "GTO", "XEQ"};
      for (size_t j = 0; j < sizeof ops / sizeof *ops; j++) {
        snprintf(name, sizeof name, "%s %02d", ops[j], i);
        if (!hp41_row(d, name))
          return false;
      }
    }
    for (int i = 0; i < 10; i++) {
      char name[2] = {(char)('0' + i), 0};
      if (!hp41_row(d, name))
        return false;
    }
    return hp41_row(d, "END") && hp41_row(d, ".END.");
  case NP_PROGMEM_HP95C_SLOTS:
    for (size_t i = 0; i < sizeof hp95c_commands / sizeof *hp95c_commands; i++)
      if (!add_row(d, hp95c_commands[i].codes, hp95c_commands[i].name))
        return false;
    return true;
  case NP_PROGMEM_HP65_MEMORY:
    for (int i = 0; i < NP_HP65_CODE_COUNT; i++) {
      const char *codes = np_hp65_card_keycode(i);
      if (codes) {
        char first[4], second[4], name[72];
        const char *tokens[] = {first, second};
        int count = sscanf(codes, "%3s %3s", first, second);
        np_progmem_mnemonic("65", tokens, count, name, sizeof name);
        if (!add_row(d, codes, i == 0 ? "NOP" : name))
          return false;
      }
    }
    return true;
  default:
    for (size_t i = 0, count = np_progmem_mnemonic_catalog_count(e->model); i < count; i++) {
      np_progmem_step s;
      if (!np_progmem_mnemonic_catalog_step(e->model, i, &s) || !keyboard_row(d, e->model, &s))
        return false;
    }
    return true;
  }
}

static const np_editor_row *choice_for_codes(const np_program_editor *e, const char *codes) {
  for (int i = 0; i < e->choices.count; i++)
    if (!strcasecmp(e->choices.row[i].codes, codes))
      return &e->choices.row[i];
  return NULL;
}

static bool slot_rows(np_program_editor *e, np_editor_draft *d, const char *text, bool file_import,
                      np_listing_notes *source) {
  np_program *p = malloc(sizeof *p);
  if (!p)
    return false;
  bool ok = np_program_parse_draft_for(text, "95c", p, e->message, sizeof e->message);
  if (ok && strcmp(p->model, "95c")) {
    np_prog_report report;
    ok = np_program_translate(p, "95c", &report);
    if (!ok) fail(e, report.message);
  }
  np_listing_text other = {0};
  int counts[4] = {0};
  char selected = 'A' + (file_import ? e->index : np_editor_draft_index(e)), previous = 0;
  if (ok && file_import && p->count && p->step[0].program) {
    bool includes_selected = false;
    for (int i = 0; i < p->count; i++)
      includes_selected |= !p->step[i].program || p->step[i].program == selected;
    if (!includes_selected)
      selected = p->step[0].program;
  }
  d->slot = selected;
  for (int i = 0; ok && i < p->count; i++) {
    np_prog_step *s = &p->step[i];
    char slot = s->program ? s->program : selected, codes[64] = "";
    if (slot < 'A' || slot > 'D') {
      ok = false;
      break;
    }
    if (slot != previous && counts[slot - 'A']) {
      ok = fail(e, "Each HP-95C slot must occupy a single block.");
      break;
    }
    previous = slot;
    int number = ++counts[slot - 'A'];
    for (int j = 0; j < s->count; j++) {
      if (j)
        strcat(codes, " ");
      strcat(codes, s->code[j]);
    }
    const np_editor_row *choice = choice_for_codes(e, codes);
    if (!choice || (s->number != -1 && s->number != number)) {
      snprintf(e->message, sizeof e->message, "Invalid instruction or step number on line %d.",
               s->line);
      ok = false;
    } else if (slot == selected)
      ok = add_row(d, choice->codes, choice->mnemonic);
    else
      ok = np_listing_append(&other, "%c-%03d  %s\n", slot, number, choice->codes);
    if (ok && source)
      ok = np_listing_notes_map(&d->notes, source, s->line, slot, number);
  }
  d->last_slot = previous ? previous : selected;
  if (ok && p->count && !d->count)
    ok = fail(e, "Select a slot named in the listing.");
  if (ok && p->warning[0]) fail(e, p->warning);
  free(p);
  d->other_slots = other.s;
  return ok;
}

static int steps_before_filler(const np_program_editor *e, const np_editor_draft *d) {
  const char *fill = np_progmem_filler(e->model, NULL);
  int n = d->count;
  while (fill && n && !strcmp(d->row[n - 1].codes, fill) && !np_listing_note_at(&d->notes, d->slot, n))
    n--;
  return n;
}

int np_editor_steps(const np_program_editor *e) {
  return !e->draft ? 0 : e->draft->padded ? steps_before_filler(e, e->draft) : e->draft->count;
}

void np_editor_step_number(const np_program_editor *e, int row, char *out, size_t size) {
  char slot = e->kind == NP_PROGMEM_HP95C_SLOTS ? (char)('A' + np_editor_draft_index(e)) : 0;
  np_listing_step_number(out, size, np_firmware_listing_model(e->app), slot, row + 1, np_editor_steps(e));
}

/* The draft's size, and the filler that follows it in memory. HP-41 steps are one or more bytes each, so its count names
   the bytes too, as Apply would store them: the draft assembled, with the nulls that keep
   consecutive numbers apart. Every other model's step is one fixed program position. */
static void draft_size(const np_program_editor *e, char *out, size_t size) {
  const np_editor_draft *d = e->draft;
  const char *filler = "";
  int steps = np_editor_steps(e);
  int n = snprintf(out, size, "%d %s", steps, steps == 1 ? "step" : "steps");
  if (steps < d->count && n > 0 && (size_t)n < size && np_progmem_filler(e->model, &filler))
    snprintf(out + n, size - (size_t)n, ", then %s to the end", filler);
  if (e->kind != NP_PROGMEM_HP41_CATALOG || n < 0 || (size_t)n >= size)
    return;
  char *text = np_editor_export(e), error[160];
  uint8_t *bytes = malloc(8192);
  size_t length = text && bytes ? np_hp41_assemble_editor(text, bytes, 8192, error, sizeof error) : 0;
  free(text);
  free(bytes);
  if (length)
    snprintf(out + n, size - (size_t)n, ", %zu %s", length, length == 1 ? "byte" : "bytes");
}

static bool listing_rows(np_program_editor *e, np_editor_draft *d, const char *text,
                         bool resident, bool editing, np_listing_notes *source) {
  switch (e->kind) {
  case NP_PROGMEM_HP41_CATALOG: {
    char *listing = NULL;
    int source_lines[8192];
    if (resident)
      listing = strdup(text);
    else
      listing = np_hp41_compile_editor_listing(text, source_lines, e->message, sizeof e->message);
    if (!listing)
      return false;
    bool ok = true;
    char *save = NULL;
    for (char *line = strtok_r(listing, "\n", &save); ok && line;
         line = strtok_r(NULL, "\n", &save)) {
      char *name = strchr(line, ' ');
      ok = name && hp41_row(d, name + 1);
      if (ok && source)
        ok = np_listing_notes_map(&d->notes, source, source_lines[d->count - 1], 0, d->count);
    }
    free(listing);
    return ok;
  }
  case NP_PROGMEM_HP95C_SLOTS:
    return slot_rows(e, d, text, !resident && !editing, source);
  case NP_PROGMEM_HP65_MEMORY: {
    const char *start = np_listing_first_code(text);
    if (!resident) {
      bool legacy = !strncmp(start, "PROG", 4) && (!start[4] || isspace((unsigned char)start[4]));
      np_program *p = malloc(sizeof *p);
      bool ok = p && np_program_read_listing(text, "65", editing || !legacy, p,
                                            e->message, sizeof e->message) &&
                !strcmp(p->model, "65") && p->count <= NP_HP65_PROGRAM_STEPS;
      for (int i = 0; ok && i < p->count; i++) {
        const np_prog_step *s = &p->step[i];
        char codes[8];
        snprintf(codes, sizeof codes, "%s%s%s", s->code[0], s->count == 2 ? " " : "",
                 s->count == 2 ? s->code[1] : "");
        const np_editor_row *r = choice_for_codes(e, codes);
        ok = (s->number < 0 || s->number == i + 1) && !s->program && !s->user && s->count <= 2 &&
             r && add_row(d, r->codes, r->mnemonic);
        if (ok && source)
          ok = np_listing_notes_map(&d->notes, source, s->line, 0, i + 1);
      }
      if (ok && p->warning[0]) fail(e, p->warning);
      free(p);
      return ok;
    }
    int codes[NP_HP65_PROGRAM_STEPS];
    int n = np_hp65_listing_codes(text, codes);
    if (n < 0)
      return fail(e, "Invalid HP-65 program listing.");
    for (int i = 0; i < NP_HP65_PROGRAM_STEPS; i++) {
      const char *code = np_hp65_card_keycode(i < n ? codes[i] : 0);
      const np_editor_row *r = code ? choice_for_codes(e, code) : NULL;
      if (!r || !add_row(d, r->codes, r->mnemonic))
        return false;
    }
    return true;
  }
  default: {
    np_progmem_program *p = malloc(sizeof *p);
    if (!p)
      return false;
    bool ok = np_progmem_import_listing(np_firmware_listing_model(e->app), text, p, e->message,
                                        sizeof e->message);
    for (int i = 0; ok && i < p->count; i++)
      ok = keyboard_row(d, e->model, &p->step[i]) &&
           (!source || np_listing_notes_map(&d->notes, source, p->step[i].source_line, 0, i + 1));
    free(p);
    return ok;
  }
  }
}

static bool read_draft(np_program_editor *e, np_editor_draft *d, const char *text, bool editing) {
  np_listing_notes source = {0};
  bool ok = np_listing_notes_read(&source, text, e->message, sizeof e->message) &&
            listing_rows(e, d, text, false, editing, &source) &&
            np_listing_notes_finish(&d->notes, &source);
  np_listing_notes_free(&source);
  return ok;
}

bool np_editor_open(np_program_editor *e, np_app *app, int index) {
  np_editor_close(e);
  if (!app || !app->kml || !app->kml->model)
    return fail(e, "No calculator is loaded.");
  e->app = app;
  e->index = index;
  e->kind = np_progmem_catalog_for(app);
  snprintf(e->model, sizeof e->model, "%s", np_firmware_listing_model(app));
  np_editor_draft *d = calloc(1, sizeof *d);
  bool ok = d && build_choices(e);
  if (ok && e->kind != NP_PROGMEM_NO_CATALOG) {
    e->baseline = np_progmem_export_text(app, index, NULL);
    if (e->kind == NP_PROGMEM_HP95C_SLOTS)
      for (int slot = 0; slot < 4; slot++)
        if (slot != index)
          e->slot_baseline[slot] = np_progmem_export_text(app, slot, NULL);
    if (!e->baseline && e->kind == NP_PROGMEM_HP65_MEMORY) {
      /* Display-only aliases have no lossless PROG encoding. Keep the live
         view available, including a full listing import to replace it. */
      e->baseline = np_progmem_view(app, index);
      e->baseline_is_view = true;
      d->display_only = true;
      char *copy = e->baseline ? strdup(e->baseline) : NULL;
      ok = copy != NULL;
      char *save = NULL;
      for (char *line = copy ? strtok_r(copy, "\n", &save) : NULL; ok && line;
           line = strtok_r(NULL, "\n", &save)) {
        char *codes = strstr(line, "  ");
        const np_editor_row *r = codes ? choice_for_codes(e, codes + 2) : NULL;
        ok = r && add_row(d, r->codes, r->mnemonic);
      }
      free(copy);
    } else if (!e->baseline && e->kind == NP_PROGMEM_HP41_CATALOG && !index &&
               !np_progmem_catalog(app, NULL, 0)) {
      /* A freshly opened 41 initializes its permanent .END. during boot. */
      ok = true;
    } else
      ok = e->baseline && listing_rows(e, d, e->baseline, true, false, NULL);
    if (ok)
      ok = np_listing_notes_open(app, e->model, index, e->baseline, &d->notes, d->slot);
    if (ok && e->kind == NP_PROGMEM_HP41_CATALOG && app->listing_notes && !d->notes.header &&
        !d->notes.steps && !d->notes.tail) {
      /* Version 1.0 filed the comments of a program that had run under its compiled bytes. */
      char *exact = np_hp41_resident_text_exact(app, index);
      ok = np_listing_notes_open(app, e->model, index, exact, &d->notes, d->slot);
      free(exact);
    }
  } else if (ok) {
    np_progmem_program *p = malloc(sizeof *p);
    np_progmem_report r = {0};
    ok = p && np_progmem_read(app, p, &r) >= 0;
    if (!ok) {
      fail(e, r.message);
      if (r.status == NP_PROG_NOT_RUNNING || r.status == NP_PROG_MODE)
        snprintf(e->unread, sizeof e->unread, "%s", NP_PROGMEM_UNREAD);
    }
    for (int i = 0; ok && i < p->count; i++)
      ok = keyboard_row(d, e->model, &p->step[i]);
    if (ok && app->listing_notes) {
      char *resident = np_progmem_export_text(app, index, p);
      /* Saved annotations are keyed by face and the resident program text. */
      ok = np_listing_notes_open(app, np_active_model(app), index, resident, &d->notes, 0);
      free(resident);
    }
    free(p);
  }
  if (!ok) {
    free_revisions(d);
    if (!*e->message)
      fail(e, "Could not read any program.");
    if (!*e->unread)
      snprintf(e->unread, sizeof e->unread, "%s", e->message);
    return false;
  }
  e->draft = d;
  d->padded = true;
  char counted[64];
  draft_size(e, counted, sizeof counted);
  if (d->display_only)
    snprintf(e->message, sizeof e->message,
             "Display-only HP-65 words. Import a PROG listing to replace this program.");
  else if (e->kind == NP_PROGMEM_HP95C_SLOTS && !d->count)
    snprintf(e->message, sizeof e->message, "Program %c is empty.", 'A' + e->index);
  else if (e->kind == NP_PROGMEM_HP41_CATALOG && !np_progmem_catalog(app, NULL, 0))
    snprintf(e->message, sizeof e->message,
             "No programs in memory. Insert before .END. or import a listing.");
  else if (e->kind == NP_PROGMEM_NO_CATALOG) {
    np_progmem_caps caps;
    np_progmem_caps_for(e->model, &caps);
    char capacity[48] = "shared with the storage registers";
    if (caps.max_steps)
      snprintf(capacity, sizeof capacity, "%d steps", caps.max_steps);
    snprintf(e->message, sizeof e->message, "%s. Program memory: %s. Branches: %s. %s",
             counted, capacity, !strcmp(e->model, "55") ? "absolute step numbers" : caps.branches,
             caps.note);
  } else {
    snprintf(e->message, sizeof e->message, "%s. Edits stay here until Apply.", counted);
  }
  return true;
}

int np_editor_draft_index(const np_program_editor *e) {
  return e->draft && e->draft->slot ? e->draft->slot - 'A' : e->index;
}

static bool same_draft(const np_editor_draft *old, const np_editor_draft *d) {
  bool same =
      old->count == d->count && old->display_only == d->display_only &&
      old->new_program == d->new_program && old->import_by_name == d->import_by_name &&
      old->slot == d->slot &&
      np_listing_notes_equal(&old->notes, &d->notes) &&
      !strcmp(old->other_slots ? old->other_slots : "", d->other_slots ? d->other_slots : "");
  for (int i = 0; same && i < d->count; i++)
    same = !strcmp(old->row[i].codes, d->row[i].codes) &&
           !strcmp(old->row[i].mnemonic, d->row[i].mnemonic);
  return same;
}

/* Open and successful Apply both start history with a fresh read of the
   calculator. Compare with that read, including notes and other slots.
   Two edits can cancel each other even when both can still be undone. */
bool np_editor_has_edits(const np_program_editor *e) {
  const np_editor_draft *resident = e->draft;
  if (!resident || !resident->prev) return false;
  while (resident->prev) resident = resident->prev;
  return !same_draft(resident, e->draft);
}

static bool record_edit(np_program_editor *e, np_editor_draft *d, const char *action, int row) {
  if (same_draft(e->draft, d)) {
    free_revisions(d);
    snprintf(e->message, sizeof e->message, "The draft already contains this %s.",
             row < 0 ? "listing" : "step");
    return true;
  }
  if (row >= 0)
    snprintf(d->action, sizeof d->action, "%s step %d", action, row + 1);
  else
    snprintf(d->action, sizeof d->action, "%s", action);
  free_revisions(e->draft->next);
  d->prev = e->draft;
  e->draft->next = d;
  e->draft = d;
  char counted[64];
  draft_size(e, counted, sizeof counted);
  snprintf(e->message, sizeof e->message, "Pending %s. %s. Apply writes the draft to the calculator.",
           d->action, counted);
  return true;
}

const char *np_editor_new_name(const np_program_editor *e) {
  return e->draft && e->draft->new_program ? e->new_name : "";
}

bool np_editor_new_program(np_program_editor *e, const char *name) {
  if (e->kind != NP_PROGMEM_HP41_CATALOG || !e->draft)
    return fail(e, "New programs are available on the HP-41 series.");
  if (np_editor_has_edits(e))
    return fail(e, "Apply, Undo, or Reload the current edits before starting a new program.");
  if (!name || strlen(name) > 28 || strpbrk(name, "\r\n\t"))
    return fail(e, "Enter an HP-41 program name of 1 to 7 characters.");
  if (strpbrk(name, ",.:"))
    return fail(e, "A program name cannot contain a comma, period, or colon.");
  if (strpbrk(name, ";\\"))
    return fail(e, "Use HP-41 Alpha characters in the program name.");
  char label[40];
  snprintf(label, sizeof label, "LBL \"%s\"", name);
  uint8_t code[1024];
  int n = *name ? np_hp41_encode_row(label, code) : 0;
  if (*name && n < 5)
    return fail(e, "Enter an HP-41 program name of 1 to 7 characters.");
  memcpy(code + n, "\xc0\x00\x0d", 3);
  if (!np_hp41_append_program(e->app, code, n + 3, false, e->message, sizeof e->message))
    return false;
  np_editor_draft *d = calloc(1, sizeof *d);
  if (!d || (*name && !hp41_row(d, label)) || !hp41_row(d, "END")) {
    free_revisions(d);
    return fail(e, "Could not start the program draft.");
  }
  d->new_program = true;
  snprintf(e->new_name, sizeof e->new_name, "%s", *name ? name : "(unnamed)");
  return record_edit(e, d, "new program", -1);
}

const char *np_editor_errors(const np_program_editor *e) {
  return e->errors ? e->errors : "";
}

/* The line number a parser's message names, or 0. */
static int error_line(const char *message) {
  for (const char *p = message; (p = strstr(p, "ine ")) != NULL; p += 4)
    if (p > message && (p[-1] == 'L' || p[-1] == 'l') && isdigit((unsigned char)p[4]))
      return atoi(p + 4);
  return 0;
}

/* "Line N: message", also for the parsers that end "... on line N." */
static bool add_error(np_listing_text *list, const char *message, int line) {
  const char *tail = strstr(message, " at line ");
  if (!tail)
    tail = strstr(message, " on line ");
  if (line && tail && strncmp(message, "Line ", 5))
    return np_listing_append(list, "Line %d: %.*s.\n", line, (int)(tail - message), message);
  return np_listing_append(list, "%s\n", message);
}

/* The length of a line's step number: "012 ", "12: " or "A-001 ". */
static size_t step_prefix(const char *s, size_t length) {
  size_t i = 0;
  while (i < length && (s[i] == ' ' || s[i] == '\t'))
    i++;
  if (i + 2 < length && isalpha((unsigned char)s[i]) && s[i + 1] == '-')
    i += 2;
  size_t digits = i;
  while (i < length && isdigit((unsigned char)s[i]))
    i++;
  if (i == digits || i == length || !strchr(" \t:-", s[i]))
    return 0;
  while (i < length && strchr(" \t:-", s[i]))
    i++;
  return i;
}

/* A copy of the text with line `line` replaced so that the parser gets past it.
   Level 1 keeps its step number and puts a good instruction after it. Level 2
   also drops the step numbers from there on, for a number out of sequence.
   Level 3 empties the line. */
static char *pass_line(const char *text, int line, int level, const char *good) {
  np_listing_text out = {0};
  bool ok = true;
  int n = 1;
  for (const char *s = text; ok && *s; n++) {
    size_t length = strcspn(s, "\n"), prefix = step_prefix(s, length);
    if (n == line)
      ok = level > 2 || !prefix ? np_listing_append(&out, "\n")
                                : np_listing_append(&out, "%.*s%s\n", level > 1 ? 0 : (int)prefix, s, good);
    else {
      size_t skip = level == 2 && n > line ? prefix : 0;
      ok = np_listing_append(&out, "%.*s\n", (int)(length - skip), s + skip);
    }
    s += length + (s[length] == '\n');
  }
  if (ok)
    return out.s;
  free(out.s);
  return NULL;
}

/* The parsers stop at their first error. Read on past each one to list them all. */
static void collect_errors(np_program_editor *e, const char *text, bool editing) {
  enum { LIMIT = 40 };
  char first[sizeof e->message], good[128] = "+";
  snprintf(first, sizeof first, "%s", e->message);
  if (e->kind != NP_PROGMEM_HP41_CATALOG) {
    const np_editor_row *r = NULL;
    for (int i = 0; !r && i < e->choices.count; i++)
      if (!strstr(e->choices.row[i].codes, " u"))
        r = &e->choices.row[i];
    np_listing_text step = {0};
    if (r && np_listing_step(&step, np_firmware_listing_model(e->app),
                             e->kind == NP_PROGMEM_HP95C_SLOTS ? 'A' : 0, 1, 1, r->codes, r->mnemonic)) {
      size_t length = strcspn(step.s, "\n"), prefix = step_prefix(step.s, length);
      snprintf(good, sizeof good, "%.*s", (int)(length - prefix), step.s + prefix);
    }
    free(step.s);
  }
  np_listing_text list = {0};
  char *copy = strdup(text);
  int count = 0, last = 0, level = 0;
  for (int pass = 0; copy && pass < 3 * LIMIT; pass++) {
    np_editor_draft *d = calloc(1, sizeof *d);
    e->message[0] = 0;
    bool ok = !d || read_draft(e, d, copy, editing);
    free_revisions(d);
    if (ok)
      break;
    int line = error_line(e->message);
    if (!line || line != last) {
      if (count == LIMIT) {
        np_listing_append(&list, "Further errors are not listed.\n");
        break;
      }
      if (!*e->message || !add_error(&list, e->message, line))
        break;
      count++;
      level = 1;
    } else
      level++;
    if (!line || level > 3)
      break;
    last = line;
    char *next = pass_line(copy, line, level, good);
    free(copy);
    copy = next;
  }
  free(copy);
  snprintf(e->message, sizeof e->message, "%s", first);
  if (count > 1)
    e->errors = list.s;
  else
    free(list.s);
}

static bool import_listing(np_program_editor *e, const char *text, bool editing) {
  if (!e->draft || !text || strlen(text) > 262144)
    return fail(e, "Invalid or oversized listing.");
  e->message[0] = 0;
  free(e->errors);
  e->errors = NULL;
  char *decoded = np_listing_decode(text, strlen(text), e->message, sizeof e->message);
  np_editor_draft *d = calloc(1, sizeof *d);
  bool ok = decoded && d && read_draft(e, d, decoded, editing);
  if (!ok && decoded && d)
    collect_errors(e, decoded, editing);
  free(decoded);
  if (!ok) {
    free_revisions(d);
    return e->message[0] ? false : fail(e, "Invalid listing.");
  }
  d->new_program = e->draft->new_program && editing;
  /* A listing that fills the whole memory brings the padding along. */
  int full = e->kind == NP_PROGMEM_HP65_MEMORY ? NP_HP65_PROGRAM_STEPS : np_program_max_steps(e->model);
  d->padded = full && d->count >= full;
  d->import_by_name = e->kind == NP_PROGMEM_HP41_CATALOG && (!editing || e->draft->import_by_name);
  char warning[sizeof e->message];
  snprintf(warning, sizeof warning, "%s", e->message);
  ok = record_edit(e, d, "import listing", -1);
  if (ok && *warning) {
    size_t used = strlen(e->message);
    snprintf(e->message + used, sizeof e->message - used, " Warning: %s", warning);
  }
  return ok;
}

bool np_editor_import(np_program_editor *e, const char *text) {
  return import_listing(e, text, false);
}

bool np_editor_import_text(np_program_editor *e, const char *text) {
  return import_listing(e, text, true);
}

static char *rows_text(const np_editor_draft *d) {
  np_listing_text b = {0};
  if (!d)
    return NULL;
  for (int i = 0; i < d->count; i++) {
    const np_editor_row *r = &d->row[i];
    size_t len = strlen(r->codes);
    bool user = len >= 2 && !strcmp(r->codes + len - 2, " u");
    if (!np_listing_append(&b, "%d\t%.*s\t%s%s\n", i + 1, (int)(len - (user ? 2 : 0)), r->codes, r->mnemonic,
                user ? "\tu" : "")) {
      free(b.s);
      return NULL;
    }
  }
  return b.s ? b.s : strdup("");
}

static bool parse_keyboard_draft(const np_program_editor *e, const np_editor_draft *d, np_progmem_program *p,
                        char *error, size_t size) {
  char *rows = rows_text(d);
  bool ok = rows && np_progmem_parse_rows(e->model, rows, p, error, size);
  free(rows);
  return ok;
}

static char *export_listing(const np_program_editor *e, const np_editor_draft *d, bool editing) {
  if (!d || d->display_only)
    return NULL;
  np_listing_text b = {0};
  int n = d->count;
  bool ok = true;
  switch (e->kind) {
  case NP_PROGMEM_HP65_MEMORY:
    while (n && !strcmp(d->row[n - 1].codes, "35 01"))
      n--;
    if (!editing) ok = np_listing_append(&b, "PROG %d\n", n);
    break;
  case NP_PROGMEM_HP41_CATALOG:
    break;
  default:
    if (!editing) ok = np_listing_append(&b, "model: %s\n", e->model);
    break;
  }
  for (int i = 0; ok && i < n; i++) {
    const np_editor_row *r = &d->row[i];
    switch (e->kind) {
    case NP_PROGMEM_HP41_CATALOG:
      ok = np_listing_append(&b, "%02d %s\n", i + 1, r->mnemonic);
      break;
    case NP_PROGMEM_HP95C_SLOTS:
      ok = np_listing_append(&b, "%c-%03d  %s\n", d->slot, i + 1, r->codes);
      break;
    case NP_PROGMEM_HP65_MEMORY:
      ok = np_listing_append(&b, "%s\n", r->codes);
      break;
    default:
      ok = np_listing_append(&b, "%02d  %s  %s\n", i + 1, r->mnemonic, r->codes);
      break;
    }
  }
  if (!ok) {
    free(b.s);
    return NULL;
  }
  return b.s ? b.s : strdup("");
}

char *np_editor_export(const np_program_editor *e) {
  return export_listing(e, e->draft, false);
}

char *np_editor_text(const np_program_editor *e) {
  return np_editor_export_file(e);
}

/* The name a step is written under: the module number of a plug-in function and
   the longer HP-55 shift labels depend on the program, not the catalog. */
static const char *listed_name(const np_program_editor *e, const np_editor_draft *d, int i,
                               char *specific, size_t size) {
  const np_editor_row *row = &d->row[i];
  const char *name = row->mnemonic;
  if (e->kind == NP_PROGMEM_HP41_CATALOG) {
    unsigned first, second;
    int used = 0;
    if (sscanf(row->codes, "%2x %2x%n", &first, &second, &used) == 2 &&
        !row->codes[used] && first >= 0xa0 && first <= 0xa7) {
      snprintf(specific, size, "XROM %02u,%02u", ((first & 7) << 2) | (second >> 6), second & 63);
      return specific;
    }
    const np_listing_note *note = np_listing_note_at(&d->notes, 0, i + 1);
    const char *hint = note && note->inline_text && !strncmp(name, "BYTES ", 6)
                           ? strstr(name, " ; ") : NULL;
    if (hint) {
      snprintf(specific, size, "%.*s", (int)(hint - name), name);
      return specific;
    }
  } else if (!strcmp(np_firmware_listing_model(e->app), "55") && i &&
             np_progmem_hp55_shift_label(row->codes, d->row[i - 1].codes, specific, size))
    return specific;
  return name;
}

static char *export_v1(const np_program_editor *e, const np_editor_draft *d) {
  if (!d || d->display_only)
    return NULL;
  const char *model = np_firmware_listing_model(e->app);
  np_listing_text text = {0};
  bool ok = np_listing_header(&text, model);
  if (ok && d->notes.header)
    ok = np_listing_append(&text, "%s", d->notes.header);
  int count = d->count;
  if (e->kind == NP_PROGMEM_HP65_MEMORY)
    while (count && !strcmp(d->row[count - 1].codes, "35 01") &&
           !np_listing_note_at(&d->notes, 0, count))
      count--;
  for (int i = 0; ok && i < count; i++) {
    char slot = d->slot;
    const np_editor_row *row = &d->row[i];
    const char *name;
    char specific[1024];
    name = listed_name(e, d, i, specific, sizeof specific);
    ok = np_listing_note_write(&text, &d->notes, slot, i + 1, false) &&
         np_listing_step(&text, model, slot, i + 1, count,
                         e->kind == NP_PROGMEM_HP41_CATALOG ? NULL : row->codes, name) &&
         np_listing_note_write(&text, &d->notes, slot, i + 1, true);
  }
  if (ok && d->other_slots) {
    for (const char *line = d->other_slots; ok && *line; line += strcspn(line, "\n") + 1) {
      char slot, codes[32];
      int step, length;
      ok = sscanf(line, "%c-%d  %n", &slot, &step, &length) == 2;
      if (!ok)
        break;
      size_t n = strcspn(line + length, "\n");
      if (n >= sizeof codes) {
        ok = false;
        break;
      }
      memcpy(codes, line + length, n);
      codes[n] = 0;
      const np_editor_row *row = choice_for_codes(e, codes);
      ok = row && np_listing_note_write(&text, &d->notes, slot, step, false) &&
           np_listing_step(&text, model, slot, step, 0, codes, row->mnemonic) &&
           np_listing_note_write(&text, &d->notes, slot, step, true);
    }
  }
  if (ok && d->notes.tail)
    ok = np_listing_append(&text, "%s", d->notes.tail);
  if (ok)
    return text.s;
  free(text.s);
  return NULL;
}

char *np_editor_export_file(const np_program_editor *e) {
  return export_v1(e, e->draft);
}

/* The program's title comment, if the listing it came from had one. */
static void draft_title(const np_editor_draft *d, char *out, size_t size) {
  *out = 0;
  for (const char *line = d->notes.header; line && *line;) {
    size_t length = strcspn(line, "\r\n");
    const char *field = line + strspn(line, "# \t");
    if (field + 6 <= line + length && !strncasecmp(field, "title:", 6)) {
      field += 6 + strspn(field + 6, " \t");
      snprintf(out, size, "%.*s", (int)(line + length - field), field);
      return;
    }
    line += length;
    line += strspn(line, "\r\n");
  }
}

char *np_editor_export_as(np_program_editor *e, const char *format) {
  if (!strcmp(format, "nonpareil") || !e->draft || e->draft->display_only) {
    char *text = !strcmp(format, "nonpareil") ? np_editor_export_file(e) : NULL;
    if (!text) fail(e, np_editor_unread_message(e));
    return text;
  }
  const np_editor_draft *d = e->draft;
  np_editor_row *rows = d->count ? calloc((size_t)d->count, sizeof *rows) : NULL;
  bool ok = !d->count || rows;
  for (int i = 0; ok && i < d->count; i++) {
    char specific[1024];
    rows[i].codes = d->row[i].codes;
    rows[i].mnemonic = strdup(listed_name(e, d, i, specific, sizeof specific));
    ok = rows[i].mnemonic != NULL;
  }
  char title[128], error[sizeof e->message] = "Not enough memory to export this program.";
  draft_title(d, title, sizeof title);
  char *text = ok ? np_format_listing(format, np_firmware_listing_model(e->app), rows, d->count,
                                      title, error, sizeof error)
                  : NULL;
  for (int i = 0; rows && i < d->count; i++) free(rows[i].mnemonic);
  free(rows);
  if (!text) fail(e, error);
  return text;
}

char *np_editor_export_edited_as(np_program_editor *e, const char *format, const char *text) {
  if (!text || strlen(text) > 262144)
    return NULL;
  char *decoded = np_listing_decode(text, strlen(text), e->message, sizeof e->message);
  np_editor_draft *d = calloc(1, sizeof *d), *current = e->draft;
  char *listing = NULL;
  if (decoded && d && read_draft(e, d, decoded, true)) {
    e->draft = d;
    listing = np_editor_export_as(e, format);
    e->draft = current;
  }
  free(decoded);
  free_revisions(d);
  return listing;
}

const char *np_editor_unread_message(const np_program_editor *e) {
  if (!e->draft)
    return *e->unread ? e->unread : "Could not read any program.";
  return e->draft->display_only ? "Display-only HP-65 words cannot be exported or copied."
                                : "Could not export this program.";
}

char *np_editor_export_edited_text(np_program_editor *e, const char *text) {
  if (!text || strlen(text) > 262144)
    return NULL;
  char *decoded = np_listing_decode(text, strlen(text), e->message, sizeof e->message);
  np_editor_draft *d = calloc(1, sizeof *d);
  char *listing = decoded && d && read_draft(e, d, decoded, true) ? export_v1(e, d) : NULL;
  free(decoded);
  free_revisions(d);
  return listing;
}

/* Whether every word is two hexadecimal digits. */
static bool hex_bytes(const char *s) {
  for (;;) {
    s += strspn(s, " ");
    if (!*s)
      return true;
    if (!isxdigit((unsigned char)s[0]) || !isxdigit((unsigned char)s[1]) || (s[2] && s[2] != ' '))
      return false;
    s += 2;
  }
}

static bool edited_row(np_program_editor *e, np_editor_draft *d, const char *value) {
  if (!value || !*value || strpbrk(value, "\r\n\t"))
    return fail(e, "Enter one instruction.");
  const np_editor_row *r = choice_for_codes(e, value);
  if (r)
    return add_row(d, r->codes, r->mnemonic);
  if (e->kind == NP_PROGMEM_HP41_CATALOG) {
    /* F2 takes hex bytes or an instruction as a listing writes it, such as a text
       line or XEQ "ABC". The mnemonic picker marks an instruction with "=". */
    if (value[0] == '=') {
      uint8_t bytes[1024];
      int n = np_hp41_encode_row(value + 1, bytes);
      return n > 0 && np_hp41_single_instruction(bytes, n) && hp41_row(d, value + 1);
    }
    if (!hex_bytes(value)) {
      uint8_t bytes[1024];
      int n = np_hp41_encode_row(value, bytes);
      return n > 0 && np_hp41_single_instruction(bytes, n) && hp41_row(d, value);
    }
    char literal[1024];
    if (strlen(value) + 7 > sizeof literal)
      return false;
    snprintf(literal, sizeof literal, "BYTES %s", value);
    uint8_t bytes[1024];
    int n = np_hp41_encode_row(literal, bytes);
    /* A numeric GTO or XEQ is that instruction whatever its distance. */
    bool jump = n > 0 && ((bytes[0] >= 0xb1 && bytes[0] <= 0xbf) || (bytes[0] >= 0xd0 && bytes[0] <= 0xef));
    char *line = NULL;
    if (n > 0 && np_hp41_single_instruction(bytes, n))
      line = jump ? np_hp41_compile_editor_listing(literal, NULL, e->message, sizeof e->message)
                  : np_hp41_disassemble(bytes, n);
    char *end = line ? strchr(line, '\n') : NULL;
    bool ok = end && (jump || !end[1]); /* the listing compiler adds an END */
    if (ok) {
      *end = 0;
      ok = hp41_row(d, strchr(line, ' ') + 1);
    }
    free(line);
    return ok;
  }
  if (e->kind == NP_PROGMEM_NO_CATALOG) {
    char listing[160];
    if (strlen(value) > 64)
      return false;
    snprintf(listing, sizeof listing, "model: %s\n01  %s\n", e->model, value);
    return listing_rows(e, d, listing, false, false, NULL);
  }
  return false;
}

bool np_editor_edit(np_program_editor *e, const char *action, int row, const char *value) {
  np_editor_draft *old = e->draft;
  bool insert = !strcmp(action, "insert"), remove = !strcmp(action, "delete");
  if (!old || (!insert && !remove && strcmp(action, "replace")))
    return false;
  if (old->display_only)
    return fail(e, "Import a complete PROG listing to replace display-only words.");
  if (insert && row < 0)
    row = old->count;
  if (insert && row == old->count && row > 0 && e->kind == NP_PROGMEM_HP41_CATALOG) {
    const char *last = old->row[row - 1].mnemonic;
    if (!strcmp(last, "END") || !strcmp(last, ".END."))
      row--;
  }
  if (row < 0 || row >= old->count + (int)insert)
    return fail(e, "Select a step.");
  int delta = (int)insert - (int)remove, count = old->count + delta;
  int limit = e->kind == NP_PROGMEM_HP41_CATALOG  ? NP_HP41_MAX_STEPS
              : e->kind == NP_PROGMEM_HP65_MEMORY ? NP_HP65_PROGRAM_STEPS
                                                  : NP_PROG_MAX_STEPS;
  if (count > limit && e->kind == NP_PROGMEM_HP65_MEMORY && np_editor_steps(e) < old->count)
    return fail(e, "All 100 steps are filled. Remove the NOP at step 100 to make room.");
  if (count > limit)
    return fail(e, "Program memory is full. Remove a step first.");
  np_editor_draft *d = calloc(1, sizeof *d);
  bool ok = d != NULL;
  fail(e, "Invalid instruction.");
  if (ok && old->other_slots)
    ok = (d->other_slots = strdup(old->other_slots)) != NULL;
  for (int i = 0; ok && i < count; i++) {
    if (i == row && !remove)
      ok = edited_row(e, d, value);
    else {
      int j = i < row ? i : i - delta;
      ok = add_row(d, old->row[j].codes, old->row[j].mnemonic);
    }
  }
  if (ok && delta && np_program_step_targets(e->model)) {
    np_progmem_program *p = malloc(sizeof *p);
    ok = p && parse_keyboard_draft(e, d, p, e->message, sizeof e->message) &&
         np_progmem_shift_branches(e->model, p->step, p->count, row + 1, delta, e->message,
                                   sizeof e->message);
    if (ok) {
      clear_draft(d);
      for (int i = 0; ok && i < p->count; i++)
        ok = keyboard_row(d, e->model, &p->step[i]);
    }
    free(p);
  }
  if (!ok) {
    free_revisions(d);
    return false;
  }
  bool changed = remove || (!insert && strcmp(d->row[row].codes, old->row[row].codes));
  if (!np_listing_notes_edit(&d->notes, &old->notes, old->slot, row + 1, delta, changed)) {
    free_revisions(d);
    return fail(e, "Could not keep the listing comments.");
  }
  d->last_slot = old->last_slot;
  d->new_program = old->new_program;
  d->import_by_name = old->import_by_name;
  d->slot = old->slot;
  d->padded = old->padded;
  return record_edit(e, d, action, row);
}

const char *np_editor_action(const np_program_editor *e, bool redo) {
  np_editor_draft *d = e->draft;
  if (!d)
    return "";
  return redo ? (d->next ? d->next->action : "") : (d->prev ? d->action : "");
}

bool np_editor_history(np_program_editor *e, bool redo) {
  const char *action = np_editor_action(e, redo);
  if (!*action)
    return false;
  char done[160], counted[64];
  snprintf(done, sizeof done, "%s %s", redo ? "Redid" : "Undid", action);
  e->draft = redo ? e->draft->next : e->draft->prev;
  draft_size(e, counted, sizeof counted);
  snprintf(e->message, sizeof e->message, "%s. %s.", done, counted);
  return true;
}

static bool slot_memory_matches(const np_program_editor *e) {
  unsigned mask = 1u << np_editor_draft_index(e);
  for (const char *line = e->draft->other_slots; line && *line; line += strcspn(line, "\n") + 1)
    mask |= 1u << (*line - 'A');
  for (int slot = 0; slot < 4; slot++) {
    if (!(mask & (1u << slot))) continue;
    const char *baseline = slot == e->index ? e->baseline : e->slot_baseline[slot];
    char *live = np_progmem_export_text(e->app, slot, NULL);
    bool same = baseline && live && !strcmp(live, baseline);
    free(live);
    if (!same) return false;
  }
  return true;
}

static void remember_program(np_app *app, int index, const np_listing_notes *notes, char slot,
                             int first, int count, bool header, bool tail) {
  bool has_notes = (header && notes->header) || (tail && notes->tail);
  for (const np_listing_note *note = notes->steps; note && !has_notes; note = note->next)
    has_notes = note->slot == slot && note->step >= first && note->step - first < count;
  if (!has_notes && !app->listing_notes) return;
  char *resident = NULL;
  if (has_notes) {
    if (np_progmem_catalog_for(app) == NP_PROGMEM_NO_CATALOG) {
      np_progmem_program *program = malloc(sizeof *program);
      if (program && np_progmem_read(app, program, NULL) >= 0)
        resident = np_progmem_export_text(app, index, program);
      free(program);
    } else {
      resident = np_progmem_export_text(app, index, NULL);
    }
  }
  np_listing_notes_save(app, np_active_model(app), index, resident, notes, slot, first, count,
                        header, tail);
  free(resident);
}

static bool hp41_end(const np_editor_row *row) {
  unsigned op, link, field;
  return sscanf(row->codes, "%2x %2x %2x", &op, &link, &field) == 3 &&
         op >= 0xc0 && op <= 0xcd && field < 0xf0;
}

static void remember_hp41(np_app *app, const np_editor_draft *draft, int index, const int *targets) {
  int first = 1, program = 0;
  for (int step = 1; step <= draft->count; step++) {
    if (!hp41_end(&draft->row[step - 1])) continue;
    int target = targets ? targets[program] : index + program;
    if (target < 0 && program == 0) target = index; /* an empty permanent END */
    if (target >= 0)
      remember_program(app, target, &draft->notes, 0, first, step - first + 1,
                       program == 0, step == draft->count ||
                       (targets && targets[program + 1] < 0));
    program++;
    first = step + 1;
  }
}

static void remember_draft(np_program_editor *e) {
  const np_editor_draft *d = e->draft;
  if (e->kind == NP_PROGMEM_HP41_CATALOG) {
    remember_hp41(e->app, d, e->index, NULL);
  } else if (e->kind == NP_PROGMEM_HP95C_SLOTS) {
    unsigned slots = 1u << (d->slot - 'A');
    for (const char *line = d->other_slots; line && *line; line += strcspn(line, "\n") + 1)
      slots |= 1u << (*line - 'A');
    for (char slot = 'A'; slot <= 'D'; slot++)
      if (slots & (1u << (slot - 'A')))
        remember_program(e->app, slot - 'A', &d->notes, slot, 1, NP_PROG_MAX_STEPS,
                         slot == d->slot, slot == d->last_slot);
  } else {
    remember_program(e->app, 0, &d->notes, 0, 1, d->count, true, true);
  }
}

void np_editor_remember_library(np_app *app, const char *text, const np_program *listing, int index) {
  np_listing_notes source = {0}, notes = {0};
  char error[128];
  if (!listing) {
    np_program_editor editor = {.app = app, .kind = NP_PROGMEM_HP41_CATALOG};
    np_editor_draft draft = {0};
    if (read_draft(&editor, &draft, text, true))
      remember_hp41(app, &draft, index, NULL);
    clear_draft(&draft);
    return;
  }
  bool ok = np_listing_notes_read(&source, text, error, sizeof error);
  if (np_progmem_catalog_for(app) == NP_PROGMEM_HP41_CATALOG) {
    if (ok && np_listing_notes_finish(&notes, &source))
      remember_program(app, index, &notes, 0, 1, 0, true, true);
    np_listing_notes_free(&notes);
    np_listing_notes_free(&source);
    return;
  }
  int steps[4] = {0};
  char first = 0, last = 0;
  bool slots = np_progmem_catalog_for(app) == NP_PROGMEM_HP95C_SLOTS;
  if (slots) {
    last = 'A';
    for (int i = 0; i < listing->count; i++)
      if (listing->step[i].program) {
        last = listing->step[i].program;
        break;
      }
  }
  for (int i = 0; ok && i < listing->count; i++) {
    const np_prog_step *step = &listing->step[i];
    if (slots && step->program) last = step->program;
    if (!first) first = last;
    ok = np_listing_notes_map(&notes, &source, step->line, last, ++steps[last ? last - 'A' : 0]);
  }
  if (ok && np_listing_notes_finish(&notes, &source)) {
    for (int i = 0; i < (slots ? 4 : 1); i++) {
      char slot = slots ? 'A' + i : 0;
      if (steps[i])
        remember_program(app, i, &notes, slot, 1, steps[i], first == slot, last == slot);
    }
  }
  np_listing_notes_free(&notes);
  np_listing_notes_free(&source);
}

static bool apply_draft(np_program_editor *e, const char *snapshot) {
  if (!e->draft || !e->app || !e->app->kml || strcmp(e->model, np_firmware_listing_model(e->app)))
    return false;
  if (e->draft->new_program || e->draft->import_by_name) {
    char *text = np_editor_export(e);
    uint8_t bytes[8192];
    size_t n = text ? np_hp41_assemble_editor(text, bytes, sizeof bytes, e->message,
                                             sizeof e->message) : 0;
    free(text);
    int index = e->index;
    if (!n)
      return false;
    if (e->draft->import_by_name) {
      int targets[8192 / 3 + 2];
      for (size_t i = 0; i < sizeof targets / sizeof *targets; i++) targets[i] = -1;
      if (!np_hp41_import_listing(e->app, bytes, n, &index, targets, e->message, sizeof e->message))
        return false;
      remember_hp41(e->app, e->draft, index, targets);
    } else {
      index = np_progmem_catalog(e->app, NULL, 0);
      if (!np_hp41_append_program(e->app, bytes, n, true, e->message, sizeof e->message))
        return false;
      remember_hp41(e->app, e->draft, index, NULL);
    }
    return np_editor_open(e, e->app, index);
  }
  if (e->kind == NP_PROGMEM_NO_CATALOG) {
    e->snapshot_retained = false;
    np_progmem_program *p = malloc(sizeof *p);
    bool ok = p && parse_keyboard_draft(e, e->draft, p, e->message, sizeof e->message);
    if (ok) {
      np_progmem_report r;
      ok = np_progmem_apply(e->app, p, snapshot, &r) == NP_PROG_OK;
      e->snapshot_retained = r.snapshot_retained;
      snprintf(e->message, sizeof e->message, "%s", r.message);
    }
    free(p);
    if (!ok)
      return false;
  } else {
    if (e->draft->display_only)
      return fail(e, "Import a complete PROG listing to replace display-only words.");
    bool same;
    if (e->kind == NP_PROGMEM_HP95C_SLOTS) {
      same = slot_memory_matches(e);
    } else {
      char *live = e->baseline_is_view ? np_progmem_view(e->app, e->index)
                                       : np_progmem_export_text(e->app, e->index, NULL);
      same = e->baseline ? live && !strcmp(live, e->baseline) :
             e->kind == NP_PROGMEM_HP41_CATALOG && !np_progmem_catalog(e->app, NULL, 0);
      free(live);
    }
    if (!same)
      return fail(e, "Program changed on the calculator. Reload before applying.");
    char *text = np_editor_export(e);
    int target = np_editor_draft_index(e);
    bool ok;
    if (e->draft->other_slots) {
      np_listing_text batch = {0};
      ok = text && np_listing_append(&batch, "%s%s", text, e->draft->other_slots) &&
           np_progmem_apply_slots(e->app, target, batch.s, e->draft->count == 0, e->message,
                                  sizeof e->message);
      free(batch.s);
    } else
      ok = text && np_progmem_import_catalog(e->app, target, text, e->message, sizeof e->message);
    free(text);
    if (!ok)
      return false;
  }
  remember_draft(e);
  return np_editor_open(e, e->app, np_editor_draft_index(e));
}

void np_editor_mark_error(np_program_editor *e) {
  static const char prefix[] = "Error: ";
  if (!e->message[0]) {
    snprintf(e->message, sizeof e->message, "Error: Could not apply this program.");
  } else if (strncmp(e->message, prefix, sizeof prefix - 1)) {
    size_t length = strlen(e->message) + 1;
    if (length > sizeof e->message - sizeof prefix + 1)
      length = sizeof e->message - sizeof prefix + 1;
    memmove(e->message + sizeof prefix - 1, e->message, length);
    memcpy(e->message, prefix, sizeof prefix - 1);
    e->message[sizeof e->message - 1] = 0;
  }
}

bool np_editor_apply(np_program_editor *e, const char *snapshot) {
  e->message[0] = 0;
  if (apply_draft(e, snapshot)) return true;
  np_editor_mark_error(e);
  return false;
}

bool np_editor_convert(np_program_editor *e, const char *text) {
  e->message[0] = 0;
  if (np_editor_import_text(e, text)) return true;
  np_editor_mark_error(e);
  return false;
}

char *np_editor_command(np_program_editor *e, np_app *app, const char *cmd, int at,
                        const char *value) {
  /* A board key can change the running model before the UI gets to ask.
     This query uses only the captured draft and never accesses the app. */
  if (!strcmp(cmd, "unapplied"))
    return strdup(np_editor_has_edits(e) ? "yes" : "no");
  if (!strcmp(cmd, "message"))
    return strdup(e->message);
  if (!strcmp(cmd, "errors"))
    return strdup(np_editor_errors(e));
  bool ok = false;
  if (!strcmp(cmd, "open"))
    ok = np_editor_open(e, app, at);
  else if (e->app != app || !app || !app->kml || strcmp(e->model, np_firmware_listing_model(app))) {
    if (!strcmp(cmd, "apply") || !strcmp(cmd, "convert-text")) {
      fail(e, "The calculator changed. Reload before applying.");
      np_editor_mark_error(e);
    }
    return NULL;
  }
  else if (!strcmp(cmd, "index") || !strcmp(cmd, "draft-index")) {
    char index[24];
    snprintf(index, sizeof index, "%d", !strcmp(cmd, "index") ? e->index : np_editor_draft_index(e));
    return strdup(index);
  } else if (!strcmp(cmd, "new-name"))
    return strdup(np_editor_new_name(e));
  else if (!strcmp(cmd, "import-by-name"))
    return strdup(e->draft && e->draft->import_by_name ? "yes" : "no");
  else if (!strcmp(cmd, "new"))
    ok = np_editor_new_program(e, value);
  else if (!strcmp(cmd, "numbers")) {
    np_listing_text list = {0};
    for (int i = 0; e->draft && i < e->draft->count; i++) {
      char number[24];
      np_editor_step_number(e, i, number, sizeof number);
      np_listing_append(&list, "%s\n", number);
    }
    return list.s ? list.s : strdup("");
  } else if (!strcmp(cmd, "choices"))
    return rows_text(&e->choices);
  else if (!strcmp(cmd, "export") || !strcmp(cmd, "edit-text")) {
    char *text = np_editor_export_file(e);
    if (!text)
      fail(e, np_editor_unread_message(e));
    return text;
  }
  else if (!strcmp(cmd, "formats")) {
    np_program_format list[NP_PROGRAM_FORMATS];
    int count = np_program_formats(np_firmware_listing_model(app), list);
    np_listing_text text = {0};
    for (int i = 0; i < count; i++)
      np_listing_append(&text, "%s\t%s\t%s\t%d\n", list[i].id, list[i].label, list[i].extension,
                        list[i].utf16);
    return text.s;
  } else if (!strcmp(cmd, "export-as"))
    return np_editor_export_as(e, value);
  else if (!strcmp(cmd, "export-edited-as")) {
    /* The value is the format, a line break and the typed text. */
    char format[16] = "";
    size_t length = value ? strcspn(value, "\n") : 0;
    if (!value || !value[length] || length >= sizeof format)
      return NULL;
    memcpy(format, value, length);
    return np_editor_export_edited_as(e, format, value + length + 1);
  }
  else if (!strcmp(cmd, "export-edited-text"))
    return np_editor_export_edited_text(e, value);
  else if (!strcmp(cmd, "undo-label"))
    return strdup(np_editor_action(e, false));
  else if (!strcmp(cmd, "redo-label"))
    return strdup(np_editor_action(e, true));
  else if (!strcmp(cmd, "import"))
    ok = np_editor_import(e, value);
  else if (!strcmp(cmd, "convert-text"))
    ok = np_editor_convert(e, value);
  else if (!strcmp(cmd, "apply"))
    ok = np_editor_apply(e, value);
  else if (!strcmp(cmd, "undo") || !strcmp(cmd, "redo"))
    ok = np_editor_history(e, !strcmp(cmd, "redo"));
  else
    ok = np_editor_edit(e, cmd, at, value);
  return ok ? rows_text(e->draft) : NULL;
}

static bool path_ends_raw(const char *path) {
  const char *dot = path ? strrchr(path, '.') : NULL;
  return dot && !strcasecmp(dot, ".raw");
}

static bool make_snapshot_path(char *path, size_t size) {
#ifdef _WIN32
  char dir[MAX_PATH];
  DWORD n = GetTempPathA(sizeof dir, dir);
  if (!n || n >= sizeof dir || !GetTempFileNameA(dir, "npm", 0, path))
    return false;
  return true;
#else
  if (size < 20)
    return false;
  snprintf(path, size, "/tmp/np-prog-XXXXXX");
  int fd = mkstemp(path);
  if (fd < 0)
    return false;
  close(fd);
  return true;
#endif
}

/* A read of fixed-size program memory includes every cleared step. Compare
   short listings without that padding, retaining any notes on those steps. */
static char *startup_listing(const np_program_editor *e) {
  if (!e->draft) return NULL;
  np_editor_draft d = *e->draft;
  d.count = steps_before_filler(e, &d);
  return export_v1(e, &d);
}

bool np_program_file_load(np_app *a, const char *path, bool *changed, char *message, size_t size) {
  if (changed) *changed = false;
  if (message && size)
    message[0] = 0;
  if (!a) {
    if (message && size)
      snprintf(message, size, "No calculator is open.");
    return false;
  }
  if (!(np_capabilities(a) & NP_CAP_PROGRAM_MEMORY)) {
    if (message && size)
      snprintf(message, size, "This calculator cannot load a program file.");
    return false;
  }
  if (!path || !*path) {
    if (message && size)
      snprintf(message, size, "The program file name is empty.");
    return false;
  }
  if ((np_capabilities(a) & NP_CAP_HP41) && path_ends_raw(path))
    return np_hp41_startup_raw(a, path, changed, message, size);

  FILE *f = fopen(path, "rb");
  if (!f) {
    if (message && size)
      snprintf(message, size, "Cannot read the program file.");
    return false;
  }
  if (fseek(f, 0, SEEK_END)) {
    fclose(f);
    if (message && size)
      snprintf(message, size, "Cannot read the program file.");
    return false;
  }
  long n = ftell(f);
  if (n < 0 || n > 262144) {
    fclose(f);
    if (message && size)
      snprintf(message, size, n > 262144 ? "Cannot read the UTF-8 listing."
                                         : "Cannot read the program file.");
    return false;
  }
  rewind(f);
  unsigned char *bytes = malloc((size_t)n + 1);
  if (!bytes || fread(bytes, 1, (size_t)n, f) != (size_t)n) {
    free(bytes);
    fclose(f);
    if (message && size)
      snprintf(message, size, "Cannot read the program file.");
    return false;
  }
  fclose(f);
  char error[256] = "";
  char *listing = np_listing_decode(bytes, (size_t)n, error, sizeof error);
  free(bytes);
  if (!listing) {
    if (message && size)
      snprintf(message, size, "%s", error[0] ? error : "Cannot read the UTF-8 listing.");
    return false;
  }

  np_program_editor editor = {0};
  bool ok = np_editor_open(&editor, a, 0);
  char *before = changed && ok ? startup_listing(&editor) : NULL;
  if (ok)
    ok = np_editor_import(&editor, listing);
  free(listing);
  /* Clearing a program is an editor action. An empty startup file must
     never clear the saved calculator, even if the file has a header. */
  if (ok && !editor.draft->count && !(editor.draft->other_slots && *editor.draft->other_slots))
    ok = fail(&editor, "Invalid listing.");
  if (before) {
    char *after = ok ? startup_listing(&editor) : NULL;
    bool same = after && !strcmp(before, after);
    free(before);
    free(after);
    if (same) {
      np_editor_close(&editor);
      return true;
    }
  }
  char snapshot[4096] = "";
  if (ok && editor.kind == NP_PROGMEM_NO_CATALOG && !make_snapshot_path(snapshot, sizeof snapshot)) {
    ok = false;
    snprintf(editor.message, sizeof editor.message, "Could not create a recovery snapshot.");
  }
  if (ok)
    ok = np_editor_apply(&editor, snapshot);
  if (changed) *changed = ok;
  if (snapshot[0] && !editor.snapshot_retained)
    remove(snapshot);
  if (message && size)
    snprintf(message, size, "%s", editor.message[0] ? editor.message
                                                    : (ok ? "Program loaded." : "The program could not be loaded."));
  np_editor_close(&editor);
  return ok;
}
