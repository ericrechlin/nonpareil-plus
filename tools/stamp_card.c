/* SPDX-License-Identifier: GPL-2.0-or-later
 * Linux authoring harness: key a checked HP-97 listing into the stock ROM,
 * execute independently supplied examples, write a real card, then repeat
 * the examples in fresh HP-97 and HP-67 instances after loading that card.
 * No program-memory or card-word construction is performed here.
 */
#include "app.h"
#include "exact_advance.h"
#include "crc.h"
#include "card_library.h"
#include "program_loader.h"
#include <ctype.h>
#include <errno.h>
#include <signal.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>

/* Private scratch space: scenario data cards and unpublished stamped sides
 * live in one mkdtemp directory under $TMPDIR (default /tmp), never in the
 * current directory. Every temporary path, including the no-replace publish
 * temporaries next to a requested output, is tracked and removed at exit and
 * on SIGINT/SIGTERM/SIGHUP (unlink/rmdir are async-signal-safe). */
static char scratch_dir[4096];
static char tracked[64][4096];
static volatile sig_atomic_t tracked_count;

static void scratch_cleanup(void) {
  for (sig_atomic_t i = 0; i < tracked_count; ++i)
    if (tracked[i][0]) unlink(tracked[i]);
  if (scratch_dir[0]) rmdir(scratch_dir);
}

static void scratch_signal(int sig) {
  scratch_cleanup();
  signal(sig, SIG_DFL);
  raise(sig);
}

static bool scratch_track(const char *path) {
  if (tracked_count >= (sig_atomic_t)(sizeof tracked / sizeof tracked[0]) ||
      strlen(path) >= sizeof tracked[0]) return false;
  strcpy(tracked[tracked_count], path);
  ++tracked_count;
  return true;
}

static void scratch_untrack(const char *path) {
  for (sig_atomic_t i = 0; i < tracked_count; ++i)
    if (!strcmp(tracked[i], path)) tracked[i][0] = 0;
}

static bool scratch_init(void) {
  if (scratch_dir[0]) return true;
  const char *base = getenv("TMPDIR");
  if (!base || !*base) base = "/tmp";
  int n = snprintf(scratch_dir, sizeof scratch_dir, "%s/np-stamp-card-XXXXXX", base);
  if (n <= 0 || (size_t)n >= sizeof scratch_dir || !mkdtemp(scratch_dir)) {
    scratch_dir[0] = 0;
    return false;
  }
  atexit(scratch_cleanup);
  signal(SIGINT, scratch_signal);
  signal(SIGTERM, scratch_signal);
  signal(SIGHUP, scratch_signal);
  return true;
}

/* Create an empty private file <scratch>/<stem>-XXXXXX and track it. */
static bool scratch_file(char *out, size_t size, const char *stem) {
  if (!scratch_init()) return false;
  int n = snprintf(out, size, "%s/%s-XXXXXX", scratch_dir, stem);
  int fd = n > 0 && (size_t)n < size ? mkstemp(out) : -1;
  if (fd < 0) { out[0] = 0; return false; }
  close(fd);
  return scratch_track(out);
}

static bool save_recorded_card(np_app *a, const char *path) {
  if (!a->card || !((crc_card_side_t *)a->card)->dirty) return false;
  /* np_card_save owns a temporary sibling until its atomic rename. Defer
   * scratch cleanup until the exporter has renamed or removed that file. */
  sigset_t signals, previous;
  sigemptyset(&signals);
  sigaddset(&signals, SIGINT);
  sigaddset(&signals, SIGTERM);
  sigaddset(&signals, SIGHUP);
  if (sigprocmask(SIG_BLOCK, &signals, &previous) != 0) return false;
  bool ok = np_card_save(a, path);
  return sigprocmask(SIG_SETMASK, &previous, NULL) == 0 && ok;
}

