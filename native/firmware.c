/* SPDX-License-Identifier: GPL-2.0-or-later */
/* Firmware choice for one model's skins (native/firmware.h). */
#include "firmware.h"
#include <libxml/parser.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <strings.h>

/* Each model's firmware, the model's own first, with the label the user
   sees. Labels from the Q2 (0.16) as root worded them; the 01's follow
   the 35's and 45's. */
static const struct {
  const char *name, *label;
} firmware[][4] = {
  {{"01", "01 (original microcode)"},
   {"01-patent", "01 (patent microcode)"}},
  {{"12c", "12C (original)"},
   {"12c-improved", "12C improved (CLx backspace, 15C-style number entry)"}},
  {{"15c", "15C (original, 64 registers)"},
   {"15c-ce", "15C CE (99 registers)"},
   {"15c-192", "15C CE 15.2 mode (195 registers)"}},
  {{"16c", "16C (original)"},
   {"16c-extended", "16C Extended Memory"},
   {"16c-plus", "16C+ (128-bit word size)"}},
  {{"21", "21 (original)"}, {"21-lp", "Panamatik LP"}},
  {{"22", "22 (original)"}, {"22-lp", "Panamatik LP"}},
  {{"25c", "25C (original)"}, {"25c-lp", "Panamatik LP"}},
  {{"27", "27 (original)"}, {"27-lp", "Panamatik LP"}},
  {{"29c", "29C (original)"}, {"29c-lp", "Panamatik LP"}},
  {{"25", "25 (original)"}, {"25-lp", "Panamatik LP"}},
  {{"31e", "31E (original)"}, {"31e-lp", "Panamatik LP"}},
  {{"32e", "32E (original)"}, {"32e-lp", "Panamatik LP"}},
  {{"33e", "33E (original)"}, {"33e-lp", "Panamatik LP"}},
  {{"33c", "33C (original)"}, {"33c-lp", "Panamatik LP"}},
  {{"34c", "34C (original)"}, {"34c-lp", "Panamatik LP"}},
  {{"37e", "37E (original)"}, {"37e-lp", "Panamatik LP"}},
  {{"38e", "38E (original)"}, {"38e-lp", "Panamatik LP"}},
  {{"38c", "38C (original)"}, {"38c-lp", "Panamatik LP"}},
  {{"35", "35 (later microcode)"},
   {"35-early", "35 (early microcode)"}},
  {{"45", "45 (later microcode)"},
   {"45-early", "45 (early microcode)"}},
  {{"80", "80 (patent version)"},
   {"80-regular", "80 (Teenix's regular version)"}},
};
enum { FAMILIES = sizeof firmware / sizeof firmware[0], PER = 4 };

static const char *base_of(const char *path) {
  const char *s = strrchr(path, '/'), *b = strrchr(path, '\\');
  if (b && (!s || b > s))
    s = b;
  return s ? s + 1 : path;
}
/* name = the file name of path without ".ncd". */
static void stem(const char *path, char *name, size_t size) {
  snprintf(name, size, "%s", base_of(path));
  char *dot = strrchr(name, '.');
  if (dot && !strcmp(dot, ".ncd"))
    *dot = 0;
}
static bool beside(const char *source, const char *name, char *path, size_t size) {
  size_t dir = (size_t)(base_of(source) - source);
  int n = snprintf(path, size, "%.*s%s.ncd", (int)dir, source, name);
  return n > 0 && (size_t)n < size;
}

/* The built-ins have permanent names and labels. Keep a snapshot of extra
   names per open calculator so a menu click always identifies the same file,
   even when someone adds or removes a file while the menu is open. */
#if !defined(__ANDROID__) && !defined(__EMSCRIPTEN__) && !defined(NP_LITE_CORE)
#define DESKTOP_FIRMWARE 1
#include "proc_capricorn.h"
#include <dirent.h>
#include <sys/stat.h>
#ifdef _WIN32
#include <windows.h>
#endif

