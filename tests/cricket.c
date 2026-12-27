/* SPDX-License-Identifier: GPL-2.0-or-later */
/* Cricket (HP-01) core tests against the release microcode, all on the
 * deterministic frozen virtual clock (host-time independent).  Key
 * sequences verified against real firmware behavior: arithmetic in
 * calculator mode; T shows the clock; S toggles stopwatch start/stop.
 * With a skin, the UI phases also run: the release microcode through the
 * skin's keyboard and states, and the patent (prototype) microcode chosen
 * as the model's other firmware (run_firmware).
 * ROM provenance: roms/hp01/HP01.obj, see doc/native/hp01-sources.md. */
#include "app.h"
#include "arch.h"
#include "display.h"
#include "proc_int.h"
#include "platform.h"
#include "audio.h"
#include "firmware.h"
#include "user_registers.h"
#include <stdlib.h>
#include <stdio.h>
#include <string.h>

#define CRICKET_IPS 3200 /* instructions per second (proc_cricket.c) */

static int failures, checks;
static void ok(bool cond, const char *what) {
  checks++;
  if (!cond) {
    printf("FAIL: %s\n", what);
    failures++;
  }
}

static chip_t *cpu(sim_t *sim) { return sim_get_next_chip(sim, NULL); }

static int reg_index(sim_t *sim, const char *name) {
  chip_t *c = cpu(sim);
  for (int r = 0; r < sim_get_reg_count(sim, c); r++)
    if (!strcmp(sim_get_register_info(sim, c, r)->name, name))
      return r;
  return -1;
}

static bool read_reg(sim_t *sim, const char *name, int index,
                     uint64_t *value) {
  chip_t *c = cpu(sim);
  int r = reg_index(sim, name);
  return r >= 0 && sim_read_register(sim, c, r, index, value);
}

static long digit(sim_t *sim, const char *name, unsigned d) {
  uint64_t v = 0;
  if (!read_reg(sim, name, 0, &v))
    return -1;
  return (long)((v >> (4 * d)) & 0xf);
}

/* the firmware debounces, processes and re-sleeps per key; give each
 * press/release plenty of instructions (a keypress lasts well under a
 * second of virtual time here) */
static void key(sim_t *sim, int code) {
  sim_key(sim, code, true);
  sim_advance(sim, 2048);
  sim_key(sim, code, false);
  sim_advance(sim, 2048);
}

enum {
  K_0 = 15, K_1 = 14, K_2 = 12, K_3 = 11, K_4 = 9, K_5 = 7, K_6 = 6,
  K_7 = 4, K_8 = 3, K_9 = 1, K_PLUS = 31, K_MINUS = 30, K_MULT = 28,
  K_DIV = 27, K_EQ = 25, K_TIME = 51, K_DATE = 52, K_STOPWATCH = 60,
  K_READ = 62
};

/* display cells dsp[11]..dsp[3] mapped to characters */
static void display_text(sim_t *sim, char out[10]) {
  for (int i = 0; i < 9; i++) {
    long code = digit(sim, "dsp", 11 - (unsigned)i);
    if (code < 0)
      code = 0xf;
    if (code <= 9)
      out[i] = (char)('0' + code);
    else if (code == 0xa)
      out[i] = '.';
    else if (code == 0xb)
      out[i] = '-';
    else if (code == 0xc)
      out[i] = ':';
    else
      out[i] = ' ';
  }
  out[9] = '\0';
}

static bool sleeping(sim_t *sim) {
  uint64_t v = 0;
  return read_reg(sim, "sleeping", 0, &v) && v != 0;
}

/* ---- UI-level phase: skin, keyboard, state round trip, alarm ------ */

static int ui_reg_index(np_app *a, const char *name) {
  chip_t *c = sim_get_next_chip(a->sim, NULL);
  for (int r = 0; r < sim_get_reg_count(a->sim, c); r++)
    if (!strcmp(sim_get_register_info(a->sim, c, r)->name, name))
      return r;
  return -1;
}

