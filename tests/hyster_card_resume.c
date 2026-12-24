/* SPDX-License-Identifier: GPL-2.0-or-later */
#include "app.h"
#include "crc.h"
#include "hyster.h"
#include "program_loader.h"
#include <stdio.h>
#include <string.h>

int main(int argc, char **argv) {
  if (argc != 3) return 2;
  np_app *a = np_open_for_keyboard(argv[1]);
  if (!a || !np_module_load(a, argv[2])) return 2;
  sim_advance(a->sim, 100000);
  np_script_report report;
  if (np_script_run(a, "keys: #44\nxeq: SIZE\nkeys: 0 2 6\nxeq: WDTA\n",
                    &report) != NP_PROG_OK ||
      !strstr(np_display_text(a), "RDY 01 OF 02") || !hyster_insert_blank(a->sim))
    return 2;
  for (unsigned i = 0; i < 100000 && hyster_words_read(a->sim) < 4; i++)
    sim_advance(a->sim, 1);
  if (hyster_words_read(a->sim) != 4 || !hyster_inserted(a->sim)) return 2;
  const char *path = "hyster-card-resume.nst";
  if (!np_state_save(a, path)) return 2;
  np_app *b = np_open_for_keyboard(argv[1]);
  if (!b || !np_state_restore(b, path)) return 2;
  remove(path);
  printf("At save: 4 words, card inserted. After restore: %u words, inserted=%d\n",
         hyster_words_read(b->sim), hyster_inserted(b->sim));
  sim_advance(a->sim, 250000);
  sim_advance(b->sim, 250000);
  uint32_t control[CRC_MAX_WORD], resumed[CRC_MAX_WORD];
  if (!hyster_written_track(a->sim, control, CRC_MAX_WORD)) return 2;
  bool written = hyster_written_track(b->sim, resumed, CRC_MAX_WORD);
  printf("Complete tracks: uninterrupted=1, resumed=%d\n", written);
  np_close(b);
  np_close(a);
  return written && !memcmp(control, resumed, sizeof control) ? 0 : 1;
}
