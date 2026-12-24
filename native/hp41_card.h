/* SPDX-License-Identifier: GPL-2.0-or-later */
#ifndef NP_HP41_CARD_H
#define NP_HP41_CARD_H

#include "magcard.h"
#include "program_loader.h"

/* Build card images by keying the listing into the stock source calculator
   and letting its ROM write both physical tracks as required. The caller
   supplies a disposable HP-67 or HP-97. */
size_t np_magcard_stamp_program(np_app *source, const np_program *program,
                                crc_card_side_t sides[2], np_prog_report *report);

/* Follow the 82104A handbook preparation on a disposable target. Data
   cards only need SIZE and RUN. Programs also use USER and append at END. */
bool np_hp41_card_prepare(np_app *app, bool program, np_prog_report *report);

typedef enum {
  NP_HP41_TRACK_FAILED,
  NP_HP41_TRACK_DONE,
  NP_HP41_TRACK_MORE,
} np_hp41_track_status;

/* Present one side through 0xFC and advance until the ROM finishes or
   requests the next side. The RAM on this disposable app may change. */
np_hp41_track_status np_hp41_card_read_track(np_app *app, const crc_card_side_t *side,
                                             np_prog_report *report);

enum {
  NP_HP41_CARD_PRINTS = 1, NP_HP41_CARD_WRITES_DATA = 2, NP_HP41_CARD_MERGES = 4,
  NP_HP41_CARD_INDIRECT_BRANCH = 8,
};

#define NP_HP41_CARD_INDIRECT_NOTICE "An indirect branch with a negative index can stop with NONEXISTENT on the reader."
bool np_hp41_card_program(np_app *target, const crc_card_side_t *sides, size_t count,
                          uint8_t *bytes, size_t capacity, size_t *length, unsigned *features,
                          np_prog_report *report);
/* Use an already opened, disposable calculator with the reader installed. */
bool np_hp41_card_program_scratch(np_app *scratch, const crc_card_side_t *sides, size_t count,
                                  uint8_t *bytes, size_t capacity, size_t *length, unsigned *features,
                                  np_prog_report *report);
np_app *np_hp41_card_open_model(const np_app *target, const char *model);
size_t np_hp41_card_record_listing(np_app *target, const np_program *program,
                                  crc_card_side_t sides[2], np_prog_report *report);
bool np_hp41_card_data(np_app *target, const crc_card_side_t *side, bool apply, np_prog_report *report);
/* Physical data track insertion while a program is waiting for its card.
   WRITE runs the reader's pending WDTA operation and saves the result. */
bool np_hp41_data_track(np_app *app, const char *path, bool write, char *message, size_t capacity);

#endif
