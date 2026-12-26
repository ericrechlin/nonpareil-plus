/* SPDX-License-Identifier: GPL-2.0-or-later
 * Card Library (the card catalog). Manifest parsing uses a
 * bounded document approach: no DTDs, fixed field buffers; a manifest
 * that exceeds limits is rejected whole.
 * Printed A-E key labels arrive as <label key="A">text</label> children of
 * a card and land in entry->key_labels['A'..'E'].
 */
#include "card_library.h"
#include "card_slot.h"
#include "hp65_card.h"
#include "program_translate.h"
#include "hp41_card.h"
#include "hp41_program.h"
#include "sha-256.h"
#include "mod1_file.h"
#include <libxml/parser.h>
#include <ctype.h>
#include <limits.h>

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#define MAX_CARDS 512
#define BUSY_LIMIT 400 /* sim_advance iterations while a card passes */

struct np_card_library {
  xmlDoc *document;
  char directory[4096];
  size_t count;
  np_card_entry entries[MAX_CARDS];
};

/* Keep relative paths relative: callers must retain their working directory
 * (and Windows drive working directory), or open using an absolute path.
 * The explicit style parameter also lets host tests exercise Windows syntax. */
static bool card_directory(const char *path, bool windows, char *out, size_t size) {
  if (!path || !path[0] || !out || !size) return false;
  const char *last = NULL;
  for (const char *p = path; *p; ++p)
    if (*p == '/' || (windows && *p == '\\')) last = p;
  size_t length = last ? (size_t)(last - path) + 1 : 0;
  if (!length && windows &&
      ((path[0] >= 'A' && path[0] <= 'Z') ||
       (path[0] >= 'a' && path[0] <= 'z')) && path[1] == ':') length = 2;
  const char *source = length ? path : "./";
  if (!length) length = 2;
  if (length >= size) return false;
  memcpy(out, source, length);
  out[length] = 0;
  return true;
}

static bool text_child(xmlNode *parent, const char *name, const char *value) {
  xmlNode *node = xmlNewChild(parent, NULL, BAD_CAST name, NULL);
  if (!node) return false;
  xmlNode *text = xmlNewText(BAD_CAST value);
  if (!text) return false;
  if (!xmlAddChild(node, text)) { xmlFreeNode(text); return false; }
  return true;
}
np_card_library *np_card_library_create(const char *manifest_path,
                                       const char *pac_id, const char *pac_title) {
  if (!np_card_valid_text(pac_id, 32, true) || !np_card_valid_text(pac_title, 80, true)) return NULL;
  np_card_library *lib = calloc(1, sizeof *lib);
  if (!lib) return NULL;
#ifdef _WIN32
  const bool windows = true;
#else
  const bool windows = false;
#endif
  if (!card_directory(manifest_path, windows, lib->directory, sizeof lib->directory)) goto fail;
  lib->document = xmlNewDoc(BAD_CAST "1.0");
  if (!lib->document) goto fail;
  xmlNode *root = xmlNewNode(NULL, BAD_CAST "library");
  if (!root) goto fail;
  xmlDocSetRootElement(lib->document, root);
  if (!xmlNewProp(root, BAD_CAST "version", BAD_CAST "1") ||
      !xmlNewProp(root, BAD_CAST "media", BAD_CAST "user")) goto fail;
  xmlNode *pac = xmlNewChild(root, NULL, BAD_CAST "pac", NULL);
  if (!pac || !xmlNewProp(pac, BAD_CAST "id", BAD_CAST pac_id) ||
      !xmlNewProp(pac, BAD_CAST "name", BAD_CAST pac_title)) goto fail;
  return lib;
fail:
  np_card_library_close(lib);
  return NULL;
}
/* The name a manifest declares for PAC (its <pac id name> element), so every
 * collection of one pac shows the same name. */
static void declared_pac_name(xmlNode *root, const char *pac, char *out, size_t size) {
  out[0] = 0;
  for (xmlNode *p = root ? root->children : NULL; p; p = p->next) {
    if (p->type != XML_ELEMENT_NODE || xmlStrcmp(p->name, BAD_CAST "pac")) continue;
    xmlChar *id = xmlGetProp(p, BAD_CAST "id");
    bool match = id && !strcmp((char *)id, pac);
    xmlFree(id);
    if (!match) continue;
    xmlChar *name = xmlGetProp(p, BAD_CAST "name");
    if (name) { snprintf(out, size, "%s", (char *)name); xmlFree(name); }
    return;
  }
}

int np_natural_compare(const char *a, const char *b) {
  while (*a && *b) {
    if (isdigit((unsigned char)*a) && isdigit((unsigned char)*b)) {
      while (*a == '0' && isdigit((unsigned char)a[1])) a++;
      while (*b == '0' && isdigit((unsigned char)b[1])) b++;
      size_t na = strspn(a, "0123456789"), nb = strspn(b, "0123456789");
      if (na != nb) return na < nb ? -1 : 1;
      int c = strncmp(a, b, na);
      if (c) return c < 0 ? -1 : 1;
      a += na; b += nb;
      continue;
    }
    if ((unsigned char)*a != (unsigned char)*b) return (unsigned char)*a < (unsigned char)*b ? -1 : 1;
    a++; b++;
  }
  if (*a || *b) return *a ? 1 : -1;
  return 0;
}

bool np_card_pac_label(const np_card_entry *entry, const char *model, char *out, size_t size) {
  const bool hp65 = entry->kind == NP_CARD_HP65_PROG;
  const bool on65 = model && !strcmp(model, "65");
  const bool on67 = model && !strcmp(model, "67");
  const bool on97 = model && !strcmp(model, "97");
  const bool only67 = !strcmp(entry->pac, "standard-hp67-revd");
  const bool only97 = !strcmp(entry->pac, "standard-hp97-revc");
  /* The HP-67/97 browse their own cards by default. All models (NULL)
     includes HP-65 cards for translation as well as the other Standard Pac. */
  if (((on67 || on97) && hp65) || (on67 && only97) || (on97 && only67)) return false;

  const char *title = entry->pac_name;
  const char *prefix = !strncmp(title, "HP-67/97 ", 9) ? "HP-67/97 " :
                       !strncmp(title, "HP-65 ", 6) ? "HP-65 " :
                       !strncmp(title, "HP-67 ", 6) ? "HP-67 " :
                       !strncmp(title, "HP-97 ", 6) ? "HP-97 " : "";
  const char *display_prefix = "";
  if (model) {
    title += strlen(prefix);
    if (!(hp65 ? on65 : on67 || on97))
      display_prefix = *prefix ? prefix : hp65 ? "HP-65 " :
                       only67 ? "HP-67 " : only97 ? "HP-97 " : "HP-67/97 ";
  } else if (!strcmp(prefix, "HP-67/97 ") || !strcmp(prefix, "HP-65 ")) {
    title += strlen(prefix);
  }
  const char ul[] = "Users' Library Solutions: ";
  if (!strncmp(title, ul, sizeof ul - 1))
    snprintf(out, size, "%sUL: %s", display_prefix, title + (sizeof ul - 1));
  else
    snprintf(out, size, "%s%s", display_prefix, *title ? title : entry->pac);
  return true;
}

