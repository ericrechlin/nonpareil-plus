/* SPDX-License-Identifier: GPL-2.0-or-later */
/* Every command of every model, written in each file format and read back. */
#include "hp41_listing.h"
#include "hp65_card.h"
#include "program_formats.h"
#include "program_loader.h"
#include "program_library.h"
#include "program_mnemonic_catalog.h"

#include <ctype.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <strings.h>

static const char *const models[] = {
  "10c", "11c", "12c", "15c", "15c-192", "16c", "16c-extended", "19c", "25", "25c", "29c",
  "33c", "33e", "34c", "38c", "38e", "55", "65", "67", "95c", "97",
};

static int failures, refused;
static bool verbose, print_steps;

static void joined(const np_prog_step *step, char *out, size_t size) {
  size_t used = 0;
  out[0] = 0;
  for (int i = 0; i < step->count && used < size; i++) {
    const char *code = step->code[i];
    while (*code == '0' && code[1] >= '0' && code[1] <= '9') code++;
    used += (size_t)snprintf(out + used, size - used, "%s%s", i ? " " : "", code);
  }
  if (step->user && used < size) snprintf(out + used, size - used, " u");
}

static bool command(const char *model, size_t index, np_progmem_step *step) {
  if (strcmp(model, "65")) return np_progmem_mnemonic_catalog_step(model, index, step);
  const char *code = np_hp65_card_keycode((unsigned)index);
  if (!code) return false;
  *step = (np_progmem_step){0};
  step->count = sscanf(code, "%3s %3s %3s", step->code[0], step->code[1], step->code[2]);
  const char *codes[] = {step->code[0], step->code[1]};
  if (!index) {
    strcpy(step->mnemonic, "NOP");
    return true;
  }
  return np_progmem_mnemonic(model, codes, step->count, step->mnemonic, sizeof step->mnemonic);
}

/* The HP-41 programs as HP41UC text: the same bytes must come back. */
static void library_41(const np_program_library *lib) {
  static uint8_t code[8192], back[8192];
  static char listing[1 << 18];
  static np_editor_row rows[8192];
  int programs = 0, same = 0;
  for (size_t i = 0; i < np_program_library_count(lib); i++) {
    const np_program_entry *entry = np_program_library_entry(lib, i);
    char path[4096], error[512] = "";
    if (strncmp(entry->model, "41", 2) || !np_program_library_path(lib, i, path, sizeof path)) continue;
    FILE *file = fopen(path, "rb");
    size_t length = file ? fread(listing, 1, sizeof listing - 1, file) : 0;
    if (file) fclose(file);
    listing[length] = 0;
    size_t bytes = np_hp41_assemble(listing, code, sizeof code, error, sizeof error);
    char *steps = bytes ? np_hp41_disassemble(code, bytes) : NULL;
    if (!steps) {
      printf("FAIL %s: %s\n", entry->title, error);
      failures++;
      continue;
    }
    int count = 0;
    for (char *line = strtok(steps, "\n"); line; line = strtok(NULL, "\n")) {
      char *name = line;
      while (isdigit((unsigned char)*name)) name++;
      if (name > line && *name == ' ') name += strspn(name, " ");
      else name = line;
      if (*name == '#' || !strncmp(name, "model:", 6)) continue;
      /* The editor names a plug-in function by its module and function numbers. */
      static uint8_t one[1024];
      static char names[8192][64];
      if (np_hp41_encode_row(name, one) == 2 && one[0] >= 0xa0 && one[0] <= 0xa7) {
        snprintf(names[count], sizeof names[0], "XROM %02u,%02u", ((one[0] & 7) << 2) | (one[1] >> 6),
                 one[1] & 63);
        name = names[count];
      }
      rows[count++] = (np_editor_row){"", name};
    }
    programs++;
    char *text = np_format_listing("hp41uc", "41cv", rows, count, "", error, sizeof error);
    size_t again = text ? np_hp41_assemble_editor(text, back, sizeof back, error, sizeof error) : 0;
    if (again == bytes && !memcmp(code, back, bytes)) same++;
    else {
      printf("FAIL %s as hp41uc: %s\n", entry->title, error);
      failures++;
    }
    free(text);
    free(steps);
  }
  printf("41           hp41uc     %3d programs: %3d read back\n", programs, same);
}

