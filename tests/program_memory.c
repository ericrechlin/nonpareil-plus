/* SPDX-License-Identifier: GPL-2.0-or-later */
/* Program memory viewer/editor core.
   np-program-memory-test CALCULATORS [PACS]
   - capability matrix: editor models report read+edit, and the HP-41 and
     HP-95C report a program catalog;
   - mnemonics: the C engine reproduces the mnemonic column of every
     load-verified listing under PACS (the same corpus
     tools/progmem_tables.py checks), plus spot checks;
   - read: a keyed-in program reads back with the same codes;
   - edit: change, insert and remove apply and verify, absolute GTO targets
     renumber, and a failed apply (a step the 25 stores differently)
     restores the snapshot so the running program survives;
   - saved-state compatibility: apply, save, restore, read - same steps. */
#include "program_memory.h"
#include "program_editor.h"
#include "program_listing.h"
#include "hp41_listing.h"
#include "hp41_program.h"
#include "keymap.h"
#include "firmware.h"
#include "debug_view.h"
#include <ctype.h>
#include <dirent.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>

static int failures;
#define CHECK(cond, ...) do { if (!(cond)) { fprintf(stderr, "FAIL: " __VA_ARGS__); fputc('\n', stderr); failures++; } } while (0)

static np_app *open_model(const char *dir, const char *model) {
  char path[4096];
  const char *face = !strcmp(model, "15c-192") ? "15c" : !strcmp(model, "16c-extended") ? "16c" : model;
  snprintf(path, sizeof path, "%s/%s%s/%s.kml", dir, face, !strcmp(face, "95c") ? "-adaptive" : "",
           face);
  np_app *a = np_open(path);
  if (!a) return NULL;
  if (face != model && !np_firmware_select(a, model)) return NULL;
  sim_advance(a->sim, 300000);
  return a;
}

/* ---- capability matrix --------------------------------------------------- */
static void caps(const char *dir) {
  static const char *supported[] = {"25", "25c", "29c", "19c", "33e", "33c",
                                    "34c", "38e", "38c", "10c", "11c", "12c",
                                    "15c", "15c-192", "16c", "16c-extended",
                                    "55", "67", "97"};
  for (unsigned i = 0; i < sizeof supported / sizeof supported[0]; i++) {
    np_progmem_caps c;
    CHECK(np_progmem_caps_for(supported[i], &c) && c.supported,
          "%s should be supported", supported[i]);
    CHECK(c.family && c.family[0], "%s has no family", supported[i]);
  }
  static const char *unsupported[] = {"41c", "41cv", "41cx", "65", "95c", "35", "45", "10", "01"};
  for (unsigned i = 0; i < sizeof unsupported / sizeof unsupported[0]; i++) {
    np_progmem_caps c;
    bool known = np_progmem_caps_for(unsupported[i], &c);
    CHECK(!c.supported, "%s should be unsupported", unsupported[i]);
    CHECK(!known || (c.note && c.note[0]), "%s lacks an explanation", unsupported[i]);
  }
  char path[4096];
  snprintf(path, sizeof path, "%s/95c-adaptive/95c.kml", dir);
  np_app *a = np_open(path);
  CHECK(a, "95c: cannot open for capability check: %s", np_open_error());
  if (a) {
    unsigned capabilities = np_capabilities(a);
    CHECK((capabilities & NP_CAP_PROGRAM_MEMORY) &&
          np_progmem_catalog_for(a) == NP_PROGMEM_HP95C_SLOTS,
          "95c should offer a Program Memory catalog");
    np_program_info slots[4];
    CHECK(np_progmem_catalog(a, slots, 4) == 4 && !strcmp(slots[0].name, "A") &&
          !strcmp(slots[3].name, "D"), "95c should offer all four slots");
    sim_advance(a->sim, 300000);
    char error[256];
    CHECK(np_progmem_import_catalog(a, 0, "model: 95c\nA-001  1\nD-001  4", error, sizeof error),
          "95c multi-slot import: %s", error);
    CHECK(np_progmem_import_catalog(a, 0, "model: 95c\n", error, sizeof error), "95c clear A: %s", error);
    char *d = np_progmem_export_text(a, 3, NULL);
    CHECK(d && strstr(d, "D-001  4"), "95c slot D survived clearing A: %s", d ? d : "(null)");
    free(d);
    CHECK(np_progmem_import_catalog(a, 3, "model: 95c\n", error, sizeof error), "95c clear D: %s", error);
    sim_stop(a->sim);
    char *empty = np_progmem_view(a, 3);
    CHECK(empty && !*empty && !sim_running(a->sim), "fresh paused 95c slot D should be empty");
    free(empty);
    np_close(a);
  }
  snprintf(path, sizeof path, "%s/41cx-adaptive/41cx.kml", dir);
  a = np_open(path);
  CHECK(a, "41cx: cannot open for capability check: %s", np_open_error());
  if (a) {
    CHECK((np_capabilities(a) & NP_CAP_PROGRAM_MEMORY) &&
          np_progmem_catalog_for(a) == NP_PROGMEM_HP41_CATALOG,
          "41cx should offer a Program Memory catalog");
    sim_advance(a->sim, 300000);
    char error[256];
    CHECK(np_progmem_import_catalog(a, 0, "LBL \"NEW\"\n3\nEND", error, sizeof error),
          "41cx fresh catalog import: %s", error);
    char *before = np_progmem_export_text(a, 0, NULL);
    CHECK(before && strstr(before, "NEW"), "41cx fresh program missing");
    CHECK(np_progmem_import_catalog(a, 0, "LBL \"LONGER\"\n3\nEND", error, sizeof error),
          "41cx longer label: %s", error);
    free(before);
    before = np_progmem_export_text(a, 0, NULL);
    CHECK(before && strstr(before, "LONGER") && strstr(before, "03 END"), "41cx renamed program");
    CHECK(!np_progmem_import_catalog(a, 0, "LBL \"NO\"\nBAD INSTRUCTION", error, sizeof error),
          "41cx accepted invalid instruction");
    char *after = np_progmem_export_text(a, 0, NULL);
    CHECK(before && after && !strcmp(before, after), "41cx failed import changed memory");
    free(before);
    free(after);
    np_close(a);
  }
  a = open_model(dir, "65");
  CHECK(a, "65: cannot open");
  if (a) {
    char error[256];
    CHECK(np_progmem_import_catalog(a, 0, "PROG\n2\n23\n11\nEND\n", error, sizeof error),
          "65 card listing import: %s", error);
    char *before = np_progmem_export_text(a, 0, NULL);
    CHECK(before && strstr(before, "23\n11"), "65 card export changed codes");
    CHECK(!np_progmem_import_catalog(a, 0, "PROG 2\n23\n99 99", error, sizeof error),
          "65 accepted invalid code");
    CHECK(!np_progmem_import_catalog(a, 0, "PROG\n2\n23\nEND\n", error, sizeof error),
          "65 accepted fewer steps than the declared count");
    char *after = np_progmem_export_text(a, 0, NULL);
    CHECK(before && after && !strcmp(before, after), "65 changed memory on refusal");
    free(before);
    free(after);
    np_close(a);
  }
  np_progmem_caps c25, c15;
  CHECK(np_progmem_caps_for("25", &c25) && !strcmp(c25.branches, "absolute step numbers"),
        "25 branches must be absolute step numbers");
  CHECK(np_progmem_caps_for("15c", &c15) && !strcmp(c15.branches, "labels") && c15.max_steps == 0,
        "15C branches by label with shared memory");
}

