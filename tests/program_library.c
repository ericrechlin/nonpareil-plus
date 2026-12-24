#include "hp41_listing.h"
/* SPDX-License-Identifier: GPL-2.0-or-later */
/* Program Library (native/program_library.h) on a staged library.

   np-program-library-test CALCULATORS MANIFEST [--catalog-only | --rom-shard NUMBER TOTAL | --translation-only]

   Every entry resolves, parses and names its own model; the model filter
   gives each calculator exactly the listings the loader accepts; a sample
   (the first listing of each book and model, every listing with a
   correction note, and compatibility loads on the 25C/33C/38C) is keyed in
   through the calculator's keyboard; the bridge JSON is filtered; a listing
   that does not match its manifest hash is refused, and so is a manifest
   with a path outside its directory. */
#include "program_library.h"
#include "program_translate.h"
#include "program_model.h"
#include "hp65_card.h"
#include "hp41_program.h"
#include "proc_capricorn.h"
#include "hp75_hpil.h"
#include "panamatik.h"
#include <errno.h>
#include <unistd.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

static int failures;
#define CHECK(cond, ...) do { if (!(cond)) { failures++; printf("FAIL "); printf(__VA_ARGS__); printf("\n"); } } while (0)
typedef struct {
  size_t next, shard, total;
  size_t hp75_next;   /* the HP-75 programs take turns of their own: the sample shard always has one */
  bool report_cases;
  int keyed, raw, raw_tight;
} rom_run;

static void load_on(rom_run *run, const char *calculators, const np_program_library *lib,
                    size_t i, const char *model) {
  if (run->next++ % run->total != run->shard)
    return;
  np_app *a = open_model(calculators, model);
  const np_program_entry *e = np_program_library_entry(lib, i);
  CHECK(a, "cannot open model %s", model);
  if (!a) return;
  static np_prog_report r;
  int status = np_program_library_load(a, lib, i, true, &r);
  if (run->report_cases)
    printf("CASE\t%s\t%s\t%d\t%d\t%d\n",
           e->file, model, status, r.steps_loaded, r.steps_verified);
  if (np_program_entry_hp41(e)) {
    CHECK(status == NP_PROG_OK || strstr(r.message, "Not enough program memory"),
          "%s / %s: %s", np_program_library_book(lib, e->book)->id, e->title, r.message);
    run->raw += status == NP_PROG_OK;
    run->raw_tight += status != NP_PROG_OK;
  } else {
    CHECK(status == NP_PROG_OK, "%s / %s on %s: %s",
          np_program_library_book(lib, e->book)->id, e->title, model, r.message);
    /* Use the calculator's stored-step count rather than equating rows with steps. */
    if (status == NP_PROG_OK)
      CHECK(r.steps_loaded == (int)e->steps, "%s / %s on %s: keyed %d steps, manifest %u",
            np_program_library_book(lib, e->book)->id, e->title, model, r.steps_loaded, e->steps);
    run->keyed++;
  }
  np_close(a);
}

/* ---- HP-75 BASIC programs (format "hp75") --------------------------------
   Each is loaded through the library, read back with PLIST to a DOSLINK file
   (the HP-75's own LIST form, which the listing is) and its worked example
   replayed from the listing's .script (RUN typed first, unless its first
   step is a type:): "key: BACK" presses one key (or "key: N", the
   key-buffer code N); "type: TEXT" types TEXT and RTN
   (two emulated seconds after the display it answers, as a person would),
   "show: TEXT" runs until the display line holds TEXT (600 emulated
   seconds at most). For the Graphics book's plot programs: "load: NN" types
   listing NN of the same book into this HP-75 as the library does (an edit
   program, to make the plot's data file), and "plot: FILE" compares what
   the HP-75 has sent to DOSLINK, its loop's stand-in for the plotter, with
   FILE beside the script (NP_HP75_PLOT_SAVE=1 writes FILE.new instead). */
static char *slurp(const char *path, size_t *n);
static void hp75_run(np_app *a, double seconds) { sim_advance(a->sim, (unsigned)(seconds * 100000)); }
static void hp75_settle(np_app *a, double most) {
  hp75_t *m = capricorn_machine(a->sim);
  for (double t = 0; t < most; t += 0.01) {
    hp75_run(a, 0.01);
    if (m->light_sleep && !hp75_key_pending(m)) break;
  }
}
/* Types TEXT ("\n" is RTN) and runs until the HP-75 has taken every key, no
   further: a program's next display is the example's to wait for. */
static void hp75_keys(np_app *a, const char *text) {
  hp75_t *m = capricorn_machine(a->sim);
  for (; *text; text++) {
    capricorn_type(a->sim, *text == '\n' ? 13 : (unsigned char)*text);
    for (double t = 0; t < 5 && hp75_key_pending(m); t += 0.01) hp75_run(a, 0.01);
  }
}
static const char *hp75_line(np_app *a) {
  static hp75_display_t d;
  capricorn_display(a->sim, &d);
  return d.line;
}
/* The listing's program lines (after its headers), as one string. */
static char *hp75_program_text(const char *path) {
  size_t n;
  char *s = slurp(path, &n);
  if (!s) return NULL;
  char *p = s;
  while (*p && !(*p >= '0' && *p <= '9')) p = strchr(p, '\n') ? strchr(p, '\n') + 1 : p + strlen(p);
  memmove(s, p, strlen(p) + 1);
  return s;
}
/* A freshly started HP-75 with its clock set; NULL (and a failure) without its ROMs.
   The I/O Utilities programs use the words of the book's LEX file, which the
   library loads first, as their notes tell the user to. */
static np_app *hp75_fresh(const char *calculators, const np_program_library *lib, const char *file) {
  np_app *a = open_model(calculators, "75c");
  CHECK(a, "cannot open the HP-75");
  if (!a) return NULL;
  capricorn_reg_t *reg = capricorn_reg(a->sim);
  if (!reg || !reg->rom_ok) {
    CHECK(0, "%s: no HP-75 ROMs", file);
    np_close(a);
    return NULL;
  }
  hp75_run(a, 3);
  hp75_keys(a, "12092026120000\n");        /* the cold start asks for the date and time */
  hp75_settle(a, 3);
  if (!strncmp(file, "ul75/io/", 8)) {
    static np_prog_report r;
    size_t i = 0, count = np_program_library_count(lib);
    while (i < count && strcmp(np_program_library_entry(lib, i)->file, "lex75/HPILCMDS.75")) i++;
    CHECK(i < count && np_program_library_load(a, lib, i, false, &r) == NP_PROG_OK, "%s: HPILCMDS did not load: %s",
          file, r.message);
  }
  return a;
}
/* An HP-75 LEX file: Load Program copies it in while the user's ASSIGN IO and
   PRINTER IS name DOSLINK, which work as before after it. */
static void hp75_file_load(rom_run *run, const char *calculators, const np_program_library *lib, size_t i) {
  if (run->hp75_next++ % run->total != run->shard)
    return;
  const np_program_entry *e = np_program_library_entry(lib, i);
  np_app *a = hp75_fresh(calculators, lib, e->file);
  if (!a) return;
  char out[] = "/tmp/np-hp75-lex-XXXXXX";
  int fd = mkstemp(out);
  CHECK(fd >= 0, "mkstemp");
  if (fd >= 0) close(fd);
  np_hp75_hpil h = {.devices = NP_HP75_DOSLINK};
  snprintf(h.dos_out, sizeof h.dos_out, "%s", out);
  np_hp75_set_hpil(a, &h);
  const char *setup[] = {"\x83", "ASSIGN IO ':DL'\n", "PRINTER IS ':DL'\n"};
  for (int k = 0; k < 3; k++) {
    hp75_keys(a, setup[k]);
    hp75_settle(a, 3);
  }
  static np_prog_report r;
  int status = np_program_library_load(a, lib, i, false, &r);
  char said[64];
  snprintf(said, sizeof said, "%s (LEX, %u bytes)", e->name, e->bytes);
  CHECK(status == NP_PROG_OK && np_hp75_has_file(a, e->name) && strstr(r.message, said), "%s: %s", e->file, r.message);
  hp75_keys(a, "PRINT \"AFTER\"\n");
  hp75_settle(a, 10);
  size_t n;
  char *got = slurp(out, &n);
  CHECK(got && strstr(got, "AFTER"), "%s: PRINTER IS ':DL' no longer prints after the load", e->file);
  free(got);
  unlink(out);
  np_close(a);
}
static void hp75_example(rom_run *run, const char *calculators, const np_program_library *lib, size_t i) {
  if (run->hp75_next++ % run->total != run->shard)
    return;
  const np_program_entry *e = np_program_library_entry(lib, i);
  int before = failures;
  /* The read-back has an HP-75 of its own (it leaves PRINTER IS ':DL'): the
     example runs on one the library alone has prepared, as a user's. */
  np_app *a = hp75_fresh(calculators, lib, e->file);
  if (!a) return;
  char out[] = "/tmp/np-hp75-plist-XXXXXX";
  int fd = mkstemp(out);
  CHECK(fd >= 0, "mkstemp");
  if (fd < 0) { np_close(a); return; }
  close(fd);
  np_hp75_hpil h = {.devices = NP_HP75_DOSLINK};
  snprintf(h.dos_out, sizeof h.dos_out, "%s", out);
  np_hp75_set_hpil(a, &h);
  hp75_keys(a, "\x83");
  hp75_settle(a, 2);
  hp75_keys(a, "ASSIGN IO\n");
  hp75_settle(a, 3);
  hp75_keys(a, "DL\n");
  hp75_settle(a, 3);
  static np_prog_report r;
  int status = np_program_library_load(a, lib, i, true, &r);
  CHECK(status == NP_PROG_OK && r.steps_loaded == (int)e->steps, "%s: %s (%d of %u lines)", e->file, r.message,
        r.steps_loaded, e->steps);
  char path[8192], command[64];
  size_t n;
  np_program_library_path(lib, i, path, sizeof path);
  if (status == NP_PROG_OK) {
    const char *commands[] = {"PRINTER IS ':DL'\n", "PWIDTH INF\n", command};
    snprintf(command, sizeof command, "PLIST '%s'\n", e->name);
    for (int k = 0; k < 3; k++) {
      hp75_keys(a, commands[k]);
      hp75_settle(a, 60);
    }
    char *want = hp75_program_text(path), *got = slurp(out, &n);
    for (char *c = got; c && *c; c++) if (*c == '\r') memmove(c, c + 1, strlen(c));
    if (want && got && strcmp(want, got)) {
      /* name the first line that differs */
      const char *w = want, *g = got;
      int line = 1;
      for (; *w && *g; line++) {
        const char *we = strchr(w, '\n'), *ge = strchr(g, '\n');
        size_t wn = we ? (size_t)(we - w) : strlen(w), gn = ge ? (size_t)(ge - g) : strlen(g);
        if (wn != gn || memcmp(w, g, wn)) {
          printf("%s: listing line %d is [%.*s], the HP-75 lists [%.*s]\n", e->file, line, (int)wn, w, (int)gn, g);
          break;
        }
        if (!we || !ge) break;
        w = we + 1;
        g = ge + 1;
      }
    }
    CHECK(want && got && !strcmp(want, got), "%s: PLIST does not read back as the listing", e->file);
    free(want);
    free(got);
  }
  unlink(out);
  np_close(a);
  a = status == NP_PROG_OK ? hp75_fresh(calculators, lib, e->file) : NULL;
  if (a) {
    status = np_program_library_load(a, lib, i, true, &r);
    CHECK(status == NP_PROG_OK, "%s: second load: %s", e->file, r.message);
  }
  /* The worked example, from the source tree (scripts are not staged). */
  snprintf(path, sizeof path, "%s/pacs/programs-ul-75/%s", NP_SOURCE_DIR, e->file + strlen("ul75/"));
  snprintf(path + strlen(path) - 4, 8, ".script");
  char *script = a && status == NP_PROG_OK ? slurp(path, &n) : NULL;
  CHECK(script || status != NP_PROG_OK, "%s: no example script", e->file);
  int shown = 0;
  /* A plot example has DOSLINK on the loop (the script assigns it and makes
     it the PRINTER IS device): what it receives is the plot */
  char plotted[] = "/tmp/np-hp75-plot-XXXXXX";
  bool plots = script && strstr(script, "\nplot: ");
  if (plots) {
    int pfd = mkstemp(plotted);
    CHECK(pfd >= 0, "mkstemp");
    if (pfd >= 0) {
      close(pfd);
      np_hp75_hpil p = {.devices = NP_HP75_DOSLINK};
      snprintf(p.dos_out, sizeof p.dos_out, "%s", plotted);
      np_hp75_set_hpil(a, &p);
    } else
      plots = false;
  }
  /* RUN first, unless the example begins at the prompt (a type: first: to
     change a line, such as an integrand, before its own type: RUN) */
  char *first = script;
  while (first && *first == '#') first = strchr(first, '\n') ? strchr(first, '\n') + 1 : NULL;
  while (first && strncmp(first, "type:", 5) && strncmp(first, "show:", 5))
    first = strchr(first, '\n') ? strchr(first, '\n') + 1 : NULL;
  if (script && (!first || strncmp(first, "type:", 5)))
    hp75_keys(a, "RUN\n");
  for (char *line = script, *next; line && *line && failures == before; line = next) {
    next = strchr(line, '\n');
    if (next) *next++ = 0;
    if (!strncmp(line, "type:", 5)) {
      /* as a person reads the display first: a key during DISP's DELAY is lost */
      hp75_run(a, 2);
      hp75_keys(a, line[5] ? line + 6 : "");
      hp75_keys(a, "\n");
    } else if (!strncmp(line, "key: ", 5)) {
      /* one key and no RTN: BACK, or a key-buffer code in decimal */
      char key[2] = {(char)(strcmp(line + 5, "BACK") ? atoi(line + 5) : 8), 0};
      CHECK(*key, "%s: no such key [%s]", e->file, line + 5);
      hp75_run(a, 2);
      hp75_keys(a, key);
    } else if (!strncmp(line, "load: ", 6)) {
      /* another listing of the book, typed in at the prompt */
      size_t dir = strrchr(e->file, '/') - e->file + 1, j = 0, count = np_program_library_count(lib);
      for (; j < count; j++) {
        const char *f = np_program_library_entry(lib, j)->file;
        if (!strncmp(f, e->file, dir) && !strncmp(f + dir, line + 6, strlen(line + 6)) &&
            f[dir + strlen(line + 6)] == ' ')
          break;
      }
      CHECK(j < count, "%s: no listing %s in its book", e->file, line + 6);
      if (j < count) {
        hp75_run(a, 2);
        status = np_program_library_load(a, lib, j, true, &r);
        CHECK(status == NP_PROG_OK, "%s: load %s: %s", e->file, line + 6, r.message);
      }
    } else if (!strncmp(line, "plot: ", 6)) {
      hp75_settle(a, 10);
      char golden[8192];
      snprintf(golden, sizeof golden, "%.*s%s", (int)(strrchr(path, '/') - path + 1), path, line + 6);
      size_t gn = 0, pn = 0;
      char *want = slurp(golden, &gn), *got = plots ? slurp(plotted, &pn) : NULL;
      if (getenv("NP_HP75_PLOT_SAVE")) {
        strcat(golden, ".new");
        FILE *f = fopen(golden, "wb");
        CHECK(f && got, "%s: cannot write %s", e->file, golden);
        if (f) {
          if (got) fwrite(got, 1, pn, f);
          fclose(f);
        }
        printf("%s: plot (%zu bytes) saved as %s\n", e->file, pn, golden);
      } else
        CHECK(want && got && gn == pn && !memcmp(want, got, gn), "%s: the plot (%zu bytes) is not %s (%zu bytes)",
              e->file, pn, line + 6, gn);
      free(want);
      free(got);
      shown++;
    } else if (!strncmp(line, "show: ", 6)) {
      double t = 0;
      static char seen[100];
      for (; t < 600 && !strstr(hp75_line(a), line + 6); t += 0.01) {
        hp75_run(a, 0.01);
        if (getenv("NP_HP75_EXAMPLE_TRACE") && strcmp(seen, hp75_line(a)))
          printf("  [%s]\n", strcpy(seen, hp75_line(a)));
      }
      CHECK(t < 600, "%s: the example never showed [%s]; the HP-75 shows [%s]", e->file, line + 6, hp75_line(a));
      shown++;
    }
  }
  free(script);
  if (plots) unlink(plotted);
  if (status == NP_PROG_OK && failures == before) {
    printf("%s: %u lines typed and read back, example: %d displays as the book's\n", e->file, e->steps, shown);
    run->keyed++;
  }
  if (a) np_close(a);
}

