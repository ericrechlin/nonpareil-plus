/* SPDX-License-Identifier: GPL-2.0-or-later */
/* The HP-75C in the app (native/app.c, src/proc_capricorn.c): it opens on its
 * prepared face, boots, takes typed text and face keys, and paints its LCD.
 * Needs the ROMs (roms/hp75) beside the prepared face; without them it checks
 * that the model opens and says so, then skips (77).
 *
 *   np-hp75-app-test calculators/75c-adaptive/75c.kml [frame.ppm] */
#include <math.h>
#include <sys/time.h>
#include "app.h"
#include "audio.h"
#include "proc_capricorn.h"
#include "hp75_ports.h"
#include "overlay.h"
#include "hp75_load_list.h"
#include "hpil.h"
#include "ilvideo/ilvideo.h"
#include "ilvideo/render.h"
#include "ilvideo/char_unicode.h"
#include "hp75_screen_fonts.h"
#include "hp75/hp75_lcd_font.h"
#include "keymap.h"
#include "skin_switch.h"
#include "paper_text.h"
#include "elapsed_time_us.h"
#include "file_claim.h"
#include <sys/wait.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>
#include <time.h>

static int failures;
#define CHECK(c, ...) do { if (!(c)) { fprintf(stderr, "FAIL %s:%d: ", __FILE__, __LINE__); \
  fprintf(stderr, __VA_ARGS__); fputc('\n', stderr); failures++; } } while (0)

/* An HP-IL loop outside the HP-75, as a TCP or PIL-Box link is
   (native/hpil.c): frames the HP-75 sends wait in a queue, as on a socket,
   and come back through np_hpil_receive after an HP-92198 video interface
   has seen them. */
static np_ilvideo outside;
static bool loop_attached;
static int out_queue = -1;
static unsigned out_frames;
static bool loop_send(void *ref, uint16_t frame) {
  (void)ref;
  out_queue = frame;
  out_frames++;
  return true;
}
static void loop_deliver(np_app *a) {
  if (out_queue < 0) return;
  uint16_t f = np_ilvideo_frame(&outside, (uint16_t)out_queue);
  out_queue = -1;
  np_hpil_receive(a->sim, a->hpil_chip, f);
}
static bool screen_has(const Terminal *t, const char *text) {
  for (int r = 0; r < t->rows; r++) {
    char row[TERMINAL_MAX_COLS + 1];
    memcpy(row, TerminalRow(t, r), (size_t)t->cols);
    row[t->cols] = 0;
    if (strstr(row, text)) return true;
  }
  return false;
}
static void run(np_app *a, double seconds) {
  /* 100,000 cycles a second (ncd/75c: 800 kHz / 8) */
  unsigned cycles = (unsigned)(seconds * 100000);
  if (!loop_attached) { sim_advance(a->sim, cycles); return; }
  /* the core stops when a frame goes out; it comes back before the next cycle */
  while (cycles--) { loop_deliver(a); sim_advance(a->sim, 1); }
  loop_deliver(a);
}
/* until the HP-75 waits for a key with none queued (at most max seconds) */
static void settle(np_app *a, double max) {
  hp75_t *m = capricorn_machine(a->sim);
  for (double t = 0; t < max; t += 0.01) {
    run(a, 0.01);
    if (m->light_sleep && !hp75_key_pending(m)) break;
  }
}
static const char *lcd(np_app *a) {
  static hp75_display_t d;
  capricorn_display(a->sim, &d);
  return d.lcd;
}
static void type(np_app *a, const char *s) {
  for (; *s; s++) {
    int k = *s == '\n' ? 13 : (unsigned char)*s;
    np_key(a, k, true);
    np_key(a, k, false);
    settle(a, 5);
    if (getenv("HP75_TRACE")) {
      hp75_t *m = capricorn_machine(a->sim);
      printf("  key %02x [%s] light=%d deep=%d queue=%d/%d pc=%04x\n", k, lcd(a),
             m->light_sleep, m->deep_sleep, m->keyq_head, m->keyq_tail, m->regCPU.reg.pc);
    }
  }
}
static bool shows(np_app *a, const char *text) { return strstr(lcd(a), text) != NULL; }

enum { SPEAKER_RATE = 24000 };
typedef struct {
  unsigned audible, edges, first_edge, last_edge, sweeps;
} speaker_pcm;

static speaker_pcm read_speaker(unsigned count) {
  speaker_pcm result = {0};
  int16_t samples[2400];
  int16_t previous = 0;
  unsigned last_interval = 0;
  for (unsigned base = 0; base < count;) {
    unsigned n = count - base;
    if (n > 2400) n = 2400;
    np_audio_render(samples, n, SPEAKER_RATE);
    for (unsigned i = 0; i < n; i++) {
      int16_t sample = samples[i];
      result.audible += sample != 0;
      if (sample && previous && sample != previous) {
        unsigned position = base + i;
        unsigned interval = position - result.last_edge;
        if (last_interval && interval > 4 * last_interval)
          result.sweeps++;
        if (!result.edges)
          result.first_edge = position;
        result.edges++;
        result.last_edge = position;
        last_interval = result.edges > 1 ? interval : 0;
      }
      previous = sample;
    }
    base += n;
  }
  return result;
}

static void check_tone(const char *what, double hz, double seconds) {
  speaker_pcm pcm = read_speaker((unsigned)((seconds + 0.05) * SPEAKER_RATE));
  double measured_seconds = (double)pcm.audible / SPEAKER_RATE;
  double measured_hz = pcm.edges > 1 ?
      (pcm.edges - 1) * (double)SPEAKER_RATE / (2 * (pcm.last_edge - pcm.first_edge)) : 0;
  printf("speaker %s: %.1f Hz, %.4f s\n", what, measured_hz, measured_seconds);
  CHECK(fabs(measured_seconds - seconds) < .002, "%s duration %.4f", what, measured_seconds);
  CHECK(fabs(measured_hz - hz) < hz * .025, "%s pitch %.1f", what, measured_hz);
}

static void check_beeper(np_app *a) {
  CHECK(np_beep_supported(a), "Allow Beep is missing");
  /* Owner's Manual p. 30 gives about 0.1 s for the default and
     frequency-only forms. The ROM actually uses 1024 RTC ticks. */
  np_audio_silence();
  type(a, "BEEP\n");
  check_tone("BEEP", 1400, .0625);
  type(a, "BEEP 261\n");
  check_tone("BEEP 261", 261, .0625);
  type(a, "BEEP 220,1.5\n");
  check_tone("BEEP 220,1.5", 220, 1.5);
  type(a, "BEEP 1000,.002\n");
  CHECK(read_speaker(240).audible == 47, "short BEEP lost across a CPU slice");

  type(a, "BEEP OFF\n");
  unsigned events = np_audio_events();
  type(a, "BEEP\nPRINT 1/0\n");
  CHECK(np_audio_events() == events && !read_speaker(2400).audible, "BEEP OFF");
  type(a, "\x1b" "BEEP ON\nPRINT 1/0\n");
  check_tone("error after BEEP ON", 1400, .0625);
  type(a, "\x1b");

  np_audio_allow_beep(false);
  events = np_audio_events();
  type(a, "BEEP 440,.1 @ DISP 2+3\n");
  CHECK(shows(a, " 5"), "muting changed the BASIC result");
  CHECK(np_audio_events() == events + 1 && !read_speaker(4800).audible,
        "Allow Beep did not silence the tone");
  np_audio_allow_beep(true);
  CHECK(!read_speaker(2400).audible, "expired muted tone resumed");
  type(a, "\x1b" "BEEP 440,.1\n");
  CHECK(read_speaker(240).audible == 240, "no tone before mute");
  np_audio_allow_beep(false);
  CHECK(!read_speaker(2400).audible, "Allow Beep left an active tone audible");
  np_audio_allow_beep(true);
  type(a, "\x1b" "BEEP 440,120");
  np_key(a, NP_HOST_ENTER, true);
  np_key(a, NP_HOST_ENTER, false);
  run(a, .5);
  unsigned long_samples = read_speaker(45 * SPEAKER_RATE).audible;
  CHECK(long_samples == 45 * SPEAKER_RATE,
        "long BEEP stopped at %u samples [%s]", long_samples, lcd(a));
  type(a, "\x1b");
  CHECK(!read_speaker(2400).audible, "ATTN did not interrupt BEEP");

  type(a, "10 ON TIMER #1,.1 BEEP 440,.1\n20 WAIT .5\n30 OFF TIMER #1\n"
          "40 DISP \"TIMER OK\"\nRUN\n");
  CHECK(shows(a, "TIMER OK"), "program did not continue after the timer");
  check_tone("ON TIMER", 440, .1);
  type(a, "DELETE 10,40\n");
}

static void schedule_appointment(np_app *a, int minute, const char *entry) {
  hp75_set_clock(capricorn_machine(a->sim), 2026, 12, 13, 12, minute, 10);
  np_key(a, NP_HOST_F1 + 2, true);
  np_key(a, NP_HOST_F1 + 2, false);
  settle(a, 1);
  np_key(a, NP_HOST_F1 + 5, true);
  np_key(a, NP_HOST_F1 + 5, false);
  settle(a, 1);
  type(a, entry);
  np_audio_silence();
  run(a, 60);
}

static void check_appointment_beeps(np_app *a) {
  /* Owner's Manual pp. 16 and 101. A type 1 appointment is a short chirp.
     Type 6 uses a separate siren routine and still sounds with BEEP OFF. */
  type(a, "\x1b" "BEEP ON\n");
  schedule_appointment(a, 0, "\t\t\t\t\t\t1\n");
  CHECK(shows(a, "#1N"), "type 1 appointment was not stored");
  check_tone("appointment 1", 1490, .09375);
  type(a, "\x1b");
  np_key(a, NP_HOST_F1 + 3, true);
  np_key(a, NP_HOST_F1 + 3, false);
  settle(a, 1);
  type(a, "BEEP OFF\n");
  schedule_appointment(a, 2, "\t\t\t\t\t\t6\n");
  CHECK(shows(a, "#6N"), "type 6 appointment was not stored");
  speaker_pcm pcm = read_speaker(6 * SPEAKER_RATE);
  double seconds = (double)pcm.audible / SPEAKER_RATE;
  printf("speaker appointment 6: %u sweeps, %u edges, %.4f s\n",
         pcm.sweeps + 1, pcm.edges, seconds);
  CHECK(pcm.sweeps == 7 && pcm.edges == 2047 && fabs(seconds - 5.639) < .002,
        "appointment siren waveform");
}

static kml_button_t *button(np_app *a, int code) {
  for (int i = 0; i < KML_MAX_BUTTON; i++)
    if (a->kml->button[i] && a->kml->button[i]->user_keycode == code)
      return a->kml->button[i];
  return NULL;
}
static void click(np_app *a, int code) {
  kml_button_t *b = button(a, code);
  CHECK(b, "no face key %d", code);
  if (!b) return;
  int x = b->offset.x + b->size.width / 2, y = b->offset.y + b->size.height / 2;
  np_pointer(a, x, y, true);
  run(a, 0.05);
  np_pointer(a, x, y, false);
  settle(a, 5);
}
/* dark LCD pixels in the display rectangle */
static int ink(np_app *a) {
  np_render(a);
  kml_t *k = a->kml;
  int n = 0;
  for (int y = k->display_offset.y; y < k->display_offset.y + k->display_size.height; y++)
    for (int x = k->display_offset.x; x < k->display_offset.x + k->display_size.width; x++) {
      uint32_t c = a->pixels[y * a->width + x];
      if (((c >> 16) & 255) + ((c >> 8) & 255) + (c & 255) < 120) n++;
    }
  return n;
}

/* The LCD shows the HP-75's own characters (src/hp75/hp75_lcd_font.c):
   BASIC puts codes[0..31] on the display; every dot of every cell must be
   the table's, with the underline row for codes 128-255. */
static void check_chars(np_app *a, const char *line, const int codes[32], const char *what) {
  type(a, "\x1b");
  type(a, line);
  uint8_t dots[32][HP75_LCD_ROWS];
  CHECK(np_hp75_lcd_dots(a, dots), "no LCD dots");
  int bad = 0;
  for (int cell = 0; cell < 32; cell++) {
    int c = codes[cell];
    /* the system ROM writes CHR$(126) and CHR$(127) as 8 and 10: the
       controller's 126 and 127 are its cursors */
    if ((c & 0x7f) == 126 || (c & 0x7f) == 127)
      c = (c & 0x80) | ((c & 0x7f) == 126 ? 8 : 10);
    for (int row = 0; row < HP75_LCD_ROWS; row++) {
      uint8_t want = hp75_lcd_font[c & 0x7f][row] | (row == HP75_LCD_UNDERLINE_ROW && (c & 0x80) ? 0x1f : 0);
      if (dots[cell][row] != want) {
        if (bad++ < 4)
          fprintf(stderr, "  %s: cell %d (code %d) row %d shows %02x, the table has %02x\n",
                  what, cell, c, row, dots[cell][row], want);
      }
    }
  }
  printf("characters %s: %d dot rows differ\n", what, bad);
  CHECK(bad == 0, "LCD characters %s", what);
}
static void check_charset(np_app *a) {
  int codes[32];
  for (int base = 128; base < 192; base += 32) {
    char line[120];
    snprintf(line, sizeof line, "A$=\"\" @ FOR I=%d TO %d @ A$=A$&CHR$(I) @ NEXT I @ DISP A$\n",
             base, base + 31);
    for (int i = 0; i < 32; i++) codes[i] = base + i;
    char what[32];
    snprintf(what, sizeof what, "%d-%d", base, base + 31);
    check_chars(a, line, codes, what);
  }
  for (int base = 32; base < 128; base += 32) {
    char line[120], what[32];
    snprintf(line, sizeof line, "A$=\"\" @ FOR I=%d TO %d @ A$=A$&CHR$(I) @ NEXT I @ DISP A$\n",
             base, base + 31);
    for (int i = 0; i < 32; i++) codes[i] = base + i;
    snprintf(what, sizeof what, "%d-%d", base, base + 31);
    check_chars(a, line, codes, what);
  }
  /* the plain codes below 32 that are characters, not controls */
  static const int specials[] = {0, 1, 2, 3, 4, 5, 6, 9, 11, 12, 14, 15, 16, 17, 18, 19, 20,
                                 21, 22, 23, 24, 25, 26, 28, 29, 30, 31};
  int n = (int)(sizeof specials / sizeof specials[0]);
  for (int i = 0; i < 32; i++) codes[i] = i < n ? specials[i] : ' ';
  /* READ needs a program: line 20 ends the one the test runs, 30 holds the
     codes and 40 shows them (RUN 40) */
  char data[200] = "30 DATA ";
  for (int i = 0; i < n; i++) {
    char num[8];
    snprintf(num, sizeof num, i ? ",%d" : "%d", specials[i]);
    strcat(data, num);
  }
  strcat(data, "\n");
  type(a, "\x1b");
  type(a, "20 END\n");
  type(a, data);
  type(a, "40 A$=\"\" @ FOR I=1 TO 27 @ READ C @ A$=A$&CHR$(C) @ NEXT I @ DISP A$\n");
  check_chars(a, "RUN 40\n", codes, "0-31");
}

/* The cursor flashes in place of the character under it: the controller's
   127 (the replace cursor) and, after I/R, 126 (the insert cursor). */
static void check_cursor(np_app *a) {
  uint8_t dots[HP75_LCD_ROWS];
  type(a, "\x1b");
  type(a, "DISP 1");
  int cell = np_hp75_lcd_cursor(a, dots);
  CHECK(cell == 7, "the cursor is in cell %d after DISP 1", cell);
  CHECK(!memcmp(dots, hp75_lcd_font[127], HP75_LCD_ROWS), "the replace cursor is not glyph 127");
  capricorn_type(a->sim, 0x88); /* I/R */
  settle(a, 5);
  cell = np_hp75_lcd_cursor(a, dots);
  CHECK(cell == 7 && !memcmp(dots, hp75_lcd_font[126], HP75_LCD_ROWS), "the insert cursor is not glyph 126");
  capricorn_type(a->sim, 0x88);
  settle(a, 5);
  printf("cursors: replace and insert are glyphs 127 and 126\n");
  type(a, "\x1b");
}