typedef char extra_name[64];
struct firmware_face {
  struct firmware_face *next;
  char path[];
};
struct np_firmware_files {
  char *original, *skin;
  struct firmware_face *faces;
  extra_name *names;
  int count, capacity;
  const char *builtin[PER];
  int builtins;
  char *listed_for;   /* the firmware that ran when the list was made */
};
/* Where to look, for which model and running firmware: an open calculator's,
   or a search's own copy of them (np_firmware_search). */
typedef struct {
  struct np_firmware_files *files;
  const char *model, *ncd;
} place;
static place place_of(np_app *a) {
  return (place){a->firmware_files, a->kml->model, a->ncd};
}

static bool same_folder(const char *left, const char *right) {
  if (!left || !right) return false;
  size_t n = (size_t)(base_of(left) - left);
  if (n != (size_t)(base_of(right) - right)) return false;
#ifdef _WIN32
  for (size_t i = 0; i < n; i++) {
    if ((left[i] == '/' || left[i] == '\\') && (right[i] == '/' || right[i] == '\\')) continue;
    if (strncasecmp(left + i, right + i, 1)) return false;
  }
  return true;
#else
  return !strncmp(left, right, n);
#endif
}
/* Keep paths from the desktop's existing catalog. A later rescan may
   replace the catalog while this calculator is still open. */
static void add_face(struct np_firmware_files *files, const char *kml) {
  if (!files || same_folder(files->original, kml)) return;
  struct firmware_face **at = &files->faces;
  while (*at) {
    if (same_folder((*at)->path, kml)) return;
    at = &(*at)->next;
  }
  *at = malloc(sizeof **at + strlen(kml) + 1);
  if (!*at) return;
  (*at)->next = NULL;
  strcpy((*at)->path, kml);
}
void np_firmware_add_face(np_app *a, const char *kml) {
  add_face(a->firmware_files, kml);
}
void np_firmware_skin(np_app *a, const char *kml) {
  struct np_firmware_files *files = a->firmware_files;
  if (!files) {
    files = calloc(1, sizeof *files);
    if (!files) return;
    files->original = strdup(a->ncd);
    if (!files->original) { free(files); return; }
    a->firmware_files = files;
  }
  files->builtins = -1;
  files->count = 0;
  free(files->skin);
  files->skin = same_folder(kml, files->original) ? NULL : strdup(kml);
}
static void files_free(struct np_firmware_files *files) {
  if (!files) return;
  free(files->names);
  while (files->faces) {
    struct firmware_face *face = files->faces;
    files->faces = face->next;
    free(face);
  }
  free(files->original);
  free(files->skin);
  free(files->listed_for);
  free(files);
}
void np_firmware_free(np_app *a) {
  files_free(a->firmware_files);
}

