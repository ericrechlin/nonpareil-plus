/* SPDX-License-Identifier: GPL-2.0-or-later */
#include "app.h"
#include "keymap.h"
#include "platform.h"
#include "calcdef.h"
#include <stdio.h>
#include <string.h>

static const struct {
  const char *model, *firmware;
} models[] = {
  {"35", NULL}, {"25", NULL}, {"34c", NULL}, {"15c", NULL},
  {"41cx", NULL}, {"97", NULL}, {"01", NULL}, {"75c", NULL},
  {"16c", "16c-extended"}, {"10", NULL},
};

static bool flag(sim_t *sim, char *name) {
  uint64_t value = 0;
  chip_t *cpu = sim_get_next_chip(sim, NULL);
  int reg = sim_find_register(sim, cpu, name);
  return reg >= 0 && sim_read_register(sim, cpu, reg, 0, &value) && value;
}

static bool held(sim_t *sim) {
  /* the HP-10's key_flag: a key code came, not that a key is down */
  if (calcdef_get_platform(sim_get_calcdef(sim)) == PLATFORM_KISS) return false;
  chip_t *cpu = sim_get_next_chip(sim, NULL);
  int keys = sim_find_register(sim, cpu, "held_keys");
  if (flag(sim, "key_down") || flag(sim, "key_flag")) return true;
  if (keys >= 0)
    for (int i = 0; i < 256; i++) {
      uint64_t down = 0;
      if (sim_read_register(sim, cpu, keys, i, &down) && down) return true;
    }
  return false;
}

/* The file itself names no key as down. On the HP-41 key_down and on the HP-10 key_flag mean a code to be read. */
static bool file_clean(const char *file, const char *model) {
  static char text[4 << 20];
  FILE *f = fopen(file, "rb");
  if (!f) return false;
  size_t n = fread(text, 1, sizeof text - 1, f);
  fclose(f);
  text[n] = 0;
  bool clean = n > 0;
  const char *names[] = {"\"key_down\"", "\"key_flag\"", "\"held_keys\""};
  for (size_t i = 0; i < sizeof names / sizeof names[0]; i++) {
    if ((!strcmp(model, "41cx") && i == 0) || (!strcmp(model, "10") && i == 1)) continue;
    for (const char *p = text; (p = strstr(p, names[i])) != NULL; p++) {
      const char *data = strstr(p, "data=\"");
      if (!data || strncmp(data, "data=\"0\"", 8)) clean = false;
    }
  }
  return clean;
}

/* The save nobody asked for: at once with no key down, after ten seconds with one, and then again after ten. */
static bool ten_seconds(const char *assets, const char *file) {
  char kml[1024], rom[1024];
  snprintf(kml, sizeof kml, "%s/faceplates/25-adaptive/25.kml", assets);
  snprintf(rom, sizeof rom, "%s/calculators/25/25.ncd", assets);
  np_app *a = np_open_rom(kml, rom);
  bool ok = a && np_state_save_free(a, 5000);
  if (ok) {
    np_tick(a, 0.24);
    np_key(a, '2', true);
    np_tick(a, 0.08);
    ok = !np_state_save_free(a, 6000) && !np_state_save_free(a, 15999) && np_state_save_free(a, 16000);
    ok = ok && np_state_save_auto(a, file) && !np_inputs_idle(a) && held(a->sim) && file_clean(file, "25");
    ok = ok && !np_state_save_free(a, 16001) && !np_state_save_free(a, 26000) && np_state_save_free(a, 26001);
    np_key(a, '2', false);
    ok = ok && np_state_save_free(a, 26002);
    np_key(a, '3', true);   /* another key waits from its own beginning */
    ok = ok && !np_state_save_free(a, 40000) && np_state_save_free(a, 50000);
    a->card_busy = true;
    ok = ok && !np_state_save_free(a, 90000) && !np_state_save_auto(a, file);
    a->card_busy = false;
  }
  np_close(a);
  if (!ok) fprintf(stderr, "a save with a key down: not after ten seconds\n");
  return ok;
}

