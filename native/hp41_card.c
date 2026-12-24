/* SPDX-License-Identifier: GPL-2.0-or-later */
#include "hp41_card.h"
#include "hp41_program.h"
#include "hyster.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

static void card_error(np_prog_report *r, int status, const char *message) {
  r->status = status;
  snprintf(r->message, sizeof r->message, "%s", message);
}

size_t np_magcard_stamp_program(np_app *source, const np_program *program,
                                crc_card_side_t sides[2], np_prog_report *report) {
  if (!source || !program || !source->card_chip ||
      (strcmp(source->kml->model, "67") && strcmp(source->kml->model, "97"))) {
    card_error(report, NP_PROG_UNSUPPORTED, "A source HP-67 or HP-97 is needed to record the program.");
    return 0;
  }
  np_prog_options options = { .clear = true };
  if (np_program_load(source, program, &options, report) != NP_PROG_OK) return 0;
  int sw = !strcmp(source->kml->model, "67") ? 1 : 2;
  sim_set_switch(source->sim, sw, 0);
  sim_advance(source->sim, 10000);
  /* Stock ACT ROMs omit a second program track filled entirely with R/S,
     the initialized value of an unused step. */
  int used = program->count;
  int stop = sw == 1 ? 84 : 51;
  while (used > 112 && program->step[used - 1].count == 1 &&
         atoi(program->step[used - 1].code[0]) == stop)
    used--;
  size_t count = used > 112 ? 2 : 1;
  for (size_t i = 0; i < count; i++) {
    unsigned completed = source->card_completed;
    if (np_card_insert(source, NULL, true, false)) {
      for (unsigned slice = 0; slice < 400 && source->card_busy; slice++)
        sim_advance(source->sim, 10000);
    }
    const crc_card_side_t *side = source->card;
    if (!side || source->card_busy || source->card_completed != completed + 1 ||
        !side->dirty || (side->word[0] >> 24) != 3 + i) {
      card_error(report, NP_PROG_BAD_CODE, "The source ROM could not record the program card.");
      return 0;
    }
    sides[i] = *side;
  }
  return count;
}

bool np_hp41_card_prepare(np_app *app, bool program, np_prog_report *report) {
  if (!(np_capabilities(app) & NP_CAP_HP41_CARD_READER)) {
    card_error(report, NP_PROG_UNSUPPORTED, "Install the 82104A Card Reader in HP-41 port 4.");
    return false;
  }
  sim_advance(app->sim, 100000);
  np_hp41_room room;
  if (!np_hp41_room_for(app, 0, &room)) {
    card_error(report, NP_PROG_BAD_CODE, "The HP-41 memory layout could not be read.");
    return false;
  }
  np_script_report keys;
  if (strstr(np_display_text(app), "MEMORY LOST") &&
      np_script_run(app, "keys: #44\n", &keys) != NP_PROG_OK) {
    card_error(report, NP_PROG_MODE, keys.message);
    return false;
  }
  if (room.size < 26 && np_script_run(app, "xeq: SIZE\nkeys: 0 2 6\n", &keys) != NP_PROG_OK) {
    card_error(report, NP_PROG_MODE, keys.message);
    return false;
  }
  if (program && np_script_run(app, "keys: USER #31 #34 . .\n", &keys) != NP_PROG_OK) {
    card_error(report, NP_PROG_MODE, keys.message);
    return false;
  }
  return true;
}

static const char *rom_error(const char *display) {
  static const char *const errors[] = {
    "CHKSUM ERR", "CARD ERR", "DATA ERROR", "MALFUNCTION",
    "TRY AGAIN", "NO ROOM", "NONEXISTENT", "MEMORY LOST", "PROTECTED",
  };
  for (size_t i = 0; i < sizeof errors / sizeof errors[0]; i++)
    if (strstr(display, errors[i])) return errors[i];
  return NULL;
}