static bool own_name(const char *model, const char *name) {
  const char *allowed = "ABCDEFGHIJKLMNOPQRSTUVWXYZabcdefghijklmnopqrstuvwxyz0123456789-_";
  size_t n = strlen(model);
  if (!n || n > 22 || strspn(model, allowed) != n ||
      strncmp(name, model, n) || name[n] != '-') return false;
  const char *suffix = name + n + 1;
  size_t length = strspn(suffix, allowed);
  if (!length || length > 40 || suffix[length]) return false;
  for (int f = 0; f < FAMILIES; f++)
    for (int i = 0; i < PER && firmware[f][i].name; i++)
      if (!strcasecmp(name, firmware[f][i].name)) return false;
  return true;
}
static bool regular_file(const char *path) {
#ifdef _WIN32
  DWORD attributes = GetFileAttributesA(path);
  return attributes != INVALID_FILE_ATTRIBUTES &&
         !(attributes & (FILE_ATTRIBUTE_DIRECTORY | FILE_ATTRIBUTE_REPARSE_POINT | FILE_ATTRIBUTE_DEVICE));
#else
  struct stat info;
  return !lstat(path, &info) && S_ISREG(info.st_mode);
#endif
}
static int by_name(const void *a, const void *b) {
  return strcmp(a, b);
}
static void scan_folder(place at, const char *source) {
  char path[sizeof ((np_app *)0)->ncd];
  size_t dirlen = (size_t)(base_of(source) - source);
  snprintf(path, sizeof path, "%.*s", (int)dirlen, source);
  DIR *dir = opendir(dirlen ? path : ".");
  if (!dir) return;
  struct np_firmware_files *files = at.files;
  struct dirent *entry;
  while ((entry = readdir(dir))) {
    size_t len = strlen(entry->d_name);
    if (len <= 4 || len - 4 >= sizeof(extra_name) || strcmp(entry->d_name + len - 4, ".ncd")) continue;
    extra_name name;
    memcpy(name, entry->d_name, len - 4);
    name[len - 4] = 0;
    if (!own_name(at.model, name) || !beside(source, name, path, sizeof path)) continue;
#ifdef DT_REG
    if (entry->d_type != DT_REG && (entry->d_type != DT_UNKNOWN || !regular_file(path))) continue;
#else
    if (!regular_file(path)) continue;
#endif
    if (files->count == files->capacity) {
      if (files->capacity > INT_MAX / 2) break;
      int capacity = files->capacity ? files->capacity * 2 : 8;
      if ((size_t)capacity > SIZE_MAX / sizeof(extra_name)) break;
      extra_name *more = realloc(files->names, (size_t)capacity * sizeof(extra_name));
      if (!more) break;
      files->capacity = capacity;
      files->names = more;
    }
    strcpy(files->names[files->count++], name);
  }
  closedir(dir);
}
/* File lists names. A selection or restore checks only the requested
   name, in the same folders, without reading any directory. */
static bool visit_folder(place at, const char *source, const char *name, char *path, size_t size) {
  if (name) return beside(source, name, path, size) && regular_file(path);
  scan_folder(at, source);
  return false;
}
static bool own_path(place at, const char *name, char *path, size_t size) {
  struct np_firmware_files *files = at.files;
  if (!files || (name && !own_name(at.model, name))) return false;
  if (visit_folder(at, files->original, name, path, size) ||
      (files->skin && visit_folder(at, files->skin, name, path, size))) return true;
  /* A skin change leaves the running firmware's full path in at.ncd. */
  if (!same_folder(at.ncd, files->original) && !same_folder(at.ncd, files->skin) &&
      visit_folder(at, at.ncd, name, path, size)) return true;
  for (struct firmware_face *face = files->faces; face; face = face->next)
    if (!same_folder(face->path, files->skin) && !same_folder(face->path, at.ncd) &&
        visit_folder(at, face->path, name, path, size)) return true;
  return false;
}
static int scan(place at) {
  struct np_firmware_files *files = at.files;
  if (!files) return 0;
  files->count = 0;
  own_path(at, NULL, NULL, 0);
  if (files->count > 1) {
    qsort(files->names, files->count, sizeof(extra_name), by_name);
    int n = 1;
    for (int i = 1; i < files->count; i++)
      if (strcmp(files->names[i], files->names[n-1])) {
        if (i != n) strcpy(files->names[n], files->names[i]);
        n++;
      }
    files->count = n;
  }
  return files->count;
}

/* Validate the very simulator that would replace the old one. The NCD
   reader has already checked the file size, XML, chips and ROM bounds. */
bool np_firmware_compatible(np_app *a, sim_t *next) {
  if (!a->firmware_files || !own_name(a->kml->model, np_firmware_current(a))) return true;
  calcdef_t *live = sim_get_calcdef(a->sim), *candidate = sim_get_calcdef(next);
  if (calcdef_get_arch(candidate) != calcdef_get_arch(live) ||
      calcdef_get_platform(candidate) != calcdef_get_platform(live)) return false;
  const char *model = calcdef_get_model_name(candidate);
  if (!strcasecmp(model, a->kml->model))
    return !np_is_hp75(a) || capricorn_ensure_roms(next, a->firmware_files->original);
  /* A copy of 35-early, for example, still says 35-early in its XML. */
  for (int f = 0; f < FAMILIES; f++)
    if (!strcmp(a->kml->model, firmware[f][0].name))
      for (int i = 1; i < PER && firmware[f][i].name; i++)
        if (!strcasecmp(model, firmware[f][i].name)) return true;
  return false;
}
#else
void np_firmware_skin(np_app *a, const char *kml) { (void)a; (void)kml; }
void np_firmware_free(np_app *a) { (void)a; }
bool np_firmware_compatible(np_app *a, sim_t *next) { (void)a; (void)next; return true; }
#endif

