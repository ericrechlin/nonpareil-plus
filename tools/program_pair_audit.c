/* SPDX-License-Identifier: GPL-2.0-or-later */
/* ROM and translator driver for program_pair_audit.py. stdout records start with @. */
#include "card_library.h"
#include "firmware.h"
#include "hp41_card.h"
#include "hp41_program.h"
#include "hp65_card.h"
#include "keymap.h"
#include "platform.h"
#include "program_library.h"
#include "program_translate.h"
#include "user_registers.h"

#include <ctype.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#define FIELD 4096

typedef struct {
  int instructions, labels, flags, registers, tail, unknown;
  bool prints;
} counts;

typedef struct {
  np_program program;
  crc_card_side_t sides[2];
  size_t tracks;
  unsigned card_flags;
  bool known_card_flags;
  const char *card[2];
  const char *path;
} source;

static const char *calculators;

static bool starts(const char *text, const char *prefix) {
  return !strncmp(text, prefix, strlen(prefix));
}

static void field(const char *value) {
  putchar('\t');
  for (; *value; value++) putchar(*value == '\n' || *value == '\r' || *value == '\t' ? ' ' : *value);
}

static void error(const char *status, const char *message) {
  printf("@%s", status);
  field(message);
  putchar('\n');
}

static char *read_text(const char *path) {
  FILE *file = fopen(path, "rb");
  if (!file) return NULL;
  char *text = malloc(1 << 20);
  size_t n = text ? fread(text, 1, (1 << 20) - 1, file) : 0;
  bool ok = text && feof(file) && !ferror(file);
  fclose(file);
  if (!ok) {
    free(text);
    return NULL;
  }
  text[n] = 0;
  return text;
}

static np_app *open_calc(const char *model) {
  char base[32], path[FIELD];
  snprintf(base, sizeof base, "%s", model);
  char *dash = strchr(base, '-');
  if (dash) *dash = 0;
  snprintf(path, sizeof path, "%s/%s/%s.kml", calculators, base, base);
  np_app *app = np_open_for_keyboard(path);
  if (!app) {
    snprintf(path, sizeof path, "%s/%s-adaptive/%s.kml", calculators, base, base);
    app = np_open_for_keyboard(path);
  }
  if (!app) return NULL;
  sim_advance(app->sim, 100000);
  if (dash && !np_firmware_select(app, model)) {
    np_close(app);
    return NULL;
  }
  return app;
}

static bool mount_card(np_app *app, const char *path) {
  unsigned before = app->card_completed;
  if (!np_card_insert(app, path, false, true)) return false;
  for (int i = 0; i < 400 && app->card_busy; i++) sim_advance(app->sim, 10000);
  return !app->card_busy && app->card_completed == before + 1;
}

static bool mount_tracks(np_app *app, const source *input) {
  /* A standalone second track occupies addresses 113–224 on the ROM. */
  for (size_t i = 0; i < input->tracks; i++)
    if (!mount_card(app, input->card[i])) return false;
  return true;
}

static bool uses_magnetic_tracks(const source *input, const char *target) {
  /* Both Topcat ROMs can read the tracks directly, including their
     flags and display settings. The decoded listing omits that state. */
  return input->tracks && (!strcmp(target, "67") || !strcmp(target, "97"));
}

