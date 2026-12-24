/* SPDX-License-Identifier: GPL-2.0-or-later */
/* Host test of the Win32 copy shortcuts (native/win32_ctrl_copy.h;
    Ctrl+C value, Ctrl+Shift+C text, Ctrl+Alt+C image, Ctrl alone
   nothing) over tests/fixtures/win32-copy-cases.txt, with the real HP-41CX ROM
   display and an injected capture writer: no window, no clipboard. Modifier
   state (GetKeyState) is simulated from the replayed sequence. */
#include "win32_ctrl_copy.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#define CHECK(x) do { if (!(x)) { fprintf(stderr,"FAIL line %d: %s\n",__LINE__,#x); exit(1); } } while(0)
typedef struct { int calls; char last[64]; bool fail; } capture;
static bool capture_writer(void *ctx, const char *text, size_t bytes) {
  capture *c = ctx; c->calls++;
  CHECK(bytes == strlen(text) + 1 && bytes <= sizeof c->last);
  memcpy(c->last, text, bytes);
  return !c->fail;
}
static const char *keys[] = {"CtrlL","CtrlR","ShiftL","AltL","AltR","Win","C","V","A","Tab"};  /* fixture names */
static char *trim(char *s){while(*s==' ')s++;char *e=s+strlen(s);while(e>s&&(e[-1]==' '||e[-1]=='\n'||e[-1]=='\r'))*--e=0;return s;}
int main(int argc, char **argv) {
  if (argc != 3) return 2;
  np_app *a = np_open(argv[1]); CHECK(a);
  sim_advance(a->sim, 200000);
  sim_key(a->sim, 44, true); sim_advance(a->sim, 1000); sim_key(a->sim, 44, false); sim_advance(a->sim, 5000);
  np_key(a, '4', true); sim_advance(a->sim, 1000); np_key(a, '4', false); sim_advance(a->sim, 5000);
  np_key(a, '2', true); sim_advance(a->sim, 1000); np_key(a, '2', false); sim_advance(a->sim, 20000);
  const char *display = np_display_text(a);
  CHECK(strstr(display, "42"));
  /* Injected writer: exact display bytes, failure propagates, no app → no call. */
  capture c = {0};
  CHECK(np_copy_display_text(a, capture_writer, &c) && c.calls == 1 && !strcmp(c.last, display));
  c.fail = true; CHECK(!np_copy_display_text(a, capture_writer, &c) && c.calls == 2); c.fail = false;
  CHECK(!np_copy_display_text(NULL, capture_writer, &c) && c.calls == 2);
  CHECK(!np_copy_display_text(a, NULL, NULL));
  /* The Win32 chords, replayed from tests/fixtures/win32-copy-cases.txt. */
  FILE *f = fopen(argv[2], "r"); CHECK(f);
  char line[512]; int cases = 0;
  static const char *names[] = {"", "text", "value", "image"};
  while (fgets(line, sizeof line, f)) {
    if (line[0] == '#' || !strchr(line, '|')) continue;
    char *name = trim(strtok(line, "|")), *want = trim(strtok(NULL, "|")), *events = trim(strtok(NULL, "|"));
    bool held[10] = {0};
    char got[128] = "";
    for (char *tok = strtok(events, " "); tok; tok = strtok(NULL, " ")) {
      size_t n = strlen(tok); char op = tok[n - 1]; tok[n - 1] = 0;
      int k = -1; for (int i = 0; i < 10; i++) if (!strcmp(tok, keys[i])) k = i;
      if (k < 0 || !strchr("+*-", op)) { fprintf(stderr, "bad event %s%c in %s\n", tok, op, name); return 1; }
      if (op == '-') { held[k] = false; continue; }
      held[k] = true;             /* GetKeyState reflects this key during its own message */
      np_cc_mods m = {held[0] || held[1], held[2], held[3], held[4], held[5]};
      np_cc_action action = np_cc_chord(k == 6, op == '*', m);
      if (action)
        snprintf(got + strlen(got), sizeof got - strlen(got), "%s%s", got[0] ? " " : "", names[action]);
    }
    if (!got[0]) strcpy(got, "-");
    printf("%-46s expected %-18s copied %s%s\n", name, want, got, strcmp(got, want) ? "  <-- MISMATCH" : "");
    CHECK(!strcmp(got, want));
    cases++;
  }
  fclose(f);
  CHECK(cases >= 20);
  /* Ctrl+C copies the value; Ctrl+Shift+C text; Ctrl+Alt+C the image. */
  {
    CHECK(np_cc_chord(true, false, (np_cc_mods){.ctrl = true}) == NP_CC_COPY_VALUE);
    CHECK(np_cc_chord(true, false, (np_cc_mods){.ctrl = true, .shift = true}) == NP_CC_COPY_TEXT);
    CHECK(np_cc_chord(true, false, (np_cc_mods){.ctrl = true, .alt_left = true}) == NP_CC_COPY_IMAGE);
    CHECK(np_cc_chord(true, true, (np_cc_mods){.ctrl = true}) == NP_CC_NONE);
    CHECK(np_cc_chord(false, false, (np_cc_mods){.ctrl = true}) == NP_CC_NONE);
    capture value = {0}, text = {0};
    /* Shortcut writers share one context in production (the window); here
       the value writer and text writer are told apart by call order. */
    CHECK(np_copy_display_shortcut(a, capture_writer, NULL, &value) == NP_CC_COPY_VALUE);
    CHECK(value.calls == 1 && !strcmp(value.last, "42"));
    value.fail = true;
    CHECK(np_copy_display_shortcut(a, capture_writer, NULL, &value) == NP_CC_NONE);
    value.fail = false;
    /* A display holding no value (a calculator not yet switched on: blank)
       falls back to the visible text instead of showing a dialog. */
    np_app *off = np_open(argv[1]); CHECK(off);
    char none[NP_VALUE_CAPACITY];
    np_value_kind kind = np_display_value(off, none, sizeof none);
    CHECK(kind == NP_VALUE_EMPTY || kind == NP_VALUE_ERROR);
    CHECK(np_copy_display_shortcut(off, NULL, capture_writer, &text) == NP_CC_COPY_TEXT);
    CHECK(text.calls == 1 && !strcmp(text.last, np_display_text(off)));
    np_close(off);
    CHECK(np_copy_display_shortcut(NULL, capture_writer, capture_writer, &text) == NP_CC_NONE);
    puts("Ctrl+C copies the display value (\"42\"); blank display falls back to text PASS");
  }
  np_close(a);
  printf("Win32 copy shortcuts: %d cases (Ctrl+C value, Ctrl+Shift+C text, Ctrl+Alt+C image, Ctrl alone nothing) PASS\n", cases);
  return 0;
}