static void key(np_app *a, int code) {
  sim_key(a->sim, code, true); sim_advance(a->sim, 2000);
  sim_key(a->sim, code, false); np_exact_advance(a, 20000);
}

static bool physical_key(np_app *a, int code) {
  for (int i = 0; i < a->kml->button_count; ++i)
    if (a->kml->button[i] && a->kml->button[i]->user_keycode == code) {
      key(a, code); return true;
    }
  return false;
}

static unsigned listing(np_app *a, const char *path) {
  static const int digits[] = {-61,-52,-53,-54,-42,-43,-44,-32,-33,-34};
  FILE *f = fopen(path, "r");
  if (!f) return false;
  char line[256]; unsigned step = 0;
  bool ok = true;
  sim_set_switch(a->sim, 2, 0);
  np_exact_advance(a, 10000);
  while (ok && fgets(line, sizeof line, f)) {
    char *p = line;
    while (isspace((unsigned char)*p)) ++p;
    if (!*p || *p == '#') continue;
    if (!strncmp(p, "@fix ", 5)) {
      unsigned decimals; char extra;
      if (step || sscanf(p, "@fix %u %c", &decimals, &extra) != 1 || decimals > 9) { ok = false; break; }
      sim_set_switch(a->sim, 2, 1); np_exact_advance(a, 10000);
      key(a, -11); key(a, -63); key(a, digits[decimals]);
      sim_set_switch(a->sim, 2, 0); np_exact_advance(a, 10000);
      continue;
    }
    if (!strncmp(p, "@flag ", 6)) {
      /* Set a flag in RUN mode before program entry, as recorded by the
       * manual's SET STATUS; the ROM then records it on the written card. */
      unsigned flag; char extra;
      if (step || sscanf(p, "@flag %u %c", &flag, &extra) != 1 || flag > 3) { ok = false; break; }
      sim_set_switch(a->sim, 2, 1); np_exact_advance(a, 10000);
      key(a, 16); key(a, 21); key(a, digits[flag]);
      sim_set_switch(a->sim, 2, 0); np_exact_advance(a, 10000);
      continue;
    }
    char *end; long number = strtol(p, &end, 10);
    if (end == p || *end != ':' || number != ++step || step > 224) { ok = false; break; }
    p = end + 1;
    unsigned keys = 0;
    while (ok) {
      while (isspace((unsigned char)*p)) ++p;
      if (!*p || *p == '#') break;
      long code = strtol(p, &end, 10);
      if (p == end || (*end && !isspace((unsigned char)*end)) || code < -63 || code > 56) {
        ok = false; break;
      }
      p = end;
      if (code >= 0 && code <= 9) code = digits[code];
      ok = physical_key(a, (int)code);
      ++keys;
    }
    if (!keys) ok = false;
  }
  ok = ok && step && !ferror(f);
  fclose(f);
  sim_set_switch(a->sim, 2, 1);
  np_exact_advance(a, 10000);
  fprintf(stderr, "listing: %u steps keyed (%s)\n", step, ok ? "accepted" : "FAILED");
  return ok ? step : 0;
}

static bool completed(np_app *a, unsigned before);