static bool read_source(source *input, const char *path, const char *partner, const char *model,
                        char message[256]) {
  input->path = path;
  const char *extension = strrchr(path, '.');
  if (!strcmp(model, "65") && extension && !strcmp(extension, ".prog")) {
    const char *slash = strrchr(path, '/');
    if (slash) {
      char manifest[FIELD];
      snprintf(manifest, sizeof manifest, "%.*s/manifest.xml", (int)(slash - path), path);
      np_card_library *library = np_card_library_open(manifest);
      for (size_t i = 0; i < np_card_count(library); i++) {
        if (!strcmp(np_card_entry_at(library, i)->file, slash + 1) &&
            np_card_hp65_read_program(library, i, &input->program)) {
          np_card_library_close(library);
          return true;
        }
      }
      np_card_library_close(library);
    }
    char *text = read_text(path);
    bool ok = text && np_hp65_card_program(text, &input->program);
    free(text);
    if (!ok) snprintf(message, 256, "Could not decode HP-65 card.");
    return ok;
  }
  if (!extension || strcmp(extension, ".xml"))
    return np_program_parse_file(path, &input->program, message, 256);
  input->card[0] = path;
  input->card[1] = partner;
  input->tracks = *partner ? 2 : 1;
  for (size_t i = 0; i < input->tracks; i++) {
    if (!np_magcard_read(input->card[i], true, &input->sides[i])) {
      snprintf(message, 256, "Unreadable magnetic track.");
      return false;
    }
  }
  np_app *rom = open_calc(model);
  if (!rom) {
    snprintf(message, 256, "Could not open HP-%s ROM.", model);
    return false;
  }
  char listing[8192], text[sizeof listing + 50];
  bool mounted = mount_tracks(rom, input);
  uint64_t word = 0;
  if (mounted && sim_read_ram(rom->sim, 0x3e, &word)) {
    input->known_card_flags = true;
    for (unsigned flag = 0; flag < 3; flag++)
      input->card_flags |= ((word >> (4 * (3 - flag))) & 1) << flag;
  }
  int read = mounted ? np_program_readback(rom, 224, listing, sizeof listing) : -1;
  np_close(rom);
  if (read < 1) {
    snprintf(message, 256, "Card read or SST program readback failed.");
    return false;
  }
  snprintf(text, sizeof text, "model: %s\n%s", model, listing);
  if (!np_program_parse(text, &input->program, message, 256)) return false;
  if (input->known_card_flags) {
    input->program.source_flags_known = 7;
    input->program.source_flags = input->card_flags;
  }
  /* Initialized trailing R/S is indistinguishable from an authored final R/S.
     Keep the first one after the last non-R/S word. Preserve internal gaps. */
  const char *stop = !strcmp(model, "67") ? "84" : "51";
  while (input->program.count > 1) {
    const np_prog_step *last = &input->program.step[input->program.count - 1];
    if (last[-1].count != 1 || last[0].count != 1 ||
        strcmp(last[-1].code[0], stop) || strcmp(last[0].code[0], stop)) break;
    input->program.count--;
  }
  return true;
}

static bool label(const char *name) {
  return starts(name, "LBL");
}

static bool flag(const char *name) {
  if (starts(name, "SF") || starts(name, "CF")) {
    const char *operand = name + 2;
    while (*operand == ' ') operand++;
    return isdigit((unsigned char)*operand) || !strcmp(operand, "IND");
  }
  return name[0] == 'F' && (isdigit((unsigned char)name[1]) || starts(name, "FS?") ||
                          starts(name, "FC?"));
}

static bool register_move(const char *name) {
  return starts(name, "STO") || starts(name, "RCL") ||
         (starts(name, "X<>") && strcmp(name, "X<>Y"));
}

static void count_name(counts *out, const char *name) {
  out->instructions++;
  if (!name) {
    out->unknown++;
    out->tail = 0;
    return;
  }
  if (label(name)) out->labels++;
  if (flag(name)) out->flags++;
  if (register_move(name)) out->registers++;
  if (!strcmp(name, "PRTX")) out->prints = true;
  if (!strcmp(name, "R/S") || !strcmp(name, "RTN") || !strcmp(name, "NOP") ||
      !strcmp(name, "GTO@0")) out->tail++;
  else out->tail = 0;
}

static bool count_step(const char *name, const np_prog_step *steps, int n, void *context) {
  (void)steps;
  (void)n;
  count_name(context, name);
  return true;
}

static bool raw_counts(np_app *app, counts *out) {
  np_hp41_listing *listing = malloc(sizeof *listing);
  if (!listing) return false;
  uint8_t raw[8192];
  int n = np_hp41_read_program_with_bytes(app, 0, listing, raw, sizeof raw);
  for (int i = 0; i < n; i++) {
    char *name = listing->step[i].display;
    if (starts(name, "END") || starts(name, ".END.")) continue;
    count_name(out, name);
    const np_hp41_step *step = &listing->step[i];
    /* HP-41 SST shows a whole number. Count its digit-entry opcodes using
       the same unit as the other listings. Ignore separating NULL bytes. */
    if (raw[step->offset] >= 0x10 && raw[step->offset] <= 0x1c)
      for (int j = 1; j < step->length; j++)
        if (raw[step->offset + j]) out->instructions++;
  }
  free(listing);
  return n > 0;
}

