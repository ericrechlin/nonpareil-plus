/* SPDX-License-Identifier: GPL-2.0-or-later */
/* Voyager power-on self-test (ON/x) on every Voyager model, driven straight
   through the core.  The stock ROMs must pass with the full -8,8,8,8,8,8,8,8,8,8,
   display (HP-15C Owner's Handbook, "Self-Tests").  So must the two modified
   variants, 15C-192 (memory-size patches) and 16C-EXTENDED (B7B7 firmware
   port): each carries ROM checksum words in an otherwise unused location
   (ncd/15c/15c-192-checksum.patch, ncd/16c-extended/16c-extended-checksum.patch),
   without which they show Error 9.  The same
   through the parent's skin with the firmware chosen (native/firmware.h):
   Max (15c-192) and 16C Extended pass, and the 15C CE's default mode shows
   Error 9, as on the CE: "Error 9: Service. An incompatible self-test from the
   original HP-15C was attempted. This error can be ignored." (HP 15c CE
   Owner's Handbook, appendix A; ncd/15c/15c-ce.patch).  Usage:
   np-voyager-selftest-test DIR where DIR holds the prepared
   <model>/<model>.kml calculators. */
#include "app.h"
#include "firmware.h"
#include "keymap.h"
#include <stdio.h>
#include <string.h>

static void tick(np_app *a, double seconds) {
  while (seconds > 0) {
    double frame = seconds > 0.016 ? 0.016 : seconds;
    np_tick(a, frame);
    seconds -= frame;
  }
}
static void key(np_app *a, int code) {
  sim_key(a->sim, code, true); tick(a, 0.15);
  sim_key(a->sim, code, false); tick(a, 0.4);
}
static bool blank(np_app *a) {
  const char *t = np_display_text(a);
  return strspn(t, " ") == strlen(t);
}
static const char *trimmed(np_app *a) {
  const char *t = np_display_text(a);
  while (*t == ' ') t++;
  return t;
}

static bool chord(np_app *a, int partner) {
  key(a, 41);
  if (!blank(a)) return false;
  np_key(a, partner, true); tick(a, 0.2);
  np_key(a, NP_HOST_ESC, true); tick(a, 0.2);
  np_key(a, NP_HOST_ESC, false); tick(a, 0.2);
  np_key(a, partner, false); tick(a, 0.4);
  return true;
}

static bool shows_running(np_app *a, int seconds) {
  bool running = false;
  for (int i = 0; i < seconds * 10; i++) {
    tick(a, 0.1);
    running |= strstr(trimmed(a), "running") != NULL;
  }
  return running;
}

static bool handbook_chords(np_app *a, const char *model) {
  /* The keyboard self-test scans each row left to right. ENTER spans
     rows three and four, so it is tested in both positions. */
  static const int keyboard[] = {
    11,12,13,14,15,16,17,18,19,10,
    21,22,23,24,25,26,27,28,29,20,
    31,32,33,34,35,36,37,38,39,30,
    41,42,43,44,45,36,47,48,49,40
  };
  bool started = chord(a, '/');
  for (unsigned i = 0; i < sizeof keyboard / sizeof keyboard[0]; i++)
    key(a, keyboard[i]);
  const char *result = trimmed(a);
  bool divide = started && !strncmp(result, model, 2) && strspn(result + 2, " ") == strlen(result + 2);
  printf("%s: ON/divide keyboard test: [%s]\n", model, result);
  key(a, 35); /* clear the keyboard test result */

  started = chord(a, '+');
  bool early = shows_running(a, 30), late = shows_running(a, 30);
  key(a, 37);
  tick(a, 30);
  bool stopped = !shows_running(a, 2);
  printf("%s: ON/plus continuous test: running=%d, repeated=%d, stopped=%d [%s]\n",
         model, early, late, stopped, trimmed(a));

  bool reset = chord(a, '-') && strstr(trimmed(a), "Pr Error");
  printf("%s: ON/minus continuous memory reset: [%s]\n", model, trimmed(a));
  key(a, 35);

  if (!strcmp(model, "16c")) {
    key(a, 42); key(a, 45); key(a, 37); /* f FLOAT 1 */
  }
  key(a, 39); key(a, 48); key(a, 38); key(a, 36); /* 3.2 ENTER */
  bool dot = strchr(trimmed(a), '.') != NULL;
  bool radix = chord(a, '.') && dot && strchr(trimmed(a), ',');
  printf("%s: ON/point changes the digit separator: [%s]\n", model, trimmed(a));
  return divide && started && early && late && stopped && reset && radix;
}