static void check_rom(rom_run *run, const char *calculators, const np_program_library *lib) {
  size_t count = np_program_library_count(lib);
  for (size_t i = 0; i < count; i++) {
    const np_program_entry *e = np_program_library_entry(lib, i);
    /* Select from the complete manifest, then distribute the selected loads. */
    bool first = !i || np_program_library_entry(lib, i - 1)->book != e->book ||
                 strcmp(np_program_library_entry(lib, i - 1)->model, e->model);
    if (np_program_entry_hp41(e)) {
      if (first) load_on(run, calculators, lib, i, e->model);
      continue;
    }
    if (np_program_entry_hp75_raw(e)) {
      hp75_file_load(run, calculators, lib, i);
      continue;
    }
    if (np_program_entry_hp75(e)) {        /* every one: its worked example is the check */
      hp75_example(run, calculators, lib, i);
      continue;
    }
    if (first || *e->note) load_on(run, calculators, lib, i, e->model);
    if (first && !strcmp(e->model, "25")) load_on(run, calculators, lib, i, "25c");
    if (first && !strcmp(e->model, "33e")) load_on(run, calculators, lib, i, "33c");
    if (first && !strcmp(e->model, "38e")) load_on(run, calculators, lib, i, "38c");
  }
  printf("%d listings keyed in and verified, %d HP-41 programs imported, %d needing a smaller SIZE first\n",
         run->keyed, run->raw, run->raw_tight);
}

static char *slurp(const char *path, size_t *n) {
  FILE *f = fopen(path, "rb");
  if (!f) return NULL;
  fseek(f, 0, SEEK_END);
  long size = ftell(f);
  rewind(f);
  char *s = malloc((size_t)size + 1);
  if (s && fread(s, 1, (size_t)size, f) == (size_t)size) s[size] = 0; else { free(s); s = NULL; }
  fclose(f);
  if (s) *n = (size_t)size;
  return s;
}

/* Write a copy of the manifest beside it with one substitution. */
static bool variant(const char *manifest, const char *out, const char *from, const char *to) {
  size_t n;
  char *s = slurp(manifest, &n);
  char *at = s ? strstr(s, from) : NULL;
  FILE *f = at ? fopen(out, "wb") : NULL;
  bool ok = f && fwrite(s, 1, (size_t)(at - s), f) == (size_t)(at - s) && fputs(to, f) >= 0 && fputs(at + strlen(from), f) >= 0;
  if (f) ok = !fclose(f) && ok;
  free(s);
  return ok;
}

/* model is one of the "|"-separated models in list. */
static bool model_in(const char *list, const char *model) {
  size_t n = strlen(model);
  for (const char *p = list; *p;) {
    size_t w = strcspn(p, "|");
    if (w == n && !strncmp(p, model, n)) return true;
    p += w; if (*p == '|') p++;
  }
  return false;
}

static void check_hp25_applications(const char *calculators, const np_program_library *lib) {
  static const struct { const char *file, *script; } examples[] = {
    {"HP25-AP28.txt",
     "model: 29c\nkeys: f #11 4 7.3 STO 0 1.9879 STO 1 7.4 STO 2 2.0015 STO 3 f #32\n"
     "keys: 7.37 R/S => 1.9974\n"},
    {"HP25-AP48.txt",
     "model: 29c\nkeys: 54000 STO 0 118000 STO 1 17 CHS STO 2 f #32\n"
     "keys: 55750 ENTER 119300 R/S => 1293.45\nwait: 3\nkeys: R/S => 1754.85\nwait: 3\n"
     "keys: 57450 ENTER 120500 R/S => 2568.32\nwait: 3\nkeys: R/S => 3399.44\n"},
  };
  for (size_t m = 0; m < sizeof examples / sizeof examples[0]; m++) {
    size_t i, count = np_program_library_count(lib);
    for (i = 0; i < count; i++) {
      const np_program_entry *entry = np_program_library_entry(lib, i);
      const char *name = strrchr(entry->file, '/');
      if (!strcmp(entry->model, "25") && !strcmp(name ? name + 1 : entry->file, examples[m].file))
        break;
    }
    np_app *a = open_model(calculators, "29c");
    CHECK(a && i < count, "HP-25 Applications translation: missing %s or HP-29C", examples[m].file);
    if (a && i < count) {
      static np_prog_report r;
      static np_script_report run;
      int status = np_program_library_load(a, lib, i, true, &r);
      CHECK(status == NP_PROG_OK && r.steps_verified == 98 && strstr(r.message, "source steps"),
            "%s to HP-29C: %s", examples[m].file, r.message);
      if (status == NP_PROG_OK)
        CHECK(np_script_run(a, examples[m].script, &run) == NP_PROG_OK,
              "published HP-25 %s example on HP-29C: %s", examples[m].file, run.log);
    }
    if (a) np_close(a);
  }
}

static void check_hp11c_translation(const char *calculators, const np_program_library *lib) {
  size_t count = np_program_library_count(lib), coordinates = count, statistics = count;
  for (size_t i = 0; i < count; i++) {
    const np_program_entry *entry = np_program_library_entry(lib, i);
    if (strcmp(entry->model, "11c")) continue;
    if (!strcmp(entry->file, "hp11c-solutions/01 Coordinate Transformations.txt")) coordinates = i;
    if (!strcmp(entry->file, "hp11c-solutions/14 Analysis of Variance (One Way).txt")) statistics = i;
  }

  np_app *a = open_model(calculators, "15c");
  CHECK(a && coordinates < count && statistics < count, "HP-11C translation fixtures missing");
  if (!a) return;
  if (coordinates < count && statistics < count) {
    static np_prog_report r;
    static np_script_report run;
    int status = np_program_library_load(a, lib, coordinates, true, &r);
    CHECK(status == NP_PROG_OK && r.steps_verified == 44 && strstr(r.message, "Translated HP-11C to HP-15C"),
          "HP-11C coordinate translation: %s", r.message);

    const char *example = "model: 15c\nkeys: f #45 g 7 f 7 4\n"
      "keys: 7 ENTER 4 CHS A => 7.0000\nkeys: 27 R/S => 1.0000\n"
      "keys: 9 CHS ENTER 7 B => -9.2622\nkeys: R/S => 17.0649\n";
    CHECK(np_script_run(a, example, &run) == NP_PROG_OK, "HP-11C worked example: %s", run.log);

    status = np_program_library_load(a, lib, statistics, true, &r);
    CHECK(status == NP_PROG_OK && strstr(r.message, "Translated HP-11C to HP-15C"),
          "translation of the keyboard statistics listing: %s", r.message);
    if (status == NP_PROG_OK)
      CHECK(np_script_run(a, "keys: f 7 2\nkeys: GSB A 10 Σ+ => 1.00\n"
                            "keys: 8 Σ+ 5 Σ+ 12 Σ+ 14 Σ+ 11 Σ+ => 6.00\n"
                            "keys: GSB B => 60.00\n", &run) == NP_PROG_OK,
            "HP-11C program reads the HP-15C keyboard sums: %s", run.log);
  }
  np_close(a);
}

