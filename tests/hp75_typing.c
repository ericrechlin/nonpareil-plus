/* SPDX-License-Identifier: GPL-2.0-or-later */
/* The HP-75C gets keys as far apart as they were typed. Its ROM drops a key
   that comes while it works on a line; a host that stood still for a moment
   hands over keys at once that were typed apart (np_input_time says when). So
   every row is played twice, on a host that runs evenly and on one that
   stands still from the first key to after the last, and must end the same:
   what the ROM drops at normal speed is dropped, and nothing else is.
   Usage: np-hp75-typing-test 75c.kml [PART PARTS] */
#include "app.h"
#include "debug.h"
#include "proc_capricorn.h"
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#define FRAME 0.016
enum { ATTN = 27, RTN = 13, CLR = 0x1006 };
typedef struct { double at; int key; bool click, down; } event;
static const char *kml;
static int failures, part, parts = 1, turn;   /* PART of PARTS: each check that opens its own HP-75 */
static bool mine(void) { return turn++ % parts == part; }

static void check(bool ok, const char *format, const char *what, double number, const char *shown) {
  printf("%-4s ", ok ? "ok" : "FAIL");
  printf(format, what, number);
  printf(" [%s]\n", shown);
  failures += !ok;
}
static void settle(np_app *a, double s) { for (double t = 0; t < s; t += FRAME) np_tick(a, FRAME); }
static void tap(np_app *a, int k) {
  np_key_identity(a, k, k, true); settle(a, 0.1);
  np_key_identity(a, k, k, false); settle(a, 0.3);
}
static void type(np_app *a, const char *s) { for (; *s; s++) tap(a, *s); }
static void enter(np_app *a, const char *line) { type(a, line); tap(a, RTN); settle(a, 1.5); }
static np_app *open75(void) {
  np_app *a = np_open(kml);
  if (!a) { printf("FAIL cannot open %s\n", kml); failures++; return NULL; }
  settle(a, 2); tap(a, ATTN); settle(a, 1.5); tap(a, CLR); settle(a, 1);
  return a;
}
static const char *shown(np_app *a) {
  static char text[2][24]; static int which;
  char *t = text[which ^= 1];
  snprintf(t, sizeof text[0], "%.20s", np_display_text(a));
  for (size_t n = strlen(t); n && t[n - 1] == ' ';) t[--n] = 0;
  return t;
}
static bool running(np_app *a) {   /* a BASIC program: it never lets the HP-75 sleep */
  hp75_t *m = capricorn_machine(a->sim);
  for (int i = 0; i < 300; i++) { np_tick(a, FRAME); if (m->light_sleep || m->deep_sleep) return false; }
  return true;
}
static void send(np_app *a, const event *e, double zero) {
  if (e->down && zero > 0) np_input_time(a, zero + e->at);
  if (!e->click) { np_key_identity(a, 0x10000 + e->key, e->key, e->down); return; }
  for (int i = 0; e->down && i < KML_MAX_BUTTON; i++) {
    kml_button_t *b = a->kml->button[i];
    if (!b || b->user_keycode != e->key) continue;
    np_pointer_id(a, 0, b->offset.x + b->size.width / 2, b->offset.y + b->size.height / 2, true);
    return;
  }
  np_pointer_id(a, 0, 0, 0, false);
}
/* Plays the events. Even host: a frame every FRAME, no time stamps, as the
   program always had it. Else the host stands still until `stop` seconds, then
   hands over all that came meanwhile and goes on. */
static void play(np_app *a, const event *e, unsigned n, double stop) {
  unsigned i = 0;
  double now = 0;
  if (stop > 0) now = stop;
  while (i < n) {
    while (i < n && e[i].at <= now) send(a, &e[i++], stop > 0 ? 5000 : 0);
    np_tick(a, stop > 0 && now == stop ? stop : FRAME);
    now += FRAME;
  }
}
static unsigned press(event *e, unsigned n, double at, int key, bool click) {
  e[n] = (event){at, key, click, true};
  e[n + 1] = (event){at + 0.04, key, click, false};
  return n + 2;
}

