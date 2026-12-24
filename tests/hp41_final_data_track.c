/* SPDX-License-Identifier: GPL-2.0-or-later */
#include "app.h"
#include "hp41_card.h"
#include <stdio.h>
#include <string.h>

int main(int argc, char **argv) {
  if (argc != 3) return 2;
  np_app *a = np_open_for_keyboard(argv[1]);
  if (!a || !np_module_load(a, argv[2])) return 2;
  sim_advance(a->sim, 100000);
  np_script_report keys;
  if (np_script_run(a, "keys: #44\nxeq: SIZE\nkeys: 0 2 6\nxeq: WDTA\n",
                    &keys) != NP_PROG_OK) return 2;
  const char *paths[] = {"wdta-final-1.xml", "wdta-final-2.xml"};
  char message[256];
  for (unsigned i = 0; i < 2; i++)
    if (!np_hp41_data_track(a, paths[i], true, message, sizeof message)) return 2;
  sim_stop(a->sim);
  for (unsigned i = 0; i < 2; i++) {
    if (!np_hp41_data_track(a, paths[i], false, message, sizeof message) ||
        sim_running(a->sim)) return 2;
    printf("Read side %u: %s [%s]\n", i + 1, message, np_display_text(a));
    remove(paths[i]);
  }
  bool requested_more = strstr(message, "Insert card side") != NULL;
  sim_start(a->sim);
  sim_advance(a->sim, 10000);
  printf("Without inserting another card: [%s]\n", np_display_text(a));
  bool finished = strstr(np_display_text(a), "0.0000") != NULL;
  np_close(a);
  return finished ? requested_more : 2;
}