int np_card_entry_order(const np_card_entry *a, const np_card_entry *b, const char *model) {
  char first[NP_CARD_PAC_LABEL_SIZE], second[NP_CARD_PAC_LABEL_SIZE];
  if (!np_card_pac_label(a, model, first, sizeof first)) first[0] = 0;
  if (!np_card_pac_label(b, model, second, sizeof second)) second[0] = 0;
  int c = np_natural_compare(first, second);
  if (!c) c = np_natural_compare(np_card_display_name(a), np_card_display_name(b));
  if (!c) c = strcmp(a->card, b->card);
  return c;
}

static bool same_filename(const char *a, const char *b) {
  for (; *a && *b; ++a, ++b) {
    unsigned x = (unsigned char)*a, y = (unsigned char)*b;
    if (x >= 'A' && x <= 'Z') x += 'a' - 'A';
    if (y >= 'A' && y <= 'Z') y += 'a' - 'A';
    if (x != y) return false;
  }
  return *a == *b;
}
bool np_card_library_add(np_card_library *lib, const np_card_entry *entry) {
  if (!lib || !entry || lib->count >= MAX_CARDS || !lib->document) return false;
  np_card_entry e = *entry;
#define VALID(member) np_card_valid_text(e.member, sizeof e.member, true)
  if (!VALID(pac) || !VALID(card) || !VALID(title) || !VALID(file) || !VALID(provenance)) return false;
#undef VALID
  if (e.kind < 0 || e.kind >= NP_CARD_KIND_COUNT ||
      e.steps > (e.kind == NP_CARD_HP65_PROG ? 100u : 224u) ||
      !strcmp(e.file, ".") || !strcmp(e.file, "..") || strpbrk(e.file, "/\\:")) return false;
  for (unsigned k = 0; k < 5; ++k)
    if (!np_card_valid_text(e.key_labels[k], sizeof e.key_labels[k], false)) return false;
  if (!np_card_valid_text(e.name, sizeof e.name, false)) return false;   /* optional */
  if (!np_card_valid_text(e.first_track, sizeof e.first_track, false)) return false;
  xmlNode *root = xmlDocGetRootElement(lib->document);
  if (!root) return false;
  bool known = false;
  for (xmlNode *p = root->children; p; p = p->next) {
    if (p->type != XML_ELEMENT_NODE || xmlStrcmp(p->name, BAD_CAST "pac")) continue;
    xmlChar *id = xmlGetProp(p, BAD_CAST "id");
    known |= id && !strcmp((char *)id, e.pac);
    xmlFree(id);
  }
  if (!known) return false;
  declared_pac_name(root, e.pac, e.pac_name, sizeof e.pac_name);
  for (size_t i = 0; i < lib->count; ++i)
    if ((!strcmp(e.pac, lib->entries[i].pac) && !strcmp(e.card, lib->entries[i].card)) ||
        same_filename(e.file, lib->entries[i].file)) return false;
  /* Build a detached subtree; publish only after every allocation succeeds. */
  xmlNode *node = xmlNewNode(NULL, BAD_CAST "card");
  if (!node) return false;
  bool ok = xmlNewProp(node, BAD_CAST "kind", BAD_CAST
      (e.kind == NP_CARD_HP65_PROG ? "hp65-prog" : "hp67-xml")) != NULL;
  if (e.hp65_radian_hms) ok = ok && xmlNewProp(node, BAD_CAST "angle", BAD_CAST "rad");
  if (e.hp65_raw_start) ok = ok && xmlNewProp(node, BAD_CAST "start", BAD_CAST "resume");
#define CHILD(name, member) ok = ok && text_child(node, name, e.member)
  CHILD("pac", pac); CHILD("id", card);
  if (e.name[0]) CHILD("name", name);
  if (e.first_track[0]) CHILD("first-track", first_track);
  CHILD("title", title);
  CHILD("file", file); CHILD("provenance", provenance);
#undef CHILD
  char steps[16]; snprintf(steps, sizeof steps, "%u", e.steps);
  ok = ok && text_child(node, "steps", steps);
  for (unsigned k = 0; ok && k < 5; ++k) {
    ok = text_child(node, "label", e.key_labels[k]);
    char key[2] = { 'A' + k, 0 };
    ok = ok && xmlNewProp(node->last, BAD_CAST "key", BAD_CAST key);
  }
  if (!ok || !xmlAddChild(root, node)) { xmlFreeNode(node); return false; }
  lib->entries[lib->count++] = e;
  return true;
}

/* Bounded documents, no DTDs or entity expansion. Read leaf content as a
 * whole so XML character references cannot split or overwrite labels. */
static bool leaf(xmlNode *node, char *out, size_t size) {
  for (xmlNode *c = node->children; c; c = c->next)
    if (c->type != XML_TEXT_NODE && c->type != XML_CDATA_SECTION_NODE)
      return false;
  xmlChar *value = xmlNodeGetContent(node);
  if (!value) return false;
  size_t n = strlen((char *)value);
  bool ok = n < size;
  if (ok) memcpy(out, value, n + 1);
  xmlFree(value);
  return ok;
}

