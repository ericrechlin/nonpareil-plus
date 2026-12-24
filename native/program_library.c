/* SPDX-License-Identifier: GPL-2.0-or-later */
/* Program Library (native/program_library.h). */
#include "program_library.h"
#include "program_listing.h"
#include "program_editor.h"
#include "firmware.h"
#include "panamatik.h"
#include "program_memory.h"
#include "program_translation_codes.h"
#include "program_translate.h"
#include "program_translation_25_29c.inc"
#include "sha-256.h"
#include <ctype.h>
#include "hp41_program.h"
#include "hp41_listing.h"
#include "hp41_card.h"
#include "hp65_card.h"
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <libxml/parser.h>

/* The Teenix and community books and the HP Users' Library books. */
enum { MAX_BOOKS = 256, MAX_PROGRAMS = 8192, MAX_MANIFEST = 8 * 1024 * 1024, MAX_NOTE = 4096,
       MAX_LISTING = 256 * 1024 };

struct np_program_library {
  char directory[4096];
  size_t books, count;
  np_program_book book[MAX_BOOKS];
  np_program_entry *entries;
  char **notes;
};

static unsigned char *read_all(const char *path, size_t limit, size_t *size) {
  FILE *f = fopen(path, "rb");
  if (!f) return NULL;
  unsigned char *data = NULL;
  if (!fseek(f, 0, SEEK_END)) {
    long n = ftell(f);
    if (n > 0 && (size_t)n <= limit && !fseek(f, 0, SEEK_SET) && (data = malloc((size_t)n + 1))) {
      if (fread(data, 1, (size_t)n, f) == (size_t)n) { data[n] = 0; *size = (size_t)n; }
      else { free(data); data = NULL; }
    }
  }
  fclose(f);
  return data;
}

/* An attribute into a fixed field; false when missing (unless optional) or too long. */
static bool attr(xmlNode *n, const char *name, char *out, size_t size, bool optional) {
  xmlChar *v = xmlGetProp(n, BAD_CAST name);
  if (!v) { out[0] = 0; return optional; }
  size_t len = strlen((char *)v);
  bool ok = len < size;
  if (ok) memcpy(out, v, len + 1);
  xmlFree(v);
  return ok;
}

static bool only_attrs(xmlNode *n, const char *names) {
  if (n->ns || n->nsDef) return false;
  for (xmlAttr *a = n->properties; a; a = a->next) {
    char token[48];
    if (a->ns || strlen((const char *)a->name) > 40) return false;
    snprintf(token, sizeof token, "|%s|", (const char *)a->name);
    if (!strstr(names, token)) return false;
  }
  return true;
}

static bool ignorable(xmlNode *n) {
  return n->type == XML_COMMENT_NODE || (n->type == XML_TEXT_NODE && xmlIsBlankNode(n));
}

/* Relative, forward slashes, no empty, "." or ".." component. */
static bool safe_relative(const char *p) {
  if (!*p || *p == '/' || strchr(p, '\\') || strchr(p, ':')) return false;
  for (const char *c = p; *c;) {
    size_t n = strcspn(c, "/");
    if (!n || (n == 1 && c[0] == '.') || (n == 2 && c[0] == '.' && c[1] == '.')) return false;
    for (size_t i = 0; i < n; i++) if ((unsigned char)c[i] < 32) return false;
    c += n;
    if (*c == '/') c++;
  }
  return true;
}

static bool hex64(const char *s) {
  if (strlen(s) != 64) return false;
  for (int i = 0; i < 64; i++) if (!strchr("0123456789abcdef", s[i])) return false;
  return true;
}

static bool leaf_text(xmlNode *n, char **out) {
  for (xmlNode *c = n->children; c; c = c->next)
    if (c->type != XML_TEXT_NODE && c->type != XML_CDATA_SECTION_NODE) return false;
  xmlChar *v = xmlNodeGetContent(n);
  if (!v) return false;
  size_t len = strlen((char *)v);
  bool ok = len > 0 && len < MAX_NOTE && (*out = malloc(len + 1));
  if (ok) memcpy(*out, v, len + 1);
  xmlFree(v);
  return ok;
}

/* HP's remark on a listing as printed (126): carried on the title, shown
   as a remark rather than in the name. */
static const char AS_PRINTED[] = " (as printed by HP)";

static bool revision(const char *s) {
  size_t n = strlen(s);
  if (!n || n > 3) return false;
  for (size_t i = 0; i < n; i++) if (!isalnum((unsigned char)s[i])) return false;
  return true;
}

bool np_program_entry_hp41(const np_program_entry *entry) {
  return entry && (!strcmp(entry->format, "hp41") || !strcmp(entry->format, "raw"));
}

bool np_program_entry_hp75(const np_program_entry *entry) {
  return entry && (!strcmp(entry->format, "hp75") || !strcmp(entry->format, "hp75raw"));
}

bool np_program_entry_hp75_raw(const np_program_entry *entry) {
  return entry && !strcmp(entry->format, "hp75raw");
}

static bool parse_program(np_program_library *lib, xmlNode *n, unsigned book) {
  if (lib->count == MAX_PROGRAMS || !only_attrs(n, "|model|title|file|sha256|page|rev|format|size|modules|bytes|steps|name|")) return false;
  np_program_entry *e = &lib->entries[lib->count];
  memset(e, 0, sizeof *e);
  e->book = book;
  e->note = "";
  if (!attr(n, "model", e->model, sizeof e->model, false) || !attr(n, "title", e->title, sizeof e->title, false) ||
      !attr(n, "file", e->file, sizeof e->file, false) || !attr(n, "sha256", e->sha256, sizeof e->sha256, false) ||
      !attr(n, "page", e->page, sizeof e->page, true) || !attr(n, "rev", e->rev, sizeof e->rev, true) ||
      !attr(n, "format", e->format, sizeof e->format, true) || !attr(n, "size", e->size, sizeof e->size, true) ||
      !attr(n, "modules", e->modules, sizeof e->modules, true) || !*e->model || !*e->title ||
      !safe_relative(e->file) || !hex64(e->sha256) || (*e->rev && !revision(e->rev)))
    return false;
  if (!*e->format) snprintf(e->format, sizeof e->format, "listing");
  if (strcmp(e->format, "listing") && !np_program_entry_hp41(e) && !np_program_entry_hp75(e))
    return false;
  if (np_program_entry_hp75(e) != !strcmp(e->model, "75c") || !attr(n, "name", e->name, sizeof e->name, true) ||
      np_program_entry_hp75(e) != (*e->name != 0))
    return false;
  if ((*e->size || *e->modules) && !np_program_entry_hp41(e))
    return false;
  for (const char *c = e->size; *c; c++) if (*c < '0' || *c > '9') return false;
  char bytes[8];
  if (!attr(n, "bytes", bytes, sizeof bytes, true)) return false;
  if (*bytes) {
    if (!np_program_entry_hp41(e) && !np_program_entry_hp75_raw(e))
      return false;
    for (const char *c = bytes; *c; c++) if (*c < '0' || *c > '9') return false;
    e->bytes = (unsigned)atoi(bytes);
  }
  /* Listing-only step count: the stored steps the frontends
     list. A raw entry counts bytes, not steps. */
  char steps[8];
  if (!attr(n, "steps", steps, sizeof steps, true)) return false;
  if (*steps) {
    if (strcmp(e->format, "listing") && strcmp(e->format, "hp75")) return false;
    for (const char *c = steps; *c; c++) if (*c < '0' || *c > '9') return false;
    e->steps = (unsigned)atoi(steps);
  }
  size_t title = strlen(e->title), tail = sizeof AS_PRINTED - 1;
  if (title > tail && !strcmp(e->title + title - tail, AS_PRINTED)) {
    e->title[title - tail] = 0;
    e->as_printed = true;
    if (!*e->title) return false;
  }
  for (xmlNode *c = n->children; c; c = c->next) {
    if (ignorable(c)) continue;
    if (c->type != XML_ELEMENT_NODE || xmlStrcmp(c->name, BAD_CAST "note") || c->properties ||
        lib->notes[lib->count] || !leaf_text(c, &lib->notes[lib->count]))
      return false;
    e->note = lib->notes[lib->count];
  }
  lib->count++;
  return true;
}

