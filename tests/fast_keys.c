/* SPDX-License-Identifier: GPL-2.0-or-later */
/* Fast typing reaches the calculator ("123" typed quickly gave
   "13"). Host key presses go through np_key_identity, as the Windows, web and
   Android frontends send them, with no emulated time between the events of
   one frame:
     - taps: 1 down, 1 up, 2 down, 2 up, 3 down, 3 up, all in one frame;
     - typing rollover: 1 down, 2 down, 1 up, 3 down, 2 up, 3 up, all in one
       frame (each key goes down before the one before it is up);
   each must show 123. One model per family: Classic, Woodstock, Spice, Topcat,
   Coconut and Voyager.  The rollover also shows 123 with a 0.2 s frame after
   each event (a slow device) on the 35, 25 and 41CX.
   Then every calculator with overlapping keys, let go in order, in pairs the
   other way round and all in reverse, held 60 to 300 ms: each press arrives
   once, in order. Last, what else a key beside a held one must do: the last
   one is the key held, a press is not repeated, chords stay chords.
   Usage: np-fast-keys-test DIR (DIR holds MODEL/MODEL.kml). */
#include "app.h"
#include "keymap.h"
#include <dirent.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

static int failures;
static void settle(np_app *a, double s) { for (double t = 0; t < s; t += 0.016) np_tick(a, 0.016); }
static void key(np_app *a, int k, bool down) { np_key_identity(a, k, k, down); }
static void tap(np_app *a, int k) { key(a, k, true); settle(a, 0.15); key(a, k, false); settle(a, 0.5); }
static bool lit(np_app *a) {
  for (const char *t = np_display_text(a); *t; t++) if (*t != ' ') return true;
  return false;
}
/* DIR/MODEL/MODEL.kml; the HP-10, 75C and 95C are only in DIR/MODEL-adaptive. */
static bool model_file(const char *dir, const char *model, char *path, size_t size) {
  for (int i = 0; i < 2; i++) {
    snprintf(path, size, "%s/%s%s/%s.kml", dir, model, i ? "-adaptive" : "", model);
    FILE *f = fopen(path, "rb");
    if (f) { fclose(f); return true; }
  }
  return false;
}
static np_app *open_model(const char *dir, const char *model) {
  char path[4096];
  model_file(dir, model, path, sizeof path);
  np_app *a = np_open(path);
  if (!a) { printf("FAIL cannot open %s\n", path); failures++; return NULL; }
  settle(a, 2.0);
  if (!lit(a)) { tap(a, 27); settle(a, 1.0); }   /* Escape is ON where the calculator opens off */
  tap(a, '0'); tap(a, '0');   /* the first clears a cold start's Error */
  return a;
}
static void check(const char *model, const char *what, bool ok, np_app *a) {
  printf("%-4s %s %s [%s]\n", ok ? "ok" : "FAIL", model, what, a ? np_display_text(a) : "");
  failures += !ok;
}
static bool shows_123(np_app *a) {
  char digits[64]; size_t n = 0;
  for (const char *t = np_display_text(a); *t && n + 1 < sizeof digits; t++)
    if (*t >= '0' && *t <= '9') digits[n++] = *t;
  digits[n] = 0;
  return strstr(digits, "123") != NULL;
}
static void typed(const char *dir, const char *model, const char *what, const int *events) {
  np_app *a = open_model(dir, model);
  if (!a) return;
  for (int i = 0; i < 6; i++) key(a, events[i] > 0 ? events[i] : -events[i], events[i] > 0);
  settle(a, 1.0);
  check(model, what, shows_123(a), a);
  np_close(a);
}