/* LINE, then FIRST and the digits 7 and (when SECOND) 8 after it. */
static void row(const char *line, int first, bool click, double gap, double second, double speed, bool debugger) {
  static const int face_7 = 0x69, face_8 = 0x65;
  char end[2][24];
  for (int still = 0; still < 2; still++) {
    np_app *a = open75();
    if (!a) return;
    type(a, line);
    settle(a, 0.5);
    np_set_speed(a, speed);
    if (debugger) sim_set_breakpoint(a->sim, 0x7ffe);
    event e[6];
    unsigned n = press(e, 0, 0, click ? first == RTN ? 0x17 : first == CLR ? 0x0b : 0x70 : first, click);
    n = press(e, n, gap, click ? face_7 : '7', click);
    if (second > 0) n = press(e, n, gap + second, click ? face_8 : '8', click);
    play(a, e, n, still ? gap + second + 0.3 : 0);
    settle(a, 4 / (speed > 0 && speed < 1 ? speed : 1));
    snprintf(end[still], sizeof end[still], "%s", shown(a));
    np_close(a);
  }
  /* an entry in a catalog shows a time of day: its name is enough */
  char what[200], both[64];
  snprintf(what, sizeof what, "%s %s after %s%s%s%s%s", click ? "click" : "key", second > 0 ? "7, 8" : "7",
           line, *line ? " " : "", first == RTN ? "RTN" : first == CLR ? "CLR" : "ATTN",
           debugger ? ", debugger" : "", speed == 0.25 ? ", quarter speed" : "");
  snprintf(both, sizeof both, "%s] [%s", end[0], end[1]);
  check(!strncmp(end[0], end[1], 8), "%s, %.0f ms: even host and one that stood still", what, gap * 1000, both);
}

static void attn(double stop) {
  np_app *a = open75();
  if (!a) return;
  enter(a, "10 goto 10"); type(a, "run"); tap(a, RTN); settle(a, 1);
  event e[12];
  unsigned n = 0;
  for (int i = 0; i < 5; i++) n = press(e, n, stop * i / 6, 'a' + i, false);
  n = press(e, n, stop * 5 / 6, ATTN, false);
  play(a, e, n, stop);
  double late = 0;
  while (hp75_key_pending(capricorn_machine(a->sim)) && late < 60) { np_tick(a, FRAME); late += FRAME; }
  check(late <= stop + 0.1, "%s %.0f s with five keys and ATTN typed: ATTN's delay is no longer", "a stop of", stop, shown(a));
  printf("     delay %.2f s\n", late);
  check(!running(a), "%s %.0f s: ATTN has stopped the program", "a stop of", stop, shown(a));
  np_close(a);
}
/* Keys typed while a program runs, then ATTN, on an even host. */
static void attn_behind(unsigned keys, bool click) {
  np_app *a = open75();
  if (!a) return;
  enter(a, "10 goto 10"); type(a, "run"); tap(a, RTN); settle(a, 1);
  event e[12];
  unsigned n = 0;
  for (unsigned i = 0; i < keys; i++) n = press(e, n, 0.2 * i, 'a' + (int)i, false);
  n = press(e, n, 0.2 * keys, click ? 0x70 : ATTN, click);
  play(a, e, n, 0);
  check(!running(a), "ATTN by %s after %.0f keys typed while a program runs: stopped", click ? "click" : "key", keys, shown(a));
  tap(a, '7');
  check(!strcmp(shown(a), ">7"), "ATTN by %s after %.0f keys: an empty line for the next key", click ? "click" : "key", keys, shown(a));
  np_close(a);
}
static void attn_after_run(double gap) {
  int stopped[2] = {0, 0};
  for (int still = 0; still < 2; still++)
    for (int i = 0; i < 5; i++) {
      np_app *a = open75();
      if (!a) return;
      enter(a, "10 goto 10"); type(a, "run"); settle(a, 0.5 + 0.003 * i);
      event e[4];
      unsigned n = press(e, 0, 0, RTN, false);
      n = press(e, n, gap, ATTN, false);
      play(a, e, n, still ? gap + 0.3 : 0);
      stopped[still] += !running(a);
      np_close(a);
    }
  char both[32];
  snprintf(both, sizeof both, "%d, %d of 5", stopped[0], stopped[1]);
  check(stopped[0] == stopped[1], "%s, %.0f ms: programs stopped, even host and one that stood still", "ATTN after RUN", gap * 1000, both);
}