/* ---- mnemonics against the book listings --------------------------------- */
static void fold(const char *in, char *out, size_t size) {
  /* One canonical form, token by token (as tools/progmem_tables.py folds):
     symbols mapped, digits by value, spacing and punctuation dropped. */
  static const struct { const char *old, *new; } map[] = {
    {"→", "->"}, {"←", "<-"}, {"≤", "<="}, {"≥", ">="}, {"≠", "!="}, {"⁻¹", "-1"},
    {"ˣ", "^x"}, {"²", "^2"}, {"x̄", "xbar"}, {"ŷ", "yhat"}, {"π", "pi"},
    {"Σ", "sigma"}, {"↓", "dn"}, {"↑", "up"}, {"−", "-"}, {"×", "x"},
    {"÷", "/"}, {"≷", "<>"}, {"⇄", "<>"}, {"√", "sqrt"}, {"∆", "delta"}, {"Δ", "delta"}, {"¹", "1"}, {"•", "."},
  };
  static const struct { const char *old, *new; } alias[] = {
    {"enterup", "enter"}, {"entup", "enter"}, {"rldn", "rdn"},
    {"rlup", "rup"}, {"sigma", "QQQ"}, {"sig", "sigma"}, {"QQQ", "sigma"},
    {"10tox", "10^x"}, {"xsqr", "x^2"}, {"ytox", "y^x"}, {"etox", "e^x"},
  };
  size_t used = 0;
  const char *p = in;
  while (*p && used + 1 < size) {
    while (*p == ' ' || *p == ',') p++;
    const char *tok = p;
    while (*p && *p != ' ' && *p != ',') p++;
    if (p == tok) break;
    bool digits = true;
    for (const char *c = tok; c < p; c++)
      if (!isdigit((unsigned char)*c)) digits = false;
    if (digits) {
      used += (size_t)snprintf(out + used, size - used, "%d", atoi(tok));
      continue;
    }
    for (const char *c = tok; c < p && used + 1 < size;) {
      size_t took = 1;
      const char *rep = NULL;
      for (unsigned i = 0; i < sizeof map / sizeof map[0]; i++)
        if (c + strlen(map[i].old) <= p &&
            !strncmp(c, map[i].old, strlen(map[i].old))) {
          rep = map[i].new;
          took = strlen(map[i].old);
          break;
        }
      if (rep) {
        used += (size_t)snprintf(out + used, size - used, "%s", rep);
      } else {
        char ch = (char)tolower((unsigned char)*c);
        if (isalnum((unsigned char)ch) || strchr("<>=!^.-()+/", ch))
          out[used++] = ch;
        else if (ch == '*')
          out[used++] = 'x';
      }
      c += took;
    }
  }
  out[used] = 0;
  for (unsigned i = 0; i < sizeof alias / sizeof alias[0]; i++) {
    char tmp[128];
    snprintf(tmp, sizeof tmp, "%s", out);
    const char *src = tmp;
    char *dst = out;
    size_t n = strlen(alias[i].old);
    while (*src) {
      if (!strncmp(src, alias[i].old, n)) {
        strcpy(dst, alias[i].new);
        dst += strlen(alias[i].new);
        src += n;
      } else
        *dst++ = *src++;
    }
    *dst = 0;
  }
}

static int check_listing_file(const char *path) {
  FILE *f = fopen(path, "r");
  if (!f) return 0;
  char line[512], model[32] = "", error[256];
  static np_program p;
  int file_failures = 0, steps = 0;
  while (fgets(line, sizeof line, f)) {
    if (!strncmp(line, "model:", 6)) {
      snprintf(model, sizeof model, "%s", line + 7);
      model[strcspn(model, "\r\n")] = 0;   /* the header line's newline */
      continue;
    }
    if (!model[0]) continue;
    /* one step line at a time, so the mnemonic column stays with its codes */
    char one[600];
    snprintf(one, sizeof one, "model: %s\n%s", model, line);
    if (!np_program_parse(one, &p, error, sizeof error)) continue;
    for (int i = 0; i < p.count; i++) {
      const char *codes[NP_PROG_MAX_CODES];
      for (int k = 0; k < p.step[i].count; k++) codes[k] = p.step[i].code[k];
      char got[72];
      if (!p.step[i].mnemonic[0]) continue;      /* codes-only listing */
      if (strstr(p.step[i].mnemonic, "//")) continue;   /* annotated line */
      steps++;
      if (!np_progmem_mnemonic(model, codes, p.step[i].count, got, sizeof got)) {
        fprintf(stderr, "FAIL: %s: step %d %s: no mnemonic\n", path,
                p.step[i].number, p.step[i].mnemonic);
        file_failures++;
        continue;
      }
      char a[128], b[128];
      fold(got, a, sizeof a);
      fold(p.step[i].mnemonic, b, sizeof b);
      if (strcmp(a, b)) {
        fprintf(stderr, "FAIL: %s: step %d %s: table says %s\n", path,
                p.step[i].number, p.step[i].mnemonic, got);
        file_failures++;
      }
    }
  }
  fclose(f);
  failures += file_failures;
  return steps;
}

static void walk(const char *dir, int *steps, int *files) {
  DIR *d = opendir(dir);
  if (!d) return;
  struct dirent *e;
  char path[4096];
  while ((e = readdir(d))) {
    if (e->d_name[0] == '.') continue;
    snprintf(path, sizeof path, "%s/%s", dir, e->d_name);
    DIR *sub = opendir(path);
    if (sub) { closedir(sub); walk(path, steps, files); }
    else if (strlen(path) > 7 && !strcmp(path + strlen(path) - 4, ".txt")) {
      /* .script files are keystroke scripts, not step listings */
      int n = check_listing_file(path);
      if (n) { *steps += n; (*files)++; }
    }
  }
  closedir(d);
}

static void mnemonics(const char *pacs) {
  int steps = 0, files = 0;
  static const char *roots[] = {"programs-teenix", "programs-voyager",
                                "programs-hpcalc"};
  char dir[4096];
  for (unsigned i = 0; i < sizeof roots / sizeof roots[0]; i++) {
    snprintf(dir, sizeof dir, "%s/%s", pacs, roots[i]);
    walk(dir, &steps, &files);
  }
  printf("mnemonic corpus: %d steps in %d listings\n", steps, files);
  CHECK(files >= 40, "expected the book corpus (40+ listings), saw %d", files);

  struct { const char *model, *codes, *want; } spot[] = {
    {"25", "23 51 01", "STO + 1"}, {"25", "14 04", "f sin"}, {"25", "15 02", "g x²"},
    {"25", "13 07", "GTO 07"}, {"25", "13 00", "GTO 00"},
    {"25c", "13 00", "GTO 00"}, {"25c", "13 0", "GTO 00"},
    {"33e", "13 00", "GTO 00"}, {"33c", "13 00", "GTO 00"},
    {"55", "-00", "GTO 00"}, {"25", "14 41", "f x<y?"},
    {"15c", "42 21 11", "f LBL A"}, {"15c", "44 25", "STO I"},
    {"15c", "43 32", "g RTN"}, {"15c", "45 24", "RCL (i)"},
    {"15c", "42 10 11", "f SOLVE A"}, {"15c", "42 20 11", "f INTEGRATE A"},
    {"15c", "42 22 24", "f HYP COS"}, {"15c", "43 22 25", "g HYP-1 TAN"},
    {"16c", "43 23 0", "g DSZ 0"}, {"12c", "43 33 07", "g GTO 7"},
    {"97", "21 0", "LBL 0"}, {"97", "-21", "ENT↑"}, {"97", "16 55", "%CH"},
    {"97", "16 21 04", "SF 4"}, {"67", "31 25 00", "LBL 0"}, {"67", "35 62", "1/X"},
    {"65", "33 08", "STO 8"},
  };
  const char *const roll_down[] = {"33"}, *const roll_up[] = {"43", "33"};
  const char *const exchange[] = {"34"}, *const square_root[] = {"11"};
  const char *const comparison[] = {"43", "34"};
  const char *const delta_percent[] = {"43", "15"};
  char label[72];
  CHECK(np_progmem_mnemonic("15c", roll_down, 1, label, sizeof label) &&
        !strcmp(label, "R↓"), "15C roll down displays a down arrow: %s", label);
  CHECK(np_progmem_mnemonic("15c", roll_up, 2, label, sizeof label) &&
        !strcmp(label, "g R↑"), "15C shifted roll displays an up arrow: %s", label);
  CHECK(np_progmem_mnemonic("15c", exchange, 1, label, sizeof label) &&
        !strcmp(label, "X⇄Y"), "15C exchange displays a double arrow: %s", label);
  CHECK(np_progmem_mnemonic("15c", square_root, 1, label, sizeof label) &&
        !strcmp(label, "√"), "15C square root displays a radical: %s", label);
  CHECK(np_progmem_mnemonic("12c", comparison, 2, label, sizeof label) &&
        !strcmp(label, "g x≤y"), "12C comparison displays the ≤ symbol: %s", label);
  CHECK(np_progmem_mnemonic("15c", delta_percent, 2, label, sizeof label) &&
        !strcmp(label, "g ∆%"), "15C percent change displays delta: %s", label);
  for (unsigned i = 0; i < sizeof spot / sizeof spot[0]; i++) {
    const char *tokens[8];
    char buf[64];
    snprintf(buf, sizeof buf, "%s", spot[i].codes);
    int count = 0;
    for (char *t = strtok(buf, " "); t && count < 8; t = strtok(NULL, " "))
      tokens[count++] = t;
    char got[72];
    bool ok = np_progmem_mnemonic(spot[i].model, tokens, count, got, sizeof got);
    char a[128], b[128];
    fold(ok ? got : "", a, sizeof a);
    fold(spot[i].want, b, sizeof b);
    bool exact = !strncmp(spot[i].want, "GTO 0", 5);
    CHECK(ok && !(exact ? strcmp(got, spot[i].want) : strcmp(a, b)),
          "%s %s: got %s, want %s", spot[i].model,
          spot[i].codes, ok ? got : "(none)", spot[i].want);
  }
}
static void expect_steps(np_progmem_program *p, const char *const *want, int n,
                         const char *what) {
  /* Cleared models fill memory (the 25 with GTO 00, the 97 with R/S), so a
     read can legitimately return more steps than the program: the first n
     are the program. */
  CHECK(p->count >= n, "%s: %d steps, expected at least %d", what, p->count, n);
  for (int i = 0; i < n && i < p->count; i++) {
    char codes[64] = "";
    for (int k = 0; k < p->step[i].count; k++)
      snprintf(codes + strlen(codes), sizeof codes - strlen(codes), "%s%s",
               k ? " " : "", p->step[i].code[k]);
    char a[128], b[128];
    fold(codes, a, sizeof a);
    fold(want[i], b, sizeof b);
    CHECK(!strcmp(a, b), "%s step %d: %s, expected %s", what, i + 1, codes,
          want[i]);
  }
}