/* a command, then its result has time to show */
static void command(np_app *a, const char *text) {
  type(a, "\x1b");
  type(a, text);
  run(a, 1);
}
static pid_t hold_file(const char *path, int ready, int done) {
  pid_t child = fork();
  if (child == 0) {
    np_claim *held = np_claim_file(path);
    char c = held ? 'y' : 'n';
    if (write(ready, &c, 1) != 1) _exit(2);
    if (read(done, &c, 1) < 0) _exit(2);
    _exit(0);
  }
  return child;
}
/* The HP-IL devices (doc/native/hp75.md) from BASIC: ASSIGN IO names
   them; HDRIVE1 takes INITIALIZE and a program copied out and back, and
   HDRIVE2, a new cassette image, a copy from HDRIVE1, but nothing once it
   is write protected; the printer prints on the paper; DOSLINK writes the
   output file and reads the input file, again after Clear pointer; the
   saved state keeps their addresses. */
static void check_hpil_devices(np_app *a) {
  char dir[] = "/tmp/np-hp75-hpil-XXXXXX";
  CHECK(mkdtemp(dir) != NULL, "mkdtemp");
  np_hp75_hpil h = {.devices = NP_HP75_DISC | NP_HP75_PRINTER | NP_HP75_DOSLINK | NP_HP75_DISC2};
  snprintf(h.disc[0], sizeof h.disc[0], "%s/HDRIVE1.DAT", dir);
  snprintf(h.disc[1], sizeof h.disc[1], "%s/CASSETTE.DAT", dir);
  snprintf(h.dos_in, sizeof h.dos_in, "%s/in.txt", dir);
  snprintf(h.dos_out, sizeof h.dos_out, "%s/out.txt", dir);
  /* An open error and a buffered write error must be visible to SST. */
  const char *bad[] = {dir,
#ifdef __linux__
                       "/dev/full",
#endif
  };
  for (unsigned i = 0; i < sizeof bad / sizeof bad[0]; i++) {
    hp75_ilper *d = &capricorn_reg(a->sim)->doslink;
    hp75_ilper_set_out_file(d, bad[i]);
    const int frames[] = {0x49a, 0x43d, 'X', '\r', '\n', 0x43f, 0x45d};
    for (unsigned j = 0; j < sizeof frames / sizeof frames[0]; j++) hp75_ilper_frame(d, frames[j]);
    CHECK(np_hp75_doslink_error(a) && !np_hp75_doslink_error(a), "expected one output warning for %s", bad[i]);
    CHECK(hp75_ilper_frame(d, 0x561) == 29, "DOSLINK returned success for %s", bad[i]);
    hp75_ilper_clear(d);
    CHECK(!d->status && !np_hp75_doslink_error(a), "DOSLINK error after Clear");
  }
  char err[200], about[200];
  CHECK(np_hp75_new_image(h.disc[1], 0, err, sizeof err), "new cassette image: %s", err);
  CHECK(np_hp75_check_image(h.disc[1], about, sizeof about) && strstr(about, "128 KB"),
        "the new cassette image [%s]", about);
  CHECK(!np_hp75_check_image(dir, about, sizeof about), "a read error is not a blank medium");
  {   /* A short final sector still holds the start of the file. */
    uint8_t sector[256], back[256];
    memset(sector, 0xff, sizeof sector);
    for (unsigned i = 0; i < 246; i++) sector[i] = (uint8_t)i;
    FILE *last = fopen(h.dos_out, "wb");
    CHECK(last && fseek(last, 20 * 256, SEEK_SET) == 0 && fwrite(sector, 1, 246, last) == 246, "short sector");
    if (last) fclose(last);
    hp75_ilper drive;
    hp75_ilper_drive_init(&drive, "HDRIVE1", 125, 8, 64);
    hp75_ilper_set_hdisc(&drive, h.dos_out, true, false);
    const int read20[] = {0x49a, 0x422, 0x4a4, 0, 20, 0x43f, 0x442, 0x4c2};
    for (unsigned j = 0; j < sizeof read20 / sizeof read20[0]; j++) hp75_ilper_frame(&drive, read20[j]);
    int frame = 0x560;
    for (unsigned i = 0; i < sizeof back; i++) back[i] = (uint8_t)(frame = hp75_ilper_frame(&drive, frame));
    CHECK(!drive.status && !memcmp(back, sector, sizeof back), "the last sector was not padded from byte 246");
    hp75_ilper_set_hdisc(&drive, dir, true, false);
    for (unsigned j = 0; j < sizeof read20 / sizeof read20[0]; j++) hp75_ilper_frame(&drive, read20[j]);
    CHECK(drive.status, "the drive hid a read error");
    remove(h.dos_out);
  }
  CHECK(np_hp75_check_image(h.disc[0], about, sizeof about) && strstr(about, "blank medium"),
        "a missing image is blank until INITIALIZE");
  FILE *f = fopen(h.dos_in, "wb");
  if (f) { fputs("FROM HOST\r\n", f); fclose(f); }
  CHECK(!np_hp75_check_image(h.dos_in, about, sizeof about), "a text file is no image");
  np_hp75_set_hpil(a, &h);
  const char *disc = h.disc[0], *out = h.dos_out;
  /* New at the same path must update the last sector reported by DDT 7. */
  for (int medium = 2; medium >= 0; medium -= 2) {
    CHECK(np_hp75_new_image(h.disc[1], medium, err, sizeof err), "replace image: %s", err);
    np_hp75_set_hpil(a, &h);
    hp75_ilper *drive = &capricorn_reg(a->sim)->disc[1];
    hp75_ilper_frame(drive, 0x490);
    hp75_ilper_frame(drive, 0x49a);
    hp75_ilper_frame(drive, 0x442);
    hp75_ilper_frame(drive, 0x4c7);
    int hi = hp75_ilper_frame(drive, 0x560);
    int last = hi * 256 + hp75_ilper_frame(drive, hi);
    CHECK(last == (medium ? 2559 : 511), "medium %d, last sector %d", medium, last);
    hp75_ilper_frame(drive, 0x490);
  }
  /* the I/O ROM, for ENTER (plugging it turns the HP-75 off and on, so
     before ASSIGN IO) */
  char why[200];
  CHECK(np_hp75_port_change(a, 1, "IOROM.BIN", why, sizeof why), "I/O ROM in port 1: %s", why);
  settle(a, 3);
  /* the loop: the Large Screen's video first, when the face has one */
  bool video = capricorn_video(a->sim) != NULL;
  const char *names[5] = {"TV", "D1", "D2", "PR", "DL"};
  type(a, "\x1b");
  type(a, "ASSIGN IO\n");
  for (int i = video ? 0 : 1; i < 5; i++) {
    settle(a, 3);
    printf("ASSIGN IO [%s]\n", lcd(a));
    CHECK(shows(a, "Device #"), "ASSIGN IO asks for device %d", i + 1);
    char answer[8];
    snprintf(answer, sizeof answer, "%s\n", names[i]);
    type(a, answer);
  }
  settle(a, 3);
  if (video) command(a, "DISPLAY IS ':TV'\n");
  command(a, "INITIALIZE ':D1'\n");
  f = fopen(disc, "rb");
  uint8_t head[2] = {0, 0};
  long size = 0;
  if (f) {
    CHECK(fread(head, 1, 2, f) == 2, "read %s", disc);
    fseek(f, 0, SEEK_END);
    size = ftell(f);
    fclose(f);
  }
  printf("INITIALIZE: %s, %ld bytes, %02x%02x\n", disc, size, head[0], head[1]);
  CHECK(size >= 32768 && head[0] == 0x80 && head[1] == 0, "INITIALIZE made no LIF volume");
  /* the workfile holds the character test's program (10 DISP 1+1 ...) */
  command(a, "NAME 'PROGA'\n");
  uint64_t before_copy = np_hp75_disc_stamp(a, 0);
  type(a, "\x1b" "COPY 'PROGA' TO 'PROGA:D1'");
  np_key(a, 13, true);
  np_key(a, 13, false);
  const hp75_ilper *writing = &capricorn_reg(a->sim)->disc[0];
  for (int i = 0; i < 5000 && !writing->may_have_written; i++) run(a, .001);
  CHECK(writing->may_have_written && !np_hp75_disc_stamp(a, 0), "the directory must wait for COPY");
  settle(a, 5);
  run(a, 1);
  uint64_t after_copy = np_hp75_disc_stamp(a, 0);
  CHECK(before_copy && after_copy && before_copy != after_copy, "no notice after COPY");
  run(a, .5);
  CHECK(np_hp75_disc_stamp(a, 0) == after_copy, "an idle drive changed");
  command(a, "EDIT 'X'\n");
  command(a, "PURGE 'PROGA'\n");
  command(a, "COPY 'PROGA:D1' TO 'PROGB'\n");
  command(a, "RUN 'PROGB'\n");
  printf("RUN 'PROGB' [%s]\n", lcd(a));
  CHECK(shows(a, " 2"), "the program copied from the disc does not run");
  /* HDRIVE2: a copy from HDRIVE1 to the cassette, and back */
  command(a, "COPY 'PROGA:D1' TO 'PROGC:D2'\n");
  command(a, "PURGE 'PROGB'\n");
  command(a, "COPY 'PROGC:D2' TO 'PROGB'\n");
  command(a, "RUN 'PROGB'\n");
  printf("RUN, from the cassette [%s]\n", lcd(a));
  CHECK(shows(a, " 2"), "the program copied through HDRIVE2 does not run");
  CHECK(np_hp75_check_image(h.disc[1], about, sizeof about) && strstr(about, "1 file"),
        "the cassette [%s]", about);
  /* write protected: the HP-75 says so, and the image stays as it is */
  h.read_only[1] = true;
  np_hp75_set_hpil(a, &h);
  command(a, "COPY 'PROGB' TO 'PROGD:D2'\n");
  printf("COPY to a write protected drive [%s]\n", lcd(a));
  CHECK(np_hp75_check_image(h.disc[1], about, sizeof about) && strstr(about, "1 file"),
        "a write protected drive took a file [%s]", about);
  h.read_only[1] = false;
  np_hp75_set_hpil(a, &h);
  /* the printer, on the paper, decoded as text */
  unsigned lines = a->paper_lines;
  command(a, "PRINTER IS ':PR'\n");
  command(a, "PRINT \"HELLO PAPER\"\n");
  char *text = np_paper_text(a, "\n", NULL);
  printf("paper %u lines: [%s]\n", a->paper_lines, text ? text : "");
  CHECK(a->paper_lines > lines && text && strstr(text, "HELLO PAPER"), "PRINT is not on the paper");
  free(text);
  command(a, "PLIST 'PROGB'\n");
  run(a, 2);
  text = np_paper_text(a, "\n", NULL);
  CHECK(text && strstr(text, "DISP 1+1"), "PLIST is not on the paper");
  free(text);
  CHECK(np_capabilities(a) & NP_CAP_PRINTER, "no paper offered");
  /* DOSLINK: what PRINT sends goes to the output file. The HP-75's COPY
     takes only mass storage (it asks DOSLINK's accessory ID, 78, and stops),
     so the input file comes in with the I/O ROM's ENTER; again from its
     start after Clear pointer. */
  command(a, "PRINTER IS ':DL'\n");
  command(a, "PRINT \"TO HOST\"\n");
  char got[32] = {0};
  f = fopen(out, "rb");
  if (f) { size_t n = fread(got, 1, sizeof got - 1, f); got[n] = 0; fclose(f); }
  printf("output file [%s]\n", got);
  CHECK(!strcmp(got, "TO HOST\r\n"), "DOSLINK did not write the output file");
  CHECK(!np_hp75_doslink_error(a), "warning after successful PRINT");
  char state[] = "/tmp/np-hp75-hpil-state-XXXXXX";
  int fd = mkstemp(state);
  if (fd >= 0) close(fd);
  CHECK(np_state_save(a, state), "save DOSLINK output");
  for (int pass = 0; pass < 2; pass++) {
    CHECK(np_state_restore(a, state), "restore DOSLINK");
    settle(a, 1);
    command(a, "PRINT \"MORE\"\n");
    CHECK(np_hp75_doslink_error(a) == (pass != 0), "expected a warning only with a newer output file");
    f = fopen(out, "rb");
    CHECK(f && fread(got, 1, sizeof got, f) == 15 && !memcmp(got, "TO HOST\r\nMORE\r\n", 15),
          "lost or repeated DOSLINK output on pass %d", pass);
    if (f) fclose(f);
  }
  np_hp75_doslink_clear(a);
  command(a, "PRINTER IS ':PR'\n");
  for (int pass = 0; pass < 2; pass++) {
    command(a, "ENTER ':DL' ; A$\n");
    command(a, "DISP A$\n");
    printf("ENTER from DOSLINK, pass %d [%s]\n", pass, lcd(a));
    CHECK(shows(a, "FROM HOST"), "DOSLINK did not read the input file (pass %d)", pass);
    np_hp75_doslink_clear(a);
  }
  /* a saved state keeps the addresses: the printer prints after a restore */
  command(a, "PRINTER IS ':PR'\n");
  /* Save in the middle of a line, before its first carriage return. */
  hp75_ildev *printer = &capricorn_reg(a->sim)->printer;
  for (const char *c = "PART "; *c; c++) printer->print(printer->print_ref, *c);
  CHECK(np_state_save(a, state), "state save");
  CHECK(np_state_restore(a, state), "state restore");
  settle(a, 1);
  lines = a->paper_lines;
  command(a, "PRINT \"RESTORED\"\n");
  CHECK(a->paper_lines > lines, "the printer is gone after a restore");
  text = np_paper_text(a, "\n", NULL);
  CHECK(text && strstr(text, "PART RESTORED"), "partial printer line lost after restore: %s", text ? text : "");
  free(text);
  command(a, "PRINTER IS *\n");
  CHECK(np_hp75_port_change(a, 1, NULL, why, sizeof why), "port 1 empty: %s", why);
  settle(a, 3);
  np_hp75_hpil none = {0};
  /* Another process (a second window) holds the disc image's claim: this
     HP-75 gets no HDRIVE1 but keeps HDRIVE2 and DOSLINK, and gets the drive back once the
     claim is free (file_claim.h). */
  CHECK(!np_hp75_hpil_refused(a), "a device refused with no other window");
  int ready[2], done[2];
  CHECK(pipe(ready) == 0 && pipe(done) == 0, "pipe");
  pid_t child = fork();
  if (child == 0) {
    /* The child is the other window: it forgets the claim it inherited (the
       parent's lock stays) and asks for its own. No simulator calls here. */
    np_claim_release(a->hp75_disc_claim[0]);
    np_claim *held = np_claim_file(disc);
    char c = held ? 'y' : 'n';
    if (write(ready[1], &c, 1) != 1) _exit(2);
    if (read(done[0], &c, 1) < 0) _exit(2);
    _exit(0);
  }
  char c = 0;
  CHECK(read(ready[0], &c, 1) == 1, "the other window did not start");
  CHECK(c == 'n', "the other window took the claim this HP-75 holds");
  np_hp75_set_hpil(a, &none);  /* releases this HP-75's claims */
  CHECK(write(done[1], "x", 1) == 1, "pipe");
  waitpid(child, NULL, 0);
  child = hold_file(disc, ready[1], done[0]);
  CHECK(read(ready[0], &c, 1) == 1 && c == 'y', "the other window could not claim a free disc image");
  CHECK(!np_hp75_new_image(disc, 0, err, sizeof err) && strstr(err, "in use"),
        "New image must respect the other window's claim: %s", err);
  CHECK(np_hp75_check_image(disc, about, sizeof about) && strstr(about, "1 file"),
        "New image replaced the other window's program [%s]", about);
  np_hp75_set_hpil(a, &h);
  printf("disc claimed elsewhere: refused %u\n", np_hp75_hpil_refused(a));
  CHECK(np_hp75_hpil_refused(a) == NP_HP75_DISC, "the drive was not refused (or DOSLINK was)");
  CHECK(write(done[1], "x", 1) == 1, "pipe");
  waitpid(child, NULL, 0);
  np_hp75_set_hpil(a, &h);
  CHECK(!np_hp75_hpil_refused(a), "the drive did not come back when the claim was free");
  /* A refused output stays protected when a drive change retries the claim. */
  hp75_ilper *dl = &capricorn_reg(a->sim)->doslink;
  hp75_ilper_frame(dl, 0x49a);
  hp75_ilper_frame(dl, 0x43d);
  hp75_ilper_frame(dl, 'A');
  hp75_ilper_frame(dl, 'B');
  CHECK(np_state_save(a, state), "save DOSLINK after AB");
  hp75_ilper_frame(dl, 'C');
  np_hp75_set_hpil(a, &none);
  child = hold_file(out, ready[1], done[0]);
  CHECK(read(ready[0], &c, 1) == 1 && c == 'y', "the other window could not claim the output");
  np_hp75_set_hpil(a, &h);
  CHECK(np_state_restore(a, state) && np_hp75_hpil_refused(a) == NP_HP75_DOSLINK, "restore with DOSLINK refused");
  remove(state);
  CHECK(write(done[1], "x", 1) == 1, "pipe");
  waitpid(child, NULL, 0);
  np_hp75_hpil retry = h;
  retry.read_only[0] = !retry.read_only[0];
  np_hp75_set_hpil(a, &retry);
  CHECK(!np_hp75_hpil_refused(a), "DOSLINK still refused");
  dl = &capricorn_reg(a->sim)->doslink;
  hp75_ilper_frame(dl, 'D');
  f = fopen(out, "rb");
  size_t bytes = f ? fread(got, 1, sizeof got, f) : 0;
  if (f) fclose(f);
  printf("DOSLINK after refusal: %.*s and status %u\n", (int)bytes, got, dl->status);
  CHECK(bytes == 3 && !memcmp(got, "ABC", 3) && dl->status == 29 && np_hp75_doslink_error(a),
        "expected ABC and status 29 after refusal, got %.*s and %u", (int)bytes, got, dl->status);
  np_hp75_doslink_clear(a);
  np_hp75_set_hpil(a, &h);
  close(ready[0]); close(ready[1]); close(done[0]); close(done[1]);
  /* The devices left the loop during the claim check. Give them their
     addresses again and confirm PRINT reaches the output before the collision. */
  command(a, video ? "ASSIGN IO ':TV,:D1,:D2,:PR,:DL'\n" : "ASSIGN IO ':D1,:D2,:PR,:DL'\n");
  command(a, "PRINTER IS ':DL'\n");
  command(a, "PRINT \"CONTROL\"\n");
  f = fopen(out, "rb");
  CHECK(f && fread(got, 1, 9, f) == 9 && !memcmp(got, "CONTROL\r\n", 9), "DOSLINK did not resume after ASSIGN IO");
  if (f) fclose(f);
  /* Restored settings from a time when DOSLINK could be assigned first.
     A second name for the protected image must be refused too. */
  f = fopen(disc, "rb");
  CHECK(f && !fseek(f, 0, SEEK_END) && (size = ftell(f)) > 0 && !fseek(f, 0, SEEK_SET), "disc before DOSLINK");
  uint8_t *before = size > 0 ? malloc((size_t)size) : NULL;
  CHECK(f && before && fread(before, 1, (size_t)size, f) == (size_t)size, "read disc before DOSLINK");
  if (f) fclose(f);
  np_hp75_hpil conflict = h;
  conflict.read_only[0] = true;
  snprintf(conflict.dos_out, sizeof conflict.dos_out, "%s/alias.dat", dir);
  CHECK(!link(disc, conflict.dos_out), "cannot make a second name for the cassette");
  np_hp75_set_hpil(a, &conflict);
  CHECK(np_hp75_hpil_refused(a) == NP_HP75_DOSLINK, "DOSLINK can overwrite a write-protected disc");
  command(a, "PRINTER IS ':DL'\n");
  command(a, "PRINT \"X\"\n");
  f = fopen(disc, "rb");
  uint8_t *after = size > 0 ? malloc((size_t)size) : NULL;
  CHECK(f && before && after && fread(after, 1, (size_t)size, f) == (size_t)size &&
        fgetc(f) == EOF && !memcmp(before, after, (size_t)size), "DOSLINK changed the protected drive");
  if (f) fclose(f);
  free(before);
  free(after);
  remove(conflict.dos_out);
  np_hp75_set_hpil(a, &none);
  remove(h.disc[0]);
  remove(h.disc[1]);
  remove(h.dos_in);
  remove(h.dos_out);
  rmdir(dir);
}