static void off(void) {
  for (int again = 0; again < 2; again++)
    for (int still = 0; still < 2; still++) {
      np_app *a = open75();
      if (!a) return;
      type(a, "bye"); settle(a, 0.5);
      event e[8];
      unsigned n = press(e, 0, 0, RTN, false);
      n = press(e, n, 0.6, ATTN, false);
      if (again) { n = press(e, n, 2.2, ATTN, false); n = press(e, n, 4.1, '7', false); }
      play(a, e, n, still ? (again ? 4.4 : 1) : 0);
      double lit = 0;
      while (again && capricorn_is_off(a->sim) && lit < 5) { np_tick(a, FRAME); lit += FRAME; }
      settle(a, 5);
      const char *who = still ? "BYE, host stood still" : "BYE, even host";
      if (!again) check(capricorn_is_off(a->sim), "%s: ON %.1f s after RTN, while it switches off, has no effect", who, 0.6, shown(a));
      else check(!capricorn_is_off(a->sim) && strchr(shown(a), '7'), "%s: ON again %.1f s after RTN turns it on, and 7 after that is there", who, 2.2, shown(a));
      np_close(a);
    }
}

static unsigned count(const char *s, char c) { unsigned n = 0; for (; *s; s++) n += *s == c; return n; }
static void repeats(void) {
  unsigned digits[2] = {0, 0};
  for (int still = 0; still < 2; still++) {
    np_app *a = open75();
    if (!a) return;
    event e[80];
    unsigned n = 0;
    e[n++] = (event){0, '5', false, true};
    for (double t = 0.5; t < 2; t += 0.033) e[n++] = (event){t, '5', false, true};
    e[n++] = (event){2, '5', false, false};
    e[n++] = (event){2.2, '7', false, true};
    e[n++] = (event){2.3, '7', false, false};
    play(a, e, n, still ? 2.5 : 0);
    settle(a, 4);
    char line[100];
    snprintf(line, sizeof line, "%s", np_display_text(a));
    digits[still] = count(line, '5');
    check(digits[still] >= 1 && strchr(line, '7') && digits[still] <= digits[0],
          "%s, held 2 s with %.0f repeats: at most as many as on an even host, and the next key is there",
          still ? "host stood still" : "even host", n - 4, shown(a));
    np_close(a);
  }
}

static void key_loop(void) {
  static const int keys[] = {'a', 'b', RTN, 'c', 'd', 'e', RTN, 'f', 'g', 'h', 'i', RTN, 'j', 'k', 'l', 'm', 'n', RTN, 'o', 'p'};
  char end[2][64] = {"", ""};
  for (int still = 0; still < 2; still++) {
    np_app *a = open75();
    if (!a) return;
    enter(a, "10 k$=key$ @ if k$='' then 10");
    enter(a, "20 if k$=chr$(13) then k$='-'");
    enter(a, "30 a$=a$&k$ @ goto 10");
    type(a, "run"); tap(a, RTN); settle(a, 2);
    event e[40];
    unsigned n = 0;
    for (unsigned i = 0; i < sizeof keys / sizeof keys[0]; i++) n = press(e, n, i * 0.15, keys[i], false);
    play(a, e, n, still ? 3.2 : 0);
    settle(a, 4);
    tap(a, ATTN); settle(a, 2); tap(a, CLR); settle(a, 1); enter(a, "a$");
    snprintf(end[still], sizeof end[still], "%.30s", np_display_text(a));
    np_close(a);
  }
  char both[160];
  snprintf(both, sizeof both, "%s] [%s", end[0], end[1]);
  /* the even host's loop may miss a key too: BASIC reads KEY$ no faster */
  check(strchr(end[0], 'p') && !strcmp(end[0], end[1]), "%s, %.0f keys: both hosts the same", "a program that reads KEY$", 20, both);
}

static void stamps(void) {
  static const struct { double first, second; const char *what; } bad[] = {
      {100, 90, "backwards"}, {0, 0, "missing"}, {100, 0, "second missing"}, {100, NAN, "not a number"}, {100, 1e12, "far in the future"}};
  for (unsigned i = 0; i < sizeof bad / sizeof bad[0]; i++) {
    np_app *a = open75();
    if (!a) return;
    np_input_time(a, bad[i].first); np_key_identity(a, 1, '7', true); np_key_identity(a, 1, 0, false);
    np_input_time(a, bad[i].second); np_key_identity(a, 2, '8', true); np_key_identity(a, 2, 0, false);
    settle(a, 0.4);
    check(!strcmp(shown(a), ">78"), "time stamps %s: both digits there within %.1f s", bad[i].what, 0.4, shown(a));
    np_close(a);
  }
}