static bool present(const char *path) {
  FILE *f = fopen(path, "rb");
  if (f)
    fclose(f);
  return f != NULL;
}
static bool listed_file(const char *path) {
#ifdef DESKTOP_FIRMWARE
  struct stat info;
  return !stat(path, &info) && S_ISREG(info.st_mode);
#else
  return present(path);
#endif
}
static const char *original(np_app *a) {
#ifdef DESKTOP_FIRMWARE
  if (a->firmware_files) return a->firmware_files->original;
#endif
  return a->ncd;
}
static bool sibling(np_app *a, const char *name, char *path, size_t size) {
  return beside(original(a), name, path, size);
}
static int family_of(const char *rom) {
  char name[256];
  stem(rom, name, sizeof name);
  for (int f = 0; f < FAMILIES; f++)
    for (int i = 0; i < PER && firmware[f][i].name; i++)
      if (!strcmp(firmware[f][i].name, name))
        return f;
  return -1;
}
static int family(np_app *a) {
  return family_of(original(a));
}
void np_firmware_default_for_skin(np_app *a) {
  const char *rom = a->kml->rom_fn;
  const char *model = a->kml->model;
  if (!rom && !strcmp(model, "80")) rom = NP_HP80_DEFAULT ".ncd";
  if (!rom) return;
  for (int f = 0; f < FAMILIES; f++) {
    if (strcmp(firmware[f][0].name, model)) continue;
    for (int i = 0; i < PER && firmware[f][i].name; i++) {
      const char *name = firmware[f][i].name;
      size_t len = strlen(name);
      char path[sizeof a->ncd];
      if (!strncmp(rom, name, len) && !strcmp(rom + len, ".ncd") &&
          sibling(a, name, path, sizeof path) && present(path)) {
        strcpy(a->ncd, path);
        return;
      }
    }
    return;
  }
}

/* The family's firmware present in the folder, in table order. */
static int offered_beside(const char *rom, int out[PER]) {
  int f = family_of(rom), n = 0;
  char path[4096];
  if (f < 0)
    return 0;
  for (int i = 0; i < PER && firmware[f][i].name; i++)
    if (beside(rom, firmware[f][i].name, path, sizeof path) && listed_file(path))
      out[n++] = i;
  return n;
}
static int offered(np_app *a, int out[PER]) {
  return a ? offered_beside(original(a), out) : 0;
}
#ifdef DESKTOP_FIRMWARE
static int list_files(place at) {
  struct np_firmware_files *files = at.files;
  int list[PER], n = offered_beside(files->original, list), extra = scan(at), f = family_of(files->original);
  char now[256];
  stem(at.ncd, now, sizeof now);
  for (int i = 0; i < n; i++) files->builtin[i] = firmware[f][list[i]].name;
  /* Keep the original available if the running custom file was removed. */
  if (f < 0 && (extra || own_name(at.model, now)))
    files->builtin[n++] = at.model;
  files->builtins = n;
  free(files->listed_for);
  files->listed_for = strdup(at.ncd);
  return n + extra;
}