static bool load(np_app *app, const np_program *p, np_prog_report *report) {
  np_prog_options options = {.clear = true};
  return (!strcmp(p->model, "65") ? np_hp65_load_program(app, p, report)
                                : np_program_load(app, p, &options, report)) == NP_PROG_OK;
}

static bool load_bundled65(np_app *app, const char *path, np_prog_report *report) {
  const char *file = strrchr(path, '/');
  char manifest[FIELD];
  if (!file) return false;
  snprintf(manifest, sizeof manifest, "%.*s/manifest.xml", (int)(file - path), path);
  np_card_library *library = np_card_library_open(manifest);
  if (!library) {
    snprintf(report->message, sizeof report->message, "Could not open the bundled Card Library manifest.");
    return false;
  }
  size_t index = 0;
  while (index < np_card_count(library) && strcmp(np_card_entry_at(library, index)->file, file + 1))
    index++;
  char ticket[NP_CARD_TRANSLATION_TICKET];
  bool ok = np_card_hp41_offer(app, library, index, true, NULL, ticket,
                               report->message, sizeof report->message) &&
            np_card_hp41_load(app, library, index, true, NULL, ticket,
                               report->message, sizeof report->message);
  np_card_library_close(library);
  return ok;
}

static bool translate41(np_app *app, const source *input, const char *target, np_prog_report *report) {
  const char entry[8] = "AUDITAA";
  uint8_t raw[8192];
  size_t size = 0;
  int registers = 0;
  if (!strcmp(target, "41-reader") || !strcmp(target, "41-bundled")) {
    char module[FIELD];
    snprintf(module, sizeof module, "%s/modules/CARD-RDR.MOD", calculators);
    if (!np_module_load(app, module)) {
      snprintf(report->message, sizeof report->message, "Could not install the bundled 82104A.");
      return false;
    }
    if (!strcmp(target, "41-bundled")) return load_bundled65(app, input->path, report);
    crc_card_side_t sides[2];
    size_t count = input->tracks;
    memcpy(sides, input->sides, sizeof sides);
    if (!count && strcmp(input->program.model, "65")) {
      count = np_hp41_card_record_listing(app, &input->program, sides, report);
    } else if (!count) {
      np_program as67 = input->program;
      np_app *rom = open_calc("67");
      if (rom && np_program_translate(&as67, "67", report))
        count = np_magcard_stamp_program(rom, &as67, sides, report);
      if (rom) np_close(rom);
    }
    if (!count) return false;
    if (!np_hp41_card_program(app, sides, count, raw + NP_HP41_ENTRY_LABEL_BYTES,
                              sizeof raw - NP_HP41_ENTRY_LABEL_BYTES, &size, NULL, report))
      return false;
    np_hp41_entry_label(entry, raw);
    size += NP_HP41_ENTRY_LABEL_BYTES;
  } else if (!strcmp(target, "41-printer")) {
    char module[FIELD];
    snprintf(module, sizeof module, "%s/modules/82143a.mod", calculators);
    if (!np_module_load(app, module)) {
      snprintf(report->message, sizeof report->message, "Could not install the bundled 82143A.");
      return false;
    }
    size = np_program_translate_hp41_print(&input->program, app, raw + NP_HP41_ENTRY_LABEL_BYTES,
                                          &registers, report);
    if (size) {
      np_hp41_entry_label(entry, raw);
      size += NP_HP41_ENTRY_LABEL_BYTES;
    } else {
      /* The Program Library also tries the general translator with PRX installed. */
      char caveats[NP_HP41_CAVEATS];
      size = np_program_translate_hp41(&input->program, app, entry, raw, &registers, caveats, report);
      if (!size) return false;
    }
  } else {
    char caveats[NP_HP41_CAVEATS];
    size = np_program_translate_hp41(&input->program, app, entry, raw, &registers, caveats, report);
    if (!size) return false;
  }
  if (report->staged) {
    np_hp41_room room;
    if (!np_hp41_room_for(app, (int)size, &room) || room.size < registers ||
        (int)size > room.room) {
      snprintf(report->message, sizeof report->message,
               "The translated card needs %d data registers and %zu program bytes.", registers, size);
      return false;
    }
  }
  return np_hp41_import_raw_report(app, raw, size, report->message, sizeof report->message);
}

static void print_counts(const counts *c) {
  printf("\t%d\t%d\t%d\t%d\t%d\t%d", c->instructions, c->labels, c->flags, c->registers,
         c->tail, c->unknown);
}