typedef struct { double at; int key; bool down; int n; } event;
static int by_time(const void *x, const void *y) {
  const event *a = x, *b = y;
  return a->at < b->at ? -1 : a->at > b->at ? 1 : a->n - b->n;
}
enum { IN_ORDER, PAIRS_SWAPPED, REVERSED };
/* Types `text`, a key every `gap` seconds; true when the display shows it. */
static bool overlapped(np_app *a, const char *text, double gap, double hold, int order, double frame, double phase, char *seen) {
  event e[40]; int n = 0, len = (int)strlen(text);
  for (int i = 0; i < len; i++) {
    double at = phase + i * gap, up = at + hold;
    if (order == PAIRS_SWAPPED && !(i & 1) && i + 1 < len) up += gap + 0.01;
    if (order == REVERSED) up = phase + (len - 1) * gap + hold + (len - 1 - i) * 0.01;
    e[n] = (event){at, text[i], true, n}; n++;
    e[n] = (event){up, text[i], false, n}; n++;
  }
  qsort(e, (size_t)n, sizeof *e, by_time);
  tap(a, np_is_hp75(a) ? NP_HOST_ESC : NP_HOST_ENTER); settle(a, 0.5);
  int i = 0;
  for (double t = 0; i < n; t += frame) {
    for (; i < n && e[i].at <= t; i++) key(a, e[i].key, e[i].down);
    np_tick(a, frame);
  }
  settle(a, 1.0);
  int d = 0;
  for (const char *t = np_display_text(a); *t && d < 39; t++) if (*t >= '0' && *t <= '9') seen[d++] = *t;
  seen[d] = 0;
  return !strncmp(seen, text, (size_t)len) && a->held_input_count == 0;
}
static void overlap_table(const char *dir, const char *model, const char *const *texts) {
  static const double gaps[] = {0.005, 0.02, 0.05, 0.08}, holds[] = {0.06, 0.1, 0.16, 0.3}, frames[] = {1 / 60., 0.05};
  np_app *a = open_model(dir, model);
  if (!a) return;
  for (; *texts; texts++) {
    int typed = 0, right = 0; char seen[40], first[120] = "", what[220];
    for (int f = 0; f < 2; f++) for (int g = 0; g < 4; g++) for (int h = 0; h < 4; h++) for (int o = IN_ORDER; o <= REVERSED; o++)
      for (int round = 0; round < 3; round++) {
        typed++;
        if (overlapped(a, *texts, gaps[g], holds[h], o, frames[f], round * 0.0057, seen)) { right++; continue; }
        if (!*first) snprintf(first, sizeof first, "; every %.0f ms, held %.0f, order %d: %s", gaps[g] * 1000, holds[h] * 1000, o, seen);
      }
    snprintf(what, sizeof what, "%s with the keys overlapping: right %d of %d%s", *texts, right, typed, first);
    check(model, what, right == typed, a);
  }
  np_close(a);
}
static int by_name(const void *x, const void *y) { return strcmp(x, y); }
static void all_models(const char *dir) {
  static char names[200][64]; unsigned count = 0;
  static const char *const two[] = {"56", NULL};
  DIR *d = opendir(dir);
  for (struct dirent *e; d && (e = readdir(d));) {
    char path[4096], name[64];
    if (e->d_name[0] == '.' || strlen(e->d_name) >= sizeof name || count == 200) continue;
    strcpy(name, e->d_name);
    char *face = strstr(name, "-adaptive");
    if (face) *face = 0;
    bool listed = false;
    for (unsigned i = 0; i < count; i++) listed |= !strcmp(names[i], name);
    if (!listed && model_file(dir, name, path, sizeof path)) strcpy(names[count++], name);
  }
  if (d) closedir(d);
  qsort(names, count, sizeof names[0], by_name);
  for (unsigned i = 0; i < count; i++) overlap_table(dir, names[i], two);
  printf("%u calculators", count);
  for (unsigned i = 0; i < count; i++) printf("%s%s", i ? " " : ": ", names[i]);
  puts("");
  if (count != 37) { printf("FAIL not the 37 calculators\n"); failures++; }
}
static bool spot(np_app *a, int host, int *x, int *y) {   /* the middle of the key a host key presses */
  int code;
  if (!np_key_lookup(a, host, &code)) return false;
  for (unsigned i = 0; i < KML_MAX_BUTTON; i++) {
    const kml_button_t *b = a->kml->button[i];
    if (b && b->user_keycode == code) { *x = b->offset.x + b->size.width / 2; *y = b->offset.y + b->size.height / 2; return true; }
  }
  return false;
}
static const char *digits_shown(np_app *a) {
  static char d[64]; size_t n = 0;
  for (const char *t = np_display_text(a); *t && n + 1 < sizeof d; t++) if (*t >= '0' && *t <= '9') d[n++] = *t;
  d[n] = 0;
  return d;
}
static void beside_a_held_key(const char *dir, const char *model) {
  np_app *a = open_model(dir, model);
  if (!a) return;
  int x5, y5, x6, y6;
  bool found = spot(a, '5', &x5, &y5) && spot(a, '6', &x6, &y6);
  check(model, "the keys 5 and 6 are on the face", found, a);
  if (!found) { np_close(a); return; }

  tap(a, NP_HOST_ENTER);
  key(a, '5', true); settle(a, 0.05); key(a, '6', true); settle(a, 0.05); key(a, '6', false); settle(a, 1.0);
  key(a, '5', true); settle(a, 1.0);   /* the system repeats the key that is still down */
  check(model, "5 still down after 6 is not typed again: 56", !strcmp(digits_shown(a), "56") && np_inputs_idle(a), a);
  key(a, '5', false); settle(a, 0.5);
  check(model, "nor when it is let go", !strcmp(digits_shown(a), "56"), a);
  key(a, '5', true); settle(a, 0.1); key(a, '5', false); settle(a, 0.5);
  check(model, "pressed again it is typed: 565", !strcmp(digits_shown(a), "565"), a);

  char alone[64], after[64];
  tap(a, NP_HOST_ENTER); tap(a, '5'); key(a, '+', true); settle(a, 0.35);
  snprintf(alone, sizeof alone, "%s", np_display_text(a)); settle(a, 2.0); key(a, '+', false); settle(a, 0.5);
  tap(a, NP_HOST_ENTER); key(a, '5', true); settle(a, 0.05); key(a, '+', true); settle(a, 0.35);
  snprintf(after, sizeof after, "%s", np_display_text(a));
  if (!strcmp(model, "41cx")) check(model, "+ held after an overlapping 5 shows what + held alone shows", !strcmp(alone, after), a);
  check(model, "the last key is the one held", a->held_input_count == 1 && a->held_input[0].source == '+', a);
  key(a, '5', false);
  check(model, "also when the first is let go", a->held_input_count == 1, a);
  settle(a, 2.0); key(a, '+', false); settle(a, 0.5);
  check(model, "nothing left held", np_inputs_idle(a) && !a->ended_input_count, a);

  tap(a, NP_HOST_ENTER); key(a, '5', true); key(a, '6', true); settle(a, 0.1);
  np_release(a);   /* the focus goes */
  check(model, "focus lost with two keys down: none is", np_inputs_idle(a) && !a->ended_input_count, a);
  key(a, '5', false); key(a, '6', false); settle(a, 1.0); tap(a, '7');
  check(model, "and typing goes on: 567", !strcmp(digits_shown(a), "567"), a);

  tap(a, NP_HOST_ENTER);
  np_pointer_id(a, 0, x5, y5, true); settle(a, 0.05); np_pointer_id(a, 1, x6, y6, true); settle(a, 0.05);
  np_pointer_id(a, 1, x6, y6, false); settle(a, 0.05); np_pointer_id(a, 0, x5, y5, false); settle(a, 1.0);
  check(model, "two fingers: 56", !strcmp(digits_shown(a), "56"), a);
  tap(a, NP_HOST_ENTER);
  np_pointer_id(a, 0, x5, y5, true); settle(a, 0.05); key(a, '6', true); settle(a, 0.2);
  key(a, '6', false); settle(a, 0.05); np_pointer_id(a, 0, x5, y5, false); settle(a, 1.0);
  check(model, "mouse and keyboard: 56", !strcmp(digits_shown(a), "56"), a);
  tap(a, NP_HOST_ENTER);
  np_pointer_id(a, 0, x5, y5, true); settle(a, 0.05); key(a, '5', true); settle(a, 0.1);
  key(a, '5', false); np_pointer_id(a, 0, x5, y5, false); settle(a, 1.0);
  check(model, "one key held by both: 5", !strcmp(digits_shown(a), "5"), a);

  tap(a, NP_HOST_ENTER);
  np_key_identity(a, 5000, '5', true); settle(a, 0.05);
  np_key(a, '6', true); np_key(a, '6', false); np_key(a, '7', true); np_key(a, '7', false); settle(a, 0.5);
  np_key_identity(a, 5000, 0, false); settle(a, 0.5);
  check(model, "Paste types 67 while 5 is held: 567", !strcmp(digits_shown(a), "567") && np_inputs_idle(a), a);

  tap(a, NP_HOST_ENTER);
  key(a, '5', true); settle(a, 0.05); key(a, '6', true); settle(a, 0.05); key(a, '6', false); settle(a, 0.5);
  bool saved = np_state_save(a, "fast-keys-test.nst") && np_state_restore(a, "fast-keys-test.nst");
  settle(a, 0.5); key(a, '5', false); settle(a, 0.5); tap(a, '7'); remove("fast-keys-test.nst");
  check(model, "saved and opened with 5 still down after 6, then 7: 567", saved && !strcmp(digits_shown(a), "567") && np_inputs_idle(a), a);

  for (int slow = 0; slow < 2; slow++) {
    char seen[40]; int right = 0;
    np_set_speed(a, slow ? 0.25 : 0.5);
    settle(a, 4.0);
    for (int o = IN_ORDER; o <= REVERSED; o++) {
      tap(a, NP_HOST_ENTER); settle(a, 4.0);
      right += overlapped(a, "56", 0.05, 0.16, o, 1 / 60., 0, seen) || (settle(a, 4.0), !strcmp(digits_shown(a), "56"));
    }
    check(model, slow ? "56 at a quarter of the speed" : "56 at half speed", right == 3, a);
  }
  np_close(a);
}