struct np_firmware_search {
  struct np_firmware_files *files;
  char *model, *ncd;
};
void np_firmware_search_free(np_firmware_search *s) {
  if (!s) return;
  files_free(s->files);
  free(s->model);
  free(s->ncd);
  free(s);
}
np_firmware_search *np_firmware_search_new(np_app *a) {
  const struct np_firmware_files *from = a ? a->firmware_files : NULL;
  np_firmware_search *s = from ? calloc(1, sizeof *s) : NULL;
  if (!s) return NULL;
  s->files = calloc(1, sizeof *s->files);
  s->model = strdup(a->kml->model);
  s->ncd = strdup(a->ncd);
  if (s->files) {
    s->files->original = strdup(from->original);
    if (from->skin) s->files->skin = strdup(from->skin);
  }
  if (!s->files || !s->model || !s->ncd || !s->files->original || (from->skin && !s->files->skin)) {
    np_firmware_search_free(s);
    return NULL;
  }
  for (const struct firmware_face *face = from->faces; face; face = face->next) add_face(s->files, face->path);
  return s;
}
void np_firmware_search_run(np_firmware_search *s) {
  list_files((place){s->files, s->model, s->ncd});
}
static bool same_text(const char *left, const char *right) {
  return left && right ? !strcmp(left, right) : left == right;
}
np_firmware_found np_firmware_search_use(np_app *a, np_firmware_search *s) {
  struct np_firmware_files *files = a ? a->firmware_files : NULL, *found = s->files;
  if (!files || strcmp(s->model, a->kml->model) || strcmp(s->ncd, a->ncd) ||
      strcmp(found->original, files->original) || !same_text(found->skin, files->skin)) return NP_FIRMWARE_OTHER;
  bool same = files->builtins == found->builtins && files->count == found->count;
  for (int i = 0; same && i < found->count; i++) same = !strcmp(files->names[i], found->names[i]);
  extra_name *names = files->names;
  int capacity = files->capacity;
  char *listed_for = files->listed_for;
  files->names = found->names;
  files->count = found->count;
  files->capacity = found->capacity;
  files->listed_for = found->listed_for;
  files->builtins = found->builtins;
  for (int i = 0; i < found->builtins; i++) {
    const char *name = found->builtin[i] == s->model ? a->kml->model : found->builtin[i];
    same = same && !strcmp(files->builtin[i], name);
    files->builtin[i] = name;
  }
  found->names = names;
  found->capacity = capacity;
  found->listed_for = listed_for;
  return same ? NP_FIRMWARE_SAME : NP_FIRMWARE_NEW;
}
int np_firmware_listed(np_app *a, bool *current) {
  const struct np_firmware_files *files = a ? a->firmware_files : NULL;
  if (current) *current = files && files->builtins >= 0 && same_text(files->listed_for, a->ncd);
  return files && files->builtins >= 0 ? files->builtins + files->count : -1;
}
bool np_firmware_has_family(np_app *a) {
  return a && family(a) >= 0;
}
#endif
int np_firmware_count(np_app *a) {
#ifdef DESKTOP_FIRMWARE
  if (a && a->firmware_files) return list_files(place_of(a));
#endif
  int list[PER];
  return offered(a, list);
}
const char *np_firmware_name(np_app *a, int i) {
  if (i < 0) return NULL;
#ifdef DESKTOP_FIRMWARE
  struct np_firmware_files *files = a ? a->firmware_files : NULL;
  if (files && files->builtins >= 0) {
    if (i < files->builtins) return files->builtin[i];
    i -= files->builtins;
    return i < files->count ? files->names[i] : NULL;
  }
#endif
  int list[PER], n = offered(a, list);
  return i < n ? firmware[family(a)][list[i]].name : NULL;
}
const char *np_firmware_label(np_app *a, int i) {
  return np_firmware_label_of(np_firmware_name(a, i));
}
const char *np_firmware_label_of(const char *name) {
  for (int f = 0; name && f < FAMILIES; f++)
    for (int i = 0; i < PER && firmware[f][i].name; i++)
      if (!strcmp(firmware[f][i].name, name))
        return firmware[f][i].label;
  return name;
}
const char *np_firmware_current(np_app *a) {
  static char name[256];
  if (!a)
    return NULL;
  stem(a->ncd, name, sizeof name);
  return name;
}
static bool cold_start(sim_t *sim, void *ref) {
  np_app *a = ref;
  sim_reset(sim);
  for (int i = 0; i < KML_MAX_SWITCH; i++)
    if (a->kml->kswitch[i])
      sim_set_switch(sim, i, a->kml->kswitch[i]->default_position);
  return true;
}
static bool resolve(np_app *a, const char *name, char *path, size_t size) {
  int list[PER], n = offered(a, list), f = family(a);
  for (int i = 0; i < n; i++)
    if (!strcmp(firmware[f][list[i]].name, name))
      return sibling(a, name, path, size);
#ifdef DESKTOP_FIRMWARE
  if (f < 0 && !strcmp(name, a->kml->model))
    return snprintf(path, size, "%s", original(a)) < (int)size && present(path);
  return own_path(place_of(a), name, path, size);
#else
  return false;
#endif
}
bool np_firmware_select(np_app *a, const char *name) {
  char path[4096], old[sizeof a->ncd];
  if (!a || !name || !resolve(a, name, path, sizeof path)) return false;
  strcpy(old, a->ncd);
  strcpy(a->ncd, path);
  if (np_reconfigure(a, cold_start, a))
    return true;
  strcpy(a->ncd, old);
  return false;
}