np_card_library *np_card_library_open(const char *manifest_path) {
  if (!manifest_path) return NULL;
  FILE *f = fopen(manifest_path, "rb");
  if (!f) return NULL;
  if (fseek(f, 0, SEEK_END)) { fclose(f); return NULL; }
  long size = ftell(f);
  rewind(f);
  if (size <= 0 || size > 1024 * 1024) { fclose(f); return NULL; }
  char *text = malloc((size_t)size);
  if (!text) { fclose(f); return NULL; }
  bool read_ok = fread(text, 1, size, f) == (size_t)size;
  fclose(f);
  xmlDoc *doc = read_ok ? xmlReadMemory(text, size, manifest_path, NULL,
      XML_PARSE_NONET | XML_PARSE_NOERROR | XML_PARSE_NOWARNING) : NULL;
  free(text);
  if (!doc) return NULL;
  np_card_library *library = calloc(1, sizeof *library);
  xmlNode *root = xmlDocGetRootElement(doc);
  bool ok = library && !doc->intSubset && !doc->extSubset && root &&
      !xmlStrcmp(root->name, BAD_CAST "library");
  xmlChar *version = root ? xmlGetProp(root, BAD_CAST "version") : NULL;
  ok = ok && version && !xmlStrcmp(version, BAD_CAST "1");
  xmlFree(version);
  if (ok) {
#ifdef _WIN32
    const bool windows = true;
#else
    const bool windows = false;
#endif
    ok = card_directory(manifest_path, windows, library->directory,
                        sizeof library->directory);
  }
  for (xmlNode *node = root ? root->children : NULL; ok && node; node = node->next) {
    if (node->type != XML_ELEMENT_NODE) continue;
    if (xmlStrcmp(node->name, BAD_CAST "card")) {
      ok = !xmlStrcmp(node->name, BAD_CAST "pac") || !xmlStrcmp(node->name, BAD_CAST "source");
      continue;
    }
    if (library->count == MAX_CARDS) { ok = false; break; }
    np_card_entry *e = &library->entries[library->count];
    xmlChar *kind = xmlGetProp(node, BAD_CAST "kind");
    if (kind && !xmlStrcmp(kind, BAD_CAST "hp67-xml")) e->kind = NP_CARD_HP67_XML;
    else if (kind && xmlStrcmp(kind, BAD_CAST "hp65-prog")) ok = false;
    xmlFree(kind);
    xmlChar *angle = xmlGetProp(node, BAD_CAST "angle");
    if (angle) {
      e->hp65_radian_hms = !xmlStrcmp(angle, BAD_CAST "rad") && e->kind == NP_CARD_HP65_PROG;
      ok &= e->hp65_radian_hms;
    }
    xmlFree(angle);
    xmlChar *start = xmlGetProp(node, BAD_CAST "start");
    if (start) {
      e->hp65_raw_start = !xmlStrcmp(start, BAD_CAST "resume") && e->kind == NP_CARD_HP65_PROG;
      ok &= e->hp65_raw_start;
    }
    xmlFree(start);
    unsigned seen = 0;
    for (xmlNode *c = node->children; ok && c; c = c->next) {
      if (c->type != XML_ELEMENT_NODE) continue;
      char *out = NULL; size_t capacity = 0; unsigned bit = 0;
#define FIELD(tag, member, flag) if (!xmlStrcmp(c->name, BAD_CAST tag)) { out = e->member; capacity = sizeof e->member; bit = flag; }
      FIELD("pac", pac, 1)
      else FIELD("id", card, 2)
      else FIELD("name", name, 1u << 12)
      else FIELD("first-track", first_track, 1u << 13)
      else FIELD("title", title, 4)
      else FIELD("file", file, 8)
      else FIELD("provenance", provenance, 16)
      else if (!xmlStrcmp(c->name, BAD_CAST "label")) {
        xmlChar *key = xmlGetProp(c, BAD_CAST "key");
        if (key && strlen((char *)key) == 1 && key[0] >= 'A' && key[0] <= 'E') {
          unsigned k = key[0] - 'A'; out = e->key_labels[k]; capacity = sizeof e->key_labels[k]; bit = 64u << k;
        }
        xmlFree(key);
      } else if (!xmlStrcmp(c->name, BAD_CAST "steps")) {
        char number[16]; bit = 32;
        ok = leaf(c, number, sizeof number) && number[0];
        unsigned value = 0;
        for (char *p = number; ok && *p; ++p) {
          if (*p < '0' || *p > '9' || value > 1000) ok = false;
          else value = value * 10 + (*p - '0');
        }
        e->steps = value;
        ok = ok && value <= (e->kind == NP_CARD_HP65_PROG ? 100u : 224u);
      }
#undef FIELD
      if (!bit || (seen & bit)) ok = false;
      seen |= bit;
      if (out) ok = ok && leaf(c, out, capacity);
    }
    ok = ok && (seen & 31) == 31 && e->pac[0] && e->card[0] && e->title[0] && e->provenance[0] &&
        e->file[0] && strcmp(e->file, ".") && strcmp(e->file, "..") &&
        !strchr(e->file, '/') && !strchr(e->file, '\\') && !strchr(e->file, ':');
    bool known_pac = false;
    for (xmlNode *p = root->children; p; p = p->next) {
      if (p->type != XML_ELEMENT_NODE || xmlStrcmp(p->name, BAD_CAST "pac")) continue;
      xmlChar *id = xmlGetProp(p, BAD_CAST "id");
      known_pac |= id && !strcmp((char *)id, e->pac);
      xmlFree(id);
    }
    ok = ok && known_pac;
    if (ok) declared_pac_name(root, e->pac, e->pac_name, sizeof e->pac_name);
    for (size_t i = 0; ok && i < library->count; ++i)
      if (!strcmp(e->pac, library->entries[i].pac) && !strcmp(e->card, library->entries[i].card)) ok = false;
    if (ok) ++library->count;
  }
  if (ok && !library->count) {
    bool declared = false;
    for (xmlNode *p = root->children; p; p = p->next) {
      if (p->type != XML_ELEMENT_NODE || xmlStrcmp(p->name, BAD_CAST "pac")) continue;
      xmlChar *id = xmlGetProp(p, BAD_CAST "id");
      declared |= id && np_card_valid_text((char *)id, 32, true);
      xmlFree(id);
    }
    ok = declared;
  }
  if (!ok) { xmlFreeDoc(doc); free(library); return NULL; }
  library->document = doc;
  return library;
}

void np_card_library_close(np_card_library *library) {
  if (library) xmlFreeDoc(library->document);
  free(library);
}

bool np_card_library_set_labels(np_card_library *library, size_t index,
                                const char *labels[5]) {
  if (!library || index >= library->count || !labels) return false;
  char staged[5][40] = {{0}};
  for (unsigned k = 0; k < 5; ++k) {
    if (!np_card_valid_label(labels[k],library->entries[index].kind==NP_CARD_HP65_PROG)) return false;
    strcpy(staged[k], labels[k]);
  }
  memcpy(library->entries[index].key_labels, staged, sizeof staged);
  return true;
}

