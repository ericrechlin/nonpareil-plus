/* SPDX-License-Identifier: GPL-2.0-or-later */
#include "app.h"
#include "card_library.h"
#include "hp41_program.h"
#include "hyster.h"
#include "magcard.h"
#include "memory_edit.h"
#include "program_loader.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#define CHECK(c) do { if (!(c)) { \
  fprintf(stderr, "%d: %s [display %s]\n", __LINE__, #c, a ? np_display_text(a) : ""); \
  exit(1); \
} } while (0)

static void run(np_app *a, const char *script) {
  np_script_report r;
  if (np_script_run(a, script, &r) != NP_PROG_OK) {
    fprintf(stderr, "%s\n%s\n", r.message, r.log);
    exit(1);
  }
}

static bool feed(np_app *a, const crc_card_side_t *side) {
  if (!hyster_insert(a->sim, side->word, CRC_MAX_WORD)) return false;
  for (unsigned i = 0; i < 300 && hyster_inserted(a->sim); i++)
    sim_advance(a->sim, 500);
  sim_advance(a->sim, 16000);
  return !hyster_inserted(a->sim) && hyster_words_read(a->sim) == CRC_MAX_WORD;
}

int main(int argc, char **argv) {
  if (argc != 9) return 2;
  np_app *a = np_open_for_keyboard(argv[1]);
  CHECK(a);

  np_card_library *hp65 = np_card_library_open(argv[7]);
  CHECK(hp65 != NULL);
  size_t selected = 0;
  while (selected < np_card_count(hp65) && strcmp(np_card_entry_at(hp65, selected)->card, "AV1-14A"))
    selected++;
  CHECK(selected < np_card_count(hp65));
  char detail[384], ticket[NP_CARD_TRANSLATION_TICKET], path[4200];
  if (!strcmp(a->kml->model, "41cx")) {
    size_t staged = 0;
    while (staged < np_card_count(hp65) &&
           strcmp(np_card_entry_at(hp65, staged)->card, "AV1-24A"))
      staged++;
    CHECK(staged < np_card_count(hp65));
    sim_advance(a->sim, 100000);
    CHECK(np_card_hp41_offer(a, hp65, staged, true, NULL, ticket, detail, sizeof detail));
    CHECK(strstr(detail, "translated HP-65 program"));
    CHECK(np_hp41_programs(a, NULL, 0) == 0);
    CHECK(np_card_hp41_load(a, hp65, staged, true, NULL, ticket, detail, sizeof detail));
    CHECK(np_hp41_programs(a, NULL, 0) == 1);
    CHECK(!np_card_hp41_load(a, hp65, staged, true, NULL, ticket, detail, sizeof detail));
    np_close(a);
    a = np_open_for_keyboard(argv[1]);
    CHECK(a);
  }
  CHECK(np_card_translation_candidate(a, np_card_entry_at(hp65, selected)));
  CHECK(np_card_hp41_preview(a, hp65, selected, true, NULL, ticket, detail, sizeof detail) ==
        NP_CARD_HP41_BLOCKED);
  CHECK(strstr(detail, "port 4"));
  CHECK(np_module_load(a, argv[2]));
  sim_advance(a->sim, 100000);
  run(a, "keys: #44\nxeq: SIZE\nkeys: 0 2 5\n");
  CHECK(np_card_hp41_preview(a, hp65, selected, true, NULL, ticket, detail, sizeof detail) ==
        NP_CARD_HP41_BLOCKED);
  CHECK(strstr(detail, "SIZE 026"));
  run(a, "xeq: SIZE\nkeys: 0 2 6 USER\n");
  CHECK(np_card_translation_offer(a, hp65, selected, true, ticket, detail, sizeof detail));
  CHECK(strstr(detail, "SIZE at 026") && strstr(detail, "examples in HP's manual"));
  CHECK(strstr(detail, "GTO \"AV1-14A\"") && strstr(detail, "press A–E"));
  CHECK(np_hp41_programs(a, NULL, 0) == 0);
  CHECK(!np_card_translation_load(a, hp65, selected, true, "wrong", detail, sizeof detail));
  CHECK(np_hp41_programs(a, NULL, 0) == 0);
  CHECK(np_card_data_path(hp65, selected, path, sizeof path));
  np_card_hp41_job *job = np_card_hp41_job_create(a, path);
  CHECK(job != NULL);
  const char *proof = np_card_hp41_job_run(job);
  CHECK(proof && *proof && *proof != '\n');
  CHECK(np_card_hp41_offer(a, hp65, selected, false, proof, ticket, detail, sizeof detail));
  CHECK(strstr(detail, "Your own card"));
  CHECK(np_card_hp41_load(a, hp65, selected, false, proof, ticket, detail, sizeof detail));
  CHECK(np_hp41_programs(a, NULL, 0) == 1);
  CHECK(!np_card_hp41_load(a, hp65, selected, false, proof, ticket, detail, sizeof detail));
  CHECK(np_hp41_programs(a, NULL, 0) == 1);
  CHECK(np_card_translation_offer(a, hp65, selected, true, ticket, detail, sizeof detail));
  CHECK(strstr(detail, "GTO \"CRD"));
  CHECK(np_card_translation_load(a, hp65, selected, true, ticket, detail, sizeof detail));
  CHECK(np_hp41_programs(a, NULL, 0) == 2);
  run(a, "alpha: EE1-15A\n");
  char alpha[NP_MEM_ALPHA_CAPACITY + 1];
  CHECK(np_mem_alpha_read(a, alpha) == NP_MEM_OK && !strcmp(alpha, "EE1-15A"));
  np_card_hp41_job_free(job);
  np_card_library_close(hp65);
  np_close(a);
  a = np_open_for_keyboard(argv[1]);
  CHECK(a && np_module_load(a, argv[2]));
  sim_advance(a->sim, 100000);
  /* The 41C and 41CV reader ROMs report TRY AGAIN for MA-01A's two tracks. */
  if (!strcmp(a->kml->model, "41cx")) {
    run(a, "keys: #44\nxeq: SIZE\nkeys: 0 2 6\n");
    np_card_library *math = np_card_library_open(argv[8]);
    CHECK(math != NULL);
    selected = 0;
    while (selected < np_card_count(math) && strcmp(np_card_entry_at(math, selected)->file, "MA-01A.xml"))
      selected++;
    CHECK(selected < np_card_count(math));
    CHECK(np_card_preview_hp41(a, math, selected, detail, sizeof detail));
    CHECK(strstr(detail, "SF 00") && strstr(detail, "DEG") && strstr(detail, "FIX 2"));
    CHECK(np_card_load_report(a, math, selected, detail, sizeof detail));
    CHECK(strstr(detail, "SF 00") && strstr(detail, "DEG") && strstr(detail, "FIX 2"));
    np_card_library_close(math);
    np_close(a);
    a = np_open_for_keyboard(argv[1]);
    CHECK(a && np_module_load(a, argv[2]));
    sim_advance(a->sim, 100000);
  }
  run(a, "keys: #44\nxeq: SIZE\nkeys: 0 2 6 USER\n");

  /* Existing unsigned HP-41 RAW import and the new 67/97 hardware input
     coexist. GTO .. is the handbook's append procedure. */
  CHECK(np_hp41_import_raw(a, argv[3]));
  CHECK(np_hp41_programs(a, NULL, 0) == 1);
  run(a, "keys: #31 #34 . .\n");

  crc_card_side_t first, second;
  CHECK(np_magcard_read(argv[4], true, &first));
  CHECK(np_magcard_read(argv[5], true, &second));

  crc_card_side_t damaged = first;
  damaged.word[33] ^= 1;
  CHECK(feed(a, &damaged));
  CHECK(strstr(np_display_text(a), "RDY 01 OF 02"));
  CHECK(feed(a, &first));
  CHECK(strstr(np_display_text(a), "RDY 02 OF 02"));
  CHECK(feed(a, &second));
  sim_advance(a->sim, 450000);
  CHECK(np_hp41_programs(a, NULL, 0) == 2);

  np_hp41_listing *listing = malloc(sizeof *listing);
  CHECK(listing && np_hp41_read_program(a, 1, listing) > 70);
  printf("ROM translated %d steps (%d bytes) from both tracks\n", listing->count, listing->bytes);
  bool numeric_label = false, compatibility_function = false;
  for (int i = 0; i < listing->count; i++) {
    const char *line = listing->step[i].display;
    numeric_label |= !strcmp(line, "LBL 10");
    compatibility_function |= !strcmp(line, "7PRTX") || !strcmp(line, "7CLREG");
  }
  CHECK(numeric_label && compatibility_function);
  CHECK(!strcmp(listing->step[2].display, "LBL a"));
  CHECK(!strcmp(listing->step[27].display, "LBL A"));
  free(listing);
  np_close(a);

  /* A real HP-67 ROM writes the data fixture. The 82104A must read its
     physical track and restore the matching HP-41 data registers. */
  a = np_open_for_keyboard(argv[6]);
  CHECK(a);
  sim_advance(a->sim, 100000);
  run(a, "keys: 1 2 STO 0 7 STO 1 #31 #41\n");
  CHECK(np_card_insert(a, NULL, true, false));
  for (unsigned i = 0; i < 400 && a->card_busy; i++) sim_advance(a->sim, 10000);
  CHECK(!a->card_busy && a->card && ((crc_card_side_t *)a->card)->dirty);
  crc_card_side_t data = *(crc_card_side_t *)a->card;
  CHECK(data.word[0] >> 24 == 1);
  np_close(a);

  a = np_open_for_keyboard(argv[1]);
  CHECK(a && np_module_load(a, argv[2]));
  sim_advance(a->sim, 100000);
  run(a, "keys: #44\nxeq: SIZE\nkeys: 0 2 6\n");
  CHECK(feed(a, &data));
  sim_advance(a->sim, 450000);
  run(a, "keys: RCL 0 0 => 12.0000\nkeys: RCL 0 1 => 7.0000\n");
  CHECK(!np_hp41_programs(a, NULL, 0));

  /* Moving Average's B entry uses WDTA. Record the first track from the
     actual 82104A ROM, then check it with the same reader. */
  run(a, "xeq: WDTA\n");
  CHECK(strstr(np_display_text(a), "RDY 01 OF 02"));
  CHECK(hyster_insert_blank(a->sim));
  for (unsigned i = 0; i < 2800 && hyster_inserted(a->sim); i++)
    sim_advance(a->sim, 512);
  crc_card_side_t written = {0};
  CHECK(hyster_written_track(a->sim, written.word, CRC_MAX_WORD));
  sim_advance(a->sim, 16000);
  CHECK(strstr(np_display_text(a), "RDY 02 OF 02"));
  CHECK(hyster_insert_blank(a->sim));
  for (unsigned i = 0; i < 2800 && hyster_inserted(a->sim); i++)
    sim_advance(a->sim, 512);
  crc_card_side_t written2 = {0};
  CHECK(hyster_written_track(a->sim, written2.word, CRC_MAX_WORD));
  np_close(a);
  a = np_open_for_keyboard(argv[1]);
  CHECK(a && np_module_load(a, argv[2]));
  sim_advance(a->sim, 100000);
  run(a, "keys: #44\nxeq: SIZE\nkeys: 0 2 6\n");
  CHECK(feed(a, &written));
  CHECK(strstr(np_display_text(a), "RDY 02 OF 02"));
  CHECK(feed(a, &written2));
  run(a, "keys: RCL 0 0 => 12.0000\nkeys: RCL 0 1 => 7.0000\n");
  np_close(a);
  return 0;
}
