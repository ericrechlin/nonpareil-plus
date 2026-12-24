/* SPDX-License-Identifier: GPL-2.0-or-later */
/* OFF/ON power switches: every model whose face draws
 * one has it working, and it moves only by an actual slide.
 *
 *   np-power-switch-test <prepared calculators dir>
 *
 * Per model, through the pointer API the frontends use (np_pointer_id,
 * np_pointer_move): a click on either side, and a short jitter across the
 * middle, change nothing; a slide turns it OFF (display dark, CPU stopped);
 * OFF survives a click and a state save and restore; a slide turns it ON
 * again. A non-continuous model then has none of its memory; a Continuous
 * Memory model (25C, 29C) has all of it (every RAM register as a power-up
 * leaves it, and RCL 1 gives the 7 stored before). A state saved before the model had
 * the switch (switch 0 recorded at position 0, now OFF) restores ON. Every
 * other switch still steps on a click.
 *
 * The 25C's shipped faces are covered too, and so are a
 * quick off/on with nothing executed between and a power cycle of a session
 * resumed from a state saved while ON (autosave, per-model session files):
 * Continuous Memory keeps everything through them all. */
#include "app.h"
#include "power_switch.h"
#include "win32_ux.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

static int failures;
#define CHECK(c, ...)                                                          \
  do {                                                                         \
    if (!(c)) {                                                                \
      fprintf(stderr, "FAIL %s:%d: %s: ", model, __LINE__, #c);                \
      fprintf(stderr, __VA_ARGS__);                                            \
      fputc('\n', stderr);                                                     \
      failures++;                                                              \
    }                                                                          \
  } while (0)

/* sto, rcl, one: a Continuous Memory model's STO, RCL and 1 key codes (0:
 * the 25C/29C's 23, 24 and 62); seven: its 7 (0: 42). ram: the registers the
 * model's firmware uses, when fewer than the NCD declares (0: all). */
static const struct { const char *dir, *kml; bool continuous; int sto, rcl, one, seven, ram; } MODELS[] = {
  /* 35-early / 45-early: firmware of the 35 / 45 now, no folder of
   * their own to open here. */
  {"35", "35", false}, {"35-later", "35", false},
  {"45", "45", false}, {"55", "55", false},
  {"65", "65", false}, {"67", "67", false}, {"80", "80", false},
  {"21", "21", false}, {"22", "22", false}, {"27", "27", false},
  {"29c", "29c", true}, {"25", "25", false}, {"25c", "25c", true},
  /* The 25C's shipped faces (the adaptive skin ships): there was a
   * report of continuous-memory loss on its power switch, so the faces a
   * package actually opens are covered too. */
  {"25c-adaptive", "25c", true}, {"25c-landscape", "25c", true}, {"10-adaptive", "10", false},
  /* The HP-19C: its stock skin draws no power switch, its adaptive face the
   * real one, OFF / PRGM / RUN; STO 45, RCL 55, 1 is 52, 7 is 32. */
  {"19c-adaptive", "19c", true, 45, 55, 52, 32},
  /* The Spice series: OFF/ON on their adaptive faces. */
  /* 31E: its firmware uses one bank of 16 registers (its power-on "clear data
   * registers") and never reads 0x10-0x1F, so whether they survive can't be observed. */
  {"31e-adaptive", "31e", false, 0, 0, 0, 0, 16}, {"32e-adaptive", "32e", false}, {"33e-adaptive", "33e", false},
  {"33c-adaptive", "33c", true}, {"34c-adaptive", "34c", true}, {"37e-adaptive", "37e", false, 21, 22},
  {"38e-adaptive", "38e", false, 21, 22}, {"38c-adaptive", "38c", true, 21, 22},
  /* The HP-70: its stock skin draws no power switch, its adaptive face the
   * real OFF / ON. */
  {"70-adaptive", "70", false},
  /* The desk-top Topcats: their stock skins draw no power switch, their
   * adaptive faces the real OFF / ON. */
  {"91-adaptive", "91", false}, {"92-adaptive", "92", false}, {"97-adaptive", "97", false},
};

static bool dark(np_app *a) {
  for (int i = 0; i < 15; i++)
    if (a->display[i]) return false;
  return true;
}
static int position(np_app *a, int sw) {
  uint8_t p = 255;
  sim_get_switch(a->sim, (uint8_t)sw, &p);
  return p;
}
/* A point at fraction f along switch sw, on its middle line. */
static void at(np_app *a, int sw, double f, int *x, int *y) {
  kml_switch_t *s = a->kml->kswitch[sw];
  bool across = s->size.width >= s->size.height;
  *x = s->offset.x + (across ? (int)(s->size.width * f) : s->size.width / 2);
  *y = s->offset.y + (across ? s->size.height / 2 : (int)(s->size.height * f));
}
static void click(np_app *a, int sw, double f) {
  int x, y;
  at(a, sw, f, &x, &y);
  np_pointer_id(a, 3, x, y, true);
  sim_advance(a->sim, 20000);
  np_pointer_id(a, 3, x, y, false);
  sim_advance(a->sim, 20000);
}
static void slide(np_app *a, int sw, const double *path, int n) {
  int x, y;
  at(a, sw, path[0], &x, &y);
  np_pointer_id(a, 3, x, y, true);
  for (int i = 1; i < n; i++) {
    at(a, sw, path[i], &x, &y);
    np_pointer_move(a, 3, x, y);
    sim_advance(a->sim, 5000);
  }
  np_pointer_id(a, 3, x, y, false);
  sim_advance(a->sim, 20000);
}
static bool read_file(const char *path, char **text) {
  FILE *f = fopen(path, "rb");
  if (!f) return false;
  fseek(f, 0, SEEK_END);
  long n = ftell(f);
  fseek(f, 0, SEEK_SET);
  *text = malloc((size_t)n + 1);
  bool ok = *text && fread(*text, 1, (size_t)n, f) == (size_t)n;
  if (ok) (*text)[n] = 0;
  fclose(f);
  return ok;
}
/* After another power cycle, however it comes, a
 * Continuous Memory model still holds every register the snapshot holds
 * (and RCL 1 shows the 7); a volatile one still holds nothing. */
static bool cycle_memory(np_app *a, addr_t ram, const uint64_t *before, bool continuous,
                        int rcl, int one, const char *what) {
  int kept = 0, lost = 0;
  for (addr_t r = 0; r < ram; r++) {
    uint64_t v = 0;
    sim_read_ram(a->sim, r, &v);
    kept += v == before[r] && v;
    lost += v != before[r];
    if (continuous && v != before[r])
      printf("  %s register %u: %014llx -> %014llx\n", what, (unsigned)r,
             (unsigned long long)before[r], (unsigned long long)v);
  }
  if (continuous) {
    if (lost) { fprintf(stderr, "FAIL %s: Continuous Memory lost %d of %u registers\n", what, lost, (unsigned)ram); return 0; }
    sim_key(a->sim, rcl, true); sim_advance(a->sim, 20000); sim_key(a->sim, rcl, false);
    sim_advance(a->sim, 200000);
    sim_key(a->sim, one, true); sim_advance(a->sim, 20000); sim_key(a->sim, one, false);
    sim_advance(a->sim, 300000);
    if (!strchr(np_display_text(a), '7')) { fprintf(stderr, "FAIL %s: RCL 1 after power-up: [%s]\n", what, np_display_text(a)); return 0; }
  } else if (kept || strchr(np_display_text(a), '7')) {
    fprintf(stderr, "FAIL %s: power-up kept %d registers, shows [%s]\n", what, kept, np_display_text(a));
    return 0;
  }
  return 1;
}


static void model_test(const char *root, const char *dir, const char *kml_stem, bool continuous, int sto,
                       int rcl, int one, int seven, int used) {
  sto = sto ? sto : 23; rcl = rcl ? rcl : 24; one = one ? one : 62; seven = seven ? seven : 42;
  const char *model = dir;
  int start = failures;
  char kml[1024], state[1100];
  snprintf(kml, sizeof kml, "%s/%s/%s.kml", root, dir, kml_stem);
  snprintf(state, sizeof state, "%s.power-test.nst", kml);
  np_app *a = np_open(kml);
  CHECK(a, "open %s: %s", kml, np_open_error());
  if (!a) return;
  sim_advance(a->sim, 300000);
  int sw = -1, off = -1, on = -1, count = 0;
  for (int i = 0; i < KML_MAX_SWITCH; i++)
    if (a->kml->kswitch[i] && np_power_switch(a->sim, i, &off, &on)) {
      sw = i;
      count++;
    }
  CHECK(count == 1 && off < on, "%d power switches (off %d, on %d)", count, off, on);
  if (count != 1) { np_close(a); return; }
  int cx, cy;
  at(a, sw, 0.5, &cx, &cy);
  CHECK(np_power_switch_at(a, cx, cy) == sw, "switch %d not found at its middle", sw);
  CHECK(position(a, sw) == on && !dark(a), "starts ON and lit");
  /* A continuous model's first switch-on shows its Continuous Memory message
   * (continuous_memory.h); any key clears it, so memory is valid. */
  if (continuous && strstr(np_display_text(a), "Error")) {
    np_key(a, '1', true); sim_advance(a->sim, 20000); np_key(a, '1', false);
    sim_advance(a->sim, 300000);
  }
  /* Something in memory: 7 in X by the keyboard, and on a non-continuous
   * model a pattern in every RAM register that the power cycle must lose. */
  if (continuous) {
    /* 7 STO 1 (25C and 29C: STO 23, 1 is 62), then one power cycle, so the
     * snapshot below holds what a power-up itself writes. */
    const int keys[] = {seven, sto, one};
    for (int i = 0; i < 3; i++) {
      sim_key(a->sim, keys[i], true); sim_advance(a->sim, 20000);
      sim_key(a->sim, keys[i], false); sim_advance(a->sim, 200000);
    }
    sim_set_switch(a->sim, (uint8_t)sw, (uint8_t)off); sim_advance(a->sim, 100000);
    sim_set_switch(a->sim, (uint8_t)sw, (uint8_t)on); sim_advance(a->sim, 600000);
  }
  np_key(a, '7', true); sim_advance(a->sim, 20000); np_key(a, '7', false);
  sim_advance(a->sim, 300000);
  CHECK(strchr(np_display_text(a), '7'), "keyed 7: [%s]", np_display_text(a));
  if (continuous) {
    /* ENTER: the 29C keeps X in RAM, and a power-up completes an unfinished
     * digit entry (07fff...f0 becomes 07000...00, the same 7). */
    np_key(a, 13, true); sim_advance(a->sim, 20000); np_key(a, 13, false);
    sim_advance(a->sim, 300000);
  }
  addr_t ram = sim_get_max_ram_addr(a->sim);
  if (used && (addr_t)used < ram)
    ram = (addr_t)used;
  uint64_t *before = calloc(ram ? ram : 1, sizeof *before);
  for (addr_t r = 0; r < ram; r++) {
    if (!continuous) {
      uint64_t v = 0x123456789ull;
      sim_write_ram(a->sim, r, &v);
    }
    sim_read_ram(a->sim, r, &before[r]);
  }
  /* Clicks on either side and a jitter across the middle do nothing. */
  click(a, sw, 0.15);
  click(a, sw, 0.85);
  click(a, sw, 0.5);
  const double jitter[] = {0.55, 0.45, 0.55, 0.45};
  slide(a, sw, jitter, 4);
  if (a->kml->kswitch[sw]->position[2]) {
    /* Three positions (the 19C's OFF / PRGM / RUN): a jitter across the
     * PRGM / RUN boundary does nothing either. */
    const double edge[] = {0.70, 0.80, 0.70, 0.80};
    slide(a, sw, edge, 4);
  }
  CHECK(position(a, sw) == on && strchr(np_display_text(a), '7'), "a click or jitter moved it: %d [%s]",
        position(a, sw), np_display_text(a));
  /* A slide toward OFF. */
  const double to_off[] = {0.8, 0.65, 0.5, 0.35, 0.2};
  slide(a, sw, to_off, 5);
  sim_advance(a->sim, 200000);
  CHECK(position(a, sw) == off && dark(a), "slide to OFF: %d", position(a, sw));
  uint64_t cycles = sim_get_cycle_count(a->sim);
  sim_advance(a->sim, 200000);
  CHECK(sim_get_cycle_count(a->sim) == cycles && dark(a), "OFF runs: %llu -> %llu",
        (unsigned long long)cycles, (unsigned long long)sim_get_cycle_count(a->sim));
  click(a, sw, 0.85);
  click(a, sw, 0.15);
  CHECK(position(a, sw) == off && dark(a), "a click turned it ON");
  /* OFF survives a save and restore. */
  CHECK(np_state_save(a, state), "save OFF");
  np_close(a);
  a = np_open(kml);
  CHECK(a && np_state_restore(a, state), "restore OFF");
  if (!a) { free(before); return; }
  sim_advance(a->sim, 200000);
  CHECK(position(a, sw) == off && dark(a), "restored OFF: %d", position(a, sw));
  /* A slide toward ON: a power-up. */
  const double to_on[] = {0.2, 0.35, 0.5, 0.65, 0.8};
  if (!strcmp(a->kml->model, "25c")) {
    int x, y;
    at(a, sw, to_on[0], &x, &y);
    np_pointer(a, x, y, true);
    bool save_due = np_win32_periodic_autosave_ready(a, false, 0);
    CHECK(!save_due, "autosave became eligible before the ON slide");
    if (save_due)
      CHECK(np_state_save(a, state), "periodic save during the ON slide");
    for (size_t i = 1; i < sizeof to_on / sizeof to_on[0]; i++) {
      at(a, sw, to_on[i], &x, &y);
      np_pointer_move(a, 0, x, y);
      sim_advance(a->sim, 5000);
    }
    CHECK(!np_win32_periodic_autosave_ready(a, false, 0), "autosave became eligible before button-up");
    np_release(a); /* Win32 mouse-up for the HP-25C. */
    CHECK(np_win32_periodic_autosave_ready(a, false, 0), "autosave still blocked after button-up");
    CHECK(np_state_save(a, state), "save after the completed ON slide");
  } else {
    slide(a, sw, to_on, 5);
  }
  sim_advance(a->sim, 600000);
  CHECK(position(a, sw) == on && !dark(a), "slide to ON: %d", position(a, sw));
  CHECK(cycle_memory(a, ram, before, continuous, rcl, one, model), "power cycle");
  if (continuous) {
    /* No instructions run between the two switch settings. */
    sim_set_switch(a->sim, (uint8_t)sw, (uint8_t)off);
    CHECK(position(a, sw) == off && dark(a), "quick cycle OFF");
    sim_set_switch(a->sim, (uint8_t)sw, (uint8_t)on);
    sim_advance(a->sim, 600000);
    CHECK(position(a, sw) == on && !dark(a), "quick cycle ON");
    CHECK(cycle_memory(a, ram, before, continuous, rcl, one, "quick power cycle"),
          "quick power cycle");

    CHECK(np_state_save(a, state), "save ON for a resumed session");
    np_close(a);
    a = np_open(kml);
    CHECK(a, "reopen %s: %s", kml, np_open_error());
    if (!a) {
      free(before);
      return;
    }
    CHECK(np_state_restore(a, state), "resume from a state saved ON");
    sim_advance(a->sim, 300000);
    CHECK(position(a, sw) == on && !dark(a), "resumed session ON: %d", position(a, sw));
    slide(a, sw, to_off, 5);
    sim_advance(a->sim, 100000);
    CHECK(position(a, sw) == off && dark(a), "resumed session slid OFF");
    slide(a, sw, to_on, 5);
    sim_advance(a->sim, 600000);
    CHECK(position(a, sw) == on && !dark(a), "resumed session slid ON");
    CHECK(cycle_memory(a, ram, before, continuous, rcl, one, "power cycle after resume"),
          "power cycle after resume");
  }
  /* A state saved before the model had a power switch recorded switch 0 at
   * position 0. With switch 0 now OFF at 0, it must still restore ON. */
  CHECK(np_state_save(a, state), "save ON");
  char *text = NULL, pattern[64], *hit;
  snprintf(pattern, sizeof pattern, "number=\"%x\" position=\"%x\"", sw, on);
  CHECK(read_file(state, &text) && (hit = strstr(text, pattern)), "switch in state");
  if (text && (hit = strstr(text, pattern))) {
    hit[strlen(pattern) - 2] = (char)('0' + off);
    FILE *out = fopen(state, "wb");
    fputs(text, out);
    fclose(out);
    np_close(a);
    a = np_open(kml);
    CHECK(a && np_state_restore(a, state), "restore pre-switch state");
    if (a) {
      sim_advance(a->sim, 300000);
      CHECK(position(a, sw) == on && !dark(a), "pre-switch state restored OFF: %d", position(a, sw));
    }
  }
  free(text);
  if (a && a->kml->kswitch[sw]->position[2] && on == 2) {
    /* The 19C: a slide to the middle is PRGM, and a click there does nothing.
     * A state saved by the stock skin (switch 0 never set: recorded at OFF)
     * in PRGM restores ON and still in PRGM, not RUN. */
    const double to_prgm[] = {0.9, 0.75, 0.6, 0.5};
    slide(a, sw, to_prgm, 4);
    CHECK(position(a, sw) == 1 && !dark(a), "slide to PRGM left %d", position(a, sw));
    click(a, sw, 0.5);
    CHECK(position(a, sw) == 1, "a click on PRGM moved it to %d", position(a, sw));
    CHECK(np_state_save(a, state), "save PRGM");
    text = NULL;
    snprintf(pattern, sizeof pattern, "number=\"%x\" position=\"%x\"", sw, 1);
    CHECK(read_file(state, &text) && strstr(text, pattern), "PRGM in state");
    if (text && (hit = strstr(text, pattern))) {
      hit[strlen(pattern) - 2] = (char)('0' + off);
      FILE *out = fopen(state, "wb");
      fputs(text, out);
      fclose(out);
      np_close(a);
      a = np_open(kml);
      CHECK(a && np_state_restore(a, state), "restore stock-skin PRGM state");
      if (a) {
        sim_advance(a->sim, 300000);
        CHECK(position(a, sw) == 1 && !dark(a), "stock-skin PRGM state restored at %d", position(a, sw));
      }
    }
    free(text);
  }
  /* Every other switch still steps on a click. */
  for (int i = 0; a && i < KML_MAX_SWITCH; i++) {
    if (i == sw || !a->kml->kswitch[i]) continue;
    int p0 = position(a, i);
    click(a, i, 0.5);
    CHECK(position(a, i) != p0, "switch %d no longer steps on a click", i);
  }
  remove(state);
  free(before);
  if (a) np_close(a);
  if (failures == start)
    printf("PASS %-9s switch %d: clicks and jitter inert, slide OFF (dark, stopped, kept by save), "
           "slide ON (%s), pre-switch state ON\n", model, sw,
           continuous ? "Continuous Memory kept" : "memory cleared");
}

int main(int argc, char **argv) {
  const char *model = "-";
  if (argc != 2) return 2;
  for (size_t i = 0; i < sizeof MODELS / sizeof MODELS[0]; i++) {
    int before = failures;
    model_test(argv[1], MODELS[i].dir, MODELS[i].kml, MODELS[i].continuous, MODELS[i].sto, MODELS[i].rcl,
               MODELS[i].one, MODELS[i].seven, MODELS[i].ram);
    if (failures != before) printf("FAIL %s\n", MODELS[i].dir);
  }
  CHECK(!failures, "%d failures", failures);
  return failures != 0;
}
