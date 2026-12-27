/* SPDX-License-Identifier: GPL-2.0-or-later */
/* HP-41 program cards: Read Card for a card dump (.raw) against the 82104A's own ROM.
 *
 *   np-hp41-prgm-card-test <41xx.kml> <CARD-RDR.MOD>
 *
 * The ROM records each program on blank tracks and reads them back into program memory
 * prepared in several ways. Write Card's file of the same program, read with Read Card into
 * the same memory, must leave the same bytes from the data registers down to the permanent
 * .END. and the same program pointer. The last cases pin what the ROM does with RSUB, MRG
 * and PRGM mode, for which Read Card has no counterpart.
 */
#include "app.h"
#include "arch.h"
#include "crc.h"
#include "hp41_program.h"
#include "hyster.h"
#include "platform.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

static np_app *a;
static double rate;
static const char *kml, *reader;
static int failures, checks;
static char context[128], model[8];
#define CHECK(c) do { checks++; if (!(c)) { failures++; \
  printf("FAIL %d: %s: %s; display [%s]\n", __LINE__, context, #c, a ? np_display_text(a) : ""); } } while (0)

static void run(double s) { sim_advance(a->sim, (uint64_t)(s * rate)); }
static void key(int k) {
  sim_key(a->sim, k, true); sim_advance(a->sim, 1000);
  sim_key(a->sim, k, false); sim_advance(a->sim, 5000);
}
static void text(const char *s) {
  for (; *s; s++) {
    np_key(a, *s, true); sim_advance(a->sim, 1000);
    np_key(a, *s, false); sim_advance(a->sim, 5000);
  }
}
static void alpha(const char *s) { key(4); text(s); key(4); run(0.3); }
static void execute(const char *name) { key(32); alpha(name); run(1); }
static void program_mode(void) { key(3); run(0.5); }
static void go_to(const char *name) { key(31); key(34); alpha(name); run(0.5); }
static void go_to_end(void) { key(31); key(34); text(".."); run(1.5); }
static void label(const char *name) { key(31); key(33); alpha(name); }

static void start(void) {
  a = np_open_for_keyboard(kml);
  if (!a || !np_module_load(a, reader)) { fprintf(stderr, "cannot open the calculator\n"); exit(2); }
  rate = calcdef_get_clock_frequency(sim_get_calcdef(a->sim)) /
         get_arch_info(calcdef_get_arch(sim_get_calcdef(a->sim)))->word_length;
  np_set_speed(a, 1);
  run(1); key(44); run(0.5);
}
static void stop(void) { np_close(a); a = NULL; }

/* LBL "name" and digits; with END, or left open at the permanent .END. */
static void key_program(const char *name, const char *digits, bool end) {
  program_mode(); label(name); text(digits);
  if (end) execute("END");
  program_mode();
}

typedef struct { uint64_t word[0x200]; uint64_t keys[2]; unsigned count, pc; } memory;
static void look(memory *m) {
  uint64_t w;
  memset(m, 0, sizeof *m);
  if (!sim_read_ram(a->sim, 13, &w)) return;
  unsigned end = w & 0xfff, data = (w >> 12) & 0xfff;
  for (unsigned r = data; r-- > end;) sim_read_ram(a->sim, r, &m->word[m->count++]);
  if (sim_read_ram(a->sim, 12, &w)) m->pc = w & 0xffff;
  /* The assigned keys: the upper bits of registers 10 and 15. */
  if (sim_read_ram(a->sim, 10, &w)) m->keys[0] = w >> 20;
  if (sim_read_ram(a->sim, 15, &w)) m->keys[1] = w >> 20;
}
static void show(const char *what, const memory *m) {
  printf("  %s pc %04x keys %llx %llx:", what, m->pc, (unsigned long long)m->keys[0], (unsigned long long)m->keys[1]);
  for (unsigned i = 0; i < m->count; i++) printf(" %014llx", (unsigned long long)m->word[i]);
  printf("\n");
}
static bool same(const memory *rom, const memory *ours) {
  memory r = *rom;
  /* A .raw file does not say that a program is private: bit 6 of the last byte of .END. */
  if (r.count) r.word[r.count - 1] &= ~UINT64_C(0x40);
  bool equal = !memcmp(&r, ours, sizeof r);
  if (!equal) { show("ROM ", rom); show("ours", ours); }
  return equal;
}

typedef struct { crc_card_side_t track[4]; int count; char file[32]; } card;
static void record(card *c, bool private) {
  if (private) execute("WPRV"); else program_mode();
  while (c->count < 4) {
    if (!hyster_insert_blank(a->sim)) break;
    for (int i = 0; i < 2800 && hyster_inserted(a->sim); i++) sim_advance(a->sim, 512);
    if (!hyster_written_track(a->sim, c->track[c->count].word, CRC_MAX_WORD)) break;
    c->count++;
    run(2);
    if (!strstr(np_display_text(a), "RDY")) break;
  }
  if (!private) program_mode();
}
static void feed(const card *c) {
  for (int k = 0; k < c->count; k++) {
    CHECK(hyster_insert(a->sim, c->track[k].word, CRC_MAX_WORD));
    for (int i = 0; i < 2800 && hyster_inserted(a->sim); i++) sim_advance(a->sim, 512);
    run(2);
  }
}

enum { WITH_END, LAST, TRACKS, PRIVATE, CARDS };
static const char *const card_name[] = {"with END", "last, .END.", "three tracks", "private"};
static card cards[CARDS];
static void make_cards(void) {
  for (int i = 0; i < CARDS; i++) {
    card *c = &cards[i];
    snprintf(context, sizeof context, "record %s", card_name[i]);
    snprintf(c->file, sizeof c->file, "prgm-card-%s-%d.raw", model, i);
    start();
    program_mode(); label("X"); text("345");
    for (int k = 0; i == TRACKS && k < 25; k++) alpha("ABCDEFGHIJ");
    if (i != LAST) execute("END");
    program_mode();
    if (i != LAST) key_program("Z", "8", false);
    go_to("X");
    CHECK(np_hp41_export_program(a, c->file, 0));
    record(c, i == PRIVATE);
    CHECK(c->count == (i == TRACKS ? 3 : 1));
    stop();
  }
}

enum { EMPTY, CLOSED, CLOSED_FIRST, OPEN, OPEN_FIRST, OPEN_END, OPEN_KEYS, MEMORIES };
static const char *const memory_name[] = {
  "empty memory", "P END", "P END, at P", "P END Q", "P END Q, at P", "P END Q, GTO ..", "P END Q, Q on a key",
};
static void prepare(int m) {
  start();
  if (m == EMPTY) return;
  key_program("P", "1", true);
  if (m == CLOSED_FIRST) go_to("P");
  if (m <= CLOSED_FIRST) return;
  key_program("Q", "22", false);
  if (m == OPEN_FIRST) go_to("P");
  if (m == OPEN_END) go_to_end();
  if (m == OPEN_KEYS) { key(31); key(32); alpha("Q"); key(11); run(1); }   /* ASN "Q" to the first key */
}

static void read_cards(void) {
  for (int i = 0; i < CARDS; i++)
    for (int m = 0; m < MEMORIES; m++) {
      if (i > LAST && m != EMPTY && m != OPEN && m != OPEN_END) continue;
      snprintf(context, sizeof context, "%s into %s", card_name[i], memory_name[m]);
      static memory before, rom, ours;
      prepare(m);
      look(&before);
      if (m == OPEN_KEYS) CHECK(before.keys[0] || before.keys[1]);
      feed(&cards[i]);
      look(&rom);
      stop();
      /* An END is at most the one before the program: the card's own became .END. */
      CHECK(rom.count && (rom.word[rom.count - 1] & 0xb0) == 0x20);
      CHECK(memcmp(&before, &rom, sizeof rom));
      prepare(m);
      np_raw_info info;
      CHECK(np_hp41_read_card(a, cards[i].file, &info) && info.missing_registers == 0);
      run(0.5);
      look(&ours);
      CHECK(same(&rom, &ours));
      CHECK(np_hp41_programs(a, NULL, 0) == (m == EMPTY ? 1u : m == OPEN_END ? 3u : 2u));
      /* It is the program of the file, and Write Card gives the file back. */
      uint8_t want[512], got[512];
      FILE *f = fopen(cards[i].file, "rb");
      size_t n = f ? fread(want, 1, sizeof want, f) : 0;
      if (f) fclose(f);
      size_t last = np_hp41_programs(a, NULL, 0) - 1;
      CHECK(n > 3 && np_hp41_program_bytes(a, last, got, sizeof got) == n &&
            !memcmp(got + 2, want + 2, n - 5) && got[n - 1] == 0x0d);
      stop();
    }
}

/* The rules of the owner's handbook, pp. 14 to 20, as plain counts. */
static void handbook(void) {
  static const uint8_t p[] = {0xc0, 0, 0xf2, 0, 'P', 0x11, 0xc0, 0, 0x0d};
  np_program_info list[4];
  np_raw_info info;

  snprintf(context, sizeof context, "two cards");
  start();
  CHECK(!np_hp41_card_warning(a));
  CHECK(np_hp41_read_card(a, cards[LAST].file, &info));
  CHECK(np_hp41_card_warning(a));
  go_to_end();
  CHECK(!np_hp41_card_warning(a));
  CHECK(np_hp41_read_card(a, cards[WITH_END].file, &info));
  CHECK(np_hp41_card_warning(a));
  CHECK(np_hp41_programs(a, list, 4) == 2);
  CHECK(np_hp41_read_card(a, cards[WITH_END].file, &info));
  CHECK(np_hp41_programs(a, list, 4) == 2);
  CHECK(a->programs_read == 3);
  execute("X");
  CHECK(strstr(np_display_text(a), "345"));
  stop();

  snprintf(context, sizeof context, "no program on the card");
  start();
  key_program("Q", "22", false);
  static memory before, after;
  look(&before);
  CHECK(np_hp41_card_warning(a));
  CHECK(!np_hp41_read_card(a, kml, &info) && info.kind == NP_RAW_INVALID);
  CHECK(!np_hp41_read_card(a, "no-such-file.raw", &info) && info.kind == NP_RAW_INVALID);
  /* Damaged ones: an empty END and half a program, only an END, a whole program and part of the next. */
  static const struct { size_t length; uint8_t bytes[14]; } damaged[] = {
    {9, {0xc0, 0, 0x0d, 0xc0, 0, 0xf2, 0, 0x50, 0x11}}, {3, {0xc0, 0, 0x0d}},
    {12, {0xc0, 0, 0xf2, 0, 'P', 0x11, 0xc0, 0, 0x0d, 0xc0, 0, 0xf2}}};
  for (size_t i = 0; i < 3; i++) {
    char file[40];
    snprintf(file, sizeof file, "prgm-card-%s-damaged.raw", model);
    FILE *f = fopen(file, "wb");
    CHECK(f && fwrite(damaged[i].bytes, 1, damaged[i].length, f) == damaged[i].length);
    if (f) fclose(f);
    unsigned reads = a->programs_read;
    CHECK(!np_hp41_read_card(a, file, &info) && info.kind == NP_RAW_INVALID);
    CHECK(a->programs_read == reads);
    remove(file);
  }
  look(&after);
  CHECK(!memcmp(&before, &after, sizeof before));
  stop();

  snprintf(context, sizeof context, "Import keeps the END of its file");
  start();
  CHECK(np_hp41_import_raw_bytes(a, p, sizeof p));
  look(&after);
  CHECK(after.count == 2 && (after.word[1] >> 40 & 0xff) == 0x0d && (after.word[1] & 0xff) == 0x2d);
  stop();

  snprintf(context, sizeof context, "room");
  start();
  char filler_file[40];
  snprintf(filler_file, sizeof filler_file, "prgm-card-%s-filler.raw", model);
  static uint8_t filler[8192] = {0xc0, 0, 0xf2, 0, 'P'};
  np_hp41_room room;
  CHECK(np_hp41_room_for(a, 0, &room));
  memset(filler + 5, 0x40, room.room - 8);
  memcpy(filler + room.room - 3, "\xc0\x00\x0d", 3);
  CHECK(np_hp41_import_raw_bytes(a, filler, room.room));
  look(&before);
  CHECK(!np_hp41_read_card(a, cards[TRACKS].file, &info) && info.missing_registers > 0);
  look(&after);
  CHECK(!memcmp(&before, &after, sizeof before));
  stop();
  start();                               /* the open program makes room for the card */
  FILE *f = fopen(filler_file, "wb");
  CHECK(f && fwrite(filler, 1, room.room, f) == (size_t)room.room);
  if (f) fclose(f);
  CHECK(np_hp41_read_card(a, filler_file, &info));
  CHECK(np_hp41_read_card(a, cards[TRACKS].file, &info));
  CHECK(np_hp41_programs(a, list, 4) == 1 && !strcmp(list[0].name, "X"));
  remove(filler_file);
  stop();

  snprintf(context, sizeof context, "RSUB");
  start();
  key_program("P", "1", true);
  key_program("Q", "22", false);
  execute("RSUB");                       /* at the last program: after it */
  feed(&cards[WITH_END]);
  CHECK(np_hp41_programs(a, NULL, 0) == 3);
  go_to("P");
  execute("RSUB");                       /* elsewhere: in its place */
  feed(&cards[WITH_END]);
  CHECK(np_hp41_programs(a, NULL, 0) == 3);
  stop();

  snprintf(context, sizeof context, "RSUB in the last program");
  start();
  program_mode(); label("S"); execute("RSUB"); text("9"); program_mode();
  go_to("S"); key(84); run(2);
  CHECK(strstr(np_display_text(a), "CARD"));
  feed(&cards[WITH_END]);
  CHECK(np_hp41_programs(a, list, 4) == 2 && !strcmp(list[0].name, "S"));
  CHECK(strstr(np_display_text(a), "9."));
  go_to("S"); key(84); run(2);           /* Read Card, too, never takes a running program */
  CHECK(strstr(np_display_text(a), "CARD"));
  CHECK(!np_hp41_card_warning(a));
  CHECK(np_hp41_read_card(a, cards[WITH_END].file, &info) && np_hp41_has_global_label(a, "S"));
  stop();
  start();
  program_mode(); label("S"); execute("RSUB"); text("9"); program_mode();
  go_to("S"); key(84); run(2);
  CHECK(np_hp41_read_card(a, cards[WITH_END].file, &info) && np_hp41_has_global_label(a, "S"));
  stop();

  snprintf(context, sizeof context, "MRG");
  start();
  key_program("P", "1", true);
  key_program("Q", "22", false);
  execute("MRG");
  feed(&cards[WITH_END]);
  CHECK(np_hp41_programs(a, list, 4) == 2 && !strcmp(list[1].name, "Q") && np_hp41_has_global_label(a, "X"));
  go_to("P");
  execute("MRG");
  CHECK(strstr(np_display_text(a), "MRG ERR"));
  stop();

  snprintf(context, sizeof context, "PRGM mode");
  start();
  key_program("Q", "22", false);
  look(&before);
  program_mode();
  feed(&cards[WITH_END]);                /* the ROM wants to write, and this card is clipped */
  look(&after);
  CHECK(!memcmp(before.word, after.word, sizeof before.word));
  stop();
}

int main(int argc, char **argv) {
  if (argc != 3) return 2;
  kml = argv[1];
  reader = argv[2];
  start();
  snprintf(model, sizeof model, "%s", a->kml->model);
  stop();
  make_cards();
  if (!failures) {
    read_cards();
    handbook();
  }
  for (int i = 0; i < CARDS; i++) remove(cards[i].file);
  printf("%s: %d checks, %d failures\n", failures ? "FAIL" : "PASS", checks, failures);
  return failures != 0;
}
