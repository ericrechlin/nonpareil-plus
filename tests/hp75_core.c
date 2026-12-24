/* SPDX-License-Identifier: GPL-2.0-or-later
 *
 * HP-75C core tests: ROM checksums, boot to the prompt, BASIC, keyboard
 * paths, state round trip. HP75_ROM_DIR names the ROM folder (roms/hp75,
 * as CTest gives it). Without it the test is skipped (exit 77).
 */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "hp75/hp75.h"
#include "ilvideo/ilvideo.h"

static int failures, checks;
#define CHECK(c, ...)                                                          \
  do {                                                                         \
    checks++;                                                                  \
    if (!(c)) {                                                                \
      failures++;                                                              \
      fprintf(stderr, "FAIL %s:%d: ", __FILE__, __LINE__);                     \
      fprintf(stderr, __VA_ARGS__);                                            \
      fputc('\n', stderr);                                                     \
    }                                                                          \
  } while (0)

static uint8_t *slurp(const char *dir, const char *name, size_t *len)
{
  char path[1024];
  snprintf(path, sizeof path, "%s/%s", dir, name);
  FILE *f = fopen(path, "rb");
  if (!f)
    return NULL;
  fseek(f, 0, SEEK_END);
  long n = ftell(f);
  fseek(f, 0, SEEK_SET);
  uint8_t *b = malloc(n > 0 ? (size_t)n : 1);
  if (fread(b, 1, (size_t)n, f) != (size_t)n) {
    free(b);
    fclose(f);
    return NULL;
  }
  fclose(f);
  *len = (size_t)n;
  return b;
}

/* About real time: 20 ms slices. */
static void run(hp75_t *m, double seconds)
{
  for (double t = 0; t < seconds; t += 0.02)
    if (!hp75_run_slice(m, 4000, 0.02))
      break;
}

static void run_until_idle(hp75_t *m, double max)
{
  for (double t = 0; t < max; t += 0.02) {
    if (!hp75_run_slice(m, 4000, 0.02))
      break;
    if (m->light_sleep && !hp75_key_pending(m))
      break;
  }
}

static void show(hp75_t *m, const char *what, hp75_display_t *d)
{
  hp75_get_display(m, d);
  char wide[200];
  int c;
  hp75_get_wide_line(m, wide, sizeof wide, &c);
  printf("%-14s LCD [%s] cur %d ann %02x | line [%.40s] win %d\n", what,
         d->lcd, d->cursor, d->annunciators, wide, d->window);
}

static void type(hp75_t *m, const char *s)
{
  for (; *s; s++) {
    hp75_key(m, (unsigned char)(*s == '\n' ? 13 : *s));
    run_until_idle(m, 5);
  }
}

/* An HP-92198 video interface (src/ilvideo) on the HP-75's loop. */
static np_ilvideo video;
static int video_frame(void *ref, int frame)
{
  return np_ilvideo_frame(ref, (uint16_t)frame);
}

static bool screen_has(const char *text)
{
  for (int r = 0; r < video.screen.rows; r++) {
    char row[TERMINAL_MAX_COLS + 1];
    memcpy(row, TerminalRow(&video.screen, r), (size_t)video.screen.cols);
    row[video.screen.cols] = 0;
    if (strstr(row, text))
      return true;
  }
  return false;
}

static void enter(hp75_t *m, const char *line)
{
  type(m, line);
  hp75_key(m, 13);
  run(m, 3.0);
}

static bool lcd_has(hp75_t *m, const char *text)
{
  hp75_display_t d;
  hp75_get_display(m, &d);
  return strstr(d.lcd, text) != NULL;
}

static void check_decimal_add(hp75_t *m)
{
  static const uint8_t program[] = {
    0x99,                       /* BCD */
    0x78, 0xcb, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, /* ADM R70,=0 */
    0x79, 0xca, 0x01,           /* ADB R71,=1 */
    0x7e, 0xcb, 0x01, 0x00      /* ADM R76,=1 */
  };
  static const uint8_t start[] = {0xee, 0xcc, 0xaa, 0x22, 0x44, 0x66, 0x99, 0x00};
  static const uint8_t expected[] = {0x66, 0x44, 0x22, 0x22, 0x44, 0x66, 0x99, 0x00};
  for (unsigned i = 0; i < sizeof program; i++)
    hp75_poke(m, 0x8000 + i, program[i]);
  memcpy(m->regCPU.byt + 070, start, sizeof start);
  m->regCPU.reg.pc = 0x8000;
  hp75_execute(m, 3);
  CHECK(memcmp(m->regCPU.byt + 070, expected, sizeof expected) == 0,
        "decimal ADM must correct each destination digit before carrying");
  m->regCPU.byt[071] = 0xae;
  hp75_execute(m, 2);
  CHECK(m->regCPU.byt[071] == 0x27, "decimal ADB AE + 1: got %02X", m->regCPU.byt[071]);
  hp75_execute(m, 2);
  CHECK(m->regCPU.byt[076] == 0 && m->regCPU.byt[077] == 1,
        "decimal ADM must still carry across valid packed decimal bytes");
}