static bool parse_book(np_program_library *lib, xmlNode *n) {
  if (lib->books == MAX_BOOKS || !only_attrs(n, "|id|title|part|edition|credit|source|")) return false;
  np_program_book *b = &lib->book[lib->books];
  if (!attr(n, "id", b->id, sizeof b->id, false) || !attr(n, "title", b->title, sizeof b->title, false) ||
      !attr(n, "part", b->part, sizeof b->part, true) || !attr(n, "edition", b->edition, sizeof b->edition, true) ||
      !attr(n, "credit", b->credit, sizeof b->credit, true) || !attr(n, "source", b->source, sizeof b->source, true) ||
      !*b->id || !*b->title)
    return false;
  unsigned index = (unsigned)lib->books++;
  for (xmlNode *c = n->children; c; c = c->next) {
    if (ignorable(c)) continue;
    if (c->type != XML_ELEMENT_NODE || xmlStrcmp(c->name, BAD_CAST "program") || !parse_program(lib, c, index))
      return false;
  }
  return true;
}

void np_program_library_close(np_program_library *lib) {
  if (!lib) return;
  if (lib->notes) for (size_t i = 0; i < MAX_PROGRAMS; i++) free(lib->notes[i]);
  free(lib->notes);
  free(lib->entries);
  free(lib);
}

np_program_library *np_program_library_open(const char *manifest_path) {
  if (!manifest_path) return NULL;
  size_t size = 0;
  unsigned char *text = read_all(manifest_path, MAX_MANIFEST, &size);
  if (!text) return NULL;
  xmlDoc *doc = xmlReadMemory((const char *)text, (int)size, manifest_path, NULL,
                              XML_PARSE_NONET | XML_PARSE_NOERROR | XML_PARSE_NOWARNING);
  free(text);
  if (!doc) return NULL;
  np_program_library *lib = calloc(1, sizeof *lib);
  bool ok = lib && (lib->entries = calloc(MAX_PROGRAMS, sizeof *lib->entries)) &&
            (lib->notes = calloc(MAX_PROGRAMS, sizeof *lib->notes));
  xmlNode *root = xmlDocGetRootElement(doc);
  ok = ok && !doc->intSubset && !doc->extSubset && root && !xmlStrcmp(root->name, BAD_CAST "program-library") &&
       only_attrs(root, "|version|");
  if (ok) {
    xmlChar *version = xmlGetProp(root, BAD_CAST "version");
    ok = version && !xmlStrcmp(version, BAD_CAST "1");
    xmlFree(version);
  }
  for (xmlNode *n = ok ? root->children : NULL; ok && n; n = n->next) {
    if (ignorable(n)) continue;
    ok = n->type == XML_ELEMENT_NODE && !xmlStrcmp(n->name, BAD_CAST "book") && parse_book(lib, n);
  }
  xmlFreeDoc(doc);
  if (ok) {
    /* The directory part of the manifest path, separator included. */
    size_t cut = 0;
    for (size_t i = 0; manifest_path[i]; i++)
      if (manifest_path[i] == '/' || manifest_path[i] == '\\') cut = i + 1;
    ok = cut < sizeof lib->directory;
    if (ok) { memcpy(lib->directory, manifest_path, cut); lib->directory[cut] = 0; }
  }
  if (!ok) { np_program_library_close(lib); return NULL; }
  return lib;
}

size_t np_program_library_books(const np_program_library *lib) { return lib ? lib->books : 0; }
const np_program_book *np_program_library_book(const np_program_library *lib, size_t i) {
  return lib && i < lib->books ? &lib->book[i] : NULL;
}
size_t np_program_library_count(const np_program_library *lib) { return lib ? lib->count : 0; }
const np_program_entry *np_program_library_entry(const np_program_library *lib, size_t i) {
  return lib && i < lib->count ? &lib->entries[i] : NULL;
}

static bool hp41_model(const char *model) {
  return !strcmp(model, "41c") || !strcmp(model, "41cv") || !strcmp(model, "41cx");
}

bool np_program_library_model_supported(const char *model) {
  return model && (np_program_model_supported(model) || hp41_model(model) || !strcmp(model, "65") ||
                   !strcmp(model, "75c"));
}

bool np_program_library_offers(const np_program_library *lib, size_t i, const char *model) {
  const np_program_entry *e = np_program_library_entry(lib, i);
  if (!e || !model) return false;
  /* An HP-41 RAW program loads on any HP-41 with the memory for it: the manifest's
     41cv/41cx only records which emulated model its example ran on. */
  if (np_program_entry_hp41(e))
    return hp41_model(model);
  if (np_program_entry_hp75(e))
    return !strcmp(model, "75c");
  return np_program_model_accepts(model, e->model);
}

static bool hp6797(const char *model) {
  return !strcmp(model, "67") || !strcmp(model, "97");
}

bool np_program_library_offers_active(const np_program_library *lib, size_t index, np_app *a) {
  const np_program_entry *entry = np_program_library_entry(lib, index);
  if (!entry || !a || !a->kml) return false;
  return (!np_lp_hp55_without_ram(a->sim) &&
          np_program_library_offers(lib, index, np_firmware_listing_model(a))) ||
         (hp6797(entry->model) && (np_capabilities(a) & NP_CAP_HP41_CARD_READER));
}

/* The registers that hold BYTES on an HP-41: what a shortage of BYTES costs. */
static int registers_for(int bytes) { return bytes > 0 ? (bytes + 6) / 7 : 0; }

/* Appends S to TEXT, whose length is *N; *N never passes SIZE - 1. */
static void append(char *text, size_t size, int *n, const char *s) {
  if (*n < 0 || (size_t)*n >= size) return;
  int w = snprintf(text + *n, size - (size_t)*n, "%s", s);
  if (w > 0) *n += (size_t)w < size - (size_t)*n ? w : (int)(size - (size_t)*n - 1);
}

/* An HP-41 RAW program against the HP-41 as it is (np_hp41_room_for, read for its length). The
   fit is the import's own check (len <= room). What it lacks is said by what could free it: a
   smaller SIZE or removing programs, when the memory could hold it; or nothing, when even an
   empty memory at SIZE 000 could not. The longest text (a 41C with three modules, a 1762-byte
   program) is under 250 characters, np_prog_report's message size. */