static void check_command_translation(const char *calculators) {
  static np_program source;
  static np_prog_report r;
  char error[256];
  CHECK(np_program_parse("model: 55\n01 31\n02 23\n03 34\n04 02\n05 61\n", &source, error, sizeof error),
        "HP-55 source: %s", error);
  CHECK(np_program_translate(&source, "15c", &r) && source.count == 3 &&
        !strcmp(source.step[0].code[0], "43") && !strcmp(source.step[0].code[1], "13") &&
        !strcmp(source.step[1].code[0], "45") && atoi(source.step[1].code[1]) == 2,
        "HP-55 stored prefixes merge into LOG and RCL 2: %s", r.message);
  CHECK(np_program_translate(&source, "55", &r) && source.count == 5 &&
        !strcmp(source.step[0].code[0], "31") && !strcmp(source.step[1].code[0], "23") &&
        !strcmp(source.step[2].code[0], "34") && !strcmp(source.step[3].code[0], "02"),
        "HP-55 stores the same commands in separate steps: %s", r.message);
  CHECK(!np_program_translate(&source, "12c", &r) && source.count == 5 &&
        !strcmp(source.model, "55") && r.first_bad_step == 0 && strstr(r.message, "log"),
        "missing LOG is named and leaves the listing intact: %s", r.message);

  CHECK(np_program_parse("model: 55\n01 31\n02 23\n03 -04\n04 07\n", &source, error, sizeof error),
        "HP-55 absolute branch source: %s", error);
  CHECK(np_program_translate(&source, "25c", &r) && source.count == 3 &&
        source.step[1].count == 2 && atoi(source.step[1].code[1]) == 3,
        "after merging LOG, GTO 04 lands on its translated step 03: %s", r.message);
  CHECK(np_program_translate(&source, "55", &r) && source.count == 4 &&
        !strcmp(source.step[2].code[0], "-04"),
        "expanding LOG rebases the branch back to step 04: %s", r.message);

  CHECK(np_program_parse("model: 25c\n01 24 02\n02 23 03\n03 13 04\n",
                         &source, error, sizeof error) &&
        np_program_translate(&source, "55", &r) && source.count == 5 &&
        !strcmp(source.step[4].code[0], "-06"),
        "expanding register operations rebases the jump past the listing: %s", r.message);
  CHECK(np_program_translate(&source, "25c", &r) && source.count == 3 &&
        atoi(source.step[2].code[1]) == 4,
        "merging register operations restores the jump past the listing: %s", r.message);
  CHECK(np_program_parse("model: 55\n01 31\n02 23\n03 -02\n",
                         &source, error, sizeof error) &&
        !np_program_translate(&source, "25c", &r) &&
        strstr(r.message, "step 2 inside a merged command"),
        "jump into a merged command has no target step: %s", r.message);

  CHECK(np_program_parse("model: 55\n01 31\n02 -04\n03 -02\n04 01\n",
                         &source, error, sizeof error) &&
        np_program_translate(&source, "12c", &r) && source.count == 4 &&
        !strcmp(source.step[0].code[0], "43") && !strcmp(source.step[0].code[1], "34") &&
        !strcmp(source.step[1].code[2], "04") && !strcmp(source.step[2].code[2], "02"),
        "entering the branch half of an HP-55 conditional remains possible: %s", r.message);
  CHECK(np_program_translate(&source, "55", &r) && source.count == 4 &&
        !strcmp(source.step[0].code[0], "31") && !strcmp(source.step[1].code[0], "-04") &&
        !strcmp(source.step[2].code[0], "-02"),
        "reassembling the conditional preserves entry to its branch half: %s", r.message);

  CHECK(np_program_parse("model: 10c\n01 4\n02 5\n03 6\n04 20\n",
                         &source, error, sizeof error) &&
        np_program_translate(&source, "15c", &r) && source.count == 4 &&
        !strcmp(source.step[0].code[0], "4") && !strcmp(source.step[1].code[0], "5") &&
        !strcmp(source.step[2].code[0], "6") && !strcmp(source.step[3].code[0], "20"),
        "HP-10C literal digits and multiply retain their identities: %s", r.message);
  CHECK(np_program_parse("model: 15c\n001 43 44\n002 48\n003 49\n",
                         &source, error, sizeof error) &&
        np_program_translate(&source, "12c", &r) && source.count == 3 &&
        !strcmp(source.step[0].code[0], "43") && !strcmp(source.step[0].code[1], "25") &&
        source.step[1].count == 1 && !strcmp(source.step[1].code[0], "48") &&
        source.step[2].count == 1 && !strcmp(source.step[2].code[0], "49"),
        "HP-12C integer part, decimal point and sigma+ select the right command: %s", r.message);
  CHECK(np_program_parse("model: 12c\n01 42 12\n02 43 16\n",
                         &source, error, sizeof error) &&
        !np_program_translate(&source, "15c", &r) && strstr(r.message, "SIMPLE INTEREST") &&
        strstr(r.message, "DATE"), "Financial commands are refused by name: %s", r.message);
  CHECK(np_program_parse("model: 38e\n01 25 13\n02 25 14\n03 25 15\n04 25 1\n",
                         &source, error, sizeof error) &&
        np_program_translate(&source, "12c", &r) && source.count == 4 &&
        !strcmp(source.step[0].code[0], "43") && !strcmp(source.step[0].code[1], "13") &&
        !strcmp(source.step[1].code[0], "43") && !strcmp(source.step[1].code[1], "14") &&
        !strcmp(source.step[2].code[0], "43") && !strcmp(source.step[2].code[1], "15") &&
        !strcmp(source.step[3].code[0], "43") && !strcmp(source.step[3].code[1], "1"),
        "Cash-flow and linear-estimate mnemonics translate from HP-38E to HP-12C: %s", r.message);
  CHECK(np_program_translate(&source, "38e", &r) && source.count == 4 &&
        !strcmp(source.step[0].code[0], "25") && !strcmp(source.step[0].code[1], "13") &&
        !strcmp(source.step[1].code[0], "25") && !strcmp(source.step[1].code[1], "14") &&
        !strcmp(source.step[2].code[0], "25") && !strcmp(source.step[2].code[1], "15") &&
        !strcmp(source.step[3].code[0], "25") && !strcmp(source.step[3].code[1], "1"),
        "Cash-flow and linear-estimate mnemonics translate from HP-12C to HP-38E: %s", r.message);
  CHECK(np_program_parse("model: 38e\n01 22 25 14\n02 22 25 15\n", &source, error, sizeof error) &&
        np_program_translate(&source, "12c", &r) && source.count == 2 &&
        !strcmp(source.step[0].code[0], "45") && !strcmp(source.step[0].code[1], "43") &&
        !strcmp(source.step[0].code[2], "14") && !strcmp(source.step[1].code[2], "15"),
        "Cash-flow recall stays distinct from entering a cash flow: %s", r.message);
  CHECK(np_program_translate(&source, "38e", &r) && source.count == 2 &&
        !strcmp(source.step[0].code[0], "22") && !strcmp(source.step[0].code[1], "25") &&
        !strcmp(source.step[0].code[2], "14") && !strcmp(source.step[1].code[2], "15"),
        "HP-38E can recall both the cash flow and its repeat count: %s", r.message);
  CHECK(np_program_parse("model: 38e\n01 22 25 11\n02 22 25 12\n03 24 41\n",
                         &source, error, sizeof error) &&
        np_program_translate(&source, "12c", &r) && source.count == 3 &&
        !strcmp(source.step[0].code[0], "45") && !strcmp(source.step[0].code[1], "43") &&
        !strcmp(source.step[0].code[2], "11") && !strcmp(source.step[1].code[2], "12") &&
        !strcmp(source.step[2].code[0], "43") && !strcmp(source.step[2].code[1], "26"),
        "Calendar date differences and scaled financial recalls translate: %s", r.message);
  CHECK(np_program_parse("model: 15c\n001 44 24 u\n002 45 24 u\n", &source, error, sizeof error) &&
        np_program_translate(&source, "15c-192", &r) && source.count == 2 &&
        source.step[0].user && source.step[1].user &&
        !strcmp(source.step[0].code[1], "24") && !strcmp(source.step[1].code[1], "24"),
        "Parenthesized operands preserve the additional USER modifier: %s", r.message);

  CHECK(np_program_parse("model: 34c\n01 14 4\n02 15 5\n03 14 5\n",
                         &source, error, sizeof error) &&
        np_program_translate(&source, "15c", &r) && source.count == 3 &&
        !strcmp(source.step[0].code[0], "42") && !strcmp(source.step[0].code[1], "1") &&
        !strcmp(source.step[1].code[0], "42") && !strcmp(source.step[1].code[1], "3") &&
        !strcmp(source.step[2].code[0], "43") && !strcmp(source.step[2].code[1], "3"),
        "HP-34C rectangular and angle conversions remain distinct: %s", r.message);
  CHECK(np_program_parse("model: 95c\nA-001 61 35\nA-002 35 52\nA-003 61 39\n",
                         &source, error, sizeof error) &&
        np_program_translate(&source, "15c", &r) && source.count == 3 &&
        !strcmp(source.step[0].code[0], "44") && !strcmp(source.step[0].code[1], "24") &&
        !strcmp(source.step[1].code[0], "44") && !strcmp(source.step[1].code[1], "25") &&
        !strcmp(source.step[2].code[0], "43") && !strcmp(source.step[2].code[1], "2"),
        "HP-95C indirect and index storage remain distinct with hours conversion: %s", r.message);

  CHECK(np_program_parse("model: 15c\n001 2\n002 36\n003 3\n004 40\n005 43 32\n",
                         &source, error, sizeof error), "HP-15C source: %s", error);
  if (np_program_translate(&source, "95c", &r)) {
    np_app *a = open_model(calculators, "95c");
    np_prog_options opts = {.clear = true};
    CHECK(a && np_program_load(a, &source, &opts, &r) == NP_PROG_OK &&
          r.steps_verified == 5, "standard commands load into HP-95C slot A: %s", r.message);
    if (a) np_close(a);
    CHECK(np_program_translate(&source, "15c", &r) && source.count == 5 &&
          !source.step[0].program, "the HP-95C stored commands translate back: %s", r.message);
  } else {
    CHECK(false, "translate standard commands to the HP-95C: %s", r.message);
  }
  CHECK(np_program_parse("model: 25\n01 14 11 02\n", &source, error, sizeof error),
        "HP-25 display-format source: %s", error);
  CHECK(np_program_translate(&source, "67", &r) && source.count == 2 &&
        !strcmp(source.step[0].code[0], "31") && !strcmp(source.step[0].code[1], "23") &&
        !strcmp(source.step[1].code[0], "23") && !strcmp(source.step[1].code[1], "02"),
        "FIX 2 expands to the HP-67's mode step plus DSP 2: %s", r.message);
  CHECK(np_program_translate(&source, "25", &r) && source.count == 1 &&
        !strcmp(source.step[0].code[0], "14") && !strcmp(source.step[0].code[1], "11") &&
        !strcmp(source.step[0].code[2], "02"),
        "the HP-67 two steps group back into FIX 2: %s", r.message);
  CHECK(np_program_parse("model: 15c\n01 42 8 3\n", &source, error, sizeof error) &&
        np_program_translate(&source, "97", &r) && source.count == 2 &&
        !strcmp(source.step[0].code[0], "-12") &&
        !strcmp(source.step[1].code[0], "-63") && !strcmp(source.step[1].code[1], "03"),
        "SCI 3 expands to the HP-97's mode step plus DSP 3: %s", r.message);
  CHECK(np_program_parse("model: 67\n01 31 23\n02 23 04\n", &source, error, sizeof error) &&
        np_program_translate(&source, "15c", &r) && source.count == 1 &&
        !strcmp(source.step[0].code[0], "42") && !strcmp(source.step[0].code[1], "7") &&
        !strcmp(source.step[0].code[2], "4"),
        "the HP-67's FIX plus DSP 4 group into one HP-15C step: %s", r.message);
  CHECK(np_program_parse("model: 16c\n01 F\n02 31\n", &source, error, sizeof error) &&
        !np_program_translate(&source, "55", &r) && source.count == 2 &&
        !strcmp(source.model, "16c") && r.first_bad_step == 0 && strstr(r.message, "F"),
        "the HP-16C hexadecimal digit F is refused by name on the HP-55: %s", r.message);
  CHECK(np_program_parse("model: 67\n01 31 23\n02 41\n", &source, error, sizeof error) &&
        np_program_translate(&source, "55", &r) && source.count == 3 &&
        !strcmp(source.step[0].code[0], "24") && !strcmp(source.step[1].code[0], "02"),
        "the digitless HP-67 FIX uses the power-on precision on the HP-55: %s", r.message);

}

static void check_statistics_register_translation(const char *calculators) {
  static np_program listing;
  static np_prog_report load;
  static np_script_report run;
  const char *text = "model: 25\n01  8\n02  23 02\n03  25\n04  24 03\n"
                     "05  24 02\n06  51\n07  13 00\n";
  CHECK(np_program_parse(text, &listing, load.message, sizeof load.message) &&
        np_program_translate(&listing, "33e", &load), "HP-25 statistics translation: %s", load.message);
  np_app *a = open_model(calculators, "33e");
  CHECK(a, "open HP-33E for statistics translation");
  if (!a) return;
  CHECK(np_program_load(a, &listing, NULL, &load) == NP_PROG_OK,
        "load HP-33E statistics translation: %s", load.message);
  CHECK(np_script_run(a, "keys: R/S => 9.0000\n", &run) == NP_PROG_OK,
        "one sample plus the working register: %s", run.log);
  np_close(a);

  const char *mean = "model: 25\n01  14 21\n02  74\n";
  CHECK(np_program_parse(mean, &listing, load.message, sizeof load.message) &&
        np_program_translate(&listing, "11c", &load), "HP-25 MEAN translation: %s", load.message);
  a = open_model(calculators, "11c");
  CHECK(a, "open HP-11C for the HP-25 MEAN stack test");
  if (!a) return;
  CHECK(np_program_load(a, &listing, NULL, &load) == NP_PROG_OK,
        "load HP-25 MEAN translation: %s", load.message);
  CHECK(np_script_run(a, "keys: 2 ENTER 1 Σ+ 4 ENTER 3 Σ+\n"
                        "keys: 9 ENTER 1 + 11 ENTER 22 ENTER 33 ENTER 44\n"
                        "keys: R/S => 2.0000\nkeys: R↓ => 44.0000\n"
                        "keys: R↓ => 33.0000\nkeys: R↓ => 22.0000\n"
                        "keys: #43 #36 => 1.0000\n", &run) == NP_PROG_OK,
        "MEAN pushes one result and preserves LAST X: %s", run.log);
  np_close(a);

  const char *woodstock_mean = "model: 29c\n01  14 21\n02  74\n";
  CHECK(np_program_parse(woodstock_mean, &listing, load.message, sizeof load.message) &&
        np_program_translate(&listing, "11c", &load) && listing.count == 5,
        "HP-29C MEAN translation fits without scratch registers: %s", load.message);
  a = open_model(calculators, "11c");
  CHECK(a, "open HP-11C for the HP-29C MEAN stack test");
  if (!a) return;
  CHECK(np_program_load(a, &listing, NULL, &load) == NP_PROG_OK,
        "load HP-29C MEAN translation: %s", load.message);
  CHECK(np_script_run(a, "keys: 2 ENTER 1 Σ+ 4 ENTER 3 Σ+\n"
                        "keys: 9 ENTER 1 + 11 ENTER 22 ENTER 33 ENTER 44\n"
                        "keys: R/S => 2.0000\nkeys: R↓ => 3.0000\n"
                        "keys: R↓ => 22.0000\nkeys: R↓ => 11.0000\n"
                        "keys: #43 #36 => 44.0000\n", &run) == NP_PROG_OK,
        "MEAN replaces X and Y and saves the old X: %s", run.log);
  np_close(a);
}