/* 5 keys more than the queue holds, 0.1 s apart: the key after them is still due at its own time. */
static void full_queue(void) {
  np_app *a = open75();
  if (!a) return;
  unsigned keys = HP75_KEYQ - 1 + 5;
  for (unsigned i = 0; i < keys; i++) {
    np_input_time(a, 100 + 0.1 * i);
    np_key_identity(a, 1, '5', true); np_key_identity(a, 1, 0, false);
  }
  const hp75_t *m = capricorn_machine(a->sim);
  double sum = 0;
  for (int i = m->keyq_head; i != m->keyq_tail; i = (i + 1) % HP75_KEYQ) sum += m->keyq_gap[i];
  sum *= capricorn_reg(a->sim)->cycle_seconds;
  check(fabs(sum - 0.1 * (keys - 1)) < 0.01, "a full queue loses %s time: the gaps make %.1f s", "no", 0.1 * (keys - 1), shown(a));
  np_close(a);
}
/* A press that meets no key leaves no time stamp for a later key that has none. */
static void stale_stamp(void) {
  np_app *a = open75();
  if (!a) return;
  np_input_time(a, 100); np_key_identity(a, 1, '7', true); np_key_identity(a, 1, 0, false);
  np_input_time(a, 101);
  np_tick(a, FRAME);
  np_key_identity(a, 2, '8', true); np_key_identity(a, 2, 0, false);
  const hp75_t *m = capricorn_machine(a->sim);
  int newest = (m->keyq_tail + HP75_KEYQ - 1) % HP75_KEYQ;
  check(hp75_key_pending(m) && !m->keyq_gap[newest], "a key without a time after a press on no key%s: no gap (%.0f)", "", (double)m->keyq_gap[newest], shown(a));
  np_close(a);
}
int main(int argc, char **argv) {
  if (argc != 2 && argc != 4) { fprintf(stderr, "usage: np-hp75-typing-test 75c.kml [PART PARTS]\n"); return 2; }
  kml = argv[1];
  if (argc == 4) { part = atoi(argv[2]); parts = atoi(argv[3]); }
  static const double ms[] = {50, 200, 400, 1200};
  for (int click = 0; click < 2; click++)
    for (unsigned g = 0; g < 4; g++) {
      double gap = ms[g] / 1000;
      if (mine()) row("", RTN, click, gap, 0, 1, false);
      if (mine()) row("5", CLR, click, gap, 0, 1, false);
      if (mine()) row("5", ATTN, click, gap, 0, 1, false);
      if (mine()) row("1+1", RTN, click, gap, 0, 1, false);
      if (mine()) row("cat all", RTN, click, gap, 0, 1, false);
    }
  if (mine()) row("10 print 'abcdefghijklmnopqrstuvwxyz0123456789',a,b,c,d,e", RTN, false, 0.3, 0.2, 1, false);
  if (mine()) row("10 print 'abcdefghijklmnopqrstuvwxyz0123456789',a,b,c,d,e", RTN, true, 0.3, 0.2, 1, false);
  if (mine()) row("1+1", RTN, false, 0.2, 0, 1, true);
  if (mine()) row("1+1", RTN, false, 0.4, 0, 1, true);
  if (mine()) row("1+1", RTN, false, 0.4, 0, 0.25, false);
  if (mine()) row("1+1", RTN, false, 1.6, 0, 0.25, false);
  for (unsigned keys = 0; keys < 4; keys++) { if (mine()) attn_behind(keys, false); if (mine()) attn_behind(keys, true); }
  if (mine()) attn(1); if (mine()) attn(3); if (mine()) attn(10);
  if (mine()) attn_after_run(0.02); if (mine()) attn_after_run(0.05); if (mine()) attn_after_run(0.1); if (mine()) attn_after_run(0.15);
  if (mine()) off();
  if (mine()) repeats();
  if (mine()) key_loop();
  if (mine()) stamps();
  if (mine()) full_queue();
  if (mine()) stale_stamp();
  puts(failures ? "HP-75 typing: FAIL" : "HP-75 typing: PASS");
  return failures != 0;
}