static void raw_capacity(const np_program_entry *e, const np_hp41_room *m, bool forty_one_c,
                         np_program_capacity *c) {
  int need = (int)e->bytes, example = atoi(e->size);   /* the SIZE its example sets; "" is 0 */
  c->unit = NP_LIB_BYTES;
  c->need = need;
  c->room = m->room;
  c->lacking = need > m->room ? need - m->room : 0;
  if (c->lacking <= 0) {
    /* It fits. The example's SIZE must then fit too: an HP-41 keeps its data registers above
       the END register and its programs below it, so the registers this import leaves, with
       those already allocated to data, are what SIZE can have. */
    int left = m->room / 7 - m->taken + m->size;
    if (example > left) {
      c->size_lacking = example - left;
      snprintf(c->text, sizeof c->text,
               "Fits now (%d bytes free). Its example sets SIZE %03d, which needs %d more register%s than the "
               "program would leave (SIZE %03d at most): the example may not run as printed.",
               m->room, example, c->size_lacking, c->size_lacking == 1 ? "" : "s", left);
    }
    return;
  }
  int registers = registers_for(c->lacking), freable = m->most - m->room, n;
  snprintf(c->row, sizeof c->row, "needs %d more bytes", c->lacking);
  if (need <= m->most) {
    /* The memory holds it; only the allocation is short. A smaller SIZE frees 7 bytes a
       register (size_target is the largest that leaves room); the programs in memory hold the
       rest of what could be freed. */
    int size_target = m->size - registers, programs = freable - 7 * m->size;
    n = snprintf(c->text, sizeof c->text,
                 "Not enough program memory: %d bytes, %d free at SIZE %d. Needs %d more bytes (%d registers).",
                 need, m->room, m->size, c->lacking, registers);
    char piece[64];
    if (size_target >= 0) {
      snprintf(piece, sizeof piece, " Set SIZE %03d or smaller", size_target);
      append(c->text, sizeof c->text, &n, piece);
      if (programs > 0) append(c->text, sizeof c->text, &n, ", or remove unused programs");
    } else {
      append(c->text, sizeof c->text, &n, " Remove unused programs");
      if (m->size > 0) append(c->text, sizeof c->text, &n, ", set a smaller SIZE");
    }
    append(c->text, sizeof c->text, &n, " and load again.");
    return;
  }
  /* Beyond the memory: say what freeing could give, and what would. */
  n = snprintf(c->text, sizeof c->text,
               "Not enough program memory: %d bytes; %d free at most (SIZE 000). Needs %d more bytes (%d registers)",
               need, m->most, c->lacking, registers);
  if (freable > 0) {
    char piece[80];
    snprintf(piece, sizeof piece, "; a smaller SIZE or removed programs could free up to %d bytes.", freable);
    append(c->text, sizeof c->text, &n, piece);
  } else
    append(c->text, sizeof c->text, &n, ", beyond what SIZE or other programs hold.");
  append(c->text, sizeof c->text, &n, forty_one_c ?
         " Plug HP 82106A memory modules into the Modules window, or use an HP-41CV or CX." :
         " This HP-41 takes no more memory modules.");
}

void np_program_library_capacity(const np_program_library *lib, size_t i, np_app *a, np_program_capacity *out) {
  memset(out, 0, sizeof *out);
  out->room = out->lacking = -1;
  const np_program_entry *e = np_program_library_entry(lib, i);
  const char *model = a && a->kml ? np_firmware_listing_model(a) : NULL;
  if (!e || !model || !np_program_library_offers(lib, i, model)) return;
  if (np_program_entry_hp75(e))
    return;     /* the HP-75's memory is shared by its files: not measured */
  if (np_program_entry_hp41(e)) {
    np_hp41_room m;
    /* A memory filled to its bottom register can read as no room at all; never less than none. */
    if (e->bytes && np_hp41_room_for(a, (int)e->bytes, &m) && m.room >= 0)
      raw_capacity(e, &m, !strcmp(model, "41c"), out);
    return;
  }
  int max = np_program_max_steps(model);
  /* On these models the step ceiling alone cannot describe the shared
     space the listing and its registers would need. */
  if (!e->steps || max <= 0 || !strcmp(model, "11c") || !strcmp(model, "34c")) return;
  out->unit = NP_LIB_STEPS;
  out->need = (int)e->steps;
  out->room = max;
  out->lacking = out->need > max ? out->need - max : 0;
  if (out->lacking > 0) {
    snprintf(out->row, sizeof out->row, "needs %d more steps", out->lacking);
    snprintf(out->text, sizeof out->text, "Too large: %d steps; this model holds %d. Needs %d more steps.",
             out->need, max, out->lacking);
  }
}

size_t np_program_entry_name(const np_program_entry *e, char *out, size_t size) {
  if (!e || !out || !size) return 0;
  int n = *e->rev ? snprintf(out, size, "%s (Rev. %s)", e->title, e->rev) : snprintf(out, size, "%s", e->title);
  return n > 0 && (size_t)n < size ? (size_t)n : 0;
}

bool np_program_library_path(const np_program_library *lib, size_t i, char *out, size_t size) {
  const np_program_entry *e = np_program_library_entry(lib, i);
  if (!e || !out) return false;
  int n = snprintf(out, size, "%s%s", lib->directory, e->file);
  return n > 0 && (size_t)n < size;
}

/* The common 67/97 ROM dispatches the same stored instructions. Four of
   those bytes dispatch to model-specific display/no-op and printer routines
   (ncd/67-97/{67,97,6797}.asm), so they cannot preserve the output. Two
   other bytes have only an HP-97 key sequence and need names for the report. */
static const char *const hp6797_exceptions[256] = {
  [0x35] = "PRT X", [0x41] = "SPACE", [0x42] = "PRT STK", [0x4e] = "PRT REG",
  [0x6e] = "CF 4", [0x8e] = "SF 4",
};

/* Five HP-19C printer opcodes have no HP-29C key sequence. */
static const char *const hp19c_exceptions[256] = {
  [0x1f] = "PRT X", [0x2f] = "PRT STK", [0x3f] = "SPACE",
  [0x4c] = "PRT Σ", [0x4d] = "PRT REG",
};

typedef struct {
  const char *model[2];
  const char *const (*code)[2];
  const char *const *exception;
  bool forward_only;
} translation_pair;

static const translation_pair translation_pairs[] = {
  {{"67", "97"}, hp67_97_codes, hp6797_exceptions, false},
  {{"19c", "29c"}, hp19c_29c_codes, hp19c_exceptions, false},
  {{"25", "29c"}, hp25_29c_codes, hp25_29c_exceptions, true},
};

static int translate_instruction(const np_prog_step *step, const translation_pair *pair, int source) {
  bool hp25 = pair->code == hp25_29c_codes;
  /* A single digit following HP-25 GTO is a pending keypad operation. */
  if (hp25 && step->count == 2 && !strcmp(step->code[0], "13") &&
      strlen(step->code[1]) != 2) return -1;
  char codes[NP_PROG_MAX_CODES * 4 + 1] = "";
  size_t used = 0;
  for (int i = 0; i < step->count; i++) {
    const char *token = step->code[i];
    if (hp25 && !isdigit((unsigned char)*token)) return -1;
    if (*token == '.') {
      used += (size_t)snprintf(codes + used, sizeof codes - used, "%s%s", i ? " " : "", token);
      continue;
    }
    char *end;
    long code = strtol(token, &end, 10);
    if (end == token || *end) return -1;
    used += (size_t)snprintf(codes + used, sizeof codes - used, "%s%ld", i ? " " : "", code);
  }
  for (int byte = 0; byte < 256; byte++) {
    const char *candidate = pair->code[byte][source];
    if (candidate && !strcmp(candidate, codes)) return byte;
  }
  return -1;
}