/* Every Program Library program of each model, in each format of that model. A
   program is its key codes, so the same codes are the same program memory. */
static void library(const char *manifest) {
  np_program_library *lib = np_program_library_open(manifest);
  np_program *program = malloc(sizeof *program), *back = malloc(sizeof *back);
  if (!lib || !program || !back) {
    printf("FAIL cannot open %s\n", manifest);
    failures++;
    return;
  }
  size_t count = np_program_library_count(lib);
  for (size_t m = 0; m < sizeof models / sizeof *models; m++) {
    const char *model = models[m];
    size_t commands = !strcmp(model, "65") ? NP_HP65_CODE_COUNT
                                           : np_progmem_mnemonic_catalog_count(model);
    np_progmem_step *known = calloc(commands ? commands : 1, sizeof *known);
    size_t names = 0;
    for (size_t i = 0; known && i < commands; i++)
      if (command(model, i, &known[names])) names++;
    np_program_format format[NP_PROGRAM_FORMATS];
    int formats = np_program_formats(model, format);
    int written[NP_PROGRAM_FORMATS] = {0}, held[NP_PROGRAM_FORMATS] = {0}, programs = 0, steps = 0;
    for (size_t i = 0; known && i < count; i++) {
      const np_program_entry *entry = np_program_library_entry(lib, i);
      char path[4096], error[512] = "";
      if (strcmp(entry->model, model) || !np_program_library_path(lib, i, path, sizeof path) ||
          !np_program_parse_file(path, program, error, sizeof error) || !program->count)
        continue;
      np_editor_row *rows = calloc((size_t)program->count, sizeof *rows);
      char (*codes)[32] = calloc((size_t)program->count, sizeof *codes);
      bool all = rows && codes, own = !commands;
      for (int k = 0; own && all && k < program->count; k++) {
        joined(&program->step[k], codes[k], sizeof codes[k]);
        rows[k] = (np_editor_row){codes[k], program->step[k].mnemonic};
      }
      for (int k = 0; !own && all && k < program->count; k++) {
        /* The editor names each step from the model's commands. */
        char wanted[32], found[32];
        joined(&program->step[k], wanted, sizeof wanted);
        np_progmem_step *name = NULL;
        for (size_t n = 0; !name && n < names; n++) {
          np_prog_step given = {.count = known[n].count, .user = known[n].user};
          for (int j = 0; j < known[n].count; j++) memcpy(given.code[j], known[n].code[j], sizeof given.code[j]);
          joined(&given, found, sizeof found);
          if (!strcasecmp(found, wanted)) name = &known[n];
        }
        if (!name) {
          printf("FAIL HP-%s %s: step %d [%s] has no command\n", model, entry->title, k + 1, wanted);
          failures++;
          all = false;
          break;
        }
        size_t used = 0;
        for (int j = 0; j < name->count; j++)
          used += (size_t)snprintf(codes[k] + used, sizeof codes[k] - used, "%s%s", j ? " " : "", name->code[j]);
        if (name->user) snprintf(codes[k] + used, sizeof codes[k] - used, " u");
        rows[k] = (np_editor_row){codes[k], name->mnemonic};
      }
      programs += all;
      steps += all ? program->count : 0;
      for (int f = 1; all && f < formats; f++) {
        char *text = np_format_listing(format[f].id, model, rows, program->count, entry->title, error,
                                       sizeof error);
        if (!text) {
          held[f]++;
          if (verbose) printf("  HP-%s %s: %s\n", model, entry->title, error);
          continue;
        }
        bool same = np_program_read_listing(text, model, false, back, error, sizeof error) &&
                    back->count == program->count && !back->warning[0];
        for (int k = 0; same && k < program->count; k++) {
          char a[32], b[32];
          joined(&program->step[k], a, sizeof a);
          joined(&back->step[k], b, sizeof b);
          same = !strcasecmp(a, b);
        }
        if (same) written[f]++;
        else {
          printf("FAIL HP-%s %s as %s: %s%s\n", model, entry->title, format[f].id, error,
                 back->warning);
          failures++;
        }
        free(text);
      }
      free(rows);
      free(codes);
    }
    for (int f = 1; f < formats; f++)
      printf("%-12s %-10s %3d programs (%d steps): %3d read back, %d the format cannot hold\n", model,
             format[f].id, programs, steps, written[f], held[f]);
    free(known);
  }
  library_41(lib);
  free(program);
  free(back);
  np_program_library_close(lib);
}

