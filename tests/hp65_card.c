/* SPDX-License-Identifier: GPL-2.0-or-later */
/*
 * HP-65 virtual magnetic-card coverage: documented PROG interchange
 * parsing, program-memory loading through the controller registers,
 * execution of a loaded program (result 5, display encoding verified
 * against the reference emulator), write-back round trip, insert/save
 * snapshot semantics with protection, and rejection of malformed cards
 * without state changes.
 */
#include "app.h"
#include "hp65_card.h"
#include "card_library.h"
/* app.h -> core.h provides chip.h and proc.h. */
#include <inttypes.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

static int failures;

static void check(bool ok, const char *what) {
  if (!ok) {
    fprintf(stderr, "FAIL: %s\n", what);
    failures++;
  }
}

static chip_t *cpu_of(np_app *a) {
  for (chip_t *c = sim_get_next_chip(a->sim, NULL); c;
       c = sim_get_next_chip(a->sim, c)) {
    chip_type_t t = sim_get_chip_info(a->sim, c)->type;
    if (t == CHIP_CLASSIC_CTC || t == CHIP_CLASSIC_ARC)
      return c;
  }
  return NULL;
}

static uint64_t reg(np_app *a, chip_t *cpu, const char *name, int index) {
  uint64_t v = 0;
  int r = sim_find_register(a->sim, cpu, (char *)name);
  if (r >= 0)
    sim_read_register(a->sim, cpu, r, index, &v);
  return v;
}

/* LBL A, 2, ENTER, 3, +, RTN: display "5.00" = 0x05000000000999
 * (display encoding verified against the reference emulator dump). */
static const uint64_t steps[7] = {43, 30, 3, 62, 2, 22, 42};
static const char card_text[] =
    "PROG 7\n"
    "1: 23\n"
    "2: 11\n"
    "02\n"
    "41\n"
    "03\n"
    "61\n"
    "24\n"
    "CARD\n"
    "Title: card test\n"
    "A: RUN IT\n"
    "HELP\n"
    "1\n"
    "Press A.\n";

static bool write_file(const char *path, const char *text) {
  FILE *f = fopen(path, "w");
  if (!f)
    return false;
  fputs(text, f);
  fclose(f);
  return true;
}

static bool file_contains(const char *path, const char *needle) {
  FILE *f = fopen(path, "r");
  if (!f)
    return false;
  char text[4096];
  size_t n = fread(text, 1, sizeof text - 1, f);
  fclose(f);
  text[n] = 0;
  return strstr(text, needle) != NULL;
}


/* doc/package/doc/hp65-cards.md, "HP-65 program cards": its PROG example (the first ``` block) and its
   manifest example (the ```xml block, indented two spaces in its list item). The test writes
   and loads both, so the documentation cannot drift from the reader. */
static char *readme_block(const char *readme, const char *fence) {
  const char *section = strstr(readme, "# HP-65 program cards");
  const char *start = section ? strstr(section, fence) : NULL;
  if (!start) return NULL;
  const char *line_start = start;
  while (line_start > readme && line_start[-1] != '\n') line_start--;
  size_t indent = (size_t)(start - line_start);
  start = strchr(start, '\n');
  if (!start) return NULL;
  start++;
  char *out = calloc(strlen(start) + 1, 1);
  if (!out) return NULL;
  size_t used = 0;
  while (*start) {
    const char *end = strchr(start, '\n');
    size_t length = end ? (size_t)(end - start) : strlen(start);
    const char *text = start;
    for (size_t i = 0; i < indent && length && *text == ' '; i++, length--) text++;
    if (length >= 3 && !strncmp(text, "```", 3)) return out;
    memcpy(out + used, text, length);
    used += length;
    out[used++] = '\n';
    if (!end) break;
    start = end + 1;
  }
  free(out);
  return NULL;
}

static char *read_all(const char *path) {
  FILE *f = fopen(path, "rb");
  if (!f) return NULL;
  char *text = calloc(1 << 20, 1);
  size_t n = text ? fread(text, 1, (1 << 20) - 1, f) : 0;
  fclose(f);
  if (text && !n) { free(text); text = NULL; }
  return text;
}

static char *replaced(const char *text, const char *from, const char *to) {
  const char *at = strstr(text, from);
  if (!at) return NULL;
  char *out = malloc(strlen(text) - strlen(from) + strlen(to) + 1);
  if (!out) return NULL;
  sprintf(out, "%.*s%s%s", (int)(at - text), text, to, at + strlen(from));
  return out;
}