static void code(np_app *a, int source, int c, bool down) {   /* a key of the face by its code */
  int x = 0, y = 0;
  for (unsigned i = 0; i < KML_MAX_BUTTON; i++) {
    const kml_button_t *b = a->kml->button[i];
    if (b && b->user_keycode == c) { x = b->offset.x + b->size.width / 2; y = b->offset.y + b->size.height / 2; }
  }
  np_pointer_id(a, (unsigned)source, x, y, down);
}
static void press(np_app *a, int c) { code(a, 9, c, true); settle(a, 0.12); code(a, 9, c, false); settle(a, 0.5); }
/* The HP-45: RCL, then CHS and a pair of digits in the same moment is the stopwatch. RCL 7 is pressed at once. */
static void stopwatch(const char *dir) {
  static const int pairs[][2] = {{52, 53}, {53, 52}, {62, 63}, {63, 62}, {72, 73}, {73, 72}};
  int right = 0;
  np_app *a;
  for (unsigned p = 0; p < 6; p++) {
    if (!(a = open_model(dir, "45"))) return;
    press(a, 34);
    code(a, 0, 42, true); code(a, 1, pairs[p][0], true); code(a, 2, pairs[p][1], true); settle(a, 0.3);
    code(a, 2, 0, false); code(a, 1, 0, false); code(a, 0, 0, false); settle(a, 0.5);
    right += strstr(np_display_text(a), "00.00 00    00") && np_inputs_idle(a);
    np_close(a);
  }
  check("45", "RCL, CHS and two digits in one moment: the stopwatch", right == 6, NULL);
  if (!(a = open_model(dir, "45"))) return;
  for (int o = 0; o < 2; o++) {
    press(a, 34);
    code(a, 1, 52, true); settle(a, 0.05); code(a, 2, 53, true); settle(a, 0.05);
    code(a, o ? 2 : 1, 0, false); settle(a, 0.05); code(a, o ? 1 : 2, 0, false); settle(a, 0.8);
    check("45", o ? "RCL 7 and an overlapping 8, let go first: 8 is keyed in" : "RCL 7 and an overlapping 8: 8 is keyed in", !strcmp(digits_shown(a), "8"), a);
  }
  press(a, 34); code(a, 1, 42, true); code(a, 2, 53, true); settle(a, 0.05);
  check("45", "CHS and one digit in one moment do not wait", a->held_input_count == 1 && a->held_input[0].key == 53, a);
  np_close(a);
}
/* ON and - or the back arrow clear the memory as a chord, but not typed one after the other. */
static void typed_after_on(const char *dir, const char *model) {
  static const int second[] = {'-', NP_HOST_BACKSPACE, '5'};
  for (int k = 0; k < 3; k++) for (int on_first = 0; on_first < 2; on_first++) for (int off = 0; off < 2; off++) {
    np_app *a = open_model(dir, model);
    if (!a) return;
    char what[160];
    int one = on_first ? NP_HOST_ESC : second[k], two = on_first ? second[k] : NP_HOST_ESC;
    tap(a, NP_HOST_ENTER); tap(a, '7'); tap(a, '8'); tap(a, NP_HOST_ENTER); tap(a, NP_HOST_ENTER); tap(a, NP_HOST_ENTER);
    if (off) { tap(a, NP_HOST_ESC); settle(a, 0.5); }
    key(a, one, true); settle(a, 0.06); key(a, two, true); settle(a, 0.05);
    key(a, one, false); settle(a, 0.06); key(a, two, false); settle(a, 2.0);
    if (!lit(a)) { tap(a, NP_HOST_ESC); settle(a, 1.0); }
    bool kept = false;
    for (int i = 0; i < 4 && !kept; i++) { kept = strstr(digits_shown(a), "78") != NULL; if (!kept) tap(a, NP_HOST_BACKSPACE), tap(a, '+'); }
    snprintf(what, sizeof what, "%s, then %s typed quickly, calculator %s: the stack is not cleared", on_first ? "ON" : k == 0 ? "-" : k == 1 ? "back" : "5",
             on_first ? k == 0 ? "-" : k == 1 ? "back" : "5" : "ON", off ? "off" : "on");
    check(model, what, kept && np_inputs_idle(a), a);
    np_close(a);
  }
}

