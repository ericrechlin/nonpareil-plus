/* SPDX-License-Identifier: GPL-2.0-or-later */
/* The Program Library's capacity verdict for HP-41 RAW programs (it
   replaced the 0.66 filter, which hid every program the calculator could not hold).

   np-program-library-memory-test CALCULATORS MANIFEST

   For a 41C with 0 to 4 HP 82106A memory modules, a 41CV and a 41CX:
   - as it powers on, and at every SIZE a book's example sets, np_hp41_room_for reports that
     SIZE and, on an empty calculator, leaves exactly 7 * (registers - SIZE - 1) bytes;
   - every RAW program's verdict (np_program_library_capacity, against the room the calculator
     has now) equals the import's own (np_hp41_raw_probe: no register missing), at SIZE 000 and
     at the SIZE its own example sets; one it lacks names exactly the bytes missing, and says
     whether a smaller SIZE or removing programs could free them (then which SIZE would do), or
     nothing on this HP-41 could;
   - the default library lists every HP-41 program on every HP-41, each with its verdict: none
     is hidden, and each one the calculator lacks carries the row tag and the reason.

   Then, loading: on a bare 41C, one it lacks is refused before anything changes, with the room,
     the SIZE and the program list as they were; one that fits is imported and takes the
     registers the placement counts; with it in, programs that fitted before are refused, and a
     larger SIZE refuses more. On a 41CV as it powers on (SIZE 273), a program the memory holds
     but the SIZE does not is said to need the bytes, names the SIZE that frees them, and loads
     once it is set. A program that fits while its example's SIZE would not is still offered as
     fitting, with that said in its reason. Other models claim nothing they cannot measure. */
#include "program_library.h"
#include "firmware.h"
#include "arch.h"
#include "hp41_ports.h"
#include "hp41_program.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

static int failures;
#define CHECK(cond, ...) do { if (!(cond)) { bool shown = failures++ < 40; if (shown) { printf("FAIL "); printf(__VA_ARGS__); printf("\n"); } } } while (0)

static np_app *a;
static double rate;
static void run(double seconds) { sim_advance(a->sim, (uint64_t)(seconds * rate)); }
static void key(int k) { sim_key(a->sim, k, true); sim_advance(a->sim, 1000); sim_key(a->sim, k, false); sim_advance(a->sim, 5000); }
static void text(const char *s) {
  for (; *s; s++) { np_key(a, *s, true); sim_advance(a->sim, 1000); np_key(a, *s, false); sim_advance(a->sim, 5000); }
}
static void alpha(const char *s) { key(4); text(s); key(4); }
static void set_size(unsigned size) {
  char three[8];
  snprintf(three, sizeof three, "%03u", size);
  key(32); alpha("size"); run(0.3); text(three); run(2);
}
static int registers_for(int bytes) { return bytes > 0 ? (bytes + 6) / 7 : 0; }
static size_t occurrences(const char *text, const char *part) {
  size_t n = 0;
  for (const char *p = text; (p = strstr(p, part)); p += strlen(part)) n++;
  return n;
}
static bool raw_entry(const np_program_entry *e) { return np_program_entry_hp41(e); }
/* The HP-41's program memory as it is; the test fails if it cannot be read. */
static np_hp41_room memory(void) {
  np_hp41_room m = {-1, -1, -1, -1};
  np_hp41_room_for(a, 0, &m);
  return m;
}

static np_app *open_model(const char *calc, const char *model, int modules) {
  char path[4096];
  snprintf(path, sizeof path, "%s/%s/%s.kml", calc, model, model);
  np_app *app = np_open(path);
  if (!app) return NULL;
  a = app;
  rate = calcdef_get_clock_frequency(sim_get_calcdef(app->sim)) /
         get_arch_info(calcdef_get_arch(sim_get_calcdef(app->sim)))->word_length;
  np_set_speed(app, 1);
  run(1); key(44); run(0.5);                    /* ON, clear MEMORY LOST */
  for (int p = 1; p <= modules; p++) {
    char mod[4096] = "", why[600];
    for (unsigned i = 0; i < np_standard_module_count; i++)
      if (!strcmp(np_standard_modules[i].part, "82106A")) snprintf(mod, sizeof mod, "%s/modules/%s", calc, np_standard_modules[i].file);
    if (!np_module_install(app, mod, p, why, sizeof why)) { CHECK(0, "82106A into port %d: %s", p, why); np_close(app); return NULL; }
  }
  return app;
}