/* Load Program: the I/O Utilities LEX from a LIF image made
   of the Program Library's file, the file itself again (replacing it), and a
   BASIC text; SENDIO parses after, and the user's ASSIGN IO and PRINTER IS
   (DOSLINK) work as before. The test's own mkdtemp folder is emptied after. */
/* The user's ASSIGN IO as the HP-75 keeps it: devfile's lines (NOMAS vol. 2; 503b's probe2),
   each "code flags address", read straight from memory, independently of the loader's reader. */
static void devfile_lines(np_app *a, char *out, size_t size) {
  hp75_t *m = capricorn_machine(a->sim);
  size_t n = 0;
  out[0] = 0;
  for (unsigned e = 0x854A; e < 0xFFEE && (hp75_peek(m, e) | hp75_peek(m, e + 1)); e += 18) {
    char name[9];
    for (int k = 0; k < 8; k++) name[k] = (char)hp75_peek(m, (uint16_t)(e + 10 + k));
    name[8] = 0;
    if (strcmp(name, "devfile ")) continue;
    unsigned p = (hp75_peek(m, e) | hp75_peek(m, e + 1) << 8) + 10;   /* past the PCB */
    for (int line = 0; line < 40 && !(hp75_peek(m, p) == 0x99 && hp75_peek(m, p + 1) == 0xA9); line++) {
      unsigned len = hp75_peek(m, (uint16_t)(p + 2));
      n += (size_t)snprintf(out + n, size - n, "%c%c %02X %u;", hp75_peek(m, (uint16_t)(p + 3)),
                            hp75_peek(m, (uint16_t)(p + 4)), hp75_peek(m, (uint16_t)(p + 5)),
                            hp75_peek(m, (uint16_t)(p + 6)));
      p += 3 + len;
    }
  }
}
static void check_load_program(np_app *a) {
  char dir[] = "/tmp/np-hp75-load-XXXXXX", lif[64], text[64], why[400];
  CHECK(mkdtemp(dir) != NULL, "mkdtemp");
  np_hp75_hpil h = {.devices = NP_HP75_DISC | NP_HP75_DOSLINK};
  snprintf(h.disc[0], sizeof h.disc[0], "%s/HDRIVE1.DAT", dir);
  snprintf(h.dos_out, sizeof h.dos_out, "%s/out.txt", dir);
  np_hp75_set_hpil(a, &h);
  /* the Large Screen faces have their video interface first on the loop */
  command(a, a->kml->terminal_cols > 0 ? "ASSIGN IO ':TV,:D1,:DL'\n" : "ASSIGN IO ':D1,:DL'\n");
  command(a, "PRINTER IS ':DL'\n");
  if (a->kml->terminal_cols > 0) command(a, "DISPLAY IS ':TV'\n");
  char assigned[256], after[256];
  devfile_lines(a, assigned, sizeof assigned);
  printf("load program: devfile before [%s]\n", assigned);
  CHECK(strstr(assigned, "DL 80 "), "the user's ASSIGN IO and PRINTER IS in devfile [%s]", assigned);
  np_hp75_load_set raw, image, listing;
  CHECK(np_hp75_load_read_file(NP_SOURCE_DIR "/pacs/programs-hp75-lex/HPILCMDS.75", &raw, why, sizeof why) &&
        raw.count == 1 && raw.files[0].kind == 'L' && raw.files[0].bytes == 1252, "HPILCMDS.75: %s", why);
  snprintf(lif, sizeof lif, "%s/LEX.LIF", dir);
  {   /* 129 one-sector files fit the cassette's data area but not its directory. */
    np_hp75_load_file small[129] = {0};
    np_hp75_load_set many = {.files = small};
    uint8_t data[129][44] = {{0}};
    for (int i = 0; i < 129; i++) {
      snprintf(small[i].name, sizeof small[i].name, "E%03d", i);
      small[i].loadable = true;
      small[i].lif_type = np_hp75_lif_of_kind('B');
      small[i].data = data[i];
      small[i].size = sizeof data[i];
      data[i][2] = 26;
      data[i][5] = 'B';
      memset(data[i] + 10, ' ', 8);
      memcpy(data[i] + 10, small[i].name, 4);
    }
    for (many.count = 128; many.count <= 129; many.count++) {
      np_hp75_load_set back = {0};
      CHECK(np_hp75_load_image(&many, NULL, lif, why, sizeof why) &&
            np_hp75_load_read_file(lif, &back, why, sizeof why) && back.count == many.count,
            "loader with %zu small files: %s", many.count, why);
      for (size_t i = 0; i < back.count; i++)
        CHECK(back.files[i].loadable && !strcmp(back.files[i].name, small[i].name), "file %zu of %zu", i, many.count);
      np_hp75_load_free(&back);
    }
  }
  CHECK(np_hp75_load_image(&raw, NULL, lif, why, sizeof why), "%s", why);
  CHECK(np_hp75_load_read_file(lif, &image, why, sizeof why) && image.count == 1 && image.files[0].loadable &&
        !strcmp(image.files[0].name, "HPILCMDS") && !strncmp(image.source, "LIF image", 9), "the LIF image: %s", why);
  CHECK(np_hp75_load(a, &image, NULL, why, sizeof why) == 1 && strstr(why, "HPILCMDS (LEX, 1252 bytes)"), "%s", why);
  /* Web and Android must see the replacement flag or a complete error. */
  char row[256];
  const char *list = np_hp75_load_list(a, &image, row, sizeof row);
  CHECK(list == row && strstr(list, "\nHPILCMDS\tLEX\t1252\t") && strstr(list, "\t1\t1\t\n"),
        "Load Program checklist after loading the LEX: %s", list);
  CHECK(*np_hp75_load_list(a, &image, row, strlen(list)) == '!', "size without the final NUL must fail");
  printf("load program: %s\n", why);
  devfile_lines(a, after, sizeof after);
  CHECK(!strcmp(after, assigned) && !strstr(why, "could not be put back"),
        "the user's ASSIGN IO after a load [%s], before [%s]: %s", after, assigned, why);
  command(a, "10 SENDIO ':DL','',''\n");
  CHECK(!shows(a, "rror") && !shows(a, "RROR"), "SENDIO after the LEX [%s]", lcd(a));
  CHECK(np_hp75_load(a, &raw, NULL, why, sizeof why) == 1 && np_hp75_has_file(a, "HPILCMDS"), "again: %s", why);
  devfile_lines(a, after, sizeof after);
  CHECK(!strcmp(after, assigned) && !strstr(why, "could not be put back"),
        "the user's ASSIGN IO after a load [%s], before [%s]: %s", after, assigned, why);
  snprintf(text, sizeof text, "%s/hello.bas", dir);
  FILE *f = fopen(text, "w");
  if (f) { fputs("title: Hello\r\n10 DISP \"LOADED\"\r\n20 END\r\n", f); fclose(f); }
  CHECK(np_hp75_load_read_file(text, &listing, why, sizeof why) && listing.count == 1 &&
        !strcmp(listing.files[0].name, "HELLO") && listing.files[0].line_count == 2, "hello.bas: %s", why);
  char *exported = listing.count == 1 ? np_hp75_basic_listing(&listing.files[0]) : NULL;
  np_hp75_load_set revised = {0};
  CHECK(exported && !strcmp(exported, "# model: 75c\n# name: HELLO\n"
                          "# title: Hello\n10 DISP \"LOADED\"\n20 END\n") &&
        np_hp75_load_read((const uint8_t *)exported, strlen(exported), "other.txt", &revised, why, sizeof why) &&
        np_hp75_load(a, &revised, NULL, why, sizeof why) == 1, "BASIC listing round trip: %s", why);
  np_hp75_load_free(&revised);
  const char legacy[] = "# Nonpareil program listing 1\n# model: 75c\n# name: HELLO\n"
                        "# title: Hello\n10 DISP \"LOADED\"\n20 END\n";
  CHECK(np_hp75_load_read((const uint8_t *)legacy, sizeof legacy - 1, "other.txt",
                         &revised, why, sizeof why) && revised.count == 1, "old BASIC listing: %s", why);
  char *reexported = revised.count == 1 ? np_hp75_basic_listing(&revised.files[0]) : NULL;
  CHECK(reexported && exported && !strcmp(reexported, exported), "old BASIC comment is omitted");
  np_hp75_load_free(&revised);
  free(reexported);
  free(exported);
  const char named[] = "NAME: OTHER\n10 DISP 123\n";
  CHECK(np_hp75_load_read((const uint8_t *)named, sizeof named - 1, "QUAD.txt",
                         &revised, why, sizeof why) && revised.count == 1 &&
        !strcmp(revised.files[0].name, "OTHER"), "NAME: must override the filename: %s", why);
  np_hp75_load_free(&revised);
  devfile_lines(a, after, sizeof after);
  CHECK(!strcmp(after, assigned) && !strstr(why, "could not be put back"),
        "the user's ASSIGN IO after a load [%s], before [%s]: %s", after, assigned, why);
  command(a, "RUN 'HELLO'\n");
  CHECK(shows(a, "LOADED"), "RUN 'HELLO' [%s]", lcd(a));
  CHECK(!(np_capabilities(a) & NP_CAP_PROGRAM_MEMORY), "HP-75 uses its file loader");
  /* A rejected replacement must survive the next automatic save and reopen,
     whether the reader rejects a long line or the ROM rejects a later one. */
  char too_long[160], saved[64], reopened[64];
  snprintf(too_long, sizeof too_long, "10 REM %0120d\n", 1);
  const char *bad[] = {too_long, "10 DISP 7\n20 DISP (\n"};
  snprintf(saved, sizeof saved, "%s/before.nst", dir);
  snprintf(reopened, sizeof reopened, "%s/after.nst", dir);
  command(a, "EDIT 'X'\n");
  CHECK(np_state_save(a, saved), "save HELLO before replacement");
  for (int i = 0; i < 2; i++) {
    if (i) CHECK(np_state_restore(a, saved), "restore original HELLO");
    CHECK(np_hp75_load_read((const uint8_t *)bad[i], strlen(bad[i]), "HELLO.bas",
                            &revised, why, sizeof why), "read replacement: %s", why);
    CHECK(np_hp75_load(a, &revised, NULL, why, sizeof why) < 0, "bad listing accepted: %s", why);
    np_hp75_load_free(&revised);
    CHECK(np_state_save(a, reopened) && np_state_restore(a, reopened), "reopen after rejected listing");
    command(a, "RUN 'HELLO'\n");
    CHECK(shows(a, "LOADED"), "HELLO lost after rejection %d (%s): [%s]", i, why, lcd(a));
  }
  remove(saved);
  remove(reopened);
  const char replacement[] = "# model: 75c\n# name: HELLO\n10 DISP \"UPDATED\"\n20 END\n";
  CHECK(np_hp75_load_read((const uint8_t *)replacement, sizeof replacement - 1, "other.txt",
                         &revised, why, sizeof why) &&
        np_hp75_load(a, &revised, NULL, why, sizeof why) == 1 &&
        np_hp75_has_file(a, "HPILCMDS"), "replace HELLO while keeping the installed LEX: %s", why);
  np_hp75_load_free(&revised);
  command(a, "RUN 'HELLO'\n");
  CHECK(shows(a, "UPDATED"), "RUN replaced 'HELLO' [%s]", lcd(a));
  command(a, "PRINT \"AFTER\"\n");
  run(a, 2);
  size_t n = 0;
  char *out = NULL;
  if ((f = fopen(h.dos_out, "rb"))) {
    out = calloc(1, 4096);
    n = out ? fread(out, 1, 4095, f) : 0;
    fclose(f);
  }
  CHECK(n && strstr(out, "AFTER"), "PRINTER IS ':DL' after the loads");
  free(out);
  command(a, "PRINTER IS *\n");
  command(a, "ASSIGN IO *\n");
  np_hp75_load_free(&raw);
  np_hp75_load_free(&image);
  np_hp75_load_free(&listing);
  np_hp75_hpil none = {0};
  np_hp75_set_hpil(a, &none);
  const char *made[] = {lif, text, h.disc[0], h.dos_out};
  for (size_t k = 0; k < sizeof made / sizeof made[0]; k++)
    remove(made[k]);
  rmdir(dir);
}

/* The Expansion Pod (HP 82718A) in port 3, from BASIC: its ROM's
   electronic disc ":XMEM" takes INITIALIZE, MAX XMEM and XMEM, and a
   program copied out and back (COPY); the state keeps the disc, its
   MEMIC's registers and the Pod; taken away, port 3 is free again. */
