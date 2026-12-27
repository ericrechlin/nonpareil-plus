/* SPDX-License-Identifier: GPL-2.0-or-later */
/* Firmware choice for one model's skins (native/firmware.h). */
#include "firmware.h"
#include <libxml/parser.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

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
/* path = the open NCD's folder + name + ".ncd". */
static bool sibling(np_app *a, const char *name, char *path, size_t size) {
  size_t dir = (size_t)(base_of(a->ncd) - a->ncd);
  return snprintf(path, size, "%.*s%s.ncd", (int)dir, a->ncd, name) < (int)size;
}
static bool present(const char *path) {
  FILE *f = fopen(path, "rb");
  if (f)
    fclose(f);
  return f != NULL;
}
static int family(np_app *a) {
  char name[256];
  stem(a->ncd, name, sizeof name);
  for (int f = 0; f < FAMILIES; f++)
    for (int i = 0; i < PER && firmware[f][i].name; i++)
      if (!strcmp(firmware[f][i].name, name))
        return f;
  return -1;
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
static int offered(np_app *a, int out[PER]) {
  int f = a ? family(a) : -1, n = 0;
  char path[4096];
  if (f < 0)
    return 0;
  for (int i = 0; i < PER && firmware[f][i].name; i++)
    if (sibling(a, firmware[f][i].name, path, sizeof path) && present(path))
      out[n++] = i;
  return n;
}
int np_firmware_count(np_app *a) {
  int list[PER];
  return offered(a, list);
}
const char *np_firmware_name(np_app *a, int i) {
  int list[PER], n = offered(a, list);
  return i >= 0 && i < n ? firmware[family(a)][list[i]].name : NULL;
}
const char *np_firmware_label(np_app *a, int i) {
  int list[PER], n = offered(a, list);
  return i >= 0 && i < n ? firmware[family(a)][list[i]].label : NULL;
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
bool np_firmware_select(np_app *a, const char *name) {
  int list[PER], n = offered(a, list), f = a ? family(a) : -1;
  bool known = false;
  for (int i = 0; i < n; i++)
    known |= name && !strcmp(firmware[f][list[i]].name, name);
  char path[4096], old[sizeof a->ncd];
  if (!known || !sibling(a, name, path, sizeof path) || strlen(path) >= sizeof a->ncd)
    return false;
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

bool np_firmware_of_state(np_app *a, const char *state_path, char *path, size_t size) {
  int f_ = a ? family(a) : -1;
  char named[256];
  if (f_ < 0 || !np_firmware_named_by_state(state_path, named, sizeof named))
    return false;
  if (!strcmp(named, np_firmware_current(a))) return false;
  int list[PER], count = offered(a, list);
  for (int i = 0; i < count; i++)
    if (!strcmp(firmware[f_][list[i]].name, named))
      return sibling(a, named, path, size);
  return false;
}

const char *np_firmware_listing_model(np_app *a) {
  if (!a || !a->kml)
    return "";
  const char *running = np_firmware_current(a), *face = np_active_model(a);
  if ((!strcmp(running, "15c-192") && !strcmp(face, "15c")) ||
      (!strcmp(running, "16c-extended") && !strcmp(face, "16c")))
    return running;
  return face;
}