static void load_text(np_app *a, const char *text) {
  static np_program p;
  static np_prog_report r;
  char error[256];
  CHECK(np_program_parse(text, &p, error, sizeof error), "parse: %s", error);
  CHECK(np_program_load(a, &p, NULL, &r) == NP_PROG_OK && r.steps_verified == p.count,
        "setup load: %s", r.message);
}


/* One displayed code for a legend on this model's keyboard (the loader's
   own generic-listing trick). */
static const char *code_for(const char *model, const char *legend,
                            char out[8]) {
  const np_keymap_layout *m = np_keymap_find(model);
  if (!m) return NULL;
  for (unsigned i = 0; i < m->count; i++)
    if (!strcmp(m->keys[i].legend, legend)) {
      snprintf(out, 8, "%d", m->keys[i].code);
      return out;
    }
  return NULL;
}

static void read_edit(const char *dir, const char *model) {
  char path[4096];
  snprintf(path, sizeof path, "%s/progmem-test.state", dir);
  np_app *a = open_model(dir, model);
  CHECK(a, "%s: cannot open", model);
  if (!a) return;
  char enter[8], plus[8], times[8], sto[8], chs[8];
  bool unmerged = !strcmp(model, "55");          /* every keystroke a step */
  CHECK(code_for(model, "ENTER↑", enter) || code_for(model, "ENTER", enter),
        "%s: no ENTER", model);
  CHECK(code_for(model, "+", plus) && code_for(model, "×", times) &&
        code_for(model, "STO", sto) && code_for(model, "CHS", chs),
         "%s: no arithmetic keys", model);
  static np_progmem_program p;
  static np_progmem_report r;

  /* Read of a keyed-in program reproduces its codes. */
  char text[512];
  char codes5[16];
  snprintf(codes5, sizeof codes5, "%s%s", unmerged ? chs : sto,
           unmerged ? "" : " 1");
  snprintf(text, sizeof text,
           "model: %s\n01  1  1\n02  ENTER  %s\n03  2  2\n04  +  %s\n"
           "05  %s  %s\n", model, enter, plus,
           unmerged ? "CHS" : "STO 1", codes5);
  char want0[8], want1[8], want4[16];
  snprintf(want0, sizeof want0, "1");
  snprintf(want1, sizeof want1, "%s", enter);
  snprintf(want4, sizeof want4, "%s%s", unmerged ? chs : sto,
           unmerged ? "" : " 1");
  load_text(a, text);
  uint64_t cycles = sim_get_cycle_count(a->sim);
  unsigned paper = a->paper_lines;
  int n = np_progmem_read(a, &p, &r);
  CHECK(n >= 5, "%s read: %d steps (%s)", model, n, r.message);
  CHECK(sim_get_cycle_count(a->sim) == cycles && a->paper_lines == paper,
        "%s: reading program memory ran the live calculator", model);

  const char *want[] = {"1", enter, "2", plus, want4};
  expect_steps(&p, want, 5, "read");
  CHECK(!strcmp(p.model, model), "%s read: model %s", model, p.model);

  char error_import[256] = "";
  char *listing = np_progmem_export_text(a, 0, &p);
  static np_progmem_program imported;
  CHECK(listing && np_progmem_import_listing(model, listing, &imported, error_import, sizeof error_import),
        "%s export/import: %s", model, error_import);
  CHECK(imported.count == p.count, "%s text conversion changed step count", model);
  if (imported.count == p.count) {
    for (int i = 0; i < p.count; i++)
      CHECK(imported.step[i].user == p.step[i].user && imported.step[i].count == p.step[i].count &&
            !memcmp(imported.step[i].code, p.step[i].code, sizeof p.step[i].code),
            "%s conversion changed step %d", model, i + 1);
  }
  free(listing);

  /* Change one step (the + becomes the × key), insert one before it. */
  snprintf(p.step[3].code[0], sizeof p.step[3].code[0], "%s", times);
  p.step[3].count = 1;
  {
    const char *one[1] = {p.step[3].code[0]};
    np_progmem_mnemonic(model, one, 1, p.step[3].mnemonic,
                        sizeof p.step[3].mnemonic);
  }
  np_progmem_step insert;
  memset(&insert, 0, sizeof insert);
  insert.number = 4;
  insert.count = 1;
  snprintf(insert.code[0], sizeof insert.code[0], "2");
  {
    const char *one[1] = {insert.code[0]};
    np_progmem_mnemonic(model, one, 1, insert.mnemonic,
                        sizeof insert.mnemonic);
  }
  CHECK(np_progmem_shift_branches(model, p.step, p.count, 4, +1, r.message,
                                  sizeof r.message),
        "%s: insert renumber: %s", model, r.message);
  memmove(&p.step[4], &p.step[3], 2 * sizeof *p.step);
  p.step[3] = insert;
  p.count++;          /* CLEAR PRGM refills whatever followed */
  for (int i = 0; i < p.count; i++) p.step[i].number = i + 1;
  np_progmem_program trimmed = p;
  trimmed.count = 6;
  int status = np_progmem_apply(a, &trimmed, path, &r);
  CHECK(status == NP_PROG_OK && !r.restored, "%s apply: %s", model, r.message);
  const char *after[] = {"1", enter, "2", "2", times, want4};
  n = np_progmem_read(a, &p, &r);
  expect_steps(&p, after, 6, "after edit");
  CHECK(n >= 6, "%s read back %d steps after edit (%s)", model, n, r.message);

  /* Saved state: what applied survives a save/restore round trip. */
  CHECK(np_state_save(a, path), "%s: state save", model);
  CHECK(np_state_restore(a, path), "%s: state restore", model);
  remove(path);
  n = np_progmem_read(a, &p, &r);
  CHECK(n >= 6, "%s read after restore: %d steps", model, n);

  /* A failing apply leaves the calculator running its old program:
     GTO 99 on the 25-family is stored differently than written, so the
     loader's readback verification fails mid-program. */
  if (!strcmp(model, "25") || !strcmp(model, "25c")) {
    static np_progmem_program bad;
    bad = p;
    bad.count = 4;
    bad.step[3].count = 2;
    snprintf(bad.step[3].code[0], sizeof bad.step[3].code[0], "13");
    snprintf(bad.step[3].code[1], sizeof bad.step[3].code[1], "99");
    bad.count = 4;
    status = np_progmem_apply(a, &bad, path, &r);
    CHECK(status == NP_PROG_MISMATCH && r.restored,
          "%s rollback: status %d, restored %d (%s)", model, status,
          r.restored, r.message);
    const char *survived[] = {"1", enter, "2", "2", times, want4};
    n = np_progmem_read(a, &p, &r);
    expect_steps(&p, survived, 6, "rollback");
    CHECK(n >= 6, "%s program survived the failed apply: %d steps", model, n);
  }

  /* Too many steps is refused before anything is keyed. */
  if (!strcmp(model, "25")) {
    np_progmem_program changed = p;
    changed.count = 1;
    snprintf(changed.step[0].code[0], sizeof changed.step[0].code[0], "9");
    char impossible[4096];
    CHECK(snprintf(impossible, sizeof impossible, "%s/missing.state", path) <
          (int)sizeof impossible, "snapshot test path too long");
    status = np_progmem_apply(a, &changed, impossible, &r);
    CHECK(status == NP_PROG_SNAPSHOT && !r.steps_loaded && !r.restored,
          "snapshot failure must refuse the edit: %s", r.message);
    n = np_progmem_read(a, &p, &r);
    expect_steps(&p, after, 6, "failed snapshot");

    np_progmem_program big = p;
    big.count = NP_PROG_MAX_STEPS;
    for (int i = 0; i < big.count; i++) {
      big.step[i] = p.step[0];
      big.step[i].number = i + 1;
    }
    status = np_progmem_apply(a, &big, path, &r);
    CHECK(status == NP_PROG_TOO_LONG && !r.restored,
          "%s too long: status %d", model, status);
    const char *survived2[] = {"1", enter, "2", "2", times, want4};
    n = np_progmem_read(a, &p, &r);
    expect_steps(&p, survived2, 6, "refused apply");
    CHECK(n >= 6, "%s program survived the refused apply: %d steps", model, n);
  }

  /* Rows/listing round trip. */
  char rows[16384];
  np_progmem_rows(&p, rows, sizeof rows);
  static np_progmem_program back;
  char error[256];
  CHECK(np_progmem_parse_rows(model, rows, &back, error, sizeof error),
        "%s rows parse: %s", model, error);
  CHECK(back.count == p.count, "%s rows round trip", model);
  np_close(a);
}