static void translate_codes(np_prog_step *step, const char *codes) {
  memset(step->code, 0, sizeof step->code);
  step->count = 0;
  for (const char *token = codes; *token;) {
    size_t n = strcspn(token, " ");
    memcpy(step->code[step->count++], token, n);
    token += n;
    if (*token) token++;
  }
}

static void describe_step(const char *model, const np_prog_step *step, char out[72]) {
  const char *codes[NP_PROG_MAX_CODES];
  for (int i = 0; i < step->count; i++) codes[i] = step->code[i];
  if (*step->mnemonic)
    snprintf(out, 72, "%s", step->mnemonic);
  else if (!np_progmem_mnemonic(model, codes, step->count, out, 72))
    snprintf(out, 72, "%s", step->code[0]);
}

static void display_model(const char *model, char out[32]) {
  snprintf(out, 32, "%s", model);
  for (char *c = out; *c; c++) *c = (char)toupper((unsigned char)*c);
}

static bool hp25_numeric_entry(const char *codes) {
  return (isdigit((unsigned char)codes[0]) && !codes[1]) ||
         !strcmp(codes, "32") || !strcmp(codes, "33") || !strcmp(codes, "73");
}

static bool translate_listing(np_program *p, const char *target, const char *source_name,
                              const char *target_name, bool clear, np_prog_report *r) {
  const translation_pair *pair = NULL;
  int source_column = 0;
  for (size_t i = 0; i < sizeof translation_pairs / sizeof translation_pairs[0]; i++) {
    const translation_pair *candidate = &translation_pairs[i];
    if (np_program_model_accepts(candidate->model[0], p->model) &&
        !strcmp(target, candidate->model[1])) {
      pair = candidate;
      break;
    }
    if (!candidate->forward_only && !strcmp(p->model, candidate->model[1]) &&
        !strcmp(target, candidate->model[0])) {
      pair = candidate;
      source_column = 1;
      break;
    }
  }
  r->status = NP_PROG_MODEL_MISMATCH;
  int prefix = snprintf(r->message, sizeof r->message,
                        "Cannot translate HP-%s to HP-%s.", source_name, target_name);
  if (!pair) {
    snprintf(r->message + prefix, sizeof r->message - (size_t)prefix,
             " No verified instruction map for this model pair.");
    return false;
  }

  bool hp25 = pair->code == hp25_29c_codes;
  if (hp25 && p->count > np_program_max_steps(p->model)) {
    snprintf(r->message + prefix, sizeof r->message - (size_t)prefix,
             " The source calculator holds only %d steps.", np_program_max_steps(p->model));
    return false;
  }

  int omitted = 0;
  bool reported[256] = {false};
  size_t used = (size_t)prefix;
  bool after_run_key = hp25;
  for (int i = 0; i < p->count; i++) {
    np_prog_step *step = &p->step[i];
    int byte = translate_instruction(step, pair, source_column);
    const char *codes = byte < 0 ? NULL : pair->code[byte][1 - source_column];
    const char *exception = byte < 0 || !pair->exception ? NULL : pair->exception[byte];
    /* HP-25/25C R/S preserves an unfinished number. HP-29C R/S
       closes digit entry, including when resuming after a stored R/S. */
    if (after_run_key && codes && hp25_numeric_entry(codes))
      exception = "numeric entry at start or resume (HP-29C starts a new number)";
    after_run_key = hp25 && codes && !strcmp(codes, "74");
    if (codes && !exception && !step->user && !step->program) {
      translate_codes(step, codes);
      continue;
    }
    if (r->first_bad_step < 0) r->first_bad_step = i;
    if (byte >= 0 && reported[byte]) continue;
    char name[72], detail[128];
    if (!exception) describe_step(p->model, step, name);
    snprintf(detail, sizeof detail, "%s%s (step %d)",
             used > (size_t)prefix ? ", " : " Incompatible instructions include ",
             exception ? exception : name, i + 1);
    size_t length = strlen(detail);
    /* Keep space for the count of any undisplayed incompatible steps. */
    if (byte >= 0) reported[byte] = true;
    if (used + length + 38 >= sizeof r->message) {
      omitted++;
      continue;
    }
    memcpy(r->message + used, detail, length + 1);
    used += length;
  }
  if (r->first_bad_step >= 0) {
    snprintf(r->message + used, sizeof r->message - used, ".");
    if (omitted)
      snprintf(r->message + used + 1, sizeof r->message - used - 1,
               " %d more incompatible instructions.", omitted);
    return false;
  }
  if (hp25) {
    if (!clear) {
      snprintf(r->message + used, sizeof r->message - used,
               " Clear HP-29C program memory to use the translated program's exit.");
      return false;
    }
    np_program_hp25_wrap(p);
  }
  snprintf(p->model, sizeof p->model, "%s", target);
  return true;
}

/* Keep established model-specific conversions where they apply. If such a
   conversion declines a listing, still try the shared, command-only map. */
bool np_program_library_translate(np_program *listing, const char *target, bool clear,
                                  bool *legacy_conversion, np_prog_report *r) {
  char source_name[32], target_name[32];
  display_model(listing->model, source_name);
  display_model(target, target_name);
  *legacy_conversion = false;
  if (!np_program_check_translation(listing, target, r)) return false;
  np_program *specific = malloc(sizeof *specific);
  if (!specific) {
    r->status = NP_PROG_BAD_CODE;
    snprintf(r->message, sizeof r->message, "Out of memory translating the listing.");
    return false;
  }
  *specific = *listing;
  if (translate_listing(specific, target, source_name, target_name, clear, r)) {
    *legacy_conversion = true;
    *listing = *specific;
    free(specific);
    return true;
  }
  free(specific);
  int legacy_step = r->first_bad_step;
  char legacy[sizeof r->message];
  strcpy(legacy, r->message);
  if (np_program_translate(listing, target, r)) {
    if (clear || !r->requires_clear) return true;
    r->status = NP_PROG_MODEL_MISMATCH;
    snprintf(r->message, sizeof r->message,
             "Clear HP-%s program memory first to use the translated program's labels and return.",
             target_name);
    return false;
  }
  if (legacy_step >= 0 || strstr(legacy, " Clear HP-29C program memory")) {
    r->first_bad_step = legacy_step;
    strcpy(r->message, legacy);
  } else {
    char reason[sizeof r->message];
    strcpy(reason, r->message);
    snprintf(r->message, sizeof r->message, "Cannot translate HP-%s to HP-%s. %.*s",
             source_name, target_name, (int)(sizeof r->message - 96), reason);
  }
  return false;
}

typedef struct {
  uint8_t raw[NP_HP41_BRIDGE_BYTES];
  size_t bytes;
  int registers;
  bool reader, printer, merges, indirect_branch;
  char label[8];
  char caveats[NP_HP41_CAVEATS];
} hp41_plan;

/* Reproduced limits of particular worked examples. These notices apply
   to the catalog path and conversion route that produced the result. */