np_hp41_track_status np_hp41_card_read_track(np_app *app, const crc_card_side_t *side,
                                             np_prog_report *report) {
  char initial_display[64];
  snprintf(initial_display, sizeof initial_display, "%s", app ? np_display_text(app) : "");
  if (!app || !side || !hyster_insert(app->sim, side->word, CRC_MAX_WORD)) {
    card_error(report, NP_PROG_MODE, "The HP-41 card reader is unavailable or busy.");
    return NP_HP41_TRACK_FAILED;
  }
  chip_t *nut = sim_get_next_chip(app->sim, NULL);
  int awake_reg = sim_find_register(app->sim, nut, "awake");
  /* Run long enough for the stock ROM's translation, which happens after
     the last word and can take seconds of calculator time. Poll often
     enough to catch a checksum error displayed before a retry prompt. */
  const unsigned slice_cycles = 512;
  const unsigned max_slices = 2800;
  for (unsigned i = 0; i < max_slices; i++) {
    sim_advance(app->sim, slice_cycles);
    const char *display = np_display_text(app);
    const char *error = rom_error(display);
    if (error) {
      card_error(report, NP_PROG_BAD_CODE, error);
      return NP_HP41_TRACK_FAILED;
    }
    if (hyster_inserted(app->sim) || hyster_words_read(app->sim) != CRC_MAX_WORD)
      continue;
    /* The old RDY can reappear for one LCD refresh after the final word.
       A new prompt is actionable immediately. Give the ROM its processing
       budget before reporting an identical prompt as a genuine retry. */
    uint64_t awake = 1;
    bool asleep = awake_reg >= 0 && sim_read_register(app->sim, nut, awake_reg, 0, &awake) && !awake;
    if ((strcmp(display, initial_display) || asleep || i + 1 == max_slices) &&
        strstr(display, "RDY ") && strstr(display, " OF ")) {
      unsigned current = 0, total = 0;
      if (sscanf(strstr(display, "RDY "), "RDY %u OF %u", &current, &total) == 2 && current <= total) {
        report->status = NP_PROG_OK;
        snprintf(report->message, sizeof report->message, "Insert card side %u of %u.", current, total);
        return NP_HP41_TRACK_MORE;
      }
    }
    if (asleep) {
      card_error(report, NP_PROG_OK, "Card read complete.");
      return NP_HP41_TRACK_DONE;
    }
  }
  card_error(report, NP_PROG_BAD_CODE, "The HP-41 did not finish reading this card side.");
  return NP_HP41_TRACK_FAILED;
}

bool np_hp41_card_program(np_app *target, const crc_card_side_t *sides, size_t count,
                          uint8_t *bytes, size_t capacity, size_t *length, unsigned *features,
                          np_prog_report *report) {
  np_app *scratch = np_open_hp41_preflight(target);
  bool ok = np_hp41_card_program_scratch(scratch, sides, count, bytes, capacity, length,
                                        features, report);
  np_close_hp41_preflight(scratch);
  return ok;
}

bool np_hp41_card_program_scratch(np_app *scratch, const crc_card_side_t *sides, size_t count,
                                  uint8_t *bytes, size_t capacity, size_t *length, unsigned *features,
                                  np_prog_report *report) {
  *length = 0;
  if (!scratch) {
    card_error(report, NP_PROG_MODE, "Could not start the HP-41 card reader preview.");
    return false;
  }
  if (np_hp41_card_prepare(scratch, true, report)) {
    for (size_t i = 0; i < count; i++) {
      np_hp41_track_status status = np_hp41_card_read_track(scratch, &sides[i], report);
      if (i + 1 == count && status == NP_HP41_TRACK_DONE) {
        if (np_hp41_programs(scratch, NULL, 0) == 1)
          *length = np_hp41_program_bytes(scratch, 0, bytes, capacity);
        if (!*length) {
          card_error(report, NP_PROG_BAD_CODE, "The 82104A did not produce a program.");
        } else if (features) {
          np_hp41_listing *listing = malloc(sizeof *listing);
          *features = 0;
          if (listing) {
            int n = np_hp41_read_program(scratch, 0, listing);
            for (int j = 0; j < n; j++) {
              const char *step = listing->step[j].display;
              if (!strcmp(step, "7PRTX") || !strcmp(step, "ADV")) *features |= NP_HP41_CARD_PRINTS;
              if (!strcmp(step, "WDTA")) *features |= NP_HP41_CARD_WRITES_DATA;
              if (!strcmp(step, "MRG")) *features |= NP_HP41_CARD_MERGES;
              if (!strcmp(step, "7GTOI") || !strcmp(step, "7GSBI"))
                *features |= NP_HP41_CARD_INDIRECT_BRANCH;
            }
            free(listing);
          }
        }
      }
      if (status != NP_HP41_TRACK_MORE) break;
    }
  }
  if (!*length && report->status == NP_PROG_OK) report->status = NP_PROG_BAD_CODE;
  return *length != 0;
}

np_app *np_hp41_card_open_model(const np_app *target, const char *model) {
  const char *end = target->ncd + strlen(target->ncd);
  while (end > target->ncd && end[-1] != '/' && end[-1] != '\\') end--;
  char path[sizeof target->ncd + 20];
  snprintf(path, sizeof path, "%.*s../%s/%s.kml", (int)(end - target->ncd),
           target->ncd, model, model);
  np_app *source = np_open_for_keyboard(path);
  if (!source) {
    snprintf(path, sizeof path, "%.*s../%s-adaptive/%s.kml", (int)(end - target->ncd),
             target->ncd, model, model);
    source = np_open_for_keyboard(path);
  }
  if (!source) {
    snprintf(path, sizeof path, "%.*s../../faceplates/%s-adaptive/%s.kml",
             (int)(end - target->ncd), target->ncd, model, model);
    source = np_open_for_keyboard(path);
  }
  return source;
}

size_t np_hp41_card_record_listing(np_app *target, const np_program *program,
                                  crc_card_side_t sides[2], np_prog_report *report) {
  if (strcmp(program->model, "67") && strcmp(program->model, "97")) return 0;
  np_app *source = np_hp41_card_open_model(target, program->model);
  if (!source) {
    card_error(report, NP_PROG_UNSUPPORTED, "The bundled HP-67 or HP-97 source ROM could not be opened.");
    return 0;
  }
  size_t count = np_magcard_stamp_program(source, program, sides, report);
  np_close(source);
  return count;
}