/* Absolute GTO renumbering on the 25 (the loader's digit-by-digit operand). */
static void renumber(const char *dir) {
  static np_progmem_step steps[6];
  const char *program[] = {"1", "31", "13 05", "51", "23 1"};
  for (int i = 0; i < 5; i++) {
    steps[i].number = i + 1;
    steps[i].count = 0;
    char buf[16];
    snprintf(buf, sizeof buf, "%s", program[i]);
    for (char *t = strtok(buf, " "); t; t = strtok(NULL, " ")) {
      snprintf(steps[i].code[steps[i].count], sizeof steps[0].code[0], "%s", t);
      steps[i].count++;
    }
  }
  char message[256];
  /* Remove step 2: the GTO 05 target moves to 04. */
  memmove(&steps[1], &steps[2], 4 * sizeof *steps);
  CHECK(np_progmem_shift_branches("25", steps, 4, 2, -1, message, sizeof message),
        "renumber remove: %s", message);
  CHECK(!strcmp(steps[1].code[1], "04"), "GTO after remove: %s", steps[1].code[1]);
  /* Insert before it: back to 05. */
  CHECK(np_progmem_shift_branches("25", steps, 4, 2, +1, message, sizeof message),
        "renumber insert: %s", message);
  CHECK(!strcmp(steps[1].code[1], "05"), "GTO after insert: %s", steps[1].code[1]);
  /* Removing the branch's own target is refused. */
  np_progmem_step target[2] = {{.number = 1, .count = 2, .code = {"13", "05"}},
                               {.number = 2, .count = 2, .code = {"13", "03"}}};
  CHECK(!np_progmem_shift_branches("25", target, 2, 3, -1, message, sizeof message),
        "removing a branch target must fail");
  CHECK(strstr(message, "branches to step 3"), "message: %s", message);
  CHECK(!strcmp(target[0].code[1], "05"), "earlier branch changed on refusal");
  /* The 15C branches by label: nothing changes. */
  np_progmem_step label[2] = {{.number = 1, .count = 2, .code = {"22", "3"}},
                              {.number = 2, .count = 1, .code = {"31"}}};
  CHECK(np_progmem_shift_branches("15c", label, 2, 1, +1, message, sizeof message),
        "15C label branch must not renumber");
  CHECK(!strcmp(label[0].code[1], "3"), "15C target unchanged");
  (void)dir;
}

static void user_steps(const char *dir) {
  np_app *a = open_model(dir, "15c");
  CHECK(a, "15c USER mode: cannot open");
  if (!a) return;
  load_text(a, "model: 15c\n001  42,21,11\n002  44,15,u\n003  44,15\n");
  static np_progmem_program p;
  CHECK(np_progmem_read(a, &p, NULL) >= 3, "15c USER-mode readback");
  CHECK(p.step[1].user && p.step[1].count == 2 && !p.step[2].user,
        "15c USER mark must be separate from the key codes");
  p.count = 3;
  p.step[1].mnemonic[0] = 0;
  char rows[512], error[256];
  np_progmem_rows(&p, rows, sizeof rows);
  CHECK(np_progmem_parse_rows("15c", rows, &p, error, sizeof error), "%s", error);
  CHECK(p.step[1].user && p.step[1].count == 2,
        "15c USER mark survives a bridge row with an empty mnemonic");
  np_close(a);
}

static void editor_history(const char *dir, const char *model) {
  np_app *app = open_model(dir, model);
  np_program_editor e = {0};
  bool ok = app && np_editor_open(&e, app, !strcmp(model, "95c") ? 2 : 0);
  CHECK(ok, "%s open editor: %s", model, e.message);
  if (ok) {
    int at = 0;
    char *initial = np_editor_export(&e);
    const char *one = !strncmp(model, "41", 2) ? "=1"
                      : !strcmp(model, "65")   ? "01"
                                               : e.choices.row[0].codes;
    const char *two = !strncmp(model, "41", 2) ? "=2"
                      : !strcmp(model, "65")   ? "02"
                                               : e.choices.row[1].codes;
    bool empty = !e.draft->count;
    if (!empty && !strcmp(one, e.draft->row[0].codes))
      one = e.choices.row[2].codes;
    ok = !np_editor_has_edits(&e) && np_editor_edit(&e, empty ? "insert" : "replace", at, one) && np_editor_has_edits(&e);
    char *middle = np_editor_export(&e);
    ok = ok && np_editor_edit(&e, "replace", at, two);
    char *last = np_editor_export(&e);
    ok = ok && strcmp(middle, last) && np_editor_history(&e, false) && np_editor_history(&e, false);
    char *undone = np_editor_export(&e);
    ok = ok && !strcmp(initial, undone) && !np_editor_has_edits(&e) && !np_editor_history(&e, false) &&
         np_editor_history(&e, true);
    char *redone = np_editor_export(&e);
    ok = ok && !strcmp(middle, redone) && np_editor_has_edits(&e) && np_editor_history(&e, true);
    char *final = np_editor_export(&e);
    ok = ok && !strcmp(final, last) && np_editor_history(&e, false) &&
         np_editor_edit(&e, "replace", at, one) && *np_editor_action(&e, true) &&
         !np_editor_edit(&e, "replace", at, "BAD-CODE") && *np_editor_action(&e, true) &&
         np_editor_edit(&e, "delete", at, "") && !*np_editor_action(&e, true);
    if (ok && !strcmp(model, "95c")) {
      ok = np_editor_history(&e, false) && np_editor_apply(&e, NULL);
      char *slot = np_progmem_export_text(app, 2, NULL),
           *neighbor = np_progmem_export_text(app, 3, NULL);
      ok = ok && slot && strstr(slot, "C-001") && neighbor && !strstr(neighbor, "D-001");
      free(slot);
      free(neighbor);
      ok = ok && np_editor_import(&e, "model: 95c\nC-001  1\nD-001  8\n") &&
           np_editor_edit(&e, "delete", 0, "") && np_editor_apply(&e, NULL);
      slot = np_editor_export(&e);
      neighbor = np_progmem_export_text(app, 3, NULL);
      ok = ok && slot && !strstr(slot, "C-001") && neighbor && strstr(neighbor, "D-001  8");
      free(slot);
      free(neighbor);
      ok = ok && np_editor_import(&e, "model: 95c\nC-001  1\nD-001  8\n");
      char *exported = np_editor_export_file(&e);
      CHECK(exported && strstr(exported, "C-001 1         1\nD-001 8         8\n") &&
            np_editor_import(&e, exported) && np_editor_apply(&e, NULL),
            "95c listing export retains both slot blocks: %s", e.message);
      free(exported);
    }
    if (!strcmp(model, "65")) {
      bool converted = np_editor_import_text(&e, "01\r\n02\r\n");
      char *text = np_editor_text(&e), *file = np_editor_export(&e);
      CHECK(converted && text && !strcmp(text, "# model: 65\n"
                                             "01 01     1\n02 02     2\n") &&
            file && !strcmp(file, "PROG 2\n01\n02\n"),
            "65 Edit as Text omits the count and export recomputes it");
      free(text);
      free(file);
      file = np_editor_export_edited_text(&e, "PROG 0\n03\n");
      CHECK(file && !strcmp(file, "# model: 65\n01 03     3\n") &&
            !strcmp(e.draft->row[0].codes, "01") && np_editor_import(&e, file),
            "65 exporting open editor text preserves the draft and produces an importable listing");
      free(file);
      CHECK(np_editor_import(&e, "# Nonpareil program listing 1\n# model: 65\n"
                                 "# card: hp65\n# card.key.A.normal: \"\\u03b4\"\n"
                                 "# card.key.B.normal: \"x\\u2081\"\n01 03  3\n"),
            "HP-65 card comments import: %s", e.message);
      file = np_editor_export_file(&e);
      CHECK(file && !strncmp(file, "# model: 65\n# card: hp65\n", sizeof "# model: 65\n# card: hp65\n" - 1) &&
            strstr(file, "# card.key.A.normal: \"δ\"\n") &&
            strstr(file, "# card.key.B.normal: \"x₁\"\n"), "HP-65 card comments write literal UTF-8");
      free(file);
      CHECK(!np_editor_import(&e, "# Nonpareil program listing 1\n# model: 65\n"
                                  "# card: hp65\n# card.key.A.normal: \"δ\"\n"
                                  "# card.key.A.normal: \"x₁\"\n01 03  3\n") &&
            strstr(e.message, "duplicate"), "HP-65 duplicate card field: %s", e.message);
      CHECK(!np_editor_import(&e, "PROG 1\n01\n02\n") &&
            np_editor_import_text(&e, "PROG\r\n999\r\n01\r\n02\r\n03\r\nEND\r\n") &&
            np_editor_apply(&e, NULL), "65 old header is accepted in editor: %s", e.message);
      file = np_editor_export(&e);
      CHECK(file && !strcmp(file, "PROG 3\n01\n02\n03\n"),
            "65 applied text reads back with a corrected header");
      free(file);
      CHECK(np_editor_import_text(&e, "# First\nPROG\n2\n01\n# Second\n02  # Inline\nEND\n# Last\n"),
            "65 legacy PROG comments: %s", e.message);
      file = np_editor_export_file(&e);
      CHECK(file && strstr(file, "# First\n01 ") && strstr(file, "# Second\n02 ") &&
            strstr(file, " # Inline\n# Last\n"), "65 legacy PROG comment placement: %s", file);
      free(file);
    }
    if (ok && !strcmp(model, "15c")) {
      char snapshot[] = "/tmp/np-program-listing-XXXXXX";
      int fd = mkstemp(snapshot);
      if (fd >= 0) close(fd);
      char *v1 = np_editor_export_edited_text(&e, "001  42 21 13\n002  44 15 u\n");
      CHECK(fd >= 0 && v1 && strstr(v1, "001 42,21,13  LBL C\n002 44 15 u   STO E (USER)\n") &&
            np_editor_import(&e, v1) && np_editor_apply(&e, snapshot),
            "15c version-one file round trip with USER: %s", e.message);
      if (fd >= 0) remove(snapshot);
      free(v1);
    }
    if (ok && !strcmp(model, "67")) {
      static const char body[] = "X^2\nRCL 7\n0\nSTO 7\nX<>Y\n";
      char pasted[192];
      char *original = np_editor_export_file(&e);
      snprintf(pasted, sizeof pasted, "# Nonpareil program listing 1\n# model: 25\nLBL 9\n%s", body);
      CHECK(!np_editor_import_text(&e, pasted) && strstr(e.message, "Line 3") &&
            strstr(e.message, "HP-25"), "HP-25 label operand must not become a digit: %s", e.message);
      CHECK(!np_editor_import_text(&e, "# model: 25\nLBL 21\n") && strstr(e.message, "Line 2"),
            "HP-25 label operand must not become X<>Y: %s", e.message);
      char *after = np_editor_export_file(&e);
      CHECK(original && after && !strcmp(original, after), "bad HP-25 text changed the HP-67 draft");
      free(original);
      free(after);

      snprintf(pasted, sizeof pasted, "# model: 25\n%s", body);
      CHECK(np_editor_import_text(&e, pasted) && e.draft->count == 8 &&
            !strcmp(e.draft->row[0].codes, "31 25 09") && !strcmp(e.draft->row[6].codes, "84") &&
            !strcmp(e.draft->row[7].codes, "22 09"), "HP-25 stop and restart on HP-67: %s", e.message);

      snprintf(pasted, sizeof pasted, "# model: 67\nLBL 9\n%s", body);
      CHECK(np_editor_import_text(&e, pasted) && e.draft->count == 6 &&
            !strcmp(e.draft->row[0].codes, "31 25 09"), "native HP-67 label: %s", e.message);
    }
    if (ok && !strcmp(model, "97")) {
      char *original = np_editor_export_file(&e);
      CHECK(!np_editor_import(&e, "# Nonpareil program listing 1\n# model: 97\n"
                                 "01 21 11 LBL B\n") &&
            strstr(e.message, "which is LBL A, but the mnemonic LBL B"),
            "97 rejects conflicting code and name: %s", e.message);
      char *after = np_editor_export_file(&e);
      CHECK(original && after && !strcmp(original, after), "bad listing changed the draft");
      CHECK(np_editor_import(&e, "01 35 -55 07 UNKNOWN\n") &&
            strstr(e.message, "Used keycode 35 -55 07 (STO + 7)"),
            "97 reports an unknown mnemonic and uses the code: %s", e.message);
      free(original);
      free(after);
    }
    CHECK(ok, "%s history: %s", model, e.message);
    if (ok)
      printf("PASS %s two-level undo/redo, failed edit and divergent edit\n", model);
    free(initial);
    free(middle);
    free(last);
    free(undone);
    free(redone);
    free(final);
  }
  np_editor_close(&e);
  if (app)
    np_close(app);
}