static bool examples(np_app *a, const char *path, bool allow_card_swap) {
  FILE *f = fopen(path, "r");
  if (!f) return false;
  char line[256]; unsigned checked = 0;
  char data_card[4096] = "";
  bool have_data_card = false;
  bool editing = false;
  unsigned edit_expected = 0, edit_entered = 0;
  bool ok = true;
  while (ok && fgets(line, sizeof line, f)) {
    char command[32], value[128], extra;
    char *p = line;
    while (isspace((unsigned char)*p)) ++p;
    if (!*p || *p == '#') continue;
    if (sscanf(p, "%31s %127s %c", command, value, &extra) != 2) { ok = false; break; }
    if (editing && strcmp(command, "instruction") && strcmp(command, "run")) { ok = false; break; }
    if (!strcmp(command, "patch")) {
      unsigned offset, count;
      if (sscanf(value, "%u:%u%c", &offset, &count, &extra) != 2 ||
          offset >= 224 || !count || count > 224 - offset) { ok = false; break; }
      bool hp67 = !strcmp(a->kml->model, "67");
      static const int d67[] = {82,72,73,74,62,63,64,52,53,54};
      static const int d97[] = {-61,-52,-53,-54,-42,-43,-44,-32,-33,-34};
      const int *digits = hp67 ? d67 : d97;
      sim_set_switch(a->sim, hp67 ? 1 : 2, 0);
      np_exact_advance(a, 10000);
      key(a, 22); key(a, hp67 ? 83 : -62); /* GTO .nnn */
      key(a, digits[offset / 100]); key(a, digits[(offset / 10) % 10]); key(a, digits[offset % 10]);
      /* Delete exactly the slots to be replaced. SST then DEL returns to
       * the preceding slot. All changes go through the stock keyboard. */
      for (unsigned i = 0; i < count; ++i) {
        key(a, hp67 ? 25 : 26);
        key(a, hp67 ? 35 : 16); key(a, hp67 ? 44 : -52);
      }
      editing = true; edit_expected = count; edit_entered = 0;
    } else if (!strcmp(command, "instruction")) {
      char *slash = strchr(value, '/');
      if (!editing || edit_entered >= edit_expected || !slash || strchr(slash + 1, '/')) { ok = false; break; }
      *slash = 0;
      int codes[2][8]; unsigned counts[2] = {0, 0};
      char *parts[2] = {value, slash + 1};
      for (unsigned model = 0; ok && model < 2; ++model) {
        char *cursor = parts[model];
        do {
          char *end; long code = strtol(cursor, &end, 10);
          if (cursor == end || counts[model] == 8 || code < -63 || code > 84 ||
              (*end && *end != ',') || (*end == ',' && !end[1])) { ok = false; break; }
          codes[model][counts[model]++] = (int)code;
          cursor = *end ? end + 1 : end;
        } while (*cursor);
      }
      unsigned model = !strcmp(a->kml->model, "67") ? 0 : 1;
      for (unsigned i = 0; ok && i < counts[model]; ++i) ok = physical_key(a, codes[model][i]);
      ++edit_entered;
    } else if (!strcmp(command, "run")) {
      if (!editing || strcmp(value, "0") || edit_entered != edit_expected) { ok = false; break; }
      bool hp67 = !strcmp(a->kml->model, "67");
      sim_set_switch(a->sim, hp67 ? 1 : 2, 1); np_exact_advance(a, 10000);
      if (hp67) key(a, 35);
      key(a, hp67 ? 22 : 24); /* RTN resets the program counter. */
      editing = false;
    } else if (!strcmp(command, "input")) {
      for (p = value; ok && *p; ++p) {
        if (!isdigit((unsigned char)*p) && *p != '.') { ok = false; break; }
        np_key(a, *p, true); sim_advance(a->sim, 2000);
        np_key(a, *p, false); np_exact_advance(a, 20000);
      }
    } else if (!strcmp(command, "fix") || !strcmp(command, "eng") || !strcmp(command, "sci")) {
      if (strlen(value) != 1 || value[0] < '0' || value[0] > '9') { ok = false; break; }
      bool hp67 = !strcmp(a->kml->model, "67");
      static const int d67[] = {82,72,73,74,62,63,64,52,53,54};
      static const int d97[] = {-61,-52,-53,-54,-42,-43,-44,-32,-33,-34};
      bool engineering = !strcmp(command, "eng"), scientific = !strcmp(command, "sci");
      if (hp67) { key(a, engineering ? 35 : scientific ? 32 : 31); key(a, 23); key(a, 23); }
      else { key(a, engineering ? -13 : scientific ? -12 : -11); key(a, -63); }
      const int *digits = hp67 ? d67 : d97;
      key(a, digits[value[0] - '0']);
    } else if (!strcmp(command, "clearflag")) {
      if (strlen(value) != 1 || value[0] < '0' || value[0] > '3') { ok = false; break; }
      bool hp67 = !strcmp(a->kml->model, "67");
      static const int d67[] = {82,72,73,74};
      static const int d97[] = {-61,-52,-53,-54};
      key(a, hp67 ? 35 : 16); key(a, hp67 ? 61 : 22);
      const int *digits = hp67 ? d67 : d97;
      key(a, digits[value[0] - '0']);
    } else if (!strcmp(command, "setflag")) {
      if (strlen(value) != 1 || value[0] < '0' || value[0] > '3') { ok = false; break; }
      bool hp67 = !strcmp(a->kml->model, "67");
      static const int d67[] = {82,72,73,74};
      static const int d97[] = {-61,-52,-53,-54};
      key(a, hp67 ? 35 : 16); key(a, hp67 ? 51 : 21);
      const int *digits = hp67 ? d67 : d97;
      key(a, digits[value[0] - '0']);
    } else if (!strcmp(command, "press")) {
      /* press <67 codes>/<97 codes>: comma-separated physical user keycodes
       * for an operation without a named scenario key (e.g. ->HMS). */
      char *slash = strchr(value, '/');
      if (!slash || strchr(slash + 1, '/')) { ok = false; break; }
      *slash = 0;
      char *cursor = !strcmp(a->kml->model, "67") ? value : slash + 1;
      unsigned pressed = 0;
      do {
        char *end; long code = strtol(cursor, &end, 10);
        if (cursor == end || pressed == 8 || code < -63 || code > 84 ||
            (*end && *end != ',') || (*end == ',' && !end[1])) { ok = false; break; }
        ok = physical_key(a, (int)code); ++pressed;
        cursor = *end ? end + 1 : end;
      } while (ok && *cursor);
      np_exact_advance(a, 200000);
    } else if (!strcmp(command, "recall") || !strcmp(command, "store")) {
      if (strlen(value) != 1 || !strchr("0123456789ABCDEI", value[0])) { ok = false; break; }
      bool store = !strcmp(command, "store");
      bool hp67 = !strcmp(a->kml->model, "67");
      if (value[0] == 'I' && hp67) { key(a, 35); key(a, store ? 33 : 34); }
      else {
        key(a, hp67 ? (store ? 33 : 34) : (store ? 35 : 36));
        if (value[0] == 'I') key(a, 46);
        else if (value[0] >= 'A') key(a, 11 + value[0] - 'A');
        else {
          static const int d67[] = {82,72,73,74,62,63,64,52,53,54};
          static const int d97[] = {-61,-52,-53,-54,-42,-43,-44,-32,-33,-34};
          const int *digits = hp67 ? d67 : d97;
          key(a, digits[value[0] - '0']);
        }
      }
    } else if (!strcmp(command, "card")) {
      /* Verification-only swaps keep matrix registers across two programs.
       * Authoring must never write a replacement program loaded by a scenario. */
      if (!allow_card_swap || strchr(value, '/') || strchr(value, '\\') ||
          !strcmp(value, ".") || !strcmp(value, "..")) { ok = false; break; }
      char card_path[4096];
      const char *slash = strrchr(path, '/');
      size_t prefix = slash ? (size_t)(slash - path + 1) : 0;
      if (prefix + strlen(value) >= sizeof card_path) { ok = false; break; }
      memcpy(card_path, path, prefix); strcpy(card_path + prefix, value);
      unsigned before = a->card_completed;
      ok = np_card_insert(a, card_path, false, true) && completed(a, before);
      fprintf(stderr, "scenario card %s: %s\n", value, ok ? "PASS" : "FAIL");
    } else if (!strcmp(command, "data")) {
      bool blank = !strcmp(value, "write");
      bool update = !strcmp(value, "update");
      bool read = !strcmp(value, "read");
      if ((!blank && !update && !read) || (!blank && !have_data_card) ||
          (blank && have_data_card)) { ok = false; break; }
      if (blank) {
        if (!scratch_file(data_card, sizeof data_card, "np-scenario-data")) { ok = false; break; }
        have_data_card = true;
      }
      unsigned before = a->card_completed;
      ok = np_card_insert(a, blank ? NULL : data_card, blank, read) && completed(a, before);
      if (ok && !read)
        ok = save_recorded_card(a, data_card);
      np_exact_advance(a, 200000);
    } else if (!strcmp(command, "wait")) {
      char *end; unsigned long ticks = strtoul(value, &end, 10);
      if (*end || !ticks || ticks > 50000000) { ok = false; break; }
      np_exact_advance(a, ticks);
    } else if (!strcmp(command, "key")) {
      bool hp67 = !strcmp(a->kml->model, "67");
      if (!strcmp(value, "DEG") || !strcmp(value, "RAD") || !strcmp(value, "GRAD")) {
        int mode = !strcmp(value, "RAD") ? 1 : !strcmp(value, "GRAD") ? 2 : 0;
        key(a, hp67 ? 35 : 16);
        key(a, hp67 ? 41 + mode : -21 - mode);
        continue;
      }
      if (!strcmp(value, "WRITE")) { key(a, hp67 ? 31 : 16); key(a, hp67 ? 41 : -61); continue; }
      if (!strcmp(value, "ADD")) { key(a, hp67 ? 61 : -55); continue; }
      if (!strcmp(value, "RTN")) {
        if (hp67) { key(a, 35); key(a, 22); } else key(a, 24);
        continue;
      }
      if (!strcmp(value, "GSB")) {
        if (hp67) { key(a, 31); key(a, 22); } else key(a, 23);
        continue;
      }
      if (!strcmp(value, "DIV")) { key(a, hp67 ? 81 : -24); continue; }
      if (!strcmp(value, "MUL")) { key(a, hp67 ? 71 : -35); continue; }
      if (!strcmp(value, "XY")) {
        if (hp67) { key(a, 35); key(a, 52); } else key(a, -41);
        continue;
      }
      if (!strcmp(value, "ENTER")) { key(a, hp67 ? 41 : -21); continue; }
      if (!strcmp(value, "CLX")) { key(a, hp67 ? 44 : -51); continue; }
      if (!strcmp(value, "CHS")) { key(a, hp67 ? 42 : -22); continue; }
      if (!strcmp(value, "RS")) { key(a, hp67 ? 84 : 51); np_exact_advance(a, 200000); continue; }
      if (strlen(value) != 1 || !strchr("ABCDEabcde", value[0])) { ok = false; break; }
      char letter = value[0];
      if (letter >= 'a') { key(a, !strcmp(a->kml->model, "67") ? 31 : 16); letter -= 'a' - 'A'; }
      key(a, 11 + letter - 'A');
      np_exact_advance(a, 200000);
    } else if (!strcmp(command, "script")) {
      /* script STEM: the keystroke example <examples dir>/STEM.<model>.script, run by the loader's
       * np_script_run (the books' worked examples; native/program_loader.h). It must check something.
       * No load:, card: or data: lines: the card under authoring is the only program. */
      static np_script_report report;
      char script_path[4096];
      const char *slash = strrchr(path, '/');
      size_t prefix = slash ? (size_t)(slash - path + 1) : 0;
      if (strchr(value, '/') || strchr(value, '\\') || !strcmp(value, ".") || !strcmp(value, "..") ||
          prefix + strlen(value) + 12 >= sizeof script_path) { ok = false; break; }
      memcpy(script_path, path, prefix);
      snprintf(script_path + prefix, sizeof script_path - prefix, "%s.%s.script", value, a->kml->model);
      FILE *sf = fopen(script_path, "r");
      char *text = malloc(1 << 20);
      size_t got = sf && text ? fread(text, 1, (1 << 20) - 1, sf) : 0;
      if (sf) fclose(sf);
      if (!text || !got) { free(text); ok = false; break; }
      text[got] = 0;
      np_exact_advance(a, 100000);
      int status = np_script_run(a, text, &report);
      free(text);
      ok = status == NP_PROG_OK && report.checks > 0 && report.passed == report.checks;
      fprintf(stderr, "HP-%s script %s: %d/%d checks: %s\n", a->kml->model, value, report.passed, report.checks,
              ok ? "PASS" : "FAIL");
      if (!ok) fprintf(stderr, "%s\n%s", report.message, report.log);
      checked += report.checks;
    } else if (!strcmp(command, "expect")) {
      np_exact_advance(a, 100000);
      const char *display = np_display_text(a);
      char compact[128]; size_t n = 0;
      for (const char *d = display; *d && n + 1 < sizeof compact; ++d)
        if (!isspace((unsigned char)*d) && *d != ',') compact[n++] = *d;
      compact[n] = 0;
      ok = !strcmp(compact, value);
      fprintf(stderr, "HP-%s expected %s, observed %s: %s\n", a->kml->model,
              value, compact, ok ? "PASS" : "FAIL");
      ++checked;
    } else ok = false;
  }
  if (have_data_card) { unlink(data_card); scratch_untrack(data_card); }
  ok = ok && checked && !editing && !ferror(f);
  fclose(f);
  return ok;
}

