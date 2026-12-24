/* SPDX-License-Identifier: GPL-2.0-or-later */
/* A bad HP-41 RAW file or program listing must end in a message within a
   second or two and leave calculator memory as it was. The repro cases come
   first, then a seeded fuzz of RAW bytes, HP-41 text and the import formats. */
#include "app.h"
#include "hp41_card.h"
#include "hp41_program.h"
#include "program_editor.h"
#include "program_loader.h"
#include <signal.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>
#include <unistd.h>

static const char *stage = "start";
static char current[160];
static const uint8_t *input_bytes;
static size_t input_length;
static void too_slow(int sig) {
  (void)sig;
  if (input_bytes) {
    FILE *f = fopen("rawfuzz-hang.bin", "wb");
    if (f) {
      fwrite(input_bytes, 1, input_length, f);
      fclose(f);
    }
  }
  dprintf(2, "HANG (over the time limit) in %s: %s\n", stage, current);
  _exit(3);
}
static double now(void) {
  struct timespec t;
  clock_gettime(CLOCK_MONOTONIC, &t);
  return (double)t.tv_sec + (double)t.tv_nsec / 1e9;
}
static int failures;
static bool verbose, no_exhaustive, exhaustive_only, cards_only;
static int shard = -1, shards = 1, case_no;
static double slowest;
static char slowest_label[160];
static int opened, accepted, refused, parsed_ok, parsed_bad;
static void bad(const char *what) {
  fprintf(stderr, "FAIL %s: %s\n", what, current);
  failures++;
}

/* All of RAM and the program list: what "memory unchanged" compares. */
static char *snapshot(np_app *a) {
  char *text = malloc(131072);
  if (text) np_memory_debug(a, text, 131072);
  return text;
}

static np_app *calculator(const char *kml) {
  np_app *a = np_open(kml);
  if (!a) return NULL;
  sim_advance(a->sim, 300000);
  return a;
}

/* One RAW file through every path that reads one: the report the menus use,
   the file loader, and then listing whatever got in. */
static void raw_case(np_app **app, const char *kml, const uint8_t *code, size_t length,
                     const char *label) {
  if (shard >= 0 && case_no++ % shards != shard) return;
  snprintf(current, sizeof current, "%s (%zu bytes)", label, length);
  double case_start = now();
  input_bytes = code;
  input_length = length;
  np_app *a = *app;
  char *before = snapshot(a);
  char message[512] = "";
  stage = "raw import";
  alarm(8);
  double start = now();
  bool ok = np_hp41_import_raw_report(a, code, length, message, sizeof message);
  if (now() - start > 2) bad("raw import took over two seconds");
  if (!*message) bad("raw import gave no message");
  if (!ok) {
    char *after = snapshot(a);
    if (before && after && strcmp(before, after)) bad("a refused file changed program memory");
    free(after);
  } else {
    /* Whatever was accepted must list and export without trouble. */
    stage = "list the imported programs";
    size_t count = np_hp41_programs(a, NULL, 0);
    np_program_editor editor;
    memset(&editor, 0, sizeof editor);
    for (size_t i = 0; i < count && i < 40; i++) {
      if (np_editor_open(&editor, a, (int)i)) {
        char *text = np_editor_export_file(&editor);
        free(text);
        char *uc = np_editor_export_as(&editor, "hp41uc");
        free(uc);
      }
    }
    np_editor_close(&editor);
    stage = "export a program as RAW";
    uint8_t out[8192];
    for (size_t i = 0; i < count && i < 40; i++) np_hp41_program_bytes(a, i, out, sizeof out);
  }
  /* The same bytes as a file, through the loaders Android, Windows and the card readers use. */
  stage = "raw file import";
  {
    char path[64];
    snprintf(path, sizeof path, "rawfuzz-%d.raw", (int)getpid());
    FILE *f = fopen(path, "wb");
    if (f) {
      fwrite(code, 1, length, f);
      fclose(f);
      char *again = snapshot(a);
      bool file_ok = np_hp41_import_raw(a, path);
      char note[512] = "";
      bool file_report = np_hp41_import_raw_file_report(a, path, note, sizeof note);
      if (verbose) printf("  %s: report %s \"%s\", file %s, file report %s \"%s\"\n", current,
                          ok ? "accepted" : "refused", message, file_ok ? "accepted" : "refused",
                          file_report ? "accepted" : "refused", note);
      (void)again;
      free(again);
      remove(path);
    }
  }
  alarm(0);
  free(before);
  if (now() - case_start > slowest) {
    slowest = now() - case_start;
    snprintf(slowest_label, sizeof slowest_label, "%s", current);
  }
  /* A calculator that has taken many programs gets replaced now and then. */
  if (ok) {
    np_close(a);
    *app = calculator(kml);
  }
}