/* The HP-41 program list's size is the program's bytes through its END, not the nulls
   between its last step and .END. (the web Programs tab shows "LVA (113 bytes)" for this listing). */
static void hp41_list_bytes(const char *dir, const char *pacs) {
  char path[4096];
  snprintf(path, sizeof path, "%s/programs-ul-41/antennas/01 Loaded Vertical Antennas.txt", pacs);
  FILE *f = fopen(path, "rb");
  CHECK(f, "41cx bytes: cannot open %s", path);
  if (!f)
    return;
  static char text[65536];
  text[fread(text, 1, sizeof text - 1, f)] = 0;
  fclose(f);
  snprintf(path, sizeof path, "%s/41cx-adaptive/41cx.kml", dir);
  np_app *a = np_open(path);
  CHECK(a, "41cx bytes: cannot open: %s", np_open_error());
  if (!a)
    return;
  sim_advance(a->sim, 300000);
  char error[256];
  CHECK(np_progmem_import_catalog(a, 0, text, error, sizeof error), "41cx LVA import: %s", error);
  np_program_info items[8];
  size_t n = np_progmem_catalog(a, items, 8);
  CHECK(n == 1 && !strcmp(items[0].name, "LVA") && items[0].bytes == 113,
        "41cx LVA listed as %zu program(s), first %s (%zu bytes), not LVA (113 bytes)", n, n ? items[0].name : "-",
        n ? items[0].bytes : (size_t)0);
  np_close(a);
}

static void panamatik_key(np_app *a, int key) {
  sim_key(a->sim, key, true);
  sim_advance(a->sim, 2000);
  sim_key(a->sim, key, false);
  sim_advance(a->sim, 4000);
}

static void panamatik_read(const char *dir) {
  const char *models[] = {"25", "25c", "29c", "33e", "33c", "34c", "38e", "38c"};
  for (size_t i = 0; i < sizeof models / sizeof *models; i++) {
    const char *model = models[i];
    char firmware[16], text[128], error[128];
    snprintf(firmware, sizeof firmware, "%s-lp", model);
    np_app *a = open_model(dir, model);
    bool opened = a && np_firmware_select(a, firmware);
    CHECK(opened, "%s: open Panamatik firmware", model);
    if (opened) {
      np_program listing;
      snprintf(text, sizeof text, "model: %s\n01  2\n02  3\n", model);
      np_prog_report load = {0};
      bool loaded = np_program_parse(text, &listing, error, sizeof error) &&
                    np_program_load(a, &listing, NULL, &load) == NP_PROG_OK;
      CHECK(loaded, "%s: load listing: %s", firmware, load.message);
      if (loaded) {
        bool financial = !strncmp(model, "38", 2), hp34c = !strcmp(model, "34c");
        if (financial) {
          panamatik_key(a, 25);
          panamatik_key(a, 41);
        } else {
          sim_set_switch(a->sim, 1, 0);
          sim_advance(a->sim, 4000);
        }
        if (financial || hp34c) panamatik_key(a, 25);
        panamatik_key(a, financial ? 44 : hp34c ? 24 : 11);
        sim_program_position current = sim_program_display_position(a->sim);
        CHECK(current.number == 1, "%s: debugger follows step 1 (got %u, display %s)",
              firmware, current.number, np_display_text(a));
        np_progmem_program program;
        np_progmem_report read;
        unsigned long long cycles = sim_get_cycle_count(a->sim);
        int count = np_progmem_read(a, &program, &read);
        CHECK(count >= 2 && program.step[1].number == 2 &&
              !strcmp(program.step[1].mnemonic, "3"),
              "%s: Program Memory: %s", firmware, read.message);
        char *rows = np_debug_report_text(a, true, NP_DB_ROWS, 0, -1, false);
        CHECK(rows && strstr(rows, "2\t3\t"), "%s: debugger listing", firmware);
        free(rows);
        CHECK(sim_get_cycle_count(a->sim) == cycles &&
              sim_program_display_position(a->sim).number == current.number,
              "%s: reading changed the live calculator", firmware);
      }
    }
    if (a) np_close(a);
  }
}

