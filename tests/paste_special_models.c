/* SPDX-License-Identifier: GPL-2.0-or-later */
#include "browser_paste.h"
#include "keymap.h"
#include "proc_capricorn.h"
#include <assert.h>
#include <stdio.h>

static void advance(np_app *app, unsigned frames) {
  for (unsigned i = 0; i < frames; i++) np_tick(app, 0.02);
}

static void raw_key(np_app *app, int key) {
  sim_key(app->sim, key, true);
  advance(app, 7);
  sim_key(app->sim, key, false);
  advance(app, 12);
}

static void typed_key(np_app *app, int key) {
  np_key(app, key, true);
  np_key(app, key, false);
  advance(app, 15);
}

static np_app *open_model(const char *runtime, const char *model, const char *firmware) {
  char kml[1024], ncd[1024];
  snprintf(kml, sizeof kml, "%s/faceplates/%s-adaptive/%s.kml", runtime, model, model);
  snprintf(ncd, sizeof ncd, "%s/calculators/%s/%s.ncd", runtime, model, firmware);
  np_app *app = np_open_rom(kml, ncd);
  assert(app);
  advance(app, 70);
  return app;
}

static void paste(np_app *app, const char *input, const char *expected) {
  const char *error = np_browser_paste(app, input);
  const char *display = np_display_text(app);
  printf("Paste [%s] -> [%s] %s\n", input, display, error);
  assert(!*error && strstr(display, expected));
}

static void reject(np_app *app, const char *input, const char *explanation) {
  char display[80];
  snprintf(display, sizeof display, "%s", np_display_text(app));
  const char *error = np_browser_paste(app, input);
  printf("Reject [%s], %s\n", input, error);
  assert(strstr(error, explanation) && !strcmp(display, np_display_text(app)));
}

static void watch(const char *runtime) {
  np_app *app = open_model(runtime, "01", "01");
  paste(app, "37", "37");
  raw_key(app, 57); /* C */
  paste(app, "-12.5", "-12.5");
  reject(app, "1e3", "eight digits");
  reject(app, "1\n2", "one number");
  np_close(app);
}

static void topcat(const char *runtime) {
  np_app *app = open_model(runtime, "95c", "95c");
  raw_key(app, 55); /* CLx: a cold start shows SEE 1 */
  char value[NP_VALUE_CAPACITY];
  paste(app, "-12.5", "-12.5");
  raw_key(app, 21); /* ENTER */
  assert(np_display_value(app, value, sizeof value) == NP_VALUE_NUMBER && !strcmp(value, "-12.50"));
  raw_key(app, 55); /* CLx */
  paste(app, "-1.25E-7", "-1.25");
  raw_key(app, 21);
  raw_key(app, 23); /* EEX 7 x: the exponent's sign is right too */
  raw_key(app, 36);
  raw_key(app, 39);
  assert(np_display_value(app, value, sizeof value) == NP_VALUE_NUMBER && !strcmp(value, "-1.25"));
  np_close(app);
}

static void programmer(const char *runtime, const char *firmware) {
  np_app *app = open_model(runtime, "16c", firmware);
  if (!strchr(np_display_text(app), 'h')) raw_key(app, 41); /* ON */
  raw_key(app, 35); /* clear X */
  paste(app, "AbC h", "AbC h");
  raw_key(app, 24); /* DEC */
  raw_key(app, 35);
  paste(app, "-37 d", "-37 d");
  reject(app, "AA h", "DEC mode");
  raw_key(app, 26); /* BIN */
  raw_key(app, 35);
  paste(app, "101 b", "101 b");
  reject(app, "102", "not a BIN digit");

  raw_key(app, 42); /* f FLOAT 4 */
  raw_key(app, 45);
  raw_key(app, 27);
  raw_key(app, 35);
  paste(app, "-1.25E-2", "-1.25");
  char value[NP_VALUE_CAPACITY];
  assert(np_display_value(app, value, sizeof value) == NP_VALUE_NUMBER);
  assert(!strcmp(value, "-1.25E-2"));
  np_close(app);
}

static void portable(const char *runtime) {
  np_app *app = open_model(runtime, "75c", "75c");
  typed_key(app, NP_HOST_F1 + 3); /* EDIT */
  reject(app, "two\nlines", "one line");
  paste(app, "DISP \"abc 37\"\r\n", ">DISP \"abc 37\""); /* No RETURN, even with CRLF. */
  typed_key(app, NP_HOST_ENTER);
  assert(strstr(np_display_text(app), "abc 37"));
  typed_key(app, NP_HOST_F1 + 3);

  /* The same paced path that the Win32/Android clipboard handlers drive. */
  np_win_paste paced = {0};
  char error[192], input[90];
  memset(input, 'a', sizeof input - 1);
  input[sizeof input - 1] = '\0';
  assert(np_wp_begin(&paced, app, input, 0, 0, error, sizeof error));
  for (unsigned now = 0; paced.active && now < 20000; now += 20) {
    assert(np_wp_tick(&paced, app, 0, now) != NP_WP_CANCELLED);
    np_tick(app, 0.02);
  }
  hp75_display_t display;
  assert(!paced.active && capricorn_display(app->sim, &display));
  assert(!memcmp(display.line + 1, input, strlen(input)));
  reject(app, input, "won't fit");
  typed_key(app, NP_HOST_F1); /* ATTN clears the edit line. */
  typed_key(app, NP_HOST_F1 + 1); /* TIME */
  for (unsigned i = 0; i < 100 && strlen(np_display_text(app)) < 14; i++)
    advance(app, 5);
  assert(strchr(np_display_text(app), '/'));
  printf("HP-75C TIME display [%s]\n", np_display_text(app));
  reject(app, "more text", "EDIT");
  np_close(app);
}

int main(int argc, char **argv) {
  if (argc != 2) return 2;
  setvbuf(stdout, NULL, _IONBF, 0);
  watch(argv[1]);
  topcat(argv[1]);
  programmer(argv[1], "16c");
  programmer(argv[1], "16c-extended");
  programmer(argv[1], "16c-plus");
  portable(argv[1]);
  return 0;
}