/* The program list as the HP-41 catalog shows it, with the room and SIZE, as one text. */
static void memory_state(char *out, size_t size) {
  np_program_info items[128];
  size_t n = np_hp41_programs(a, items, 128), used = 0;
  np_hp41_room m = memory();
  for (size_t i = 0; i < n && used < size; i++)
    used += (size_t)snprintf(out + used, size - used, "%s:%zu;", items[i].name, items[i].bytes);
  snprintf(out + used, size - used, "|%zu programs|room %d|SIZE %d", n, m.room, m.size);
}

/* One RAW program's verdict against the import's own, at the SIZE the calculator has now. */
static void verdict(const np_program_library *lib, size_t i, const char *what) {
  const np_program_entry *e = np_program_library_entry(lib, i);
  np_program_capacity cap;
  np_program_library_capacity(lib, i, a, &cap);
  np_hp41_room m = memory();
  char path[4096];
  np_raw_info info;
  if (!np_program_library_path(lib, i, path, sizeof path) || !np_hp41_raw_probe(a, path, &info)) return;
  bool importer = info.missing_registers == 0;
  CHECK(cap.unit == NP_LIB_BYTES && cap.need == (int)e->bytes && cap.room == m.room &&
        (cap.lacking == 0) == importer && (cap.lacking <= 0 || cap.lacking == (int)e->bytes - m.room),
      "%s: %s / %s (%u bytes): capacity says lacking %d of %d in %d, the import %s",
      what, np_program_library_book(lib, e->book)->id, e->title, e->bytes, cap.lacking, cap.need, cap.room,
      importer ? "fits" : "does not fit");
  CHECK((cap.lacking > 0) == (cap.row[0] != 0) &&
        (cap.lacking > 0) == (strncmp(cap.text, "Not enough program memory:", 26) == 0),
      "%s: %s: tag \"%s\" and text \"%.60s\" disagree with lacking %d", what, e->title, cap.row, cap.text, cap.lacking);
  if (cap.lacking <= 0) return;
  bool fourty_one_c = !strcmp(np_firmware_listing_model(a), "41c"), beyond = (int)e->bytes > m.most;
  char row[48], sentence[72];
  int registers = registers_for(cap.lacking);
  snprintf(row, sizeof row, "needs %d more bytes", cap.lacking);
  snprintf(sentence, sizeof sentence, "Needs %d more bytes (%d registers)", cap.lacking, registers);
  CHECK(!strcmp(cap.row, row) && strstr(cap.text, sentence), "%s: %s: row \"%s\", text \"%.200s\"", what, e->title, cap.row, cap.text);
  CHECK(strlen(cap.text) < 256, "%s: %s: the reason is %zu characters, over a report message", what, e->title, strlen(cap.text));
  if (beyond) {
    /* Beyond what this HP-41's memory holds: say what freeing could give, and what would. */
    char most[64], freable[80];
    snprintf(most, sizeof most, "%d free at most (SIZE 000)", m.most);
    snprintf(freable, sizeof freable, "; a smaller SIZE or removed programs could free up to %d bytes.", m.most - m.room);
    CHECK(strstr(cap.text, most) && ((m.most > m.room) == (strstr(cap.text, freable) != NULL)) &&
          ((m.most == m.room) == (strstr(cap.text, ", beyond what SIZE or other programs hold.") != NULL)) &&
          (strstr(cap.text, "82106A") != NULL) == fourty_one_c && (strstr(cap.text, "Plug HP 82106A") != NULL) == fourty_one_c &&
          (strstr(cap.text, "This HP-41 takes no more memory modules.") != NULL) == !fourty_one_c &&
          !strstr(cap.text, "load again"),
          "%s: %s: beyond the memory: \"%.260s\"", what, e->title, cap.text);
  } else {
    /* The memory holds it; only the allocation is short: a smaller SIZE (the largest that leaves
       room), or removing programs when there are any, frees the bytes. */
    int target = m.size - registers;
    char set[48];
    snprintf(set, sizeof set, " Set SIZE %03d or smaller", target);
    bool programs = m.most - m.room > 7 * m.size;
    CHECK((target >= 0) == (strstr(cap.text, set) != NULL) && (programs == (strstr(cap.text, "remove unused programs") != NULL)) &&
          (target < 0 || strstr(cap.text, "load again")) && (target >= 0 || strstr(cap.text, "Remove unused programs")) &&
          !strstr(cap.text, "82106A") && !strstr(cap.text, "free at most"),
          "%s: %s: allocation short (SIZE %d, target %d, programs %d): \"%.260s\"", what, e->title, m.size, target, programs,
          cap.text);
  }
}