bool np_firmware_named_by_state(const char *state_path, char *named, size_t size) {
  long length = 0;
  char *bytes = state_path ? np_state_document(state_path, &length) : NULL;
  if (!bytes)
    return false;
  /* Stop once the root and its attributes are available. */
  xmlParserCtxtPtr parser = xmlCreatePushParserCtxt(NULL, NULL, NULL, 0, NULL);
  xmlNode *root = NULL;
  if (parser) {
    xmlCtxtUseOptions(parser, XML_PARSE_NONET | XML_PARSE_NOERROR | XML_PARSE_NOWARNING);
    for (long at = 0; !root && at < length;) {
      int n = length - at < 4096 ? (int)(length - at) : 4096;
      if (xmlParseChunk(parser, bytes + at, n, 0)) break;
      at += n;
      root = xmlDocGetRootElement(parser->myDoc);
    }
  }
  free(bytes);
  xmlChar *ncd = root && xmlStrEqual(root->name, BAD_CAST "state")
                     ? xmlGetProp(root, BAD_CAST "ncd") : NULL;
  if (parser) {
    xmlFreeDoc(parser->myDoc);
    xmlFreeParserCtxt(parser);
  }
  if (!ncd) return false;
  stem((char *)ncd, named, size);
  xmlFree(ncd);
  return *named != 0;
}

int np_firmware_of_state(np_app *a, const char *state_path, char *path, size_t size) {
  char named[256];
  if (!a || !np_firmware_named_by_state(state_path, named, sizeof named)) return 0;
#ifdef DESKTOP_FIRMWARE
  if (own_name(a->kml->model, named)) {
    if (own_path(place_of(a), named, path, size)) return strcmp(path, a->ncd) != 0;
    char message[1024];
    const char *rom = original(a);
    int prefix = (int)(base_of(rom) - rom);
    snprintf(message, sizeof message, "This state needs %s.ncd. Put it in %.*s and try again.",
             named, prefix ? prefix : 1, prefix ? rom : ".");
    np_state_notice_set(message);
    return -1;
  }
#endif
  if (!strcmp(named, np_firmware_current(a))) return 0;
  return resolve(a, named, path, size);
}

const char *np_firmware_listing_model(np_app *a) {
  if (!a || !a->kml)
    return "";
  const char *face = np_active_model(a);
  if (!a->sim) return face;
  /* A file name identifies a saved calculator. Only the loaded definition
     tells us which program listings and memory limits apply to a copy. */
  const char *model = calcdef_get_model_name(sim_get_calcdef(a->sim));
  if (!strcmp(face, "15c") && !strcasecmp(model, "15c-192")) return "15c-192";
  if (!strcmp(face, "16c") && !strcasecmp(model, "16c-extended")) return "16c-extended";
  return face;
}