static long number(np_app *a, const char *expr) {
  char line[80];
  snprintf(line, sizeof line, "DISP %s\n", expr);
  type(a, "\x1b");
  type(a, line);
  return strtol(lcd(a), NULL, 10);
}
static void check_pod(np_app *a) {
  char why[300] = "", label[96];
  CHECK(np_hp75_pod_available(a), "no EXPPOD.BIN in roms/hp75");
  if (!np_hp75_pod_available(a)) return;
  CHECK(np_hp75_pod(a) == 0, "a Pod at the start");
  type(a, "\x1b");
  type(a, "DISP XMEM\n");
  printf("XMEM without a Pod [%s]\n", lcd(a));
  CHECK(!shows(a, "32"), "XMEM without the Pod's ROM");
  /* the Pod needs port 3 */
  if (np_hp75_module_available(a, 0)) {
    CHECK(np_hp75_port_change(a, 3, "MATH.BIN", why, sizeof why), "Math ROM in port 3: %s", why);
    CHECK(!np_hp75_pod_change(a, 32, why, sizeof why), "the Pod went in over the module in port 3");
    printf("the Pod over a module: %s\n", why);
    CHECK(np_hp75_port_change(a, 3, NULL, why, sizeof why), "port 3 empty: %s", why);
  }
  CHECK(np_hp75_pod_change(a, 32, why, sizeof why), "Pod in: %s", why);
  CHECK(np_hp75_pod(a) == 32, "the Pod is not in");
  np_hp75_port_label(a, 3, label, sizeof label);
  CHECK(!strcmp(label, "Expansion Pod"), "port 3 with the Pod: %s", label);
  CHECK(!np_hp75_port_change(a, 3, "MATH.BIN", why, sizeof why), "a module went in over the Pod");
  settle(a, 2);
  type(a, "\x1b");
  type(a, "INITIALIZE \":XMEM\"\n");
  run(a, 3);
  printf("INITIALIZE \":XMEM\" [%s]\n", lcd(a));
  long max = number(a, "MAX XMEM");
  printf("MAX XMEM [%s]\n", lcd(a));
  CHECK(max > 30000 && max <= 32768, "MAX XMEM %ld with 32 KB", max);
  long free0 = number(a, "XMEM");
  printf("XMEM [%s]\n", lcd(a));
  CHECK(free0 > 30000 && free0 <= max, "XMEM %ld after INITIALIZE", free0);
  /* a program out to the disc and back */
  command(a, "EDIT 'PODT'\n");
  printf("EDIT 'PODT' [%s]\n", lcd(a));
  command(a, "10 DISP 6*7\n");
  command(a, "COPY 'PODT' TO 'PODT:XMEM'\n");
  printf("COPY to :XMEM [%s]\n", lcd(a));
  long free1 = number(a, "XMEM");
  CHECK(free1 < free0, "XMEM %ld after the copy, %ld before", free1, free0);
  command(a, "EDIT 'X'\n");
  command(a, "PURGE 'PODT'\n");
  command(a, "COPY 'PODT:XMEM' TO 'PODT'\n");
  printf("COPY from :XMEM [%s]\n", lcd(a));
  command(a, "RUN 'PODT'\n");
  printf("RUN, copied back [%s]\n", lcd(a));
  CHECK(shows(a, "42"), "the program copied back from :XMEM");
  command(a, "PURGE 'PODT'\n");
  /* the state keeps the Pod and its disc */
  char state[] = "/tmp/np-hp75-pod-XXXXXX";
  int fd = mkstemp(state);
  if (fd >= 0) close(fd);
  CHECK(np_state_save(a, state), "state save");
  CHECK(np_hp75_pod_change(a, 0, why, sizeof why), "Pod away: %s", why);
  np_hp75_port_label(a, 3, label, sizeof label);
  CHECK(!strcmp(label, "Empty"), "port 3 without the Pod: %s", label);
  CHECK(np_state_restore(a, state), "state restore");
  remove(state);
  CHECK(np_hp75_pod(a) == 32, "the state did not keep the Pod");
  settle(a, 1);
  CHECK(number(a, "XMEM") == free1, "XMEM after restoring: [%s]", lcd(a));
  command(a, "COPY 'PODT:XMEM' TO 'PODT'\n");
  command(a, "RUN 'PODT'\n");
  printf("RUN, from the restored disc [%s]\n", lcd(a));
  CHECK(shows(a, "42"), "the program from the restored :XMEM");
  command(a, "PURGE 'PODT'\n");
  /* a directory on the disc, and its catalog */
  command(a, "CREATE DIR 'SUB:XMEM'\n");
  command(a, "CAT ':XMEM'\n");
  printf("CAT ':XMEM' [%s]\n", lcd(a));
  CHECK(shows(a, "PODT"), "CAT ':XMEM' does not list PODT");
  /* the modem is not emulated (nor in Emu75): what MODEM ON does, for the
     record; ATTN stops it */
  command(a, "MODEM ON\n");
  run(a, 2);
  printf("MODEM ON [%s]\n", lcd(a));
  type(a, "\x1b");
  settle(a, 2);
  /* 64 KB */
  CHECK(np_hp75_pod_change(a, 0, why, sizeof why), "Pod away: %s", why);
  CHECK(np_hp75_pod_change(a, 64, why, sizeof why), "64 KB Pod in: %s", why);
  settle(a, 2);
  type(a, "\x1b");
  type(a, "INITIALIZE \":XMEM\"\n");
  run(a, 3);
  max = number(a, "MAX XMEM");
  printf("MAX XMEM, 64 KB [%s]\n", lcd(a));
  CHECK(max > 60000 && max <= 65536, "MAX XMEM %ld with 64 KB", max);
  CHECK(np_hp75_pod_change(a, 0, why, sizeof why), "Pod away: %s", why);
  type(a, "\x1b");
}

/* The cell is an apparent 5 x 9 matrix (Service Manual, paragraph 2-25): the
   underline is a row below the descenders, so an underlined character has an
   empty row between it and the line (Figure 4-2). Only the descenders light
   row 7, and only "_" (95) lights row 8 itself. */
static void check_rows(void) {
  static const char descenders[] = {12, ',', ';', 'g', 'j', 'p', 'q', 'y', 0};
  for (int c = 0; c < 128; c++) {
    bool desc = strchr(descenders, c) && c;
    CHECK(desc || !hp75_lcd_font[c][7], "code %d lights the descender row", c);
    CHECK(c == 95 || !hp75_lcd_font[c][8], "code %d lights the underline row", c);
  }
  CHECK(hp75_lcd_font[95][8] == 0x1f && !hp75_lcd_font[95][7], "\"_\" is not on the underline row");
}

/* The Large Screen takes the HP-75's output without anything typed: at the first empty EDIT prompt the app gives ASSIGN IO
   and DISPLAY IS ':TV' behind the scenes, inside one tick (native/app.c
   hp75_auto_display): neither the LCD nor the screen ever shows them. */
static bool screen_blank_but_prompt(const np_ilvideo *v) {
  for (int r = 0; r < v->screen.rows; r++)
    for (int c = 0; c < v->screen.cols; c++) {
      char ch = (char)TerminalRow(&v->screen, r)[c];
      if (ch != ' ' && ch != 0 && !(ch == '>' && c == 0))
        return false;
    }
  return true;
}
static void check_auto_display(np_app *a) {
  if (a->kml->terminal_cols <= 0) {
    for (int i = 0; i < 50; i++) np_tick(a, 0.02);
    CHECK(a->hp75_auto_display == 0, "the LCD face assigned a display");
    return;
  }
  const np_ilvideo *v = capricorn_video(a->sim);
  CHECK(v && !(v->addr & 0x80), "the video interface was assigned before anything was typed");
  int ticks = 0;
  bool shown = false;
  for (; ticks < 50 && !(v && (v->addr & 0x80)); ticks++) {
    np_tick(a, 0.02);
    shown |= shows(a, "ASSIGN") || shows(a, "DISPLAY");
  }
  printf("Large Screen, assigned behind the scenes in %d tick(s) [%s]\n", ticks, lcd(a));
  CHECK(a->hp75_auto_display == 1 && v && (v->addr & 0x80), "the Large Screen was not assigned");
  CHECK(ticks <= 2, "the Large Screen took %d ticks", ticks);
  CHECK(!shown && lcd(a)[0] == '>' && lcd(a)[1] == ' ', "the LCD showed the setup [%s]", lcd(a));
  CHECK(v && screen_blank_but_prompt(v), "the screen shows more than the prompt");
  type(a, "DISP 3+4\n");
  run(a, 1);
  CHECK(v && screen_has(&v->screen, "DISP 3+4") && screen_has(&v->screen, " 7"),
        "DISP 3+4 is not on the Large Screen without ASSIGN IO and DISPLAY IS");
  for (int r = 0; v && r < 4; r++)
    printf("  screen |%.40s|\n", (const char *)TerminalRow(&v->screen, r));
  type(a, "\x1b");          /* back to the prompt */
}

#ifdef NP_TEST_HOST_CLOCK
/* Start the clock check at a fixed local time, keeping the elapsed time
   during saves and restores. Shift cold start and activation equally. */
static time_t host_offset;
time_t __real_time(time_t *out);
time_t __wrap_time(time_t *out) {
  time_t now = __real_time(NULL);
  if (now != (time_t)-1) now += host_offset;
  if (out) *out = now;
  return now;
}
int __real_gettimeofday(struct timeval *tv, void *zone);
int __wrap_gettimeofday(struct timeval *tv, void *zone) {
  int status = __real_gettimeofday(tv, zone);
  if (!status) tv->tv_sec += host_offset;
  return status;
}
#endif

/* TIME's line drawn to its end: SAT 12/12/2026 08:00:25 PM */
static bool time_drawn(const char *s) {
  return strlen(s) >= 26 && s[17] == ':' && s[20] == ':' && (s[24] == 'A' || s[24] == 'P') && s[25] == 'M';
}
/* The ROM draws TIME at the next second. On a Large Screen the new digits
   can still have the old AM or PM for a frame. Wait for two matching lines. */
static void time_now(np_app *b) {
  capricorn_type(b->sim, 0x81);   /* TIME */
  char previous[26] = {0};
  for (int i = 1; i <= 60; i++) {
    np_tick(b, 0.05);
    if (i < 4) continue;
    const char *line = lcd(b);
    if (!time_drawn(line)) { previous[0] = 0; continue; }
    if (!memcmp(previous, line, sizeof previous)) {
      printf("TIME [%s]\n", line);
      return;
    }
    memcpy(previous, line, sizeof previous);
  }
  CHECK(false, "TIME did not settle [%s]", lcd(b));
}
/* The computer's time now, in seconds. */
static double wall_now(void) {
  struct timeval tv;
  gettimeofday(&tv, NULL);
  return tv.tv_sec + tv.tv_usec / 1e6;
}
/* How far the HP-75's clock is behind the computer's, to the microsecond, as
   the app reads it (np_clocks_activated); WALL is the computer's time read.
   At 1x the clock follows the emulated time, which the ticks here run much
   faster than real time (and under load, slower): so the tests compare the
   clock with the computer's at the moment it is set, and the ticks after it
   are not held against the computer's clock. */
static double clock_behind(np_app *b, double *wall) {
  struct timeval tv;
  gettimeofday(&tv, NULL);
  struct tm *t = localtime(&tv.tv_sec);
  if (wall) *wall = tv.tv_sec + tv.tv_usec / 1e6;
  return capricorn_clock_behind(b->sim, t->tm_year + 1900, t->tm_mon + 1, t->tm_mday, t->tm_hour, t->tm_min,
                                t->tm_sec) + tv.tv_usec / 1e6;
}
/* TIME shows the HP-75's own clock, within a second (the display changes
   once a second); TIME mode is left when LEAVE. */
static bool time_shows_clock(np_app *b, bool leave) {
  time_now(b);
  double wall, behind = clock_behind(b, &wall);
  time_t clock = (time_t)floor(wall - behind);
  bool match = false;
  for (int dt = -1; dt <= 1 && !match; dt++) {
    time_t t = clock + dt;
    char want[40];
    strftime(want, sizeof want, "%m/%d/%Y %I:%M:%S %p", localtime(&t));
    match = shows(b, want);
  }
  if (leave) {
    capricorn_type(b->sim, 0x81);   /* TIME again: back to EDIT */
    for (int i = 0; i < 20; i++) np_tick(b, 0.05);
  }
  return match;
}
/* A cold start with the clock from the computer (on by default): the prompt is answered behind the scenes, never painted, and
   the HP-75 is at its EDIT prompt with the computer's time, on a Large
   Screen already its display. Off, the HP-75's own prompt stays. */
static void check_host_clock(const char *path) {
#ifdef NP_TEST_HOST_CLOCK
  /* The one-hour setback below must cross noon, whatever time the test runs. */
  struct tm noon = {.tm_year = 126, .tm_mon = 11, .tm_mday = 26, .tm_hour = 12, .tm_min = 22, .tm_isdst = -1};
  time_t start = mktime(&noon);
  CHECK(start != (time_t)-1, "cannot set the test clock");
  host_offset = start - time(NULL);
#endif
  np_hp75_set_host_clock(true);
  double opened = wall_now();
  np_app *b = np_open(path);
  bool seen = false;
  int ticks = 0;
  for (; ticks < 200 && lcd(b)[0] != '>'; ticks++) {
    np_tick(b, 0.05);
    seen |= shows(b, "Set ");
  }
  /* The clock was set to the computer's time during one of these ticks: since
     then the clock has run at most their emulated time, and the computer's at
     most the time since the app opened. (It came out 1 to 2 s behind.) */
  double wall, behind = clock_behind(b, &wall);
  printf("cold start, clock from the computer: %d ticks [%s], %.3f s behind\n", ticks, lcd(b), behind);
  CHECK(!seen, "the clock prompt was shown");
  CHECK(lcd(b)[0] == '>', "not at the EDIT prompt [%s]", lcd(b));
  const np_ilvideo *v = capricorn_video(b->sim);
  if (b->kml->terminal_cols > 0)
    CHECK(v && (v->addr & 0x80) && screen_blank_but_prompt(v), "the Large Screen is not the display");
  CHECK(behind >= -ticks * 0.05 - 0.02 && behind <= wall - opened + 0.02,
        "the HP-75's clock is not the computer's: %.3f s behind", behind);
  CHECK(time_shows_clock(b, true), "TIME does not show the HP-75's clock [%s]", lcd(b));
  /* The clock keeps real time at any speed. A second of ticks
     at 4x and one at Maximum each advance the timer (1/64 s) by a second. */
  for (int k = 0; k < 2; k++) {
    CHECK(np_set_speed(b, k ? 0 : 4), "speed");
    uint32_t before = capricorn_machine(b->sim)->timer;
    for (int i = 0; i < 20; i++) np_tick(b, 0.05);
    uint32_t ran = capricorn_machine(b->sim)->timer - before;
    printf("%s: a second of ticks, %u/64 s on the clock\n", k ? "Maximum" : "4x", ran);
    CHECK(ran >= 63 && ran <= 65, "at %s the clock ran %u/64 s in a second", k ? "Maximum" : "4x", ran);
  }
  /* At 1x too, across a stall (a hidden browser tab): one 3 s tick. */
  CHECK(np_set_speed(b, 1), "speed");
  uint32_t before = capricorn_machine(b->sim)->timer;
  np_tick(b, 3);
  uint32_t ran = capricorn_machine(b->sim)->timer - before;
  printf("1x: one 3 s tick, %u/64 s on the clock\n", ran);
  CHECK(ran >= 191 && ran <= 193, "at 1x a 3 s tick ran the clock %u/64 s", ran);
  /* A restored state (an activation) takes the computer's time again: an
     HP-75 three years or an hour behind, saved and restored. Off, it stays behind. */
  char saved[] = "/tmp/np-hp75-clock-XXXXXX";
  int fd = mkstemp(saved);
  CHECK(fd >= 0, "no scratch file");
  close(fd);
  for (int on = 2; on >= 0; on--) {
    np_hp75_set_host_clock(on);
    capricorn_clock_back(b->sim, on == 2 ? 94694400 : 3600);
    double saving, was = clock_behind(b, &saving);
    CHECK(np_state_save(b, saved) && np_state_restore(b, saved), "state not saved and restored");
    double restored, now = clock_behind(b, &restored);
    printf("restored, setting %s: %.3f s behind before, %.3f s after\n", on ? "on" : "off", was, now);
    /* On, the restore set the clock to the computer's time; off, the clock
       kept its own, so it fell behind by just the time the restore took. */
    if (on)
      CHECK(now >= -0.02 && now <= restored - saving + 0.02,
            "a restored HP-75 did not take the computer's time: %.3f s behind", now);
    else
      CHECK(was > 3000 && now - was >= -0.02 && now - was <= restored - saving + 0.02,
            "with the setting off a restored HP-75 did not keep its own time: %.3f s behind, %.3f before",
            now, was);
    for (int i = 0; i < 4; i++) np_tick(b, 0.05);
    CHECK(time_shows_clock(b, on), "TIME does not show the restored HP-75's clock [%s]", lcd(b));
  }
  /* Run two whole scheduler slices, once idle and once with early key service. */
  hp75_t *m = capricorn_machine(b->sim);
  uint64_t measured[2];
  for (int typing = 0; typing < 2; typing++) {
    uint64_t start = ((uint64_t)m->timer << 8) + m->timer_l;
    for (int i = 0; i < 1000; i++) {
      if (typing && (i == 1 || i == 270 || i == 811)) capricorn_type(b->sim, 'A');
      sim_advance(b->sim, 1);
    }
    measured[typing] = ((uint64_t)m->timer << 8) + m->timer_l - start;
  }
  CHECK(measured[0] >= 163 && measured[0] <= 164 && llabs((long long)measured[1] - (long long)measured[0]) <= 1,
        "RTC ticks in 1000 cycles: idle %llu, typing %llu", (unsigned long long)measured[0], (unsigned long long)measured[1]);
  /* A short catch-up can cross the 40-bit hardware counter's limit too. */
  m->timer = UINT32_MAX - 63;
  m->timer_l = 0;
  m->tcomp = UINT32_MAX - 32;
  m->compstat = 2;
  double before_wrap = capricorn_clock_behind(b->sim, 2026, 1, 1, 0, 0, 0);
  capricorn_advance_time(b->sim, 2);
  double after = capricorn_clock_behind(b->sim, 2026, 1, 1, 0, 0, 0);
  CHECK(fabs(before_wrap - after - 2) < .001, "clock across wrap advanced by %.3f s", before_wrap - after);
  CHECK(m->timer_due, "timer interrupt lost across wrap");
  CHECK(np_state_save(b, saved) && np_state_restore(b, saved) && capricorn_machine(b->sim)->timer_due,
        "pending timer interrupt lost on restore");
  remove(saved);
  np_hp75_set_host_clock(true);
  np_close(b);
  np_hp75_set_host_clock(false);
  b = np_open(path);
  for (int i = 0; i < 80; i++) np_tick(b, 0.05);
  printf("cold start, clock asked [%s]\n", lcd(b));
  CHECK(shows(b, "Set Mo/Dy/Year"), "the HP-75's own clock prompt is not shown");
  np_close(b);
  np_hp75_set_host_clock(true);
#ifdef NP_TEST_HOST_CLOCK
  host_offset = 0;
#endif
}

