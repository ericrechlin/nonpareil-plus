/* SPDX-License-Identifier: GPL-2.0-or-later */
#include "app.h"
#include "card_library.h"
#include "hp65_card.h"
#include "program_translate.h"
#include <stdio.h>
#include <string.h>

typedef struct {
  const char *name;
  np_program *program;
  bool found;
} command_lookup;

static bool add_command(const char *name, const np_prog_step *steps, int count, void *data) {
  command_lookup *lookup = data;
  if (strcmp(name, lookup->name)) return true;
  for (int i = 0; i < count; i++) {
    int index = lookup->program->count++;
    lookup->program->step[index] = steps[i];
    lookup->program->step[index].line = index + 1;
  }
  lookup->found = true;
  return false;
}

static bool listing(np_program *program, const char *text) {
  char names[512];
  snprintf(names, sizeof names, "%s", text);
  strcpy(program->model, "65");
  for (char *name = strtok(names, " "); name; name = strtok(NULL, " ")) {
    command_lookup lookup = {name, program, false};
    np_program_visit_commands("65", add_command, &lookup);
    if (!lookup.found) {
      fprintf(stderr, "Unrecognized fixture command %s\n", name);
      return false;
    }
  }
  return true;
}

static bool load65(np_app *app, const np_program *program) {
  char text[4096], error[256];
  int at = snprintf(text, sizeof text, "PROG %d\n", program->count);
  for (int i = 0; i < program->count; i++) {
    const np_prog_step *step = &program->step[i];
    at += snprintf(text + at, sizeof text - (size_t)at, "%s%s%s\n", step->code[0],
                   step->count == 2 ? " " : "", step->count == 2 ? step->code[1] : "");
  }
  if (np_hp65_import_text(app, text, error, sizeof error)) return true;
  fprintf(stderr, "%s\n", error);
  return false;
}

static uint64_t cpu(np_app *app, const char *name) {
  chip_t *chip = sim_get_next_chip(app->sim, NULL);
  uint64_t value = 0;
  int reg = sim_find_register(app->sim, chip, (char *)name);
  if (reg >= 0) sim_read_register(app->sim, chip, reg, 0, &value);
  return value;
}

static uint64_t ram(np_app *app, int address) {
  uint64_t value = 0;
  sim_read_ram(app->sim, address, &value);
  return value;
}

static bool card_confirmation(const char *model, const char *kml) {
  const char path[] = "translation-owned.prog";
  FILE *file = fopen(path, "wb");
  if (!file) return false;
  bool written = fputs("PROG 2\n01\n24\n", file) >= 0;
  if (fclose(file)) written = false;
  np_card_library *library = np_card_library_create("translation-test.xml", "test", "Test cards");
  const np_card_entry entry = {
    .kind=NP_CARD_HP65_PROG, .pac="test", .card="one", .file="translation-owned.prog", .title="One",
    .provenance="Translation confirmation fixture",
  };
  np_app *app = np_open_for_keyboard(kml);
  char ticket[NP_CARD_TRANSLATION_TICKET], message[384] = "";
  bool ok = written && app && library && np_card_library_add(library, &entry);
  if (ok) {
    char script[32];
    snprintf(script, sizeof script, "model: %s\nkeys: R/S\n", model);
    sim_advance(app->sim, 100000);
    char radians[40];
    snprintf(radians, sizeof radians, "model: %s\nkeys: %s\n", model,
             !strcmp(model, "67") ? "#35 #42" : "#16 #-22");
    uint64_t before = ram(app, 0x10), changed = before ^ 1;
    ok = np_script_run(app, radians, NULL) == NP_PROG_OK && (cpu(app, "s") & 1) &&
         np_card_translation_offer(app, library, 0, false, ticket, message, sizeof message) &&
         strstr(message, "has not been checked") && ram(app, 0x10) == before &&
         sim_write_ram(app->sim, 0x10, &changed) &&
         !np_card_translation_load(app, library, 0, false, ticket, message, sizeof message) &&
         strstr(message, "program memory changed") && ram(app, 0x10) == changed &&
         sim_write_ram(app->sim, 0x10, &before) &&
         np_card_translation_load(app, library, 0, false, ticket, message, sizeof message) &&
         (cpu(app, "s") & 1) &&
         np_script_run(app, script, NULL) == NP_PROG_OK;
    if (ok) {
      sim_advance(app->sim, 100000);
      ok = cpu(app, "c") == UINT64_C(0x01000000000000);
    }
  }
  if (!ok) fprintf(stderr, "HP-%s card translation confirmation failed: %s\n", model, message);
  if (app) np_close(app);
  np_card_library_close(library);
  remove(path);
  return ok;
}

