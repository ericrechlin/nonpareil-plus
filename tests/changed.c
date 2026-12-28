/* SPDX-License-Identifier: GPL-2.0-or-later */
/* np_changed, what the question at close goes by, and np_used: no calculator changes by itself after it was opened, each does by a key. */
#include "app.h"
#include "memory_edit.h"
#include "program_loader.h"
#include "running_41.h"
#include <dirent.h>
#include <stdio.h>
#include <string.h>

static int failures;
static void check(bool ok, const char *model, const char *what) {
  if (!ok) { fprintf(stderr, "FAIL %s: %s\n", model, what); failures++; }
}
static void run(np_app *a, double seconds) {
  for (; seconds > 0; seconds -= 0.1) np_tick(a, 0.1);
}

static bool face(const char *assets, const char *folder, const char *file) {
  char path[2048], kml[2400] = "", rom[2048], model[64] = "";
  snprintf(path, sizeof path, "%s/faceplates/%s", assets, folder);
  DIR *dir = opendir(path);
  for (struct dirent *e; dir && (e = readdir(dir));) {
    size_t n = strlen(e->d_name);
    if (n < 5 || n > sizeof model || strcmp(e->d_name + n - 4, ".kml")) continue;
    snprintf(kml, sizeof kml, "%s/%s", path, e->d_name);
    snprintf(model, sizeof model, "%.*s", (int)(n - 4), e->d_name);
  }
  if (dir) closedir(dir);
  if (!*kml) return false;
  snprintf(rom, sizeof rom, "%s/calculators/%s/%s.ncd", assets, model, model);
  np_app *a = np_open_rom(kml, rom);
  if (!a) { check(false, folder, np_open_error()); return true; }
  check(!np_changed(a), folder, "changed as it opens");
  bool unused = true;
  for (int i = 0; i < 20; i++) {   /* the save of every minute can come while it starts */
    np_set_saved(a);
    unused = unused && !np_changed(a) && !np_used(a);
    run(a, 0.1);
  }
  check(unused, folder, "used after a save while it starts");
  np_clocks_activated(a);   /* the HP-41CX and the HP-75 take the computer's time */
  run(a, 8);                /* the HP-75 is given its clock and its display meanwhile */
  check(!np_changed(a), folder, "changed by itself");
  np_key(a, '2', true);
  run(a, 0.2);
  np_key(a, '2', false);
  run(a, 0.5);
  check(np_changed(a) && np_used(a), folder, "not changed by a key");
  check(np_state_save(a, file) && np_changed(a), folder, "a save the user did not ask for counts");
  np_set_saved(a);
  np_release(a);
  bool still = true;
  for (int i = 0; i < 150; i++) { np_tick(a, 0.0207); still = still && !np_changed(a); }
  check(still, folder, "changed after the save");
  check(np_used(a), folder, "not used after a key and a save");
  np_close(a);
  if (!(a = np_open_rom(kml, rom))) { check(false, folder, np_open_error()); return true; }
  check(np_state_restore(a, file), folder, "its own state does not open");
  np_set_saved(a);
  check(np_used(a), folder, "not used with a state opened in it");
  np_close(a);
  return true;
}

static void type(np_app *a, const char *text) {
  for (; *text; text++) {
    np_key(a, *text, true);
    run(a, 0.1);
    np_key(a, *text, false);
    run(a, 0.3);
  }
}
static np_app *model(const char *assets, const char *id) {
  char kml[2048], rom[2048];
  snprintf(kml, sizeof kml, "%s/faceplates/%s-adaptive/%s.kml", assets, id, id);
  snprintf(rom, sizeof rom, "%s/calculators/%s/%s.ncd", assets, id, id);
  np_app *a = np_open_rom(kml, rom);
  check(a != NULL, id, a ? "" : np_open_error());
  if (a) run(a, 3);
  return a;
}
/* A program that counts goes on after the save, and in the file: no key is pressed, and the calculator is changed. */
static void counts(const char *assets, const char *id, const char *file) {
  np_app *a = model(assets, id);
  if (!a) return;
  if (np_is_hp75(a)) {
    type(a, "10 A=A+1\r20 GOTO 10\r");
    type(a, "RUN\r");
  } else {
    static np_program program;
    static np_prog_report loaded;
    static np_script_report started;
    np_prog_options options = {.clear = true};
    char text[160], why[256] = "";
    if (!strcmp(id, "15c") && !np_display_text(a)[strspn(np_display_text(a), " ")]) type(a, "\033");   /* ON */
    type(a, "\b\b");
    snprintf(text, sizeof text, "model: %s\nLBL 1\n1\n+\nGTO 1\n", id);
    check(np_program_read_listing(strchr(text, '\n') + 1, id, false, &program, why, sizeof why), id, why);
    np_program_load(a, &program, &options, &loaded);
    check(loaded.status == NP_PROG_OK, id, loaded.message);
    snprintf(text, sizeof text, "model: %s\nkeys: GTO 1 R/S\n", id);
    np_script_run(a, text, &started);
    check(started.status == NP_PROG_OK, id, started.message);
  }
  run(a, 2);
  check(np_state_save(a, file), id, "no state");
  np_set_saved(a);
  run(a, 5);
  check(np_changed(a), id, "a program that runs on after the save does not count");
  np_app *b = model(assets, id);
  if (b) {
    check(np_state_restore(b, file), id, "the state does not open");
    np_set_saved(b);
    run(b, 5);
    check(np_changed(b), id, "a program that runs on in a state just opened does not count");
    np_close(b);
  }
  if (!np_is_hp75(a)) {
    type(a, "r");   /* R/S stops it */
    run(a, 3);
    np_set_saved(a);
    run(a, 3);
    check(!np_changed(a), id, "changed after the program was stopped and saved");
  }
  np_close(a);
}

