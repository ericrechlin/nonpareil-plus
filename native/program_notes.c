/* SPDX-License-Identifier: GPL-2.0-or-later */
#include "program_listing.h"
#include "app.h"
#include "sha-256.h"
#include <ctype.h>
#include <libxml/tree.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <strings.h>

void np_listing_notes_free(np_listing_notes *notes) {
  while (notes->steps) {
    np_listing_note *step = notes->steps;
    notes->steps = step->next;
    free(step->before);
    free(step->inline_text);
    free(step);
  }
  free(notes->header);
  free(notes->tail);
  *notes = (np_listing_notes){0};
}

static bool add_note(np_listing_notes *notes, char slot, int step,
                     const char *before, const char *inline_text) {
  if (!before && !inline_text) return true;
  np_listing_note *entry = calloc(1, sizeof *entry);
  if (!entry) return false;
  entry->before = before ? strdup(before) : NULL;
  entry->inline_text = inline_text ? strdup(inline_text) : NULL;
  if ((before && !entry->before) || (inline_text && !entry->inline_text)) {
    free(entry->before);
    free(entry->inline_text);
    free(entry);
    return false;
  }
  entry->slot = slot;
  entry->step = step;
  entry->next = notes->steps;
  notes->steps = entry;
  return true;
}

static char *inline_start(char *line) {
  bool quoted = false;
  for (char *p = line; *p; p++) {
    if (quoted && *p == '\\' && p[1]) {
      p++;
      continue;
    }
    if (*p == '"') quoted = !quoted;
    if (!quoted && p > line && isspace((unsigned char)p[-1]) &&
        (*p == ';' || (*p == '#' && isspace((unsigned char)p[1]))))
      return p + 1 + strspn(p + 1, " \t");
  }
  return NULL;
}

bool np_listing_notes_read(np_listing_notes *notes, const char *text, char *error, size_t size) {
  char *copy = strdup(text);
  if (!copy) return false;
  np_listing_text header = {0}, pending = {0};
  uint32_t fields = 0;
  bool ok = true, started = false;
  const char *first = np_listing_first_code(text);
  const char *count = !strncmp(first, "PROG", 4) && isspace((unsigned char)first[4])
                          ? first + 4 + strspn(first + 4, " \t\n") : NULL;
  int legacy_header = 0;
  for (const char *p = text; count && p <= count; p++)
    legacy_header += p == count || *p == '\n';
  int number = 0;
  for (char *line = copy; line && ok;) {
    char *next = strchr(line, '\n');
    if (next) *next++ = 0;
    number++;
    char *s = line + strspn(line, " \t");
    line = next;
    if (!*s) continue;
    bool comment = np_listing_hash_comment(s) || *s == ';';
    char *field = comment ? s + 1 + strspn(s + 1, " \t") : s;
    if (!strncasecmp(field, "model:", 6) ||
        (comment && (!strcmp(s, NP_LISTING_MARKER) || !strncasecmp(field, "slot:", 5))))
      continue;
    if (legacy_header && (number <= legacy_header ? !comment : !strcmp(s, "END"))) continue;
    if (*s == '#' && (!strncmp(field, "card:", 5) || !strncmp(field, "card.", 5))) {
      np_listing_text card = {0};
      ok = np_listing_append(&card, "# %s", field) && np_listing_card_field(&header, card.s, &fields);
      free(card.s);
      if (!ok) snprintf(error, size, "Line %d: invalid, duplicate or unknown HP-65 card field.", number);
    } else if (((!comment || !started) &&
                (!strncasecmp(field, "title:", 6) || !strncasecmp(field, "source:", 7))) ||
               (comment && (!strncmp(field, "keyboard-statistics:", 20) ||
                            !strncmp(field, "indirect-index-max:", 19)))) {
      ok = np_listing_append(&header, "# %s\n", field);
    } else if (comment) {
      ok = np_listing_append(&pending, "# %s\n", field);
    } else {
      started = true;
      const char *inline_text = inline_start(s);
      if (inline_text && !*inline_text) inline_text = NULL;
      ok = add_note(notes, 0, number, pending.s, inline_text);
      free(pending.s);
      pending = (np_listing_text){0};
    }
  }
  free(copy);
  ok = ok && np_listing_hp65_legacy_notes(text, &header, error, size);
  notes->header = header.s;
  notes->tail = pending.s;
  return ok;
}