/* Other programs' own spellings that a round trip through our writers never produces. */
static void foreign(const char *what, const char *model, const char *text, const char *expect) {
  np_program *p = malloc(sizeof *p);
  char error[256] = "", read[512] = "";
  size_t used = 0;
  bool ok = p && np_program_read_listing(text, model, false, p, error, sizeof error);
  for (int i = 0; ok && i < p->count && used < sizeof read - 32; i++) {
    char code[64];
    joined(&p->step[i], code, sizeof code);
    used += (size_t)snprintf(read + used, sizeof read - used, "%s;", code);
  }
  if (!ok || strcmp(read, expect)) {
    printf("%s: read \"%s\", expected \"%s\" %s\n", what, read, expect, error);
    failures++;
  }
  free(p);
}

static void foreign_files(void) {
  foreign("simulator decimal comma and USER step", "15c",
          "# HP-15C Simulator program\n   000 {             } \n   001 {    42 21 ,1 } f LBL ,1\n"
          "   002 {       44 ,4 } STO ,4\n   003 {    44 11  u } STO A\n",
          "42 21 .1;44 .4;44 11 u;");
  foreign("16C hexadecimal keys written as key codes 11 to 16", "16c",
          "#! 16C under NutEm/PC\r\n001-43,22 11  g LBL A\r\n002-       8  8\r\n003-   42 12  f SR\r\n"
          "004-   44 16  STO F\r\n",
          "43 22 A;8;42 b;44 F;");
  foreign("file saved by the Panamatik emulator", "25",
          "HP25\n\nPROGRAM 1\nNAME Test\n\n01  31       f\n02  34       CLX\n\n"
          "DEG\nFIX 2\nEND\n\nPROGRAM 2\nNAME Other\n\n01  74       R/S\nEND\n",
          "31;34;");
  foreign("spellings from the Panamatik collections", "34c",
          "HP34\n\nPROGRAM 1\nNAME Test\n\n001  :\n002  x\n003  STO x 2\n004  ROLL UP\nEND\n",
          "71;61;23 61 2;14 22;");
  foreign("RLM step numbered like a digit key", "12c",
          "{\"ID\":\"12C\",\"TYPE\":\"MEMORY\",\"LOGIC\":\"RPN\",\"PRG\":"
          "{\"001\":\"1\",\"002\":\"2\",\"003\":\"3\",\"004\":\"43|33|001\"}}",
          "1;2;3;43 33 1;");
}

/* The example NutEm/PC's documentation gives comes back line for line. */
static void nutem_example(void) {
  static const char *const lines[] = {
      "01-       2  2",    "02-   44  0  STO 0", "03-   43 21  SQRT",     "04-44 10  0  STO / 0",
      "05-       2  2",    "06-44 20  0  STO * 0", "07-   43 34  X<=Y?", "08-43,33 11  GTO 11",
      "09-      40  +",    "10-43,33 03  GTO 03", "11-   45  0  RCL 0"};
  enum { N = sizeof lines / sizeof *lines };
  char text[1024] = "#! 12C under NutEm/PC\n* Pi by Vieta\n|...+....1....+....2....|\n";
  for (int i = 0; i < N; i++) {
    strcat(text, lines[i]);
    strcat(text, "\n");
  }
  np_program *p = malloc(sizeof *p);
  np_editor_row row[N];
  char codes[N][32], name[N][64], error[256] = "";
  bool ok = p && np_program_read_listing(text, "12c", false, p, error, sizeof error) && p->count == N;
  for (int i = 0; ok && i < N; i++) {
    joined(&p->step[i], codes[i], sizeof codes[i]);
    snprintf(name[i], sizeof name[i], "%s", lines[i] + 13);
    row[i] = (np_editor_row){codes[i], name[i]};
  }
  char *out = ok ? np_format_listing("nutem", "12c", row, N, "", error, sizeof error) : NULL;
  for (int i = 0; ok && i < N; i++) {
    /* The key codes, which are all NutEm/PC reads, and the step number. */
    char want[16];
    snprintf(want, sizeof want, "%.11s", lines[i]);
    ok = out && strstr(out, want);
  }
  if (!ok) {
    printf("NutEm/PC example differs: %s\n%s", error, out ? out : "");
    failures++;
  }
  free(out);
  free(p);
}