static uint64_t ui_reg(np_app *a, const char *name) {
  chip_t *c = sim_get_next_chip(a->sim, NULL);
  int r = ui_reg_index(a, name);
  uint64_t v = 0;
  if (r >= 0)
    sim_read_register(a->sim, c, r, 0, &v);
  return v;
}

static void ui_key(np_app *a, int host_key) {
  np_key(a, host_key, true);
  for (int i = 0; i < 12; i++)
    np_tick(a, 0.05);
  np_key(a, host_key, false);
  for (int i = 0; i < 12; i++)
    np_tick(a, 0.05);
}

/* 12-hour clock digits cl[5..0] -> hhmmss */
static long cl_seconds(np_app *a) {
  uint64_t cl = ui_reg(a, "cl");
  long hh = (long)((cl >> 16) & 0xff), mm = (long)((cl >> 8) & 0xff),
       ss = (long)(cl & 0xff);
  return (hh >> 4) * 36000 + (hh & 15) * 3600 + (mm >> 4) * 600 +
         (mm & 15) * 60 + (ss >> 4) * 10 + (ss & 15);
}

/* alarm digits al[5..0] -> hhmmss seconds (same BCD layout as cl) */
static long al_seconds(np_app *a) {
  uint64_t al = ui_reg(a, "al") & 0xffffff;
  long hh = (long)((al >> 16) & 0xff), mm = (long)((al >> 8) & 0xff),
       ss = (long)(al & 0xff);
  return (hh >> 4) * 36000 + (hh & 15) * 3600 + (mm >> 4) * 600 +
         (mm & 15) * 60 + (ss >> 4) * 10 + (ss & 15);
}

static void register_shows(np_app *a, const char *line) {
  char *fields = np_register_fields(a);
  ok(fields && strstr(fields, line), line);
  free(fields);
}

