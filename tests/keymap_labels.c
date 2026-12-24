/* SPDX-License-Identifier: GPL-2.0-or-later */
/* Help > Show Keyboard Mappings. On every Default face and its variants:
 * - the option is offered, off when the face opens; on, each key some computer key presses
 *   shows its name in a box, and only those keys do: the boxes (their fill, NP_FACE_KEYMAP_BOX)
 *   lie inside the key's own rectangle, none elsewhere;
 * - every computer key a box can name (np_key_bindings) presses that key through the input path
 *   (np_key_lookup), and every key of the shared map's scheme is found by it;
 * - the key's own legends are faded, not gone: the face changes only on the keys with names;
 * - the names follow the map (Semantic, Alphabetic) and a board overlay's own keys (the Laitram
 *   XQ2's, ahead of the 41's map; its hidden keys have none);
 * - no key shows the same name twice (the HP-75C's w and W are one [W]).
 * Every painted face offers it but one with no keys (the HP-75C's collapsed
 * Large Screen); a bitmap skin does not. Pinned: a few keys' names. */
#include "app.h"
#include "face.h"
#include "keymap.h"
#include "overlay.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#define CHECK(x, ...) do { if (!(x)) { fprintf(stderr, "keymap-labels: " __VA_ARGS__); fprintf(stderr, " (%s:%d: %s)\n", __FILE__, __LINE__, #x); exit(1); } } while (0)

static uint32_t *render(np_app *a, int w, int h) {
  CHECK(np_set_render_size(a, w, h), "render size");
  a->dirty = true;
  np_render(a);
  uint32_t *p = malloc((size_t)w * h * 4);
  CHECK(p, "memory");
  memcpy(p, a->pixels, (size_t)w * h * 4);
  return p;
}

static bool in_key(const kml_button_t *b, int x, int y) {
  return x >= b->offset.x && y >= b->offset.y && x < b->offset.x + b->size.width && y < b->offset.y + b->size.height;
}

/* The boxes drawn: per key, the pixels of the box's fill inside its rectangle; any outside fail. */
static void boxes(np_app *a, const uint32_t *on, const uint32_t *off, const char *path) {
  int w = a->width, h = a->height, labelled = 0;
  for (int i = 0; i < KML_MAX_BUTTON; i++) {
    const kml_button_t *b = a->kml->button[i];
    if (!b || b->virtual || b->size.width <= 0 || b->size.height <= 0 || a->kml->paper_button_slot == i + 1)
      continue;
    int hosts[8];
    unsigned found = np_key_bindings(a, b->user_keycode, hosts, 8);
    for (unsigned j = 0; j < found; j++) {
      int code = -1;
      CHECK(np_key_lookup(a, hosts[j], &code) && code == b->user_keycode,
            "%s: key %d's computer key %d presses %d", path, b->user_keycode, hosts[j], code);
    }
    long fill = 0, changed = 0;
    for (int y = b->offset.y; y < b->offset.y + b->size.height; y++)
      for (int x = b->offset.x; x < b->offset.x + b->size.width; x++) {
        if (x < 0 || y < 0 || x >= w || y >= h) continue;
        fill += on[y * w + x] == NP_FACE_KEYMAP_BOX;
        changed += on[y * w + x] != off[y * w + x];
      }
    long area = (long)b->size.width * b->size.height;
    char name[NP_FACE_KEYMAP_TEXT] = "";
    bool named = found && np_keymap_host_cap(hosts[0], name, sizeof name);
    if (named) {
      labelled++;
      CHECK(fill * 60 >= area, "%s: key %d's box (%s) covers %ld of %ld pixels", path, b->user_keycode, name, fill, area);
    } else
      CHECK(!fill && !changed, "%s: key %d has no computer key, yet it changed", path, b->user_keycode);
  }
  CHECK(labelled > 0, "%s: no key has a name", path);
  for (int y = 0; y < h; y++)
    for (int x = 0; x < w; x++) {
      if (on[y * w + x] != NP_FACE_KEYMAP_BOX) continue;
      bool inside = false;
      for (int i = 0; i < KML_MAX_BUTTON && !inside; i++)
        inside = a->kml->button[i] && in_key(a->kml->button[i], x, y);
      CHECK(inside, "%s: a box pixel at %d,%d outside every key", path, x, y);
    }
}

/* Every host key the shared map lists for the scheme is found as a binding of the key it presses. */
static void complete(np_app *a, const char *path) {
  const np_keymap_layout *map = np_keymap_find(a->kml->model);
  if (!map) return;
  int scheme = map->alpha_only ? NP_KEYMAP_ALPHABETIC : np_get_keymap_scheme();
  for (unsigned i = 0; i < map->count; i++) {
    const int *list = scheme == NP_KEYMAP_ALPHABETIC ? map->keys[i].alphabetic : map->keys[i].semantic;
    for (unsigned j = 0; j < NP_KEYMAP_MAX_HOST && list[j]; j++) {
      int code;
      if (!np_key_lookup(a, list[j], &code)) continue;
      int hosts[64];
      unsigned n = np_key_bindings(a, code, hosts, 64);
      bool seen = false;
      for (unsigned k = 0; k < n; k++) seen |= hosts[k] == list[j];
      CHECK(seen, "%s: host key %d presses %d but is not among its bindings", path, list[j], code);
    }
  }
}