static bool converted_listing(np_program *p, const char *target, np_prog_report *report,
                              bool *native, bool *legacy) {
  *native = np_program_model_accepts(target, p->model);
  *legacy = false;
  if (*native) return true;
  return np_program_library_translate(p, target, true, legacy, report);
}

static void measure(const source *input, const char *target, const counts *before) {
  np_prog_report report = {.first_bad_step = -1};
  bool reader = !strcmp(target, "41-reader") || !strcmp(target, "41-bundled");
  bool printer = !strcmp(target, "41-printer");
  bool hp41 = reader || printer || !strcmp(target, "41cx");
  bool native = false, legacy = false, ok;
  counts after = {0};
  int stored = 0;
  if (hp41) {
    np_app *app = open_calc("41cx");
    ok = app && translate41(app, input, target, &report) && raw_counts(app, &after);
    if (app) np_close(app);
    stored = -1;
  } else {
    np_program p = input->program;
    native = uses_magnetic_tracks(input, target);
    ok = native || converted_listing(&p, target, &report, &native, &legacy);
    if (ok) ok = np_program_visit_listing(&p, count_step, &after);
    stored = p.count;
    if (ok && legacy && !strcmp(target, "29c") &&
        (!strcmp(input->program.model, "25") || !strcmp(input->program.model, "25c")))
      after.tail = before->tail + p.count - input->program.count;
  }
  printf("@pair\t%s\t%s\t%s\t%d\t%d", target,
         ok ? native ? "native" : "translated" : "refused",
         report.staged ? "staged" : reader ? "reader" : printer ? "printer" : hp41 ? "bridge" : legacy ? "legacy" : "catalog",
         input->program.count, ok ? stored : 0);
  print_counts(before);
  print_counts(&after);
  field(ok ? "" : *report.message ? report.message : "Could not open or read back the translation.");
  putchar('\n');
}

typedef struct {
  sim_debug_record *record;
  uint64_t cycle;
  unsigned events;
  unsigned key_number, pending_entry;
  bool entries_only;
} audit_trace;

static void observe_entry_key(int code, void *context) {
  audit_trace *trace = context;
  trace->key_number++;
  trace->pending_entry = abs(code) >= 11 && abs(code) <= 15 ? trace->key_number : 0;
  trace->cycle = trace->record->fetch_cycle;
}

static void sample_step(np_app *app, void *context) {
  audit_trace *trace = context;
  sim_debug_record *record = trace->record;
  if (!record->program_executing || trace->cycle == record->fetch_cycle || trace->events >= 10000)
    return;
  trace->cycle = record->fetch_cycle;
  if (trace->entries_only) {
    if (trace->pending_entry)
      printf("@entry-hit\t%u\t%u\n", trace->pending_entry, record->current_step.number);
    trace->pending_entry = 0;
    return;
  }
  trace->events++;
  printf("@fetch\t%llu\t%u\t%u", (unsigned long long)trace->cycle,
         record->current_step.program, record->current_step.number);
  field(np_display_text(app));
  /* The classic and ACT fetch handlers borrow C. These raw registers retain
     the X value at dispatch even when the inspector displays scratch C. */
  chip_t *chip = sim_get_next_chip(app->sim, NULL);
  const char *model = app->kml->model;
  int platform = calcdef_get_platform(sim_get_calcdef(app->sim));
  const char *saved_x = !strcmp(model, "65") ? "m" :
                        (!strcmp(model, "67") || !strcmp(model, "97")) ? "b" :
                        platform == PLATFORM_VOYAGER ? "n" : NULL;
  uint64_t word;
  if (saved_x && chip) {
    int reg = sim_find_register(app->sim, chip, (char *)saved_x);
    if (reg >= 0 && sim_read_register(app->sim, chip, reg, 0, &word))
      printf("\tX.fetch=%014llx", (unsigned long long)word);
  } else if (platform == PLATFORM_COCONUT && sim_read_ram(app->sim, 3, &word)) {
    printf("\tX.fetch=%014llx", (unsigned long long)word);
  }
  char *fields = np_register_fields(app);
  if (fields) {
    field(fields);
    free(fields);
  }
  putchar('\n');
}

static void advance_classic(np_app *app, unsigned cycles, audit_trace *trace) {
  while (cycles) {
    if (!trace || (trace->entries_only && !trace->pending_entry)) {
      sim_advance(app->sim, cycles);
      return;
    }
    unsigned slice = cycles < 4 ? cycles : 4;
    sim_advance(app->sim, slice);
    sample_step(app, trace);
    cycles -= slice;
  }
}