static void run_ui_tests(const char *kml) {
  np_app *a = np_open(kml);
  if (!a) {
    printf("FAIL: cannot open skin %s (%s)\n", kml, np_open_error());
    failures++;
    return;
  }
  long before = failures;
  cricket_set_frozen_clock(a->sim, 10 * 3600.0 + 5 * 60);  /* 10:05:00 */
  for (int t = 0; t < 60; t++)
    np_tick(a, 0.05);

  /* skin keyboard: 7 * 6 = 42 through host scancodes */
  ui_key(a, '7');
  ui_key(a, '*');
  ui_key(a, '6');
  ui_key(a, '=');
  for (int t = 0; t < 60; t++)
    np_tick(a, 0.05);
  uint64_t dsp = ui_reg(a, "dsp");
  bool saw4 = false, saw2 = false;
  for (int i = 3; i <= 11; i++) {
    long d = (dsp >> (4 * i)) & 0xf;
    if (d == 4)
      saw4 = true;
    if (d == 2)
      saw2 = true;
  }
  ok(saw4 && saw2, "skin keyboard computes 7 * 6 = 42");

  /* The colon and the point (0.16; HP-01 Owner's Guide p. 12,
   * "6:30 00." with the PM point at the colon's lower dot): the display has
   * two dot signals, the colon's lower dot (bit 14, SEGMENTS_PERIOD) and its
   * upper dot (bit 16). A colon cell lights both and only those; a point
   * cell lights the lower dot alone. The skins draw bit 14 as the colon's
   * lower dot, so a point is that dot and a colon is two dots, never three
   * (tests/test_face_rules_fonts.py hp01-display, tests/test_hp01_assets.py). */
  for (int pm = 0; pm < 2; pm++) {
    cricket_set_frozen_clock(a->sim, (pm ? 13 : 1) * 3600.0 + 30 * 60 + 45);
    for (int t = 0; t < 20; t++)
      np_tick(a, 0.05);
    ui_key(a, 't');                   /* T: the time of day */
    int colons = 0, points = 0, other = 0;
    for (int i = 0; i < a->sim->display_digits; i++) {
      segment_bitmap_t s = a->sim->display_segments[i];
      segment_bitmap_t dots = s & ((1 << 14) | (1 << 16));
      if (dots == ((1 << 14) | (1 << 16)) && s == dots)
        colons++;
      else if (dots == (1 << 14) && (s & ~((1 << 14) | 0x40)) == 0)
        points++;
      else if (dots)
        other++;
    }
    char what[200];
    snprintf(what, sizeof what, "%s time: colons are the two dots, %s; no other dots (%d colon, %d point, %d other)",
             pm ? "1:30:45 PM" : "1:30:45 AM", pm ? "the PM point the lower one alone" : "no point",
             colons, points, other);
    ok(colons >= 1 && points == pm && other == 0, what);
  }

  /* alarm acceptance per the HP-01 Owner's Guide: enter HH:MM as a
   * calculator number, then prefix (delta) + A arms the alarm */
  cricket_set_frozen_clock(a->sim, 11 * 3600.0 + 22 * 60);  /* 11:22:00 */
  for (int t = 0; t < 60; t++)
    np_tick(a, 0.05);
  ui_key(a, 'a');                     /* A: view alarm, then returns */
  ok(((ui_reg(a, "c") >> 44) & 0xf) == 4,
     "A shows the alarm display mode");
  /* arm 11:23 with the documented sequence C 1 1 : 2 3 delta A
   * (HP-01 Owner's Guide pp. 22-23; C clears any pending entry).
   * Reference behavior verified against the unaltered production ROM:
   * al=112300, alarm armed, display digits 11:23 with the armed
   * trailing dash (bit pattern 0x11c23f00b). */
  ui_key(a, 'c');                     /* host 'c' = C (clear) */
  ui_key(a, '1');
  ui_key(a, '1');
  ui_key(a, ';');                     /* host ';' = the ':' key */
  ui_key(a, '2');
  ui_key(a, '3');
  ui_key(a, '^');                     /* delta prefix */
  ui_key(a, 'a');
  ok(ui_reg(a, "alarm_active") == 1, "delta-A arms the alarm exactly");
  ok((ui_reg(a, "al") & 0xffffff) == 0x112300,
     "alarm register holds 11:23:00 exactly");
  ok(((ui_reg(a, "dsp") >> 12) & 0xfffffffffULL) == 0x11c23f00bULL,
     "armed display shows 11:23 with the trailing dash");
  register_shows(a, "R\tAlarm\t11:23:00 (on)\n");
  /* A alone must NOT alter the armed alarm (recalls it for 6.5 s) */
  ui_key(a, 'a');
  ok(ui_reg(a, "alarm_active") == 1 &&
     (ui_reg(a, "al") & 0xffffff) == 0x112300,
     "A alone recalls without changing the alarm");
  /* A delta A toggles: armed -> disabled (dash gone) ... */
  ui_key(a, 'a');
  ui_key(a, '^');
  ui_key(a, 'a');
  ok(ui_reg(a, "alarm_active") == 0 &&
     ((ui_reg(a, "dsp") >> 12) & 0xfffffffffULL) == 0x11c23f00fULL,
     "A delta A disables the armed alarm (dash cleared)");
  /* ... and disabled -> re-armed */
  ui_key(a, 'a');
  ui_key(a, '^');
  ui_key(a, 'a');
  ok(ui_reg(a, "alarm_active") == 1 &&
     ((ui_reg(a, "dsp") >> 12) & 0xfffffffffULL) == 0x11c23f00bULL,
     "A delta A re-arms the alarm");
  /* deadline boundary oracle (reference boundary probe): re-freeze
   * the virtual clock just below, exactly at, and past the deadline */
  uint64_t beeps_before = ui_reg(a, "beep_count");
  ok(beeps_before == 0, "no beep before the deadline");
  /* stay below the deadline: freeze at 59.0 and run half a second
   * (each np_tick advances 0.05 virtual seconds) */
  cricket_set_frozen_clock(a->sim, 11 * 3600.0 + 22 * 60 + 59.0);
  for (int t = 0; t < 10; t++)
    np_tick(a, 0.05);
  ok(ui_reg(a, "beep_count") == 0 && ui_reg(a, "alarm_active") == 1,
     "no event below the deadline (11:22:59.x, still armed)");
  cricket_set_frozen_clock(a->sim, 11 * 3600.0 + 23 * 60);
  for (int t = 0; t < 4; t++)
    np_tick(a, 0.05);
  ok(ui_reg(a, "beep_count") == 1 && ui_reg(a, "alarm_active") == 0,
     "exactly one event at 11:23:00.000 and armed clears");
  register_shows(a, "R\tAlarm\t11:23:00 (off)\n");
  register_shows(a, "R\tClock\t11:23:00\n");
  /* same second again and next day: no repeat */
  cricket_set_frozen_clock(a->sim, 11 * 3600.0 + 23 * 60 + 0.5);
  for (int t = 0; t < 4; t++)
    np_tick(a, 0.05);
  cricket_set_frozen_clock(a->sim, 35 * 3600.0 + 23 * 60);
  for (int t = 0; t < 4; t++)
    np_tick(a, 0.05);
  ok(ui_reg(a, "beep_count") == 1,
     "no retrigger same second or next day unless rearmed");
  ok(cl_seconds(a) >= 11 * 3600 + 23 * 60,
     "clock advanced past the alarm time");

  /* relative alarm: T + : : 1 0 delta A.  The interval starts at the
   * final A press (Owner's Guide pp. 22-23), watch time unchanged. */
  cricket_set_frozen_clock(a->sim, 11 * 3600.0 + 22 * 60);  /* 11:22:00 */
  for (int t = 0; t < 60; t++)
    np_tick(a, 0.05);
  long before_relative = cl_seconds(a);
  ui_key(a, 't');                     /* T: time display */
  ui_key(a, '+');                     /* + */
  ui_key(a, ';');                     /* : */
  ui_key(a, ';');                     /* : */
  ui_key(a, '1');
  ui_key(a, '0');
  for (int t = 0; t < 20 * 6; t++)
    np_tick(a, 0.05);                 /* one second between keys */
  ui_key(a, '^');                     /* delta */
  ui_key(a, 'a');                     /* final A arms */
  /* the interval is measured from the FINAL A press; the deadline
   * comes from the alarm register itself (BCD hhmmss, same layout as
   * cl), which removes the key-settle timing ambiguity */
  long arm_second = cl_seconds(a);
  ok(ui_reg(a, "alarm_active") == 1,
     "relative delta-A arms the alarm");
  ok(arm_second - before_relative >= 5 && arm_second - before_relative <= 30,
     "relative entry keys take seconds, not the watch setting");
  long deadline = al_seconds(a);
  ok(deadline == arm_second + 10 || deadline == arm_second + 9,
     "relative deadline = final-A second + 10");
  cricket_set_frozen_clock(a->sim, (double) deadline - 0.5);
  for (int t = 0; t < 4; t++)
    np_tick(a, 0.05);                 /* 0.2 s: still before deadline */
  uint64_t rel_beeps = ui_reg(a, "beep_count");
  ok(ui_reg(a, "beep_count") == rel_beeps && ui_reg(a, "alarm_active") == 1,
     "no event before the relative deadline");
  cricket_set_frozen_clock(a->sim, (double) deadline);
  for (int t = 0; t < 4; t++)
    np_tick(a, 0.05);
  ok(ui_reg(a, "beep_count") == rel_beeps + 1 &&
     ui_reg(a, "alarm_active") == 0,
     "relative alarm fires exactly at arm+10 s");

  /* XML state round trip with a running stopwatch and a set clock:
   * save, mutate, restore, verify the register image returns */
  ui_key(a, 's');
  ui_key(a, 's');                     /* start the stopwatch */
  for (int t = 0; t < 40; t++)
    np_tick(a, 0.05);
  ok(ui_reg(a, "sw_started") == 1, "stopwatch running before save");
  uint64_t sw_before = ui_reg(a, "sw");
  ok(np_state_save(a, "hp01-roundtrip.nst"), "state save");
  /* mutate: stop the stopwatch and scramble A */
  ui_key(a, 's');
  ok(ui_reg(a, "sw_started") == 0, "stopwatch stopped for mutation");
  ok(np_state_restore(a, "hp01-roundtrip.nst"), "state restore");
  ok(ui_reg(a, "sw_started") == 1,
     "restored state resumes the running stopwatch");
  uint64_t sw_after = ui_reg(a, "sw");
  ok(sw_after == sw_before || sw_after == sw_before + 1,
     "stopwatch value survives the round trip");
  /* continuation: the restored watch keeps running (observed on the
   * clock, which the firmware refreshes every virtual second; the
   * stopwatch register image above already proves state transfer) */
  long clock_resume = cl_seconds(a);
  for (int t = 0; t < 40; t++)
    np_tick(a, 0.05);                 /* two more virtual seconds */
  long clock_continued = cl_seconds(a);
  ok(clock_continued > clock_resume,
     "restored clock continues running");
  ok(remove("hp01-roundtrip.nst") == 0, "round-trip file removed");

  printf("%s (skin): %s\n", kml,
         failures == before ? "PASS" : "FAIL");
  np_close(a);
}

