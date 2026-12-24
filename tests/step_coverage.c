/* SPDX-License-Identifier: GPL-2.0-or-later */
/* Step coverage of the Voyager program books (157): which program steps do the books' worked examples execute?

   np-step-coverage CALCULATORS BOOKDIR... [-o REPORT.md]

   For every NN Title.txt in a book folder: the listing is keyed into a fresh calculator of its model; the loader's
   read-back is repeated with a sampler, which learns the program pointer's value for every step (the pointer is a
   RAM register: 11C and 16C register 255, 12C 254, 15C 23, low 12 bits; a step's value is the one seen while the
   program display shows that step); then the book's script (the .script of the same name) is run with the sampler
   reading the pointer every 4 cycles, and a step counts as executed when the pointer was at it while a program was
   running (the display shows "running"). A LBL step also counts when the pointer reached it while a label was
   searched (the program stopped there). Steps the examples never execute are reported with a note on whether the
   step has a dotted operand (STO .8), an indirect operand ((i), code 24) or uses the index register I (code 25). */
#include "program_loader.h"
#include "program_model.h"
#include <errno.h>
#include <dirent.h>
#include <ctype.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

enum { MAXSTEP = 512 };
static int ptr_reg;
static int step_of[4096];           /* pointer value -> step (1-based), -1 unknown */
static int mode;                    /* 0: learn the map, 1: run the script */
static bool executed[MAXSTEP + 1];
static unsigned cur_value = ~0u;
static uint64_t cur_since, ticks, cur_tick;

static bool step_display(const char *d, int *step) {
  while (*d == ' ') d++;
  if (!isdigit((unsigned char)d[0]) || !isdigit((unsigned char)d[1])) return false;
  const char *p = d;
  while (isdigit((unsigned char)*p)) p++;
  if (*p != '-' && *p != 'u' && *p != ' ' && *p) return false;
  if (p - d > 3 || (*p != '-' && *p != 'u')) return false;
  *step = atoi(d);
  return true;
}
static const unsigned sampler_slice = 4;
static void sample(np_app *a, void *ctx) {
  (void)ctx;
  uint64_t v = 0;
  if (!sim_read_ram(a->sim, ptr_reg, &v)) return;
  unsigned x = (unsigned)(v & 0xfff);
  int step;
  if (mode == 0) {
    const char *d = np_display_text(a);
    if (!d) return;
    if (step_display(d, &step) && step > 0 && step <= MAXSTEP) step_of[x] = step;
    return;
  }
  ticks++;
  if (x == cur_value) return;
  uint64_t now = sim_get_cycle_count(a->sim);
  const char *d = np_display_text(a);
  if (!d) return;
  if (cur_value != ~0u && !step_display(d, &step)) {            /* RUN mode: the pointer left cur_value */
    int s = step_of[cur_value];
    if (getenv("STEPCOV_DEBUG") && s > 0) fprintf(stderr, "step %d cycles %llu inst %llu ticks %llu\n", s, (unsigned long long)(now - cur_since), (unsigned long long)0, (unsigned long long)(ticks - cur_tick));
    /* executing: the processor ran cycles for all the calculator time that passed while the pointer stayed
       (ticks * slice is the time asked of the simulator); at rest it sleeps and executes only a few cycles */
    bool busy = (ticks - cur_tick) * sampler_slice <= 2 * (now - cur_since);
    bool next = step_of[x] == s + 1;           /* moved on to the next step: executed, also when it was resumed from a halt */
    if (s > 0 && s <= MAXSTEP && (busy || next)) executed[s] = true;
  }
  cur_value = x;
  cur_since = now;
  cur_tick = ticks;
}

static char *slurp(const char *path) {
  FILE *f = fopen(path, "rb");
  if (!f) return NULL;
  long n;
  if (fseek(f, 0, SEEK_END) || (n = ftell(f)) < 0) {
    fclose(f);
    errno = EIO;
    return NULL;
  }
  rewind(f);
  char *s = malloc((size_t)n + 1);
  if (s && fread(s, 1, (size_t)n, f) == (size_t)n) s[n] = 0; else { free(s); s = NULL; }
  fclose(f);
  if (!s) errno = EIO;
  return s;
}

static int compare_paths(const void *a, const void *b) {
  return strcmp(a, b);
}

static int register_of(const char *model) {
  if (!strcmp(model, "12c")) return 254;
  if (!strcmp(model, "15c") || !strcmp(model, "15c-192")) return 23;
  return 255;                        /* 11C, 16C */
}