bool np_listing_notes_map(np_listing_notes *output, np_listing_notes *source, int line, char slot, int step) {
  for (np_listing_note *note = source->steps; note; note = note->next) {
    if (note->step != line || line <= 0) continue;
    if (!add_note(output, slot, step, note->before, note->inline_text)) return false;
    note->step = 0;
    break;
  }
  return true;
}

static bool copy_text(char **out, const char *text) {
  return !text || (*out = strdup(text)) != NULL;
}

bool np_listing_notes_finish(np_listing_notes *output, np_listing_notes *source) {
  np_listing_note *ordered = NULL;
  while (source->steps) {
    np_listing_note *note = source->steps;
    source->steps = note->next;
    note->next = ordered;
    ordered = note;
  }
  source->steps = ordered;
  np_listing_text tail = {0};
  bool ok = copy_text(&output->header, source->header);
  for (const np_listing_note *note = ordered; note && ok; note = note->next) {
    if (!note->step) continue;
    if (note->before) ok = np_listing_append(&tail, "%s", note->before);
    if (ok && note->inline_text) ok = np_listing_append(&tail, "# %s\n", note->inline_text);
  }
  if (ok && source->tail) ok = np_listing_append(&tail, "%s", source->tail);
  output->tail = tail.s;
  return ok;
}

bool np_listing_notes_edit(np_listing_notes *output, const np_listing_notes *source, char slot,
                           int step, int delta, bool changed) {
  for (const np_listing_note *note = source->steps; note; note = note->next) {
    int position = note->step;
    if (note->slot == slot) {
      if (position == step && changed && delta <= 0) continue;
      if (position >= step) position += delta;
    }
    if (!add_note(output, note->slot, position, note->before, note->inline_text)) return false;
  }
  return copy_text(&output->header, source->header) && copy_text(&output->tail, source->tail);
}

const np_listing_note *np_listing_note_at(const np_listing_notes *notes, char slot, int step) {
  for (const np_listing_note *note = notes->steps; note; note = note->next) {
    if (note->slot == slot && note->step == step) return note;
  }
  return NULL;
}

static bool same_text(const char *a, const char *b) {
  return !strcmp(a ? a : "", b ? b : "");
}

bool np_listing_notes_equal(const np_listing_notes *left, const np_listing_notes *right) {
  if (!same_text(left->header, right->header) || !same_text(left->tail, right->tail)) return false;
  int count = 0;
  for (const np_listing_note *note = left->steps; note; note = note->next) {
    const np_listing_note *other = np_listing_note_at(right, note->slot, note->step);
    if (!other || !same_text(note->before, other->before) ||
        !same_text(note->inline_text, other->inline_text)) return false;
    count++;
  }
  for (const np_listing_note *note = right->steps; note; note = note->next) count--;
  return !count;
}

bool np_listing_note_write(np_listing_text *text, const np_listing_notes *notes, char slot, int step,
                           bool inline_note) {
  const np_listing_note *note = np_listing_note_at(notes, slot, step);
  if (!note) return true;
  if (!inline_note)
    return !note->before || np_listing_append(text, "%s", note->before);
  if (!note->inline_text) return true;
  text->s[--text->used] = 0; /* replace the instruction's newline */
  return np_listing_append(text, "  # %s\n", note->inline_text);
}

static bool property_is(xmlNode *node, const char *name, const char *value) {
  xmlChar *property = xmlGetProp(node, BAD_CAST name);
  bool match = property && !strcmp((char *)property, value);
  xmlFree(property);
  return match;
}

static void fingerprint(const char *resident, char hex[65]) {
  uint8_t hash[32];
  calc_sha_256(hash, resident, strlen(resident));
  for (int i = 0; i < 32; i++)
    snprintf(hex + 2 * i, 3, "%02x", hash[i]);
}

static bool comment_lines(const char *text) {
  for (const char *line = text; line && *line;) {
    const char *end = strchr(line, '\n');
    if (*line != '#' || !end) return false;
    line = end + 1;
  }
  return true;
}