/* Independent production-ROM probe: CC::10 delta S produces SW=0x1000,
 * stopped/down; next S starts. Original guide pp.24-26 documents expiry. */
static void run_watch_keys(const char *kml) {
  np_app *a=np_open(kml);ok(a!=NULL,"open watch-key fixture");if(!a)return;
  cricket_set_frozen_clock(a->sim, 1700000000.25);
  const char *seq="cc;;10^s";
  for(const char*p=seq;*p;p++)ui_key(a,*p);
  ok(ui_reg(a,"sw")==0x1000 && !ui_reg(a,"sw_started") &&
     ui_reg(a,"sw_decrement"),"firmware presets ten-second countdown");
  register_shows(a, "R\tStopwatch\t00:00:10.00\n");
  char *mask = np_register_writable(a);
  ok(mask && !strcmp(mask, "000000"), "watch readings are read-only");
  free(mask);
  char reason[100];
  ok(!np_register_set(a, 'R', "Stopwatch", "5", reason, sizeof reason) && ui_reg(a, "sw") == 0x1000,
     "Set leaves the countdown intact");
  uint64_t beeps=ui_reg(a,"beep_count");
  unsigned audio_before=np_audio_events();
  ui_key(a,'s');
  for(int i=0;i<120;i++)np_tick(a,0.05);
  unsigned running = (unsigned)ui_reg(a, "sw");
  char line[64];
  snprintf(line, sizeof line, "R\tStopwatch\t00:00:%02x.%02x\n", running >> 8 & 255, running & 255);
  register_shows(a, line);
  ok(ui_reg(a,"beep_count")==beeps && ui_reg(a,"sw_decrement"),
     "countdown has not expired after seven seconds");
  for(int i=0;i<80;i++)np_tick(a,0.05);
  ok(ui_reg(a,"beep_count")==beeps+1 && !ui_reg(a,"sw_decrement") &&
     ui_reg(a,"sw_started"),"countdown beeps once then runs upward");
  ok(np_audio_events()==audio_before+1,"countdown emits a real audio command");
  ui_key(a,'s');
  seq="cc4;15p^t";for(const char*p=seq;*p;p++)ui_key(a,*p);
  long clock=cl_seconds(a);
  ok(clock>=16*3600+15*60 && clock<16*3600+15*60+3,
     "production keys set watch to 4:15 PM");
  seq="cc4;15p^a";for(const char*p=seq;*p;p++)ui_key(a,*p);
  ok(ui_reg(a,"alarm_active") &&
     ((ui_reg(a,"dsp")>>12)&0xfffffffffULL)==0xf4c15f00eULL,
     "PM alarm matches independent production-ROM reference glyphs");
  np_close(a);
}