static void check_top_level_return_translation(const char *calculators) {
  static np_program listing;
  static np_prog_report load;
  static np_script_report run;
  static const char woodstock[] = "model: 29c\n01  15 13 00\n02  01\n03  15 12\n04  02\n05  74\n";
  static const char numeric_entry[] = "keys: GSB 0 => 1.0000\nkeys: R/S => 2.0000\n";
  static const struct { const char *target, *listing, *script; } cases[] = {
    {"11c", woodstock, numeric_entry},
    {"34c", woodstock, numeric_entry},
    {"25", "model: 67\n01 32 22 11\n02 84\n03 32 25 11\n04 31 51\n"
           "05 22 31 12\n06 35 73\n07 35 22\n08 32 25 12\n09 34 07\n10 35 22\n",
     "keys: 2 R/S => 3.14\n"},
    {"25", "model: 67\n01 01\n02 32 22 11\n03 61\n04 84\n"
           "05 32 25 11\n06 02\n07 35 22\n",
     "keys: 4 R/S => 3.00\n"},
    {"10c", "model: 67\n01 01\n02 32 22 11\n03 03\n04 61\n05 84\n"
            "06 32 25 11\n07 02\n08 35 22\n",
     "keys: 4 R/S => 5.0000\n"},
    {"10c", "model: 55\n01 32\n02 -05\n03 01\n04 84\n05 02\n06 84\n",
     "keys: 2 ENTER 2 R/S => 2.0000\n"},
    {"67", "model: 34c\n01 13 0\n02 4\n03 51\n04 74\n05 25 13 0\n"
           "06 13 1\n07 3\n08 51\n09 25 12\n10 25 13 1\n"
           "11 13 2\n12 2\n13 51\n14 25 12\n15 25 13 2\n"
           "16 13 3\n17 1\n18 51\n19 25 12\n20 25 13 3\n"
           "21 25 73\n22 25 12\n", "keys: R/S => 13.14\n"},
    {"29c", "model: 67\n01 32 22 12\n02 03\n03 61\n04 84\n"
            "05 32 25 12\n06 35 73\n07 35 22\n", "keys: R/S => 6.14\n"},
    {"25", "model: 67\n01 32 22 12\n02 03\n03 61\n04 84\n"
           "05 32 25 12\n06 34 00\n07 35 62\n08 35 22\n", "keys: 2 STO 0 R/S => 3.50\n"},
    {"25", "model: 67\n01 04\n02 35 22\n03 05\n04 84\n",
     "keys: R/S => 4.00\nkeys: R/S => 5.00\n"},
    {"34c", "model: 65\n01 23\n02 11\n03 35 23\n04 01\n05 61\n06 24\n",
     "keys: 2 ENTER GSB A => 3.0000\nkeys: 3 ENTER 2 GSB A => 2.0000\n"},
    {"34c", "model: 65\n01 23\n02 11\n03 02\n04 24\n05 23\n06 11\n07 03\n08 24\n",
     "keys: GSB A => 2.0000\nkeys: GSB A => 3.0000\n"},
    {"67", "model: 33e\n01 12 04\n02 13 00\n03 74\n"
           "04 2\n05 15 12\n", "keys: R/S => 2.00\nkeys: R/S => 2.00\n"},
    {"67", "model: 33e\n01 13 04\n02 8\n03 13 00\n04 15 71\n"
           "05 13 02\n06 9\n07 13 00\n08 13 05\n",
     "keys: 0 R/S => 8.00\nkeys: 1 R/S => 9.00\n"},
    {"11c", "model: 33e\n01 1\n02 15 12\n03 2\n04 74\n",
     "keys: R/S => 1.0000\nkeys: R/S => 2.0000\n"},
    {"67", "model: 33e\n01 1\n02 51\n03 15 12\n",
     "keys: 0 ENTER R/S => 1.00\nkeys: R/S => 1.00\nkeys: R/S => 2.00\n"},
    {"11c", "model: 33e\n01 1\n02 51\n03 15 12\n",
     "keys: 0 ENTER R/S => 1.0000\nkeys: R/S => 1.0000\nkeys: R/S => 2.0000\n"},
    {"33e", "model: 29c\n01 12 00\n02 03\n03 51\n04 74\n"
            "05 15 13 00\n06 02\n07 15 12\n", "keys: R/S => 5.0000\n"},
    {"34c", "model: 25\n01 13 04\n02 08\n03 13 00\n04 15 71\n"
            "05 13 02\n06 09\n07 13 00\n08 13 05\n",
     "keys: 0 R/S => 8.0000\nkeys: 1 R/S => 9.0000\n"},
    {"95c", "model: 65\n01 01\n02 33\n03 61\n04 01\n05 34 01\n06 24\n",
     "keys: R/S => 2.00\nkeys: R/S => 4.00\n"},
    {"11c", "model: 29c\n01  15 13 00\n02  12 01\n03  15 12\n"
            "04  02\n05  74\n06  15 13 01\n07  01\n08  15 12\n09  74\n",
     numeric_entry},
    {"11c", "model: 29c\n01  15 13 00\n02  12 01\n03  03\n04  41\n05  15 12\n"
            "06  15 13 01\n07  01\n08  15 12\n09  02\n10  74\n11  15 12\n",
     "keys: GSB 0 => -2.0000\nkeys: GSB 1 => 1.0000\nkeys: R/S => 2.0000\n"},
    {"11c", "model: 29c\n01  15 13 00\n02  12 01\n03  03\n04  41\n05  15 12\n"
            "06  15 13 01\n07  01\n08  15 12\n09  02\n10  74\n11  04\n",
     "keys: GSB 0 => -2.0000\nkeys: GSB 1 => 1.0000\nkeys: R/S => 2.0000\nkeys: R/S => 4.0000\n"},
    {"11c", "model: 95c\nA-001  1\nA-002  61 53\nB-001  2\nB-002  35 0\n"
            "B-003  62 13\nB-004  61 53\nB-005  3\nB-006  64\n",
     "keys: GSB B => 2.0000\nkeys: R/S => 3.0000\n"},
    {"11c", "model: 65\n01  23\n02  11\n03  01\n04  24\n05  02\n06  84\n",
     "keys: GSB A => 1.0000\nkeys: R/S => 2.0000\n"},
    {"11c", "model: 65\n01  23\n02  11\n03  01\n04  24\n05  02\n06  84\n"
            "07  23\n08  12\n09  11\n10  03\n11  24\n",
     "keys: GSB A => 1.0000\nkeys: R/S => 2.0000\nkeys: GSB B => 3.0000\n"},
    {"11c", "model: 65\n01  23\n02  11\n03  01\n04  24\n05  23\n06  11\n07  02\n08  84\n",
     "keys: GSB A => 1.0000\nkeys: GSB A => 2.0000\n"},
    {"11c", "model: 65\n01  23\n02  15\n03  01\n04  24\n05  23\n06  14\n07  15\n08  02\n09  24\n"
            "10  23\n11  15\n12  03\n13  24\n14  04\n15  84\n",
     "keys: GSB D => 2.0000\nkeys: GSB E => 3.0000\nkeys: R/S => 4.0000\n"},
    {"11c", "model: 65\n01  23\n02  11\n03  01\n04  84\n05  02\n06  24\n07  03\n08  84\n"
            "09  23\n10  12\n11  11\n12  04\n13  84\n14  24\n",
     "keys: GSB A => 1.0000\nkeys: R/S => 2.0000\nkeys: R/S => 3.0000\n"
     "keys: GSB B => 1.0000\nkeys: R/S => 4.0000\n"},
    {"34c", "model: 95c\nA-001  1\nA-002  61 53\nB-001  2\nB-002  61 53\n"
            "B-003  3\nB-004  64\n",
     "keys: GSB B => 2.0000\nkeys: R/S => 3.0000\n"},
  };
  for (unsigned i = 0; i < sizeof cases / sizeof cases[0]; i++) {
    CHECK(np_program_parse(cases[i].listing, &listing, load.message, sizeof load.message) &&
          np_program_translate(&listing, cases[i].target, &load), "return translation: %s", load.message);
    np_app *a = open_model(calculators, cases[i].target);
    CHECK(a, "open HP-%s for return translation", cases[i].target);
    if (!a) continue;
    CHECK(np_program_load(a, &listing, NULL, &load) == NP_PROG_OK,
          "load HP-%s return translation: %s", cases[i].target, load.message);
    CHECK(np_script_run(a, cases[i].script, &run) == NP_PROG_OK,
          "resume after a translated top-level RTN: %s", run.log);
    np_close(a);
  }
}

static void check_spice_restart(const char *calculators) {
  static np_program listing;
  static np_prog_report load;
  static np_script_report run;
  static const char source[] =
      "model: 33e\n01 15 73\n02 24 0\n03 51\n04 3\n05 14 3\n06 15 33\n07 23 0\n";
  static const char script[] =
      "keys: .192743568 STO 0\nkeys: R/S => 0.07\nkeys: R/S => 0.14\nkeys: R/S => 0.34\n";
  static const struct { const char *model, *setup; } cases[] = {
    {"19c", "keys: #16 #13 #53\n"},
    {"29c", "keys: #14 #11 #63\n"},
    {"67", "keys: #31 #23 #23 #73\n"},
    {"97", "keys: #-11 #-63 #-53\n"},
  };
  for (unsigned i = 0; i < sizeof cases / sizeof cases[0]; i++) {
    const char *model = cases[i].model;
    CHECK(np_program_parse(source, &listing, load.message, sizeof load.message) &&
          np_program_translate(&listing, model, &load), "translate HP-33E restart: %s", load.message);
    np_app *a = open_model(calculators, model);
    CHECK(a, "open HP-%s for restart translation", model);
    if (!a) continue;
    CHECK(np_program_load(a, &listing, NULL, &load) == NP_PROG_OK,
          "load HP-%s restart translation: %s", model, load.message);
    char keys[sizeof script + 32];
    snprintf(keys, sizeof keys, "%s%s", cases[i].setup, script);
    CHECK(np_script_run(a, keys, &run) == NP_PROG_OK,
          "restart the HP-33E calculation on the HP-%s: %s", model, run.log);
    np_close(a);
  }
}

static void check_print_stop_translation(const char *calculators) {
  static np_program program;
  static np_prog_report load;
  static np_script_report run;
  const char *listing =
    "model: 97\n01 02\n02 -21\n03 03\n04 -55\n05 -14\n06 51\n07 35 01\n08 51\n";
  np_app *a = open_model(calculators, "55");
  CHECK(a, "open HP-55 for translated printing");
  if (!a) return;
  CHECK(np_program_parse(listing, &program, load.message, sizeof load.message) &&
        np_program_translate(&program, "55", &load) &&
        np_program_load(a, &program, NULL, &load) == NP_PROG_OK &&
        strstr(load.message, "Press R/S to continue"),
        "load a print instruction as a stop: %s", load.message);
  CHECK(np_script_run(a, "keys: R/S => 5.00\nkeys: R/S => 5.00\nkeys: 7 R/S => 7.00\n", &run) ==
        NP_PROG_OK, "print stop and the original input stop both resume: %s", run.log);
  np_close(a);
}

static void check_display_translation(const char *calculators) {
  static np_program program;
  static np_prog_report load;
  static np_script_report run;
  const struct { const char *target, *listing, *answer; } cases[] = {
    {"11c", "model: 67\n01 23 04\n02 35 73\n03 84\n", "keys: R/S => 3.1416\n"},
    {"11c", "model: 67\n01 31 23\n02 23 04\n03 32 23\n04 35 73\n05 84\n",
     "keys: R/S => 3.1416 00\n"},
    {"67", "model: 12c\n01 42 48\n02 1\n03 31\n", "keys: R/S => 1.000000 00\n"},
  };
  for (size_t i = 0; i < sizeof cases / sizeof cases[0]; i++) {
    np_app *a = open_model(calculators, cases[i].target);
    CHECK(a, "open a calculator for display format translation");
    if (!a) continue;
    CHECK(np_program_parse(cases[i].listing, &program, load.message, sizeof load.message) &&
          np_program_translate(&program, cases[i].target, &load) &&
          np_program_load(a, &program, NULL, &load) == NP_PROG_OK,
          "load display format translation on the HP-%s: %s", cases[i].target, load.message);
    CHECK(np_script_run(a, cases[i].answer, &run) == NP_PROG_OK,
          "translated display format on the HP-%s: %s", cases[i].target, run.log);
    np_close(a);
  }
  const char *ambiguous = "model: 67\n01 31 51\n02 32 23\n03 23 04\n04 84\n";
  CHECK(np_program_parse(ambiguous, &program, load.message, sizeof load.message) &&
        !np_program_translate(&program, "11c", &load) &&
        strstr(load.message, "different display settings"),
        "refuse a DSP following two possible display modes: %s", load.message);
}

static void check_translated_register_capacity(const char *calculators, const np_program_library *lib) {
  size_t i = 0, count = np_program_library_count(lib);
  while (i < count && strcmp(np_program_library_entry(lib, i)->file, "hp25-applications/HP25-AP11.txt")) i++;
  np_app *a = open_model(calculators, "10c");
  CHECK(i < count && a, "HP-10C register-capacity fixture");
  if (!a || i == count) { if (a) np_close(a); return; }

  static np_program prior;
  static np_prog_report load;
  static np_script_report run;
  CHECK(np_program_parse("model: 10c\n01  6\n02  31\n", &prior, load.message, sizeof load.message) &&
        np_program_load(a, &prior, NULL, &load) == NP_PROG_OK, "load the prior HP-10C program: %s", load.message);
  CHECK(np_program_library_load(a, lib, i, true, &load) != NP_PROG_OK && strstr(load.message, "R5"),
        "the translated HP-10C program needs R5: %s", load.message);
  CHECK(np_script_run(a, "keys: R/S => 6.0000\n", &run) == NP_PROG_OK,
        "a register-capacity refusal must restore the prior program: %s", run.log);
  np_close(a);

  const char *wedge = "ul6797/aero/67/06 Oblique Shock Angle for Wedge.txt";
  for (i = 0; i < count && strcmp(np_program_library_entry(lib, i)->file, wedge); i++) {}
  a = open_model(calculators, "11c");
  CHECK(a, "open HP-11C for register-capacity refusal");
  if (!a) return;
  CHECK(i < count && np_program_library_load(a, lib, i, true, &load) == NP_PROG_TOO_LONG &&
        strstr(load.message, "needs 8 registers to reach R7") && strstr(load.message, "4 available"),
        "HP-11C library load refuses a listing with an unavailable working register: %s", load.message);
  np_close(a);

  const char *projection = "ul6797/photo/97/11 Image Projection Data.txt";
  for (i = 0; i < count && strcmp(np_program_library_entry(lib, i)->file, projection); i++) {}
  a = open_model(calculators, "16c");
  CHECK(a, "open HP-16C in its power-on integer mode");
  if (!a) return;
  CHECK(i < count && np_program_library_load(a, lib, i, true, &load) == NP_PROG_TOO_LONG &&
        strstr(load.message, "needs 2 registers in floating-point mode to reach R1") &&
        strstr(load.message, "1 available"),
        "HP-16C library load checks the space needed in floating-point mode: %s", load.message);
  np_close(a);
}

static void check_slot_entries(const char *calculators) {
  static np_program listing;
  static np_prog_report load;
  static np_script_report run;
  const char *text = "model: 95c\nA-001  1\nA-002  61 53\nB-001  2\nB-002  61 53\n";
  CHECK(np_program_parse(text, &listing, load.message, sizeof load.message) &&
        np_program_translate(&listing, "11c", &load), "HP-95C slot translation: %s", load.message);
  np_app *a = open_model(calculators, "11c");
  CHECK(a, "open HP-11C for slot translation");
  if (!a) return;
  CHECK(np_program_load(a, &listing, NULL, &load) == NP_PROG_OK,
        "load two translated HP-95C slots: %s", load.message);
  CHECK(np_script_run(a, "keys: GSB A => 1.0000\nkeys: GSB B => 2.0000\n", &run) == NP_PROG_OK,
        "each HP-95C slot should have an entry key: %s", run.log);
  np_close(a);

  text = "model: 95c\nA-001  1\nA-002  61 53\nB-001  3\nB-002  64\n"
         "B-003  61 63 1\nB-004  2\nB-005  61 53\n";
  CHECK(np_program_parse(text, &listing, load.message, sizeof load.message) &&
        np_program_translate(&listing, "29c", &load), "HP-95C numeric slot translation: %s", load.message);
  a = open_model(calculators, "29c");
  CHECK(a, "open HP-29C for numeric slot translation");
  if (!a) return;
  CHECK(np_program_load(a, &listing, NULL, &load) == NP_PROG_OK,
        "load HP-95C slots on the HP-29C: %s", load.message);
  CHECK(np_script_run(a, "keys: GSB 2 => 3.00\nkeys: GSB 1 => 2.00\n", &run) == NP_PROG_OK,
        "keep the original numeric entry separate from its slot entry: %s", run.log);
  np_close(a);

  const char *loop = "model: 95c\nA-001 35 0\nA-002 64\nA-003 45 0\n"
                     "A-004 1\nA-005 59\nA-006 63 A\n";
  CHECK(np_program_parse(loop, &listing, load.message, sizeof load.message) &&
        np_program_translate(&listing, "11c", &load), "single-slot loop translation: %s", load.message);
  a = open_model(calculators, "11c");
  CHECK(a, "open HP-11C for the single-slot loop");
  if (!a) return;
  CHECK(np_program_load(a, &listing, NULL, &load) == NP_PROG_OK,
        "load the single-slot loop: %s", load.message);
  CHECK(np_script_run(a, "keys: 7 GSB A => 7.0000\nkeys: R/S => 8.0000\n"
                        "keys: R/S => 9.0000\n", &run) == NP_PROG_OK,
        "GTO A restarts the single HP-95C slot on the HP-11C: %s", run.log);
  np_close(a);

  text = "model: 95c\nA-001 53 1\nA-002 61 53\nA-003 1\nA-004 59\n"
         "A-005 64\nA-006 61 63 1\nA-007 2\n";
  CHECK(np_program_parse(text, &listing, load.message, sizeof load.message) &&
        np_program_translate(&listing, "11c", &load), "HP-95C implicit return: %s", load.message);
  a = open_model(calculators, "11c");
  CHECK(a, "open HP-11C for the single-slot implicit return");
  if (!a) return;
  CHECK(np_program_load(a, &listing, NULL, &load) == NP_PROG_OK,
        "load the single-slot implicit return: %s", load.message);
  CHECK(np_script_run(a, "keys: R/S => 2.0000\nkeys: R/S => 3.0000\n", &run) == NP_PROG_OK,
        "falling off the final subroutine returns to its caller: %s", run.log);
  np_close(a);
}