static void check_hpil_interrupt(hp75_t *m)
{
  const unsigned resume = 0x8020;
  const unsigned stack = 0x8000;
  unsigned vector = hp75_peek(m, 6) | (unsigned)hp75_peek(m, 7) << 8;
  m->regCPU.reg.pc = resume;
  m->regCPU.reg.sp = stack;
  m->fintr = 0;
  m->light_sleep = true;
  hp75_hpil_wr(m, 0, 0xf0); /* talker/listener scope mode */
  hp75_hpil_wr(m, 1, 0xa4); /* RDY frame, request interrupt on FRAV */
  hp75_hpil_wr(m, 2, 0x40); /* send 540H round the virtual loop */
  CHECK(!hp75_slice_begin(m, 0) && m->regCPU.reg.pc == resume,
        "HP-IL request must respect global interrupt disable");
  m->fintr = 1;
  CHECK(hp75_slice_begin(m, 0) && m->regCPU.reg.pc == vector &&
        m->regCPU.reg.sp == stack + 2 &&
        hp75_peek(m, stack) == (resume & 255) && hp75_peek(m, stack + 1) == (resume >> 8),
        "HP-IL FRAV interrupt must wake the CPU and use vector 6");
  CHECK(hp75_hpil_rd(m, 2) == 0x40, "HP-IL interrupt preserves the received frame");
  m->light_sleep = true;
  CHECK(!hp75_slice_begin(m, 0), "reading HP-IL data must clear its interrupt");
  hp75_hpil_wr(m, 2, 0x42);
  CHECK(hp75_slice_begin(m, 0) && m->regCPU.reg.pc == vector &&
        hp75_hpil_rd(m, 2) == 0x42,
        "reading HP-IL data must preserve the FRAV enable for the next frame");
}

/* ATTN behind keys typed while the ROM does not take them. */
static void quick(hp75_t *m, const char *s, double gap)
{
  for (; *s; s++) {
    hp75_key(m, (unsigned char)(*s == '\n' ? 13 : *s));
    run(m, gap);
  }
}

static const char *line_of(hp75_t *m)
{
  static char wide[200];
  int c;
  hp75_get_wide_line(m, wide, sizeof wide, &c);
  for (size_t n = strlen(wide); n && wide[n - 1] == ' ';)
    wide[--n] = 0;
  return wide;
}

/* What the line shows for V after ATTN, CLR. */
static double value(hp75_t *m)
{
  hp75_key(m, 0x80);
  run(m, 1.0);
  hp75_key(m, 0x8b);
  run(m, 0.5);
  quick(m, "v\n", 0.2);
  run(m, 1.0);
  return atof(line_of(m));
}