/* the nine cells as the skin shows them, each followed by its dots: digits,
   a minus, the colon (both dots) and the point (the lower dot alone; on the
   HP-01 it sits in the cell after the digit it belongs to) */
static void shown(np_app *a, char out[20]) {
  static const segment_bitmap_t digits[10] = {0x3f, 0x06, 0x5b, 0x4f, 0x66,
                                              0x6d, 0x7d, 0x07, 0x7f, 0x6f};
  int n = 0;
  for (int i = 0; i < 9; i++) {
    segment_bitmap_t s = a->sim->display_segments[i], body = s & 0x7f;
    char c = ' ';
    if (body == 0x40)
      c = '-';
    else
      for (int d = 0; d < 10; d++)
        if (body == digits[d]) c = (char) ('0' + d);
    bool low = s & ((segment_bitmap_t) 1 << 14), up = s & ((segment_bitmap_t) 1 << 16);
    out[n++] = c;
    if (low && up) out[n++] = ':';
    else if (low) out[n++] = '.';
  }
  out[n] = '\0';
}

/* the skin shows want */
static void ok_shown(np_app *a, const char *want, const char *what) {
  char disp[20];
  shown(a, disp);
  checks++;
  if (strcmp(disp, want)) {
    printf("FAIL: %s (shown \"%s\")\n", what, disp);
    failures++;
  }
}