static int lines_in(const char *text) {
  int count = 0;
  for (; *text; text++) count += *text == '\n' || *text == '\r';
  return count;
}

/* A title is free text. It must stay one line of valid UTF-8 and must not change the program. */
static void titles(void) {
  char split[128];
  /* What a 127-byte copy of accented letters leaves: the last one cut in half. */
  memset(split, 0, sizeof split);
  for (int i = 0; i + 1 < 127; i += 2) memcpy(split + i, "\xc3\xa9", 2);
  split[126] = '\xc3';
  const char *title[] = {
      "Two\r\nlines",
      "Trick\n002- 43 32\n   002 {       43 32 }\nPROGRAM 2\nEND",
      "Separators\xc2\x85next\xe2\x80\xa8line\xe2\x80\xa9here\ftab\there",
      "A \"quoted\" 'name' {42 21 11} #T: * ;",
      "model: 97",
      "\xc3\x9c" "berschlag \xcf\x80 \xe2\x88\x91 \xe6\x97\xa5\xe6\x9c\xac",
      split,
  };
  static const struct { const char *format, *model, *codes[2], *name[2], *expect; } file[] = {
      {"nutem", "15c", {"42 21 11", "43 32"}, {"f LBL A", "g RTN"}, "42 21 11;43 32;"},
      {"manz", "15c", {"42 21 11", "43 32"}, {"f LBL A", "g RTN"}, "42 21 11;43 32;"},
      {"panamatik", "25", {"34", "74"}, {"CLX", "R/S"}, "34;74;"},
  };
  np_program *p = malloc(sizeof *p);
  if (!p) return;
  for (size_t f = 0; f < sizeof file / sizeof *file; f++) {
    np_editor_row row[2] = {{(char *)file[f].codes[0], (char *)file[f].name[0]},
                            {(char *)file[f].codes[1], (char *)file[f].name[1]}};
    char error[256] = "";
    char *plain = np_format_listing(file[f].format, file[f].model, row, 2, "T", error, sizeof error);
    for (size_t t = 0; plain && t < sizeof title / sizeof *title; t++) {
      char *out = np_format_listing(file[f].format, file[f].model, row, 2, title[t], error,
                                    sizeof error);
      char *decoded = out ? np_listing_decode(out, strlen(out), error, sizeof error) : NULL;
      char read[128] = "";
      size_t used = 0;
      bool ok = decoded && lines_in(out) == lines_in(plain) &&
                np_program_read_listing(decoded, file[f].model, false, p, error, sizeof error) &&
                !p->warning[0];
      for (int i = 0; ok && i < p->count && used < sizeof read - 32; i++) {
        char code[64];
        joined(&p->step[i], code, sizeof code);
        used += (size_t)snprintf(read + used, sizeof read - used, "%s;", code);
      }
      /* Nothing printable is lost from a title that was already fine. */
      if (ok && t >= 3 && t <= 5) ok = strstr(out, title[t]) != NULL;
      if (!ok || strcmp(read, file[f].expect)) {
        printf("title %zu breaks the %s file: read \"%s\" %s\n", t, file[f].format, read, error);
        failures++;
      }
      free(decoded);
      free(out);
    }
    if (!plain) failures++;
    free(plain);
  }
  free(p);
}


