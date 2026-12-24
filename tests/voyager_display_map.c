/* SPDX-License-Identifier: GPL-2.0-or-later */
#include "app.h"
#include <stdio.h>
#include <string.h>

static void tap(np_app *a, int key) {
  sim_key(a->sim, key, true);
  sim_advance(a->sim, 1000);
  sim_key(a->sim, key, false);
  sim_advance(a->sim, 5000);
}

int main(int argc, char **argv) {
  if (argc != 3) return 2;
  np_app *a = np_open(argv[1]);
  if (!a) return 2;
  sim_advance(a->sim, 50000);
  if (!strpbrk(np_display_text(a), "0123456789EP")) tap(a, 41);
  int keys[] = {35, 37, 38, 39}; /* clear first-on message, 1 2 3 */
  for (unsigned i = 0; i < sizeof keys / sizeof keys[0]; i++) tap(a, keys[i]);
  char before[64];
  snprintf(before, sizeof before, "%s", np_display_text(a));
  if (!strstr(before, "123")) {
    fprintf(stderr, "Unexpected initial display: [%s]\n", before);
    return 2;
  }
  np_app *candidate = np_open(argv[2]);
  if (!candidate) return 2;
  np_close(candidate);
  sim_advance(a->sim, 100);
  const char *after = np_display_text(a);
  printf("15C before opening the 10C: [%s]. After closing it: [%s]\n", before, after);
  bool changed = strcmp(before, after) != 0;
  np_close(a);
  return changed;
}