/* The Large Screen after a variant switch: whenever the Large
   Screen face shows, the screen is the display, with nothing typed: after a
   switch from the LCD face with a result showing (VER$), back and forth,
   after Factory Reset, a state saved on the LCD face, and a restart. The app
   waits while a line is being typed, in TIME mode and while a program runs.
   Uses the Large Screen face beside the LCD face's folder. */
static void ticks(np_app *a, double seconds) {
  for (double t = 0; t < seconds; t += 0.05) np_tick(a, 0.05);
}
static void tick_type(np_app *a, const char *s) {
  for (; *s; s++) {
    int k = *s == '\n' ? 13 : (unsigned char)*s;
    np_key(a, k, true);
    ticks(a, 0.05);
    np_key(a, k, false);
    ticks(a, 0.1);
  }
}
static bool assigned(np_app *a) {
  const np_ilvideo *v = capricorn_video(a->sim);
  return v && (v->addr & 0x80);
}
static bool on_screen(np_app *a, const char *text) {
  const np_ilvideo *v = capricorn_video(a->sim);
  return v && screen_has(&v->screen, text);
}
/* Windows schedules a paint from the display notification. Calling
   np_needs_draw first would detect the changed screen itself. */
static void check_video_print(np_app *a) {
  const np_ilvideo *v = capricorn_video(a->sim);
  CHECK(v, "no video interface");
  if (!v) return;
  np_hp75_blink_hold(0);
  ticks(a, 0.05);
  np_render(a);
  ticks(a, 0.2);
  CHECK(!a->dirty, "idle Large Screen asked for a repaint");
  tick_type(a, "PRINTER IS ':TV'\n20 X=1\n30 PRINT X\n40 X=X+1\n50 GOTO 30\nRUN\n");
  for (int i = 0; i < 40 && !on_screen(a, "12"); i++) np_tick(a, 0.05);
  CHECK(on_screen(a, "11") && on_screen(a, "12"), "PRINT did not count on the Large Screen");
  for (int i = 0; i < 3; i++) {
    np_render(a);
    unsigned before = v->screen.serial;
    ticks(a, 0.25);
    CHECK(v->screen.serial != before, "PRINT stopped on the Large Screen");
    CHECK(a->dirty, "PRINT changed the Large Screen (%u to %u) without a display update",
          before, v->screen.serial);
  }
  np_hp75_blink_hold(-1);
}
/* Each | lights one column. Compare its area with the fractional dot
   pitch, allowing for the rounding of both edges on the shaded glass. */
static void check_lcd_pitch(np_app *a) {
  CHECK(np_set_render_size(a, 600, 300), "resize for LCD test");
  np_face_box box = a->dm_matrix;
  hp75_t *m = capricorn_machine(a->sim);
  uint8_t saved[HP75_LCD_CHARS];
  memcpy(saved, m->regLCD, sizeof saved);
  uint32_t blank[384];
  if (box.w < 192 || box.w > 384) {
    CHECK(false, "expected a dot pitch between one and two pixels");
    return;
  }
  np_hp75_blink_hold(1);
  memset(m->regLCD, ' ', sizeof saved);
  a->dirty = true;
  np_render(a);
  memcpy(blank, a->pixels + box.y * a->width + box.x, box.w * sizeof *blank);
  memset(m->regLCD, '|', sizeof saved);
  a->dirty = true;
  np_render(a);
  for (int i = 0; i < HP75_LCD_CHARS; i++) {
    double ink = 0;
    for (int x = i * box.w / HP75_LCD_CHARS; x < (i + 1) * box.w / HP75_LCD_CHARS; x++) {
      int p = box.y * a->width + box.x + x;
      int glass = blank[x] & 255, dot = a->kml->display_color[2]->b;
      ink += (glass - (int)(a->pixels[p] & 255)) / (double)(glass - dot);
    }
    CHECK(fabs(ink - box.w / 192.0) < .02, "LCD stroke %d covers %.3f pixels", i, ink);
  }
  memcpy(m->regLCD, saved, sizeof saved);
  np_hp75_blink_hold(-1);
  a->dirty = true;
}
static void check_switch(np_app *a, const char *path, const char *what) {
  char error[256];
  bool ok = np_select_skin(a, path, error, sizeof error);
  CHECK(ok, "%s: %s", what, error);
}
static void check_variant_switch(const char *small) {
  char large[1024];
  const char *at = strstr(small, "75c-adaptive");
  if (!at || (size_t)(at - small) + 32 > sizeof large) return;
  snprintf(large, sizeof large, "%.*s75c-large%s", (int)(at - small), small, at + 12);
  CHECK(!access(large, R_OK), "variant switch: no %s", large);
  if (access(large, R_OK)) return;
  char dir[] = "/tmp/np-hp75-switch-XXXXXX";
  if (!mkdtemp(dir)) return;
  char saved[1100], factory[1100];
  snprintf(saved, sizeof saved, "%s/small.xml", dir);
  snprintf(factory, sizeof factory, "%s/factory.xml", dir);
  np_hp75_set_host_clock(true);
  np_app *a = np_open(small);
  for (int i = 0; i < 200 && lcd(a)[0] != '>'; i++) np_tick(a, 0.05);
  check_lcd_pitch(a);
  /* the sequence: VER$ on the LCD face, then the Large Screen */
  tick_type(a, "VER$\n");
  ticks(a, 0.5);
  CHECK(!capricorn_video(a->sim), "the LCD face has a video interface");
  CHECK(np_state_save(a, saved), "state not saved");
  check_switch(a, large, "to the Large Screen");
  ticks(a, 2);
  printf("variant switch after VER$: assigned %d [%s]\n", assigned(a), lcd(a));
  CHECK(assigned(a) && on_screen(a, ">") && lcd(a)[0] == '>', "the Large Screen is not the display after VER$");
  tick_type(a, "DISP 7\n");
  ticks(a, 1);
  CHECK(on_screen(a, "DISP 7") && on_screen(a, " 7"), "DISP 7 is not on the screen");
  /* back to the LCD, and again */
  check_switch(a, small, "back to the LCD face");
  tick_type(a, "DISP 8\n");
  ticks(a, 1);
  CHECK(shows(a, " 8"), "the LCD face does not show DISP 8 [%s]", lcd(a));
  check_switch(a, large, "to the Large Screen again");
  ticks(a, 2);
  tick_type(a, "DISP 9\n");
  ticks(a, 1);
  CHECK(on_screen(a, "DISP 9") && on_screen(a, " 9"), "DISP 9 is not on the screen after a second switch");
  /* Factory Reset on the Large Screen: a new HP-75, the screen its display */
  CHECK(np_factory_reset(a, factory), "Factory Reset failed");
  for (int i = 0; i < 200 && lcd(a)[0] != '>'; i++) np_tick(a, 0.05);
  ticks(a, 1);
  printf("Factory Reset: assigned %d [%s]\n", assigned(a), lcd(a));
  CHECK(assigned(a) && on_screen(a, ">") && !on_screen(a, "DISP 9"), "the Large Screen is not the display after Factory Reset");
  tick_type(a, "DISP 10\n");
  ticks(a, 1);
  CHECK(on_screen(a, " 10"), "DISP 10 is not on the screen after Factory Reset");
  /* a state saved on the LCD face, with VER$ showing, opened on the Large Screen */
  CHECK(np_state_restore(a, saved), "state not restored");
  ticks(a, 2);
  printf("state from the LCD face: assigned %d [%s]\n", assigned(a), lcd(a));
  CHECK(assigned(a) && on_screen(a, ">"), "the Large Screen is not the display after a restored state");
  tick_type(a, "DISP 11\n");
  ticks(a, 1);
  CHECK(on_screen(a, " 11"), "DISP 11 is not on the screen after a restored state");
  CHECK(np_state_save(a, saved), "state not saved");
  np_close(a);
  /* a restart on the Large Screen keeps its screen */
  a = np_open(large);
  CHECK(np_state_restore(a, saved), "state not restored at a restart");
  ticks(a, 1);
  CHECK(assigned(a) && on_screen(a, " 11"), "the screen did not come back at a restart");
  tick_type(a, "DISP 12\n");
  ticks(a, 1);
  CHECK(on_screen(a, " 12"), "DISP 12 is not on the screen after a restart");
  np_close(a);
  /* a state saved at the clock prompt (Factory Reset's fresh state), opened
     with the clock from the computer: answered, and the screen set up */
  np_hp75_set_host_clock(false);
  a = np_open(small);
  for (int i = 0; i < 80 && !shows(a, "Set Mo/Dy/Year"); i++) np_tick(a, 0.05);
  CHECK(shows(a, "Set Mo/Dy/Year") && np_state_save(a, saved), "no state at the clock prompt");
  np_close(a);
  np_hp75_set_host_clock(true);
  a = np_open(large);
  for (int i = 0; i < 200 && lcd(a)[0] != '>'; i++) np_tick(a, 0.05);
  CHECK(np_state_restore(a, saved), "the clock prompt's state not restored");
  for (int i = 0; i < 200 && lcd(a)[0] != '>'; i++) np_tick(a, 0.05);
  ticks(a, 1);
  printf("state at the clock prompt: assigned %d [%s]\n", assigned(a), lcd(a));
  CHECK(lcd(a)[0] == '>' && assigned(a) && on_screen(a, ">"),
        "a state at the clock prompt is not answered and set up [%s]", lcd(a));
  check_video_print(a);
  np_close(a);
  /* the app waits while a line is typed, in TIME mode, while a program runs */
  a = np_open(small);
  for (int i = 0; i < 200 && lcd(a)[0] != '>'; i++) np_tick(a, 0.05);
  tick_type(a, "A=1");
  check_switch(a, large, "while typing");
  ticks(a, 3);
  CHECK(!assigned(a) && shows(a, ">A=1"), "the line being typed was disturbed [%s]", lcd(a));
  tick_type(a, "\n");
  ticks(a, 0.5);
  CHECK(assigned(a), "not the display after the typed line");
  check_switch(a, small, "back to the LCD face");
  np_close(a);
  a = np_open(small);
  for (int i = 0; i < 200 && lcd(a)[0] != '>'; i++) np_tick(a, 0.05);
  capricorn_type(a->sim, 0x81);   /* TIME */
  ticks(a, 1);
  check_switch(a, large, "in TIME mode");
  ticks(a, 3);
  CHECK(!assigned(a) && !shows(a, ">"), "TIME mode was disturbed [%s]", lcd(a));
  capricorn_type(a->sim, 0x83);   /* EDIT */
  ticks(a, 1);
  CHECK(assigned(a) && on_screen(a, ">"), "not the display after TIME mode");
  np_close(a);
  a = np_open(small);
  for (int i = 0; i < 200 && lcd(a)[0] != '>'; i++) np_tick(a, 0.05);
  tick_type(a, "10 WAIT 3\n20 DISP 6*7\nRUN\n");
  check_switch(a, large, "while a program runs");
  ticks(a, 1.5);
  CHECK(!assigned(a), "the running program was disturbed");
  ticks(a, 4);
  CHECK(assigned(a) && on_screen(a, ">"), "not the display after the program");
  np_close(a);
  remove(saved);
  remove(factory);
  rmdir(dir);
}

/* The face key table (native/app.c hp75_face_keys) against the ROM's own
   key translation: the table at 0x034B, the entries at 0x03CB, SHIFT adding
   0x20 and CTL 0x40 to a function code. */
static void check_face_table(np_app *a) {
  hp75_t *m = capricorn_machine(a->sim);
  int map[256];
  for (int i = 0; i < 256; i++) map[i] = 0;
  for (int mod = 0; mod < 3; mod++)
    for (int k = 0; k < 0x80; k++) {
      int v = hp75_peek(m, 0x034B + k), c = -1;
      if (v == 0xff) continue;
      if (v >= 0x80) c = v + (mod == 1 ? 0x20 : mod == 2 ? 0x40 : 0);
      else if (v >= 0x61 && v <= 0x7a) c = mod == 0 ? v : mod == 1 ? v - 0x20 : v & 0x1f;
      else if (v < 0x20) c = hp75_peek(m, 0x03CB + 3 * v + mod);
      if (c >= 0 && c < 256 && !map[c]) map[c] = k | mod << 8 | 0x10000;
    }
  int bad = 0, n = 0;
  for (int c = 0; c < 256; c++) {
    int want = map[c] & 0xffff;
    n += map[c] != 0;
    if ((map[c] ? want : 0) != np_hp75_face_key(c) || (map[c] && !np_hp75_face_key(c))) {
      if (bad++ < 5) fprintf(stderr, "code %#x: table %#x, ROM %#x\n", c, np_hp75_face_key(c), want);
    }
  }
  printf("face key table: %d codes, as the ROM's\n", n);
  CHECK(!bad && n == 180, "the face key table differs from the ROM's in %d codes", bad);
}