/* A 16C program file from JRPN: it loads, and written out again every step line is the same bytes. */
static int jrpn_towers(const char *path) {
  static char text[1 << 16];
  FILE *file = fopen(path, "rb");
  size_t length = file ? fread(text, 1, sizeof text - 1, file) : 0;
  if (file) fclose(file);
  text[length] = 0;
  np_program *p = malloc(sizeof *p);
  static np_editor_row row[512];
  static char codes[512][32], name[512][64];
  char error[512] = "";
  int bad = 0;
  if (!length || !p || !np_program_read_listing(text, "16c", false, p, error, sizeof error) ||
      strcmp(p->model, "16c") || p->count != 91) {
    printf("FAIL JRPN file does not load as 91 steps of the 16C: %s\n", error);
    return 1;
  }
  /* The step texts of the file, line by line, are the words the writer must give back. */
  const char *line = strstr(text, "   001 {");
  for (int i = 0; i < p->count; i++) {
    const char *word = line ? strchr(line, '}') : NULL;
    if (!word) { bad++; break; }
    word += 2;
    snprintf(name[i], sizeof name[i], "%.*s", (int)strcspn(word, "\r\n"), word);
    joined(&p->step[i], codes[i], sizeof codes[i]);
    row[i] = (np_editor_row){codes[i], name[i]};
    line = strchr(line, '\n');
    line = line ? line + 1 : NULL;
  }
  char *out = !bad ? np_format_listing("manz", "16c", row, p->count, "", error, sizeof error) : NULL;
  if (!out) {
    printf("FAIL JRPN file cannot be written again: %s\n", error);
    return 1;
  }
  const char *a = strstr(text, "   000 {"), *b = strstr(out, "   000 {");
  const char *end_a = strstr(text, "\r\n# End."), *end_b = strstr(out, "\r\n# End.");
  if (!a || !b || !end_a || !end_b || end_a - a != end_b - b || memcmp(a, b, (size_t)(end_a - a))) {
    printf("FAIL JRPN steps are not the same after writing them again\n");
    bad++;
    if (a && b) {
      int n = 1;
      while (*a && *a == *b) { if (*a == '\n') n++; a++; b++; }
      printf("  first difference on line %d: [%.40s] against [%.40s]\n", n, a, b);
    }
  }
  /* And the written file reads back as the same steps. */
  np_program *q = malloc(sizeof *q);
  if (!q || !np_program_read_listing(out, "16c", false, q, error, sizeof error) || q->count != p->count) {
    printf("FAIL the written JRPN file does not load: %s\n", error);
    bad++;
  } else {
    for (int i = 0; i < p->count; i++) {
      char x[32], y[32];
      joined(&p->step[i], x, sizeof x);
      joined(&q->step[i], y, sizeof y);
      if (strcmp(x, y)) { printf("FAIL step %d: %s then %s\n", i + 1, x, y); bad++; }
    }
  }
  /* Without the model chosen first, its header still says it is a 16C. */
  if (!np_program_read_listing(text, NULL, false, q, error, sizeof error) || strcmp(q->model, "16c")) {
    printf("FAIL the header does not name the 16C: %s\n", error);
    bad++;
  }
  if (!bad) printf("JRPN 16C file: 91 steps load and are written back line for line\n");
  free(out); free(p); free(q);
  return bad;
}

/* Every model listed here keeps its program as key codes, so each has the Torsten Manz format,
   with the model in its extension; only the 15C's and 16C's names list programs. */