typedef struct {
  uint64_t stack[5], registers[9];
  unsigned flags, stop, display_digits;
} result;

static bool snapshot(np_app *app, bool hp65, result *out) {
  if (hp65) {
    /* Wait for the Classic display loop just before it swaps X into M.
       C changes during display formatting, even when the ROM is idle. */
    addr_t pc;
    int ticks = 0;
    while (sim_current_pc(app->sim, &pc) && pc != 00534 && ticks < 4096) {
      sim_advance(app->sim, 1);
      ticks++;
    }
    if (ticks == 4096) return false;
  }
  out->stack[0] = cpu(app, "c");
  out->stack[1] = cpu(app, hp65 ? "d" : "y");
  out->stack[2] = cpu(app, hp65 ? "e" : "z");
  out->stack[3] = cpu(app, hp65 ? "f" : "t");
  out->stack[4] = hp65 ? ram(app, 0) : cpu(app, "m2");
  for (int i = 1; i <= 9; i++) out->registers[i - 1] = ram(app, hp65 ? 10*i : i);
  uint64_t flags = hp65 ? cpu(app, "hp65_flags") : ram(app, 0x3e);
  out->flags = hp65 ? ((flags >> 4) & 1) | ((flags >> 5) & 2)
                    : ((flags >> 8) & 1) | ((flags >> 11) & 2);
  out->display_digits = (unsigned)(flags >> 24) & 15;
  out->stop = sim_program_position_now(app->sim).number;
  return true;
}

static bool run(const char *path, const np_program *program, const char *const *keys,
                result *out, bool preserve_extra, bool r8_index) {
  np_app *app = np_open_for_keyboard(path);
  if (!app) return false;
  bool hp65 = !strcmp(program->model, "65");
  sim_advance(app->sim, 100000);
  np_prog_report report = {0};
  bool ok = hp65 ? load65(app, program)
                 : np_program_load(app, program, &(np_prog_options){.clear = true}, &report) == NP_PROG_OK;
  if (!ok && !hp65) fprintf(stderr, "%s\n", report.message);
  uint64_t sentinel = UINT64_C(0x07000000000000);
  if (ok && !hp65) {
    ok = sim_write_ram(app->sim, 0, &sentinel);
    for (int reg = 10; ok && reg <= 15; reg++) ok = sim_write_ram(app->sim, reg, &sentinel);
  }
  for (int i = 0; ok && keys[i]; i++) {
    char script[512];
    snprintf(script, sizeof script, "model: %s\nkeys: %s\n", program->model, keys[i]);
    ok = np_script_run(app, script, NULL) == NP_PROG_OK;
    sim_advance(app->sim, 800000);
    ok = ok && snapshot(app, hp65, &out[i]);
    if (r8_index) out[i].registers[7] = ram(app, 15);
    if (!hp65 && preserve_extra) {
      ok = ok && ram(app, 0) == sentinel;
      for (int reg = 10; ok && reg <= 15; reg++) ok = ram(app, reg) == sentinel;
    }
    if (!hp65 && out[i].stop > 1 && out[i].stop <= (unsigned)program->count + 1)
      out[i].stop = (unsigned)program->step[out[i].stop - 2].line;
  }
  np_close(app);
  return ok;
}