static void check_implicit_counter(const char *calculators) {
  static np_program listing;
  static np_prog_report load;
  static np_script_report run;
  const char *text = "model: 29c\n01  14 33\n02  01\n03  23 00\n04  15 24\n05  24 00\n06  74\n";
  CHECK(np_program_parse(text, &listing, load.message, sizeof load.message) &&
        np_program_translate(&listing, "95c", &load), "HP-29C loop counter translation: %s", load.message);
  np_app *a = open_model(calculators, "95c");
  CHECK(a, "open HP-95C for loop counter translation");
  if (!a) return;
  CHECK(np_program_load(a, &listing, NULL, &load) == NP_PROG_OK,
        "load translated loop counter: %s", load.message);
  CHECK(np_script_run(a, "keys: A => 2.00\n", &run) == NP_PROG_OK,
        "ISZ updates the register used by the rest of the translated program: %s", run.log);
  np_close(a);
}

static void check_indirect_register_range(const char *calculators) {
  static np_program listing;
  static np_prog_report report;
  CHECK(np_program_parse("model: 29c\n01  24 22\n02  74\n", &listing,
                         report.message, sizeof report.message), "indirect register fixture parses");
  CHECK(!np_program_translate(&listing, "95c", &report) && strstr(report.message, "R.5") &&
        !strcmp(listing.model, "29c"), "a narrower indirect range is refused: %s", report.message);
  const char *bounded = "model: 29c\n01  03\n02  23 00\n03  24 22\n04  74\n";
  CHECK(np_program_parse(bounded, &listing, report.message, sizeof report.message) &&
        np_program_translate(&listing, "95c", &report), "bounded access translates: %s", report.message);
  np_app *a = open_model(calculators, "95c");
  CHECK(a, "open HP-95C for the bounded access");
  if (!a) return;
  static np_script_report run;
  CHECK(np_program_load(a, &listing, NULL, &report) == NP_PROG_OK,
        "load bounded access: %s", report.message);
  CHECK(np_script_run(a, "keys: 37 STO 3 A => 37.00\nkeys: RCL 0 => 3.00\n", &run) == NP_PROG_OK,
        "bounded access reads R3 and keeps its index in R0: %s", run.log);
  np_close(a);

  const char *keyboard_index = "model: 29c\n# indirect-index-max: 3\n01  24 22\n02  74\n";
  CHECK(np_program_parse(keyboard_index, &listing, report.message, sizeof report.message) &&
        np_program_translate(&listing, "11c", &report) && listing.counter_in_index,
        "keyboard index moves from R0 to I: %s", report.message);
  a = open_model(calculators, "11c");
  CHECK(a, "open HP-11C for the keyboard index");
  if (!a) return;
  CHECK(np_program_load(a, &listing, NULL, &report) == NP_PROG_OK,
        "load keyboard index translation: %s", report.message);
  CHECK(np_script_run(a, "keys: 37 STO 3 3 STO #25 R/S => 37.0000\n", &run) == NP_PROG_OK,
        "an indirect recall uses the keyboard index: %s", run.log);
  np_close(a);
}

static void check_direct_branch_destination(const char *calculators) {
  static np_program listing;
  static np_prog_report load;
  static np_script_report run;
  const char *text = "model: 65\n01  23\n02  15\n03  07\n04  24\n"
                     "05  23\n06  11\n07  15\n08  24\n09  23\n10  15\n11  09\n12  24\n";
  CHECK(np_program_parse(text, &listing, load.message, sizeof load.message) &&
        np_program_translate(&listing, "11c", &load), "HP-65 branch translation: %s", load.message);
  np_app *a = open_model(calculators, "11c");
  CHECK(a, "open HP-11C for branch translation");
  if (!a) return;
  CHECK(np_program_load(a, &listing, NULL, &load) == NP_PROG_OK,
        "load translated repeated-label branch: %s", load.message);
  CHECK(np_script_run(a, "keys: GSB A => 7.0000\n", &run) == NP_PROG_OK,
        "the HP-65 subroutine call must find the first LBL E: %s", run.log);
  np_close(a);
}

static void check_hp25_restart(const char *calculators, const np_program_library *lib) {
  size_t i = 0, count = np_program_library_count(lib);
  while (i < count && strcmp(np_program_library_entry(lib, i)->file, "hp25-applications/HP25-AP11.txt")) i++;
  np_app *a = open_model(calculators, "29c");
  CHECK(a && i < count, "HP-25 restart fixture");
  if (!a || i == count) { if (a) np_close(a); return; }
  static np_prog_report load;
  static np_script_report run;
  CHECK(np_program_library_load(a, lib, i, true, &load) == NP_PROG_OK,
        "load AP11 on the HP-29C: %s", load.message);
  const char *script = "keys: .08 ENTER 12 / STO 1 200 STO 2 25000 STO 3 1 STO 4 3 STO 5 R/S => 499.33\n"
                       "keys: R/S => 24899.33\n"
                       "keys: 4 STO 4 15 STO 5 R/S => 1976.65\n";
  CHECK(np_script_run(a, script, &run) == NP_PROG_OK,
        "HP-25 AP11 should run again after its second result: %s", run.log);
  np_close(a);
}

static void check_hp55_replacement(const char *calculators, const np_program_library *lib) {
  static const char *files[] = {"hp55-mathematics/33 3 x 3 Matrix Inversion.txt",
                                "hp25-applications/HP25-AP28.txt"};
  np_app *a = open_model(calculators, "55");
  CHECK(a, "open HP-55 for Program Library replacement");
  if (!a) return;
  char cold[49 * 24], actual[sizeof cold];
  static np_program occupied = {.model = "55", .count = 49};
  static np_prog_report report;
  for (int i = 0; i < occupied.count; i++)
    occupied.step[i] = (np_prog_step){.number = i + 1, .count = 1, .code = {"09"}};
  bool ready = np_program_readback(a, 49, cold, sizeof cold) == 49;
  CHECK(ready, "read HP-55 power-on program");
  size_t count = np_program_library_count(lib);
  for (size_t j = 0; ready && j < sizeof files / sizeof files[0]; j++) {
    size_t i = 0;
    while (i < count && strcmp(np_program_library_entry(lib, i)->file, files[j])) i++;
    CHECK(i < count, "find %s in the Program Library", files[j]);
    if (i == count) continue;
    bool loaded = np_program_load(a, &occupied, NULL, &report) == NP_PROG_OK &&
                  np_program_library_load(a, lib, i, true, &report) == NP_PROG_OK;
    CHECK(loaded && report.steps_verified > 0 && report.steps_verified < 49,
          "replace the HP-55 program with %s: %s", files[j], report.message);
    if (!loaded || report.steps_verified >= 49) continue;
    const char *unused = cold;
    for (int step = 0; step < report.steps_verified; step++)
      unused = strchr(unused, '\n') + 1;
    size_t prefix = strlen(report.readback);
    CHECK(np_program_readback(a, 49, actual, sizeof actual) == 49 &&
          !strncmp(actual, report.readback, prefix) && !strcmp(actual + prefix, unused),
          "%s leaves the HP-55 power-on filler after step %d", files[j], report.steps_verified);
  }
  np_close(a);
}

static void check_shared_library_entries(const char *calculators, const np_program_library *lib) {
  static const struct {
    const char *file, *target;
    int steps;
  } cases[] = {
    {"ul6797/avigation/67/01 Great Circle Plotting.txt", "15c", 53},
    {"ul6797/options/67/07 Butterfly Options.txt", "16c", 98},
  };
  const size_t count = np_program_library_count(lib);
  for (size_t j = 0; j < sizeof cases / sizeof cases[0]; j++) {
    size_t i = 0;
    while (i < count && strcmp(np_program_library_entry(lib, i)->file, cases[j].file))
      i++;
    if (i == count) {
      CHECK(false, "Bundled fixture missing: %s", cases[j].file);
      continue;
    }
    np_app *a = open_model(calculators, cases[j].target);
    static np_prog_report report;
    CHECK(a && np_program_library_load(a, lib, i, true, &report) == NP_PROG_OK &&
          report.steps_verified == cases[j].steps, "%s -> HP-%s: %s",
          cases[j].file, cases[j].target, report.message);
    if (a) np_close(a);
  }
}

static void check_hp34c_branches(const char *calculators, const np_program_library *lib) {
  static np_prog_report report;
  size_t i, count = np_program_library_count(lib);
  for (i = 0; i < count; i++)
    if (!strcmp(np_program_library_entry(lib, i)->file, "hp25-applications/HP25-AP02.txt")) break;
  np_app *a = open_model(calculators, "34c");
  CHECK(a && i < count, "HP-34C Quadratic Equation fixture");
  if (!a || i == count) {
    if (a) np_close(a);
    return;
  }
  uint64_t cycles = sim_get_cycle_count(a->sim);
  CHECK(np_program_library_load(a, lib, i, false, &report) == NP_PROG_MODEL_MISMATCH &&
        strstr(report.message, "Clear HP-34C") && sim_get_cycle_count(a->sim) == cycles,
        "label translation requires Clear first, before sending keys: %s", report.message);
  int status = np_program_library_load(a, lib, i, true, &report);
  CHECK(status == NP_PROG_OK && report.steps_verified == 39 &&
        strstr(report.readback, "17  22 0\n") && strstr(report.readback, "33  25 13 0\n") &&
        strstr(report.readback, "21  22 1\n") && strstr(report.readback, "24  25 13 1\n") &&
        strstr(report.readback, "23  22 2\n") && strstr(report.readback, "27  25 13 2\n") &&
        strstr(report.readback, "32  25 12\n") && strstr(report.readback, "39  25 12\n"),
        "HP-25 Quadratic Equation -> HP-34C stored branch destinations: %s", report.message);
  if (status == NP_PROG_OK) {
    static np_script_report run;
    const char *script =
      "model: 34c\n"
      "keys: #14 #11 2 6 CHS ENTER 1 ENTER 1 R/S => -3.00\nwait: 1\nkeys: R/S => 2.00\nwait: 1\n"
      "keys: 1 CHS ENTER 2 ENTER 3 R/S => -1.00\nwait: 1\nkeys: R/S => 0.33\nwait: 1\n"
      "keys: 5 ENTER 3 CHS ENTER 2 R/S => 0.75\nwait: 1\nkeys: R/S => 1.39\n";
    CHECK(np_script_run(a, script, &run) == NP_PROG_OK,
          "HP-34C Quadratic Equation real and complex branches: %s", run.log);
  }
  np_close(a);
}

static void check_hp65_library(const char *calculators, const np_program_library *lib) {
  size_t i = 0, count = np_program_library_count(lib);
  while (i < count &&
         strcmp(np_program_library_entry(lib, i)->file, "hp38e-marketing/07 Operating Leverage.txt"))
    i++;
  np_app *a = open_model(calculators, "65");
  CHECK(a && i < count, "HP-65 Operating Leverage library fixture");
  if (!a || i == count) {
    if (a) np_close(a);
    return;
  }
  static np_prog_report report;
  CHECK((np_capabilities(a) & NP_CAP_PROGRAM_LIBRARY) &&
        (np_capabilities(a) & NP_CAP_PROGRAM_MEMORY), "HP-65 exposes Program Memory and the card library");
  char *before = np_hp65_program_view(a);
  CHECK(np_program_library_load(a, lib, i, false, &report) == NP_PROG_MODEL_MISMATCH &&
        strstr(report.message, "Clear HP-65"),
        "HP-65 replacement requires confirmation: %s", report.message);
  sim_set_switch(a->sim, 1, 1);
  CHECK(np_program_library_load(a, lib, i, true, &report) == NP_PROG_MODE &&
        strstr(report.message, "RUN"), "HP-65 replacement requires RUN: %s", report.message);
  char *after = np_hp65_program_view(a);
  CHECK(before && after && !strcmp(before, after), "HP-65 refusals preserve the existing program");
  free(before);
  free(after);
  sim_set_switch(a->sim, 1, 0);
  CHECK(np_program_library_load(a, lib, i, true, &report) == NP_PROG_OK &&
        report.steps_verified == 14, "HP-38E Operating Leverage -> HP-65: %s", report.message);
  const char *expected = "001  23\n002  11\n003  34 03\n004  34 02\n005  51\n006  71\n"
                         "007  41\n008  41\n009  34 01\n010  51\n011  81\n012  84\n013  22\n014  11\n";
  CHECK(!strcmp(report.readback, expected), "HP-65 report includes verified stored codes");
  char *stored = np_hp65_program_view(a);
  CHECK(stored && !strncmp(stored, expected, strlen(expected)), "HP-65 exact command storage");
  static np_script_report run;
  const char *script = "keys: 35000 STO 1\nkeys: 8.25 STO 2\nkeys: 12.5 STO 3\n"
                       "keys: 9000 R/S => 11.77\nkeys: 20000 R/S => 1.70\n";
  CHECK(np_script_run(a, script, &run) == NP_PROG_OK,
        "HP-38E Operating Leverage stops and restarts: %s", run.log);
  const char *const refused[] = {
    "hp25-applications/HP25-AP01.txt",
    "hp11c-solutions/07 Vector Operations.txt",
  };
  const char *const reasons[] = {"PAUSE (step 24)", "needs 102 steps. The target holds 100"};
  const int status[] = {NP_PROG_MODEL_MISMATCH, NP_PROG_TOO_LONG};
  for (size_t j = 0; j < sizeof refused / sizeof refused[0]; j++) {
    for (i = 0; i < count; i++)
      if (!strcmp(np_program_library_entry(lib, i)->file, refused[j])) break;
    CHECK(i < count, "HP-65 rejection fixture: %s", refused[j]);
    if (i == count) continue;
    CHECK(np_program_library_load(a, lib, i, true, &report) == status[j] &&
          strstr(report.message, reasons[j]), "HP-65 incompatible listing: %s", report.message);
    after = np_hp65_program_view(a);
    CHECK(stored && after && !strcmp(stored, after), "HP-65 incompatible listing preserves memory");
    free(after);
  }
  free(stored);
  np_close(a);
}