void np_listing_notes_save(np_app *app, const char *model, int index, const char *resident,
                           const np_listing_notes *notes, char slot, int first, int count,
                           bool header, bool tail) {
  char number[16];
  snprintf(number, sizeof number, "%d", index);
  if (app->listing_notes) {
    for (xmlNode *n = app->listing_notes->children, *next; n; n = next) {
      next = n->next;
      if (property_is(n, "model", model) && property_is(n, "program", number)) {
        xmlUnlinkNode(n);
        xmlFreeNode(n);
        app->dirty = true;
      }
    }
  }
  if (!resident) return;
  xmlNode *program = xmlNewNode(NULL, BAD_CAST "listing");
  if (!program) return;
  if (header && notes->header) xmlNewProp(program, BAD_CAST "header", BAD_CAST notes->header);
  if (tail && notes->tail) xmlNewProp(program, BAD_CAST "tail", BAD_CAST notes->tail);
  for (const np_listing_note *note = notes->steps; note; note = note->next) {
    if (note->slot != slot || note->step < first || note->step - first >= count) continue;
    xmlNode *step = xmlNewChild(program, NULL, BAD_CAST "step", NULL);
    if (!step) continue;
    char position[16];
    snprintf(position, sizeof position, "%d", note->step - first + 1);
    xmlNewProp(step, BAD_CAST "number", BAD_CAST position);
    if (note->before) xmlNewProp(step, BAD_CAST "before", BAD_CAST note->before);
    if (note->inline_text) xmlNewProp(step, BAD_CAST "inline", BAD_CAST note->inline_text);
  }
  if (!program->properties && !program->children) {
    xmlFreeNode(program);
    return;
  }
  if (!app->listing_notes)
    app->listing_notes = xmlNewNode(NULL, BAD_CAST "listing-notes");
  if (!app->listing_notes) {
    xmlFreeNode(program);
    return;
  }
  char hex[65];
  fingerprint(resident, hex);
  xmlNewProp(program, BAD_CAST "model", BAD_CAST model);
  xmlNewProp(program, BAD_CAST "program", BAD_CAST number);
  xmlNewProp(program, BAD_CAST "sha256", BAD_CAST hex);
  xmlAddChild(app->listing_notes, program);
  app->dirty = true;
}

bool np_listing_notes_open(np_app *app, const char *model, int index, const char *resident,
                           np_listing_notes *notes, char slot) {
  if (!app->listing_notes || !resident) return true;
  char hex[65], number[16];
  fingerprint(resident, hex);
  snprintf(number, sizeof number, "%d", index);
  xmlNode *program = NULL;
  for (xmlNode *n = app->listing_notes->children; n; n = n->next) {
    if (!property_is(n, "model", model) || !property_is(n, "sha256", hex)) continue;
    if (property_is(n, "program", number)) {
      program = n;
      break;
    }
    /* A different HP-41 program can have been inserted above this one. */
    if (!program && !strncmp(model, "41", 2)) program = n;
  }
  if (!program) return true;
  xmlChar *before = xmlGetProp(program, BAD_CAST "header");
  xmlChar *tail = xmlGetProp(program, BAD_CAST "tail");
  bool ok = copy_text(&notes->header, comment_lines((char *)before) ? (char *)before : NULL) &&
            copy_text(&notes->tail, comment_lines((char *)tail) ? (char *)tail : NULL);
  xmlFree(before);
  xmlFree(tail);
  for (xmlNode *n = program->children; n && ok; n = n->next) {
    xmlChar *position = xmlGetProp(n, BAD_CAST "number");
    if (!position) continue;
    char *end;
    long step = strtol((char *)position, &end, 10);
    if (!*end && step > 0 && step <= 8192) {
      before = xmlGetProp(n, BAD_CAST "before");
      xmlChar *inline_text = xmlGetProp(n, BAD_CAST "inline");
      ok = add_note(notes, slot, (int)step,
                    comment_lines((char *)before) ? (char *)before : NULL,
                    inline_text && !strpbrk((char *)inline_text, "\r\n") ? (char *)inline_text : NULL);
      xmlFree(before);
      xmlFree(inline_text);
    }
    xmlFree(position);
  }
  return ok;
}
