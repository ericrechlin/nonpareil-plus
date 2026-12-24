/* SPDX-License-Identifier: GPL-2.0-or-later */
/* Key a primary-manual listing through the ROM and export a blank-card capture.
 * No program/register memory injection. Output is a temporary test artifact. */
#include "app.h"
#include <stdio.h>
#include <stdlib.h>
#include <ctype.h>

int main(int argc, char **argv) {
  if (argc != 4) return 2;
  np_app *a = np_open(argv[1]);
  FILE *f = fopen(argv[2], "r");
  int status = 2;
  unsigned count = 0;
  if (!a || !f) goto done;
  sim_advance(a->sim, 100000);
  if (!sim_set_switch(a->sim, 1, 1)) goto done;
  sim_advance(a->sim, 20000);
  char line[64];
  while (fgets(line, sizeof line, f)) {
    char *end;
    long key = strtol(line, &end, 10);
    if (end == line || key < 0 || key > 99) goto done;
    while (isspace((unsigned char)*end)) end++;
    if (*end) goto done;
    sim_key(a->sim, key, true); sim_advance(a->sim, 2000);
    sim_key(a->sim, key, false); sim_advance(a->sim, 200000);
    count++;
  }
  if (ferror(f) || !count) goto done;
  if (!np_card_insert(a, NULL, true, false) || !np_card_save(a, argv[3])) goto done;
  status = 0;
done:
  if (f && fclose(f)) status = 2;
  if (a) np_close(a);
  return status;
}