bool np_card_library_write(const np_card_library *library, FILE *output) {
  if (!library || !output) return false;
  xmlDoc *doc = xmlCopyDoc(library->document, 1);
  if (!doc) return false;
  xmlNode *root = xmlDocGetRootElement(doc);
  if (!root) { xmlFreeDoc(doc); return false; }
  size_t index = 0;
  for (xmlNode *node = root->children; node; node = node->next) {
    if (node->type != XML_ELEMENT_NODE || xmlStrcmp(node->name, BAD_CAST "card")) continue;
    for (xmlNode *c = node->children, *next; c; c = next) {
      next = c->next;
      if (c->type == XML_ELEMENT_NODE && !xmlStrcmp(c->name, BAD_CAST "label")) {
        xmlUnlinkNode(c); xmlFreeNode(c);
      }
    }
    for (unsigned k = 0; k < 5; ++k) {
      xmlNode *label = xmlNewChild(node, NULL, BAD_CAST "label", NULL);
      if (!label) { xmlFreeDoc(doc); return false; }
      xmlNode *content = xmlNewText(BAD_CAST library->entries[index].key_labels[k]);
      if (!content) { xmlFreeDoc(doc); return false; }
      if (!xmlAddChild(label, content)) {
        xmlFreeNode(content); xmlFreeDoc(doc); return false;
      }
      char key[2] = { 'A' + k, 0 };
      if (!xmlNewProp(label, BAD_CAST "key", BAD_CAST key)) {
        xmlFreeDoc(doc); return false;
      }
    }
    ++index;
  }
  xmlChar *text = NULL; int size = 0;
  xmlDocDumpFormatMemoryEnc(doc, &text, &size, "UTF-8", 1);
  bool ok = text && size > 0 && size <= 1024 * 1024 && fwrite(text, 1, size, output) == (size_t)size && !ferror(output);
  xmlFree(text); xmlFreeDoc(doc);
  return ok;
}

size_t np_card_count(const np_card_library *library) {
  return library ? library->count : 0;
}

const np_card_entry *np_card_entry_at(const np_card_library *library,
                                      size_t index) {
  if (!library || index >= library->count)
    return NULL;
  return &library->entries[index];
}

bool np_card_data_path(const np_card_library *library, size_t index,
                       char *out, size_t size) {
  const np_card_entry *entry = np_card_entry_at(library, index);
  if (!entry || !out || !size)
    return false;
  /* Flat data files only: no traversal out of the manifest directory. */
  if (!entry->file[0] || strchr(entry->file, '/') || strchr(entry->file, '\\'))
    return false;
  int n = snprintf(out, size, "%s%s", library->directory, entry->file);
  if (n <= 0 || (size_t)n >= size) return false;
  FILE *f = fopen(out, "rb");
  if (!f) return false;
  fclose(f);
  return true;
}

bool np_card_compatible(np_app *a, const np_card_entry *entry) {
  if (!a || !a->kml || !entry) return false;
  const char *model = a->kml->model;
  return entry->kind == NP_CARD_HP65_PROG ? !strcmp(model, "65") :
         !strcmp(model, "67") || !strcmp(model, "97") ||
         (np_capabilities(a) & NP_CAP_HP41_CARD_READER);
}

bool np_card_translation_candidate(const np_app *app, const np_card_entry *entry) {
  if (!app || !app->kml || !entry || entry->kind != NP_CARD_HP65_PROG) return false;
  const char *model = app->kml->model;
  return !strcmp(model, "67") || !strcmp(model, "97") ||
         (np_capabilities((np_app *)app) & NP_CAP_HP41);
}

bool np_card_can_show(np_app *app, const np_card_entry *entry) {
  if (!app || !app->kml || !entry || (np_capabilities(app) & NP_CAP_HP41)) return false;
  if (entry->kind == NP_CARD_HP65_PROG)
    return np_card_compatible(app, entry) || np_card_translation_candidate(app, entry);
  return entry->kind == NP_CARD_HP67_XML && np_card_compatible(app, entry);
}

static bool same_card_program(const np_card_slot *shown, const np_card_entry *entry);

static bool card_translation(np_app *app, const np_card_library *library, size_t index,
                             bool bundled, np_program *program,
                             char ticket[NP_CARD_TRANSLATION_TICKET], char *message, size_t size) {
  ticket[0] = 0;
  const np_card_entry *entry = np_card_entry_at(library, index);
  if (!np_card_translation_candidate(app, entry)) {
    snprintf(message, size, "This card is incompatible with the current calculator.");
    return false;
  }
  const char *target = app->kml->model;
  char path[4200], text[65537];
  FILE *file = np_card_data_path(library, index, path, sizeof path) ? fopen(path, "rb") : NULL;
  size_t length = file ? fread(text, 1, sizeof text - 1, file) : 0;
  bool read = file && feof(file) && !ferror(file);
  if (file && fclose(file)) read = false;
  if (!read) {
    snprintf(message, size, "The card does not contain a readable HP-65 program.");
    return false;
  }
  text[length] = 0;
  np_prog_report report;
  unsigned hints = np_card_entry_keys(entry) | (entry->hp65_radian_hms ? NP_HP65_RADIAN_HMS : 0)
                   | (entry->hp65_raw_start ? NP_HP65_RAW_START : 0);
  np_hp65_card_verdict verdict = np_hp65_card_preflight(text, length, bundled, target, hints, program, &report);
  if (verdict == NP_HP65_CARD_INCOMPATIBLE) {
    snprintf(message, size, "%s", report.message);
    return false;
  }
  struct Sha_256 sha;
  uint8_t hash[SIZE_OF_SHA_256_HASH];
  sha_256_init(&sha, hash);
  sha_256_write(&sha, target, strlen(target));
  sha_256_write(&sha, text, length);
  /* HP-67/97 program words occupy the dedicated registers 0x10–0x2f. */
  for (unsigned address = 0x10; address < 0x30; address++) {
    uint64_t value;
    if (!sim_read_ram(app->sim, address, &value)) {
      snprintf(message, size, "The calculator's program memory could not be read.");
      return false;
    }
    sha_256_write(&sha, &value, sizeof value);
  }
  sha_256_close(&sha);
  for (size_t i = 0; i < sizeof hash; i++)
    snprintf(ticket + 2 * i, 3, "%02x", hash[i]);
  snprintf(message, size,
           "Translate from HP-65 to HP-%s (%d steps).\n"
           "This replaces program memory. The program may use register I, the lettered registers, "
           "register 0, and flags unused by the original program.%s%s",
           target, program->count, report.message[0] ? "\n\n" : "", report.message);
  return true;
}