static void torsten_manz_formats(void) {
  for (size_t m = 0; m < sizeof models / sizeof *models; m++) {
    np_program_format format[NP_PROGRAM_FORMATS];
    int formats = np_program_formats(models[m], format), found = 0;
    char extension[8];
    snprintf(extension, sizeof extension, "%.*s", (int)strcspn(models[m], "-"), models[m]);
    const char *label = !strcmp(extension, "15c") ? "Torsten Manz format (HP-15C Simulator, JRPN, VoyagerCalc)"
                      : !strcmp(extension, "16c") ? "Torsten Manz format (JRPN, VoyagerCalc)"
                      : "Torsten Manz format";
    for (int f = 0; f < formats; f++)
      if (!strcmp(format[f].id, "manz")) {
        found++;
        if (strcmp(format[f].label, label) || strcmp(format[f].extension, extension)) {
          printf("FAIL HP-%s Torsten Manz format: %s .%s\n", models[m], format[f].label,
                 format[f].extension);
          failures++;
        }
      }
    if (found != 1) {
      printf("FAIL HP-%s offers the Torsten Manz format %d times\n", models[m], found);
      failures++;
      continue;
    }
    /* A written file names its model, whichever calculator reads it, and every line that is
       not a step is blank or a # comment, which JRPN skips. */
    np_progmem_step step = {0};
    size_t i = 1;
    while (i < 100 && !command(models[m], i, &step)) i++;
    if (i == 100) continue;
    char codes[32] = "", error[256] = "";
    for (int j = 0; j < step.count; j++)
      snprintf(codes + strlen(codes), sizeof codes - strlen(codes), "%s%s", j ? " " : "", step.code[j]);
    np_editor_row row = {codes, step.mnemonic};
    char *text = np_format_listing("manz", models[m], &row, 1, "Test", error, sizeof error);
    np_program *back = malloc(sizeof *back);
    bool named = text && back && np_program_read_listing(text, NULL, false, back, error, sizeof error) &&
                 !strcmp(back->model, extension);
    for (const char *line = text; line && *line;) {
      const char *p = line + strspn(line, " \r");
      if (*p != '\n' && *p != '#' && !(*p >= '0' && *p <= '9' && strchr(p, '{'))) named = false;
      line = strchr(line, '\n');
      if (line) line++;
    }
    if (!named) {
      printf("FAIL HP-%s Torsten Manz file does not name its model: %s\n", models[m], error);
      failures++;
    }
    free(text);
    free(back);
  }
  np_program_format format[NP_PROGRAM_FORMATS];
  static const char *const without[] = {"41cv", "75c", "35"};
  for (size_t i = 0; i < sizeof without / sizeof *without; i++)
    for (int f = 0, n = np_program_formats(without[i], format); f < n; f++)
      if (!strcmp(format[f].id, "manz")) {
        printf("FAIL HP-%s offers the Torsten Manz format\n", without[i]);
        failures++;
      }
}

/* Symbols as word processors and PDFs spell them: each names its key, alone on a line. */
static void pasted_symbols(void) {
  static const struct { const char *name, *code; } keys[] = {
    {"R↓", "33"}, {"R⬇", "33"}, {"R⇩", "33"}, {"R▼", "33"}, {"g R⬆", "43 33"}, {"R⬇\xef\xb8\x8f", "33"},
    {"x↔y", "34"}, {"x⇄y", "34"}, {"x⇆y", "34"}, {"x≷y", "34"}, {"x⇌y", "34"}, {"x⟷y", "34"},
    {"f →R", "42 1"}, {"f ➡R", "42 1"}, {"g →H", "43 2"}, {"g ⇒H", "43 2"}, {"g →P", "43 1"},
    {"−", "30"}, {"–", "30"}, {"×", "20"}, {"✕", "20"}, {"÷", "10"}, {"∕", "10"},
    {"√x", "11"}, {"√x̅", "11"}, {"√x̄", "11"}, {"g x̄", "43 0"}, {"g x̅", "43 0"}, {"g x‾", "43 0"},
    {"g TEST x≠0", "43 30 0"}, {"g TEST x<0", "43 30 2"}, {"g TEST x=y", "43 30 5"},
    {"g TEST x>y", "43 30 7"}, {"g TEST x<y?", "43 30 8"}, {"g TEST x≥y", "43 30 9"},
    {"g TEST 8", "43 30 8"}, {"RCL − 1", "45 30 1"},
  };
  static np_program program;
  for (size_t i = 0; i < sizeof keys / sizeof *keys; i++) {
    char text[128], error[256] = "", code[64] = "";
    snprintf(text, sizeof text, "001 %s\n", keys[i].name);
    if (np_program_read_listing(text, "15c", false, &program, error, sizeof error) && program.count == 1)
      joined(&program.step[0], code, sizeof code);
    if (strcmp(code, keys[i].code) || program.warning[0]) {
      printf("FAIL pasted %s: %s, not %s %s%s\n", keys[i].name, code, keys[i].code, error, program.warning);
      failures++;
    }
  }
}