static const struct {
  const char *description, *text;
  const char *keys[8];
} fixtures[] = {
  {"Comparison after CLX followed by digit entry", "LBLA ENTER CLX X>Y?:SKIP2 3 6 0 + RTN",
   {"2 A", "2 CHS A"}},
  {"NOP and resume", "LBLA 1 NOP 2 STO1 R/S RCL1 RTN", {"A", "R/S"}},
  {"Two separate guarded words", "LBLA X=Y?:SKIP2 4 STO1 STO2 RTN",
   {"8 ENTER 8 A", "9 ENTER 3 A"}},
  {"Branch into a number", "LBLA X=Y?:SKIP2 1 2 3 STO1 RTN",
   {"8 ENTER 8 A", "9 ENTER 3 A"}},
  {"Skip into a GTO operand", "LBLA X=Y?:SKIP2 NOP GTO0 STO2 RTN LBL0 3 STO3 RTN",
   {"4 ENTER 4 A", "3 ENTER 2 A"}},
  {"One guarded two-word GTO", "LBLA X!=Y?:SKIP2 GTO0 2 STO2 RTN LBL0 3 STO3 RTN",
   {"8 ENTER 8 A", "9 ENTER 3 A"}},
  {"Two target steps in a guarded instruction", "LBLA X=Y?:SKIP2 SCI4 STO1 RTN",
   {"8 ENTER 8 A", "9 ENTER 3 A"}},
  {"Memory wrap", "FS?1:SKIP2 NOP R/S SF1", {"R/S"}},
  {"Ordered comparisons", "LBLA X>Y?:SKIP2 GTO0 X<=Y?:SKIP2 GTO1 RTN LBL0 3 STO3 RTN LBL1 4 STO4 RTN",
   {"8 ENTER 7 A", "8 ENTER 9 A", "8 ENTER 8 A", "8 ENTER 10 CHS A"}},
  {"Persistent flags", "LBLA SF2 FS?2:SKIP2 1 STO1 FS?2:SKIP2 2 STO2 CF2 FC?2:SKIP2 3 STO3 RTN"
                       " LBLB CF1 FS?1:SKIP2 1 STO1 FC?1:SKIP2 2 STO2 SF1 FC?1:SKIP2 3 STO3 RTN",
   {"A", "B"}},
  {"Duplicate letters and numeric labels",
   "LBLB 1 RTN LBL1 5 RTN LBLA GSBB STO1 GTO1 LBLB 2 RTN LBL1 6 RTN LBLC GTO1 LBLD GSBB RTN",
   {"A", "B", "B", "C", "D"}},
  {"No unused letter entries are emitted", "LBLA 2 STO2 RTN", {"8 A"}},
  {"Register 9", "LBLA STO9 2 STO+9 RCL9 R/S RCL9 RTN", {"8 A", "R/S", "6 CHS A", "R/S"}},
  {"Clear addressable registers", "LBLA STO1 STO2 STO3 STO4 STO5 STO6 STO7 STO8 STO9 CLREG RTN"
                                   " LBLB CLREG 1 STO1 R/S RTN",
   {"4 ENTER 3 ENTER 2 ENTER 1 + A", "3.5 CHS B", "0 B"}},
  {"Clear stack", "LBLA STO9 CLSTK R/S 3 STO1 RTN",
   {"8 ENTER 7 ENTER 6 ENTER 5 + A", "R/S"}},
  {"Number prompt with unused stack levels", "LBLA 1 R/S STO1 CLSTK RTN",
   {"A", "42 R/S", "A", "R/S"}},
  {"Programmed entry after a stop", "LBLA 1 R/S 2 STO1 RDOWN STO2 CLSTK R/S", {"A", "9 R/S"}},
  {"Number prompt preserves live stack levels",
   "LBLA 7 R/S STO1 RDOWN STO2 RDOWN STO3 RDOWN STO4 R/S",
   {"1 ENTER 2 ENTER 3 ENTER 4 A", "9 R/S", "1 ENTER 2 ENTER 3 ENTER 4 A", "R/S"}},
  {"DSZ whole and fractional counters",
   "LBLA 2 / STO8 7 ENTER 8 - DSZ:SKIP2 GTO0 3 STO1 RTN LBL0 4 STO1 RTN",
   {"0 A", "1 A", "1 CHS A", "2 A", "3 A", "3 CHS A"}},
  {"Native DSZ with an integer counter",
   "LBLA 2 STO8 DSZ:SKIP2 GTO0 9 RTN LBL0 RCL8 DSZ:SKIP2 GTO0 RCL8 RTN", {"A"}},
  {"Indirect DSZ counts R8 after storage arithmetic",
   "LBLA 4 STO8 1 STO+8 DSZ:SKIP2 GTO0 R/S LBL0 RCL8 RTN", {"A"}},
  {"DSZ with a shared return", "LBLA STO8 GSBB STO1 RTN LBLB DSZ:SKIP2 GTO0 2 RTN LBL0 3 RTN",
   {"1 A", "2 A", "B"}},
  {"R9 read after a comparison", "LBLA X=Y?:SKIP2 NOP NOP RCL9 RTN", {"4 ENTER 4 A", "3 ENTER 2 A"}},
  {"R9 overwritten before recall", "LBLA SIN RTN LBLB 0 STO9 RCL9 RTN", {"0 A", "B"}},
  {"R/S return continuation", "LBLA 1 STO1 RTN 2 STO2 R/S", {"A", "R/S"}},
  {"A shared RTN can return or pause",
   "LBLA GSBB STO1 RTN LBLB 7 STO3 RTN 3 STO2 R/S", {"A", "B", "R/S"}},
  {"R/S calls a subroutine before returning", "GSBB STO1 RTN LBLB 7 STO2 RTN",
   {"R/S", "B"}},
  {"Return after keyboard input at a stop", "LBLA CHS R/S STO1 RTN",
   {"4 A", "42 R/S"}},
  {"Missing GTO label", "1 STO1 R/S LBLA GTO9 RTN", {"A"}},
  {"Unlabeled first routine has its default key", "2 STO1 RTN LBLB 3 STO2 RTN", {"A", "B"}},
  {"An undefined subroutine search preserves the main position",
   "2 STO1 RTN LBLA GSBB 3 STO2 R/S", {"A", "B"}},
  {"Octal conversion preserves the stack",
   "LBLA DECIMALTOOCTAL RTN LBLB OCTALTODECIMAL RTN", {"7 ENTER 1 0 A", "7 ENTER 1 2 B"}},
  {"Nested tail call", "LBLA GSBB 2 STO1 RTN LBLB GSBC 9 STO3 RTN LBLC 3 STO2 RTN", {"A", "B", "C"}},
  {"H.MS subtraction", "LBLA H.MS- RTN", {"1 ENTER 2 A", "3 ENTER 2 CHS A"}},
  {"Subroutine stop and return", "LBLA GSBB RCL1 RTN LBLB 7 STO1 R/S 3 STO2 RTN", {"A", "R/S"}},
  {"Programmed display digits", "LBLA FIX4 R/S SCI6 RTN", {"1.25 A", "R/S"}},
};

