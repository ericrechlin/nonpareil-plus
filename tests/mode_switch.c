/* SPDX-License-Identifier: GPL-2.0-or-later */
/* Paste, Set and the program loader find the PRGM/RUN switch of the face that is loaded: on every model with
   such a switch, and on the HP-19C with its present face (OFF / PRGM / RUN) and its stock skin (PRGM / RUN). */
#include "browser_paste.h"
#include "mode_switch.h"
#include "program_loader.h"
#include "user_registers.h"
#include <stdlib.h>

static int failures;
static const char *current;
static void check(bool ok, const char *what, const char *detail) {
  if (!ok) {
    printf("%s: FAIL %s [%s]\n", current, what, detail);
    failures++;
  }
}
static void run(np_app *a, int frames) {
  for (int i = 0; i < frames; i++)
    np_tick(a, 0.02);
}
static void key(np_app *a, int code) {
  np_key(a, code, true);
  np_key(a, code, false);
  run(a, 15);
}
static void to(np_app *a, int sw, int position) {
  sim_set_switch(a->sim, (uint8_t)sw, (uint8_t)position);
  run(a, 40);
}

static void face(const char *name, const char *path, const char *id, int sw, int prgm, int at_run) {
  current = name;
  int before = failures;
  np_app *a = np_open(path);
  check(a && a->kml && !strcmp(a->kml->model, id), "opens", path);
  if (!a)
    return;
  /* As the program starts it: every switch of the face at its own position. */
  for (int i = 0; i < KML_MAX_SWITCH; i++)
    if (a->kml->kswitch[i])
      sim_set_switch(a->sim, (uint8_t)i, (uint8_t)a->kml->kswitch[i]->default_position);
  check(a->kml->kswitch[sw] != NULL, "the face has this switch", "");
  to(a, sw, at_run);
  run(a, 60);
  key(a, '\b'); /* an Error at the start */
  key(a, '\b');
  np_mode_switch at = {-1, -1, -1};
  check(np_mode_switch_find(a, &at) && at.number == sw && at.prgm == prgm && at.run == at_run, "the switch found", "");
  const char *error = np_browser_paste(a, "12.5");
  run(a, 15); /* the HP-19C builds its display anew after a digit */
  check(!*error && strstr(np_display_text(a), "12.5"), "Paste in RUN", *error ? error : np_display_text(a));
  to(a, sw, prgm);
  char shown[80];
  snprintf(shown, sizeof shown, "%s", np_display_text(a));
  error = np_browser_paste(a, "7");
  check(strstr(error, "switch to RUN") != NULL, "Paste in PRGM refuses", error);
  check(!strcmp(shown, np_display_text(a)), "and types nothing", np_display_text(a));
  to(a, sw, at_run);
  error = np_browser_paste(a, "3");
  check(!*error, "Paste after PRGM", error);
  if (!strcmp(id, "19c")) {
    /* A program loads with the switch the user sees, and leaves it at RUN. */
    static np_program program;
    static np_prog_report report;
    char why[256] = "";
    np_prog_options options = {.clear = true};
    check(np_program_read_listing("01  LBL 1\n02  2\n03  +\n04  RTN\n", "19c", false, &program, why, sizeof why),
          "the listing reads", why);
    np_program_load(a, &program, &options, &report);
    check(report.status == NP_PROG_OK && report.steps_verified == 4, "the program loads", report.message);
    uint8_t position = 9;
    check(sim_get_switch(a->sim, (uint8_t)sw, &position) && position == at_run, "at RUN after loading", "");
    to(a, sw, prgm);
    check(np_register_set(a, 'S', "X", "4", why, sizeof why), "Set X in PRGM", why);
    to(a, sw, at_run);
    char *rows = np_register_fields(a);
    const char *x = rows ? strstr(rows, "S\tX\t") : NULL;
    check(x && atof(x + 4) == 4, "X as set in PRGM", x ? x : "");
    free(rows);
  }
  np_close(a);
  printf("%s %s\n", name, failures > before ? "FAIL" : "PASS");
}

int main(int argc, char **argv) {
  static const struct {
    const char *id;
    int sw, prgm, run;
  } models[] = {{"25", 1, 0, 1}, {"25c", 1, 0, 1}, {"29c", 1, 0, 1}, {"33c", 1, 0, 1},
                {"33e", 1, 0, 1}, {"34c", 1, 0, 1}, {"67", 1, 0, 1}, {"97", 2, 0, 1}, {"95c", 2, 0, 1},
                {"55", 1, 1, 2}, {"65", 1, 1, 0}};
  if (argc != 3)
    return 2;
  char path[2048];
  snprintf(path, sizeof path, "%s/19c-adaptive/19c.kml", argv[1]);
  face("19c", path, "19c", 0, 1, 2);
  face("19c stock skin", argv[2], "19c", 1, 0, 1);
  for (size_t i = 0; i < sizeof models / sizeof *models; i++) {
    snprintf(path, sizeof path, "%s/%s-adaptive/%s.kml", argv[1], models[i].id, models[i].id);
    face(models[i].id, path, models[i].id, models[i].sw, models[i].prgm, models[i].run);
  }
  return failures != 0;
}