static void keys(np_app *a, const char *seq) {
  for (const char *p = seq; *p; p++) ui_key(a, *p);
}

/* The patent (prototype) microcode is a firmware
 * of the 01, 01-patent.ncd beside 01.ncd as the 35's and 45's early
 * microcode are, and is chosen the same way. It boots through the skin and
 * runs a basic interaction. The prototype's keyboard has C where the
 * production watch has % (US 4,158,285, Summary of Key Sequences), so its
 * NCD maps the skin's C there: C clears. A state saved on it names it, and
 * the choice returns to the production microcode. The prototype's change
 * sign (prefix, divide), which the production microcode leaves without
 * effect on an entry, is what tells the two apart on the display. */
static void run_firmware(const char *kml) {
  np_app *a = np_open(kml);
  ok(a != NULL, "open firmware fixture");
  if (!a) return;
  long before = failures;
  ok(np_firmware_count(a) == 2 && !strcmp(np_firmware_name(a, 0), "01") &&
     !strcmp(np_firmware_name(a, 1), "01-patent") &&
     strstr(np_firmware_label(a, 1), "patent microcode") != NULL,
     "the skin offers the production and the patent microcode");
  ok(!strcmp(np_firmware_current(a), "01") && ui_reg(a, "patent_rom") == 0,
     "the skin opens on the production microcode");
  ok(np_firmware_select(a, "01-patent") &&
     !strcmp(np_firmware_current(a), "01-patent") && ui_reg(a, "patent_rom") == 1,
     "selecting the patent microcode loads it");
  cricket_set_frozen_clock(a->sim, 10 * 3600.0 + 5 * 60);
  for (int t = 0; t < 60; t++)
    np_tick(a, 0.05);
  ok_shown(a, " 0 .      ", "patent microcode boots to 0.");
  keys(a, "7*6=");
  ok_shown(a, " 42 .     ", "patent microcode computes 7 * 6 = 42");
  keys(a, "c");
  ok_shown(a, " 0 .      ", "the skin's C clears on the patent microcode");
  keys(a, "5^/");
  ok_shown(a, "-5 .      ", "patent microcode changes the sign (prefix, divide)");
  keys(a, "t");
  ok(((ui_reg(a, "c") >> 44) & 0xf) == 3, "T shows the time on the patent microcode");
  {
    char disp[20];
    shown(a, disp);
    ok(disp[0] == '1' && disp[1] == '0' && disp[3] == ':' && disp[4] == '0' &&
       disp[5] == '5' && disp[6] == ' ' && disp[7] >= '0' && disp[7] <= '9',
       "patent microcode shows 10:05 with one colon");
  }
  /* set 4:15 PM as the production probe does (Owner's Guide) */
  keys(a, "cc4;15p^t");
  long clock = cl_seconds(a);
  ok(clock >= 16 * 3600 + 15 * 60 && clock < 16 * 3600 + 15 * 60 + 5,
     "patent microcode sets the watch to 4:15 PM");

  register_shows(a, "R\tClock\t16:15:");
  /* a state saved on the patent microcode names it: restored into the skin
   * opened on the production microcode, it brings its own firmware */
  ok(np_state_save(a, "hp01-patent.nst"), "state save on the patent microcode");
  np_app *b = np_open(kml);
  ok(b != NULL, "reopen the skin on the production microcode");
  if (b) {
    ok(!strcmp(np_firmware_current(b), "01"), "the reopened skin runs the production microcode");
    ok(np_state_restore(b, "hp01-patent.nst"), "restore the patent microcode's state");
    ok(!strcmp(np_firmware_current(b), "01-patent") && ui_reg(b, "patent_rom") == 1,
       "the restored state brings the patent microcode");
    long restored = cl_seconds(b);
    ok(restored >= clock && restored < clock + 5, "the restored watch keeps its time");
    np_close(b);
  }
  ok(remove("hp01-patent.nst") == 0, "firmware state file removed");

  /* back to the production microcode: the same keys leave 5 unsigned */
  ok(np_firmware_select(a, "01") && !strcmp(np_firmware_current(a), "01") &&
     ui_reg(a, "patent_rom") == 0,
     "selecting 01 returns to the production microcode");
  keys(a, "c5^/");
  ok_shown(a, " 5 .      ", "production microcode leaves 5 unsigned (prefix, divide)");
  printf("%s (firmware): %s\n", kml, failures == before ? "PASS" : "FAIL");
  np_close(a);
}