static const char *program_example_notice(const char *file, const char *target, bool reader) {
  if (reader) {
    if (!strcmp(file, "ul6797/taxes1979/67/01b Alternate Minimum Tax - Joint Returns (addendum).txt"))
      return "The $185,000 example follows a different comparison branch on the reader and returns zero instead of 7,474.";
    if (!strcmp(file, "ul6797/thermal/67/11 Force at Bends and Fittings.txt"))
      return "The reader leaves different stack values after setup. The first force example gives -481.5058 instead of 419.91.";
  }
  if ((!strcmp(target, "34c") || hp41_model(target)) &&
      !strcmp(file, "hp19c29c-statistics/29c/10  T Statistic 2 Means.txt"))
    return "Set Y to zero before entering each sample. The target checks the Y deviation too and can stop at standard deviation.";
  if (!strcmp(target, "95c") &&
      (!strcmp(file, "hp19c29c-applications/19c/34 Intersections 2.txt") ||
       !strcmp(file, "hp19c29c-applications/29c/34 Intersections 2.txt")))
    return "Before GSB 4 in the worked example, press GTO . A. The HP-95C otherwise finds the second label 4 and gives zero instead of -18.27.";
  if (!strcmp(target, "15c") && !strcmp(file, "hp15c-partial-fractions/01 Partial Fraction Expansion.txt"))
    return "The standard HP-15C cannot allocate matrix C for the worked order-five example. Use HP-15C Max for that example.";
  return "";
}

static void append_program_notice(char *message, size_t size, const char *notice) {
  if (!*notice) return;
  size_t used = strlen(message);
  snprintf(message + used, size - used, "\nWarning: %s", notice);
}

static const char merge_notice[] = "MRG stops with MRG ERR. The reader cannot merge this HP-67/97 program at run time.";

static bool plan_hp41(np_app *a, const np_program *listing, const char *hex,
                      hp41_plan *plan, np_prog_report *r) {
  memset(plan, 0, sizeof *plan);
  const bool old_card = hp6797(listing->model);
  const unsigned suffix = (unsigned)strtoul(hex + 60, NULL, 16);
  const size_t prefix = NP_HP41_ENTRY_LABEL_BYTES;
  plan->reader = old_card && (np_capabilities(a) & NP_CAP_HP41_CARD_READER);
  r->status = NP_PROG_MODEL_MISMATCH;
  if (!plan->reader && !np_program_check_translation(listing, "41cx", r)) return false;
  if (plan->reader) {
    crc_card_side_t sides[2];
    unsigned features;
    size_t count = np_hp41_card_record_listing(a, listing, sides, r);
    if (!count || !np_hp41_card_program(a, sides, count, plan->raw + prefix,
                                       sizeof plan->raw - prefix, &plan->bytes, &features, r)) return false;
    np_hp41_free_label(a, "CRD", suffix, plan->label);
    np_hp41_entry_label(plan->label, plan->raw);
    plan->bytes += prefix;
    plan->registers = 26;
    plan->merges = (features & NP_HP41_CARD_MERGES) != 0;
    plan->indirect_branch = (features & NP_HP41_CARD_INDIRECT_BRANCH) != 0;
    snprintf(plan->caveats, sizeof plan->caveats,
             "Translated by the 82104A from %zu card track%s. A–E storage becomes R20–R24 and I becomes R25. "
             "For a letter-driven example, position with GTO \"%s\". USER mode gives A–E and shifted a–e. "
             "For repeated letter labels, use XEQ 10–14 for A–E and XEQ 15–19 for a–e with USER off. "
             "Some examples need a starting flag or display setting.%s%s", count,
             count == 1 ? "" : "s", plan->label,
             features & NP_HP41_CARD_PRINTS ?
               "\nPrinting uses the HP-41 printer. 7PRTX may reformat the last keyed number." : "",
             features & NP_HP41_CARD_WRITES_DATA ?
               "\nWDTA writes HP-41 data tracks. Record a blank track at each prompt." : "");
  } else {
    plan->bytes = np_program_translate_hp41_print(listing, a, plan->raw + prefix, &plan->registers, r);
    if (plan->bytes) {
      np_hp41_free_label(a, "PRX", suffix, plan->label);
      np_hp41_entry_label(plan->label, plan->raw);
      plan->bytes += prefix;
      plan->printer = true;
      snprintf(plan->caveats, sizeof plan->caveats,
               "PRTX uses the installed HP-41 PRX function. Number entry may print differently.");
    } else {
      np_prog_report bridge = {.first_bad_step = -1};
      np_hp41_free_label(a, "LIB", suffix, plan->label);
      plan->bytes = np_program_translate_hp41(listing, a, plan->label, plan->raw,
                                               &plan->registers, plan->caveats, &bridge);
      if (!plan->bytes) {
        char model[32];
        display_model(listing->model, model);
        if (!r->message[0] || old_card)
          snprintf(r->message, sizeof r->message,
                   "%.125s %.54sUse the listing on an HP-%.25s or load HP-41 RAW code.",
                   bridge.message, old_card ? "Install the 82104A Card Reader for this listing. " : "", model);
        if (r->first_bad_step < 0) r->first_bad_step = bridge.first_bad_step;
        return false;
      }
    }
  }

  np_hp41_room room;
  r->status = NP_PROG_BAD_CODE;
  if (!np_hp41_room_for(a, (int)plan->bytes, &room)) {
    snprintf(r->message, sizeof r->message, "Could not read HP-41 program memory.");
    return false;
  }
  if (room.size < plan->registers) {
    snprintf(r->message, sizeof r->message,
             "This listing uses data registers through R%02d. Set SIZE %03d or higher and try again. Current SIZE is %03d.",
             plan->registers - 1, plan->registers, room.size);
    return false;
  }
  if ((int)plan->bytes > room.room) {
    snprintf(r->message, sizeof r->message,
             "The translated program needs %zu bytes and %d are free. Remove programs or reduce SIZE while keeping at least %03d data registers.",
             plan->bytes, room.room, plan->registers);
    return false;
  }
  r->status = NP_PROG_OK;
  return true;
}

bool np_program_library_hp41_preview(np_app *a, const np_program_library *lib,
                                     size_t i, char *message, size_t capacity) {
  np_prog_report r = {.first_bad_step = -1};
  char path[4096 + 192];
  size_t size = 0;
  bool ok = false;
  const np_program_entry *entry = np_program_library_entry(lib, i);
  unsigned char *text = entry && !np_program_entry_hp41(entry) && !np_program_entry_hp75(entry) && a && a->kml &&
                                hp41_model(a->kml->model) &&
                                np_program_library_path(lib, i, path, sizeof path)
                            ? read_all(path, MAX_LISTING, &size)
                            : NULL;
  if (!text) {
    snprintf(message, capacity, "The program library's listing could not be read.");
    return false;
  }
  uint8_t hash[32];
  char hex[65];
  calc_sha_256(hash, text, size);
  for (int k = 0; k < 32; k++) snprintf(hex + 2 * k, 3, "%02x", hash[k]);
  np_program *listing = malloc(sizeof *listing);
  hp41_plan plan;
  if (strcmp(hex, entry->sha256))
    snprintf(r.message, sizeof r.message, "The program library's listing does not match its manifest.");
  else if (!listing)
    snprintf(r.message, sizeof r.message, "Could not allocate memory to read the listing.");
  else if (np_program_parse((const char *)text, listing, r.message, sizeof r.message))
    ok = plan_hp41(a, listing, hex, &plan, &r);
  free(listing);
  free(text);
  if (ok)
    snprintf(message, capacity, "Append %zu bytes to program memory. Run with XEQ \"%s\". Minimum SIZE %03d.\n%s",
             plan.bytes, plan.label, plan.registers, plan.caveats);
  else
    snprintf(message, capacity, "%s", r.message);
  if (ok) {
    append_program_notice(message, capacity, program_example_notice(entry->file, a->kml->model, plan.reader));
    if (plan.merges) append_program_notice(message, capacity, merge_notice);
    if (plan.indirect_branch) append_program_notice(message, capacity, NP_HP41_CARD_INDIRECT_NOTICE);
  }
  return ok;
}