/* The line after the zeros open_model typed is exactly TEXT. */
static bool typed_line(np_app *a, const char *text) {
  const char *line = strrchr(np_display_text(a), '0');
  size_t n = strlen(text);
  return line && !strncmp(line + 1, text, n) && !line[1 + n + strspn(line + 1 + n, " ")];
}
/* The HP-75's SHIFT on the face, held by one finger while others type: S SHIFT, A and B; a small letter lets go. */
static void shift_held(const char *dir) {
  static const struct { const char *keys, *shows; } rows[] = {
      {"SAaBbs", "AB"}, {"SABabs", "AB"}, {"SABbas", "AB"}, {"SABsab", "AB"}, {"SABsba", "AB"},
      {"SAas", "A"}, {"SAsa", "A"}, {"SsAaBb", "Ab"}, {"SsABab", "Ab"}, {"SAsBab", "Ab"}, {"ASaBbs", "aB"}, {"ASBabs", "aB"}};
  static const double gaps[] = {0.02, 0.06, 0.2};
  for (unsigned i = 0; i < sizeof rows / sizeof rows[0]; i++) for (int g = 0; g < 3; g++) {
    np_app *a = open_model(dir, "75c");
    if (!a) return;
    char what[120], before[80];
    snprintf(before, sizeof before, "%.60s", np_display_text(a));
    for (const char *k = rows[i].keys; *k; k++) {
      int letter = *k & ~0x20, which = letter == 'S' ? 0 : letter == 'A' ? 1 : 2;
      code(a, which, which == 0 ? 0x80 : which == 1 ? 0x43 : 0x31, !(*k & 0x20));   /* codes: src/hp75/hp75.h and the KML */
      settle(a, gaps[g]);
    }
    settle(a, 1.0);
    snprintf(what, sizeof what, "%s on the face, %.0f ms apart: %s, before [%s]", rows[i].keys, gaps[g] * 1000, rows[i].shows, before);
    check("75c", what, typed_line(a, rows[i].shows) && np_inputs_idle(a), a);
    np_close(a);
  }
  /* A finger that rests on SHIFT (H: the long press of the touch screens) holds it as long as it is there. Lifted
     before any other key, SHIFT is down for the next key only. L: it slides off the key instead. */
  static const struct { const char *keys, *shows; } rests[] = {
      {"SHAaBbs", "AB"}, {"SHABabs", "AB"}, {"SHAasBb", "Ab"}, {"SHAsaBb", "Ab"}, {"SHsAaBb", "Ab"}, {"SAaHBbsAa", "ABa"}, {"SAaHsBb", "Ab"},
      {"SHsSHsAaBb", "Ab"}, {"SLAaBbs", "AB"}, {"SLsAaBb", "Ab"}};
  for (unsigned i = 0; i < sizeof rests / sizeof rests[0]; i++) {
    np_app *a = open_model(dir, "75c");
    if (!a) return;
    char what[120];
    int x = 0, y = 0;
    for (int b = 0; b < KML_MAX_BUTTON; b++) if (a->kml->button[b] && a->kml->button[b]->user_keycode == 0x80) {
      x = a->kml->button[b]->offset.x + a->kml->button[b]->size.width / 2;
      y = a->kml->button[b]->offset.y + a->kml->button[b]->size.height / 2;
    }
    for (const char *k = rests[i].keys; *k; k++) {
      int letter = *k & ~0x20;
      if (*k == 'H') { settle(a, 0.6); np_pointer_hold(a, 3); settle(a, 1.0); }
      else if (*k == 'L') np_pointer_move(a, 3, -50, -50);
      else if (letter == 'S') np_pointer_id(a, 3, x, y, *k == 'S');
      else code(a, letter == 'A' ? 1 : 2, letter == 'A' ? 0x43 : 0x31, !(*k & 0x20));
      settle(a, 0.15);
    }
    settle(a, 1.0);
    snprintf(what, sizeof what, "%s with a finger resting on SHIFT: %s", rests[i].keys, rests[i].shows);
    check("75c", what, typed_line(a, rests[i].shows) && np_inputs_idle(a), a);
    np_close(a);
  }
  /* CTL held with A is CTL tapped, then A; SHIFT held when the focus is lost changes nothing after it. */
  char shown[3][80];
  for (int i = 0; i < 3; i++) {
    np_app *a = open_model(dir, "75c");
    if (!a) return;
    if (i < 2) { code(a, 0, 0x81, true); settle(a, 0.1); }
    if (i == 0) { code(a, 0, 0, false); settle(a, 0.1); }
    code(a, 1, 0x43, true); settle(a, 0.1); code(a, 1, 0, false); settle(a, 0.1);
    code(a, 0, 0, false); settle(a, 1.0);
    snprintf(shown[i], sizeof shown[i], "%.79s", np_display_text(a));
    if (i == 1) check("75c", "CTL held on the face with A: as CTL, then A", !strcmp(shown[0], shown[1]) && np_inputs_idle(a), a);
    if (i == 2) check("75c", "CTL on the face with A is not A alone", strcmp(shown[1], shown[2]) != 0, a);
    np_close(a);
  }
  np_app *a = open_model(dir, "75c");
  if (!a) return;
  code(a, 0, 0x80, true); settle(a, 0.1); np_release(a); settle(a, 0.1);
  bool none = np_inputs_idle(a);
  press(a, 0x43); settle(a, 1.0);
  check("75c", "SHIFT held on the face, focus lost, then A: a", none && typed_line(a, "a"), a);
  np_close(a);
}