static void classic_replay(np_app *app, char *script, np_script_report *result, audit_trace *trace) {
  /* The published HP-65 card recipes use these timings in hp65_pac_examples.c.
     In particular, each physical key can start a routine. */
  int number = 0;
  result->status = NP_PROG_OK;
  char *next = NULL;
  for (char *line = strtok_r(script, "\n", &next); line; line = strtok_r(NULL, "\n", &next)) {
    number++;
    if (starts(line, "wait:")) {
      double seconds = strtod(line + 5, NULL);
      if (seconds > 0 && seconds <= 600) advance_classic(app, (unsigned)(seconds * 3500 + .5), trace);
      continue;
    }
    if (!starts(line, "keys:")) {
      result->status = NP_PROG_BAD_CODE;
      break;
    }
    char *expect = strstr(line + 5, "=>");
    if (expect) {
      *expect = 0;
      expect += 2;
      while (*expect == ' ') expect++;
    }
    const char *p = line + 5;
    while (*p) {
      if (isspace((unsigned char)*p)) {
        p++;
        continue;
      }
      char *end;
      long code = *p == '#' ? strtol(p + 1, &end, 10) : -1;
      if (code < 0 || code > 99 || end == p + 1) {
        result->status = NP_PROG_BAD_CODE;
        break;
      }
      if (trace && trace->entries_only) observe_entry_key((int)code, trace);
      sim_key(app->sim, (int)code, true);
      advance_classic(app, 2000, trace);
      sim_key(app->sim, (int)code, false);
      advance_classic(app, 200000, trace);
      p = end;
    }
    if (result->status == NP_PROG_BAD_CODE) break;
    if (expect) {
      char shown[128];
      size_t used = 0;
      for (const char *d = np_display_text(app); *d && used + 1 < sizeof shown; d++)
        if (!isspace((unsigned char)*d)) shown[used++] = *d;
      shown[used] = 0;
      bool match = !strcmp(expect, shown);
      result->checks++;
      if (match) result->passed++;
      size_t offset = strlen(result->log);
      snprintf(result->log + offset, sizeof result->log - offset,
               "%s line %d: %s => %s (shown %s)\n",
               match ? "PASS" : "FAIL", number, line + 5, expect, shown);
    }
  }
  if (result->status == NP_PROG_OK && result->checks != result->passed)
    result->status = NP_PROG_MISMATCH;
  snprintf(result->message, sizeof result->message, "%d of %d checks passed.",
           result->passed, result->checks);
}

static bool library_load(np_app *app, const char *path, np_prog_report *report) {
  char manifest[FIELD], listing[FIELD];
  snprintf(manifest, sizeof manifest, "%s/../programs/library.xml", calculators);
  np_program_library *library = np_program_library_open(manifest);
  if (!library) return false;
  const char *relative = strstr(path, "/programs/");
  size_t index = 0;
  if (relative) {
    relative += sizeof "/programs/" - 1;
    while (index < np_program_library_count(library) &&
           strcmp(np_program_library_entry(library, index)->file, relative))
      index++;
  }
  bool ok = relative && np_program_library_path(library, index, listing, sizeof listing) &&
            np_program_library_load(app, library, index, true, report) == NP_PROG_OK;
  np_program_library_close(library);
  return ok;
}