/* A listing pasted whole, column headings and all: every line is understood. */
static int pasted_listings(int count, char **path) {
  static np_program program;
  static char text[1 << 16];
  pasted_symbols();
  for (int i = 0; i < count; i++) {
    FILE *file = fopen(path[i], "rb");
    size_t length = file ? fread(text, 1, sizeof text - 1, file) : 0;
    if (file) fclose(file);
    text[length] = 0;
    int numbered = 0;
    for (const char *p = text; p; p = strchr(p, '\n'), p = p ? p + 1 : NULL)
      numbered += isdigit((unsigned char)*p) != 0;
    char error[256] = "";
    bool ok = numbered && np_program_read_listing(text, "15c", false, &program, error, sizeof error) &&
              (int)program.count == numbered && !program.warning[0];
    printf("%s %s: %d of %d lines %s%s\n", ok ? "PASS" : "FAIL", path[i], (int)program.count, numbered,
           error, program.warning);
    failures += !ok;
  }
  return failures != 0;
}

int main(int argc, char **argv) {
  verbose = argc > 1 && !strcmp(argv[1], "-v");
  /* For checking the files with the programs that read them. */
  print_steps = argc > 1 && !strcmp(argv[1], "--steps");
  if (argc > 2 && !strcmp(argv[1], "--jrpn")) return jrpn_towers(argv[2]) != 0;
  if (argc > 2 && !strcmp(argv[1], "--pasted")) return pasted_listings(argc - 2, argv + 2);
  if (argc > 1 && argv[1][0] != '-') {
    library(argv[1]);
    printf("%d differences\n", failures);
    return failures != 0;
  }
  np_program *program = malloc(sizeof *program);
  if (!program) return 1;
  foreign_files();
  nutem_example();
  titles();
  torsten_manz_formats();
  for (size_t m = 0; m < sizeof models / sizeof *models; m++) {
    const char *model = models[m];
    size_t commands = !strcmp(model, "65") ? NP_HP65_CODE_COUNT
                                           : np_progmem_mnemonic_catalog_count(model);
    np_program_format format[NP_PROGRAM_FORMATS];
    int formats = np_program_formats(model, format);
    if (!commands && strcmp(model, "95c")) {   /* the HP-95C's commands are read by the importer only */
      printf("FAIL HP-%s has no command catalog\n", model);
      failures++;
    }
    for (int f = 1; f < formats; f++) {
      int tried = 0, same = 0, no = 0, shown = 0;
      for (size_t i = 0; i < commands; i++) {
        np_progmem_step step;
        if (!command(model, i, &step)) continue;
        np_prog_step given = {.count = step.count, .user = step.user};
        char codes[32] = "", expected[32], actual[32] = "", error[512] = "";
        for (int j = 0; j < step.count; j++) {
          memcpy(given.code[j], step.code[j], sizeof given.code[j]);
          if (j) strcat(codes, " ");
          strcat(codes, step.code[j]);
        }
        if (step.user) strcat(codes, " u");
        joined(&given, expected, sizeof expected);
        np_editor_row row = {codes, step.mnemonic};
        tried++;
        char *text = np_format_listing(format[f].id, model, &row, 1, "Test", error, sizeof error);
        if (!text) {
          no++;
          if (verbose) printf("  refused: %s %s %s: %s\n", model, format[f].id, codes, error);
          continue;
        }
        if (print_steps) {
          const char *line = !strcmp(format[f].id, "panamatik") ? strstr(text, "\n\n0") : NULL;
          if (line) printf("STEP\t%s\t%s\t%.*s\n", model, codes, (int)strcspn(line + 2, "\n"), line + 2);
        }
        bool ok = np_program_read_listing(text, model, true, program, error, sizeof error) &&
                  program->count == 1 && !program->warning[0];
        if (!ok && program->warning[0]) snprintf(error, sizeof error, "%s", program->warning);
        if (ok) joined(&program->step[0], actual, sizeof actual);
        if (ok && !strcmp(actual, expected)) same++;
        else if (verbose || shown++ < 3)
          printf("  differs: %s %s [%s] %s -> [%s] %s\n%s", model, format[f].id, expected,
                 step.mnemonic, actual, error, verbose ? "" : "");
        free(text);
      }
      printf("%-12s %-10s %3d commands, %3d the same, %3d refused\n", model, format[f].id, tried,
             same, no);
      failures += tried - same - no;
      refused += no;
    }
  }
  free(program);
  printf("%d differences, %d refused\n", failures, refused);
  return failures != 0;
}