int main(int argc, char **argv) {
  if (argc != 2) { fprintf(stderr, "usage: np-fast-keys-test DIR\n"); return 2; }
  static const int taps[] = {'1', -'1', '2', -'2', '3', -'3'};
  static const int rollover[] = {'1', '2', -'1', '3', -'2', -'3'};
  static const char *const models[] = {"35", "25", "34c", "67", "41cx", "15c"};
  for (unsigned m = 0; m < sizeof models / sizeof models[0]; m++) {
    typed(argv[1], models[m], "taps in one frame show 123", taps);
    typed(argv[1], models[m], "typing rollover in one frame shows 123", rollover);
  }

  /* Typing rollover with a long frame (0.2 s) after each key event, as on a slow device: 123. */
  static const char *const slow[] = {"35", "25", "41cx"};
  for (unsigned m = 0; m < 3; m++) {
    np_app *b = open_model(argv[1], slow[m]);
    if (!b) continue;
    for (int i = 0; i < 6; i++) { key(b, rollover[i] > 0 ? rollover[i] : -rollover[i], rollover[i] > 0); np_tick(b, 0.2); }
    settle(b, 1.0);
    check(slow[m], "typing rollover with 0.2 s frames shows 123", shows_123(b), b);
    np_close(b);
  }

  /* Steady typing, 60 ms a key and a 0.1 s pause, at a quarter of the speed: the calculator sees 25 ms of the
     pause, too short for its scan. Every digit of ten must be there, whatever the scan's phase. */
  static const char *const quarter[] = {"35", "45", "55", "25", "67", "41cx"};
  for (unsigned m = 0; m < sizeof quarter / sizeof quarter[0]; m++)
    for (int speed = 0; speed < 2; speed++) {
      np_app *b = open_model(argv[1], quarter[m]);
      if (!b) continue;
      np_set_speed(b, speed ? 0.5 : 0.25);
      int right = 0;
      char what[80];
      for (int n = 0; n < 10; n++) {
        tap(b, NP_HOST_ENTER); settle(b, 1.0 + 0.007 * n);
        for (const char *k = "11223344"; *k; k++) { key(b, *k, true); np_tick(b, 0.06); key(b, *k, false); np_tick(b, 0.1); }
        settle(b, 2.0);
        char digits[64]; size_t d = 0;
        for (const char *t = np_display_text(b); *t && d + 1 < sizeof digits; t++) if (*t >= '0' && *t <= '9') digits[d++] = *t;
        digits[d] = 0;
        right += !strncmp(digits, "11223344", 8);
      }
      snprintf(what, sizeof what, "eight digits typed quickly at %s speed: all there %d of 10 times", speed ? "half" : "a quarter of the", right);
      check(quarter[m], what, right == 10, b);
      np_close(b);
    }

  all_models(argv[1]);
  static const char *const eight[] = {"11c", "12c", "15c", "16c", "25", "34c", "41cx", "67"};
  static const char *const long_texts[] = {"123", "1234567890", NULL}, *const short_texts[] = {"123", "1234", NULL};   /* 16C: four hex digits */
  for (unsigned m = 0; m < 8; m++) {
    overlap_table(argv[1], eight[m], strcmp(eight[m], "16c") ? long_texts : short_texts);
    beside_a_held_key(argv[1], eight[m]);
  }

  static const char *const stopwatch_digits[] = {"78", "4512", NULL};
  overlap_table(argv[1], "45", stopwatch_digits);
  stopwatch(argv[1]);
  shift_held(argv[1]);

  /* f still down when the next key comes is f, then the key: f FIX 2. */
  np_app *a = open_model(argv[1], "15c");
  if (!a) return 1;
  tap(a, NP_HOST_ENTER);
  key(a, NP_HOST_TAB, true); settle(a, 0.05); key(a, '7', true); settle(a, 0.05); key(a, '2', true); settle(a, 0.1);
  key(a, NP_HOST_TAB, false); key(a, '7', false); key(a, '2', false); settle(a, 1.0);
  check("15c", "f, 7 and 2 overlapping are f FIX 2", !strcmp(digits_shown(a), "000"), a);
  np_close(a);

  /* ON and another key held together are a chord, either one first. */
  static const char *const with_on[] = {"41cx", "11c", "12c", "15c", "16c"};
  for (unsigned m = 0; m < 5; m++) for (int first = 0; first < 2; first++) {
    a = open_model(argv[1], with_on[m]);
    if (!a) continue;
    int one = first ? NP_HOST_ESC : '6', two = first ? '6' : NP_HOST_ESC;
    key(a, one, true); settle(a, 0.03); key(a, two, true); settle(a, 0.2);
    check(with_on[m], first ? "ON, then 6, both held: both down" : "6, then ON, both held: both down", a->held_input_count == 2, a);
    np_release(a);
    check(with_on[m], "nothing left held", np_inputs_idle(a) && !a->ended_input_count, a);
    np_close(a);
  }
  for (unsigned m = 0; m < 5; m++) typed_after_on(argv[1], with_on[m]);

  puts(failures ? "fast keys: FAIL" : "fast keys: PASS");
  return failures != 0;
}