bool np_card_translation_offer(np_app *app, const np_card_library *library, size_t index,
                               bool bundled, char ticket[NP_CARD_TRANSLATION_TICKET],
                               char *message, size_t size) {
  if (app && (np_capabilities(app) & NP_CAP_HP41))
    return np_card_hp41_offer(app, library, index, bundled, NULL, ticket, message, size);
  np_program program;
  return card_translation(app, library, index, bundled, &program, ticket, message, size);
}

bool np_card_translation_load(np_app *app, const np_card_library *library, size_t index,
                               bool bundled, const char *ticket, char *message, size_t size) {
  if (app && (np_capabilities(app) & NP_CAP_HP41))
    return np_card_hp41_load(app, library, index, bundled, NULL, ticket, message, size);
  if (!np_card_translation_candidate(app, np_card_entry_at(library, index))) {
    snprintf(message, size, "This card is incompatible with the current calculator.");
    return false;
  }
  uint8_t mode;
  if (!sim_get_switch(app->sim, !strcmp(app->kml->model, "67") ? 1 : 2, &mode) || mode != 1) {
    snprintf(message, size, "Switch to RUN before loading the translation.");
    return false;
  }
  if (app->card_busy) {
    snprintf(message, size, "Wait for the card reader to finish.");
    return false;
  }
  np_program program;
  char current[NP_CARD_TRANSLATION_TICKET];
  if (!card_translation(app, library, index, bundled, &program, current, message, size))
    return false;
  if (!ticket || strcmp(ticket, current)) {
    snprintf(message, size, "The card or program memory changed. Preview the translation again.");
    return false;
  }
  np_release(app);
  bool running = sim_running(app->sim);
  if (!running) sim_start(app->sim);
  np_prog_report report;
  bool ok = np_program_load(app, &program, &(np_prog_options){.clear=true, .recover=true},
                            &report) == NP_PROG_OK;
  if (!running) sim_stop(app->sim);
  if (ok) {
    app->programs_read++;
    np_card_slot shown = app->shown;
    np_card_remove(app);
    if (same_card_program(&shown, np_card_entry_at(library, index)))
      app->shown = shown;
    else
      np_card_show(app, library, index, message, size);
  }
  snprintf(message, size, "%s", ok ? "Translated card loaded." : report.message);
  return ok;
}

static size_t printed_card_id_length(const char *id) {
  size_t n = strlen(id);
  if (n > 2 && (id[n - 2] == '-' || id[n - 2] == '_') &&
      (id[n - 1] == '1' || id[n - 1] == '2')) n -= 2;
  return n;
}

static bool program_partner(const np_card_library *library, const np_card_entry *entry,
                            int wanted, crc_card_side_t *side) {
  /* Manifest IDs pair tracks even when their files follow different archive
     conventions. The printed name identifies the deck when the manifest
     numbers more than two sides under one title. */
  const char *name = np_card_display_name(entry);
  size_t length = printed_card_id_length(name);
  size_t id_length = printed_card_id_length(entry->card);
  for (size_t i = 0; i < np_card_count(library); i++) {
    const np_card_entry *candidate = np_card_entry_at(library, i);
    if (candidate == entry || candidate->kind != entry->kind ||
        strcmp(candidate->pac, entry->pac)) continue;
    const char *candidate_name = np_card_display_name(candidate);
    bool same_name = printed_card_id_length(candidate_name) == length &&
                     !strncmp(candidate_name, name, length);
    bool same_id = printed_card_id_length(candidate->card) == id_length &&
                   !strncmp(candidate->card, entry->card, id_length);
    if (wanted == 1 && entry->first_track[0]) {
      if (strcmp(entry->first_track, candidate->card)) continue;
    } else if (!same_name && !same_id) continue;
    char path[4200];
    if (np_card_data_path(library, i, path, sizeof path) && np_magcard_read(path, true, side) &&
        (side->word[0] >> 24) == (unsigned)wanted + 2)
      return true;
  }
  return false;
}

/* Keep the printed name when it fits. For longer names remove hyphens,
   then leading pac letters, keeping the number and revision or side. */
static size_t card_entry_label(np_app *app, const np_card_entry *entry, unsigned suffix,
                               uint8_t code[8192], size_t body_length, char label[8]) {
  char name[sizeof entry->name];
  size_t n = 0;
  for (const char *p = np_card_display_name(entry); *p; p++) {
    if (*p == ' ') continue;
    if (!strchr("ABCDEFGHIJKLMNOPQRSTUVWXYZabcde0123456789%<>$-+*=?/^~", *p) ||
        n == sizeof name - 1) {
      n = 0;
      break;
    }
    name[n++] = *p;
  }
  if (n > 7) {
    size_t kept = 0;
    for (size_t i = 0; i < n; i++)
      if (name[i] != '-') name[kept++] = name[i];
    n = kept;
  }
  char *start = name;
  if (n > 7) {
    while (*start >= 'A' && *start <= 'Z') { start++; n--; }
  }
  if (n && n <= 7 && !(n == 1 && strchr("ABCDEFGHIJabcde", *start))) {
    memcpy(label, start, n);
    label[n] = 0;
    if (!np_hp41_has_global_label(app, label)) {
      memmove(code + 4 + n, code + NP_HP41_ENTRY_LABEL_BYTES, body_length);
      code[0] = 0xc0;
      code[1] = code[3] = 0;
      code[2] = 0xf1 + n;
      memcpy(code + 4, label, n);
      return 4 + n + body_length;
    }
  }
  np_hp41_free_label(app, "CRD", suffix, label);
  np_hp41_entry_label(label, code);
  return NP_HP41_ENTRY_LABEL_BYTES + body_length;
}

/* Topcat program-card header: side, track count, flags 0–3, angle,
   display digits and display mode. See tools/pac_collection.py. */
static void reader_card_settings(uint32_t header, char *text, size_t size) {
  const char *const angles[] = {"DEG", "RAD", "GRAD"};
  unsigned angle = (header >> 12) & 15, digits = (header >> 8) & 15;
  const char *format = (header & 255) == 0x22 ? "FIX" :
                       (header & 255) == 0x00 ? "SCI" :
                       (header & 255) == 0x40 ? "ENG" : NULL;
  char display[24] = "";
  if (format && digits <= 9)
    snprintf(display, sizeof display, "%s %u, ", format, digits);
  unsigned flags = (header >> 16) & 15;
  snprintf(text, size, " Card setup: %s%s%s%s 00, %s 01, %s 02.%s",
           angle < 3 ? angles[angle] : "", angle < 3 ? ", " : "", display,
           flags & 8 ? "SF" : "CF", flags & 4 ? "SF" : "CF", flags & 2 ? "SF" : "CF",
           flags & 1 ? " The original card has flag 3 set." : "");
}

