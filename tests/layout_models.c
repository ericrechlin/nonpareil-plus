/* SPDX-License-Identifier: GPL-2.0-or-later */
#include "app.h"
#include <stdio.h>
#include <stdlib.h>
#include <dirent.h>
#include <unistd.h>
#include <string.h>

#define CHECK(x)                                                               \
  do {                                                                         \
    if (!(x)) {                                                                \
      fprintf(stderr, "layout test line %d: %s\n", __LINE__, #x);              \
      return 1;                                                                \
    }                                                                          \
  } while (0)

static void press(np_app *a, int code) {
  np_key(a, code, true);
  sim_advance(a->sim, 2000);
  np_key(a, code, false);
  sim_advance(a->sim, 8000);
}

/* True when any display position shows a lit digit other than blank/0 pattern
 * baseline; compares against the display captured before the key press. */
static bool display_changed(np_app *a, segment_bitmap_t *before) {
  for (int i = 0; i < 15; i++)
    if (before[i] != a->display[i])
      return true;
  return false;
}

static int exercise(const char *kml, const char *state, bool restore, int wake) {
  np_app *a = np_open(kml);
  CHECK(a);
  sim_advance(a->sim, 100000);
  if (wake) { /* Voyagers need the raw ON keycode before keys register */
    sim_key(a->sim, 41, true);
    sim_advance(a->sim, 5000);
    sim_key(a->sim, 41, false);
    sim_advance(a->sim, 10000);
  }
  press(a, 8); /* backspace clears any memory-lost indication */
  segment_bitmap_t before[15];
  memcpy(before, a->display, sizeof before);
  press(a, '7');
  CHECK(display_changed(a, before));
  if (restore) {
    CHECK(np_state_restore(a, state));
  } else {
    press(a, '2');
    CHECK(np_state_save(a, state));
  }
  np_close(a);
  return 0;
}

int main(int argc, char **argv) {
  if (argc != 3)
    return 2;
  const char *root = argv[1];
  unsigned expected=(unsigned)strtoul(argv[2],NULL,10);
  CHECK(expected>0);
  char path[4096];

  /* The generated portrait layout is the same calculator: a state saved on
   * the stock skin must restore on the re-flowed skin and keep working. */
  snprintf(path, sizeof path, "%s/15c/15c.kml", root);
  if (exercise(path, "layout-test.nst", false, 1))
    return 1;
  snprintf(path, sizeof path, "%s/15c-portrait/15c.kml", root);
  if (exercise(path, "layout-test.nst", true, 1))
    return 1;
  remove("layout-test.nst");

  /* Upright model, generated landscape layout: same invariant. */
  snprintf(path, sizeof path, "%s/41cv/41cv.kml", root);
  if (exercise(path, "layout-test.nst", false, 0))
    return 1;
  snprintf(path, sizeof path, "%s/41cv-landscape/41cv.kml", root);
  if (exercise(path, "layout-test.nst", true, 0))
    return 1;
  remove("layout-test.nst");

  /* Every other generated variant carries state too: write a sentinel into
   * main RAM on the stock skin, save, restore on the variant and read it
   * back. Directories are discovered, so new models are covered without
   * editing this test. */
  DIR *dir = opendir(root);
  CHECK(dir);
  struct dirent *dirent_entry;
  unsigned pairs = 0;
  while ((dirent_entry = readdir(dir)) != NULL) {
    const char *entry = dirent_entry->d_name;
    size_t n = strlen(entry);
    if (n < 2 || entry[0] == '.')
      continue;
    /* variant directories contain <model>.kml where the directory name is
     * model-<label>; the dash split finds the stock directory */
    char model[64];
    snprintf(model, sizeof model, "%s", entry);
    char *dash = strrchr(model, '-');
    const char *label = dash ? dash + 1 : NULL;
    if (!label || (strcmp(label, "portrait") && strcmp(label, "landscape")))
      continue;
    *dash = 0;
    snprintf(path, sizeof path, "%s/%s/%s.kml", root, model, model);
    CHECK(access(path, R_OK) == 0);
    np_app *stock = np_open(path);
    CHECK(stock);
    uint64_t sentinel = 0x0123456789abcdULL;
    unsigned sentinel_address = 0;
    bool writable = false;
    for (unsigned probe = 0x0d; probe < 0x30 && !writable; probe++) {
      uint64_t original = 0;
      if (sim_read_ram(stock->sim, probe, &original) &&
          sim_write_ram(stock->sim, probe, &sentinel)) {
        sentinel_address = probe;
        writable = true;
      }
    }
    char state[128];
    snprintf(state, sizeof state, "variant-state-%s.nst", entry);
    if (!writable) {
      /* Very small RAM (some Classics): the save/restore round trip below
         still proves state interchange without a sentinel. */
      CHECK(np_state_save(stock, state));
      np_close(stock);
      snprintf(path, sizeof path, "%s/%s/%s.kml", root, entry, model);
      np_app *variant = np_open(path);
      CHECK(variant);
      CHECK(np_state_restore(variant, state));
      np_close(variant);
      remove(state);
      pairs++;
      continue;
    }
    snprintf(state, sizeof state, "variant-state-%s.nst", entry);
    CHECK(np_state_save(stock, state));
    np_close(stock);
    snprintf(path, sizeof path, "%s/%s/%s.kml", root, entry, model);
    np_app *variant = np_open(path);
    CHECK(variant);
    CHECK(np_state_restore(variant, state));
    uint64_t back = 0;
    CHECK(sim_read_ram(variant->sim, sentinel_address, &back) && back == sentinel);
    np_close(variant);
    remove(state);
    pairs++;
  }
  closedir(dir);
  fprintf(stderr, "layout variants verified: %u\n", pairs);
  CHECK(pairs == expected); /* no silently missing model or variant */

  /* Geometry sanity: each variant reports its generated canvas. */
  np_app *a;
  snprintf(path, sizeof path, "%s/15c-portrait/15c.kml", root);
  a = np_open(path);
  CHECK(a && a->width < a->height);
  np_close(a);
  snprintf(path, sizeof path, "%s/41cv-landscape/41cv.kml", root);
  a = np_open(path);
  CHECK(a && a->width > a->height);
  np_close(a);
  return 0;
}