/* A key typed on the PC shows pressed on the face while it is held: '!' is SHIFT 1, so both; released, neither. */
static int region_changed(np_app *a, int code) {
  kml_button_t *b = button(a, code);
  if (!b) return -1;
  np_render(a);
  int n = 0;
  for (int y = b->offset.y; y < b->offset.y + b->size.height; y++)
    for (int x = b->offset.x; x < b->offset.x + b->size.width; x++)
      if (x >= 0 && y >= 0 && x < a->width && y < a->height)
        n += a->pixels[y * a->width + x] != a->base[y * a->width + x];
  return n;
}
static void check_typed_press(np_app *a) {
  if (a->kml->button_count <= 0) return;
  type(a, "\x1b");
  int idle1 = region_changed(a, 0x68), idle_shift = region_changed(a, HP75_KEY_SHIFT);
  np_key_identity(a, 0x10077, '!', true);
  int down1 = region_changed(a, 0x68), down_shift = region_changed(a, HP75_KEY_SHIFT),
      down_a = region_changed(a, 0x43);
  np_key_identity(a, 0x10077, 0, false);
  int up1 = region_changed(a, 0x68), up_shift = region_changed(a, HP75_KEY_SHIFT);
  printf("typed '!': key 1 %d -> %d -> %d pixels, SHIFT %d -> %d -> %d\n", idle1, down1, up1,
         idle_shift, down_shift, up_shift);
  CHECK(down1 > idle1 && down_shift > idle_shift && down_a == region_changed(a, 0x43),
        "typing ! does not press 1 and SHIFT on the face");
  CHECK(up1 == idle1 && up_shift == idle_shift, "the keys stay pressed after release");
  np_key_identity(a, 0x10078, 'q', true);
  CHECK(region_changed(a, 0x58) > 0 && region_changed(a, HP75_KEY_SHIFT) == idle_shift,
        "typing q does not press Q alone");
  np_key_identity(a, 0x10078, 0, false);
  type(a, "\x1b");
}

/* The PC's Shift, Ctrl and Caps Lock on their own: SHIFT and
   CTL held for the face's keys, LOCK pressed, and Show Keyboard Mappings
   names them (np_key_bindings). */
static void check_modifiers(np_app *a) {
  static const struct { int face, host; } named[] = {
      {HP75_KEY_SHIFT, NP_HOST_SHIFT},
      {HP75_KEY_CTL, NP_HOST_CTRL}, {HP75_KEY_LOCK, NP_HOST_CAPS_LOCK}};
  for (unsigned i = 0; i < sizeof named / sizeof named[0]; i++) {
    int hosts[8];
    unsigned n = np_key_bindings(a, named[i].face, hosts, 8);
    CHECK(n && hosts[0] == named[i].host, "face key %#x: no computer key %#x (%u bindings)",
          named[i].face, named[i].host, n);
    CHECK(np_host_key_mapped(a, named[i].host), "host key %#x not mapped", named[i].host);
  }
  if (a->kml->button_count <= 0) return;   /* the collapsed face: no keys to click */
  type(a, "\x1b");
  int idle_shift = region_changed(a, HP75_KEY_SHIFT), idle_ctl = region_changed(a, HP75_KEY_CTL);
  np_key_identity(a, 0x1002a, NP_HOST_SHIFT, true);
  CHECK(capricorn_modifier_down(a->sim, HP75_KEY_SHIFT) && region_changed(a, HP75_KEY_SHIFT) > idle_shift,
        "Shift does not hold SHIFT");
  click(a, 0x68);   /* 1, with SHIFT held: ! */
  printf("Shift held, 1 clicked [%s]\n", lcd(a));
  CHECK(shows(a, ">!"), "Shift and a click on 1 did not type ! [%s]", lcd(a));
  np_key_identity(a, 0x1002a, 0, false);
  CHECK(!capricorn_modifier_down(a->sim, HP75_KEY_SHIFT) && region_changed(a, HP75_KEY_SHIFT) == idle_shift,
        "SHIFT stays down after Shift");
  click(a, 0x68);
  CHECK(shows(a, ">!1"), "1 after Shift is still shifted [%s]", lcd(a));
  type(a, "\x1b");
  np_key_identity(a, 0x1001d, NP_HOST_CTRL, true);
  CHECK(capricorn_modifier_down(a->sim, HP75_KEY_CTL) && region_changed(a, HP75_KEY_CTL) > idle_ctl,
        "Ctrl does not hold CTL");
  np_key_identity(a, 0x1001d, 0, false);
  CHECK(!capricorn_modifier_down(a->sim, HP75_KEY_CTL), "CTL stays down after Ctrl");
  /* Caps Lock as the PC's: on, SHIFT LOCK locks the face's letters in
     capitals; off, LOCK unlocks them (the ROM's LOCK is not a toggle) */
  click(a, 0x43);
  char before = lcd(a)[1];
  type(a, "\x1b");
  np_key_identity(a, 0x1003a, NP_HOST_CAPS_LOCK, true);
  settle(a, 1);
  CHECK(region_changed(a, HP75_KEY_LOCK) > 0, "Caps Lock does not press LOCK");
  np_key_identity(a, 0x1003a, NP_HOST_CAPS_LOCK, true);   /* auto-repeat: not again */
  np_key_identity(a, 0x1003a, 0, false);
  settle(a, 1);
  click(a, 0x43);
  click(a, 0x31);
  char on_a = lcd(a)[1], on_b = lcd(a)[2];
  type(a, "\x1b");
  np_key_identity(a, 0x1003a, NP_HOST_CAPS_LOCK_OFF, true);
  np_key_identity(a, 0x1003a, 0, false);
  settle(a, 1);
  click(a, 0x43);
  char off = lcd(a)[1];
  printf("A on the face: '%c'; Caps Lock on: '%c%c'; off: '%c'\n", before, on_a, on_b, off);
  CHECK(before == 'a' && on_a == 'A' && on_b == 'B' && off == 'a',
        "Caps Lock does not lock the face's letters ('%c', '%c%c', '%c')", before, on_a, on_b, off);
  type(a, "\x1b");
  /* losing the focus lets them go */
  np_key_identity(a, 0x1002a, NP_HOST_SHIFT, true);
  np_release(a);
  CHECK(!capricorn_modifier_down(a->sim, HP75_KEY_SHIFT), "SHIFT stays down after a release");
}

/* Help > Keyboard lists the HP-75's PC keys, not the general KML note. */
static void check_keyboard_help(np_app *a) {
  static char intro[2048], help[8192];
  np_keyboard_intro(a, 0, intro, sizeof intro);
  np_keyboard_help(a, 0, help, sizeof help);
  CHECK(!strstr(intro, "own KML"), "Help > Keyboard says the KML has the bindings");
  CHECK(strstr(help, "ATTN\tF1 Esc\n") && strstr(help, "SHIFT ATTN (OFF)\tShift+F1\n") &&
        strstr(help, "SHIFT DEL (-LINE)\tCtrl+Backspace Ctrl+Delete\n") &&
        strstr(help, "EDIT\tF4 Ctrl+E\n"), "Help > Keyboard:\n%s", help);
}

#ifdef NP_TEST_BLINK_CLOCK
/* Keep real elapsed time for boot and typing. Only the idle cursor check
   needs precise samples either side of a half-second boundary. */
static bool sampling_blink;
static uint64_t blink_us;
extern uint64_t __real_get_elapsed_time_us(void);
uint64_t __wrap_get_elapsed_time_us(void) {
  return sampling_blink ? blink_us : __real_get_elapsed_time_us();
}
#endif

/* The cursor blinks while the HP-75 waits (rounds 7 and 8): every
   500 ms (native/app.c HP75_BLINK_US) the app asks to be painted again, and
   the painted cursor cell alternates, on the LCD and on the Large Screen. */
static void check_blink(np_app *a) {
  hp75_display_t d;
  capricorn_display(a->sim, &d);
  CHECK(d.cursor >= 0, "no cursor at the prompt [%s]", d.lcd);
#ifdef NP_TEST_BLINK_CLOCK
  sampling_blink = true;
  int values[2] = {-1, -1};
  for (unsigned half = 0; half < 5; half++) {
    blink_us = half * 500000;
    np_tick(a, 0.005);
    int pixels = ink(a);
    if (half < 2) values[half] = pixels;
    else CHECK(pixels == values[half % 2], "blink at %llu us", (unsigned long long)blink_us);
    blink_us += 499999;
    np_tick(a, 0.005);
    CHECK(ink(a) == pixels, "cursor changed early at %llu us", (unsigned long long)blink_us);
  }
  CHECK(values[0] != values[1], "idle cursor never changed");
  sampling_blink = false;
#else
  int values[2] = {-1, -1}, changes = 0, last = -1, bad = 0;
  uint64_t start = get_elapsed_time_us(), at = 0, shortest = ~0ull, longest = 0;
  np_render(a);
  while (get_elapsed_time_us() - start < 2600000) {
    np_tick(a, 0.005);
    if (np_render(a)) {
      int n = ink(a);
      uint64_t now = get_elapsed_time_us();
      if (last >= 0 && n != last) {
        if (changes > 0) {
          uint64_t gap = now - at;
          if (gap < shortest) shortest = gap;
          if (gap > longest) longest = gap;
        }
        changes++;
        at = now;
      }
      if (values[0] < 0 || values[0] == n) values[0] = n;
      else if (values[1] < 0 || values[1] == n) values[1] = n;
      else bad++;
      last = n;
    }
    usleep(2000);
  }
  printf("blink: %d turns in 2.6 s, %llu-%llu ms apart, dark pixels %d / %d\n", changes,
         (unsigned long long)(shortest / 1000), (unsigned long long)(longest / 1000),
         values[0], values[1]);
  CHECK(changes >= 4 && !bad && values[1] >= 0, "the cursor does not blink while idle");
  CHECK(changes < 2 || (shortest > 400000 && longest < 600000),
        "the blink is not every 500 ms (%llu-%llu ms)", (unsigned long long)(shortest / 1000),
        (unsigned long long)(longest / 1000));
#endif
}

/* TIME mode, as the Owner's Manual's Section 6 describes it (p. 93): after
   the clock is set the HP-75 shows it, with a command field after it for the
   five TIME mode commands (SET, ADJST, EXACT, RESET and STATS, five letters
   at most). ATTN clears the field and the clock stays: only EDIT or APPT
   change modes. So text typed there stops at the field's last column, as
   ASSIGN IO did in the test build; in EDIT mode every key arrives. */
static void check_time_mode(np_app *a) {
  const char *clock = "12/09/2026";
  type(a, "ASSIGN IO");
  printf("TIME, typed [%s]\n", lcd(a));
  const char *l = lcd(a);
  CHECK(shows(a, clock) && !strncmp(l + 27, "ASSIO", 5),
        "the TIME command field is not the 5 columns after the clock: [%s]", l);
  type(a, "\x1b");
  run(a, 1.5);
  printf("TIME, ATTN [%s]\n", lcd(a));
  l = lcd(a);
  CHECK(shows(a, clock), "ATTN left TIME mode");
  CHECK(!strchr(l + 27, 'A') && !strchr(l + 27, 'S'), "ATTN left the command field: [%s]", l);
  np_key(a, 0x1004, true);   /* F4: EDIT */
  np_key(a, 0x1004, false);
  settle(a, 5);
  CHECK(lcd(a)[0] == '>', "EDIT did not leave TIME mode: [%s]", lcd(a));
  type(a, "ASSIGN IO");
  printf("EDIT, typed [%s]\n", lcd(a));
  CHECK(!strncmp(lcd(a), ">ASSIGN IO ", 11), "keys typed in EDIT mode were lost: [%s]", lcd(a));
  type(a, "\x1b");          /* ATTN clears the line */
  CHECK(lcd(a)[0] == '>' && lcd(a)[1] == ' ', "ATTN did not clear the line: [%s]", lcd(a));
}

/* The Large Screen's fonts: every font shows every character
   of the screen (ASCII, Roman-8 160-255) and of the HP-75's line (its codes
   0-127), composed or falling back glyph by glyph; the scalable fonts have
   an outline for every character Unicode has. */
static int cell_ink(const uint32_t *px, int stride, int x0, int y0, int w, int h, uint32_t paper) {
  int n = 0;
  for (int y = y0; y < y0 + h; y++)
    for (int x = x0; x < x0 + w; x++)
      n += px[(size_t)y * (size_t)stride + (size_t)x] != paper;
  return n;
}
static void check_screen_fonts(void) {
  enum { COLS = 96, CW = 14, CH = 30 };
  static uint32_t px[COLS * CW * 2 * CH];
  static Terminal t;
  CHECK(np_hp75_screen_font_name(NP_HP75_FONT_COUNT) == NULL &&
        np_hp75_screen_font_find("Nonpareil Terminal Code") == NP_HP75_FONT_CODE &&
        np_hp75_screen_font_find("Cascadia Code") < 0, "font names");
  for (int f = 0; f < NP_HP75_FONT_COUNT; f++) {
    np_ilvideo_font font = {f == NP_HP75_FONT_SPLEEN     ? NP_ILVIDEO_SPLEEN
                            : f == NP_HP75_FONT_TERMINAL ? NP_ILVIDEO_TERMINUS
                            : f == NP_HP75_FONT_LCD      ? NP_ILVIDEO_LCD
                                                         : NP_ILVIDEO_OUTLINE,
                            np_hp75_screen_outline, (void *)(intptr_t)f};
    np_ilvideo_canvas c = {px, COLS * CW, COLS * CW, 2 * CH, 0, 0, COLS * CW, 2 * CH, COLS, 2,
                           0xff000000u, 0xffffffffu, 0xff808080u, 0xff101010u, &font};
    int missing = 0, outline_missing = 0;
    for (int pass = 0; pass < 2; pass++) {
      /* the screen: Roman-8 160-255, then ASCII 32-126; the line: the
         HP-75's codes 0-95, then 96-127 */
      TerminalInit(&t, COLS, 1);
      t.roman8 = 1;
      t.cursorOn = 0;
      unsigned char *row = t.cells + t.firstRow * t.cols;
      char text[COLS];
      for (int i = 0; i < COLS; i++) {
        row[i] = (unsigned char)(pass ? (i < 95 ? 32 + i : ' ') : 160 + i);
        text[i] = (char)(pass ? (i < 32 ? 96 + i : ' ') : i);
      }
      np_ilvideo_line line = {text, COLS, -1, false, hp75_lcd_font, 0, {NULL, NULL}};
      np_ilvideo_paint(&c, &t, &line, false);
      for (int i = 0; i < COLS; i++) {
        int sc = row[i], lc = (unsigned char)text[i];
        bool screen_blank = sc == ' ' || sc == 160 || sc == 177 || sc == 178 ||
                            (sc >= 242 && sc <= 245) || sc == 255;
        bool line_blank = lc == ' ' || (pass && i >= 32);
        if (!screen_blank && !cell_ink(px, c.stride, i * CW, 0, CW, CH, c.glass)) {
          printf("  %s: screen character %d blank\n", np_hp75_screen_font_name(f), sc);
          missing++;
        }
        if (!line_blank && !cell_ink(px, c.stride, i * CW, CH, CW, CH, c.line_paper)) {
          printf("  %s: line character %d blank\n", np_hp75_screen_font_name(f), lc);
          missing++;
        }
      }
    }
    if (np_hp75_screen_font_scalable(f)) {
      static uint8_t cover[CW * CH];
      for (int i = 0; i < 96 + 32 + 95; i++) {
        uint32_t cp = i < 96 ? roman8Unicode[i] : i < 128 ? hp75Unicode[i - 96] : (uint32_t)(i - 128 + 32);
        if (cp && !np_hp75_screen_outline((void *)(intptr_t)f, cp, CW, CH, cover)) {
          printf("  %s: no outline for U+%04X\n", np_hp75_screen_font_name(f), (unsigned)cp);
          outline_missing++;
        }
      }
    }
    printf("font %s: %d blank cells, %d characters without an outline\n",
           np_hp75_screen_font_name(f), missing, outline_missing);
    CHECK(!missing && !outline_missing, "font %s", np_hp75_screen_font_name(f));
  }
}

/* A ROM that has an overlay: plugging it in suggests the overlay, which paints, keeps the keys' hit
   targets, saves with a state and restores. */