static void check_attn(hp75_t *m)
{
  static const char *const programs[] = {
    "v=v+1 @ goto 10", "for i=1 to 9999 @ next i @ goto 10",
    "wait 30 @ goto 10", "beep 440,30 @ goto 10", "k$=key$ @ goto 10",
    "disp 'x'; @ goto 10", "cat all @ goto 10", "input a @ goto 10"
  };
  static const int counts[] = {0, 1, 2, 3, 5, 60, 70};
  static const char *const ways[] = {"keyboard", "clicks", "clicks, then keyboard", "keyboard, then click"};
  size_t n = hp75_state_size(m);
  uint8_t *clean = malloc(n), *running = malloc(n);
  hp75_state_save(m, clean, n);
  for (unsigned p = 0; p < sizeof programs / sizeof *programs; p++) {
    char enter10[80];
    snprintf(enter10, sizeof enter10, "10 %s\n", programs[p]);
    CHECK(hp75_state_load(m, clean, n), "state load");
    m->keyq_head = m->keyq_tail = 0;
    quick(m, "5 v=0\n", 0.2);
    run(m, 1.0);
    quick(m, enter10, 0.2);
    run(m, 1.0);
    quick(m, "run\n", 0.2);
    run(m, 1.5);
    hp75_state_save(m, running, n);
    for (unsigned way = 0; way < 4; way++)
      for (unsigned c = 0; c < sizeof counts / sizeof *counts; c++)
        for (int twice = 0; twice < 2; twice++) {
          CHECK(hp75_state_load(m, running, n), "state load");
          m->keyq_head = m->keyq_tail = 0;
          for (int k = 0; k < counts[c]; k++) {
            if (way == 1 || way == 2)
              hp75_phys_key(m, 0x23, false, false); /* 4 */
            else
              hp75_key(m, 'a' + k % 26);
            if (counts[c] < 10)
              run(m, 0.1);
          }
          for (int k = 0; k <= twice; k++) {
            if (way == 1 || way == 3)
              hp75_phys_key(m, 0x70, false, false);
            else
              hp75_key(m, 0x80);
            run(m, 1.0);
          }
          /* KEY$ and DISP take the keys, one after the other */
          for (int i = 0; i < 40 && hp75_key_pending(m); i++)
            run(m, 0.1);
          run(m, 1.0);
          CHECK(!hp75_key_pending(m), "%s, %d keys by %s, ATTN %d: keys still waiting",
                programs[p], counts[c], ways[way], twice + 1);
          quick(m, "7", 0.5);
          const char *end = strrchr(line_of(m), '>');
          CHECK(end && !strcmp(end, ">7"), "%s, %d keys by %s, ATTN %d, 7: [%s]",
                programs[p], counts[c], ways[way], twice + 1, line_of(m));
        }
  }

  /* the stopped program goes on with CONT */
  CHECK(hp75_state_load(m, clean, n), "state load");
  m->keyq_head = m->keyq_tail = 0;
  quick(m, "5 v=0\n", 0.2);
  run(m, 1.0);
  quick(m, "10 v=v+1 @ goto 10\n", 0.2);
  run(m, 1.0);
  quick(m, "run\n", 0.2);
  run(m, 1.0);
  quick(m, "abc", 0.1);
  double first = value(m);
  quick(m, "cont\n", 0.2);
  run(m, 1.0);
  quick(m, "abc", 0.1);
  double second = value(m);
  printf("CONT: V %.0f, then %.0f\n", first, second);
  CHECK(first > 0 && second > first, "CONT after ATTN: V %.0f, then %.0f", first, second);

  /* at the prompt RTN goes before ATTN; an ATTN within about 0.1 s stops the
     line itself, as the ROM has it */
  static const double gaps[] = {0, 0.02, 0.04, 0.06, 0.1, 0.2};
  for (unsigned g = 0; g < sizeof gaps / sizeof *gaps; g++) {
    CHECK(hp75_state_load(m, clean, n), "state load");
    m->keyq_head = m->keyq_tail = 0;
    quick(m, "v=42\n", gaps[g]);
    hp75_key(m, 0x80);
    run(m, 1.0);
    double v = value(m);
    printf("v=42 RTN ATTN, %.0f ms apart: V %.0f\n", gaps[g] * 1000, v);
    CHECK(gaps[g] < 0.2 || v == 42, "v=42 RTN ATTN, %.0f ms apart: V %.0f", gaps[g] * 1000, v);
  }
  CHECK(hp75_state_load(m, clean, n), "state load");
  m->keyq_head = m->keyq_tail = 0;
  free(clean);
  free(running);
}