static void run(const source *input, const char *target, const char *script_path,
                bool trace_steps, bool actual_library, bool trace_entries) {
  char *script = read_text(script_path);
  bool hp41 = starts(target, "41");
  np_app *app = open_calc(hp41 ? "41cx" : target);
  np_prog_report report = {.first_bad_step = -1};
  if (!script || !app) {
    error("run-error", app ? "Could not read replay script." : "Could not open ROM.");
  } else {
    bool native, legacy;
    np_program p = input->program;
    bool ok;
    static const char classic_marker[] = "# classic-card-timing\n";
    bool classic = !strcmp(target, "65") && starts(script, classic_marker);
    if (actual_library)
      ok = library_load(app, input->path, &report);
    else if (classic)
      ok = np_card_insert(app, input->path, false, false);
    else if (hp41)
      ok = translate41(app, input, target, &report);
    else if (uses_magnetic_tracks(input, target))
      ok = mount_tracks(app, input);
    else
      ok = converted_listing(&p, target, &report, &native, &legacy) && load(app, &p, &report);
    if (!ok) {
      error("load-error", *report.message ? report.message : "Could not load program.");
    } else {
      if (!strcmp(target, "41-bundled")) {
        np_hp41_listing *listing = malloc(sizeof *listing);
        if (listing && np_hp41_read_program(app, 0, listing) > 0) {
          /* Use the published card's actual label in the replay. Pad short
             names with spaces so the script offsets stay unchanged. */
          for (char *at = script; (at = strstr(at, "AUDITAA")); at += 7) {
            size_t size = strnlen(listing->name, 7);
            memcpy(at, listing->name, size);
            memset(at + size, ' ', 7 - size);
          }
        }
        free(listing);
      }
      /* The general HP-41 converter receives a listing, not the card's
         recorded starting state. Apply the equivalent keyboard setup
         separately so the caller's replay line numbers do not move. */
      if (!actual_library && input->known_card_flags &&
          (!strcmp(target, "41cx") || !strcmp(target, "41-printer"))) {
        char flags[112];
        snprintf(flags, sizeof flags, "xeq: %s\nkeys: 0 0\nxeq: %s\nkeys: 0 1\nxeq: %s\nkeys: 0 2\n",
                 input->card_flags & 1 ? "SF" : "CF", input->card_flags & 2 ? "SF" : "CF",
                 input->card_flags & 4 ? "SF" : "CF");
        np_script_report setup = {0};
        np_script_run(app, flags, &setup);
      }
      np_script_report replay = {0};
      audit_trace trace = {.cycle = UINT64_MAX, .entries_only = trace_entries};
      if (trace_steps || trace_entries) {
        trace.record = sim_program_open(app->sim);
        if (!trace.record || !sim_debug_user_step_limit(app->sim)) {
          error("trace-error", "No verified instruction dispatch for this firmware.");
        } else {
          trace.record->program_view = true;
          np_loader_set_sampler(sample_step, &trace, 4);
          if (trace_entries) np_loader_set_key_observer(observe_entry_key, &trace);
          sim_program_position pos = sim_program_position_now(app->sim);
          printf("@start\t%u\t%u\n", pos.program, pos.number);
        }
      }
      if (classic) {
        sim_advance(app->sim, 20000);
        classic_replay(app, script + sizeof classic_marker - 1, &replay,
                       trace.record ? &trace : NULL);
      } else {
        np_script_run(app, script, &replay);
      }
      if (trace_steps || trace_entries) np_loader_set_sampler(NULL, NULL, 0);
      if (trace_entries) np_loader_set_key_observer(NULL, NULL);
      printf("@run\t%d\t%d", replay.status, replay.checks);
      field(replay.message);
      putchar('\n');
      int platform = calcdef_get_platform(sim_get_calcdef(app->sim));
      uint64_t word;
      if (platform == PLATFORM_COCONUT) {
        if (sim_read_ram(app->sim, 3, &word))
          printf("@result-x\t%014llx\n", (unsigned long long)word);
      } else {
        chip_t *chip = sim_get_next_chip(app->sim, NULL);
        const char *name = platform == PLATFORM_VOYAGER ? "n" : "c";
        int id = chip ? sim_find_register(app->sim, chip, (char *)name) : -1;
        if (id >= 0 && sim_read_register(app->sim, chip, id, 0, &word))
          printf("@result-x\t%014llx\n", (unsigned long long)word);
      }
      for (char *line = strtok(replay.log, "\n"); line; line = strtok(NULL, "\n")) error("check", line);
    }
  }
  free(script);
  if (app) np_close(app);
}

typedef struct {
  int index;
  int slot_steps[4];
  bool slot_listing;
} listing_index;

static bool listing_step(const char *name, const np_prog_step *steps, int count, void *context) {
  listing_index *index = context;
  printf("@step\t%d\t%s\t", index->index, name ? name : "(unknown)");
  for (int i = 0; i < count; i++) {
    if (i) printf(" | ");
    for (int k = 0; k < steps[i].count; k++) printf("%s%s", k ? " " : "", steps[i].code[k]);
  }
  putchar('\n');
  index->index += count;
  if (index->slot_listing) {
    int slot = steps[0].program ? steps[0].program - 'A' : 0;
    if (slot >= 0 && slot < 4) {
      printf("@slot-step\t%d\t%d\t%s\n", slot, index->slot_steps[slot] + 1, name ? name : "(unknown)");
      index->slot_steps[slot] += count;
    }
  }
  return true;
}