static bool check(const char *assets, const char *file, const char *model, const char *firmware, bool keep) {
  char kml[1024], rom[1024];
  snprintf(kml, sizeof kml, "%s/faceplates/%s-adaptive/%s.kml", assets, model, model);
  snprintf(rom, sizeof rom, "%s/calculators/%s/%s.ncd", assets, model, firmware ? firmware : model);
  np_app *original = np_open_rom(kml, rom), *reopened = NULL;
  bool ok = false;
  if (!original) {
    fprintf(stderr, "%s: %s\n", model, np_open_error());
    return false;
  }
  np_tick(original, 0.24);
  np_key(original, '2', true);
  np_tick(original, 0.08);
  sim_stop(original->sim);
  bool before = held(original->sim);
  if (!(keep ? np_state_save_held : np_state_save)(original, file)) goto done;
  bool still = !np_inputs_idle(original);
  bool clean = file_clean(file, model), unchanged = !keep || held(original->sim) == before;
  reopened = np_open_rom(kml, rom);
  if (!reopened) goto done;
  sim_stop(reopened->sim);
  if (!np_state_restore(reopened, file)) goto done;

  size_t saved = 0;
  bool ram_equal = true;
  addr_t limit = sim_get_max_ram_addr(original->sim);
  for (addr_t addr = 0; addr < limit; addr++) {
    uint64_t a = 0, b = 0;
    bool present = sim_read_snapshot_ram(original->sim, addr, &a);
    bool restored = sim_read_snapshot_ram(reopened->sim, addr, &b);
    if (present != restored || a != b) ram_equal = false;
    if (present) saved++;
  }
  bool after = held(reopened->sim);
  printf("%s: saved level %d, reopened level %d, %zu RAM locations %s\n",
         firmware ? firmware : model, before, after, saved, ram_equal ? "identical" : "differ");
  ok = !after && ram_equal && still == keep && clean && unchanged;
  if (!clean) fprintf(stderr, "%s: the file has a key down\n", firmware ? firmware : model);
  if (!unchanged) fprintf(stderr, "%s: the save let go of the key\n", firmware ? firmware : model);
  /* and the calculator reads the next key, as after a save that let go of the keys */
  sim_start(reopened->sim);
  np_tick(reopened, 0.5);
  np_key(reopened, '7', true);
  np_tick(reopened, 0.1);
  np_key(reopened, '7', false);
  np_tick(reopened, 1);
  static char let_go[128];
  const char *shown = np_display_text(reopened);
  if (!keep) snprintf(let_go, sizeof let_go, "%s", shown);
  else {
    printf("%s: the next key: '%s', after a save with the key down '%s'\n", firmware ? firmware : model, let_go, shown);
    ok = ok && !strcmp(let_go, shown);
  }
done:
  np_close(reopened);
  np_close(original);
  if (!ok) fprintf(stderr, "%s: held-key restore failed\n", firmware ? firmware : model);
  return ok;
}

/* The HP-10 saved before its ROM has read the key that is down: opened again, the key comes, and once. */
static bool hp10_waiting_key(const char *assets, const char *file) {
  char kml[1024], rom[1024], shown[128] = "";
  snprintf(kml, sizeof kml, "%s/faceplates/10-adaptive/10.kml", assets);
  snprintf(rom, sizeof rom, "%s/calculators/10/10.ncd", assets);
  np_app *a = np_open_rom(kml, rom), *b = np_open_rom(kml, rom);
  bool waits = false, ok = false;
  if (a && b) {
    np_tick(a, 0.5);
    np_key(a, '2', true);
    waits = flag(a->sim, "key_flag");
    if (np_state_save_held(a, file) && np_state_restore(b, file)) {
      np_tick(b, 0.5);
      np_key(b, '7', true);
      np_tick(b, 0.1);
      np_key(b, '7', false);
      np_tick(b, 1);
      snprintf(shown, sizeof shown, "%s", np_display_text(b));
      const char *two = strchr(shown, '2');
      ok = waits && two && two[1] == '7' && !strchr(two + 1, '2');
    }
  }
  printf("10: saved with 2 waiting to be read (%d), then 7: '%s'\n", waits, shown);
  np_close(a);
  np_close(b);
  if (!ok) fprintf(stderr, "10: the waiting key was lost or came twice\n");
  return ok;
}

/* The HP-97 saved inside a click of its paper button: opened again, no paper comes by itself. */
static bool paper_button(const char *assets, const char *file) {
  char kml[1024], rom[1024];
  snprintf(kml, sizeof kml, "%s/faceplates/97-adaptive/97.kml", assets);
  snprintf(rom, sizeof rom, "%s/calculators/97/97.ncd", assets);
  np_app *a = np_open_rom(kml, rom), *b = np_open_rom(kml, rom);
  int host = 0, before = 0, after = -1;
  bool ok = false;
  if (a && b && np_key_bindings(a, NP_KEYMAP_PAPER_ADVANCE, &host, 1)) {
    np_tick(a, 2);
    np_key(a, host, true);
    bool clicked = np_paper_button_held(a) && a->paper_button_requested;
    if (np_state_save_held(a, file) && np_state_restore(b, file)) {
      before = b->paper_lines;
      for (int i = 0; i < 200; i++) np_tick(b, 0.05);
      after = b->paper_lines;
      np_key(b, host, true);   /* and the button still works */
      for (int i = 0; i < 20; i++) np_tick(b, 0.05);
      np_key(b, host, false);
      ok = clicked && after == before && b->paper_lines > after;
    }
  }
  printf("97: saved inside a click of the paper button: %d lines, 10 s later %d, after the button %d\n",
         before, after, b ? b->paper_lines : -1);
  np_close(a);
  np_close(b);
  if (!ok) fprintf(stderr, "97: paper button restore failed\n");
  return ok;
}

int main(int argc, char **argv) {
  if (argc != 3) return 2;
  bool ok = true;
  np_hp75_set_host_clock(false);
  for (size_t i = 0; i < sizeof models / sizeof models[0]; i++)
    for (int keep = 0; keep < 2; keep++)
      if (!check(argv[1], argv[2], models[i].model, models[i].firmware, keep)) ok = false;
  if (!hp10_waiting_key(argv[1], argv[2])) ok = false;
  if (!paper_button(argv[1], argv[2])) ok = false;
  if (!ten_seconds(argv[1], argv[2])) ok = false;
  remove(argv[2]);
  return ok ? 0 : 1;
}
