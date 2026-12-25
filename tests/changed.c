/* SPDX-License-Identifier: GPL-2.0-or-later */
/* np_changed: no calculator is changed by itself after it was opened, each is by a key, a value or a state. */
#include "app.h"
#include "memory_edit.h"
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
  char path[2048], kml[2048] = "", rom[2048], model[64] = "";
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
  np_clocks_activated(a);   /* the HP-41CX and the HP-75 take the computer's time */
  run(a, 8);                /* the HP-75 is given its clock and its display meanwhile */
  check(!np_changed(a), folder, "changed by itself");
  np_key(a, '2', true);
  run(a, 0.2);
  np_key(a, '2', false);
  run(a, 0.5);
  check(np_changed(a), folder, "not changed by a key");
  check(np_state_save(a, file) && np_changed(a), folder, "a save the user did not ask for counts");
  np_release(a);
  np_set_changed(a, false);
  run(a, 1);
  check(!np_changed(a), folder, "changed by itself later");
  check(np_state_restore(a, file) && np_changed(a), folder, "a state opened does not count");
  np_close(a);
  return true;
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