static void check_matrix_translation_notice(const char *calculators, const np_program_library *lib) {
  const char *file = "hp15c-partial-fractions/01 Partial Fraction Expansion.txt";
  size_t index = 0, count = np_program_library_count(lib);
  while (index < count && strcmp(np_program_library_entry(lib, index)->file, file))
    index++;
  np_app *a = open_model(calculators, "15c");
  CHECK(a && index < count, "HP-15C matrix translation fixture");
  if (a && index < count) {
    static np_prog_report report;
    CHECK(np_program_library_load(a, lib, index, true, &report) == NP_PROG_OK &&
          strstr(report.message, "cannot allocate matrix C"),
          "HP-15C Partial Fraction Expansion explains the matrix limit: %s", report.message);
  }
  if (a) np_close(a);
}

/* How often PART occurs in TEXT. */
static size_t occurrences(const char *text, const char *part) {
  size_t n = 0;
  for (const char *p = text; (p = strstr(p, part)); p += strlen(part)) n++;
  return n;
}

/* The default JSON for a model, as the web and Android bridges build it (NULL when it cannot open). */
static char *model_json(const char *calculators, const np_program_library *lib, const char *model, bool every) {
  np_app *a = open_model(calculators, model);
  char *json = a ? np_program_library_json(lib, a, every) : NULL;
  if (a) np_close(a);
  return json;
}

/* The model check and capacity are apart. A listing too large for a
   fixed program memory is offered and listed with the steps it lacks, and loading it changes
   nothing; a 15C-192 listing is the 15C-192's own (shared memory: nothing measured) and not a
   plain 15C's, as before. The HP-41 RAW verdicts are tests/program_library_memory.c. */
static void check_capacity(const char *calculators, const char *manifest, const np_program_library *lib) {
  size_t count = np_program_library_count(lib), direct = count, max_192 = count;
  for (size_t i = 0; i < count; i++) {
    const np_program_entry *e = np_program_library_entry(lib, i);
    if (direct == count && !strcmp(e->title, "Direct Reduction 19C")) direct = i;
    if (!strcmp(e->model, "15c-192") && (max_192 == count || e->steps > np_program_library_entry(lib, max_192)->steps)) max_192 = i;
  }
  CHECK(direct < count && np_program_library_entry(lib, direct)->steps > 49, "no Direct Reduction 19C over 49 steps");
  if (direct < count && np_program_library_entry(lib, direct)->steps > 49) {
    const np_program_entry *e = np_program_library_entry(lib, direct);
    unsigned steps = e->steps, lacking = steps - 49;
    /* The same listing declared for the HP-25 (49 steps): offered there and listed with what it
       lacks. Loading it is refused before any key: the listing itself says 19C, which is the
       model check's business, not the capacity's. */
    char oversized[8192], from[192], to[192];
    snprintf(oversized, sizeof oversized, "%s.oversized.xml", manifest);
    snprintf(from, sizeof from, "model=\"19c\" title=\"%s\"", e->title);
    snprintf(to, sizeof to, "model=\"25\" title=\"%s\"", e->title);
    CHECK(variant(manifest, oversized, from, to), "cannot write %s", oversized);
    np_program_library *big = np_program_library_open(oversized);
    np_app *a = open_model(calculators, "25");
    CHECK(big && a, "the oversized manifest or the HP-25 does not open");
    if (big && a) {
      np_program_capacity cap;
      np_program_library_capacity(big, direct, a, &cap);
      char row[48], text[160], fields[320];
      snprintf(row, sizeof row, "needs %u more steps", lacking);
      snprintf(text, sizeof text, "Too large: %u steps; this model holds 49. Needs %u more steps.", steps, lacking);
      snprintf(fields, sizeof fields, "\"steps\":%u,\"bytes\":0,\"room\":49,\"lacking\":%u,\"row\":\"%s\",\"capacity\":\"%s\"",
               steps, lacking, row, text);
      CHECK(np_program_library_offers(big, direct, "25") && cap.unit == NP_LIB_STEPS && cap.need == (int)steps &&
            cap.room == 49 && cap.lacking == (int)lacking && !strcmp(cap.row, row) && !strcmp(cap.text, text),
            "HP-25 capacity for a %u-step listing: unit %d, need %d, room %d, lacking %d, \"%s\"", steps, cap.unit,
            cap.need, cap.room, cap.lacking, cap.text);
      char *json = np_program_library_json(big, a, false);
      CHECK(json && strstr(json, fields), "the HP-25 JSON lacks the capacity fields: %.120s", json ? json : "(null)");
      free(json);
      static char memory[2][NP_PROG_MAX_STEPS * 24];
      static np_prog_report r;
      int before = np_program_readback(a, 49, memory[0], sizeof memory[0]);
      int status = np_program_library_load(a, big, direct, true, &r);
      int after = np_program_readback(a, 49, memory[1], sizeof memory[1]);
      CHECK(status == NP_PROG_MODEL_MISMATCH && strstr(r.message, "Cannot translate HP-19C to HP-25.") &&
            before == after && !strcmp(memory[0], memory[1]),
            "an oversized listing on the HP-25: status %d \"%s\"; memory %s", status, r.message,
            strcmp(memory[0], memory[1]) ? "changed" : "unchanged");
      /* Every listing that is the HP-25's own fits: room 49, nothing lacking. */
      size_t own = 0;
      for (size_t i = 0; i < count; i++) {
        const np_program_entry *f = np_program_library_entry(lib, i);
        if (!np_program_library_offers(lib, i, "25")) continue;
        np_program_library_capacity(lib, i, a, &cap);
        own++;
        CHECK(cap.unit == NP_LIB_STEPS && cap.room == 49 && cap.lacking == 0 && !*cap.row && !*cap.text,
              "HP-25 own listing %s: room %d, lacking %d", f->title, cap.room, cap.lacking);
      }
      CHECK(own > 0, "the HP-25 has no listings of its own");
      np_close(a);
    }
    np_program_library_close(big);
    remove(oversized);
  }
  CHECK(max_192 < count, "no 15C-192 listing");
  static const struct { const char *model; bool offered; } faces[] = {{"15c", false}, {"15c-192", true}};
  for (unsigned f = 0; f < sizeof faces / sizeof faces[0]; f++) {
    np_app *a = open_model(calculators, faces[f].model);
    CHECK(a, "cannot open %s", faces[f].model);
    if (!a) continue;
    np_program_capacity cap;
    np_program_library_capacity(lib, max_192, a, &cap);
    CHECK(np_program_library_offers(lib, max_192, faces[f].model) == faces[f].offered && cap.unit == NP_LIB_UNMEASURED &&
          cap.room == -1 && cap.lacking == -1 && !*cap.text,
          "%s and the largest 15C-192 listing (%u steps): offered %d, unit %d", faces[f].model,
          np_program_library_entry(lib, max_192)->steps, faces[f].offered, cap.unit);
    np_close(a);
  }
  /* The 41CV as this test's open_model leaves it (SIZE 273, as the ROM powers on): every RAW
     program's verdict is the room's, and what it lacks a smaller SIZE can free, since the
     41CV's memory holds every book program. (tests/program_library_memory.c has the rest.) */
  np_app *a = open_model(calculators, "41cv");
  CHECK(a, "cannot open 41cv");
  if (a) {
    np_program_capacity cap;
    np_hp41_room m;
    bool read = np_hp41_room_for(a, 0, &m);
    size_t raws = 0, lacking = 0;
    for (size_t i = 0; i < count; i++) {
      const np_program_entry *e = np_program_library_entry(lib, i);
      if (!np_program_entry_hp41(e)) continue;
      np_program_library_capacity(lib, i, a, &cap);
      raws++;
      lacking += cap.lacking > 0;
      CHECK(read && cap.unit == NP_LIB_BYTES && cap.room == m.room && (int)e->bytes <= m.most &&
            cap.lacking == ((int)e->bytes > m.room ? (int)e->bytes - m.room : 0) &&
            (cap.lacking <= 0 || (strstr(cap.text, "free at SIZE ") && strstr(cap.text, "load again") &&
                                  !strstr(cap.text, "memory modules"))),
            "41CV and %s (%u bytes): room %d, lacking %d, \"%.120s\"", e->title, e->bytes, cap.room, cap.lacking, cap.text);
    }
    char *json = np_program_library_json(lib, a, false);
    CHECK(raws > 0 && read && m.room >= 0 && m.most > m.room && json && occurrences(json, "\"row\":\"needs ") == lacking,
          "41CV: %zu RAW programs, %zu lacking, room %d of %d", raws, lacking, m.room, m.most);
    free(json);
    np_close(a);
  }
}