/* An HP-75 BASIC listing: "model:", "title:", "name:" (the HP-75 file name) and
   "source:" headers and "#" comments, then the program's lines as LIST shows
   them, each starting with its number. */
enum { HP75_MAX_LINES = 4000 };
static int load_hp75(np_app *a, const np_program_entry *e, char *text, size_t size, np_prog_report *r) {
  r->status = NP_PROG_BAD_CODE;
  if (!np_is_hp75(a)) {
    snprintf(r->message, sizeof r->message, "This program is for the HP-75.");
    return r->status;
  }
  if (memchr(text, 0, size)) {
    snprintf(r->message, sizeof r->message, "The program library's listing is not text.");
    return r->status;
  }
  if (np_listing_has_model_header(text)) {
    np_hp75_load_set set;
    bool read = np_hp75_load_read((const uint8_t *)text, size, e->file, &set,
                                 r->message, sizeof r->message);
    if (read && set.count == 1 && !set.files[0].kind && !strcmp(set.files[0].name, e->name) &&
        set.files[0].line_count == e->steps) {
      const np_hp75_load_file *file = &set.files[0];
      int typed = np_hp75_type_file(a, file->name, (const char *const *)file->lines,
                                    file->line_count, r->message, sizeof r->message);
      if (typed >= 0) {
        r->steps_loaded = typed;
        r->status = NP_PROG_OK;
      }
    } else if (read) {
      snprintf(r->message, sizeof r->message, "The program library's HP-75 listing is malformed.");
    }
    np_hp75_load_free(&set);
    return r->status;
  }
  const char **lines = malloc(HP75_MAX_LINES * sizeof *lines);
  if (!lines) {
    snprintf(r->message, sizeof r->message, "Out of memory reading the listing.");
    return r->status;
  }
  char name[16] = "";
  size_t count = 0;
  bool bad = false;
  for (char *line = text, *next; line && *line; line = next) {
    next = strchr(line, '\n');
    if (next) *next++ = 0;
    size_t n = strlen(line);
    if (n && line[n - 1] == '\r') line[--n] = 0;
    if (count || (line[0] >= '0' && line[0] <= '9')) {
      /* every program line: its number, a space, its text */
      size_t digits = strspn(line, "0123456789");
      if (!n) continue;
      if (!digits || digits > 4 || line[digits] != ' ' || count == HP75_MAX_LINES) { bad = true; break; }
      lines[count++] = line;
    } else if (!strncmp(line, "name:", 5)) {
      const char *v = line + 5 + strspn(line + 5, " ");
      size_t len = strlen(v);
      bad = !len || len > 8 || !isalpha((unsigned char)v[0]);
      for (size_t k = 0; k < len && !bad; k++) bad = !isalnum((unsigned char)v[k]);
      if (bad) break;
      snprintf(name, sizeof name, "%s", v);
    }
  }
  if (bad || !count || strcmp(name, e->name)) {
    free(lines);
    snprintf(r->message, sizeof r->message, "The program library's HP-75 listing is malformed.");
    return r->status;
  }
  int typed = np_hp75_type_file(a, name, lines, count, r->message, sizeof r->message);
  free(lines);
  if (typed < 0) return r->status;
  r->steps_loaded = typed;
  r->status = NP_PROG_OK;
  return r->status;
}

/* An HP-75 file, copied in by Load Program as the file it names. */
static int load_hp75_raw(np_app *a, const np_program_entry *e, const unsigned char *data, size_t size,
                         np_prog_report *r) {
  r->status = NP_PROG_BAD_CODE;
  if (!np_is_hp75(a)) {
    snprintf(r->message, sizeof r->message, "This file is for the HP-75.");
    return r->status;
  }
  np_hp75_load_set set;
  if (!np_hp75_load_read(data, size, e->file, &set, r->message, sizeof r->message) || set.count != 1 ||
      !set.files[0].data || strcmp(set.files[0].name, e->name)) {
    np_hp75_load_free(&set);
    snprintf(r->message, sizeof r->message, "The program library's HP-75 file is malformed.");
    return r->status;
  }
  int loaded = np_hp75_load(a, &set, NULL, r->message, sizeof r->message);
  np_hp75_load_free(&set);
  if (loaded < 1) return r->status;
  r->status = NP_PROG_OK;
  return r->status;
}

/* The RAW bytes of an HP-41 entry, its listing checked against the manifest; 0 when it cannot be read. */
static size_t hp41_entry_code(const np_program_library *lib, size_t i, uint8_t code[8192]) {
  char path[4096 + 192], message[160] = "";
  size_t size = 0, n = 0;
  if (!lib || i >= lib->count || !np_program_entry_hp41(&lib->entries[i]) ||
      !np_program_library_path(lib, i, path, sizeof path)) return 0;
  unsigned char *text = read_all(path, MAX_LISTING, &size);
  if (!text) return 0;
  uint8_t hash[32];
  char hex[65];
  calc_sha_256(hash, text, size);
  for (int k = 0; k < 32; k++) snprintf(hex + 2 * k, 3, "%02x", hash[k]);
  if (!strcmp(hex, lib->entries[i].sha256)) {
    if (!strcmp(lib->entries[i].format, "hp41")) {
      char *decoded = np_listing_decode(text, size, message, sizeof message);
      if (decoded) n = np_hp41_assemble(decoded, code, 8192, message, sizeof message);
      free(decoded);
    } else if (size <= 8192) {
      memcpy(code, text, size);
      n = size;
    }
  }
  free(text);
  return n;
}

size_t np_program_library_duplicates(np_app *a, const np_program_library *lib, size_t i, char *names, size_t size) {
  uint8_t code[8192];
  char found[16][8];
  if (size) names[0] = 0;
  if (!a || !a->kml || !hp41_model(a->kml->model)) return 0;
  size_t n = hp41_entry_code(lib, i, code);
  if (!n) return 0;
  size_t count = np_hp41_duplicate_labels(a, code, n, found, 16);
  for (size_t k = 0; k < count && size; k++) {
    size_t used = strlen(names);
    snprintf(names + used, size - used, "%s\"%s\"", k ? ", " : "", found[k]);
  }
  return count;
}

static int library_load(np_app *a, const np_program_library *lib, size_t i, bool clear,
                        np_dup_policy duplicates, np_prog_report *r);

int np_program_library_load(np_app *a, const np_program_library *lib, size_t i, bool clear, np_prog_report *r) {
  return library_load(a, lib, i, clear, NP_DUP_KEEP_BOTH, r);
}

int np_program_library_load_dup(np_app *a, const np_program_library *lib, size_t i, bool clear,
                                np_dup_policy duplicates, np_prog_report *r) {
  return library_load(a, lib, i, clear, duplicates, r);
}