static void listing_replacement(const char *dir) {
  np_program_editor e = {0};
  np_app *a = open_model(dir, "41cx");
  CHECK(a && np_editor_open(&e, a, 0), "open HP-41 for listing imports");
  if (e.draft) {
    CHECK(np_editor_import(&e, "LBL \"KEEP\"\nENTER\nEND\nLBL \"SWAP\"\nCHS\nEND\n") &&
          np_editor_apply(&e, NULL), "import two HP-41 programs: %s", e.message);
    char *keep = np_progmem_export_text(a, 0, NULL);
    CHECK(np_editor_open(&e, a, 0) &&
          np_editor_import(&e, "LBL \"EXTRA\"\nPI\n.END.\n") &&
          np_editor_apply(&e, NULL) && e.index == 2 && np_progmem_catalog(a, NULL, 0) == 3,
          "append a new HP-41 name while another program is selected: %s", e.message);
    char *extra = np_progmem_export_text(a, 2, NULL);
    CHECK(np_editor_open(&e, a, 0) &&
          np_editor_import(&e, "LBL \"SWAP\"\nABS\nEND\n") &&
          np_editor_apply(&e, NULL) && e.index == 1 && np_progmem_catalog(a, NULL, 0) == 3,
          "replace the matching HP-41 name while another program is selected: %s", e.message);
    char *after_keep = np_progmem_export_text(a, 0, NULL);
    char *after_extra = np_progmem_export_text(a, 2, NULL);
    char *swapped = np_progmem_export_text(a, 1, NULL);
    CHECK(keep && after_keep && !strcmp(keep, after_keep) && extra && after_extra &&
          !strcmp(extra, after_extra) && swapped && strstr(swapped, "02 ABS\n") &&
          !strstr(swapped, "CHS"), "only the matching HP-41 program changed");
    free(keep);
    free(after_keep);
    free(extra);
    free(after_extra);
    free(swapped);
    CHECK(np_editor_import_text(&e, "01 LBL \"SWAP\"\n02 ABS\n03 SQRT\n04 END\n") &&
          np_editor_apply(&e, NULL) && e.index == 1 && np_progmem_catalog(a, NULL, 0) == 3,
          "paste before END extends the selected HP-41 program: %s", e.message);
    swapped = np_progmem_export_text(a, 1, NULL);
    CHECK(swapped && strstr(swapped, "02 ABS\n03 SQRT\n"), "both HP-41 instructions are resident");
    free(swapped);
    const uint8_t duplicate[] = {0xc0, 0, 0xf5, 0, 'S', 'W', 'A', 'P', 0x11, 0xc0, 0, 0x0d};
    uint8_t before[8192], after[8192];
    CHECK(np_hp41_import_raw_bytes(a, duplicate, sizeof duplicate), "seed an ambiguous resident HP-41 name");
    size_t bytes = np_hp41_all_program_bytes(a, before, sizeof before);
    CHECK(np_editor_import(&e, "LBL \"ADDED\"\nENTER\nEND\nLBL \"SWAP\"\nCHS\nEND\n") &&
          !np_editor_apply(&e, NULL) && strstr(e.message, "More than one"),
          "an ambiguous name refuses the whole HP-41 import: %s", e.message);
    CHECK(bytes && np_hp41_all_program_bytes(a, after, sizeof after) == bytes &&
          !memcmp(before, after, bytes), "a failed batch restores all HP-41 program bytes");
  }
  np_editor_close(&e);
  if (a) np_close(a);

  a = open_model(dir, "95c");
  CHECK(a && np_editor_open(&e, a, 0), "open HP-95C for listing imports");
  if (e.draft) {
    CHECK(np_editor_import(&e, "model: 95c\nA-001 1\nB-001 2\nC-001 3\nC-002 4\nD-001 4\n") &&
          np_editor_apply(&e, NULL), "seed all four HP-95C slots: %s", e.message);
    CHECK(np_editor_import(&e, "model: 95c\nC-001 5\nD-001 6\n") &&
          np_editor_draft_index(&e) == 2 && np_editor_history(&e, false) &&
          np_editor_draft_index(&e) == 0 && np_editor_history(&e, true) &&
          np_editor_apply(&e, NULL) && e.index == 2,
          "named HP-95C import targets C and D with A selected: %s", e.message);
    const char *expected[] = {"A-001  1", "B-001  2", "C-001  5", "D-001  6"};
    for (int slot = 0; slot < 4; slot++) {
      char *text = np_progmem_export_text(a, slot, NULL);
      CHECK(text && strstr(text, expected[slot]) && !strstr(text, "-002"), "HP-95C slot %c: %s",
            'A' + slot, text ? text : "(missing)");
      free(text);
    }
    CHECK(np_editor_open(&e, a, 1) && np_editor_import(&e, "model: 95c\n7\n") &&
          np_editor_apply(&e, NULL) && e.index == 1 &&
          np_editor_import_text(&e, "model: 95c\nB-001 7\nB-002 8\n") &&
          np_editor_apply(&e, NULL), "unqualified import and text append affect selected B: %s", e.message);
    char *slot = np_progmem_export_text(a, 1, NULL);
    CHECK(slot && strstr(slot, "B-001  7\nB-002  8"), "both pasted steps are resident in B");
    free(slot);
  }
  np_editor_close(&e);
  if (a) np_close(a);

  const char *models[] = {"25", "55", "16c", "65"};
  for (size_t i = 0; i < sizeof models / sizeof models[0]; i++) {
    const char *model = models[i];
    a = open_model(dir, model);
    CHECK(a && np_editor_open(&e, a, 0), "open HP-%s for listing imports", model);
    if (e.draft) {
      char snapshot[] = "/tmp/np-import-replace-XXXXXX";
      int fd = mkstemp(snapshot);
      if (fd >= 0) close(fd);
      bool hp16 = !strcmp(model, "16c");
      bool hp55 = !strcmp(model, "55");
      bool hp65 = !strcmp(model, "65");
      const char *original = hp16 ? "LBL A\n8\nRTN\nLBL B\n9\nRTN\n" :
                             hp65 ? "PROG 2\n08\n09\n" : "08\n09\n";
      const char *replacement = hp65 ? "PROG 1\n07\n" : "07\n";
      char cold[49 * 24] = "", full[49 * 3 + 1] = "";
      if (hp55) {
        CHECK(np_program_readback(a, 49, cold, sizeof cold) == 49, "read all HP-55 power-on steps");
        for (int step = 0; step < 49; step++) memcpy(full + 3 * step, "09\n", 3);
        original = full;
      }
      CHECK(fd >= 0 && np_editor_import(&e, original) && np_editor_apply(&e, snapshot) &&
            np_editor_import(&e, replacement) && np_editor_apply(&e, snapshot),
            "HP-%s import a short listing over a longer one: %s", model, e.message);
      char *text = np_editor_text(&e);
      CHECK(text && !strstr(text, "LBL") && !strstr(text, "02 09") &&
            e.draft->count > 0 && strstr(e.draft->row[0].mnemonic, "7"), "HP-%s resident text: %s",
            model, text ? text : "(missing)");
      free(text);
      if (hp55) {
        char readback[sizeof cold];
        CHECK(np_program_readback(a, 49, readback, sizeof readback) == 49 &&
              !strncmp(readback, "01  07\n", 7) && strchr(cold, '\n') &&
              !strcmp(readback + 7, strchr(cold, '\n') + 1),
              "HP-55 short import matches the power-on tail through step 49: %s", readback);
        const char *sources[] = {"# model: 25\n01  07\n", "# model: 65\n01  07\n"};
        for (size_t j = 0; j < sizeof sources / sizeof sources[0]; j++)
          CHECK(np_editor_import(&e, full) && np_editor_apply(&e, snapshot) &&
                np_editor_import_text(&e, sources[j]) && np_editor_apply(&e, snapshot) &&
                np_program_readback(a, 49, readback, sizeof readback) == 49 &&
                !strncmp(readback, "01  07\n", 7) && strchr(cold, '\n') &&
                !strcmp(readback + 7, strchr(cold, '\n') + 1),
                "HP-55 translation from source %zu restores the power-on tail: %s", j + 1, e.message);
        CHECK(np_editor_import_text(&e, "# model: 55\n") && np_editor_apply(&e, snapshot) &&
              np_program_readback(a, 49, readback, sizeof readback) == 49 && !strcmp(readback, cold),
              "HP-55 empty draft restores all power-on steps: %s", e.message);
      }
      if (hp65 || !strcmp(model, "25")) {
        const char *filler = hp65 ? "35 01" : "13 00";
        CHECK(e.draft && e.draft->count >= 2 && !strcmp(e.draft->row[1].codes, filler),
              "HP-%s replacement fills the old tail with %s", model, filler);
      }
      CHECK(np_editor_import_text(&e, "01: 07\n02: 03\n") && np_editor_apply(&e, snapshot) &&
            e.draft->count >= 2 && strstr(e.draft->row[0].mnemonic, "7") &&
            strstr(e.draft->row[1].mnemonic, "3"), "HP-%s paste appends in Edit as Text: %s", model, e.message);
      if (fd >= 0) remove(snapshot);
    }
    np_editor_close(&e);
    if (a) np_close(a);
  }
  puts("Checked listing replacement and Edit as Text append on HP-25, 41CX, 55, 65, 95C and 16C");
}

static void hp41_export_names(void) {
  np_listing_text listing = {0};
  bool written = np_listing_header(&listing, "41cx") &&
                 np_listing_step(&listing, "41cx", 0, 1, 3, NULL, "LBL \"↑\"") &&
                 np_listing_step(&listing, "41cx", 0, 2, 3, NULL, "XEQ d") &&
                 np_listing_step(&listing, "41cx", 0, 3, 3, NULL, "FS?C 22");
  const uint8_t expected[] = {0xc0, 0x00, 0xf2, 0x00, 0x5e, 0xe0, 0x00, 0x7e,
                              0xaa, 22, 0xc0, 0x00, 0x0d};
  uint8_t bytes[32];
  char error[256] = "";
  CHECK(written && np_hp41_assemble(listing.s, bytes, sizeof bytes, error, sizeof error) == sizeof expected &&
        !memcmp(bytes, expected, sizeof expected), "HP-41 canonical Alpha, synthetic label and flag test: %s", error);
  free(listing.s);
}

