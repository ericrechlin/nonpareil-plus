/* SPDX-License-Identifier: GPL-2.0-or-later */
/* Real ROM scenario runner: input keys and card reads only; exact display oracle. */
#include "app.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <ctype.h>
#include <unistd.h>
int main(int argc, char **argv) {
  if (argc != 3) return 2;
  np_app *a = np_open(argv[1]);
  FILE *f = fopen(argv[2], "r");
  int status = 2;
  char scratch[] = "/tmp/np-hp65-examples-XXXXXX";
  bool scratch_created = false, saved = false;
  if (!a || !f) goto done;
  sim_advance(a->sim, 100000);
  char line[1024]; unsigned assertions = 0, lineno = 0;
  while (fgets(line, sizeof line, f)) {
    lineno++; line[strcspn(line, "\r\n")] = 0;
    if (!line[0] || line[0] == '#') continue;
    if (!strncmp(line, "card ", 5)) {
      if (!np_card_insert(a, line + 5, false, false)) { fprintf(stderr,"card failed line %u\n",lineno); status = 1; goto done; }
      sim_advance(a->sim, 20000);
    } else if (!strcmp(line, "mode program") || !strcmp(line, "mode run")) {
      if (!sim_set_switch(a->sim, 1, !strcmp(line, "mode program"))) goto done;
      sim_advance(a->sim, 20000);
    } else if (!strcmp(line, "save")) {
      if (!scratch_created) {
        int fd = mkstemp(scratch);
        if (fd < 0) goto done;
        scratch_created = true;
        if (close(fd)) goto done;
      }
      /* Insert a blank in W/PRGM, capturing the ROM-keyed live program. */
      uint8_t position;
      if (!sim_get_switch(a->sim, 1, &position) || position != 1 ||
          !np_card_insert(a, NULL, true, false) || !np_card_save(a, scratch)) goto done;
      saved = true;
    } else if (!strcmp(line, "reload")) {
      if (!saved) goto done;
      np_close(a); a = np_open(argv[1]);
      if (!a) goto done;
      sim_advance(a->sim, 100000);
      if (!np_card_insert(a, scratch, false, false)) goto done;
      sim_advance(a->sim, 20000);
    } else if (!strncmp(line,"keys ",5)) {
      char *p = line + 5, *end;
      while (*p) {
        long key = strtol(p, &end, 10);
        if (p == end || key < 0 || key > 99) goto done;
        sim_key(a->sim, key, true); sim_advance(a->sim, 2000);
        sim_key(a->sim, key, false); sim_advance(a->sim, 200000);
        p = end; while (isspace((unsigned char)*p)) p++;
      }
    } else if (!strncmp(line,"wait ",5)) {
      sim_advance(a->sim, strtoul(line+5, NULL, 10));
    } else if (!strncmp(line,"expect ",7)) {
      const char *s = np_display_text(a); char compact[128]; unsigned n = 0;
      for (; *s && n < sizeof(compact)-1; s++) if (!isspace((unsigned char)*s)) compact[n++] = *s;
      compact[n] = 0;
      fprintf(stderr,"line %u: expected %s; ROM %s\n",lineno,line+7,compact);
      if (strcmp(compact,line+7)) { status = 1; goto done; }
      assertions++;
    } else { fprintf(stderr,"invalid scenario line %u\n",lineno); goto done; }
  }
  if (ferror(f)) { perror("scenario read"); goto done; }
  if (!assertions) goto done;
  printf("PASS: %u exact real-ROM display assertions\n",assertions);
  status = 0;
done:
  if (f && fclose(f)) status = 2;
  if (a) np_close(a);
  if (scratch_created) unlink(scratch);
  return status;
}