static void check_catalog(const char *calculators, const char *manifest,
                          const np_program_library *lib) {
  size_t count = np_program_library_count(lib);
  /* Every entry resolves, parses and is for the model it says. */
  for (size_t i = 0; i < count; i++) {
    const np_program_entry *e = np_program_library_entry(lib, i);
    char path[8192], error[256];
    static np_program p;
    CHECK(np_program_library_path(lib, i, path, sizeof path), "%s: no path", e->file);
    if (np_program_entry_hp41(e)) {     /* an HP-41 RAW program (the Users' Library books) */
      size_t n = 0;
      char *data = slurp(path, &n);
      CHECK(data, "%s: cannot open", e->file);
      /* Its length is the file's bytes (a RAW entry has no step count: the
         HP-41 counts program memory in bytes and registers, not steps). */
      uint8_t code[8192];
      if (data && !strcmp(e->format, "hp41")) n = np_hp41_assemble(data, code, sizeof code, error, sizeof error);
      CHECK(data && e->bytes == (unsigned)n, "%s: manifest bytes %u, file has %zu", e->file, e->bytes, n);
      free(data);
      CHECK(!strcmp(e->model, "41cv") || !strcmp(e->model, "41cx"), "%s: raw model %s", e->file, e->model);
      continue;
    }
    if (np_program_entry_hp75_raw(e)) {     /* an HP-75 file: Load Program reads it as the file it names */
      size_t n = 0;
      char *data = slurp(path, &n);
      np_hp75_load_set set = {0};
      CHECK(data && np_hp75_load_read((const uint8_t *)data, n, e->file, &set, error, sizeof error) && set.count == 1 &&
            !strcmp(set.files[0].name, e->name) && set.files[0].bytes == e->bytes && set.files[0].kind == 'L',
            "%s: not the HP-75 LEX file %s, %u bytes", e->file, e->name, e->bytes);
      np_hp75_load_free(&set);
      free(data);
      continue;
    }
    if (np_program_entry_hp75(e)) {     /* an HP-75 BASIC program: its lines are its steps */
      size_t n;
      char *data = slurp(path, &n);
      np_hp75_load_set set = {0};
      CHECK(data && np_hp75_load_read((const uint8_t *)data, n, e->file, &set, error, sizeof error) && set.count == 1 &&
            !set.files[0].kind && !strcmp(set.files[0].name, e->name) && set.files[0].line_count == e->steps,
            "%s: expected %s with %u BASIC lines", e->file, e->name, e->steps);
      np_hp75_load_free(&set);
      free(data);
      continue;
    }
    CHECK(np_program_parse_file(path, &p, error, sizeof error), "%s: %s", e->file, error);
    CHECK(!strcmp(p.model, e->model), "%s: listing model %s, manifest %s", e->file, p.model, e->model);
    CHECK(np_program_model_supported(e->model), "%s: model %s not loader-supported", e->file, e->model);
    /* The manifest's step count is the listing's stored steps
       (the parser's own count of its step rows), not a proxy for them. */
    CHECK(e->steps == (unsigned)p.count, "%s: manifest steps %u, listing has %d", e->file, e->steps, p.count);
  }

  /* The model filter, against an independent count of each listing model
     (size is no part of it, so every HP-41 offers every RAW program). */
  static const struct { const char *calculator, *listing; } filter[] = {
    {"19c", "19c"}, {"29c", "29c"}, {"25", "25"}, {"25c", "25"}, {"33e", "33e"}, {"33c", "33e"}, {"34c", "34c"}, {"38e", "38e"}, {"38c", "38e"},
    {"65", NULL}, {"11c", "11c"}, {"41c", "41cv|41cx"}, {"41cv", "41cv|41cx"}, {"41cx", "41cv|41cx"}, {"12c", "12c"},
    /* The 15C-192 also takes plain 15C listings; a 15C-192 listing needs its memory. */
    {"15c", "15c"}, {"15c-192", "15c|15c-192"}, {"16c", "16c"},
    /* The HP-55 books (226) and the HP-95C Applications book (225). */
    {"55", "55"}, {"95c", "95c"}, {"75c", "75c"}};   /* the 16C has the HP 16c IEEE conversion book (157); the 11C joins with its book */
  for (unsigned f = 0; f < sizeof filter / sizeof filter[0]; f++) {
    size_t offers = 0, expected = 0;
    for (size_t i = 0; i < count; i++) {
      const np_program_entry *e = np_program_library_entry(lib, i);
      bool offer = np_program_library_offers(lib, i, filter[f].calculator);
      offers += offer;
      bool listed = filter[f].listing && model_in(filter[f].listing, e->model);
      if (listed) expected++;
      CHECK(!offer || listed,
            "%s is offered %s's %s listing", filter[f].calculator, e->file, e->model);
    }
    CHECK(offers == expected && (!filter[f].listing || offers > 0), "%s: %zu offered, expected %zu",
          filter[f].calculator, offers, expected);
    printf("%s: %zu programs\n", filter[f].calculator, offers);
  }

  /* The Program Library is offered on the loader models and the HP-41s (125). */
  CHECK(np_program_library_model_supported("41c") && np_program_library_model_supported("41cv") &&
        np_program_library_model_supported("41cx") && np_program_library_model_supported("19c") &&
        np_program_library_model_supported("75c") &&
        !np_program_library_model_supported("41z") && !np_program_library_model_supported(NULL),
        "the Program Library's model set is wrong");

  /* Bridge JSON. */
  char *json = model_json(calculators, lib, "19c", false);
  CHECK(json && strstr(json, "\"model\":\"19c\"") && strstr(json, "Direct Reduction 19C") &&
        !strstr(json, "\"model\":\"29c\"") && !strstr(json, "\"model\":\"25\""), "19C JSON is not filtered");
  free(json);
  json = model_json(calculators, lib, "65", false);
  CHECK(json && strstr(json, "\"books\":[]"), "65 JSON is not empty: %.80s", json ? json : "(null)");
  free(json);
  /* The counts the frontends list are in the shared JSON:
     every listing carries its stored steps, a RAW entry its bytes. */
  json = model_json(calculators, lib, "19c", false);
  CHECK(json && strstr(json, "\"steps\":") && !strstr(json, "\"steps\":0,\"bytes\""),
        "19C JSON carries no step counts");
  free(json);
  json = model_json(calculators, lib, "41cv", false);
  CHECK(json && strstr(json, "\"bytes\":") && strstr(json, "\"steps\":0,"),
        "41CV JSON carries no byte counts");
  free(json);
  /* Show programs for all models (126): the 65 sees every book's listings. */
  json = model_json(calculators, lib, "65", true);
  CHECK(json && !strstr(json, "\"books\":[]") && strstr(json, "Direct Reduction 19C") && strstr(json, "\"model\":\"19c\""),
        "65 JSON with every model is empty");
  free(json);
  /* The remark is off the name and in the JSON; the names carry no remark. */
  size_t printed = 0;
  bool clean = true;
  for (size_t i = 0; i < count; i++) {
    const np_program_entry *e = np_program_library_entry(lib, i);
    char name[256];
    CHECK(np_program_entry_name(e, name, sizeof name), "%s: name does not fit", e->file);
    if (strstr(name, "as printed") || strstr(name, "(as ")) clean = false;
    printed += e->as_printed;
  }
  CHECK(clean, "a program name still carries HP's remark");
  CHECK(printed > 0, "no 'as printed by HP' remark was read");
  json = model_json(calculators, lib, "25", true);
  CHECK(json && strstr(json, "\"remark\":\"As printed by HP\"") && !strstr(json, "as printed by HP)"),
        "the all-models JSON has no remark field");
  free(json);
  check_capacity(calculators, manifest, lib);

  /* A listing that does not match its manifest hash is refused. */
  const np_program_entry *e0 = np_program_library_entry(lib, 0);
  char tampered[8192], bad_hash[65];
  snprintf(tampered, sizeof tampered, "%s.tampered.xml", manifest);
  memcpy(bad_hash, e0->sha256, sizeof bad_hash);
  bad_hash[0] = bad_hash[0] == '0' ? '1' : '0';
  CHECK(variant(manifest, tampered, e0->sha256, bad_hash), "cannot write %s", tampered);
  np_program_library *t = np_program_library_open(tampered);
  CHECK(t, "tampered manifest does not open");
  if (t) {
    np_app *a = open_model(calculators, e0->model);
    static np_prog_report r;
    CHECK(a && np_program_library_load(a, t, 0, true, &r) != NP_PROG_OK && strstr(r.message, "does not match"),
          "a listing that does not match its hash was loaded");
    if (a) np_close(a);
    np_program_library_close(t);
  }
  /* A revision (126): the name reads "Title (Rev. C)", and a manifest's rev must be a letter or digit run. */
  char revised[8192];
  snprintf(revised, sizeof revised, "%s.rev.xml", manifest);
  CHECK(variant(manifest, revised, "title=\"Direct Reduction 19C\"", "title=\"Direct Reduction 19C\" rev=\"C\""),
        "cannot write %s", revised);
  np_program_library *rv = np_program_library_open(revised);
  CHECK(rv, "a manifest with a revision does not open");
  if (rv) {
    size_t hit = np_program_library_count(rv);
    for (size_t i = 0; i < hit; i++)
      if (!strcmp(np_program_library_entry(rv, i)->title, "Direct Reduction 19C")) { hit = i; break; }
    char name[256] = "";
    CHECK(hit < np_program_library_count(rv) && np_program_entry_name(np_program_library_entry(rv, hit), name, sizeof name) &&
          !strcmp(name, "Direct Reduction 19C (Rev. C)"), "revised name is '%s'", name);
    np_program_library_close(rv);
  }
  CHECK(variant(manifest, revised, "title=\"Direct Reduction 19C\"", "title=\"Direct Reduction 19C\" rev=\"C-2\""),
        "cannot write %s", revised);
  CHECK(!np_program_library_open(revised), "a revision with a hyphen was accepted");
  remove(revised);

  /* A listing for another model is refused, with the model named (Win32's message). */
  for (size_t i = 0; i < count; i++) {
    if (strcmp(np_program_library_entry(lib, i)->model, "29c")) continue;
    np_app *a = open_model(calculators, "25");
    static np_prog_report r;
    CHECK(a && np_program_library_load(a, lib, i, true, &r) == NP_PROG_MODEL_MISMATCH &&
          strstr(r.message, "Cannot translate HP-29C to HP-25"), "unverified 29C to 25 translation: %s", r.message);
    if (a) np_close(a);
    break;
  }

  check_hp25_applications(calculators, lib);
  check_hp11c_translation(calculators, lib);
  check_command_translation(calculators);
  check_shared_library_entries(calculators, lib);
  check_hp65_library(calculators, lib);
  check_matrix_translation_notice(calculators, lib);
  check_hp34c_branches(calculators, lib);

  /* A path outside the manifest's directory is refused. */
  char quoted[sizeof e0->file + 16];
  snprintf(quoted, sizeof quoted, "file=\"%s\"", e0->file);
  CHECK(variant(manifest, tampered, quoted, "file=\"../escape.txt\""), "cannot write %s", tampered);
  t = np_program_library_open(tampered);
  CHECK(!t, "a manifest with a path outside its directory was opened");
  np_program_library_close(t);
  remove(tampered);
}

static void check_translation(const char *calculators, const np_program_library *lib) {
  static const struct {
    const char *target, *run, *missing1, *missing2;
    int entry, native_entry, incompatible_entry, ram;
    uint64_t bytes;
  } cases[] = {
    {"67", "A", "PRT X", "SF 4", 1, 0, 4, 47, UINT64_C(0x0e3770159012fa)},
    {"97", "A", NULL, NULL, 0, 1, -1, 47, UINT64_C(0x0e3770159012fa)},
    {"19c", "GSB 0", NULL, NULL, 3, 2, -1, 45, UINT64_C(0x6e1c9a15aa12f0)},
    {"29c", "GSB 0", "PRT X", "PRT STK", 2, 3, 6, 45, UINT64_C(0x6e1c9a15aa12f0)},
  };
  static np_prog_report r;
  static np_script_report run;
  for (size_t i = 0; i < sizeof cases / sizeof cases[0]; i++) {
    const char *target = cases[i].target;
    np_app *a = open_model(calculators, target);
    CHECK(a, "translation: cannot open HP-%s", target);
    if (!a) continue;
    int status = np_program_library_load(a, lib, cases[i].entry, true, &r);
    CHECK(status == NP_PROG_OK && r.steps_verified == 7 && strstr(r.message, "Translated"),
          "translation to HP-%s: %s", target, r.message);
    uint64_t translated = 0, native = 0;
    CHECK(sim_read_ram(a->sim, cases[i].ram, &translated) && translated == cases[i].bytes,
          "translated program bytes on HP-%s: %014llx", target, (unsigned long long)translated);
    char script[100];
    snprintf(script, sizeof script, "model: %s\nkeys: %s => 7.00\n", target, cases[i].run);
    CHECK(np_script_run(a, script, &run) == NP_PROG_OK,
          "translated program on HP-%s: %s", target, run.log);
    if (cases[i].incompatible_entry >= 0) {
      unsigned long long cycles = sim_get_cycle_count(a->sim);
      char display[80];
      snprintf(display, sizeof display, "%s", np_display_text(a));
      a->dirty = false;
      status = np_program_library_load(a, lib, cases[i].incompatible_entry, true, &r);
      CHECK(status == NP_PROG_MODEL_MISMATCH && strstr(r.message, cases[i].missing1) &&
            strstr(r.message, cases[i].missing2) && r.first_bad_step == 1,
            "incompatible instructions on HP-%s: %s", target, r.message);
      CHECK(!r.keys && !a->dirty && sim_get_cycle_count(a->sim) == cycles &&
            !strcmp(np_display_text(a), display) &&
            sim_read_ram(a->sim, cases[i].ram, &native) && native == translated,
            "rejected translation changed the HP-%s", target);
    }
    status = np_program_library_load(a, lib, cases[i].native_entry, true, &r);
    CHECK(status == NP_PROG_OK && r.steps_verified == 7 && !strstr(r.message, "Translated") &&
          sim_read_ram(a->sim, cases[i].ram, &native) && native == translated,
          "native listing and translation differ on HP-%s: %s", target, r.message);
    np_close(a);
  }
  np_app *printer = open_model(calculators, "97");
  CHECK(printer && np_program_library_load(printer, lib, 5, true, &r) == NP_PROG_OK &&
        r.steps_verified == 2 && strstr(r.readback, "-14"),
        "HP-67 show X becomes HP-97 print X and nonprinting SPACE is omitted: %s", r.message);
  if (printer) np_close(printer);
}

static void check_hp19c_formats(const char *calculators, const np_program_library *lib) {
  np_app *a = open_model(calculators, "15c");
  CHECK(a, "cannot open HP-15C");
  if (!a) return;
  np_prog_report r;
  CHECK(np_program_library_load(a, lib, 17, true, &r) == NP_PROG_OK &&
        r.steps_verified == 3 && strstr(r.readback, "42 7 2") &&
        strstr(r.readback, "42 8 2") && strstr(r.readback, "42 9 2"),
        "HP-19C FIX/SCI/ENG on HP-15C: %s %s", r.message, r.readback);
  np_close(a);
}

static void check_hp41_factors(np_app *a, const char *label) {
  /* HP-95C Applications p. 22 factors 924 into 2, 2, 3, 7, 11. */
  np_paper_clear(a);
  char script[256];
  snprintf(script, sizeof script,
           "model: 41cx\n%skeys: 9 2 4\nxeq: %s\n"
           "print: 2.0000 ***\nprint: 2.0000 ***\nprint: 3.0000 ***\nprint: 7.0000 ***\nprint: 11.0000 ***\n",
           *np_display_text(a) ? "" : "keys: ON\n", label);
  np_script_report run;
  CHECK(np_script_run(a, script, &run) == NP_PROG_OK && run.passed == 5,
        "HP-41 Factors print replay: %s %s", run.message, run.log);
}

static void check_hp41_print_translation(const char *calculators, const np_program_library *lib) {
  static const struct { const char *module; int entry, prx_step; } cases[] = {
    {NULL, 15, 5},
    {"../../ncd/41c/82143a.mod", 15, 5},
    {"../../roms/41-modules/HPIL.MOD", 16, 5},
    {"../../roms/41-modules/IR-PRINT.MOD", 15, 5},
    {"../../roms/41-modules/HPIL-DEV.MOD", 15, 5},
    {"../../ncd/41c/82143a.mod", 18, 25},
  };
  for (size_t i = 0; i < sizeof cases / sizeof cases[0]; i++) {
    np_app *a = open_model(calculators, "41cx");
    CHECK(a, "cannot open HP-41CX");
    if (!a) continue;
    if (cases[i].module) {
      char path[4096];
      snprintf(path, sizeof path, "%s/%s", calculators, cases[i].module);
      CHECK(np_module_load(a, path), "could not install %s", path);
    }
    if (cases[i].entry == 18) {
      char path[4096], why[256];
      snprintf(path, sizeof path, "%s/../../ncd/41c/82104a.mod", calculators);
      CHECK(np_module_load(a, path) && (np_capabilities(a) & NP_CAP_HP41_CARD_READER),
            "82104A can be installed beside the 82143A");
      snprintf(path, sizeof path, "%s/../../roms/41-modules/IR-PRINT.MOD", calculators);
      CHECK(!np_module_load_checked(a, path, why, sizeof why) && strstr(why, "82143A") &&
            strstr(why, "82242A") && (np_capabilities(a) & NP_CAP_HP41_CARD_READER),
            "a conflicting printer is refused while the card reader remains installed: %s", why);
    }
    size_t before = np_hp41_programs(a, NULL, 0);
    np_prog_report r;
    int status = np_program_library_load(a, lib, cases[i].entry, true, &r);
    if (i == 0 || i == 4) {
      np_hp41_listing *listing = malloc(sizeof *listing);
      int step = cases[i].prx_step;
      CHECK(status == NP_PROG_OK && listing && np_hp41_read_program(a, before, listing) > step &&
            !strcmp(listing->step[step].display, "PSE"),
            "the HP-41 shows X without a printer ROM: %s", r.message);
      free(listing);
    } else {
      CHECK(status == NP_PROG_OK && np_hp41_programs(a, NULL, 0) == before + 1,
            "PRX with %s: %s", cases[i].module, r.message);
      np_hp41_listing *listing = malloc(sizeof *listing);
      int step = cases[i].prx_step;  /* The inserted global label shifts the offset by one. */
      bool read_back = listing && np_hp41_read_program(a, before, listing) > step &&
                       !strcmp(listing->step[step].display, "PRX") &&
                       !strncmp(listing->name, "PRX", 3) && strstr(r.message, listing->name);
      CHECK(read_back, "HP-41 program does not read back PRX with %s", cases[i].module);
      if (read_back && cases[i].entry == 18) check_hp41_factors(a, listing->name);
      free(listing);
    }
    np_close(a);
  }
}