static bool load_82104a(np_app *a, const np_card_library *library, const np_card_entry *entry,
                       const char *path, bool apply, char *message, size_t capacity, bool *blocked) {
  *blocked = false;
  crc_card_side_t side;
  if (!np_magcard_read(path, true, &side)) {
    snprintf(message, capacity, "Could not read this card side.");
    return false;
  }
  np_prog_report report = {0};
  unsigned type = side.word[0] >> 24;
  if (type == 1 || type == 2) {
    np_hp41_room room;
    *blocked = !np_hp41_room_for(a, 0, &room) || room.size < 26;
    bool ok = np_hp41_card_data(a, &side, apply, &report);
    snprintf(message, capacity, "%s", report.message);
    return ok;
  }
  if (type != 3 && type != 4) {
    snprintf(message, capacity, "This side is not a recognized HP-67/97 program or data track.");
    return false;
  }
  np_hp41_room room;
  if (!np_hp41_room_for(a, 0, &room) || room.size < 26) {
    *blocked = true;
    snprintf(message, capacity, "Set SIZE 026 or higher before reading a 67/97 program card.");
    return false;
  }
  crc_card_side_t sides[2];
  size_t count = 1;
  sides[type - 3] = side;
  if (type == 4) {
    if (!program_partner(library, entry, 1, &sides[0])) {
      snprintf(message, capacity,
               "The 82104A needs a matching side 1. It cannot merge HP-67/97 program tracks into a program already in memory.");
      return false;
    }
    count = 2;
  }
  uint8_t code[8192];
  size_t label_bytes = NP_HP41_ENTRY_LABEL_BYTES;
  size_t length;
  unsigned features = 0;
  bool ok = np_hp41_card_program(a, sides, count, code + label_bytes, sizeof code - label_bytes,
                                  &length, &features, &report);
  if (!ok && count == 1 && strstr(report.message, "Insert card side 2") &&
      program_partner(library, entry, 2, &sides[1])) {
    count = 2;
    ok = np_hp41_card_program(a, sides, count, code + label_bytes, sizeof code - label_bytes,
                               &length, &features, &report);
  }
  if (!ok) {
    snprintf(message, capacity, "%s", report.message);
    return false;
  }
  const char *keys = np_hp41_card_entry_keys(code + label_bytes, length);
  char label[8];
  length = card_entry_label(a, entry, sides[0].word[33], code, length, label);
  if (!np_hp41_append_program(a, code, length, false, message, capacity)) {
    *blocked = true;
    snprintf(message, capacity, "The program needs %zu bytes and %d are free. Remove programs or reduce SIZE to at least 026.",
             length, room.room);
    return false;
  }
  char settings[112];
  reader_card_settings(sides[0].word[0], settings, sizeof settings);
  const char *notice = "";
  if (!strcmp(entry->file, "MA-03A.xml") || !strcmp(entry->file, "MA-03A-2.xml"))
    notice = "\nWarning: The worked conversion gives 2,236 instead of 65,472 on the reader.";
  if (!strcmp(entry->file, "GM-06A.xml") || !strcmp(entry->file, "GM-06A-2.xml"))
    notice = "\nWarning: The worked game gives 18.62 instead of 5.62 on the reader.";
  if (features & NP_HP41_CARD_MERGES)
    notice = "\nWarning: MRG stops with MRG ERR. The reader cannot merge this HP-67/97 program at run time.";
  const char *indirect = features & NP_HP41_CARD_INDIRECT_BRANCH
    ? "\nWarning: " NP_HP41_CARD_INDIRECT_NOTICE : "";
  if (!apply) {
    snprintf(message, capacity,
             "%s%sAppend %zu bytes from %zu track%s (%d free). Keep SIZE at 026 or higher. "
             "GTO \"%s\", turn on USER, and press %s.%s%s",
             *notice ? notice + 1 : "", *notice ? "\n\n" : "",
             length, count, count == 1 ? "" : "s", room.room, label, keys, settings, indirect);
    return true;
  }
  if (!np_hp41_append_program(a, code, length, true, message, capacity)) return false;
  a->programs_read++;
  snprintf(message, capacity, "The 82104A read %zu track%s and appended the program. Position with GTO \"%s\".%s%s%s",
           count, count == 1 ? "" : "s", label, settings, notice, indirect);
  return true;
}

bool np_card_preview_hp41(np_app *a, const np_card_library *library, size_t index,
                          char *message, size_t capacity) {
  char ticket[NP_CARD_TRANSLATION_TICKET];
  return np_card_hp41_preview(a, library, index, false, NULL, ticket, message, capacity) ==
         NP_CARD_HP41_READY;
}

#include "card_library_hp41.inc"

void np_card_sync_labels(np_app *a,const np_card_entry *e) {
  if (!a || !a->card || !e || strcmp(a->slot.pac,e->pac) ||
      strcmp(a->slot.id,e->card) || strcmp(a->slot.file,e->file)) return;
  memcpy(a->slot.labels,e->key_labels,sizeof a->slot.labels);
  a->card_revision++;
}

/* Catalog pairs, including two independent programs with first-track ROM
   headers, use BASE / BASE-2 or BASE-1 / BASE-2. Longer decks continue
   with BASE-3 / BASE-4. A printed catalog number alone is not a suffix. */
static int named_side(const np_card_library *lib,const np_card_entry *e,const char *name) {
  for (size_t i=0;i<lib->count;i++) {
    const np_card_entry *other=&lib->entries[i];
    if (other->kind==e->kind && !strcmp(other->pac,e->pac) &&
        !strcmp(np_card_display_name(other),name)) return (int)i;
  }
  return -1;
}

static int opposite_side(const np_card_library *lib,const np_card_entry *e,unsigned *side) {
  const char *name=np_card_display_name(e), *dash=strrchr(name,'-');
  char base[32], sibling[48];
  strcpy(base,name);
  unsigned n=1;
  if (dash && dash[1] && strspn(dash+1,"0123456789")==strlen(dash+1) && strlen(dash+1)<=3) {
    base[dash-name]=0;
    snprintf(sibling,sizeof sibling,"%s-1",base);
    if (named_side(lib,e,base)>=0 || named_side(lib,e,sibling)>=0)
      n=(unsigned)atoi(dash+1);
    else strcpy(base,name);
  }
  if (!n) return -1;
  unsigned partner=n%2 ? n+1 : n-1;
  snprintf(sibling,sizeof sibling,"%s-%u",base,partner);
  int i=named_side(lib,e,sibling);
  if (i<0 && partner==1) i=named_side(lib,e,base);
  if (i>=0) *side=n%2 ? 1 : 2;
  return i;
}