/* ---- text paths --------------------------------------------------------- */

/* Text through Program Memory (open, import, convert) and the listing readers. */
static void text_case(np_app *a, const char *model, const char *text, const char *label) {
  snprintf(current, sizeof current, "%s (%zu bytes of text)", label, strlen(text));
  input_bytes = (const uint8_t *)text;
  input_length = strlen(text);
  alarm(8);
  stage = "listing reader";
  np_program *p = malloc(sizeof *p);
  char error[512] = "";
  if (p) {
    if (np_program_read_listing(text, model, false, p, error, sizeof error)) parsed_ok++; else parsed_bad++;
    np_program_read_listing(text, model, true, p, error, sizeof error);
  }
  free(p);
  if (a) {
    stage = "Program Memory import";
    char *before = snapshot(a);
    np_program_editor editor;
    memset(&editor, 0, sizeof editor);
    if (np_editor_open(&editor, a, 0) || np_editor_open(&editor, a, -1)) {
      opened++;
      bool ok = np_editor_import_text(&editor, text);
      if (ok) accepted++; else refused++;
      if (!ok && !*editor.message) bad("an import refused its text without a message");
      char *e1 = np_editor_export_file(&editor);
      free(e1);
      char *e2 = np_editor_export_as(&editor, "hp41uc");
      free(e2);
      char *e3 = np_editor_command(&editor, a, "convert-text", -1, text);
      free(e3);
      char *e4 = np_editor_export_edited_text(&editor, text);
      free(e4);
      np_editor_close(&editor);
    }
    /* Nothing is written to the calculator until Apply, so memory must not move. */
    char *after = snapshot(a);
    if (before && after && strcmp(before, after)) bad("editing text changed program memory");
    free(before);
    free(after);
  }
  alarm(0);
}

/* ---- inputs ------------------------------------------------------------- */

static uint32_t rng_state = 1;
static uint32_t rnd(void) {
  rng_state ^= rng_state << 13;
  rng_state ^= rng_state >> 17;
  rng_state ^= rng_state << 5;
  return rng_state;
}

static uint8_t *read_file(const char *path, size_t *length) {
  FILE *f = fopen(path, "rb");
  if (!f) return NULL;
  uint8_t *data = malloc(300000);
  *length = data ? fread(data, 1, 300000, f) : 0;
  fclose(f);
  return data;
}

/* Mutate COPY (a buffer of CAP bytes holding LENGTH) in a way a damaged file might be. */
static size_t mutate(uint8_t *copy, size_t cap, size_t length, bool text) {
  int rounds = 1 + (int)(rnd() % 4);
  for (int r = 0; r < rounds; r++) {
    uint32_t kind = rnd() % 9;
    if (!length) { copy[0] = (uint8_t)rnd(); length = 1; continue; }
    size_t at = rnd() % length;
    switch (kind) {
    case 0: length = at ? at : 1; break;                          /* truncated */
    case 1: copy[at] ^= (uint8_t)(1u << (rnd() % 8)); break;      /* a bit flipped */
    case 2: copy[at] = (uint8_t)rnd(); break;                     /* a wrong byte */
    case 3: if (!text) copy[at] = (uint8_t)(0xf0 | (rnd() & 15)); break; /* a wrong length byte */
    case 4:                                                       /* bytes cut out */
      if (at + 1 < length) {
        size_t n = 1 + rnd() % (length - at);
        memmove(copy + at, copy + at + n, length - at - n);
        length -= n;
      }
      break;
    case 5:                                                       /* bytes added */
      if (length + 8 < cap) {
        size_t n = 1 + rnd() % 8;
        memmove(copy + at + n, copy + at, length - at);
        for (size_t i = 0; i < n; i++) copy[at + i] = (uint8_t)rnd();
        length += n;
      }
      break;
    case 6: {                                                     /* a run repeated */
      size_t n = 1 + rnd() % 16;
      if (at + n < length && length + n * 64 < cap)
        for (int i = 0; i < 64; i++) {
          memmove(copy + at + n, copy + at, length - at);
          length += n;
        }
      break;
    }
    case 7:                                                       /* zero fill */
      for (size_t i = at; i < length && i < at + 32; i++) copy[i] = 0;
      break;
    default:                                                      /* all random */
      for (size_t i = 0; i < length; i++) copy[i] = (uint8_t)rnd();
      break;
    }
  }
  return length;
}

