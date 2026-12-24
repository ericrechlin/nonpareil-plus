/* SPDX-License-Identifier: GPL-2.0-or-later
 * The first switch-on message of the Continuous Memory models
 * (native/continuous_memory.h). The HP-19C/29C show "Error", the HP-33C,
 * 34C and 38C "Pr Error" on a fresh start; any key clears it (HP-19C/HP-29C
 * Owner's Handbook pp. 18, 24, 45). Checks, on the real ROMs:
 *  - the note exists for exactly those models and is in their keyboard help;
 *  - a fresh start shows the message, and one key clears it;
 *  - a saved and resumed calculator shows its display, not the message.
 * usage: np-continuous-memory-test <calculators root>
 */
#include "app.h"
#include "continuous_memory.h"
#include "keymap.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#define CHECK(x) do { if (!(x)) { fprintf(stderr, "FAIL %s line %d: %s\n", model, __LINE__, #x); exit(1); } } while (0)
static const char *model = "";
static void key(np_app *a, int code) {
  sim_key(a->sim, code, true); sim_advance(a->sim, 30000);
  sim_key(a->sim, code, false); sim_advance(a->sim, 150000);
}
/* A key of the model: its first KML button. */
static int first_button(const char *kml) {
  FILE *f = fopen(kml, "r"); char line[512]; int code = -1;
  while (f && fgets(line, sizeof line, f) && code < 0) sscanf(line, "button %d", &code);
  if (f) fclose(f);
  return code;
}
int main(int argc, char **argv) {
  if (argc != 2) return 2;
  static const char *with[] = {"19c", "29c", "33c", "34c", "38c"};
  static const char *without[] = {"25c", "25", "15c", "41c", "11c", "67", "21"};
  char help[4096];
  for (unsigned i = 0; i < 5; i++) {
    model = with[i];
    const char *note = np_continuous_memory_note(model);
    CHECK(note && strstr(note, "press any key to clear it"));
    CHECK(strstr(note, i < 2 ? "Error at first" : "Pr Error at first") == note);
    np_keymap_intro(model, 0, help, sizeof help);
    CHECK(strstr(help, note));
  }
  for (unsigned i = 0; i < sizeof without / sizeof *without; i++) {
    model = without[i];
    CHECK(!np_continuous_memory_note(model));
    np_keymap_intro(model, 0, help, sizeof help);
    CHECK(!strstr(help, "Continuous Memory message"));
  }
  for (unsigned i = 0; i < 5; i++) {
    model = with[i];
    char kml[4096];
    snprintf(kml, sizeof kml, "%s/%s/%s.kml", argv[1], model, model);
    np_app *a = np_open(kml); CHECK(a);
    sim_advance(a->sim, 600000);
    char shown[64];
    snprintf(shown, sizeof shown, "%s", np_display_text(a));
    CHECK(np_continuous_memory_message(shown));
    CHECK(strstr(shown, i < 2 ? "Error" : "Pr Error"));
    key(a, first_button(kml));                       /* any key clears it */
    sim_advance(a->sim, 300000);
    CHECK(!np_continuous_memory_message(np_display_text(a)));
    char before[64];
    snprintf(before, sizeof before, "%s", np_display_text(a));
    CHECK(np_state_save(a, "continuous-memory.nst"));
    np_close(a);
    a = np_open(kml); CHECK(a);
    CHECK(np_state_restore(a, "continuous-memory.nst"));
    sim_advance(a->sim, 600000);
    CHECK(!np_continuous_memory_message(np_display_text(a)));
    CHECK(!strcmp(np_display_text(a), before));
    printf("%-4s fresh [%s] -> after a key [%s] -> resumed [%s]\n", model, shown, before, np_display_text(a));
    np_close(a);
    remove("continuous-memory.nst");
  }
  puts("PASS first switch-on message: note for 19C/29C/33C/34C/38C only, cleared by any key, never shown on resume");
  return 0;
}
