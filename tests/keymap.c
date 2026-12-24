/* SPDX-License-Identifier: GPL-2.0-or-later */
/* Every physical key on every model has a host key in both keyboard schemes,
   and no host key selects two calculator keys (doc/native/keyboard-mapping.md).
   Walks every KML under the given nui/ directory with the real KML parser and
   resolves each key through the same lookup the frontends use. */
#include "keymap.h"
#include "app.h"
#include <dirent.h>
#include <stdio.h>
#include <string.h>
#include <sys/stat.h>

static int failures, kmls, keys;
#define FAIL(...) do { fprintf(stderr, __VA_ARGS__); fputc('\n', stderr); failures++; } while (0)

static void check_layouts(void) {
  unsigned n;
  const np_keymap_layout *all = np_keymap_layouts(&n);
  if (n < 30) FAIL("only %u layouts", n);
  for (unsigned l = 0; l < n; l++) {
    const np_keymap_layout *lay = &all[l];
    for (int scheme = 0; scheme < 2; scheme++)
      for (unsigned i = 0; i < lay->count; i++) {
        const np_keymap_key *k = &lay->keys[i];
        const int *list = scheme ? k->alphabetic : k->semantic;
        if (!list[0]) FAIL("%s: key %d (%s) has no %s host key", lay->name,
                           k->code, k->legend, scheme ? "alphabetic" : "semantic");
        for (unsigned j = 0; j < NP_KEYMAP_MAX_HOST && list[j]; j++) {
          int code = 0;
          if (!np_keymap_lookup(lay, scheme, list[j], &code) || code != k->code)
            FAIL("%s scheme %d: host key %d selects %d, expected %d (%s)",
                 lay->name, scheme, list[j], code, k->code, k->legend);
          if (list[j] >= 'a' && list[j] <= 'z' &&
              (!np_keymap_lookup(lay, scheme, list[j] - 'a' + 'A', &code) || code != k->code))
            FAIL("%s: upper case %c differs", lay->name, list[j]);
          if (list[j] == NP_HOST_F12) FAIL("%s: F12 is reserved for turbo", lay->name);
        }
        if (lay->alpha_only)
          for (unsigned j = 0; j < NP_KEYMAP_MAX_HOST; j++)
            if (k->semantic[j] != k->alphabetic[j])
              FAIL("%s: alphabetic-only layout differs between schemes", lay->name);
        if (k->shift) {
          static const int shift_host[] = {0, NP_HOST_TAB, '`', NP_HOST_BACKTAB};
          if (k->shift > 3 || list[0] != shift_host[k->shift])
            FAIL("%s: shift key %s is not on its shift host key", lay->name, k->legend);
        }
      }
    /* The Alphabetic map keeps the characters the Semantic map gives a key for what it does
       (^, \, Space ...; [ and ] on BST and SST). Leftover keys (; ' F1) are not among them. */
    for (unsigned i = 0; i < lay->count; i++)
      for (unsigned j = 0; j < NP_KEYMAP_MAX_HOST && lay->keys[i].semantic[j]; j++) {
        int host = lay->keys[i].semantic[j], code = 0;
        bool step = (host == ']' && !strcmp(lay->keys[i].legend, "SST")) ||
                    (host == '[' && !strcmp(lay->keys[i].legend, "BST"));
        if (!step && (host > 127 || !strchr(" ^\\=@%", host))) continue;
        if (!np_keymap_lookup(lay, NP_KEYMAP_ALPHABETIC, host, &code) || code != lay->keys[i].code)
          FAIL("%s: Alphabetic lacks host key %d of %s", lay->name, host, lay->keys[i].legend);
      }
    /* Help text lists every key once. */
    char help[16384];
    const char *model = lay->models;
    char first[32];
    snprintf(first, sizeof first, "%.*s", (int)strcspn(model, " "), model);
    size_t len = np_keymap_help(first, NP_KEYMAP_SEMANTIC, help, sizeof help);
    unsigned lines = 0;
    for (const char *p = help; *p; p++) lines += *p == '\n';
    if (!len || len >= sizeof help || lines != lay->count)
      FAIL("%s: help has %u lines for %u keys", lay->name, lines, lay->count);
  }
}

/* A KML may name a character by its number (scancode 99) instead of "c": those keys count too. */
static void check_numbered(void) {
  static const struct { const char *model; int host, code; } keys[] = {
      {"19c", 'c', 22}, {"25", 'c', 32}, {"25c", 'c', 32}, {"27", 'c', 32}, {"29c", 'c', 32},
      {"10", 'c', 15}, {"10", 'f', 21}};
  for (unsigned i = 0; i < sizeof keys / sizeof *keys; i++) {
    int code = 0;
    const np_keymap_layout *lay = np_keymap_find(keys[i].model);
    if (!lay || !np_keymap_lookup(lay, NP_KEYMAP_SEMANTIC, keys[i].host, &code) || code != keys[i].code)
      FAIL("%s: host key %c selects %d, expected %d", keys[i].model, keys[i].host, code, keys[i].code);
  }
}

static void check_kml(const char *path) {
  kml_t *k = read_kml_file((char *)path);
  if (!k) { FAIL("%s: KML did not parse", path); return; }
  kmls++;
  const np_keymap_layout *lay = np_keymap_find(k->model);
  /* The HP-75C takes typed text (native/app.c hp75_type; tools/keymap.py TYPED_MODELS). */
  if (!lay && k->model && !strcmp(k->model, "75c")) { free_kml(k); return; }
  if (!lay) FAIL("%s: model %s has no keymap", path, k->model);
  else
    for (int i = 0; i < KML_MAX_BUTTON; i++) {
      kml_button_t *b = k->button[i];
      if (!b || b->virtual) continue;
      keys++;
      bool found = false;
      for (unsigned j = 0; j < lay->count; j++) found |= lay->keys[j].code == b->user_keycode;
      if (!found) FAIL("%s: button %d has no mapping", path, b->user_keycode);
    }
  free_kml(k);
}

static void walk(const char *dir) {
  DIR *d = opendir(dir);
  if (!d) { FAIL("cannot open %s", dir); return; }
  struct dirent *e;
  while ((e = readdir(d))) {
    if (e->d_name[0] == '.') continue;
    char path[4096];
    snprintf(path, sizeof path, "%s/%s", dir, e->d_name);
    struct stat s;
    if (stat(path, &s)) continue;
    size_t n = strlen(e->d_name);
    if (S_ISDIR(s.st_mode)) walk(path);
    else if (n > 4 && !strcmp(e->d_name + n - 4, ".kml")) check_kml(path);
  }
  closedir(d);
}

int main(int argc, char **argv) {
  if (argc != 2) return 2;
  check_layouts();
  check_numbered();
  walk(argv[1]);
  if (kmls < 39) FAIL("only %d KML files found", kmls);
  if (failures) return 1;
  printf("PASS: %d KMLs, %d keys mapped in both schemes, no conflicts\n", kmls, keys);
  return 0;
}