static bool listing_origin(const char *name, const np_prog_step *steps, int count, void *context) {
  int *index = context;
  printf("@origin\t%d\t%d\t%s\n", *index, steps[0].line, name ? name : "");
  *index += count;
  return true;
}

static void origin_map(const source *input, const char *target) {
  np_program program = input->program;
  np_prog_report report = {.first_bad_step = -1};
  bool native, legacy;
  if (strcmp(target, "-") && !uses_magnetic_tracks(input, target) &&
      !converted_listing(&program, target, &report, &native, &legacy)) {
    error("dump-error", report.message);
    return;
  }
  int index = 1;
  np_program_visit_listing(&program, listing_origin, &index);
}

static void dump(const source *input, const char *target) {
  if (!strcmp(target, "-")) {
    listing_index index = {.index = 1, .slot_listing = !strcmp(input->program.model, "95c")};
    np_program_visit_listing(&input->program, listing_step, &index);
    return;
  }
  np_prog_report report = {.first_bad_step = -1};
  if (starts(target, "41")) {
    np_app *app = open_calc("41cx");
    np_hp41_listing *listing = malloc(sizeof *listing);
    int n = app && listing && translate41(app, input, target, &report)
          ? np_hp41_read_program(app, 0, listing) : -1;
    for (int i = 0; i < n; i++) printf("@step\t%d\t%s\n", i + 1, listing->step[i].display);
    if (n >= 0 && report.staged) puts("@staged\t67");
    if (n < 0) error("dump-error", report.message);
    free(listing);
    if (app) np_close(app);
  } else {
    np_program p = input->program;
    bool native, legacy;
    if (uses_magnetic_tracks(input, target) || converted_listing(&p, target, &report, &native, &legacy)) {
      if (report.staged) puts("@staged\t67");
      if (p.counter_in_index) printf("@register-map\t0\tI\n");
      for (int i = 0; i < NP_PROG_DIRECT_REGISTERS; i++) {
        const char *operand = p.register_redirect[i];
        if (!*operand) continue;
        if (i < 20)
          printf("@register-map\t%s%d\t%s\n", i >= 10 ? "." : "", i % 10, operand);
        else
          printf("@register-map\t%c\t%s\n", i == 25 ? 'I' : 'A' + i - 20, operand);
      }
      for (int i = 0; i < 4; i++)
        if (p.software_flag_register[i][0])
          printf("@flag-map\t%d\t%s\n", i, p.software_flag_register[i]);
      if (p.software_flag_scratch[0])
        printf("@flag-scratch\t%s\n", p.software_flag_scratch);
      for (int i = 0; i < 4; i++)
        if (p.slot_label[i][0]) printf("@entry\t%c\t%s\n", 'A' + i, p.slot_label[i]);
      for (size_t i = 0; i < sizeof p.entry_labels / sizeof p.entry_labels[0]; i++)
        if (p.entry_labels[i].source_label[0])
          printf("@label-entry\t%s\t%s\n", p.entry_labels[i].source_label, p.entry_labels[i].label);
        else if (p.entry_labels[i].step)
          printf("@step-entry\t%d\t%s\n", p.entry_labels[i].step, p.entry_labels[i].label);
      listing_index index = {.index = 1, .slot_listing = !strcmp(p.model, "95c")};
      np_program_visit_listing(&p, listing_step, &index);
    } else {
      error("dump-error", report.message);
    }
  }
}

static bool encoding(const char *name, const np_prog_step *steps, int count, void *context) {
  (void)context;
  printf("@cmd\t%s\t", name);
  for (int i = 0; i < count; i++) {
    if (i) printf(" | ");
    for (int k = 0; k < steps[i].count; k++) printf("%s%s", k ? " " : "", steps[i].code[k]);
  }
  putchar('\n');
  return true;
}

static void catalog(const char *model) {
  np_program_visit_commands(model, encoding, NULL);
  char base[32];
  snprintf(base, sizeof base, "%s", model);
  char *dash = strchr(base, '-');
  if (dash) *dash = 0;
  const np_keymap_layout *keys = np_keymap_find(base);
  if (keys) for (unsigned i = 0; i < keys->count; i++) {
    const np_keymap_key *key = &keys->keys[i];
    printf("@key\t%d\t%s\t%s\t%u\n", key->code, key->legend,
           key->label ? key->label : "", key->shift);
  }
}