int main(int argc, char **argv) {
  if (argc != 7) return 2;
  for (size_t i = 0; i < sizeof fixtures / sizeof fixtures[0]; i++) {
    np_program source = {0};
    result expect[8] = {0};
    const char *text = fixtures[i].text;
    bool scratch = strstr(text,"DSZ:") || strstr(text,"H.MS-") || strstr(text, "RDOWN STO4") || strstr(text, "CLREG");
    bool ignore_r9 = (strstr(text,"?:SKIP2") && !strstr(text,"RCL9")) || strstr(text,"SIN");
    unsigned flags_used = (strstr(text, "SF1") || strstr(text, "CF1") ||
                           strstr(text, "?1:")) ? 1 : 0;
    if (strstr(text, "SF2") || strstr(text, "CF2") || strstr(text, "?2:")) flags_used |= 2;
    if (!listing(&source, text) || !run(argv[1], &source, fixtures[i].keys, expect, !scratch, false)) {
      fprintf(stderr, "HP-65 fixture failed: %s\n", fixtures[i].description);
      return 1;
    }
    for (int model = 2; model < 4; model++) {
      const char *target = model == 2 ? "67" : "97";
      np_program translated = source;
      np_prog_report report = {0};
      result actual[8] = {0};
      if (!np_program_translate(&translated, target, &report) ||
          !run(argv[model], &translated, fixtures[i].keys, actual, !scratch, strstr(report.message, "R8 moved") != NULL)) {
        fprintf(stderr, "%s on HP-%s: %s\n", fixtures[i].description, target, report.message);
        return 1;
      }
      if (!strcmp(fixtures[i].description, "No unused letter entries are emitted") && translated.count != 4) {
        fprintf(stderr, "HP-%s added steps for undefined letter keys or terminal returns\n", target);
        return 1;
      }
      if (!strcmp(fixtures[i].description, "Native DSZ with an integer counter") &&
          (translated.count != 13 || !strstr(report.message, "R8 moved"))) {
        fprintf(stderr, "HP-%s did not use I for the integer counter\n", target);
        return 1;
      }
      for (int k = 0; fixtures[i].keys[k]; k++) {
        const result *a = &actual[k], *e = &expect[k];
        size_t stack_slots = strstr(text, "H.MS-") && !strstr(text, "LASTX") ? 4 : 5;
        bool stack = !memcmp(a->stack, e->stack, stack_slots * sizeof a->stack[0]);
        bool registers = !memcmp(a->registers, e->registers, (ignore_r9 ? 8 : 9) * sizeof a->registers[0]);
        if (!stack || !registers || ((a->flags ^ e->flags) & flags_used) || a->stop != e->stop) {
          fprintf(stderr, "%s on HP-%s after input %d (%s): stack %s, registers %s, flags %u/%u, stop %u/%u\n",
                  fixtures[i].description, target, k + 1, fixtures[i].keys[k], stack ? "OK" : "differ",
                  registers ? "OK" : "differ", a->flags, e->flags, a->stop, e->stop);
          return 1;
        }
        if (!strcmp(text, "LBLA FIX4 R/S SCI6 RTN") && a->display_digits != (k ? 6u : 4u)) {
          fprintf(stderr, "HP-%s programmed %u display digits\n", target, a->display_digits);
          return 1;
        }
      }
    }
    printf("%s: matching stack, LAST X, registers, flags and stops\n", fixtures[i].description);
  }

  const char card[] = "PROG 2\n01\n24\n";
  np_program translated = {0};
  np_prog_report report;
  if (np_hp65_card_preflight(card, strlen(card), true, "67", 0, &translated, &report) !=
          NP_HP65_CARD_INCOMPATIBLE || translated.count ||
      np_hp65_card_preflight(card, strlen(card), false, "97", 0, &translated, &report) !=
          NP_HP65_CARD_UNVERIFIED || strcmp(translated.model, "97") ||
      !strstr(report.message, "has not been checked")) {
    fprintf(stderr, "Unexpected preflight for a user card: %s\n", report.message);
    return 1;
  }
  static const np_hp65_card_verdict expected[] = {
    NP_HP65_CARD_VERIFIED, NP_HP65_CARD_VERIFIED, NP_HP65_CARD_UNVERIFIED,
  };
  for (int i = 4; i < argc; i++) {
    char listing_text[8192];
    FILE *file = fopen(argv[i], "rb");
    if (!file) return 2;
    size_t length = fread(listing_text, 1, sizeof listing_text - 2, file);
    bool read_ok = feof(file) && !ferror(file);
    if (fclose(file) || !read_ok) return 2;
    listing_text[length] = 0;
    if (np_hp65_card_preflight(listing_text, length, true, "67", 0, &translated, &report) != expected[i - 4] ||
        (i < 6 && (strstr(report.message, "last digits") || strstr(report.message, "longitude can differ"))) ||
        (i == 6 && !strstr(report.message, "has not been fully checked"))) {
      fprintf(stderr, "Unexpected bundled card verdict for %s: %s\n", argv[i], report.message);
      return 1;
    }
    listing_text[length++] = '\n';
    listing_text[length] = 0;
    if (np_hp65_card_preflight(listing_text, length, true, "67", 0, &translated, &report) !=
        NP_HP65_CARD_INCOMPATIBLE || !strstr(report.message, "checked copy")) {
      fprintf(stderr, "Changed bundled card bypassed its content check\n");
      return 1;
    }
  }
  if (!card_confirmation("67", argv[2]) || !card_confirmation("97", argv[3])) return 1;
  return 0;
}