static void check_rom_overlay(np_app *a, const char *rom, const char *name, const char *id) {
  char why[300] = "";
  if (!np_overlay_library_open(NP_SOURCE_DIR "/nui/overlays/overlays.xml", why, sizeof why)) {
    CHECK(false, "open overlay library: %s", why);
    return;
  }
  int entries[2];
  CHECK(np_overlay_available(a), "overlay menu unavailable on the HP-75");
  CHECK(!np_overlay_module_entries(a, entries, 2), "suggestion without %s", name);
  int keys = a->kml->button_count;
  bool plugged = np_hp75_port_change(a, 1, rom, why, sizeof why);
  CHECK(plugged, "insert %s: %s", name, why);
  size_t suggested = np_overlay_module_entries(a, entries, 2);
  CHECK(suggested == 1, "expected one %s suggestion, got %zu", name, suggested);
  if (plugged && suggested == 1) {
    int selected = entries[0];
    CHECK(!strcmp(np_overlay_entry_at((size_t)selected)->name, name), "wrong overlay suggestion for %s", name);
    size_t bytes = (size_t)a->width * a->height * sizeof *a->base;
    uint32_t *plain = malloc(bytes);
    CHECK(plain, "allocate base image");
    if (plain)
      memcpy(plain, a->base, bytes);
    const int q_code = 0x58;
    kml_button_t *q = button(a, q_code);
    kml_offset_t position = q ? q->offset : (kml_offset_t){0, 0};
    kml_size_t size = q ? q->size : (kml_size_t){0, 0};
    CHECK(np_overlay_choose(a, selected, why, sizeof why), "show %s overlay: %s", name, why);
    const char *chosen_id = np_overlay_state_id(a);
    CHECK(chosen_id && !strcmp(chosen_id, id), "the %s overlay must be saved as %s", name, id);
    CHECK(a->kml->button_count == keys, "overlay changed the number of physical keys");
    if (keys) {
      q = button(a, q_code);
      CHECK(q && q->offset.x == position.x && q->offset.y == position.y &&
            q->size.width == size.width && q->size.height == size.height,
            "the %s legends must keep Q's physical hit target", name);
    }
    if (plain)
      CHECK((memcmp(plain, a->base, bytes) != 0) == (keys != 0),
            "overlay must paint only when the face has a keyboard");

    char state[] = "/tmp/np-hp75-overlay-XXXXXX";
    int fd = mkstemp(state);
    bool saved = false;
    if (fd >= 0) {
      close(fd);
      saved = np_state_save(a, state);
    }
    CHECK(saved, "save the %s overlay and ROM", name);
    CHECK(np_overlay_choose(a, -1, why, sizeof why), "remove %s overlay: %s", name, why);
    if (plain)
      CHECK(!memcmp(plain, a->base, bytes), "Default did not restore the original face");
    free(plain);
    CHECK(np_hp75_port_change(a, 1, NULL, why, sizeof why), "remove %s ROM: %s", name, why);
    CHECK(!np_overlay_module_entries(a, entries, 2), "suggestion after unplugging %s", name);
    if (saved) {
      CHECK(np_state_restore(a, state), "restore the %s overlay and ROM", name);
      CHECK(np_overlay_choice(a) == selected && np_overlay_module_entries(a, entries, 2) == 1 &&
            entries[0] == selected, "state must restore the overlay and the live suggestion");
      CHECK(np_overlay_choose(a, -1, why, sizeof why), "reset overlay before closing: %s", why);
    }
    if (fd >= 0)
      remove(state);
  }
  np_hp75_port_change(a, 1, NULL, why, sizeof why);       /* the restored state plugged it in again */
  np_overlay_library_close();
}

/* The cards of the HP-75's overlay menu, in order, and the one with no ROM to suggest it. */
static void check_card_overlays(np_app *a) {
  char why[300] = "";
  if (!np_overlay_library_open(NP_SOURCE_DIR "/nui/overlays/overlays.xml", why, sizeof why)) {
    CHECK(false, "open overlay library: %s", why);
    return;
  }
  static const char *names[] = { "Data Comm", "Diagnostic ROM", "Text Formatter", "VisiCalc" };
  static const char *ids[] = { "75/data-comm", "75/diagnostic", "75/text-formatter", "75/visicalc" };
  size_t n = 0;
  for (size_t i = 0; i < np_overlay_count(); i++) {
    const np_overlay_entry *entry = np_overlay_entry_at(i);
    if (strcmp(entry->family, "hp75"))
      continue;
    CHECK(n < 4 && !strcmp(entry->name, names[n]) && !strcmp(entry->id, ids[n]),
          "HP-75 overlay %zu is %s (%s), expected %s", n + 1, entry->name, entry->id, n < 4 ? names[n] : "none");
    n++;
  }
  CHECK(n == 4, "expected four HP-75 overlays, found %zu", n);
  int keys = a->kml->button_count;
  size_t bytes = (size_t)a->width * a->height * sizeof *a->base;
  uint32_t *plain = malloc(bytes);
  CHECK(plain, "allocate base image");
  if (plain)
    memcpy(plain, a->base, bytes);
  for (size_t i = 0; i < np_overlay_count(); i++) {
    const np_overlay_entry *entry = np_overlay_entry_at(i);
    if (strcmp(entry->family, "hp75"))
      continue;
    CHECK(np_overlay_choose(a, (int)i, why, sizeof why), "show %s: %s", entry->name, why);
    CHECK(a->kml->button_count == keys, "%s changed the number of physical keys", entry->name);
    if (plain)
      CHECK((memcmp(plain, a->base, bytes) != 0) == (keys != 0),
            "%s must paint only when the face has a keyboard", entry->name);
    CHECK(np_overlay_choose(a, -1, why, sizeof why), "remove %s: %s", entry->name, why);
    if (plain)
      CHECK(!memcmp(plain, a->base, bytes), "Default did not restore the face after %s", entry->name);
  }
  free(plain);
  np_overlay_library_close();
}