int main(int argc, char **argv) {
  if (argc != 2) {
    fprintf(stderr, "Usage: %s CALCULATORS (run via program_pair_audit.py)\n", argv[0]);
    return EXIT_FAILURE;
  }
  calculators = argv[1];
  char models[32][32];
  size_t count = np_program_list_models(models, 32);
  if (count > 32) return EXIT_FAILURE;
  for (size_t i = 0; i < count; i++)
    printf("@model\t%s\t%d\n", models[i], np_program_max_steps(models[i]));
  puts("@end");
  fflush(stdout);
  char *line = NULL;
  size_t capacity = 0;
  source input = {0};
  char cached_path[FIELD] = "", cached_partner[FIELD] = "", cached_model[32] = "";
  char message[256] = "";
  bool readable = false;
  while (getline(&line, &capacity, stdin) >= 0) {
    line[strcspn(line, "\r\n")] = 0;
    char *args[6] = {line};
    int fields = 1;
    for (char *p = line; *p && fields < 6; p++) {
      if (*p != '\t') continue;
      *p = 0;
      args[fields++] = p + 1;
    }
    if (fields == 2 && !strcmp(args[0], "catalog")) {
      catalog(args[1]);
    } else if (fields >= 5) {
      if (strcmp(cached_path, args[2]) || strcmp(cached_partner, args[3]) ||
          strcmp(cached_model, args[1])) {
        snprintf(cached_path, sizeof cached_path, "%s", args[2]);
        snprintf(cached_partner, sizeof cached_partner, "%s", args[3]);
        snprintf(cached_model, sizeof cached_model, "%s", args[1]);
        input = (source){0};
        message[0] = 0;
        readable = read_source(&input, cached_path, cached_partner, cached_model, message);
      }
      if (!readable) {
        error("source-error", message);
      } else if (!strcmp(args[0], "digest")) {
        char digest[65];
        np_program_translation_digest(&input.program, digest);
        printf("@digest\t%s\n", digest);
      } else if (!strcmp(args[0], "measure")) {
        counts before = {0};
        np_program_visit_listing(&input.program, count_step, &before);
        for (size_t i = 0; i < count; i++) {
          if (!strcmp(args[1], models[i]) ||
              (!strcmp(args[1], "65") && (!strcmp(models[i], "67") || !strcmp(models[i], "97"))))
            continue;
          measure(&input, models[i], &before);
        }
        measure(&input, "41cx", &before);
        if (input.tracks || !strcmp(args[1], "65") || !strcmp(args[1], "67") || !strcmp(args[1], "97"))
          measure(&input, "41-reader", &before);
        if (!strcmp(args[1], "65") && strrchr(input.path, '.') &&
            !strcmp(strrchr(input.path, '.'), ".prog"))
          measure(&input, "41-bundled", &before);
        if (before.prints && (!strcmp(args[1], "19c") || !strcmp(args[1], "95c") ||
                              !strcmp(args[1], "97")))
          measure(&input, "41-printer", &before);
      } else if (!strcmp(args[0], "measure-targets")) {
        counts before = {0};
        np_program_visit_listing(&input.program, count_step, &before);
        for (char *target = strtok(args[4], ","); target; target = strtok(NULL, ","))
          measure(&input, target, &before);
      } else if (!strcmp(args[0], "measure-bundled")) {
        counts before = {0};
        np_program_visit_listing(&input.program, count_step, &before);
        measure(&input, "41-bundled", &before);
      } else if (fields == 6 && (!strcmp(args[0], "run") || !strcmp(args[0], "trace") ||
                                 !strcmp(args[0], "library-trace") || !strcmp(args[0], "entry-trace"))) {
        run(&input, args[4], args[5], !strcmp(args[0], "trace") || !strcmp(args[0], "library-trace"),
            !strcmp(args[0], "library-trace"), !strcmp(args[0], "entry-trace"));
      } else if (!strcmp(args[0], "dump")) {
        dump(&input, args[4]);
      } else if (!strcmp(args[0], "origin")) {
        origin_map(&input, args[4]);
      }
    }
    puts("@end");
    fflush(stdout);
  }
  free(line);
  return EXIT_SUCCESS;
}