static int library_load(np_app *a, const np_program_library *lib, size_t i, bool clear,
                        np_dup_policy duplicates, np_prog_report *r) {
  memset(r, 0, sizeof *r);
  r->first_bad_step = -1;
  char path[4096 + 192];
  const bool is_raw = lib && i < lib->count && np_program_entry_hp41(&lib->entries[i]);
  size_t size = 0;
  unsigned char *text = NULL;
  if (!a || !a->kml || !np_program_library_path(lib, i, path, sizeof path) ||
      !(text = read_all(path, MAX_LISTING, &size))) {
    r->status = NP_PROG_BAD_CODE;
    snprintf(r->message, sizeof r->message, "The program library's listing could not be read.");
    return r->status;
  }
  uint8_t hash[32];
  char hex[65];
  calc_sha_256(hash, text, size);
  for (int k = 0; k < 32; k++) snprintf(hex + 2 * k, 3, "%02x", hash[k]);
  if (strcmp(hex, lib->entries[i].sha256)) {
    free(text);
    r->status = NP_PROG_BAD_CODE;
    snprintf(r->message, sizeof r->message, "The program library's listing does not match its manifest.");
    return r->status;
  }
  if (np_program_entry_hp75_raw(&lib->entries[i])) {
    int status = load_hp75_raw(a, &lib->entries[i], text, size, r);
    free(text);
    return status;
  }
  if (np_program_entry_hp75(&lib->entries[i])) {
    int status = load_hp75(a, &lib->entries[i], (char *)text, size, r);
    free(text);
    return status;
  }
  if (is_raw) {
    uint8_t code[8192];
    size_t n = 0;
    if (!strcmp(lib->entries[i].format, "hp41")) {
      char *decoded = np_listing_decode(text, size, r->message, sizeof r->message);
      if (decoded) n = np_hp41_assemble(decoded, code, sizeof code, r->message, sizeof r->message);
      free(decoded);
    } else if (!strcmp(lib->entries[i].format, "raw") && size <= sizeof code) {
      memcpy(code, text, size);
      n = size;
    }
    if (!hp41_model(a->kml->model)) {
      r->status = NP_PROG_MODEL_MISMATCH;
      char target_name[32];
      display_model(a->kml->model, target_name);
      snprintf(r->message, sizeof r->message, "Cannot translate HP-41 RAW code to HP-%s.", target_name);
      free(text);
      return r->status;
    }
    np_raw_info info;
    if (!np_hp41_probe_bytes(a, code, n, &info) || info.kind == NP_RAW_INVALID ||
        (lib->entries[i].bytes && lib->entries[i].bytes != info.program_bytes)) {
      r->status = NP_PROG_BAD_CODE;
      if (!r->message[0])
        snprintf(r->message, sizeof r->message, "The program library's program is not valid HP-41 user code.");
      free(text);
      return r->status;
    }
    /* A replacing load takes the programs that carry one of its global labels out first; what they
       free counts toward the room the new program needs. */
    char replaced[64] = "";
    uint8_t old[8192];
    size_t old_len = 0, old_count = 0;
    int freed = 0;
    if (duplicates == NP_DUP_REPLACE) {
      char found[16][8];
      if (np_hp41_duplicate_labels(a, code, n, found, 16))
        np_hp41_replace_labels(a, code, n, true, &old_count, &freed, NULL, 0, NULL, NULL, 0);
    }
    if (info.missing_registers > freed) {
      /* Refused before anything changes, saying what the HP-41 lacks. */
      np_program_capacity cap;
      np_program_library_capacity(lib, i, a, &cap);
      r->status = NP_PROG_BAD_CODE;
      if (cap.lacking > 0 && !freed)
        snprintf(r->message, sizeof r->message, "%s", cap.text);
      else
        snprintf(r->message, sizeof r->message,
                 "Not enough program memory: %d more register(s) needed%s. Set a smaller SIZE and load again.",
                 info.missing_registers - freed, freed ? " even with the program of the same name replaced" : "");
      free(text);
      return r->status;
    }
    bool annotated = !strcmp(lib->entries[i].format, "hp41");
    if (old_count) {
      char error[160] = "";
      if (!np_hp41_replace_labels(a, code, n, false, &old_count, &freed, old, sizeof old, &old_len, error, sizeof error)) {
        r->status = NP_PROG_BAD_CODE;
        snprintf(r->message, sizeof r->message, "The program already in memory could not be replaced. %s", error);
        free(text);
        return r->status;
      }
      snprintf(replaced, sizeof replaced, "%zu", old_count);
    }
    int index = annotated ? (int)np_hp41_programs(a, NULL, 0) : 0;
    if (!np_hp41_import_raw_bytes(a, code, n)) {
      r->status = NP_PROG_BAD_CODE;
      if (old_len && np_hp41_import_raw_bytes(a, old, old_len))
        snprintf(r->message, sizeof r->message,
                 "The program could not be loaded into program memory. The program that was there is back (at the end).");
      else
        snprintf(r->message, sizeof r->message, "The program could not be loaded into program memory.");
      free(text);
      return r->status;
    }
    if (annotated) {
      char *decoded = np_listing_decode(text, size, NULL, 0);
      if (decoded) np_editor_remember_library(a, decoded, NULL, index);
      free(decoded);
    }
    free(text);
    r->status = NP_PROG_OK;
    if (!r->message[0])
      snprintf(r->message, sizeof r->message, "%s",
               *replaced ? (old_count == 1 ? "Loaded into program memory; the program with the same name was replaced."
                                           : "Loaded into program memory; the programs with the same names were replaced.")
                         : "Loaded into program memory.");
    return r->status;
  }
  np_program *listing = malloc(sizeof *listing);
  char *decoded = np_listing_decode(text, size, r->message, sizeof r->message);
  bool parsed = listing && decoded && np_program_parse(decoded, listing, r->message, sizeof r->message);
  free(text);
  if (!parsed) {
    if (!listing) snprintf(r->message, sizeof r->message, "Out of memory reading the listing.");
    free(decoded);
    free(listing);
    r->status = NP_PROG_BAD_CODE;
    return r->status;
  }
  const char *target = np_firmware_listing_model(a);
  char source_name[32], target_name[32];
  if (hp41_model(target)) {
    hp41_plan plan;
    if (plan_hp41(a, listing, hex, &plan, r)) {
      int index = (int)np_hp41_programs(a, NULL, 0);
      if (!np_hp41_import_raw_bytes(a, plan.raw, plan.bytes)) {
        r->status = NP_PROG_BAD_CODE;
        snprintf(r->message, sizeof r->message, "The translated program could not be added to HP-41 memory.");
      } else {
        np_editor_remember_library(a, decoded, listing, index);
        r->steps_loaded = listing->count;
        a->dirty = true;
        const char *notice = program_example_notice(lib->entries[i].file, target, plan.reader);
        snprintf(r->message, sizeof r->message, "%s Run with XEQ \"%s\".%s",
                 plan.reader ? "Translated with the 82104A." :
                 plan.printer ? "Translated PRTX to PRX." : "Loaded into HP-41 program memory.",
                 plan.label, plan.reader && !plan.merges && !plan.indirect_branch && !*notice ?
                   " Arithmetic errors and overflow follow HP-41 rules. For a data-card request, follow the reader's RDY prompt." : "");
        append_program_notice(r->message, sizeof r->message, notice);
        if (plan.merges) append_program_notice(r->message, sizeof r->message, merge_notice);
        if (plan.indirect_branch) append_program_notice(r->message, sizeof r->message, NP_HP41_CARD_INDIRECT_NOTICE);
      }
    }
    free(decoded);
    free(listing);
    return r->status;
  }
  bool translated = !np_program_model_accepts(target, listing->model);
  bool legacy_conversion = false;
  int source_steps = listing->count;
  if (translated) {
    display_model(listing->model, source_name);
    display_model(target, target_name);
    if (!np_program_library_translate(listing, target, clear, &legacy_conversion, r)) {
      free(decoded);
      free(listing);
      return r->status;
    }
  }
  if (!strcmp(target, "65")) {
    int status;
    if (!clear) {
      status = r->status = NP_PROG_MODE;
      snprintf(r->message, sizeof r->message, "Confirm replacement of the HP-65 program memory.");
    } else {
      status = np_hp65_load_program(a, listing, r);
      if (status == NP_PROG_OK) {
        np_editor_remember_library(a, decoded, listing, 0);
        snprintf(r->message, sizeof r->message,
                 "Loaded and verified %d stored steps on the HP-65.", r->steps_verified);
        append_program_notice(r->message, sizeof r->message, listing->warning);
      }
    }
    free(decoded);
    free(listing);
    return status;
  }
  np_prog_options options = {.clear = clear, .recover = true};
  char slot_label[sizeof listing->slot_label];
  memcpy(slot_label, listing->slot_label, sizeof slot_label);
  char register_redirect[sizeof listing->register_redirect];
  memcpy(register_redirect, listing->register_redirect, sizeof register_redirect);
  char warning[sizeof listing->warning];
  memcpy(warning, listing->warning, sizeof warning);
  bool counter_in_index = listing->counter_in_index;
  bool random_sequence = strstr(listing->title, "Random Number") != NULL;
  int status = np_program_load(a, listing, &options, r);
  if (status == NP_PROG_OK) np_editor_remember_library(a, decoded, listing, 0);
  free(decoded);
  if (translated && status == NP_PROG_OK) {
    if (legacy_conversion && r->steps_verified > source_steps)
      snprintf(r->message, sizeof r->message,
               "Translated HP-%s to HP-%s. Verified %d source steps and %d exit and padding steps (%u keys).",
               source_name, target_name, source_steps, r->steps_verified - source_steps, r->keys);
    else
      snprintf(r->message, sizeof r->message,
               "Translated HP-%s to HP-%s. Loaded and verified %d stored steps (%u keys).",
               source_name, target_name, r->steps_verified, r->keys);
    append_program_notice(r->message, sizeof r->message,
                          program_example_notice(lib->entries[i].file, target, false));
    append_program_notice(r->message, sizeof r->message, warning);
    append_program_notice(r->message, sizeof r->message, r->register_warning);
    np_program_entry_notice(listing, r);
    size_t used = strlen(r->message);
    for (unsigned slot = 0; slot < 4; slot++) {
      const char *label = slot_label + slot * 4;
      if (!*label) continue;
      snprintf(r->message + used, sizeof r->message - used,
               " Slot %c: GSB %s.", 'A' + slot, label);
      used = strlen(r->message);
    }
    if (counter_in_index)
      snprintf(r->message + used, sizeof r->message - used,
               " Use register I for the original program's R0 index.");
    for (int reg = 0; reg < NP_PROG_DIRECT_REGISTERS; reg++) {
      if (register_redirect[4 * reg] != 'S') continue;
      append_program_notice(r->message, sizeof r->message,
                            "When the instructions call for clearing registers, clear both banks.");
      break;
    }
    for (int reg = 0; reg < NP_PROG_DIRECT_REGISTERS; reg++) {
      const char *operand = register_redirect + 4 * reg;
      if (!*operand) continue;
      char source[3] = {0};
      if (reg < 10) source[0] = '0' + reg;
      else if (reg < 20) { source[0] = '.'; source[1] = '0' + reg - 10; }
      else source[0] = reg == 25 ? 'I' : 'A' + reg - 20;
      used = strlen(r->message);
      snprintf(r->message + used, sizeof r->message - used,
               " Use %s%s for the original R%s.", *operand == 'S' ? "secondary R" : "R",
               *operand == 'S' ? operand + 1 : operand, source);
    }
    if (random_sequence) {
      used = strlen(r->message);
      snprintf(r->message + used, sizeof r->message - used,
               " The random number sequence can differ for the same seed.");
    }
  }
  free(listing);
  return status;
}

