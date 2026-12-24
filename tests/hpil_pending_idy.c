/* SPDX-License-Identifier: GPL-2.0-or-later */
#include "app.h"
#include "arch.h"
#include "digit_ops.h"
#include "hpil.h"
#include "proc_int.h"
#include "proc_nut.h"
#include <stdio.h>

static bool capture(void *ref, uint16_t frame) {
  unsigned *sent = ref;
  if (frame == 0x6c0) ++*sent;
  return true;
}

int main(int argc, char **argv) {
  if (argc != 3) return 2;
  np_app *a = np_open(argv[1]);
  if (!a || !np_module_load(a, argv[2]) || !a->hpil_chip) return 2;
  chip_t *il = a->hpil_chip;
  nut_reg_t *n = get_chip_data(sim_get_next_chip(a->sim, NULL));
  np_hpil_write(a->sim, il, 0, 0x40);
  np_hpil_write(a->sim, il, 3, 0x40);
  np_hpil_auto_idy(il, true);
  n->awake = false;
  n->display_enable = true;
  unsigned sent = 0;
  np_hpil_transport(il, capture, &sent);
  sim_event(a->sim, il, event_cycle, 0, 0, NULL);
  if (sent != 1 || !np_hpil_in_transfer(il) || (np_hpil_read(a->sim, il, 1) & 7))
    return 2;
  /* The peer has accepted the frame but has not returned it. Advance to the
     next automatic IDY poll without supplying a reply from the transport. */
  for (unsigned i = 0; i < 68; i++) sim_event(a->sim, il, event_cycle, 0, 0, NULL);
  unsigned status = np_hpil_read(a->sim, il, 1) & 7;
  bool waiting = np_hpil_in_transfer(il);
  printf("Peer received %u IDY, returned 0. Controller waiting=%d, "
         "receive/status bits=%x\n", sent, waiting, status);
  np_hpil_transport(il, NULL, NULL);
  np_close(a);
  return waiting && !status ? 0 : 1;
}