/* Every way Apply (and Convert Text to Steps) fails starts its message with
   "Error: ", once. */
static void expect_error(const np_program_editor *e, const char *part, const char *path) {
  if (getenv("NP_SHOW")) printf("%s: %s\n", path, e->message);
  CHECK(!strncmp(e->message, "Error: ", 7) && !strstr(e->message + 7, "Error: ") &&
        strstr(e->message, part), "%s: \"%s\"", path, e->message);
}

/* Text with several bad lines lists each of them, by its own line number. */
static void error_list(const char *dir) {
  static const struct { const char *model, *text, *lines; int count; } cases[] = {
    /* Leading blank lines count; a skipped step number is one error. */
    {"25", "\n\n01  07\n02  08\nNOT-A-KEY\n05  07\n06  08\nNOR-THIS\n", "5 6 8 ", 3},
    {"25", "07\nNOT-A-KEY\n08\nNOR-THIS\n", "2 4 ", 2},
    {"67", "001  07\n002  NOT-A-KEY\n003  08\n004  NOR-THIS\n", "2 4 ", 2},
    {"41cv", "01 LBL \"A\"\n02 NOTAKEY\n03 +\n04 NORTHIS\n05 END\n", "2 4 ", 2},
    {"65", "01  07\n02  NOT-A-KEY\n03  08\n04  NOR-THIS\n", "2 4 ", 2},
    {"95c", "A-001  07\nA-002  NOT-A-KEY\nA-003  08\nA-004  NOR-THIS\n", "2 4 ", 2},
  };
  for (size_t c = 0; c < sizeof cases / sizeof *cases; c++) {
    np_program_editor e = {0};
    np_app *a = open_model(dir, cases[c].model);
    CHECK(a && np_editor_open(&e, a, 0), "%s: open the editor: %s", cases[c].model, e.message);
    if (a && e.draft) {
      CHECK(!np_editor_command(&e, a, "convert-text", 0, cases[c].text), "%s: convert", cases[c].model);
      expect_error(&e, "ine ", cases[c].model);
      char *list = np_editor_command(&e, a, "errors", 0, "");
      char lines[64] = "";
      int count = 0;
      for (const char *p = list ? list : ""; *p; p += strcspn(p, "\n") + 1, count++) {
        int line = 0;
        if (sscanf(p, "Line %d", &line) == 1)
          snprintf(lines + strlen(lines), sizeof lines - strlen(lines), "%d ", line);
      }
      CHECK(count == cases[c].count && !strcmp(lines, cases[c].lines), "%s #%zu: %s; errors \"%s\"",
            cases[c].model, c, e.message, list ? list : "(none)");
      free(list);
      CHECK(!np_editor_convert(&e, "NOT-A-KEY\n") && !*np_editor_errors(&e),
            "%s: one error stays in the status line: \"%s\"", cases[c].model, np_editor_errors(&e));
    }
    np_editor_close(&e);
    if (a)
      np_close(a);
  }
}

static void apply_errors(const char *dir) {
  np_program_editor e = {0};
  CHECK(!np_editor_apply(&e, NULL), "apply with no draft");
  expect_error(&e, "Could not apply", "no draft");

  np_app *a = open_model(dir, "25"), *other = open_model(dir, "25");
  CHECK(a && other && np_editor_open(&e, a, 0), "open HP-25 editors");
  if (a && other && e.draft) {
    CHECK(np_editor_import_text(&e, "07\n") && np_editor_apply(&e, "/tmp/np-apply-errors.state"),
          "a good apply: %s", e.message);
    CHECK(strncmp(e.message, "Error: ", 7), "success is not marked: %s", e.message);
    CHECK(np_editor_import_text(&e, "08\n"), "a draft to apply: %s", e.message);
    CHECK(!np_editor_apply(&e, "/no/such/folder/x.state"), "apply without a snapshot");
    expect_error(&e, "recovery snapshot", "snapshot");
    sim_stop(a->sim);
    CHECK(!np_editor_apply(&e, "/tmp/np-apply-errors.state"), "apply while paused");
    expect_error(&e, "Resume the calculator", "paused");
    char *rows = np_editor_command(&e, a, "apply", 0, "/tmp/np-apply-errors.state");
    CHECK(!rows, "the apply command fails while paused");
    expect_error(&e, "Resume the calculator", "paused, by command");
    /* Export, Copy and Edit as Text say why there is nothing to give. */
    np_program_editor unread = {0};
    CHECK(!np_editor_open(&unread, a, 0), "a paused calculator cannot be read");
    for (int i = 0; i < 2; i++) {
      const char *command = i ? "edit-text" : "export";
      CHECK(!np_editor_command(&unread, a, command, 0, "") &&
            !strcmp(unread.message, "Could not read any program (the calculator paused, "
                                    "or PRGM step 0 was unreachable)."),
            "%s while paused: \"%s\"", command, unread.message);
    }
    np_editor_close(&unread);
    sim_start(a->sim);
    CHECK(!np_editor_command(&e, other, "apply", 0, ""), "apply for a replaced calculator");
    expect_error(&e, "calculator changed", "replaced calculator");
    CHECK(!np_editor_command(&e, NULL, "apply", 0, ""), "apply with no calculator");
    expect_error(&e, "calculator changed", "no calculator");
    CHECK(!np_editor_command(&e, other, "convert-text", 0, "07\n"), "convert for a replaced calculator");
    expect_error(&e, "calculator changed", "convert, replaced calculator");
    CHECK(!np_editor_command(&e, a, "convert-text", 0, "NOT-A-KEY\n"), "convert bad text");
    expect_error(&e, "", "convert, bad text");
    CHECK(!np_editor_convert(&e, "model: 67\n001 24\n"), "convert a listing for another model");
    expect_error(&e, "", "convert, other model");
    char model[sizeof e.model];
    memcpy(model, e.model, sizeof model);
    e.model[0] = 'x';
    CHECK(!np_editor_apply(&e, NULL), "apply after the model changed");
    expect_error(&e, "Could not apply", "model changed");
    memcpy(e.model, model, sizeof model);
  }
  np_editor_close(&e);
  if (a) np_close(a);
  if (other) np_close(other);
  remove("/tmp/np-apply-errors.state");

  a = open_model(dir, "95c");
  CHECK(a && np_editor_open(&e, a, 0), "open HP-95C editor");
  if (a && e.draft) {
    CHECK(np_editor_import(&e, "model: 95c\nA-001 1\n") && np_editor_apply(&e, NULL), "seed slot A: %s", e.message);
    CHECK(np_editor_import(&e, "model: 95c\nB-001 2\n") && np_editor_import_text(&e, "model: 95c\nB-001 3\n"),
          "a slot draft: %s", e.message);
    np_editor_draft draft = *e.draft;
    e.draft->display_only = true;
    CHECK(!np_editor_apply(&e, NULL), "apply display-only words");
    expect_error(&e, "display-only", "display only");
    e.draft->display_only = draft.display_only;
    sim_stop(a->sim);
    CHECK(!np_editor_apply(&e, NULL), "apply a slot while paused");
    expect_error(&e, "", "slot, paused");
    sim_start(a->sim);
    np_program_editor second = {0};
    CHECK(np_editor_open(&second, a, np_editor_draft_index(&e)) && np_editor_import_text(&second, "model: 95c\n9\n") &&
          np_editor_apply(&second, NULL), "change the program behind the draft: %s", second.message);
    np_editor_close(&second);
    CHECK(!np_editor_apply(&e, NULL), "apply over a changed program");
    expect_error(&e, "Program changed", "changed on the calculator");
  }
  np_editor_close(&e);
  if (a) np_close(a);

  a = open_model(dir, "41cv");
  CHECK(a && np_editor_open(&e, a, 0), "open HP-41 editor");
  if (a && e.draft) {
    CHECK(!np_editor_import(&e, "LBL \"X\"\nNOT-A-FUNCTION 1\nEND\n") || !np_editor_apply(&e, NULL),
          "a bad HP-41 listing is refused");
    static char big[20000] = "LBL \"BIG\"\n";
    for (int i = 0; i < 3000; i++) strcat(big, "SIN\n");
    strcat(big, "END\n");
    CHECK(np_editor_open(&e, a, 0) && np_editor_import(&e, big), "a draft larger than memory: %s", e.message);
    CHECK(!np_editor_apply(&e, NULL), "apply more than HP-41 memory holds");
    expect_error(&e, "", "HP-41 memory full");
    CHECK(np_editor_open(&e, a, 0) && np_editor_new_program(&e, "NEW") && np_editor_import(&e, big),
          "a new HP-41 program larger than memory: %s", e.message);
    CHECK(!np_editor_apply(&e, NULL), "apply a new program larger than memory");
    expect_error(&e, "", "HP-41 new program, memory full");
  }
  np_editor_close(&e);
  if (a) np_close(a);
}