/* A library card loaded through the manifest: the program read back as card text. */
static bool library_loads(np_app *a, const char *manifest, const char *want) {
  if (a->card) np_card_remove(a);
  np_card_library *library = np_card_library_open(manifest);
  bool ok = library && np_card_count(library) == 1 && np_card_load(a, library, 0);
  char *text = NULL;
  ok = ok && np_hp65_card_text(a, &text) && !strcmp(text, want);
  if (!ok && text) fprintf(stderr, "loaded: %s\n", text);
  free(text);
  if (library) np_card_library_close(library);
  return ok;
}

int main(int argc, char **argv) {
  if (argc < 2)
    return 2;
  np_app *a = np_open(argv[1]);
  check(a != NULL, "open calculator");
  if (!a)
    return 2;
  chip_t *cpu = cpu_of(a);
  if (!cpu || sim_find_register(a->sim, cpu, (char *)"hp65_program") < 0) {
    /* Not an HP-65: every card operation must cleanly refuse. */
    check(!np_hp65_card_write(a, "hp65-card-test-refuse.txt"),
          "non-HP65 write refused");
    check(!np_hp65_card_insert(a, "hp65-card-test-in.txt", false, false),
          "non-HP65 insert refused");
    check(!np_hp65_card_save(a, "hp65-card-test-refuse.txt"),
          "non-HP65 save refused");
    np_close(a);
    if (failures) {
      fprintf(stderr, "FAILURES: %d\n", failures);
      return 1;
    }
    puts("PASS: HP-65 card refusal on non-HP65 model");
    return 0;
  }

  sim_advance(a->sim, 100000);
  /* Power-on is not an empty program. The ROM installs the five
     functions on A through E before returning to RUN. */
  check(!np_card_erase_warning(a, NULL), "no question for the power-on functions");
  {
    int r = sim_find_register(a->sim, cpu, "hp65_program");
    uint64_t step = 36, unused = 0;  /* digit 0 and NOP */
    check(reg(a, cpu, "hp65_program", 2) == 43 && reg(a, cpu, "hp65_program", 101) == 0,
          "power-on LBL and last NOP");
    check(sim_write_register(a->sim, cpu, r, 101, &step) && np_card_erase_warning(a, NULL),
          "one changed step at the end needs confirmation");
    check(sim_write_register(a->sim, cpu, r, 101, &unused) && !np_card_erase_warning(a, NULL),
          "restoring the last step restores the power-on program");
    check(sim_write_register(a->sim, cpu, r, 2, &step) && np_card_erase_warning(a, NULL),
          "one changed instruction in the power-on functions needs confirmation");
  }
  check(write_file("hp65-card-test-in.txt", card_text), "create input card");

  /* Direct read through the validated parser. */
  check(np_hp65_card_read(a, "hp65-card-test-in.txt"), "card read");
  check(reg(a, cpu, "hp65_program", 0) == 63, "end marker slot");
  check(reg(a, cpu, "hp65_program", 1) == 61, "main pointer slot");
  for (unsigned i = 0; i < 7; i++)
    check(reg(a, cpu, "hp65_program", 2 + (int)i) == steps[i],
          "program step loaded");
  check(reg(a, cpu, "hp65_program", 9) == 0, "unused step zeroed");
  check(reg(a, cpu, "hp65_length", 0) == 102, "length restored");
  check((reg(a, cpu, "hp65_flags", 0) >> 5) & 1, "completion flag raised");

  /* Execute: press A (KML button 11) at its center as defined by the skin,
     so face layout changes (e.g. the card-band gap) do not break the test. */
  kml_button_t *key_a = NULL;
  for (int i = 0; i < KML_MAX_BUTTON && !key_a; i++)
    if (a->kml->button[i] && a->kml->button[i]->user_keycode == 11)
      key_a = a->kml->button[i];
  check(key_a != NULL, "skin defines key A");
  if (!key_a) return 1;
  np_pointer(a, key_a->offset.x + key_a->size.width / 2,
             key_a->offset.y + key_a->size.height / 2, true);
  sim_advance(a->sim, 2000);
  np_release(a);
  sim_advance(a->sim, 200000);
  check(reg(a, cpu, "a", 0) == UINT64_C(0x05000000000999),
        "program executed: display shows 5.00");

  /* Write-back round trip via the raw writer. */
  check(np_hp65_card_write(a, "hp65-card-test-out.txt"), "card write");
  check(file_contains("hp65-card-test-out.txt", "PROG 7\n"),
        "written header");
  check(file_contains("hp65-card-test-out.txt", "\n23\n") &&
            file_contains("hp65-card-test-out.txt", "\n11\n") &&
            file_contains("hp65-card-test-out.txt", "\n02\n") &&
            file_contains("hp65-card-test-out.txt", "\n41\n") &&
            file_contains("hp65-card-test-out.txt", "\n03\n") &&
            file_contains("hp65-card-test-out.txt", "\n61\n") &&
            file_contains("hp65-card-test-out.txt", "\n24\n"),
        "written steps in keycode form");
  check(np_hp65_card_read(a, "hp65-card-test-out.txt"), "round trip read");
  for (unsigned i = 0; i < 7; i++)
    check(reg(a, cpu, "hp65_program", 2 + (int)i) == steps[i],
          "round trip step preserved");

  /* Insert through the public card API (frontend wiring routes model 65
     here): RUN mode loads the file and retains a snapshot. */
  a->card = NULL;
  a->card_completed = 0;
  check(np_card_insert(a, "hp65-card-test-in.txt", false, false),
        "RUN-mode insert via np_card_insert");
  check(a->card && !strncmp(a->card, "PROG 7", 6), "snapshot retained");
  check(a->card_completed == 1, "insert completion counted");

  /* Replace the program, then save: the retained snapshot must come
     back, not the current program. */
  check(write_file("hp65-card-test-other.txt", "PROG 2\n84\n24\n"),
        "create replacement card");
  check(np_hp65_card_read(a, "hp65-card-test-other.txt"),
        "load replacement program");
  check(reg(a, cpu, "hp65_program", 2) == 34, "replacement loaded");
  check(np_card_save(a, "hp65-card-test-saved.txt"), "save via np_card_save");
  check(file_contains("hp65-card-test-saved.txt", "PROG 7\n") &&
            !file_contains("hp65-card-test-saved.txt", "PROG 2\n"),
        "save writes the retained snapshot, not the live program");

  /* W/PRGM mode (slide switch): insertion records the CURRENT program,
     blank included; protected cards refuse the write. */
  check(sim_set_switch(a->sim, 1, 1), "switch to W/PRGM");
  check(!np_card_erase_warning(a, NULL), "W/PRGM records without a question");
  check(!np_hp65_card_insert(a, NULL, false, true),
        "protected W/PRGM insert refused");
  check(np_hp65_card_insert(a, NULL, false, false),
        "W/PRGM insert captures current program");
  check(a->card && !strncmp(a->card, "PROG 2", 6),
        "W/PRGM snapshot is the current program");
  check(np_hp65_card_insert(a, NULL, true, false),
        "blank W/PRGM insert captures current program");
  check(a->card && !strncmp(a->card, "PROG 2", 6),
        "blank W/PRGM snapshot still the current program");
  check(a->card_completed == 3, "W/PRGM inserts counted");

  /* Back to RUN: blank insert loads an empty program. */
  check(sim_set_switch(a->sim, 1, 0), "switch to RUN");
  check(np_card_erase_warning(a, NULL) != NULL, "new media in RUN would erase the program");
  check(!np_card_erase_warning(a, "hp65-card-test-in.txt"), "a program card is not blank");
  check(write_file("hp65-card-test-blank.txt", "PROG 1\n00\n") &&
        !np_card_erase_warning(a, "hp65-card-test-blank.txt"), "digit zero is a step");
  check(write_file("hp65-card-test-blank.txt", "PROG 1\n") &&
        !np_card_erase_warning(a, "hp65-card-test-blank.txt"), "an invalid file cannot erase");
  check(write_file("hp65-card-test-blank.txt", "PROG 1\n001: 35 01\n") &&
        np_card_erase_warning(a, "hp65-card-test-blank.txt"), "a card with only NOP is blank");
  check(reg(a, cpu, "hp65_program", 2) == 34 && a->card_completed == 3,
        "checking the card left the program and reader unchanged");
  check(np_hp65_card_insert(a, NULL, true, false), "RUN blank insert");
  check(reg(a, cpu, "hp65_program", 2) == 0, "RUN blank clears program");
  check(a->card && !strcmp(a->card, "PROG 0\n"), "blank snapshot");
  check(np_hp65_card_save(a, "hp65-card-test-blank.txt"), "blank save");
  check(file_contains("hp65-card-test-blank.txt", "PROG 0\n"),
        "blank card text");
  check(!np_card_erase_warning(a, NULL) && !np_card_erase_warning(a, "hp65-card-test-blank.txt"),
        "no question for empty memory");

  /* Protected read keeps a tagged snapshot that still exports cleanly. */
  check(np_hp65_card_insert(a, "hp65-card-test-in.txt", false, true),
        "protected RUN insert");
  check(np_hp65_card_save(a, "hp65-card-test-protect.txt"),
        "protected snapshot export allowed");
  check(file_contains("hp65-card-test-protect.txt", "PROG 7\n") &&
            !file_contains("hp65-card-test-protect.txt", "PROTECT"),
        "export strips the protect tag");

  check(!np_card_save(a, "hp65-no-such-directory/card.txt"),
        "failed export reports failure");
  check(np_card_save(a, "hp65-card-test-protect.txt"),
        "failed export preserves retained card");

  /* Subroutine layout (103 slots, marker inside): serialization keeps
     program order and skips both pointer markers wherever they sit. */
  check(np_hp65_card_read(a, "hp65-card-test-in.txt"), "reload program");
  {
    static const uint64_t layout[] = {63, 61, 43, 30, 57, 3, 62,
                                      2,  22, 42};
    for (unsigned i = 0; i < sizeof layout / sizeof layout[0]; i++) {
      int r = sim_find_register(a->sim, cpu, (char *)"hp65_program");
      uint64_t v = layout[i];
      check(sim_write_register(a->sim, cpu, r, (int)i, &v),
            "set subroutine layout slot");
    }
    int r = sim_find_register(a->sim, cpu, (char *)"hp65_length");
    uint64_t v = 103;
    sim_write_register(a->sim, cpu, r, 0, &v);
    check(np_hp65_card_write(a, "hp65-card-test-sub.txt"),
          "write with subroutine layout");
    check(file_contains("hp65-card-test-sub.txt", "PROG 7\n"),
          "subroutine layout keeps step count");
    check(file_contains("hp65-card-test-sub.txt", "\n23\n11\n02\n41\n03\n61\n24\n"),
          "subroutine layout keeps step order");
  }

  /* A physical card carries all 100 words, including a pointer at the
     very end after program entry/execution. */
  {
    char full[512] = "PROG 100\n";
    for (unsigned i = 0; i < 100; i++) strcat(full, "03\n");
    check(write_file("hp65-card-test-full.txt", full), "create full card");
    check(np_hp65_card_read(a, "hp65-card-test-full.txt"), "read 100 steps");
    int r = sim_find_register(a->sim, cpu, (char *)"hp65_program");
    uint64_t digit = 2, pointer = 61;
    sim_write_register(a->sim, cpu, r, 1, &digit);
    sim_write_register(a->sim, cpu, r, 101, &pointer);
    check(np_card_erase_warning(a, "hp65-card-test-blank.txt") != NULL, "saved empty card, pointer at end");
    check(np_hp65_card_write(a, "hp65-card-test-full.txt"),
          "export full card with final-slot pointer");
    check(file_contains("hp65-card-test-full.txt", "PROG 100\n"),
          "full card count preserved");
    check(np_hp65_card_read(a, "hp65-card-test-full.txt"), "reload full card");
    for (unsigned i = 2; i < 102; i++)
      check(reg(a, cpu, "hp65_program", (int)i) == 2, "full card words preserved");
  }

  /* A byte order mark, as Notepad writes one, and text after the last step
     do not matter: the same program is read. */
  {
    char notes[600] = "PROG 2\n84\n24\n";
    memset(notes + strlen(notes), 'x', 400);
    const char *const good[] = {
        "\xef\xbb\xbfPROG 2\n84\n24\n",
        "\xef\xbb\xbfPROG 2\r\n001: 84\r\n002: 24\r\n",
        "PROG 2\n84\n24\nMy notes\n",
        "PROG 2\n84\n24\n\n1. Press A.\n01\n",
        "PROG 2\n84\n24\nCARD\nTitle: test\n",
        notes, /* one long line */
    };
    for (unsigned i = 0; i < sizeof good / sizeof good[0]; i++) {
      check(np_hp65_card_read(a, "hp65-card-test-in.txt"), "reload program");
      check(write_file("hp65-card-test-other.txt", good[i]), "write card");
      bool read = np_hp65_card_read(a, "hp65-card-test-other.txt");
      if (!read) fprintf(stderr, "card %u:\n", i);
      check(read, "card with a byte order mark or notes read");
      check(reg(a, cpu, "hp65_program", 2) == 34 && reg(a, cpu, "hp65_program", 3) == 42 &&
                reg(a, cpu, "hp65_program", 4) == 0, "its two steps, nothing else");
    }
  }

  /* Malformed cards are refused without touching program memory. */
  check(np_hp65_card_read(a, "hp65-card-test-in.txt"), "reload program");
  uint64_t saved = reg(a, cpu, "hp65_program", 4);
  char overlong[600];
  memset(overlong, '1', sizeof overlong - 1);
  overlong[sizeof overlong - 1] = 0;
  char *overlong_card = malloc(sizeof overlong + 32);
  snprintf(overlong_card, sizeof overlong + 32, "PROG 1\n%s\n", overlong);
  const char *const bad[] = {
      "PROG 101\n01\n",   /* too many steps promised */
      "NOCARD\n",         /* no PROG header */
      "PROG 2\n99\n01\n", /* unknown keycode */
      "PROG 3\n01\n41\n", /* fewer steps than promised */
      "PROG 1\n61 61\n",  /* tokens that are not a merged step */
      "PROG 1\n01 02 03\n", /* extra tokens on a step line */
      "PROG 1\n33 04 01\n", /* valid merged prefix plus garbage */
      "PROG 1\n01 garbage\n",
      "PROG 1\n01\n02\n", /* undeclared extra step */
      "PROG 1\n01\n\n002: 34 01\nCARD\n", /* the same, numbered, before a section */
      "PROG 1\n01\n99\n", /* a damaged count and a damaged step */
      "PROG 2\n01\nMy notes\n", /* text before the last step */
      ("PROG 1\n\xef\xbb\xbf" "01\n"), /* a byte order mark elsewhere */
      "PROG 999999999999999999999999999\n",
      "PROG 7x\n01\n",    /* garbage after the header count */
  };
  for (unsigned i = 0; i < sizeof bad / sizeof bad[0]; i++) {
    check(write_file("hp65-card-test-bad.txt", bad[i]), "write bad card");
    check(!np_hp65_card_read(a, "hp65-card-test-bad.txt"),
          "malformed card refused");
  }
  check(write_file("hp65-card-test-bad.txt", overlong_card),
        "write overlong card");
  check(!np_hp65_card_read(a, "hp65-card-test-bad.txt"),
        "overlong line refused");
  free(overlong_card);
  check(reg(a, cpu, "hp65_program", 4) == saved,
        "failed reads leave state unchanged");
  /* The document's example card and manifest load as a library card; then a card saved by Save
     Returned Card loads through the same manifest, and reads back the same. */
  if (argc > 2) {
    char *readme = read_all(argv[2]);
    char *card = readme ? readme_block(readme, "```\n") : NULL;
    char *manifest = readme ? readme_block(readme, "```xml") : NULL;
    check(card && manifest, "hp65-cards.md: the HP-65 card and manifest examples");
    check(sim_set_switch(a->sim, 1, 0), "switch to RUN for the library");
    if (card && manifest) {
      check(write_file("day-of-week.prog", card) && write_file("hp65-card-test-manifest.xml", manifest),
            "hp65-cards.md: examples written");
      check(library_loads(a, "hp65-card-test-manifest.xml", "PROG 3\n23\n34 01\n24\n"),
            "hp65-cards.md: the example card loads from the example manifest");
      check(np_card_save(a, "hp65-card-test-saved.prog"), "the library card saved");
      char *saved = replaced(manifest, "day-of-week.prog", "hp65-card-test-saved.prog");
      check(saved && write_file("hp65-card-test-manifest.xml", saved), "manifest of the saved card");
      check(library_loads(a, "hp65-card-test-manifest.xml", "PROG 3\n23\n34 01\n24\n"),
            "a saved card loads from a manifest, the same program");
      free(saved);
    }
    free(card);
    free(manifest);
    free(readme);
  }
  const char *const cleanup[] = {
      "day-of-week.prog", "hp65-card-test-manifest.xml", "hp65-card-test-saved.prog",
      "hp65-card-test-in.txt",    "hp65-card-test-out.txt",
      "hp65-card-test-other.txt", "hp65-card-test-saved.txt",
      "hp65-card-test-protect.txt", "hp65-card-test-blank.txt",
      "hp65-card-test-sub.txt",   "hp65-card-test-bad.txt",
      "hp65-card-test-full.txt",
      "hp65-card-test-refuse.txt",
  };
  for (unsigned i = 0; i < sizeof cleanup / sizeof cleanup[0]; i++)
    remove(cleanup[i]);

  np_close(a);
  if (failures) {
    fprintf(stderr, "FAILURES: %d\n", failures);
    return 1;
  }
  puts("PASS: HP-65 virtual card read, execute (5.00), write, snapshots, "
       "protection, subroutine layout");
  return 0;
}