/* Return the protect bit for the supplied track using its on-disk format. */
static bool track_protected(const char *path, np_card_kind kind, bool *protected) {
  if (kind == NP_CARD_HP65_PROG) {
    np_card_slot slot = {.side = 1};
    if (!np_hp65_card_lettering(path, &slot)) return false;
    *protected = (slot.clipped >> (slot.side - 1)) & 1;
  } else {
    crc_card_side_t track;
    if (!np_magcard_read(path, false, &track)) return false;
    *protected = track.write_protect;
  }
  return true;
}

/* The card name and pac survive state restoration and relabeling. In the
   Users' Library, the program number can have a letter for its card, followed
   by a dash and side number. HP applications use A1/A2 (and in some 67/97
   decks A1/B2) for numbered cards. Keep a bare A or B: for example, STD 01A
   and STD 01B in the HP-65 Standard Pac are different programs. */
static size_t card_program_length(const char *pac, const char *name, np_card_kind kind) {
  size_t n = strlen(name);
  const char *side = strrchr(name, '-');
  if (side && side > name && side[1] >= '1' && side[1] <= '9' && !side[2])
    n = (size_t)(side - name);
  if (!strncmp(pac, "ul-", 3)) {
    if (n >= 2 && name[n-1] >= 'a' && name[n-1] <= 'z' &&
        isdigit((unsigned char)name[n-2])) n--;
  } else if (n >= 3 && isdigit((unsigned char)name[n-3]) &&
             name[n-2] >= 'A' && name[n-2] <= 'Z' &&
             name[n-1] >= '1' && name[n-1] <= '9') {
    n -= kind == NP_CARD_HP65_PROG ? 1 : 2;
  }
  return n;
}

static bool same_card_program(const np_card_slot *shown, const np_card_entry *entry) {
  if (!*shown->id || strcmp(shown->pac, entry->pac)) return false;
  const char *name = np_card_display_name(entry);
  size_t n = card_program_length(entry->pac, name, entry->kind);
  return card_program_length(shown->pac, shown->name, entry->kind) == n &&
         !strncmp(shown->name, name, n);
}

bool np_card_load_report(np_app *a, const np_card_library *library, size_t index,
                         char *message, size_t capacity) {
  char path[4200];
  snprintf(message, capacity, "Card load failed. Check RUN mode and the card reader.");
  if (!a || !np_card_data_path(library, index, path, sizeof path))
    return false;
  const np_card_entry *entry = np_card_entry_at(library, index);
  if (a->card_busy || !np_card_compatible(a, entry)) return false;
  if (np_capabilities(a) & NP_CAP_HP41_CARD_READER) {
    bool blocked;
    return load_82104a(a, library, entry, path, true, message, capacity, &blocked);
  }
  if (entry->kind == NP_CARD_HP67_XML) {
    uint8_t position;
    int sw = !strcmp(a->kml->model, "67") ? 1 : 2;
    if (!sim_get_switch(a->sim, sw, &position) || position != 1) {
      snprintf(message, capacity, "Switch to RUN before loading a library card.");
      return false;
    }
  }
  if (entry->kind == NP_CARD_HP65_PROG) {
    uint8_t position;
    if (!sim_get_switch(a->sim,1,&position) || position!=0) {
      snprintf(message,capacity,"Switch to RUN before loading a library card.");
      return false;
    }
  }
  unsigned completed = a->card_completed;
  xmlChar *media=xmlGetProp(xmlDocGetRootElement(library->document),BAD_CAST "media");
  bool application=strcmp(entry->pac,"user-created") && !xmlStrEqual(media,BAD_CAST "user");
  xmlFree(media);
  np_card_slot shown = a->shown;
  bool ok = np_card_insert(a, path, false, application);
  if (!ok) {
    a->shown = shown;
    return false;
  }
  for (int i = 0; i < BUSY_LIMIT && a->card_busy; i++)
    sim_advance(a->sim, 10000);
  ok = !a->card_busy && a->card_completed != completed;
  if (ok && entry->kind == NP_CARD_HP67_XML && ((crc_card_side_t *)a->card)->write_blocked) {
    a->shown = shown;
    snprintf(message, capacity, "The calculator tried to record on the write-protected library card.");
    return false;
  }
  if (!ok || same_card_program(&shown, entry)) a->shown = shown;
  if (ok) {
    strcpy(a->slot.pac,entry->pac);
    strcpy(a->slot.id,entry->card);
    strcpy(a->slot.file,entry->file);
    strcpy(a->slot.name,np_card_display_name(entry));
    if (!a->slot.labelled) {
      strcpy(a->slot.title,entry->title);
      memcpy(a->slot.labels,entry->key_labels,sizeof a->slot.labels);
    }
    unsigned side=a->slot.side;
    int other=opposite_side(library,entry,&side);
    if (application) a->slot.clipped=3;
    else if (other >= 0) {
      /* Some independent tracks both carry a side-one program header.
         Map their own flags to the physical ends indicated by the catalog. */
      unsigned active = (a->slot.clipped >> (a->slot.side-1)) & 1u;
      bool opposite = (a->slot.clipped >> (2-a->slot.side)) & 1u;
      if (np_card_data_path(library, (size_t)other, path, sizeof path))
        track_protected(path, entry->kind, &opposite);
      a->slot.clipped = (active << (side-1)) | ((unsigned)opposite << (2-side));
    }
    a->slot.side=side;
    snprintf(message, capacity, "Loaded %s%s.%s%s%s", np_card_display_name(entry),
             application ? " (write-protected)" : "", *a->shown.id ? " " : "",
             a->shown.name, *a->shown.id ? " stays shown above A–E." : "");
  }
  return ok;
}

/* Put a library card on the band without reading it. The first card of a
   program can stay shown while the rest are loaded. The slot is filled as
   np_card_load_report fills the reader's. */