static bool data_address(np_app *a, unsigned *address) {
  uint64_t control;
  if (!sim_read_ram(a->sim, 13, &control)) return false;
  *address = (control >> 12) & 0xfff;
  return *address >= 0xc0 && *address <= 0x200;
}

bool np_hp41_card_data(np_app *target, const crc_card_side_t *side, bool apply, np_prog_report *report) {
  np_hp41_room room;
  unsigned live_start;
  if (!np_hp41_room_for(target, 0, &room) || !data_address(target, &live_start) ||
      room.size < 26 || room.size > 319) {
    card_error(report, NP_PROG_MODE, "Set SIZE 026 or higher before reading a 67/97 data card.");
    return false;
  }
  np_app *scratch = np_open_hp41_preflight(target);
  if (!scratch) {
    card_error(report, NP_PROG_MODE, "Could not start the HP-41 card reader preview.");
    return false;
  }
  uint64_t before[319], after[319];
  char size[48];
  snprintf(size, sizeof size, "xeq: SIZE\nkeys: %d %d %d\n",
           room.size / 100, room.size / 10 % 10, room.size % 10);
  np_script_report keys;
  unsigned scratch_start;
  bool ok = np_hp41_card_prepare(scratch, false, report) &&
            np_script_run(scratch, size, &keys) == NP_PROG_OK &&
            data_address(scratch, &scratch_start) && scratch_start == live_start;
  for (int i = 0; ok && i < room.size; i++)
    ok = sim_read_ram(target->sim, live_start + i, &before[i]) &&
         sim_write_ram(scratch->sim, scratch_start + i, &before[i]);
  if (ok)
    ok = np_hp41_card_read_track(scratch, side, report) == NP_HP41_TRACK_DONE;
  for (int i = 0; ok && i < room.size; i++)
    ok = sim_read_ram(scratch->sim, scratch_start + i, &after[i]);
  np_close_hp41_preflight(scratch);
  if (!ok) {
    if (report->status == NP_PROG_OK || !report->message[0])
      card_error(report, NP_PROG_BAD_CODE, "The HP-41 data-card preview did not complete.");
    return false;
  }
  int changed = 0, first = room.size, last = 0;
  for (int i = 0; i < room.size; i++) {
    if (before[i] == after[i]) continue;
    if (first == room.size) first = i;
    last = i;
    changed++;
    if (apply) sim_write_ram(target->sim, live_start + i, &after[i]);
  }
  report->status = NP_PROG_OK;
  if (apply) {
    target->dirty = true;
    snprintf(report->message, sizeof report->message, "The 82104A restored the data registers from this card.");
  } else if (changed) {
    snprintf(report->message, sizeof report->message,
             "Read a data track through the 82104A. This changes %d data register%s in R%02d–R%02d.",
             changed, changed == 1 ? "" : "s", first, last);
  } else {
    snprintf(report->message, sizeof report->message,
             "Read a data track through the 82104A. The card values match the current data registers.");
  }
  return true;
}

bool np_hp41_data_track(np_app *app, const char *path, bool write, char *message, size_t capacity) {
  if (!(np_capabilities(app) & NP_CAP_HP41_CARD_READER)) {
    snprintf(message, capacity, "Install the 82104A Card Reader in port 4.");
    return false;
  }
  crc_card_side_t side = {0};
  if (write && !strstr(np_display_text(app), "RDY ")) {
    snprintf(message, capacity, "Run the program to its WDTA prompt before recording a blank track.");
    return false;
  }
  if (!write && (!np_magcard_read(path, true, &side) ||
      (side.word[0] >> 24 != 1 && side.word[0] >> 24 != 2 && side.word[0] >> 24 != 5))) {
    snprintf(message, capacity, "Choose an HP-41 or HP-67/97 data track XML file.");
    return false;
  }
  bool running = sim_running(app->sim);
  if (!running) sim_start(app->sim);
  np_release(app);
  bool ok = false;
  if (write) {
    if (hyster_insert_blank(app->sim)) {
      for (unsigned i = 0; i < 2800 && hyster_inserted(app->sim); i++)
        sim_advance(app->sim, 512);
      ok = hyster_written_track(app->sim, side.word, CRC_MAX_WORD) && side.word[0] >> 24 == 5;
    }
    if (!ok) {
      snprintf(message, capacity, "WDTA did not record a data track. Check the calculator display.");
    } else if (!(ok = np_magcard_write(path, &side))) {
      snprintf(message, capacity, "The track was recorded but the file could not be saved.");
    } else {
      sim_advance(app->sim, 10000);
      snprintf(message, capacity, "Data track recorded. %s", np_display_text(app));
    }
  } else {
    np_prog_report report;
    ok = np_hp41_card_read_track(app, &side, &report) != NP_HP41_TRACK_FAILED;
    snprintf(message, capacity, "%s", report.message);
  }
  if (!running) sim_stop(app->sim);
  return ok;
}