static void listing_notes(const char *dir) {
  np_app *app = open_model(dir, "25");
  np_program_editor editor = {0};
  if (!app || !np_editor_open(&editor, app, 0)) {
    CHECK(false, "open HP-25 for listing comments");
    if (app) np_close(app);
    return;
  }
  const char *input = "# Nonpareil program listing 1\n01: 01\n# Between & < >\n"
                      "02: 02  # Inline\n# Drop with third\n03: 03\n# Trailing\n";
  CHECK(np_editor_import_text(&editor, input) && np_editor_edit(&editor, "insert", 0, "04") &&
        np_editor_edit(&editor, "delete", 3, ""), "convert and edit comments: %s", editor.message);
  char *text = np_editor_export_file(&editor);
  CHECK(text && strstr(text, "\n# Between & < >\n03 ") && strstr(text, "  # Inline\n# Trailing\n") &&
        !strstr(text, "Drop with third"), "comments follow unchanged instructions: %s", text);
  free(text);
  CHECK(np_editor_edit(&editor, "replace", 2, "05"), "replace an annotated step");
  text = np_editor_text(&editor);
  CHECK(text && !strstr(text, "Between") && !strstr(text, "Inline") && strstr(text, "# Trailing"),
        "replacing a step drops its comments: %s", text);
  free(text);
  CHECK(np_editor_history(&editor, false), "undo the replacement");
  char snapshot[] = "/tmp/np-comment-snapshot-XXXXXX", state[] = "/tmp/np-comment-state-XXXXXX";
  int fd = mkstemp(snapshot), saved = mkstemp(state);
  if (fd >= 0) close(fd);
  if (saved >= 0) close(saved);
  CHECK(fd >= 0 && saved >= 0 && np_editor_apply(&editor, snapshot) && np_state_save(app, state),
        "apply and save listing comments: %s", editor.message);
  np_editor_close(&editor);
  np_close(app);
  app = open_model(dir, "25");
  CHECK(app && np_state_restore(app, state) && np_editor_open(&editor, app, 0), "restore listing comments");
  text = np_editor_text(&editor);
  CHECK(text && strstr(text, "# Between & < >\n03 ") && strstr(text, "# Inline\n") &&
        strstr(text, "# Trailing\n"), "saved state preserves annotated text: %s", text);
  free(text);
  if (editor.draft) {
    CHECK(np_editor_import_text(&editor, "model: 55\n# Translation note\n01  51\n"),
          "a foreign model still translates: %s", editor.message);
    text = np_editor_text(&editor);
    CHECK(text && strstr(text, "# model: 25\n# Translation note\n01 "),
          "translated instruction retains its note: %s", text);
    free(text);
  }
  np_editor_close(&editor);
  if (app) np_close(app);
  unlink(snapshot);
  unlink(state);
}

/* The count says how many steps the program has: what a cleared calculator holds
   after them does not count, but stays in the list, where it can be changed. A
   filler step between two others, and every step of a listing that brings no
   padding, does count. */
static void actual_steps(const char *dir, const char *model, const char *filler) {
  np_app *a = open_model(dir, model);
  if (!a) return;
  np_program_editor e = {0};
  bool ok = np_editor_open(&e, a, 0);
  CHECK(ok, "%s: open cleared memory: %s", model, e.message);
  if (!ok) goto done;
  int rows = e.draft->count, prefix = -1;
  printf("%s: %d cleared steps%s%s\n", model, rows, rows ? " of " : "", rows ? e.draft->row[rows - 1].codes : "");
  /* The HP-65 starts with the five functions of its A to E keys, then NOP. */
  int first = rows;
  while (filler && first && !strcmp(e.draft->row[first - 1].codes, filler)) first--;
  char want[80];
  snprintf(want, sizeof want, filler ? "%d steps, then " : "%d steps.", first);
  if (filler) {
    CHECK(rows - first > 3, "%s: a cleared step is %s, not %s", model, rows ? e.draft->row[rows - 1].codes : "absent",
          filler);
    CHECK(!strncmp(e.message, want, strlen(want)), "%s: cleared memory: %s", model, e.message);
    CHECK(!strcmp(model, "65") ? first > 0 && first < 40 : !first, "%s: %d steps in cleared memory", model, first);
  } else
    CHECK(!rows, "%s: %d steps in cleared memory", model, rows);
  const np_editor_row *step = NULL;
  for (int i = 0; i < e.choices.count && !step; i++)
    if (!strstr(e.choices.row[i].mnemonic, "GTO") && !strstr(e.choices.row[i].mnemonic, "GSB") &&
        (!filler || strcmp(e.choices.row[i].codes, filler)))
      step = &e.choices.row[i];
  char codes[64] = "";
  if (step) snprintf(codes, sizeof codes, "%s", step->codes);
  if (!strcmp(model, "65")) {
    CHECK(!np_editor_edit(&e, "insert", 0, "03") && strstr(e.message, "NOP") && !np_editor_has_edits(&e),
          "HP-65: explain how to make room for a step: %s", e.message);
  }
  if (rows > 2)
    ok = np_editor_edit(&e, "replace", first, codes) && np_editor_edit(&e, "replace", first + 2, codes);
  else
    for (int i = 0; ok && i < 3; i++) ok = np_editor_edit(&e, "insert", i, codes);
  snprintf(want, sizeof want, " %d steps", first + 3);
  CHECK(ok && strstr(e.message, want), "%s: draft of three steps: %s", model, e.message);
  char *listing = ok ? np_editor_export_file(&e) : NULL;
  ok = ok && np_editor_apply(&e, "progmem-count.state");
  CHECK(ok && sscanf(e.message, "%d step", &prefix) == 1 && prefix == first + 3, "%s: three steps: %s", model, e.message);
  if (rows > 2 && ok)
    CHECK(e.draft->count == rows, "%s: the list has %d rows, not %d", model, e.draft->count, rows);
  if (filler && ok && strcmp(model, "65")) {
    /* A short listing has no padding of its own: its last step is a step. */
    char text[160], shown[80];
    snprintf(shown, sizeof shown, "%s", filler);
    snprintf(text, sizeof text, "model: %s\n01  %s\n02  %s\n", model, codes, shown);
    CHECK(np_editor_import(&e, text) && strstr(e.message, " 2 steps"), "%s: a listing that ends in %s: %s", model,
          filler, e.message);
  }
  if (filler && ok) {
    /* The export brings its padding back, and it still is padding. */
    ok = np_editor_open(&e, a, 0) && np_editor_import(&e, listing);
    prefix = first + 3;
    CHECK(ok && np_editor_steps(&e) == prefix, "%s: exported and imported: %d steps, not %d", model,
          np_editor_steps(&e), prefix);
  }
  free(listing);
done:
  np_editor_close(&e);
  np_close(a);
}

int main(int argc, char **argv) {
  if (argc < 2) {
    fprintf(stderr, "usage: %s CALCULATORS [PACS]\n", argv[0]);
    return 2;
  }
  if (argc == 3 && !strcmp(argv[2], "--panamatik")) {
    panamatik_read(argv[1]);
    return failures != 0;
  }
  panamatik_read(argv[1]);
  hp41_export_names();
  apply_errors(argv[1]);
  error_list(argv[1]);
  listing_notes(argv[1]);
  listing_replacement(argv[1]);
  const char *editors[] = {"25",  "25c", "29c", "19c", "33e", "33c",     "34c",  "38e",
                           "38c", "10c", "11c", "12c", "15c", "15c-192", "16c",  "16c-extended",
                           "55",  "67",  "97",  "65",  "41c", "41cv",    "41cx", "95c"};
  for (size_t i = 0; i < sizeof editors / sizeof *editors; i++)
    editor_history(argv[1], editors[i]);
  static const struct { const char *model, *filler; } cleared[] = {
    {"25", "13 00"}, {"25c", "13 00"}, {"29c", "74"}, {"19c", "64"}, {"33e", "13 00"}, {"33c", "13 00"},
    {"38e", "25 7 00"}, {"38c", "25 7 00"}, {"10c", "22 00"}, {"12c", "43 33 00"}, {"55", "-00"}, {"65", "35 01"},
    {"67", "84"}, {"97", "51"}, {"34c", NULL}, {"11c", NULL}, {"15c", NULL}, {"15c-192", NULL}, {"16c", NULL},
    {"16c-extended", NULL}, {"95c", NULL}};
  for (size_t i = 0; i < sizeof cleared / sizeof *cleared; i++)
    actual_steps(argv[1], cleared[i].model, cleared[i].filler);
  caps(argv[1]);
  if (argc > 2) {
    mnemonics(argv[2]);
    hp41_list_bytes(argv[1], argv[2]);
  }
  renumber(argv[1]);
  user_steps(argv[1]);
  static const char *models[] = {"25", "25c", "15c", "11c", "12c", "16c",
                                 "29c", "33e", "34c", "38e", "10c", "55",
                                 "67", "97"};
  for (unsigned i = 0; i < sizeof models / sizeof models[0]; i++)
    read_edit(argv[1], models[i]);
  printf(failures ? "FAILED (%d)\n" : "OK (%d failures)\n", failures);
  return failures != 0;
}