static bool completed(np_app *a, unsigned before) {
  for (unsigned i = 0; i < 400 && a->card_busy; ++i) np_exact_advance(a, 10000);
  return !a->card_busy && a->card_completed == before + 1;
}

static bool reload(const char *kml, const char *model, char cards[2][4096],
                   unsigned sides, const char *scenario) {
  np_app *a = np_open(kml);
  if (!a) return false;
  np_exact_advance(a, 100000);
  bool ok = !strcmp(a->kml->model, model) && a->card_chip;
  for (unsigned side = 0; ok && side < sides; ++side) {
    unsigned before = a->card_completed;
    ok = np_card_insert(a, cards[side], false, true) && completed(a, before);
  }
  ok = ok && examples(a, scenario, false);
  np_close(a);
  return ok;
}

static int verify(const char *kml, const char *manifest, const char *id,
                  const char *scenario) {
  np_card_library *library = np_card_library_open(manifest);
  if (!library) return 1;
  char ids[128];
  if (strlen(id) >= sizeof ids) { np_card_library_close(library); return 1; }
  strcpy(ids, id);
  np_app *a = np_open(kml);
  bool ok = a != NULL;
  if (ok) np_exact_advance(a, 100000);
  unsigned sides = 0;
  for (char *part = strtok(ids, ","); ok && part; part = strtok(NULL, ",")) {
    size_t index = 0;
    while (index < np_card_count(library) &&
           strcmp(np_card_entry_at(library, index)->card, part)) ++index;
    ok = ++sides <= 2 && index < np_card_count(library) && np_card_load(a, library, index);
  }
  ok = ok && sides;
  if (ok && !scenario) {
    /* Read the stock HP-97 program-mode display through SST, not a guessed
     * memory/card opcode decoder. Useful for auditing foreign card formats. */
    ok = !strcmp(a->kml->model, "97");
    if (ok) {
      key(a, 24); /* RTN resets the program counter in RUN. */
      sim_set_switch(a->sim, 2, 0);
      np_exact_advance(a, 10000);
      for (unsigned step = 1; step <= 224; ++step) {
        key(a, 26); /* SST */
        printf("%s\n", np_display_text(a));
      }
    }
  } else if (ok) ok = examples(a, scenario, true);
  np_close(a); np_card_library_close(library);
  return ok ? 0 : 1;
}