int main(int argc, char **argv) {
  if (argc != 2) return 2;
  static const struct { const char *model, *firmware; bool stock; } models[] = {
    {"10c", NULL, true}, {"11c", NULL, true}, {"12c", NULL, true}, {"15c", NULL, true}, {"16c", NULL, true},
    {"15c", "15c-192", true}, {"16c", "16c-extended", true}, {"16c", "16c-plus", true}, {"12c", "12c-improved", true}, {"15c", "15c-ce", false}};
  int failures = 0;
  for (unsigned i = 0; i < sizeof models / sizeof models[0]; i++) {
    char path[4096];
    snprintf(path, sizeof path, "%s/%s/%s.kml", argv[1], models[i].model, models[i].model);
    np_app *a = np_open(path);
    if (!a) { fprintf(stderr, "%s: cannot open %s\n", models[i].model, path); failures++; continue; }
    if (models[i].firmware && !np_firmware_select(a, models[i].firmware)) {
      fprintf(stderr, "%s: cannot select firmware %s\n", models[i].model, models[i].firmware);
      failures++; np_close(a); continue;
    }
    const char *name = models[i].firmware ? models[i].firmware : models[i].model;
    tick(a, 1.0);
    if (blank(a)) key(a, 41);                 /* ON */
    tick(a, 1.0);
    if (blank(a)) key(a, 41);
    key(a, 41);                               /* off */
    sim_key(a->sim, 41, true); tick(a, 0.2);  /* hold ON, press x, release ON */
    sim_key(a->sim, 20, true); tick(a, 0.2);
    sim_key(a->sim, 41, false); tick(a, 0.2);
    sim_key(a->sim, 20, false); tick(a, 30.0);
    const char *shown = trimmed(a);
    bool pass = !strcmp(shown, "-8,8,8,8,8,8,8,8,8,8,");
    /* R2D2 has no mapping for the low-battery indicator, even in the
       all-segment test. A face may supply that annunciator's artwork. */
    if (a->display[1] & SEGMENT_ANN) {
      fprintf(stderr, "%s: self-test lit the reserved battery indicator\n", name);
      failures++;
    }
    bool error9 = strstr(shown, "Error") && strchr(shown, '9');
    if (models[i].stock ? !pass : !error9) {
      fprintf(stderr, "%s: self-test shows [%s], expected %s\n", name, shown,
              models[i].stock ? "-8,8,8,8,8,8,8,8,8,8," : "Error 9 (the CE's own result)");
      failures++;
    } else
      printf("%s: [%s]\n", name, shown);
    /* Repeat with the operator held first via the raw core and via the
       shared keyboard input used by the frontends. */
    for (int host = 0; host <= 1; host++) {
      key(a, 41);
      if (!blank(a)) {
        fprintf(stderr, "%s: calculator did not turn off: [%s]\n", name, trimmed(a));
        failures++;
        break;
      }
      if (host) np_key(a, '*', true);
      else sim_key(a->sim, 20, true);
      tick(a, 0.2);
      if (!blank(a)) {
        fprintf(stderr, "%s: multiply alone woke the calculator\n", name);
        failures++;
      }
      if (host) np_key(a, NP_HOST_ESC, true);
      else sim_key(a->sim, 41, true);
      tick(a, 0.2);
      if (host) np_key(a, NP_HOST_ESC, false);
      else sim_key(a->sim, 41, false);
      tick(a, 0.2);
      if (host) np_key(a, '*', false);
      else sim_key(a->sim, 20, false);
      tick(a, 30.0);
      shown = trimmed(a);
      printf("%s: multiply first, %s: [%s]\n", name, host ? "host input" : "raw input", shown);
      if (models[i].stock ? strcmp(shown, "-8,8,8,8,8,8,8,8,8,8,") != 0
                          : !(strstr(shown, "Error") && strchr(shown, '9')))
        failures++;
    }
    if (!models[i].firmware) {
      key(a, 35); /* dismiss the all-segments display */
      if (!handbook_chords(a, name))
        failures++;
    }
    np_close(a);
  }
  if (failures) return 1;
  puts("PASS: Voyager power-on chords and firmware self-test results");
  return 0;
}