int main(void)
{
  const char *dir = getenv("HP75_ROM_DIR");
  if (!dir) {
    printf("SKIP: set HP75_ROM_DIR to the HP-75 ROM folder\n");
    return 77;
  }
  size_t len, alen, mlen;
  uint8_t *sys = slurp(dir, "SYSROM_D.BIN", &len);
  if (!sys) {
    printf("SKIP: no SYSROM_D.BIN in %s\n", dir);
    return 77;
  }
  uint8_t *alt = slurp(dir, "ALTROM1D.BIN", &alen);
  uint8_t *mel = slurp(dir, "MELROM_D.BIN", &mlen);

  hp75_t *m = hp75_new();
  char err[200], rep[1000];
  CHECK(hp75_load_sysrom(m, sys, len, NULL, 0, err, sizeof err), "%s", err);
  if (alt)
    CHECK(hp75_add_module(m, 0, 'O', "ALTROM1D.BIN", alt, alen, err,
                          sizeof err), "%s", err);
  if (mel)
    CHECK(hp75_add_module(m, 0, 'O', "MELROM_D.BIN", mel, mlen, err,
                          sizeof err), "%s", err);
  hp75_map_modules(m);

  int bad = hp75_check_roms(m, rep, sizeof rep);
  printf("%s", rep);
  CHECK(bad == 0, "ROM checksums: %d bad chunks", bad);

  hp75_cold_start(m);
  check_decimal_add(m);
  check_hpil_interrupt(m);
  hp75_cold_start(m);
  hp75_set_clock(m, 2026, 12, 9, 12, 0, 0);
  hp75_display_t d;
  run(m, 3.0);
  show(m, "boot", &d);
  printf("instructions %llu pc %04X sleep %d/%d\n",
         (unsigned long long)m->instructions, m->regCPU.reg.pc,
         m->light_sleep, m->deep_sleep);
  CHECK(!m->deep_sleep, "deep sleep after boot");

  /* a cold start asks for the date and time, then gives the prompt */
  CHECK(lcd_has(m, "Set Mo/Dy/Year"), "no clock prompt after a cold start");
  type(m, "12092026120000\n");
  run_until_idle(m, 5);
  show(m, "time mode", &d);
  CHECK(lcd_has(m, "WED 12/09/2026"), "clock not set to WED 12/09/2026");
  hp75_key(m, 0x83); /* EDIT leaves TIME mode for the BASIC prompt */
  run_until_idle(m, 5);
  show(m, "clock set", &d);
  CHECK(d.lcd[0] == '>', "no prompt after setting the clock: [%s]", d.lcd);

  type(m, "DISP 1+1\n");
  run_until_idle(m, 5);
  show(m, "disp 1+1", &d);
  CHECK(lcd_has(m, "2"), "DISP 1+1 did not show 2");

  type(m, "10 DISP 1+1\n");
  run_until_idle(m, 5);
  show(m, "line 10", &d);
  CHECK(d.lcd[0] == '>' && !lcd_has(m, "2"), "entering line 10: [%s]", d.lcd);
  type(m, "RUN\n");
  run_until_idle(m, 10);
  show(m, "run", &d);
  CHECK(d.lcd[0] == '2' || lcd_has(m, " 2"), "RUN did not show 2: [%s]",
        d.lcd);

  /* the physical keyboard path through the ROM's KEYSRV:
     3 * 4 RTN -> 12 (keymap.md codes) */
  hp75_key(m, 0x80); /* ATTN */
  run_until_idle(m, 5);
  hp75_key(m, 0x8b); /* CLR */
  run_until_idle(m, 5);
  int seq[] = {0x6B, 0x23, 0x67, 0x17};
  for (int i = 0; i < 4; i++) {
    hp75_phys_key(m, seq[i], false, false);
    run_until_idle(m, 5);
  }
  show(m, "phys 3*4", &d);
  CHECK(lcd_has(m, "12"), "3*4 on the physical keys did not show 12");

  hp75_key(m, 0x80); /* ATTN */
  run_until_idle(m, 5);
  hp75_key(m, 0x8b); /* CLR */
  run_until_idle(m, 5);
  check_attn(m);

  /* HP-IL with an emulated device: the HP-92198 video interface (the Large
     Screen). ASSIGN IO finds it and asks for its code; DISPLAY IS sends the
     display to it. */
  np_ilvideo_init(&video, 80, 24);
  hp75_hpil_add_device(m, true, video_frame, &video);
  hp75_key(m, 0x80); /* ATTN */
  run_until_idle(m, 5);
  enter(m, "ASSIGN IO");
  show(m, "assign io", &d);
  CHECK(lcd_has(m, "Device # 1"), "ASSIGN IO did not find the video interface");
  CHECK(video.addr == 0x81, "the video interface took address %02x", video.addr);
  enter(m, "TV");
  enter(m, "DISPLAY IS ':TV'");
  enter(m, "DISP 7*6");
  show(m, "on the screen", &d);
  CHECK(screen_has(">DISP 7*6") && screen_has(" 42"), "DISP 7*6 is not on the screen");
  enter(m, "20 DISP \"HELLO\"");
  enter(m, "RUN 20");
  CHECK(screen_has("HELLO"), "RUN's output is not on the screen");
  for (int r = 0; r < 6; r++)
    printf("  screen |%.40s|\n", (const char *)TerminalRow(&video.screen, r));
  enter(m, "DISPLAY IS *");
  hp75_hpil_clear_devices(m);

  /* state round trip */
  size_t n = hp75_state_size(m);
  uint8_t *st = malloc(n);
  CHECK(hp75_state_save(m, st, n) == n, "state save");
  hp75_t *m2 = hp75_new();
  hp75_load_sysrom(m2, sys, len, NULL, 0, err, sizeof err);
  if (alt)
    hp75_add_module(m2, 0, 'O', "ALTROM1D.BIN", alt, alen, err, sizeof err);
  if (mel)
    hp75_add_module(m2, 0, 'O', "MELROM_D.BIN", mel, mlen, err, sizeof err);
  hp75_map_modules(m2);
  CHECK(hp75_state_load(m2, st, n), "state load");
  type(m2, "DISP 6*7\n");
  run_until_idle(m2, 5);
  show(m2, "restored", &d);
  CHECK(lcd_has(m2, "42"), "restored machine did not compute 6*7");
  CHECK(!hp75_state_load(m2, st, n - 1), "truncated state accepted");

  hp75_free(m2);
  hp75_free(m);
  free(st);
  free(sys);
  free(alt);
  free(mel);
  printf("%d of %d checks passed\n", checks - failures, checks);
  printf(failures ? "FAILED (%d)\n" : "OK\n", failures);
  return failures ? 1 : 0;
}