bool np_card_show(np_app *a, const np_card_library *library, size_t index,
                  char *message, size_t capacity) {
  char path[4200];
  snprintf(message, capacity, "This calculator cannot show that card.");
  const np_card_entry *entry = np_card_entry_at(library, index);
  if (!np_card_can_show(a, entry)) return false;
  xmlChar *media=xmlGetProp(xmlDocGetRootElement(library->document),BAD_CAST "media");
  bool application=strcmp(entry->pac,"user-created") && !xmlStrEqual(media,BAD_CAST "user");
  xmlFree(media);
  np_card_slot s = {.side = 1, .source_hp65 = entry->kind == NP_CARD_HP65_PROG &&
                                             strcmp(a->kml->model, "65") != 0};
  strcpy(s.pac,entry->pac);
  strcpy(s.id,entry->card);
  strcpy(s.file,entry->file);
  strcpy(s.name,np_card_display_name(entry));
  strcpy(s.title,entry->title);
  memcpy(s.labels,entry->key_labels,sizeof s.labels);
  unsigned side=1;
  int other=opposite_side(library,entry,&side);
  s.side=side;
  if (application) s.clipped=3;
  else {
    bool active=false, opposite=false;
    if (np_card_data_path(library, index, path, sizeof path)) track_protected(path, entry->kind, &active);
    if (other >= 0 && np_card_data_path(library, (size_t)other, path, sizeof path))
      track_protected(path, entry->kind, &opposite);
    s.clipped = ((unsigned)active << (side-1)) | ((unsigned)opposite << (2-side));
  }
  const np_card_slot *old = &a->shown;
  bool changed = old->side != s.side || old->clipped != s.clipped || old->source_hp65 != s.source_hp65 ||
                 old->labelled != s.labelled || strcmp(old->pac, s.pac) || strcmp(old->id, s.id) ||
                 strcmp(old->file, s.file) || strcmp(old->name, s.name) || strcmp(old->title, s.title);
  for (int i = 0; i < 5; i++)
    if (strcmp(old->labels[i], s.labels[i])) changed = true;
  if (changed) np_set_changed(a, true);
  a->shown = s;
  a->card_revision++;
  a->dirty = true;
  snprintf(message, capacity, "%s is shown above A–E. Memory is unchanged. It stays shown while you load "
           "cards from the same program.",
           s.name);
  return true;
}

bool np_card_load(np_app *a, const np_card_library *library, size_t index) {
  char message[256];
  return np_card_load_report(a, library, index, message, sizeof message);
}

/* ---- The package's card inventory (models.json "card_pacs") ------------- */
typedef struct { const char *p, *end; } json_cursor;
static void json_space(json_cursor *c) {
  while (c->p < c->end && (*c->p == ' ' || *c->p == '\t' || *c->p == '\n' || *c->p == '\r')) c->p++;
}
/* A string at the cursor, copied into out when it has no escape and fits
   (out[0] = 0 otherwise). False when it is not a closed string. */
static bool json_string(json_cursor *c, char *out, size_t size) {
  if (out && size) out[0] = 0;
  if (c->p >= c->end || *c->p != '"') return false;
  const char *start = ++c->p;
  bool plain = true;
  while (c->p < c->end && *c->p != '"') {
    if (*c->p == '\\') { plain = false; if (++c->p >= c->end) return false; }
    c->p++;
  }
  if (c->p >= c->end) return false;
  size_t n = (size_t)(c->p - start);
  c->p++;
  if (out && plain && n < size) { memcpy(out, start, n); out[n] = 0; }
  return true;
}
/* Skip one value of any kind. */
static bool json_skip(json_cursor *c) {
  json_space(c);
  if (c->p >= c->end) return false;
  if (*c->p == '"') return json_string(c, NULL, 0);
  if (*c->p == '{' || *c->p == '[') {
    int depth = 0;
    while (c->p < c->end) {
      char ch = *c->p;
      if (ch == '"') { if (!json_string(c, NULL, 0)) return false; continue; }
      if (ch == '{' || ch == '[') depth++;
      else if (ch == '}' || ch == ']') { if (--depth == 0) { c->p++; return true; } }
      c->p++;
    }
    return false;
  }
  while (c->p < c->end && !strchr(",}] \t\r\n", *c->p)) c->p++;
  return true;
}
/* Step through an object's members: on entry the cursor is at '{' (first) or
   after a value; returns true with key filled and the cursor at the value,
   false at the closing brace (*ok stays true) or on malformed text (*ok false). */
static bool json_member(json_cursor *c, bool first, char *key, size_t size, bool *ok) {
  json_space(c);
  if (first) { if (c->p >= c->end || *c->p != '{') { *ok = false; return false; } c->p++; json_space(c); }
  else if (c->p < c->end && *c->p == ',') { c->p++; json_space(c); }
  else if (c->p < c->end && *c->p == '}') { c->p++; return false; }
  else { *ok = false; return false; }
  if (first && c->p < c->end && *c->p == '}') { c->p++; return false; }
  if (!json_string(c, key, size)) { *ok = false; return false; }
  json_space(c);
  if (c->p >= c->end || *c->p != ':') { *ok = false; return false; }
  c->p++;
  json_space(c);
  return true;
}
int np_card_inventory_collections(const char *json, size_t length, char ids[][64], int max) {
  json_cursor c = {json, json + length};
  char key[64];
  bool ok = true;
  for (bool first = true; json_member(&c, first, key, sizeof key, &ok); first = false) {
    if (strcmp(key, "card_pacs")) { if (!json_skip(&c)) return -1; continue; }
    for (bool inner = true; json_member(&c, inner, key, sizeof key, &ok); inner = false) {
      if (strcmp(key, "collections")) { if (!json_skip(&c)) return -1; continue; }
      if (c.p >= c.end || *c.p != '[') return -1;
      c.p++;
      int count = 0;
      for (bool element = false;; element = true) {
        json_space(&c);
        if (c.p < c.end && *c.p == ']') return count;
        if (element) {
          if (c.p >= c.end || *c.p != ',') return -1;
          c.p++;
          json_space(&c);
        }
        if (c.p >= c.end || *c.p != '{') return -1;
        char id[64] = "";
        bool member_ok = true;
        for (bool m = true; json_member(&c, m, key, sizeof key, &member_ok); m = false) {
          if (!strcmp(key, "id") && c.p < c.end && *c.p == '"') { if (!json_string(&c, id, sizeof id)) return -1; }
          else if (!json_skip(&c)) return -1;
        }
        if (!member_ok) return -1;
        if (id[0]) {
          if (count < max) strcpy(ids[count], id);
          count++;
        }
      }
    }
    return -1;   /* card_pacs without a collections array */
  }
  return -1;
}