int main(int argc, char **argv) {
  if (argc == 5 && !strcmp(argv[1], "--dump"))
    return verify(argv[2], argv[3], argv[4], NULL);
  if (argc == 6 && !strcmp(argv[1], "--verify"))
    return verify(argv[2], argv[3], argv[4], argv[5]);
  if (argc != 6) {
    fprintf(stderr, "usage: %s <97.kml> <listing> <examples> <new-card.xml|-> <67.kml>\n", argv[0]);
    return 2;
  }
  bool publish = strcmp(argv[4], "-") != 0;
  if (publish && access(argv[4], F_OK) == 0) { fprintf(stderr, "Refusing existing output\n"); return 2; }
  np_app *a = np_open(argv[1]);
  if (!a || strcmp(a->kml->model, "97")) { np_close(a); return 2; }
  np_exact_advance(a, 100000);
  sim_set_switch(a->sim, 1, 0); /* printer MAN */
  unsigned steps = listing(a, argv[2]);
  bool ok = steps && examples(a, argv[3], false);
  unsigned sides = steps > 112 ? 2 : 1;
  char temporary[2][4096] = {{0}}, output[2][4096] = {{0}};
  unsigned published = 0;
  for (unsigned side = 0; ok && side < sides; ++side) {
    int n = snprintf(output[side], sizeof output[side], "%s%s", argv[4], side ? ".side2.xml" : "");
    if (n <= 0 || (size_t)n >= sizeof output[side]) { ok = false; break; }
    if (publish && access(output[side], F_OK) == 0) { ok = false; break; }
    if (!publish) {
      /* Unpublished sides never touch the current directory. */
      if (!scratch_file(temporary[side], sizeof temporary[side], "np-stamped-card")) { ok = false; break; }
      continue;
    }
    /* Publish temporaries must share the output's filesystem for link(). */
    n = snprintf(temporary[side], sizeof temporary[side], "%s.XXXXXX", output[side]);
    int fd = n > 0 && (size_t)n < sizeof temporary[side] ? mkstemp(temporary[side]) : -1;
    if (fd < 0) { temporary[side][0] = 0; ok = false; break; }
    close(fd);
    if (!scratch_init() || !scratch_track(temporary[side])) { ok = false; break; }
  }
  if (ok) {
    sim_set_switch(a->sim, 2, 0);
    np_exact_advance(a, 10000);
    for (unsigned side = 0; ok && side < sides; ++side) {
      unsigned before = a->card_completed;
      ok = np_card_insert(a, NULL, true, false) && completed(a, before) &&
           save_recorded_card(a, temporary[side]);
      fprintf(stderr, "ROM write side %u/%u: %s\n", side + 1, sides, ok ? "PASS" : "FAIL");
    }
  }
  np_close(a);
  ok = ok && reload(argv[1], "97", temporary, sides, argv[3]) &&
             reload(argv[5], "67", temporary, sides, argv[3]);
  /* Each link is no-replace, but the pair is not an atomic transaction.
   * Once a destination is visible, another writer may replace it. There is
   * no race-free conditional unlink by inode, so never roll back public
   * paths. A later link failure leaves partial publication for inspection. */
  for (unsigned side = 0; ok && publish && side < sides; ++side) {
    if (link(temporary[side], output[side])) ok = false;
    else ++published;
  }
  if (!ok && published)
    fprintf(stderr, "FAILED: partial publication (%u/%u links); destination paths preserved\n",
            published, sides);
  for (unsigned side = 0; side < sides; ++side)
    if (temporary[side][0]) { unlink(temporary[side]); scratch_untrack(temporary[side]); }
  fprintf(stderr, "%s\n", ok ? "ROM-written card passed cross-model execution checks" :
          published ? "Publication incomplete; inspect destination paths before retrying" :
                      "FAILED: no card published by this invocation");
  return ok ? 0 : 1;
}