int main(int argc, char **argv) {
  if (argc < 3) return 2;
  np_program_library *lib = np_program_library_open(argv[2]);
  if (!lib) { printf("FAIL cannot open %s\n", argv[2]); return 1; }
  size_t count = np_program_library_count(lib), raws = 0, raw_books = 0;
  for (size_t b = 0; b < np_program_library_books(lib); b++) {
    bool any = false;
    for (size_t i = 0; i < count; i++) any |= np_program_library_entry(lib, i)->book == b && raw_entry(np_program_library_entry(lib, i));
    raw_books += any;
  }
  for (size_t i = 0; i < count; i++) raws += raw_entry(np_program_library_entry(lib, i));
  CHECK(raws > 0 && raw_books > 0, "no HP-41 books in the library");

  static const struct { const char *model; int modules; int registers; } cfg[] = {
    {"41c", 0, 64}, {"41c", 1, 128}, {"41c", 2, 192}, {"41c", 3, 256}, {"41c", 4, 320}, {"41cv", 0, 320}, {"41cx", 0, 320}};
  for (unsigned c = 0; c < sizeof cfg / sizeof cfg[0]; c++) {
    np_app *app = open_model(argv[1], cfg[c].model, cfg[c].modules);
    CHECK(app, "cannot open %s +%d", cfg[c].model, cfg[c].modules);
    if (!app) continue;
    char what[32];
    snprintf(what, sizeof what, "%s +%d", cfg[c].model, cfg[c].modules);
    int registers = cfg[c].registers;

    /* SIZE 000: the registers and the room, then every program's verdict on an empty calculator. */
    set_size(0);
    np_hp41_room empty = memory();
    CHECK(empty.size == 0 && empty.room == 7 * (registers - 1) && empty.most == empty.room,
          "%s SIZE 000: %d registers for data, room %d, at most %d", what, empty.size, empty.room, empty.most);
    size_t fitting = 0;
    for (size_t i = 0; i < count; i++) {
      if (!raw_entry(np_program_library_entry(lib, i))) continue;
      np_program_capacity cap;
      np_program_library_capacity(lib, i, app, &cap);
      fitting += cap.lacking == 0;
      verdict(lib, i, what);
    }
    /* Every SIZE some example sets: the registers and the room there, then each program whose
       example sets it: its verdict at that SIZE. */
    unsigned done[512] = {0}, ndone = 0, checked = 0;
    for (size_t i = 0; i < count && ndone < 512; i++) {
      const np_program_entry *e = np_program_library_entry(lib, i);
      unsigned size = (unsigned)atoi(e->size);
      if (!raw_entry(e) || !size || size >= (unsigned)registers) continue;
      bool again = false;
      for (unsigned k = 0; k < ndone; k++) again |= done[k] == size;
      if (!again) done[ndone++] = size;
    }
    for (unsigned k = 0; k < ndone; k++) {
      set_size(done[k]);
      np_hp41_room m = memory();
      CHECK(m.size == (int)done[k] && m.room == 7 * (registers - (int)done[k] - 1) && m.most == empty.most,
            "%s SIZE %03u: %d registers for data, room %d bytes; expected %d and %d", what, done[k], m.size, m.room,
            done[k], 7 * (registers - (int)done[k] - 1));
      for (size_t i = 0; i < count; i++) {
        const np_program_entry *e = np_program_library_entry(lib, i);
        if (!raw_entry(e) || (unsigned)atoi(e->size) != done[k]) continue;
        verdict(lib, i, what);
        checked++;
      }
    }
    set_size(0);

    /* The library every frontend lists: every HP-41 program on this HP-41, with its verdict. */
    char *json = np_program_library_json(lib, app, false);
    char model[32], tag[48];
    snprintf(model, sizeof model, "\"model\":\"%s\"", cfg[c].model);
    snprintf(tag, sizeof tag, "\"row\":\"needs ");
    size_t wanted = 0;
    for (size_t i = 0; i < count; i++) {
      if (!raw_entry(np_program_library_entry(lib, i))) continue;
      np_program_capacity cap;
      np_program_library_capacity(lib, i, app, &cap);
      wanted += cap.lacking > 0;
    }
    CHECK(json && strstr(json, model) && occurrences(json, "\"format\":\"hp41\"") == raws &&
          occurrences(json, "\"format\":\"listing\"") == 0 && occurrences(json, tag) == wanted &&
          occurrences(json, "\"room\":") == raws && !strstr(json, "\"empty\""),
          "%s: the default JSON lists %zu HP-41 programs and %zu listings, %zu tagged of %zu lacking",
          what, json ? occurrences(json, "\"format\":\"hp41\"") : 0, json ? occurrences(json, "\"format\":\"listing\"") : 0,
          json ? occurrences(json, tag) : 0, wanted);
    for (size_t b = 0; json && b < np_program_library_books(lib); b++) {
      const np_program_book *bk = np_program_library_book(lib, b);
      bool any = false;
      for (size_t i = 0; i < count; i++) any |= np_program_library_entry(lib, i)->book == b && raw_entry(np_program_library_entry(lib, i));
      char id[80];
      snprintf(id, sizeof id, "\"id\":\"%s\"", bk->id);
      CHECK(!any || strstr(json, id), "%s: book %s is missing from the default JSON", what, bk->id);
    }
    free(json);
    printf("%s: %d registers (%d bytes of program memory at most); %zu of %zu HP-41 programs in %zu books fit at SIZE 000; every verdict agrees with the import (%u more at their example's SIZE)\n",
           what, registers, empty.most, fitting, raws, raw_books, checked);
    np_close(app);
  }

  /* ---- A 41CV as it powers on: SIZE 273 leaves 322 bytes, the memory holds every book program ---- */
  a = open_model(argv[1], "41cv", 0);
  CHECK(a, "cannot open 41cv");
  if (a) {
    np_app *app = a;
    np_hp41_room power = memory();
    size_t lacking = 0, pick = count;
    for (size_t i = 0; i < count; i++) {
      const np_program_entry *e = np_program_library_entry(lib, i);
      if (!raw_entry(e)) continue;
      np_program_capacity cap;
      np_program_library_capacity(lib, i, app, &cap);
      CHECK(cap.lacking == ((int)e->bytes > power.room ? (int)e->bytes - power.room : 0) &&
            (cap.lacking <= 0 || strstr(cap.text, ". Set SIZE ") != NULL),
            "%s at power-on: lacking %d, \"%.200s\"", e->title, cap.lacking, cap.text);
      lacking += cap.lacking > 0;
      /* A program the power-on SIZE does not hold: the reason names the SIZE that frees it. */
      if (cap.lacking > 0 && pick == count && strstr(cap.text, "or smaller and load again.")) pick = i;
    }
    CHECK(power.size == 273 && power.room == 322 && power.most == 7 * 319 && lacking > 0 && lacking < raws && pick < count,
          "41CV at power-on: SIZE %d, room %d, at most %d; %zu of %zu programs lack bytes", power.size, power.room, power.most,
          lacking, raws);
    if (pick < count) {
      const np_program_entry *e = np_program_library_entry(lib, pick);
      np_program_capacity cap;
      np_program_library_capacity(lib, pick, app, &cap);
      char want[224];
      int target = 273 - registers_for(cap.lacking);
      snprintf(want, sizeof want,
               "Not enough program memory: %u bytes, 322 free at SIZE 273. Needs %d more bytes (%d registers). "
               "Set SIZE %03d or smaller and load again.", e->bytes, cap.lacking, registers_for(cap.lacking), target);
      CHECK(!strcmp(cap.text, want), "41CV at power-on, %s: \"%.200s\"", e->title, cap.text);
      np_program_capacity again;
      set_size((unsigned)target);
      np_program_library_capacity(lib, pick, app, &again);
      CHECK(again.lacking == 0 && again.room >= (int)e->bytes, "41CV at SIZE %d: the program still lacks %d bytes", target, again.lacking);
      set_size(273);
      static np_prog_report r;
      int status = np_program_library_load(app, lib, pick, false, &r);
      CHECK(status != NP_PROG_OK && !strcmp(r.message, cap.text) && memory().room == 322,
            "41CV at power-on: %s: status %d \"%s\"", e->title, status, r.message);
      /* At the SIZE it names, the program fits and imports. */
      set_size((unsigned)(273 - registers_for(cap.lacking)));
      np_program_capacity after;
      np_program_library_capacity(lib, pick, app, &after);
      status = np_program_library_load(app, lib, pick, false, &r);
      CHECK(after.lacking == 0 && after.room >= (int)e->bytes && status == NP_PROG_OK,
            "41CV at SIZE %d: lacking %d, room %d; import status %d \"%s\"", memory().size, after.lacking, after.room, status, r.message);
      printf("a 41CV powers on with SIZE 273 (%d bytes for programs): %zu of %zu programs need more; \"%s\": %s It imports at SIZE %d.\n",
             power.room, lacking, raws, e->title, cap.text, memory().size);
    }
    np_close(app);
  }

  /* ---- Loading on a bare 41C -------------------------------------------------------- */
  a = open_model(argv[1], "41c", 0);
  CHECK(a, "cannot open 41c +0");
  if (a) {
    np_app *app = a;
    size_t biggest = count, largest_fitting = count;
    set_size(0);
    for (size_t i = 0; i < count; i++) {
      const np_program_entry *e = np_program_library_entry(lib, i);
      np_program_capacity cap;
      if (!raw_entry(e)) continue;
      np_program_library_capacity(lib, i, app, &cap);
      if (biggest == count || e->bytes > np_program_library_entry(lib, biggest)->bytes) biggest = i;
      if (cap.lacking == 0 && (largest_fitting == count || e->bytes > np_program_library_entry(lib, largest_fitting)->bytes))
        largest_fitting = i;
    }
    np_program_capacity big;
    np_program_library_capacity(lib, biggest, app, &big);
    CHECK(big.lacking > 0 && largest_fitting < count, "a bare 41C lacks the biggest program (%u bytes) and fits another",
          np_program_library_entry(lib, biggest)->bytes);
    int room0 = memory().room, programs0 = (int)np_hp41_programs(app, NULL, 0);
    char before[16384], after[16384];
    static np_prog_report r;
    static np_program_capacity state[8192];
    size_t states = 0;
    for (size_t i = 0; i < count; i++)
      if (raw_entry(np_program_library_entry(lib, i))) np_program_library_capacity(lib, i, app, &state[states++]);

    /* A larger SIZE leaves less: ten data registers cost 70 bytes, and what the biggest program
       lacks grows by them. */
    set_size(10);
    np_program_capacity at10;
    np_program_library_capacity(lib, biggest, app, &at10);
    np_hp41_room m10 = memory();
    CHECK(m10.size == 10 && at10.room == room0 - 70 && at10.lacking == big.lacking + 70 && at10.room == m10.room,
          "SIZE 010 on an empty 41C: room %d then %d; the biggest program lacks %d then %d of %d bytes", room0,
          at10.room, big.lacking, at10.lacking, at10.need);
    set_size(0);
    m10 = memory();
    CHECK(m10.size == 0 && m10.room == room0, "back at SIZE 000: room %d", m10.room);

    /* Too large: refused with its reason; room, SIZE and the program list are as they were. */
    memory_state(before, sizeof before);
    int status = np_program_library_load(app, lib, biggest, false, &r);
    memory_state(after, sizeof after);
    CHECK(status != NP_PROG_OK && !strcmp(r.message, big.text) && !strcmp(before, after),
          "too large on a 41C: status %d, \"%s\"; the calculator %s", status, r.message,
          strcmp(before, after) ? "changed" : "unchanged");

    /* The largest one that fits: imported; it takes the registers the placement counts. */
    const np_program_entry *fit = np_program_library_entry(lib, largest_fitting);
    np_hp41_room place = memory();
    np_hp41_room_for(app, (int)fit->bytes, &place);
    status = np_program_library_load(app, lib, largest_fitting, false, &r);
    np_hp41_room m1 = memory();
    int programs1 = (int)np_hp41_programs(app, NULL, 0);
    CHECK(status == NP_PROG_OK && place.room == room0 && m1.room == room0 - 7 * place.taken && place.taken > 0 &&
          m1.size == 0 && programs1 == programs0 + 1,
          "imported %s (%u bytes): status %d \"%s\"; room %d then %d (%d registers); %d programs then %d", fit->title,
          fit->bytes, status, r.message, room0, m1.room, place.taken, programs0, programs1);

    /* With it in, programs that fitted before are now too large: refused the same way. */
    size_t flipped = 0, first_flipped = count, n = 0;
    for (size_t i = 0; i < count; i++) {
      const np_program_entry *e = np_program_library_entry(lib, i);
      if (!raw_entry(e)) continue;
      np_program_capacity cap;
      np_program_library_capacity(lib, i, app, &cap);
      if (state[n++].lacking == 0 && cap.lacking > 0) {
        flipped++;
        if (first_flipped == count) first_flipped = i;
      }
      CHECK((cap.lacking > 0) == ((int)e->bytes > m1.room) && cap.room == m1.room &&
            cap.lacking == (cap.lacking > 0 ? (int)e->bytes - m1.room : 0),
            "with %s in: %s: lacking %d of %d bytes in room %d", fit->title, e->title, cap.lacking, cap.need, cap.room);
    }
    CHECK(flipped > 0 && first_flipped < count, "no program stopped fitting once %s (%u bytes) is in", fit->title, fit->bytes);
    if (first_flipped < count) {
      np_program_capacity cap;
      np_program_library_capacity(lib, first_flipped, app, &cap);
      memory_state(before, sizeof before);
      status = np_program_library_load(app, lib, first_flipped, false, &r);
      memory_state(after, sizeof after);
      CHECK(status != NP_PROG_OK && !strcmp(r.message, cap.text) && !strcmp(before, after),
            "too large with a program in: status %d \"%s\"; the calculator %s", status, r.message,
            strcmp(before, after) ? "changed" : "unchanged");
    }
    printf("a bare 41C: the biggest program refused unchanged (\"%s\"); %s (%u bytes) imported, room %d then %d; %zu programs that fitted are now refused\n",
           big.text, fit->title, fit->bytes, room0, m1.room, flipped);
    np_close(app);
  }

  /* ---- A program that fits while its example's SIZE would not ---------------------- */
  a = open_model(argv[1], "41c", 0);
  if (a) {
    np_app *app = a;
    set_size(0);
    np_hp41_room m = memory();
    size_t noted = 0, example = count;
    for (size_t i = 0; i < count; i++) {
      const np_program_entry *e = np_program_library_entry(lib, i);
      if (!raw_entry(e)) continue;
      np_program_capacity cap;
      np_program_library_capacity(lib, i, app, &cap);
      np_hp41_room place = m;
      np_hp41_room_for(app, (int)e->bytes, &place);
      int left = m.room / 7 - place.taken + m.size;
      int want = cap.lacking == 0 && *e->size ? atoi(e->size) - left : 0;
      CHECK(cap.size_lacking == (want > 0 ? want : 0) && (cap.size_lacking <= 0) == (strncmp(cap.text, "Fits now", 8) != 0) &&
            (cap.size_lacking > 0 || !*cap.text || cap.lacking > 0),
            "%s: size_lacking %d, expected %d; text \"%.60s\"", e->title, cap.size_lacking, want, cap.text);
      if (cap.size_lacking > 0) {
        noted++;
        if (example == count) example = i;
        char sentence[224];
        snprintf(sentence, sizeof sentence, "Fits now (%d bytes free). Its example sets SIZE %s, which needs %d more register%s than the "
                 "program would leave (SIZE %03d at most): the example may not run as printed.",
                 m.room, e->size, cap.size_lacking, cap.size_lacking == 1 ? "" : "s", left);
        CHECK(!*cap.row && !strcmp(cap.text, sentence), "%s: \"%.220s\"", e->title, cap.text);
      }
    }
    CHECK(noted > 0, "no HP-41 program on a bare 41C fits while its example's SIZE does not");
    if (example < count) {
      /* It is offered as fitting, and it does import: only the example's SIZE is in question. */
      const np_program_entry *e = np_program_library_entry(lib, example);
      np_hp41_room place = m;
      np_hp41_room_for(app, (int)e->bytes, &place);
      static np_prog_report r;
      int status = np_program_library_load(app, lib, example, false, &r);
      np_hp41_room after = memory();
      CHECK(status == NP_PROG_OK && after.room == place.room - 7 * place.taken,
            "%s (%u bytes, SIZE %s) imports on a bare 41C although its example's SIZE does not fit: status %d \"%s\"; room %d then %d, %d registers",
            e->title, e->bytes, e->size, status, r.message, m.room, after.room, place.taken);
    }
    np_close(app);
  }

  /* ---- No calculator, and models without a measurable room -------------------------- */
  char *json = np_program_library_json(lib, NULL, false);
  CHECK(json && !strcmp(json, "{\"model\":\"\",\"books\":[]}"), "no calculator: %s", json ? json : "(null)");
  free(json);
  json = np_program_library_json(lib, NULL, true);
  CHECK(json && occurrences(json, "\"room\":-1,\"lacking\":-1,\"row\":\"\",\"capacity\":\"\"") == count,
        "no calculator, every model: %zu of %zu entries unmeasured",
        json ? occurrences(json, "\"room\":-1,\"lacking\":-1,\"row\":\"\",\"capacity\":\"\"") : 0, count);
  free(json);
  static const struct { const char *model; bool fixed; } models[] = {{"19c", true}, {"15c", false}, {"34c", false}};
  for (unsigned m = 0; m < sizeof models / sizeof models[m]; m++) {
    np_app *app = open_model(argv[1], models[m].model, 0);
    CHECK(app, "cannot open %s", models[m].model);
    if (!app) continue;
    np_program_capacity cap;
    size_t own = 0;
    for (size_t i = 0; i < count; i++) {
      const np_program_entry *e = np_program_library_entry(lib, i);
      np_program_library_capacity(lib, i, app, &cap);
      if (!np_program_library_offers(lib, i, models[m].model)) {
        CHECK(cap.unit == NP_LIB_UNMEASURED && cap.room == -1 && cap.lacking == -1 && !*cap.text,
              "%s is offered %s (%s): capacity claims unit %d, room %d", models[m].model, e->title, e->format, cap.unit, cap.room);
      } else if (raw_entry(e)) {
        CHECK(false, "%s: a RAW program is offered on a %s", models[m].model, models[m].model);
      } else {
        own++;
        /* A fixed program memory counts steps; shared memory claims nothing. */
        int max = np_program_max_steps(models[m].model);
        CHECK(models[m].fixed ? (cap.unit == NP_LIB_STEPS && cap.room == max && cap.lacking == 0 && !*cap.text)
                              : (cap.unit == NP_LIB_UNMEASURED && cap.lacking == -1 && !*cap.text),
              "%s: own listing %s (%u steps): unit %d, room %d, lacking %d", models[m].model, e->title, e->steps,
              cap.unit, cap.room, cap.lacking);
      }
    }
    CHECK(own > 0, "%s has no listings of its own", models[m].model);
    json = np_program_library_json(lib, app, false);
    CHECK(json && occurrences(json, "\"index\":") == own && !strstr(json, "\"format\":\"hp41\"") && !strstr(json, "\"row\":\"needs "),
          "%s: the default JSON lists %zu entries, %zu of its own", models[m].model,
          json ? occurrences(json, "\"index\":") : 0, own);
    free(json);
    np_close(app);
  }
  np_program_library_close(lib);
  printf("%s\n", failures ? "FAILED" : "ok");
  return failures ? 1 : 0;
}