int main(int argc, char **argv) {
  if (argc < 2) return 2;
  setvbuf(stdout, NULL, _IONBF, 0);
  np_app *a = np_open(argv[1]);
  if (!a) { fprintf(stderr, "Cannot open %s: %s\n", argv[1], np_open_error()); return 1; }
  CHECK(np_is_hp75(a), "not an HP-75C");
  /* Independent of the selected screen and keyboard. */
  if (!a->kml->terminal_cols) {
    check_screen_fonts();
    check_rows();
  }
  /* the LCD's 192 x 9 dots; the Large Screen's matrix only satisfies the
     face format */
  int matrix_rows = a->kml->terminal_cols > 0 ? 8 : HP75_LCD_ROWS;
  CHECK(a->kml->matrix_cols == 192 && a->kml->matrix_rows == matrix_rows, "matrix %dx%d",
        a->kml->matrix_cols, a->kml->matrix_rows);
  CHECK(!(np_capabilities(a) & NP_CAP_MEMORY), "Memory window offered");
  capricorn_reg_t *r = capricorn_reg(a->sim);
  if (!r || !r->rom_ok) {
    run(a, 0.1);
    printf("LCD [%s]\n", lcd(a));
    CHECK(shows(a, "ROMs missing"), "no missing-ROM message");
    np_close(a);
    return failures ? 1 : 77;
  }
  run(a, 3);
  printf("boot [%s]\n", lcd(a));
  CHECK(shows(a, "Set Mo/Dy/Year"), "boot prompt");
  int blank = ink(a);
  CHECK(blank > 200, "LCD not painted (%d dark pixels)", blank);
  type(a, "12092026120000\n");
  printf("clock [%s]\n", lcd(a));
  CHECK(shows(a, "12/09/2026"), "clock set");
  check_time_mode(a);
  np_key(a, 0x1004, true);   /* F4: EDIT, as Emu75 has it */
  np_key(a, 0x1004, false);
  settle(a, 5);
  printf("EDIT [%s]\n", lcd(a));
  CHECK(lcd(a)[0] == '>', "EDIT prompt");
  if (!a->kml->terminal_cols)
    check_beeper(a);
  check_auto_display(a);
  check_blink(a);
  check_face_table(a);
  check_typed_press(a);
  check_modifiers(a);
  check_keyboard_help(a);
  type(a, "DISP 1+1\n");
  printf("DISP 1+1 [%s]\n", lcd(a));
  CHECK(shows(a, " 2"), "DISP 1+1");
  type(a, "10 DISP 1+1\n");
  type(a, "RUN\n");
  printf("RUN [%s]\n", lcd(a));
  CHECK(shows(a, " 2"), "RUN");
  check_charset(a);
  check_cursor(a);
  /* Emu75's PC keys (doc/native/hp75.md): the HP-75 claims them, so the browser
     sends them (key_mapped); Ctrl+Backspace is -LINE */
  static const int pc_keys[] = {'a', NP_HOST_ENTER, NP_HOST_ESC, NP_HOST_LEFT, NP_HOST_UP,
                                NP_HOST_HOME, NP_HOST_INSERT, NP_HOST_DELETE, NP_HOST_F1 + 11,
                                NP_HOST_SHIFT_F1 + 7, NP_HOST_CTRL_BACKSPACE, 5, 18, 10};
  for (unsigned i = 0; i < sizeof pc_keys / sizeof pc_keys[0]; i++)
    CHECK(np_host_key_mapped(a, pc_keys[i]), "PC key %#x not mapped", pc_keys[i]);
  CHECK(!np_host_key_mapped(a, 1), "Ctrl+A mapped (Emu75 leaves it alone)");
  type(a, "\x1b");
  type(a, "DISP 5");
  CHECK(shows(a, "DISP 5"), "typed line");
  /* Copy Display and the web's display text read the LCD line */
  CHECK(strstr(np_display_text(a), "DISP 5") != NULL, "display text \"%s\"", np_display_text(a));
  /* -LINE deletes from the cursor: Home (SHIFT left) first */
  np_key(a, NP_HOST_HOME, true);
  np_key(a, NP_HOST_HOME, false);
  settle(a, 2);
  np_key(a, NP_HOST_CTRL_BACKSPACE, true);
  np_key(a, NP_HOST_CTRL_BACKSPACE, false);
  settle(a, 2);
  printf("Ctrl+Backspace [%s]\n", lcd(a));
  CHECK(!shows(a, "DISP 5"), "Ctrl+Backspace did not delete the line");
  type(a, "\x1b");
  /* the face's keys (keymap.md matrix codes): CLR, then 3 * 4 RTN. A face
     without keys (the collapsed Large Screen) takes typing only. */
  type(a, "\x1b");
  if (a->kml->button_count > 0) {
    static const int keys[] = {0x6b, 0x23, 0x67, 0x17};
    for (unsigned i = 0; i < sizeof keys / sizeof keys[0]; i++) click(a, keys[i]);
    printf("3*4 by the face [%s]\n", lcd(a));
    CHECK(shows(a, " 12"), "face keys");
    /* SHIFT latches: drawn down until the next key */
    click(a, HP75_KEY_SHIFT);
    CHECK(capricorn_modifier_down(a->sim, HP75_KEY_SHIFT), "SHIFT not latched");
    click(a, 0x6b);
    CHECK(!capricorn_modifier_down(a->sim, HP75_KEY_SHIFT), "SHIFT still latched");
  } else {
    type(a, "3*4\n");
    printf("3*4 typed, no face keys [%s]\n", lcd(a));
    CHECK(shows(a, " 12"), "typing on a face without keys");
  }
  /* Plug-in modules (native/hp75_ports.c): the Math ROM in port 1 adds FACT */
  type(a, "\x1b");
  type(a, "DISP FACT(5)\n");
  printf("FACT, no module [%s]\n", lcd(a));
  CHECK(!shows(a, " 120"), "FACT without the Math ROM");
  type(a, "\x1b");
  char why[300] = "", label[64];
  if (np_hp75_module_available(a, 0)) {
    /* The HP-75 Modules window tells Load from Replace by this label. */
    for (int p = 1; p <= NP_HP75_PORTS; p++) {
      np_hp75_port_label(a, p, label, sizeof label);
      CHECK(!strcmp(label, "Empty"), "port %d at the start: %s", p, label);
    }
    bool plugged = np_hp75_port_change(a, 1, "MATH.BIN", why, sizeof why);
    CHECK(plugged, "plug the Math ROM: %s", why);
    np_hp75_port_label(a, 1, label, sizeof label);
    CHECK(!strcmp(label, "Math ROM"), "port 1 label %s", label);
    settle(a, 2);
    printf("after plugging [%s]\n", lcd(a));
    type(a, "\x1b");
    type(a, "DISP FACT(5)\n");
    printf("FACT, Math ROM [%s]\n", lcd(a));
    CHECK(shows(a, " 120"), "FACT with the Math ROM");
    /* not twice; not a file of the wrong size */
    CHECK(!np_hp75_port_change(a, 2, "MATH.BIN", why, sizeof why), "the same module twice");
    /* the state keeps the module */
    char state[] = "/tmp/np-hp75-app-XXXXXX";
    int fd = mkstemp(state);
    if (fd >= 0) close(fd);
    CHECK(np_state_save(a, state), "state save");
    CHECK(np_hp75_port_change(a, 1, NULL, why, sizeof why), "unplug: %s", why);
    np_hp75_port_label(a, 1, label, sizeof label);
    CHECK(!strcmp(label, "Empty"), "port 1 after unplugging: %s", label);
    type(a, "\x1b");
    type(a, "DISP FACT(5)\n");
    printf("FACT, unplugged [%s]\n", lcd(a));
    CHECK(!shows(a, " 120"), "FACT after unplugging");
    CHECK(np_state_restore(a, state), "state restore");
    np_hp75_port_label(a, 1, label, sizeof label);
    CHECK(!strcmp(label, "Math ROM"), "port 1 after restoring: %s", label);
    settle(a, 1);
    type(a, "\x1b");
    type(a, "DISP FACT(6)\n");
    printf("FACT, restored [%s]\n", lcd(a));
    CHECK(shows(a, " 720"), "FACT after restoring the state");
    /* An external ROM can move while the calculator is closed. */
    char folder[] = "/tmp/np-hp75-port-XXXXXX", external[128];
    CHECK(mkdtemp(folder), "temporary module folder");
    snprintf(external, sizeof external, "%s/MATH.BIN", folder);
    CHECK(!symlink(NP_SOURCE_DIR "/roms/hp75/MATH.BIN", external), "temporary module");
    CHECK(np_hp75_port_change(a, 1, external, why, sizeof why), "file in port 1: %s", why);
    CHECK(np_state_save(a, state) && !unlink(external), "save and move the module");
    CHECK(!np_hp75_port_change(a, 2, "IOROM.BIN", why, sizeof why) && strstr(why, "Port 1"),
          "changing a second port with a missing ROM: %s", why);
    CHECK(!strcmp(capricorn_port(a->sim, 1), external) && !*capricorn_port(a->sim, 2),
          "failed change did not preserve both ports");
    command(a, "DISP FACT(6)\n");
    CHECK(shows(a, " 720"), "failed change removed the live Math ROM");
    CHECK(np_hp75_port_change(a, 1, NULL, why, sizeof why), "empty port 1: %s", why);
    sim_t *live = a->sim;
    CHECK(!np_state_restore(a, state) && strstr(np_state_notice(), "Port 1"), "missing module: %s", np_state_notice());
    CHECK(a->sim == live && !*capricorn_port(a->sim, 1), "failed restore replaced the calculator");
    CHECK(!symlink(NP_SOURCE_DIR "/roms/hp75/MATH.BIN", external), "bring module back");
    CHECK(np_state_restore(a, state) && !strcmp(capricorn_port(a->sim, 1), external), "restore with module back");
    unlink(external);
    rmdir(folder);
    remove(state);
    /* Replace, as the window does on an occupied port: one change, no
       Remove first. */
    if (np_hp75_module_available(a, 1)) {
      CHECK(np_hp75_port_change(a, 1, "IOROM.BIN", why, sizeof why), "replace: %s", why);
      np_hp75_port_label(a, 1, label, sizeof label);
      CHECK(!strcmp(label, "I/O ROM"), "port 1 after replacing: %s", label);
      type(a, "\x1b");
      type(a, "DISP FACT(5)\n");
      printf("FACT, replaced by the I/O ROM [%s]\n", lcd(a));
      CHECK(!shows(a, " 120"), "FACT after replacing the Math ROM");
      type(a, "\x1b");
    } else
      CHECK(0, "replace: no IOROM.BIN in roms/hp75");
    /* back to empty for what follows */
    CHECK(np_hp75_port_change(a, 1, NULL, why, sizeof why), "unplug: %s", why);
    type(a, "\x1b");
  } else
    CHECK(0, "modules: no MATH.BIN in roms/hp75");
  /* Run the diagnostic against a fresh calculator so previous ROM and
     keyboard checks cannot change its work file or its clock. */
  {
    np_app *diag = np_open(argv[1]);
    CHECK(diag, "open a calculator for the Diagnostic ROM");
    if (diag) {
      run(diag, 3);
      type(diag, "12092026120000\n");
      np_key(diag, NP_HOST_F1 + 3, true); /* EDIT */
      np_key(diag, NP_HOST_F1 + 3, false);
      settle(diag, 5);
      command(diag, "EDIT 'DIAGKEEP'\n");
      command(diag, "10 DISP 6*7\n");
      command(diag, "RUN 'DIAGKEEP'\n");
      CHECK(shows(diag, "42"), "program before inserting Diagnostic ROM: %s", lcd(diag));

      char why[300] = "";
      CHECK(np_hp75_port_change(diag, 1, HP75_DIAGNOSTIC_ROM, why, sizeof why),
            "plug in the Diagnostic ROM: %s", why);
      for (int t = 0; t < 20 && !shows(diag, "PLEASE SELECT TEST"); t++)
        run(diag, 1);
      CHECK(shows(diag, "PLEASE SELECT TEST"), "diagnostic boot: %s", lcd(diag));
      char state[] = "/tmp/np-hp75-diagnostic-XXXXXX";
      int fd = mkstemp(state);
      if (fd >= 0) close(fd);
      CHECK(np_state_save(diag, state), "save a state with the Diagnostic ROM");
      capricorn_press(diag->sim, 0x68, false, false); /* 1: ROM test */
      settle(diag, 2);
      CHECK(shows(diag, "ROM TEST") || shows(diag, "ROM 0 OK"),
            "diagnostic physical key: %s", lcd(diag));
      CHECK(np_hp75_port_change(diag, 1, NULL, why, sizeof why), "unplug Diagnostic ROM: %s", why);
      CHECK(np_state_restore(diag, state), "restore a state with the Diagnostic ROM");
      remove(state);
      CHECK(shows(diag, "PLEASE SELECT TEST"), "diagnostic restored: %s", lcd(diag));
      CHECK(np_hp75_port_change(diag, 1, NULL, why, sizeof why),
            "unplug restored Diagnostic ROM: %s", why);
      command(diag, "RUN 'DIAGKEEP'\n");
      CHECK(shows(diag, "42"), "original program after removing Diagnostic ROM: %s", lcd(diag));
      np_close(diag);
    }
  }
  /* The 8 KB memory module (HP 82700A): in, MEM shows 8 KB more and the
     program is kept; the state keeps it; out, the HP-75 loses its memory. */
  {
    char why[300] = "";
    CHECK(!np_hp75_ram_module(a), "the memory module is in at the start");
    type(a, "\x1b");
    type(a, "DISP MEM\n");
    long before = strtol(lcd(a), NULL, 10);
    printf("MEM, 16 KB [%s]\n", lcd(a));
    CHECK(before > 10000 && before < 16384, "MEM with 16 KB: %ld", before);
    CHECK(np_hp75_ram_change(a, true, why, sizeof why), "memory module in: %s", why);
    CHECK(np_hp75_ram_module(a), "the memory module is not in");
    settle(a, 2);
    type(a, "\x1b");
    type(a, "DISP MEM\n");
    long after = strtol(lcd(a), NULL, 10);
    printf("MEM, 24 KB [%s]\n", lcd(a));
    CHECK(after - before == 8192, "MEM went from %ld to %ld with the module", before, after);
    type(a, "\x1b");
    type(a, "RUN\n");
    printf("RUN, 24 KB [%s]\n", lcd(a));
    CHECK(shows(a, " 2"), "the program was not kept when the module went in");
    char state[] = "/tmp/np-hp75-ram-XXXXXX";
    int fd = mkstemp(state);
    if (fd >= 0) close(fd);
    CHECK(np_state_save(a, state), "state save");
    CHECK(np_hp75_ram_change(a, false, why, sizeof why), "memory module out: %s", why);
    CHECK(!np_hp75_ram_module(a), "the memory module is still in");
    settle(a, 2);
    printf("module out [%s]\n", lcd(a));
    CHECK(shows(a, "Set Mo/Dy/Year"), "memory not lost with the module out");
    CHECK(np_state_restore(a, state), "state restore");
    remove(state);
    CHECK(np_hp75_ram_module(a), "the state did not keep the memory module");
    settle(a, 1);
    type(a, "\x1b");
    type(a, "DISP MEM\n");
    printf("MEM, restored [%s]\n", lcd(a));
    CHECK(strtol(lcd(a), NULL, 10) == after, "MEM after restoring: [%s]", lcd(a));
    type(a, "\x1b");
  }
  /* The Large Screen (a face with "terminal COLS ROWS"): the HP-92198 on
     the HP-75's loop, its screen in the display rectangle, kept in the
     saved state. */
  if (a->kml->terminal_cols > 0) {
    const np_ilvideo *v = capricorn_video(a->sim);
    CHECK(v, "the Large Screen face put no video interface on the loop");
    type(a, "\x1b");
    type(a, "ASSIGN IO\n");
    run(a, 2);
    printf("ASSIGN IO, Large Screen [%s]\n", lcd(a));
    CHECK(shows(a, "Device # 1"), "ASSIGN IO did not find the Large Screen");
    type(a, "TV\n");
    type(a, "DISPLAY IS ':TV'\n");
    type(a, "DISP 6*7\n");
    run(a, 1);
    CHECK(v && screen_has(&v->screen, " 42"), "DISP 6*7 is not on the Large Screen");
    /* painted: the monitor's ink in the glass */
    np_render(a);
    kml_t *k = a->kml;
    int lit = 0;
    for (int y = k->display_offset.y; y < k->display_offset.y + k->display_size.height; y++)
      for (int x = k->display_offset.x; x < k->display_offset.x + k->display_size.width; x++)
        if ((a->pixels[y * a->width + x] & 0xffffff) == 0xe7dcc2) lit++;
    printf("Large Screen: %d ink pixels\n", lit);
    CHECK(lit > 50, "the Large Screen is not painted");
    char state[] = "/tmp/np-hp75-screen-XXXXXX";
    int fd = mkstemp(state);
    if (fd >= 0) close(fd);
    CHECK(np_state_save(a, state), "state save");
    type(a, "DISP \"AFTER\"\n");
    run(a, 1);
    CHECK(v && screen_has(&v->screen, "AFTER"), "DISP \"AFTER\" is not on the screen");
    CHECK(np_state_restore(a, state), "state restore");
    v = capricorn_video(a->sim);
    CHECK(v && screen_has(&v->screen, " 42") && !screen_has(&v->screen, "AFTER"),
          "the restored Large Screen is not the saved one");
    remove(state);
    settle(a, 1);
    type(a, "DISP 2*4\n");
    run(a, 1);
    CHECK(v && screen_has(&v->screen, " 8"), "the restored Large Screen does not take output");
    for (int r = 0; v && r < 8; r++)
      printf("  screen |%.40s|\n", (const char *)TerminalRow(&v->screen, r));
    /* Roman-8 (ESC j): 161 is A grave (src/ilvideo/roman8_glyphs.h), drawn
       on the glass, not as inverse video */
    type(a, "DISP CHR$(27)&\"j\"&CHR$(161)&CHR$(161)\n");
    run(a, 1);
    int found_r = -1, found_c = -1;
    for (int r = 0; v && r < v->screen.rows && found_r < 0; r++)
      for (int c = 0; c < v->screen.cols; c++)
        if (TerminalRow(&v->screen, r)[c] == 161) { found_r = r; found_c = c; break; }
    CHECK(v && v->screen.roman8, "ESC j did not select Roman-8");
    CHECK(found_r >= 0, "CHR$(161) is not on the screen");
    if (found_r >= 0) {
      np_render(a);
      int x0 = k->display_offset.x + found_c * k->display_size.width / k->terminal_cols;
      int x1 = k->display_offset.x + (found_c + 1) * k->display_size.width / k->terminal_cols;
      int y0 = k->display_offset.y + found_r * k->display_size.height / k->terminal_rows;
      int y1 = k->display_offset.y + (found_r + 1) * k->display_size.height / k->terminal_rows;
      int ink = 0, glass = 0;
      for (int y = y0; y < y1; y++)
        for (int x = x0; x < x1; x++) {
          uint32_t px = a->pixels[y * a->width + x] & 0xffffff;
          ink += px == 0xe7dcc2;
          glass += px == 0x191a1e;
        }
      printf("Roman-8 161 at %d,%d: %d ink, %d glass pixels\n", found_c, found_r, ink, glass);
      CHECK(ink > 8 && glass > ink, "Roman-8 161 not drawn as A grave on the glass");
    }
    type(a, "DISP CHR$(27)&\"k\"\n");
    run(a, 1);
    CHECK(v && !v->screen.roman8, "ESC k did not leave Roman-8");
    /* Roman-8 again for the frame (argv[2]) */
    type(a, "DISP CHR$(27)&\"j\"&\"Roman-8:\"&CHR$(161)&CHR$(181)&CHR$(204)&CHR$(206)&CHR$(222)\n");
    run(a, 1);    /* the grid sizes (np_hp75_screen_sizes) and the key hints: the video
       interface gets the rows left above them and the HP-75's line */
    int fc, fr;
    np_hp75_screen_size(a, &fc, &fr);
    CHECK(fc == k->terminal_cols && fr == k->terminal_rows, "the face's grid at the start");
    /* the menus offer the sizes only, 80 x 25 the default: the face's own
       ("The Face's Grid" was 80 x 25 under another name) */
    CHECK(np_hp75_screen_choice(a) == NP_HP75_SCREEN_SIZE_DEFAULT + 1 &&
          np_hp75_screen_sizes[NP_HP75_SCREEN_SIZE_DEFAULT].cols == fc &&
          np_hp75_screen_sizes[NP_HP75_SCREEN_SIZE_DEFAULT].rows == fr,
          "the face's grid is not the default size (choice %d)", np_hp75_screen_choice(a));
    for (unsigned i = 0; i < np_hp75_screen_size_count; i++) {
      np_hp75_size z = np_hp75_screen_sizes[i];
      CHECK(np_hp75_set_screen_size(a, z.cols, z.rows), "size %dx%d refused", z.cols, z.rows);
      v = capricorn_video(a->sim);
      CHECK(v && v->screen.cols == z.cols && v->screen.rows == z.rows - 1,
            "%dx%d: the video interface has %dx%d", z.cols, z.rows, v ? v->screen.cols : 0,
            v ? v->screen.rows : 0);
      CHECK(np_hp75_screen_choice(a) == (int)i + 1, "%dx%d: choice %d", z.cols, z.rows,
            np_hp75_screen_choice(a));
    }
    np_hp75_size z = np_hp75_screen_sizes[NP_HP75_SCREEN_SIZE_DEFAULT];
    CHECK(np_hp75_set_screen_size(a, z.cols, z.rows) && a->hp75_cols == 0,
          "the default size is not kept as the face's grid");
    CHECK(!np_hp75_set_screen_size(a, 81, 50), "an unknown size taken");
    CHECK(np_hp75_set_screen_size(a, 0, 0), "back to the face's grid");
    np_hp75_set_key_hints(a, true);
    v = capricorn_video(a->sim);
    CHECK(v && v->screen.rows == k->terminal_rows - 3, "hints: %d video rows", v ? v->screen.rows : 0);
    type(a, "DISP 2+3\n");
    run(a, 1);
    CHECK(v && screen_has(&v->screen, " 5"), "the screen takes output with the hints shown");
    np_render(a);
    int hint_ink = 0;
    int hy0 = k->display_offset.y + (k->terminal_rows - 3) * k->display_size.height / k->terminal_rows;
    int hy1 = k->display_offset.y + (k->terminal_rows - 1) * k->display_size.height / k->terminal_rows;
    for (int y = hy0; y < hy1; y++)
      for (int x = k->display_offset.x; x < k->display_offset.x + k->display_size.width; x++) {
        uint32_t px = a->pixels[y * a->width + x] & 0xffffff;
        if (px != 0x191a1e) hint_ink++;
      }
    printf("key hints: %d lit pixels in their rows\n", hint_ink);
    CHECK(hint_ink > 500, "the key hints are not drawn");
    /* the saved state keeps the grid and the hints: 80x43 with hints, saved,
       then the face's grid without; the restore brings 80x43 and hints back */
    CHECK(np_hp75_set_screen_size(a, 80, 43), "80x43");
    char grid_state[] = "/tmp/np-hp75-grid-XXXXXX";
    int gfd = mkstemp(grid_state);
    if (gfd >= 0) close(gfd);
    CHECK(np_state_save(a, grid_state), "state save");
    np_hp75_set_key_hints(a, false);
    CHECK(np_hp75_set_screen_size(a, 0, 0), "the face's grid");
    CHECK(np_state_restore(a, grid_state), "state restore");
    remove(grid_state);
    settle(a, 1);
    np_render(a);
    np_hp75_screen_size(a, &fc, &fr);
    printf("restored grid %dx%d, hints %d\n", fc, fr, np_hp75_key_hints(a));
    CHECK(fc == 80 && fr == 43 && np_hp75_key_hints(a), "the restore lost the grid or the hints");
    np_hp75_set_key_hints(a, false);
    CHECK(np_hp75_set_screen_size(a, 0, 0), "the face's grid");
  }
  /* HP-IL to the outside through Nonpareil+'s transport (native/hpil.c),
     the path of the TCP and PIL-Box links: an emulated HP-92198 out there.
     (On the Large Screen face its display is on the loop too; the default
     face's run covers this.) */
  CHECK(a->hpil_chip, "no HP-IL chip for the HP-75");
  CHECK(np_capabilities(a) & NP_CAP_HPIL, "HP-IL not offered for the HP-75");
  if (a->hpil_chip && a->kml->terminal_cols <= 0) {
    np_ilvideo_init(&outside, 80, 24);
    np_hpil_transport(a->hpil_chip, loop_send, NULL);
    CHECK(np_hpil_transport_owned(a->hpil_chip, loop_send, NULL), "transport not attached");
    loop_attached = true;
    type(a, "\x1b");
    type(a, "ASSIGN IO\n");
    run(a, 2);
    printf("ASSIGN IO, outside loop [%s] frames %u\n", lcd(a), out_frames);
    CHECK(shows(a, "Device # 1"), "ASSIGN IO did not find the device outside");
    type(a, "TV\n");
    type(a, "DISPLAY IS ':TV'\n");
    type(a, "DISP 5*5\n");
    run(a, 2);
    char row[81] = "";
    bool found = false;
    for (int r = 0; r < outside.screen.rows && !found; r++) {
      memcpy(row, TerminalRow(&outside.screen, r), 80);
      found = strstr(row, " 25") != NULL;
    }
    printf("outside screen row 0 [%.40s] frames %u\n", (const char *)TerminalRow(&outside.screen, 0), out_frames);
    CHECK(found, "DISP 5*5 did not reach the display outside");
    type(a, "DISPLAY IS *\n");
    run(a, 1);
    np_hp75_load_set lex;
    char why[300];
    CHECK(np_hp75_load_read_file(NP_SOURCE_DIR "/pacs/programs-hp75-lex/INSTALL.75", &lex, why, sizeof why) &&
          np_hp75_load(a, &lex, NULL, why, sizeof why) < 0 && strstr(why, "HP-IL link"),
          "Load Program while the loop goes outside: %s", why);
    np_hp75_load_free(&lex);
    np_hpil_transport(a->hpil_chip, NULL, NULL);
    loop_attached = false;
    CHECK(!np_hpil_in_transfer(a->hpil_chip), "a frame still in transfer after detaching");
    type(a, "\x1b");
    type(a, "DISP 2+3\n");
    CHECK(shows(a, " 5"), "the HP-75 after the loop was detached [%s]", lcd(a));
  }
  if (argc > 2) {
    np_render(a);
    FILE *f = fopen(argv[2], "wb");
    if (f) {
      fprintf(f, "P6\n%d %d\n255\n", a->width, a->height);
      for (int i = 0; i < a->width * a->height; i++) {
        uint32_t c = a->pixels[i];
        unsigned char rgb[3] = {c >> 16, c >> 8, c};
        fwrite(rgb, 1, 3, f);
      }
      fclose(f);
    }
  }
  /* The collapsed screen has the same video device and loop as the
     large one. Exercise each device topology once. */
  if (a->kml->button_count > 0) {
    check_hpil_devices(a);
    check_load_program(a);
    check_pod(a);
  }
  check_rom_overlay(a, "FORMAT75.BIN", "Text Formatter", "75/text-formatter");
  check_rom_overlay(a, "VISICALC.BIN", "VisiCalc", "75/visicalc");
  check_rom_overlay(a, HP75_DIAGNOSTIC_ROM, "Diagnostic ROM", "75/diagnostic");
  check_card_overlays(a);
  if (!a->kml->terminal_cols)
    check_appointment_beeps(a);
  np_close(a);
  check_host_clock(argv[1]);
  check_variant_switch(argv[1]);
  if (!failures) puts("OK");
  return failures ? 1 : 0;
}