static void check_hp41_translation_help(const char *calculators, const np_program_library *lib) {
  np_app *a = open_model(calculators, "41cx");
  CHECK(a, "cannot open HP-41CX");
  if (!a) return;

  np_prog_report r;
  char preview[1500];
  CHECK(!np_program_library_offers_active(lib, 0, a), "HP-67 default without reader");
  CHECK(np_program_library_hp41_preview(a, lib, 0, preview, sizeof preview) &&
        strstr(preview, "Append ") && strstr(preview, "XEQ \"LIB") &&
        np_hp41_programs(a, NULL, 0) == 0, "HP-67 one-way preview: %s", preview);
  CHECK(np_program_library_load(a, lib, 0, true, &r) == NP_PROG_OK &&
        strstr(r.message, "XEQ \"LIB"), "HP-67 with no 82104A: %s", r.message);

  char path[4096];
  snprintf(path, sizeof path, "%s/../../ncd/41c/82104a.mod", calculators);
  CHECK(np_module_load(a, path), "could not install the 82104A ROM");
  CHECK(np_program_library_offers_active(lib, 1, a), "HP-97 default with reader");
  CHECK(np_program_library_hp41_preview(a, lib, 1, preview, sizeof preview) &&
        strstr(preview, "82104A") && strstr(preview, "SIZE 026") &&
        strstr(preview, "R20") && np_hp41_programs(a, NULL, 0) == 1,
        "HP-97 card preview: %s", preview);
  CHECK(np_program_library_load(a, lib, 1, true, &r) == NP_PROG_OK &&
        strstr(r.message, "82104A") && np_hp41_programs(a, NULL, 0) == 2,
        "HP-97 with the 82104A: %s", r.message);
  np_hp41_listing *listing = malloc(sizeof *listing);
  CHECK(listing && np_hp41_read_program(a, 1, listing) > 2 &&
        !strcmp(listing->step[1].display, "LBL 67"), "82104A's original local marker");
  free(listing);

  CHECK(np_program_library_hp41_preview(a, lib, 7, preview, sizeof preview) &&
        strstr(preview, "XEQ \"LIB") && np_hp41_programs(a, NULL, 0) == 2,
        "HP-25C preview: %s", preview);
  CHECK(np_program_library_load(a, lib, 7, true, &r) == NP_PROG_OK &&
        np_hp41_programs(a, NULL, 0) == 3, "HP-25C to HP-41CX: %s", r.message);

  static np_program classic;
  static np_script_report run;
  uint8_t code[256];
  int registers;
  char caveats[NP_HP41_CAVEATS], error[256];
  const char *missing = "model: 65\n01 01\n02 84\n03 23\n04 11\n05 02\n06 22\n07 00\n";
  const char *present = "model: 65\n01 01\n02 84\n03 23\n04 11\n05 02\n06 22\n07 00\n"
                        "08 23\n09 00\n10 04\n11 84\n";
  CHECK(np_program_parse(missing, &classic, error, sizeof error), "Classic missing label: %s", error);
  size_t size = np_program_translate_hp41(&classic, a, "CLASIC1", code, &registers, caveats, &r);
  CHECK(size && np_hp41_import_raw_report(a, code, size, r.message, sizeof r.message),
        "import Classic listing with an absent label: %s", r.message);
  CHECK(np_script_run(a, "keys: #31 #34\nalpha: CLASIC1\nkeys: XEQ 10 => 1.0000\n", &run) == NP_PROG_OK,
        "an absent Classic label restarts at the first step: %s", run.log);
  CHECK(np_program_parse(present, &classic, error, sizeof error), "Classic defined label: %s", error);
  size = np_program_translate_hp41(&classic, a, "CLASIC2", code, &registers, caveats, &r);
  CHECK(size && np_hp41_import_raw_report(a, code, size, r.message, sizeof r.message),
        "import Classic listing with label zero: %s", r.message);
  CHECK(np_script_run(a, "keys: #31 #34\nalpha: CLASIC2\nkeys: XEQ 10 => 4.0000\n", &run) == NP_PROG_OK,
        "a defined Classic label still receives the branch: %s", run.log);
  np_close(a);
}

static void check_hp25_translation(const char *calculators, const np_program_library *lib) {
  np_app *a = open_model(calculators, "29c");
  CHECK(a, "cannot open HP-29C for HP-25/25C translation");
  if (!a) return;
  static np_prog_report r;
  static np_script_report run;
  const char *script =
    "model: 29c\nkeys: 0 STO 0 1 CHS R/S => -1.00\nwait: 1\n"
    "keys: 0 R/S => 1.00\nwait: 1\nkeys: 0 R/S => 2.00\n";
  int status = np_program_library_load(a, lib, 7, true, &r);
  CHECK(status == NP_PROG_OK && r.steps_verified == 98 && strstr(r.message, "HP-25C") &&
        strstr(r.readback, "01  15 34") && strstr(r.readback, "03  13 09") &&
        strstr(r.readback, "97  15 13 09") && strstr(r.readback, "98  74"),
        "translated HP-25C steps: %s\n%s", r.message, r.readback);
  if (status == NP_PROG_OK)
    CHECK(np_script_run(a, script, &run) == NP_PROG_OK, "translated HP-25C branch: %s", run.log);

  uint64_t first_block = 0, after = 0;
  CHECK(sim_read_ram(a->sim, 45, &first_block), "capture existing HP-29C program");
  unsigned long long cycles = sim_get_cycle_count(a->sim);
  char display[80];
  snprintf(display, sizeof display, "%s", np_display_text(a));
  a->dirty = false;
  status = np_program_library_load(a, lib, 7, false, &r);
  CHECK(status == NP_PROG_MODEL_MISMATCH && strstr(r.message, "Clear HP-29C program memory") &&
        !r.keys && !a->dirty && sim_get_cycle_count(a->sim) == cycles,
        "translation without clearing HP-29C memory changed the state: %s", r.message);
  status = np_program_library_load(a, lib, 8, true, &r);
  CHECK(status == NP_PROG_MODEL_MISMATCH && r.first_bad_step == 1 &&
        strstr(r.message, "step 2") && strstr(r.message, "step 3") &&
        strstr(r.message, "step 4") && strstr(r.message, "step 5") &&
        strstr(r.message, "step 6") && strstr(r.message, "changes random results"),
        "unsupported HP-25 forms: %s", r.message);
  CHECK(!r.keys && !a->dirty && sim_get_cycle_count(a->sim) == cycles &&
        !strcmp(np_display_text(a), display) &&
        sim_read_ram(a->sim, 45, &after) && first_block == after,
        "rejected HP-25 translation changed the HP-29C");

  status = np_program_library_load(a, lib, 10, true, &r);
  CHECK(status == NP_PROG_MODEL_MISMATCH && r.first_bad_step == 1 &&
        strstr(r.message, "step 2") && strstr(r.message, "step 3") &&
        !r.keys && !a->dirty && sim_get_cycle_count(a->sim) == cycles &&
        sim_read_ram(a->sim, 45, &after) && first_block == after,
        "malformed HP-25 GTO and signed digit should be refused: %s", r.message);

  status = np_program_library_load(a, lib, 11, true, &r);
  CHECK(status == NP_PROG_MODEL_MISMATCH && r.first_bad_step == 1 &&
        strstr(r.message, "HP-29C skips on equality") &&
        !r.keys && !a->dirty && sim_get_cycle_count(a->sim) == cycles &&
        sim_read_ram(a->sim, 45, &after) && first_block == after,
        "HP-25 inclusive comparison should be refused: %s", r.message);

  for (int i = 12; i <= 13; i++) {
    status = np_program_library_load(a, lib, (size_t)i, true, &r);
    CHECK(status == NP_PROG_OK && r.steps_verified == 98 &&
          strstr(r.readback, "97  15 13 09\n98  74") &&
          strstr(r.message, "Loaded and verified"),
          "available digit-entry commands should load despite different runtime behavior: %s", r.message);
  }

  status = np_program_library_load(a, lib, 9, true, &r);
  CHECK(status == NP_PROG_OK && r.steps_verified == 98 &&
        strstr(r.readback, "06  13 09") && strstr(r.readback, "07  13 09"),
        "a conditional can skip the final GTO 00: %s", r.message);
  if (status == NP_PROG_OK) {
    const char *repeat = "model: 29c\nkeys: 0 STO 0 R/S => 1.00\nwait: 1\nkeys: R/S => 2.00\n";
    CHECK(np_script_run(a, repeat, &run) == NP_PROG_OK, "conditional skip and restart: %s", run.log);
  }
  status = np_program_library_load(a, lib, 14, true, &r);
  CHECK(status == NP_PROG_OK, "HP-25 digit entry after RCL: %s", r.message);
  if (status == NP_PROG_OK) {
    const char *digits =
      "model: 29c\nkeys: 7 R/S => 12.00\nwait: 1\nkeys: 3 + => 15.00\nwait: 1\n"
      "keys: R/S => 12.00\n";
    CHECK(np_script_run(a, digits, &run) == NP_PROG_OK, "digits and implicit exit: %s", run.log);
  }
  np_close(a);
}

static void check_woodstock_conditionals(const char *calculators) {
  static const char *const models[] = {"25", "25c", "29c"};
  static const struct {
    const char *code;
    bool compares_zero;
    bool hp25_takes_step[3], hp29c_takes_step[3];
  } cases[] = {
    /* The three outcomes are X less than, equal to, and greater than Y or 0. */
    {"14 41", false, {true, false, false}, {true, true, false}},
    {"14 51", false, {false, true, true}, {false, false, true}},
    {"14 61", false, {true, false, true}, {true, false, true}},
    {"14 71", false, {false, true, false}, {false, true, false}},
    {"15 41", true, {true, false, false}, {true, false, false}},
    {"15 51", true, {false, true, true}, {false, false, true}},
    {"15 61", true, {true, false, true}, {true, false, true}},
    {"15 71", true, {false, true, false}, {false, true, false}},
  };
  static np_program p;
  static np_prog_report load;
  static np_script_report run;
  for (size_t m = 0; m < sizeof models / sizeof models[0]; m++) {
    const char *model = models[m];
    np_app *a = open_model(calculators, model);
    CHECK(a, "conditional tests could not open HP-%s", model);
    if (!a) continue;
    for (size_t c = 0; c < sizeof cases / sizeof cases[0]; c++) {
      char listing[128], error[128];
      snprintf(listing, sizeof listing,
               "model: %s\n01  %s\n02  23 00\n03  9\n04  32\n05  74\n", model, cases[c].code);
      bool parsed = np_program_parse(listing, &p, error, sizeof error);
      CHECK(parsed, "HP-%s conditional listing: %s", model, error);
      if (!parsed) continue;
      for (int boundary = 0; boundary < 3; boundary++) {
        int rc = np_program_load(a, &p, NULL, &load);
        CHECK(rc == NP_PROG_OK, "HP-%s conditional load: %s", model, load.message);
        if (rc != NP_PROG_OK) break;
        int x = cases[c].compares_zero ? boundary - 1 : boundary + 1;
        int y = cases[c].compares_zero ? 5 : 2;
        bool takes_step = !strcmp(model, "29c") ? cases[c].hp29c_takes_step[boundary] :
                                                cases[c].hp25_takes_step[boundary];
        char script[192];
        snprintf(script, sizeof script,
                 "model: %s\nkeys: 42 STO 0 %d ENTER %d R/S => -9.00\n"
                 "wait: 1\nkeys: RCL 0 => %d.00\n", model, y, x, takes_step ? x : 42);
        CHECK(np_script_run(a, script, &run) == NP_PROG_OK,
              "HP-%s %s with X=%d Y=%d: %s", model, cases[c].code, x, y, run.log);
      }
    }
    np_close(a);
  }
}

static void check_panamatik(const char *calculators, const np_program_library *lib) {
  np_app *a = open_model(calculators, "29c");
  CHECK(a && np_firmware_select(a, "29c-lp"), "open Panamatik HP-29C");
  if (!a || !np_lp_present(a->sim)) { if (a) np_close(a); return; }
  size_t i = 0;
  while (i < np_program_library_count(lib) && !np_program_library_offers_active(lib, i, a)) i++;
  const np_program_entry *entry = np_program_library_entry(lib, i);
  CHECK(entry && !strcmp(entry->title, "Quadratic Equation"), "first HP-29C library program");
  sim_advance(a->sim, 6000);
  sim_set_switch(a->sim, 0, 0);
  sim_advance(a->sim, 20000);
  CHECK(!np_lp_powered(a->sim) && np_lp_asleep(a->sim), "Panamatik is switched off");
  np_prog_report report;
  int status = np_program_library_load(a, lib, i, true, &report);
  CHECK(status == NP_PROG_OK && report.steps_verified == 37 && np_lp_powered(a->sim),
        "load into the switched-off Panamatik HP-29C: %s", report.message);
  np_close(a);
}

int main(int argc, char **argv) {
  bool translation_only = argc == 4 && !strcmp(argv[3], "--translation-only");
  bool catalog_only = argc == 4 && !strcmp(argv[3], "--catalog-only");
  bool rom_only = argc == 6 && !strcmp(argv[3], "--rom-shard");
  rom_run run = {.total = 1, .report_cases = rom_only};
  if (rom_only) {
    char *number_end, *total_end;
    errno = 0;
    long number = strtol(argv[4], &number_end, 10);
    long total = strtol(argv[5], &total_end, 10);
    if (!errno && !*number_end && !*total_end && number >= 1 && total >= number) {
      run.shard = (size_t)(number - 1);
      run.total = (size_t)total;
    } else {
      rom_only = false;
    }
  }
  if (argc != 3 && !translation_only && !catalog_only && !rom_only) {
    fprintf(stderr, "usage: np-program-library-test CALCULATORS MANIFEST "
                    "[--catalog-only | --rom-shard NUMBER TOTAL | --translation-only]\n");
    return 2;
  }
  const char *calculators = argv[1], *manifest = argv[2];
  np_program_library *lib = np_program_library_open(manifest);
  if (!lib) { printf("FAIL cannot open %s\n", manifest); return 1; }
  size_t count = np_program_library_count(lib), books = np_program_library_books(lib);
  CHECK(count > 0 && books > 0, "empty library");
  if (!failures && translation_only) {
    check_translation(calculators, lib);
    check_hp41_print_translation(calculators, lib);
    check_hp41_translation_help(calculators, lib);
    check_hp19c_formats(calculators, lib);
    check_hp25_translation(calculators, lib);
    check_woodstock_conditionals(calculators);
  } else if (!failures) {
    if (!rom_only) {
      check_catalog(calculators, manifest, lib);
      check_panamatik(calculators, lib);
      check_statistics_register_translation(calculators);
      check_top_level_return_translation(calculators);
      check_spice_restart(calculators);
      check_print_stop_translation(calculators);
      check_display_translation(calculators);
      check_translated_register_capacity(calculators, lib);
      check_slot_entries(calculators);
      check_implicit_counter(calculators);
      check_indirect_register_range(calculators);
      check_direct_branch_destination(calculators);
      check_hp25_restart(calculators, lib);
      check_hp55_replacement(calculators, lib);
    }
    if (!catalog_only) check_rom(&run, calculators, lib);
  }
  np_program_library_close(lib);
  printf("%s: %zu books, %zu listings, %d failures\n", failures ? "FAIL" : "PASS", books, count, failures);
  return failures ? 1 : 0;
}