static void make_text(char *out, size_t cap, size_t length) {
  out[length < cap ? length : cap - 1] = 0;
  for (size_t i = 0; i < length && i + 1 < cap; i++)
    if (!out[i]) out[i] = (char)(1 + rnd() % 255);
}

int main(int argc, char **argv) {
  if (argc < 2) return 2;
  signal(SIGALRM, too_slow);
  setvbuf(stdout, NULL, _IOLBF, 0);
  const char *kml = argv[1];
  const char *kml15 = NULL;   /* the HP-15C model, for the text-reader rounds: --kml15=PATH */
  int rounds = 300;
  for (int i = 2; i < argc; i++) {
    if (!strcmp(argv[i], "-v")) verbose = true;
    else if (!strcmp(argv[i], "--quick")) no_exhaustive = true;
    else if (!strcmp(argv[i], "--cards-only")) cards_only = true;
    else if (!strncmp(argv[i], "--shard=", 8)) sscanf(argv[i] + 8, "%d/%d", &shard, &shards);
    else if (!strcmp(argv[i], "--exhaustive-only")) exhaustive_only = true;
    else if (!strncmp(argv[i], "--rounds=", 9)) rounds = atoi(argv[i] + 9);
    else if (!strncmp(argv[i], "--kml15=", 8)) kml15 = argv[i] + 8;
    else if (!strncmp(argv[i], "--seed=", 7)) rng_state = (uint32_t)atoi(argv[i] + 7) | 1;
  }
  np_app *a = calculator(kml);
  if (!a) return 1;
  if (argc > 2 && !strcmp(argv[2], "--early")) {
    /* A file loaded while the calculator is still starting up. */
    static const long cycles[] = {0, 1, 100, 1000, 10000, 50000, 100000, 200000};
    const uint8_t f4[] = {0xc0, 0, 0xf4, 0, 'T', 'E', 'S', 'T', 0x25, 0xc0, 0, 0x0d};
    np_close(a);
    for (size_t i = 0; i < sizeof cycles / sizeof *cycles; i++) {
      np_app *b = np_open(kml);
      if (!b) return 1;
      if (cycles[i]) sim_advance(b->sim, cycles[i]);
      snprintf(current, sizeof current, "import after %ld cycles", cycles[i]);
      stage = "early import";
      alarm(8);
      char m[512] = "";
      double t0 = now();
      bool ok = np_hp41_import_raw_report(b, f4, sizeof f4, m, sizeof m);
      printf("after %7ld cycles: %s in %.3f s: %.90s\n", cycles[i], ok ? "accepted" : "refused", now() - t0, m);
      alarm(0);
      np_close(b);
    }
    return 0;
  }
  if (argc > 2 && !strcmp(argv[2], "--repro")) {
    /* Program Memory's own command sequence on the Android test's file. */
    const uint8_t f4[] = {0xc0, 0, 0xf4, 0, 'T', 'E', 'S', 'T', 0x25, 0xc0, 0, 0x0d};
    char m[512];
    double t0 = now();
    printf("import: %d\n", np_hp41_import_raw_report(a, f4, sizeof f4, m, sizeof m));
    puts(m);
    np_program_editor e;
    memset(&e, 0, sizeof e);
    printf("programs %zu\n", np_hp41_programs(a, NULL, 0));
    static const char *cmds[] = {"open", "export", "formats", "message", "export-as"};
    for (int k = 0; k < 5; k++) {
      char *r = np_editor_command(&e, a, cmds[k], 0, k == 4 ? "hp41uc" : "");
      printf("[%s] -> %.200s\n", cmds[k], r ? r : "(null)");
      free(r);
    }
    printf("%.3f s\n", now() - t0);
    np_editor_close(&e);
    np_close(a);
    return 0;
  }
  /* The Android test's file: a label that says 4 name bytes and has 5. */
  const uint8_t short_label[] = {0xc0, 0, 0xf4, 0, 'T', 'E', 'S', 'T', 0x25, 0xc0, 0, 0x0d};
  raw_case(&a, kml, short_label, sizeof short_label, "label with 4 declared and 5 real bytes");

  /* Seeds: real files and small programs. */
  static const char *seeds[] = {"tests/fixtures/hp41pm/unnamed.raw", "tests/fixtures/hp41pm/two-programs.raw",
                                "tests/fixtures/hp41pm/bytes.raw", "tests/fixtures/hp41pm/truncated.raw",
                                "tests/fixtures/hp41pm/forms.raw"};
  uint8_t *seed[8] = {0};
  size_t seed_length[8] = {0};
  int seed_count = 0;
  for (size_t i = 0; i < sizeof seeds / sizeof *seeds; i++)
    if ((seed[seed_count] = read_file(seeds[i], &seed_length[seed_count]))) seed_count++;
  const uint8_t native[] = {0xc0, 0, 0xf7, 0, 'N', 'P', 'T', 'E', 'S', 'T', 0x12, 0x83, 0x13, 0x40, 0xc0, 0, 0x0d};
  seed[seed_count] = malloc(sizeof native);
  memcpy(seed[seed_count], native, sizeof native);
  seed_length[seed_count++] = sizeof native;

  uint8_t *buffer = malloc(300000);
  for (int i = 0; i < rounds; i++) {
    int from = (int)(rnd() % (uint32_t)seed_count);
    size_t cap = 9000, length = seed_length[from] < cap ? seed_length[from] : cap;
    memcpy(buffer, seed[from], length);
    length = mutate(buffer, cap, length, false);
    char label[64];
    snprintf(label, sizeof label, "RAW fuzz %d from seed %d", i, from);
    raw_case(&a, kml, buffer, length, label);
  }
  /* Plain random, and sizes at the limits. */
  static const size_t sizes[] = {1, 2, 3, 7, 8191, 8192, 8193, 20000};
  for (size_t i = 0; i < sizeof sizes / sizeof *sizes; i++) {
    for (size_t j = 0; j < sizes[i]; j++) buffer[j] = (uint8_t)rnd();
    char label[64];
    snprintf(label, sizeof label, "random bytes %zu", sizes[i]);
    raw_case(&a, kml, buffer, sizes[i] > 8192 ? 8192 : sizes[i], label);
    if (sizes[i] > 8192) {
      FILE *f = fopen("rawfuzz-big.raw", "wb");
      if (f) {
        fwrite(buffer, 1, sizes[i], f);
        fclose(f);
        char message[256] = "";
        np_hp41_import_raw_file_report(a, "rawfuzz-big.raw", message, sizeof message);
        remove("rawfuzz-big.raw");
      }
    }
  }
  /* Exhaustive: every cut of every seed, every byte value at every position of a small
     program, and files of 8192 identical bytes. */
  if (!no_exhaustive && !cards_only) {
    for (int sd = 0; sd < seed_count; sd++)
      for (size_t cut = 0; cut <= seed_length[sd] && cut <= 400; cut++) {
        char label[64];
        snprintf(label, sizeof label, "seed %d cut at %zu", sd, cut);
        raw_case(&a, kml, seed[sd], cut, label);
      }
    const uint8_t base[] = {0xc0, 0, 0xf7, 0, 'N', 'P', 'T', 'E', 'S', 'T', 0x12, 0x83, 0x13, 0x40,
                            0x1c, 0x1d, 0x1e, 0x90, 0x05, 0xa8, 0x01, 0xc0, 0, 0x0d};
    for (size_t at = 0; at < sizeof base; at++)
      for (int v = 0; v < 256; v++) {
        uint8_t copy[sizeof base];
        memcpy(copy, base, sizeof base);
        copy[at] = (uint8_t)v;
        char label[64];
        snprintf(label, sizeof label, "byte %02x at %zu", v, at);
        raw_case(&a, kml, copy, sizeof copy, label);
      }
    memset(buffer, 0, 8192);
    for (int v = 0; v < 256; v++) {
      memset(buffer, v, 8192);
      char label[64];
      snprintf(label, sizeof label, "8192 bytes of %02x", v);
      raw_case(&a, kml, buffer, 8192, label);
    }
  }
  /* Cards: random and damaged words through the 41's reader, and data-track files. */
  if ((!no_exhaustive || cards_only) && shard < 0) {
    for (int i = 0; i < rounds; i++) {
      crc_card_side_t sides[2];
      memset(sides, 0, sizeof sides);
      for (int k = 0; k < 2; k++)
        for (int w = 0; w < CRC_MAX_WORD; w++) sides[k].word[w] = rnd() & 0xfffffff;
      if (rnd() % 2) sides[0].word[0] = 0x0f00000u | (rnd() & 0xfffff);
      snprintf(current, sizeof current, "random card words %d", i);
      alarm(20);
      stage = "card program read";
      np_prog_report report;
      memset(&report, 0, sizeof report);
      uint8_t bytes[8192];
      size_t length = 0;
      unsigned features = 0;
      char *before = snapshot(a);
      np_hp41_card_program(a, sides, 1 + rnd() % 2, bytes, sizeof bytes, &length, &features, &report);
      char *after = snapshot(a);
      if (before && after && strcmp(before, after)) bad("reading a card changed the calculator");
      free(before);
      free(after);
      alarm(0);
    }
    for (int i = 0; i < rounds; i++) {
      size_t length = rnd() % 3000;
      for (size_t j = 0; j < length; j++) buffer[j] = (uint8_t)rnd();
      FILE *f = fopen("rawfuzz-track.bin", "wb");
      if (!f) break;
      fwrite(buffer, 1, length, f);
      fclose(f);
      snprintf(current, sizeof current, "data track file %d (%zu bytes)", i, length);
      alarm(20);
      stage = "data track";
      char message[256] = "";
      np_hp41_data_track(a, "rawfuzz-track.bin", false, message, sizeof message);
      alarm(0);
      remove("rawfuzz-track.bin");
    }
  }
  printf("%d failures after RAW; slowest case %.3f s: %s\n", failures, slowest, slowest_label);
  if (exhaustive_only) { np_close(a); return failures != 0; }

  /* Text: HP-41 listings and the other programs' formats, damaged. */
  static const struct { const char *model; const char *text; } texts[] = {
    {"41cx", "01 LBL \"TEST\"\n02 1\n03 ENTER^\n04 2\n05 +\n06 RTN\n07 END\n"},
    {"41cx", "# hp41 listing\n01 LBL \"A\"\n02 \"HELLO\n03 STO 99\n04 XEQ IND 12\n05 GTO 01\n06 .END.\n"},
    {"15c", "001 { 42 21 11 } f LBL A\n002 { 1 } 1\n003 { 40 } +\n004 { 43 32 } g RTN\n"},
    {"15c", "{ 42 21 11 }\n{ 1 }\n{ 40 }\n{ 43 32 }\n"},
    {"15c", "001-    42 21 11\n002-       1\n003-      40\n004-   43 32\n"},
    {"15c", "0  {  0 }  { 1 } 1\n1  { 1 }\n"},
    {"12c", "0,0\n44,10  0\n43,33 03\n"},
    {"12c", "01 - 44, 10\n02 - 43, 33 03\n"},
    {"34c", "PROGRAM 1\nNAME \"X\"\n01  71\n02  61\n03  23 61 2\n"},
    {"15c", "{ 42 21 11 } LBL A { 1 } 1 { 40 } + { 43 32 } RTN\n"},
    {"11c", "01 { 42,21,11 } f LBL A\n02 { 1 } 1\n"},
    {"15c", "\xff\xfe{\0 4\0 2\0 }\0"},
  };
  if (!kml15) {
    fprintf(stderr, "raw_fuzz: the text-reader rounds need the HP-15C model: pass --kml15=PATH\n");
    return 2;
  }
  np_app *calc15 = np_open(kml15);
  if (!calc15) {
    fprintf(stderr, "raw_fuzz: cannot open %s\n", kml15);
    return 2;
  }
  char *text = malloc(70000);
  int text_rounds = rounds;
  for (int i = 0; i < text_rounds && text; i++) {
    size_t from = rnd() % (sizeof texts / sizeof *texts);
    size_t length = strlen(texts[from].text);
    memcpy(text, texts[from].text, length);
    length = mutate((uint8_t *)text, 60000, length, true);
    make_text(text, 60000, length);
    char label[64];
    snprintf(label, sizeof label, "text fuzz %d from seed %zu (%s)", i, from, texts[from].model);
    bool hp41 = !strcmp(texts[from].model, "41cx");
    text_case(hp41 ? a : calc15, texts[from].model, text, label);
  }
  /* Large and odd text. */
  if (text) {
    static const char *odd[] = {"", "\n", "{", "{ }", "}}}}", "0", "\x80\x80\x80", "01 LBL \"", "\"\"\"\""};
    for (size_t i = 0; i < sizeof odd / sizeof *odd; i++) {
      text_case(a, "41cx", odd[i], "odd 41 text");
      text_case(calc15, "15c", odd[i], "odd 15C text");
    }
    memset(text, '1', 60000);
    text[60000] = 0;
    text_case(a, "41cx", text, "60000 digits");
    text_case(calc15, "15c", text, "60000 digits on a 15C");
    for (int i = 0; i < 60000; i++) text[i] = (i % 10 == 9) ? '\n' : "01 LBL"[i % 6];
    text[60000] = 0;
    text_case(a, "41cx", text, "6000 repeated lines");
    for (int i = 0; i < 3000; i++) memcpy(text + i * 8, "{ 1 } 1\n", 8);
    text[24000] = 0;
    text_case(calc15, "15c", text, "3000 steps on a 15C");
  }
  free(text);
  /* The same texts as files: UTF-16 with a byte order mark (Manz), with other extensions and
     damage, through the file readers the File menu and the card loaders use. */
  {
    static const char *extensions[] = {".txt", ".lst", ".15c", ".15Clst", ".hp41uc", ".raw", ".dat"};
    uint8_t *file = malloc(130000);
    for (int i = 0; file && i < rounds; i++) {
      size_t from = rnd() % (sizeof texts / sizeof *texts);
      size_t length = 0;
      if (rnd() % 3 == 0) { /* UTF-16LE with a BOM */
        file[length++] = 0xff;
        file[length++] = 0xfe;
        for (const char *c = texts[from].text; *c && length < 120000; c++) {
          file[length++] = (uint8_t)*c;
          file[length++] = 0;
        }
      } else {
        length = strlen(texts[from].text);
        memcpy(file, texts[from].text, length);
      }
      length = mutate(file, 120000, length, false);
      const char *ext = extensions[rnd() % (sizeof extensions / sizeof *extensions)];
      char path[96], label[96], error[512] = "";
      snprintf(path, sizeof path, "rawfuzz-file-%d%s", (int)getpid(), ext);
      snprintf(label, sizeof label, "file fuzz %d, %s, seed %zu", i, ext, from);
      snprintf(current, sizeof current, "%s (%zu bytes)", label, length);
      input_bytes = file;
      input_length = length;
      FILE *f = fopen(path, "wb");
      if (!f) continue;
      fwrite(file, 1, length, f);
      fclose(f);
      alarm(8);
      stage = "file readers";
      np_program *p = malloc(sizeof *p);
      char *before = snapshot(a);
      if (p) {
        np_program_read_file(path, texts[from].model, p, error, sizeof error);
        np_program_parse_file(path, p, error, sizeof error);
      }
      free(p);
      char message[512] = "";
      bool ok = np_hp41_import_raw_file_report(a, path, message, sizeof message);
      if (!ok && !*message) bad("a refused file gave no message");
      if (!ok) {
        char *after = snapshot(a);
        if (before && after && strcmp(before, after)) bad("a refused file changed program memory");
        free(after);
      }
      free(before);
      alarm(0);
      remove(path);
    }
    free(file);
  }
  np_close(calc15);
  printf("%d failures after files\n", failures);
  printf("%d failures after text (listing reader: %d read, %d refused; editor opened %d times: %d accepted, %d refused)\n", failures, parsed_ok, parsed_bad, opened, accepted, refused);
  free(buffer);
  for (int i = 0; i < seed_count; i++) free(seed[i]);
  np_close(a);
  return failures != 0;
}