static void first(np_app *a, int code, const char *want0, const char *want1) {
  int hosts[8];
  unsigned n = np_key_bindings(a, code, hosts, 8);
  char x[NP_FACE_KEYMAP_TEXT] = "", y[NP_FACE_KEYMAP_TEXT] = "";
  if (n > 0) np_keymap_host_cap(hosts[0], x, sizeof x);
  if (n > 1) np_keymap_host_cap(hosts[1], y, sizeof y);
  CHECK(!strcmp(x, want0) && !strcmp(y, want1 ? want1 : ""), "%s key %d: [%s] [%s], want [%s] [%s]",
        a->kml->model, code, x, y, want0, want1 ? want1 : "");
}

static void face(const char *path) {
  np_set_keymap_scheme(NP_KEYMAP_SEMANTIC);
  np_app *a = np_open(path);
  CHECK(a, "%s: open", path);
  CHECK(np_has_keymap_labels(a) && !np_keymap_labels(a), "%s: offered, off at first", path);
  for (unsigned i = 0; i < KML_MAX_BUTTON; i++) {   /* no key names one computer key twice */
    const kml_button_t *b = a->kml->button[i];
    char names[NP_FACE_KEYMAP_LABELS][NP_FACE_KEYMAP_TEXT];
    if (b && !b->virtual && np_key_names(a, b->user_keycode, names) == 2)
      CHECK(strcmp(names[0], names[1]), "%s key %d: [%s] twice", path, b->user_keycode, names[0]);
  }
  int w = np_face_design_width(a->face), h = np_face_design_height(a->face);
  uint32_t *off = render(a, w, h);
  np_set_keymap_labels(a, true);
  CHECK(np_keymap_labels(a), "%s: on", path);
  uint32_t *on = render(a, w, h);
  boxes(a, on, off, path);
  complete(a, path);
  const char *m = a->kml->model;
  if (!strcmp(m, "15c")) {
    first(a, 42, "Tab", NULL);
    first(a, 43, "`", NULL);
    first(a, 11, "A", "Q");
    first(a, 31, "R", "Space");
    first(a, 35, "Bksp", NULL);
    first(a, 36, "Enter", NULL);
    first(a, 41, "Esc", NULL);
    first(a, 16, "N", NULL);
    /* Alphabetic: the names follow the map; CHS is F there. */
    np_set_keymap_scheme(NP_KEYMAP_ALPHABETIC);
    np_keymap_labels_refresh(a);
    first(a, 16, "F", NULL);
    first(a, 11, "A", NULL);
    uint32_t *alpha = render(a, w, h);
    CHECK(memcmp(alpha, on, (size_t)w * h * 4), "%s: the Alphabetic names differ", path);
    boxes(a, alpha, off, path);
    complete(a, path);
    free(alpha);
    np_set_keymap_scheme(NP_KEYMAP_SEMANTIC);
    np_keymap_labels_refresh(a);
  }
  np_set_keymap_labels(a, false);
  uint32_t *back = render(a, w, h);
  CHECK(!np_keymap_labels(a) && !memcmp(back, off, (size_t)w * h * 4), "%s: off again: the plain face", path);
  printf("PASS %s\n", path);
  free(off);
  free(on);
  free(back);
  np_close(a);
}

static char *slurp(const char *path, size_t *size) {
  FILE *f = fopen(path, "rb");
  CHECK(f, "%s: open", path);
  fseek(f, 0, SEEK_END);
  long n = ftell(f);
  fseek(f, 0, SEEK_SET);
  char *text = malloc((size_t)n + 1);
  CHECK(text && fread(text, 1, (size_t)n, f) == (size_t)n, "%s: read", path);
  fclose(f);
  text[n] = 0;
  *size = (size_t)n;
  return text;
}

/* A board's own keys come first; the keys it hides have no name. */
static void board(const char *kml, const char *nov) {
  np_set_keymap_scheme(NP_KEYMAP_SEMANTIC);
  np_app *a = np_open(kml);
  CHECK(a, "%s: open", kml);
  size_t size;
  char *text = slurp(nov, &size), error[256];
  np_overlay *o = np_overlay_parse(text, size, error, sizeof error);
  CHECK(o, "%s: %s", nov, error);
  CHECK(np_set_overlay(a, o, error, sizeof error), "%s: %s", nov, error);
  int w = np_face_design_width(a->face), h = np_face_design_height(a->face);
  uint32_t *off = render(a, w, h);
  np_set_keymap_labels(a, true);
  uint32_t *on = render(a, w, h);
  boxes(a, on, off, nov);
  /* Button 11, key "-": the board's own first, then the 41's letter for the key (A). */
  first(a, 11, "-", "A");
  first(a, 12, "7", "B");
  printf("PASS %s on %s\n", nov, kml);
  free(off);
  free(on);
  free(text);
  np_close(a);
}

int main(int argc, char **argv) {
  /* The HP-75's cursor blinks with the clock (500 ms halves from the process start), and each
     face is rendered off, on and off again and the two plain frames compared: a half turning
     between them changed the cursor cell, so the HP-75 faces failed when the 75c-large check
     straddled a turn. Held, as display-coverage and display-magnify hold it. */
  np_hp75_blink_hold(0);
  for (int i = 1; i < argc; i++) {
    if (!strcmp(argv[i], "--none") && i + 1 < argc) {
      np_app *a = np_open(argv[++i]);
      CHECK(a, "%s: open", argv[i]);
      CHECK(!np_has_keymap_labels(a), "%s: a bitmap or keyless face, yet offered", argv[i]);
      np_set_keymap_labels(a, true);
      CHECK(!np_keymap_labels(a), "%s: turned on", argv[i]);
      printf("PASS %s: not offered\n", argv[i]);
      np_close(a);
    } else if (!strcmp(argv[i], "--board") && i + 2 < argc) {
      board(argv[i + 1], argv[i + 2]);
      i += 2;
    } else
      face(argv[i]);
  }
  return 0;
}