static void counts_41(const char *assets, const char *file) {
  np_app *a = model(assets, "41cv"), *b = model(assets, "41cv");
  if (!a || !b) return;
  check(running_41_start(a), "41cv", "no program runs");
  run(a, 15);
  const double before = running_41_count(a);
  check(np_state_save_auto(a, file), "41cv", "no state");
  const double saved = running_41_saved(model(assets, "41cv"), file);
  check(np_state_restore(b, file), "41cv", "the state does not open");
  const double back = running_41_count(b);
  run(b, 3);
  check(running_41_goes_on(before, saved, back, running_41_count(b)), "41cv", "a running program does not go on in the file");
  np_close(a);
  np_close(b);
}

/* An alarm of the HP-41CX starts a program after the save, without a key. Until then nothing changes, nor by the clock in the display. */
static void alarm_41(const char *assets) {
  static const uint8_t program[] = {   /* LBL "CNT", 1, +, GTO "CNT"; LBL "SET", "^^CNT", 0, ENTER, ENTER, TIME, .001, HMS+, XYZALM, RTN */
      0xc0, 0x00, 0xf4, 0x00, 'C', 'N', 'T', 0x11, 0x40, 0x1d, 0xf3, 'C', 'N', 'T',
      0xc0, 0x00, 0xf4, 0x00, 'S', 'E', 'T', 0xf5, 0x5e, 0x5e, 'C', 'N', 'T', 0x10, 0x83, 0x83, 0xa6, 0x9c,
      0x1a, 0x10, 0x10, 0x11, 0x49, 0xa6, 0x9d, 0x85, 0xc0, 0x00, 0x0d};
  static np_script_report started;
  np_app *a = model(assets, "41cx");
  if (!a) return;
  check(np_hp41_import_raw_bytes(a, program, sizeof program), "41cx", "the programs do not load");
  np_script_run(a, "model: 41cx\nxeq: CLOCK\n", &started);
  run(a, 3);
  np_set_saved(a);
  run(a, 5);
  check(started.status == NP_PROG_OK && !np_changed(a), "41cx", "changed by the clock in the display");
  type(a, "\b");
  np_script_run(a, "model: 41cx\nxeq: SET\n", &started);
  check(started.status == NP_PROG_OK, "41cx", started.message);
  run(a, 3);
  np_set_saved(a);
  run(a, 2);
  check(!np_changed(a), "41cx", "changed before its alarm is due");
  run(a, 25);
  /* The moment is another one at each start of the test, by the hundredths of the clock. While the ROM moves the stack, the
     sum stands neither in X nor in Y: look again during the next half second. */
  double count = running_41_count(a);
  for (int i = 0; i < 50 && count < 20; i++) {
    np_tick(a, 0.01);
    count = running_41_count(a);
  }
  printf("the HP-41CX's alarm program has counted to %g [%s]\n", count, np_display_text(a));
  check(count >= 20, "41cx", "the alarm starts no program");
  check(np_changed(a), "41cx", "a program that an alarm started does not count");
  np_close(a);
}

int main(int argc, char **argv) {
  if (argc != 3) return 2;
  char path[2048];
  snprintf(path, sizeof path, "%s/faceplates", argv[1]);
  np_hp41_set_host_clock(true);
  np_hp75_set_host_clock(true);
  unsigned faces = 0;
  DIR *dir = opendir(path);
  for (struct dirent *e; dir && (e = readdir(dir));)
    if (e->d_name[0] != '.' && face(argv[1], e->d_name, argv[2])) faces++;
  if (dir) closedir(dir);
  check(faces >= 37, "faceplates", "fewer than the 37 calculators");

  static const char *const programs[] = {"19c", "67", "34c", "15c", "75c"};
  for (unsigned i = 0; i < sizeof programs / sizeof *programs; i++) counts(argv[1], programs[i], argv[2]);

  counts_41(argv[1], argv[2]);
  alarm_41(argv[1]);

  char kml[2048], rom[2048];
  snprintf(kml, sizeof kml, "%s/faceplates/41cx-adaptive/41cx.kml", argv[1]);
  snprintf(rom, sizeof rom, "%s/calculators/41cx/41cx.ncd", argv[1]);
  np_app *a = np_open_rom(kml, rom);
  if (a) {
    run(a, 2);
    check(np_mem_write_register(a, 0x100, 1) == NP_MEM_OK && np_changed(a), "41cx", "a register written does not count");
    check(np_factory_reset(a, argv[2]) && !np_changed(a), "41cx", "changed after Factory Reset");
  } else check(false, "41cx", np_open_error());
  np_close(a);
  snprintf(kml, sizeof kml, "%s/faceplates/25-adaptive/25.kml", argv[1]);
  snprintf(rom, sizeof rom, "%s/calculators/25/25.ncd", argv[1]);
  a = np_open_rom(kml, rom);
  if (a) {
    uint8_t at = 0;
    run(a, 1);
    check(sim_get_switch(a->sim, 1, &at) && sim_set_switch(a->sim, 1, at) && !np_changed(a), "25", "a switch left where it is counts");
    check(sim_set_switch(a->sim, 1, !at) && np_changed(a), "25", "PRGM/RUN moved does not count");
  } else check(false, "25", np_open_error());
  np_close(a);
  remove(argv[2]);
  printf("%s %u faces\n", failures ? "FAILED" : "PASS", faces);
  return failures != 0;
}