/* ---- JSON for the bridges ---------------------------------------------- */
typedef struct { char *s; size_t n, cap; bool ok; } buf;
static void put(buf *b, const char *s, size_t n) {
  if (!b->ok) return;
  if (b->n + n + 1 > b->cap) {
    size_t cap = b->cap ? b->cap : 4096;
    while (b->n + n + 1 > cap) cap *= 2;
    char *p = realloc(b->s, cap);
    if (!p) { b->ok = false; return; }
    b->s = p; b->cap = cap;
  }
  memcpy(b->s + b->n, s, n);
  b->n += n;
  b->s[b->n] = 0;
}
static void raw(buf *b, const char *s) { put(b, s, strlen(s)); }
static void str(buf *b, const char *s) {
  raw(b, "\"");
  for (const unsigned char *c = (const unsigned char *)s; *c; c++) {
    char esc[8];
    if (*c == '"' || *c == '\\') { esc[0] = '\\'; esc[1] = (char)*c; put(b, esc, 2); }
    else if (*c < 32) { snprintf(esc, sizeof esc, "\\u%04x", *c); raw(b, esc); }
    else put(b, (const char *)c, 1);
  }
  raw(b, "\"");
}
static void field(buf *b, const char *name, const char *value, bool comma) {
  if (comma) raw(b, ",");
  str(b, name); raw(b, ":"); str(b, value);
}

char *np_program_library_json(const np_program_library *lib, np_app *a, bool every_model) {
  buf b = {NULL, 0, 0, true};
  const char *model = a && a->kml ? np_firmware_listing_model(a) : "";
  raw(&b, "{"); field(&b, "model", model, false); raw(&b, ",\"books\":[");
  bool first_book = true;
  for (size_t k = 0; lib && k < lib->books; k++) {
    bool open = false;
    for (size_t i = 0; i < lib->count; i++) {
      const np_program_entry *e = &lib->entries[i];
      /* The model check alone decides what is listed: a program
         too large for the calculator is listed with what it lacks, never hidden. */
      if (e->book != k || (!every_model && !np_program_library_offers_active(lib, i, a))) continue;
      np_program_capacity cap;
      np_program_library_capacity(lib, i, a, &cap);
      if (!open) {
        const np_program_book *bk = &lib->book[k];
        if (!first_book) raw(&b, ",");
        first_book = false;
        raw(&b, "{");
        field(&b, "id", bk->id, false); field(&b, "title", bk->title, true); field(&b, "part", bk->part, true);
        field(&b, "edition", bk->edition, true); field(&b, "credit", bk->credit, true);
        field(&b, "source", bk->source, true);
        raw(&b, ",\"programs\":[");
        open = true;
      } else raw(&b, ",");
      char index[32];
      snprintf(index, sizeof index, "{\"index\":%zu", i);
      raw(&b, index);
      char name[256];
      if (!np_program_entry_name(e, name, sizeof name)) snprintf(name, sizeof name, "%s", e->title);
      field(&b, "title", name, true); field(&b, "model", e->model, true);
      field(&b, "page", e->page, true); field(&b, "remark", e->as_printed ? "As printed by HP" : "", true);
      field(&b, "note", e->note, true);
      field(&b, "format", e->format, true); field(&b, "size", e->size, true); field(&b, "modules", e->modules, true);
      field(&b, "name", e->name, true);
      char count[72];
      snprintf(count, sizeof count, ",\"steps\":%u,\"bytes\":%u,\"room\":%d,\"lacking\":%d", e->steps, e->bytes,
               cap.room, cap.lacking);
      raw(&b, count);
      field(&b, "row", cap.row, true); field(&b, "capacity", cap.text, true);
      raw(&b, "}");
    }
    if (open) raw(&b, "]}");
  }
  raw(&b, "]}");
  if (!b.ok) { free(b.s); return NULL; }
  return b.s;
}