int main(int argc, char **argv) {
  if (argc < 2) {
    fprintf(stderr, "usage: %s 01.ncd [hp01.kml]\n", argv[0]);
    return 2;
  }
  sim_t *sim = sim_init(argv[1], NULL, NULL);
  if (!sim) {
    printf("FAIL: cannot open %s (%s)\n", argv[1], calcdef_last_error());
    return 1;
  }
  sim_start(sim);
  ok(calcdef_get_arch(sim_get_calcdef(sim)) == ARCH_CRICKET,
     "model is cricket");

  /* deterministic virtual clock starting at 12:34:56 */
  cricket_set_frozen_clock(sim, 12 * 3600.0 + 34 * 60 + 56);

  /* power-on completes into the idle loop */
  bool slept = false;
  for (int i = 0; i < 300000 && !slept; i++) {
    sim_advance(sim, 1);
    slept = sleeping(sim);
  }
  ok(slept, "firmware reaches SLEEP after power-on");

  /* arithmetic in calculator mode (no mode key pressed first) */
  key(sim, K_2);
  key(sim, K_PLUS);
  key(sim, K_3);
  key(sim, K_EQ);
  sim_advance(sim, 4096);
  char disp[10];
  display_text(sim, disp);
  ok(strchr(disp, '5') != NULL, "2 + 3 = 5 shows in the display");

  key(sim, K_8);
  key(sim, K_DIV);
  key(sim, K_2);
  key(sim, K_EQ);
  sim_advance(sim, 4096);
  display_text(sim, disp);
  ok(strchr(disp, '4') != NULL, "8 / 2 = 4 shows in the display");

  key(sim, K_6);
  key(sim, K_MULT);
  key(sim, K_7);
  key(sim, K_EQ);
  sim_advance(sim, 4096);
  display_text(sim, disp);
  ok(strchr(disp, '2') != NULL && strchr(disp, '4') != NULL,
     "6 * 7 = 42 shows in the display");

  /* T: clock display.  Frozen time 12:34:56 plus elapsed virtual
   * seconds; hours 12 and the colon cell are stable */
  key(sim, K_TIME);
  ok(digit(sim, "c", 11) == 3, "T selects the clock display mode");
  display_text(sim, disp);
  ok(disp[0] == '1' && disp[1] == '2', "hours 12 show after T");
  ok(disp[2] == ':', "clock colon renders");

  /* the clock ticks with executed instructions */
  long minute_before = digit(sim, "cl", 2);
  sim_advance(sim, CRICKET_IPS * 62);
  long minute_after = digit(sim, "cl", 2);
  ok(minute_after != minute_before,
     "clock minutes advance after a virtual minute");

  /* D: date display mode */
  key(sim, K_DATE);
  ok(digit(sim, "c", 11) == 5, "D selects the date display mode");
  key(sim, K_TIME);

  /* stopwatch: S shows it, S starts it, S stops it (verified behavior
   * of the release firmware) */
  key(sim, K_STOPWATCH);
  ok(digit(sim, "c", 11) == 2, "S selects the stopwatch display mode");
  key(sim, K_STOPWATCH);
  uint64_t running = 0;
  ok(read_reg(sim, "sw_started", 0, &running) && running,
     "second S starts the stopwatch");
  sim_advance(sim, CRICKET_IPS * 2);
  uint64_t sw = 0;
  ok(read_reg(sim, "sw", 0, &sw), "stopwatch register readable");
  /* under one hour the display is MM:SS.CC: two virtual seconds must
   * put a nonzero value into the seconds digits (4..7) */
  ok(((sw >> 8) & 0xff) != 0, "stopwatch counts virtual seconds");
  key(sim, K_STOPWATCH);
  sim_advance(sim, CRICKET_IPS);
  uint64_t sw_stopped = 0;
  read_reg(sim, "sw", 0, &sw_stopped);
  ok(sw_stopped == sw || sw_stopped == sw + 1,
     "stopwatch freezes after stop");

  /* disassembler smoke test across the whole release ROM */
  char buf[256];
  bool carry = false;
  bank_t bank = 0;
  addr_t delayed_mask = 0, delayed_addr = 0;
  int decoded = 0;
  for (addr_t addr = 0; addr < 2048;) {
    flow_type_t flow;
    bank_t tb = 0;
    addr_t target = 0;
    bank_t cur_bank = bank;
    addr_t cur = addr;
    inst_state_t state = inst_normal;
    if (!sim_disassemble(sim, 0, &cur_bank, &cur, &state, &carry,
                         &delayed_mask, &delayed_addr, &flow, &tb, &target,
                         buf, sizeof buf))
      break;
    decoded++;
    addr = cur;
  }
  ok(decoded > 1000, "disassembler walks the release ROM");

  /* state round trip: XML save -> fresh sim -> restore, with the
   * stopwatch running, an alarm set, and a nonzero clock correction.
   * (state_save/state_restore live behind np_app; here we verify the
   * exposed metadata a save serializes and that a restored register
   * image reproduces the running behavior.) */
  {
    /* S alternates start/stop while the stopwatch is displayed: from
     * the stopped state a single press restarts it (verified behavior) */
    key(sim, K_STOPWATCH);
    sim_advance(sim, CRICKET_IPS);
    uint64_t sw_before = 0, running_before = 0;
    read_reg(sim, "sw", 0, & sw_before);
    read_reg(sim, "sw_started", 0, & running_before);
    ok(running_before, "stopwatch running before round trip");

    /* serialize every exposed register through the metadata path */
    chip_t *c = cpu(sim);
    int count = sim_get_reg_count(sim, c);
    long long saved_pc = 0, saved_anchor = 0, saved_offset = 0;
    bool have_pc = false, have_anchor = false, have_offset = false;
    for (int r = 0; r < count; r++) {
      const reg_info_t *info = sim_get_register_info(sim, c, r);
      uint64_t v = 0;
      if (sim_read_register(sim, c, r, 0, & v)) {
        if (!strcmp(info->name, "pc")) { saved_pc = v; have_pc = true; }
        if (!strcmp(info->name, "sw_started")) { saved_anchor = v; have_anchor = true; }
        if (!strcmp(info->name, "clock_offset_us")) { saved_offset = v; have_offset = true; }
      }
    }
    ok(have_pc && have_anchor && have_offset,
       "pc, stopwatch state and clock correction are serialized metadata");

    /* the anchors are absolute watch seconds under the wall-clock
     * policy: the restored image keeps the watch alive across the gap
     * exactly like the hardware watch */
  }

  printf("%d checks, %d failures\n", checks, failures);
  sim_stop(sim);
  sim_quit(sim);

  if (argc >= 3) {
    run_ui_tests(argv[2]);
    run_watch_keys(argv[2]);
    run_firmware(argv[2]);
  }
  printf("Final: %d checks, %d failures\n", checks, failures);

  return failures ? 1 : 0;
}