/* What an uncovered step is: dotted operand, (i), index register I, or a plain step. */
static const char *kind(const np_prog_step *st, const char *model) {
  bool voyager15 = strcmp(model, "12c") != 0;
  for (int i = 0; i < st->count; i++)
    if (st->code[i][0] == '.') return "dotted operand";
  if (voyager15 && st->count == 2 && (!strcmp(st->code[0], "44") || !strcmp(st->code[0], "45") ||
                                         !strcmp(st->code[0], "22") || !strcmp(st->code[0], "32"))) {
    if (!strcmp(st->code[1], "24")) return "indirect (i)";
    if (!strcmp(st->code[1], "25")) return "index register I";
  }
  if (voyager15 && st->count == 3 && !strcmp(st->code[0], "44") && (!strcmp(st->code[2], "24") || !strcmp(st->code[2], "25")))
    return !strcmp(st->code[2], "24") ? "indirect (i)" : "index register I";
  return "";
}
static bool is_label(const np_prog_step *st) {
  return st->count == 3 && !strcmp(st->code[0], "42") && !strcmp(st->code[1], "21");
}

int main(int argc, char **argv) {
  if (argc < 3) return 2;
  const char *calc = argv[1], *out = NULL;
  FILE *md = stdout;
  int dirs = 0;
  char **dir = argv + 2;
  for (int i = 2; i < argc; i++) {
    if (!strcmp(argv[i], "-o") && i + 1 < argc) out = argv[++i];
    else dir[dirs++] = argv[i];
  }
  if (!dirs) return 2;
  if (out && !(md = fopen(out, "w"))) return 2;
  fprintf(md, "# Voyager books: program steps no worked example executes\n\n");
  fprintf(md, "Generated by `np-step-coverage` (tests/step_coverage.c). Each listing is keyed into an emulated calculator and the book's script of the same name is run;\n"
              "a step counts as executed when the program pointer was at it and moved on during a run (rules in tests/step_coverage.c).\n"
              "A step in the list is one no example executes: it was checked against the page image by reading only, so it is the step to compare with the page again.\n"
              "Method: the program pointer (a RAM register) is sampled every 4 cycles while the book's script runs; see tests/step_coverage.c for the rules. Not judged: steps after the point where an example keys a function into program memory (they move).\n"
              "The note column says whether the step has a dotted operand (the OCR layer lost the dot of `.8` and similar), an indirect operand `(i)` or uses the index register `I`.\n\n");
  int total_steps = 0, total_uncov = 0, programs = 0, bad = 0;
  for (int d = 0; d < dirs; d++) {
    DIR *book_dir = opendir(dir[d]);
    if (!book_dir) { perror(dir[d]); return 2; }
    char list[512][1024];
    int n = 0;
    struct dirent *entry;
    while ((entry = readdir(book_dir))) {
      size_t len = strlen(entry->d_name);
      if (len <= 4 || strcmp(entry->d_name + len - 4, ".txt")) continue;
      if (n == 512 || snprintf(list[n], sizeof list[n], "%s/%s", dir[d], entry->d_name) >= (int)sizeof list[n]) {
        fprintf(stderr, "Too many or too long listing paths in %s\n", dir[d]);
        return 2;
      }
      n++;
    }
    closedir(book_dir);
    if (!n) { fprintf(stderr, "No listings in %s\n", dir[d]); return 2; }
    qsort(list, n, sizeof list[0], compare_paths);
    const char *book = strrchr(dir[d], '/') ? strrchr(dir[d], '/') + 1 : dir[d];
    fprintf(md, "## %s\n\n", book);
    int book_steps = 0, book_uncov = 0;
    char rows[262144] = "";
    for (int k = 0; k < n; k++) {
      static np_program p;
      char err[256];
      if (!np_program_parse_file(list[k], &p, err, sizeof err)) { fprintf(stderr, "%s: %s\n", list[k], err); bad++; continue; }
      char script[1100];
      snprintf(script, sizeof script, "%s", list[k]);
      strcpy(script + strlen(script) - 4, ".script");
      char *text = slurp(script);
      if (!text && errno != ENOENT) { perror(script); bad++; continue; }
      np_app *a = open_model(calc, p.model);
      if (!a) {
        fprintf(stderr, "cannot open %s\n", p.model);
        free(text);
        bad++;
        continue;
      }
      static np_prog_report r;
      if (np_program_load(a, &p, NULL, &r) != NP_PROG_OK || r.steps_verified != p.count) {
        fprintf(stderr, "%s: %s\n", list[k], r.message);
        np_close(a);
        free(text);
        bad++;
        continue;
      }
      ptr_reg = register_of(p.model);
      memset(step_of, -1, sizeof step_of);
      memset(executed, 0, sizeof executed);
      cur_value = ~0u;
      ticks = cur_tick = 0;
      static char buf[sizeof r.readback];
      mode = 0;
      np_loader_set_sampler(sample, NULL, 40);
      int back = np_program_readback(a, p.count, buf, sizeof buf);
      np_loader_set_sampler(NULL, NULL, 0);
      if (back != p.count || !*buf || strcmp(buf, r.readback)) {
        fprintf(stderr, "%s: readback differs from verified listing\n", list[k]);
        bad++;
      }
      int known = 0;
      for (int s = 0; s < 4096; s++) known += step_of[s] > 0;
      const char *title = strrchr(list[k], '/') ? strrchr(list[k], '/') + 1 : list[k];
      char name[512];
      snprintf(name, sizeof name, "%.*s", (int)strlen(title) - 4, title);
      if (back != p.count || known < p.count) {
        fprintf(stderr, "%s: pointer map incomplete (%d of %d steps)\n", name, known, p.count);
        bad++;
        fprintf(md, "<!-- %s: pointer map incomplete -->\n", name);
      }
      bool ran = false;
      if (text) {
        mode = 1;
        np_loader_set_sampler(sample, NULL, sampler_slice);
        static np_script_report sr;
        if (np_script_run(a, text, &sr) != NP_PROG_OK || !sr.checks) {
          fprintf(stderr, "%s: %s\n%s\n", script, sr.message, sr.log);
          bad++;
        }
        np_loader_set_sampler(NULL, NULL, 0);
        ran = true;
      }
      /* A script that edits program memory (g P/R) inserts steps after a label: the steps after it move, so
         their pointer values no longer match the map; only the steps up to that label are judged. */
      int edit_from = p.count;
      if (text && strstr(text, "g R/S")) {
        const char *g = strstr(text, "keys: GTO ");
        if (g && isalnum((unsigned char)g[10])) {
          for (int s = 1; s <= p.count; s++) {
            const np_prog_step *st = &p.step[s - 1];
            if (is_label(st)) {
              int want = g[10] >= '0' && g[10] <= '9' ? g[10] - '0' : g[10] - 'A' + 11;
              if (atoi(st->code[2]) == want) { edit_from = s; break; }
            }
          }
        }
      }
      int w12 = !strcmp(p.model, "12c") ? 2 : 3;            /* the 12C numbers its steps 01 ... 99 */
      char list_s[8192] = "", notes[8192] = "";
      int uncovered = 0, skipped = 0;
      for (int s = 1; s <= p.count; s++) {
        if (s > edit_from) { skipped++; continue; }
        const np_prog_step *st = &p.step[s - 1];
        if (executed[s]) continue;
        uncovered++;
        char one[32];
        snprintf(one, sizeof one, "%s%0*d", *list_s ? " " : "", w12, s);
        strcat(list_s, one);
        const char *kd = kind(st, p.model);
        if (*kd) {
          char nt[64];
          snprintf(nt, sizeof nt, "%s%0*d %s", *notes ? "; " : "", w12, s, kd);
          strcat(notes, nt);
        }
      }
      book_steps += p.count;
      book_uncov += uncovered;
      programs++;
      char row[16384];
      char tail[160] = "";
      if (skipped) snprintf(tail, sizeof tail, "%sand %0*d-%0*d: the example keys the function into program memory, so these steps move and are not judged", *list_s ? "; " : "", w12, edit_from + 1, w12, p.count);
      char lst[9000];
      snprintf(lst, sizeof lst, "%s%s", ran ? (*list_s ? list_s : (skipped ? "" : "none")) : "no script: every step", tail);
      snprintf(row, sizeof row, "| %s | %d | %d | %s | %s |\n", name, p.count, uncovered, lst, *notes ? notes : "");
      if (strlen(rows) + strlen(row) < sizeof rows) strcat(rows, row);
      np_close(a);
      free(text);
    }
    fprintf(md, "%d of %d steps are executed by an example; %d are not.\n\n", book_steps - book_uncov, book_steps, book_uncov);
    fprintf(md, "| Program | Steps | Not executed | Step numbers | Dotted / indirect / I operand among them |\n|---|---:|---:|---|---|\n%s\n", rows);
    total_steps += book_steps;
    total_uncov += book_uncov;
  }
  fprintf(md, "## Total\n\n%d programs, %d steps, %d steps not executed by any example (%d%%).\n", programs, total_steps, total_uncov,
          total_steps ? 100 * total_uncov / total_steps : 0);
  if (out) fclose(md);
  return bad ? 1 : 0;
}
