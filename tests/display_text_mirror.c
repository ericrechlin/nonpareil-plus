/* SPDX-License-Identifier: GPL-2.0-or-later */
/* np_display_text: the text mirror shared by the web page, Win32 Copy
   Display as Text and Android. Blank HP-10 cells
   read "A", and the Voyager "running" message read "??????9".
   usage: np-display-text-mirror-test <all-calculators directory> */
#include "display_value.h"
#include "memory_edit.h"
#include "platform.h"
#include "display.h"
#include <stdio.h>
#include <string.h>

static int failures;
#define CHECK(x) do{if(!(x)){fprintf(stderr,"FAIL line %d: %s\n",__LINE__,#x);++failures;}}while(0)

static void key(np_app *a, int k) {
  sim_key(a->sim, k, true); sim_advance(a->sim, 4000);
  sim_key(a->sim, k, false); sim_advance(a->sim, 20000);
}

static np_app *open_model(const char *dir, const char *model) {
  char path[1024];
  snprintf(path, sizeof path, "%s/%s/%s.kml", dir, model, model);
  np_app *a = np_open(path);
  CHECK(a);
  if (a) sim_advance(a->sim, 1000000);
  return a;
}

/* Run a Voyager program loop and sample the flashing display until the
   message shows; returns whether "running" was ever read. */
static bool shows_running(np_app *a, const int *keys, unsigned count) {
  for (unsigned i = 0; i < count; i++) key(a, keys[i]);
  bool seen = false;
  for (int s = 0; s < 24; s++) {
    sim_advance(a->sim, 40000);
    const char *t = np_display_text(a);
    printf("  [%s]\n", t);
    CHECK(!strchr(t, '?'));
    CHECK(!strchr(t, '9'));
    if (strstr(t, "running")) seen = true;
  }
  return seen;
}

int main(int argc, char **argv) {
  if (argc != 2) { fprintf(stderr, "usage: %s <all-calculators>\n", argv[0]); return 2; }
  const char *dir = argv[1];

  /* HP-10 (Kiss): its chargen is indexed by display code, and blank
     cells must read as spaces, not as the code that 'A' indexes. */
  char kiss[1024];
  snprintf(kiss, sizeof kiss, "%s/10-adaptive/10.kml", dir);   /* it has no bitmap skin */
  np_app *a = np_open(kiss);
  CHECK(a);
  if (a) {
    sim_advance(a->sim, 1000000);
    printf("10 [%s]\n", np_display_text(a));
    CHECK(!strcmp(np_display_text(a), "        0.00"));
    np_close(a);
  }

  /* Woodstock and Spice keep their digits, and blanks remain spaces. */
  const char *same[][2] = {{"21", " 0.00        "}, {"97", " 0.00          "},
                           {"31e", " 0.0000     "}, {"65", " 0.00          "}};
  for (unsigned i = 0; i < sizeof same / sizeof same[0]; i++) {
    a = open_model(dir, same[i][0]);
    if (!a) continue;
    printf("%s [%s]\n", same[i][0], np_display_text(a));
    CHECK(!strcmp(np_display_text(a), same[i][1]));
    np_close(a);
  }

  /* 15C: P/R, LBL A, GTO A, P/R, f A runs an endless loop. */
  static const int run15[] = {41, 35, 43, 31, 42, 21, 11, 22, 11, 43, 31, 42, 11};
  /* 12C: P/R, GTO 01 at line 01, P/R, R/S. */
  static const int run12[] = {41, 35, 42, 31, 43, 33, 47, 37, 42, 31, 31};
  /* 11C: same keys as the 15C. */
  struct { const char *model; const int *keys; unsigned count; } loops[] = {
      {"15c", run15, sizeof run15 / sizeof *run15},
      {"11c", run15, sizeof run15 / sizeof *run15},
      {"12c", run12, sizeof run12 / sizeof *run12}};
  for (unsigned i = 0; i < sizeof loops / sizeof loops[0]; i++) {
    a = open_model(dir, loops[i].model);
    if (!a) continue;
    printf("%s running:\n", loops[i].model);
    CHECK(shows_running(a, loops[i].keys, loops[i].count));
    /* Stop the program: the 9 shape outside "running" is a 9 again. */
    key(a, 31); sim_advance(a->sim, 200000);
    key(a, 35); key(a, 19); sim_advance(a->sim, 200000);
    printf("%s after R/S, CLx, 9: [%s]\n", loops[i].model, np_display_text(a));
    CHECK(strchr(np_display_text(a), '9'));
    CHECK(!strchr(np_display_text(a), 'g'));
    np_close(a);
  }

  /* g alone, or "running" one letter short, is not the message. */
  a = open_model(dir, "15c");
  if (a) {
    static const segment_bitmap_t word[] = {0x21, 0x62, 0x23, 0x23, 0x02, 0x23, 0x6f};
    memset(a->display, 0, sizeof a->display);
    memcpy(a->display + 2, word, sizeof word);
    CHECK(!strcmp(np_display_text(a), "  running  "));
    a->display[2] = 0;
    printf("partial [%s]\n", np_display_text(a));
    CHECK(!strstr(np_display_text(a), "g"));
    CHECK(strstr(np_display_text(a), "9"));
    np_close(a);
  }

  printf("display text failures %d\n", failures);
  return failures ? 1 : 0;
}
