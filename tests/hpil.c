/* SPDX-License-Identifier: GPL-2.0-or-later */
#include "hpil.h"
#include "app.h"
#include "state_io.h"
#include "arch.h"
#include "digit_ops.h"
#include "proc_int.h"
#include "proc_nut.h"
#define CHECK(x)                                                               \
  do {                                                                         \
    if (!(x)) {                                                                \
      fprintf(stderr, "HPIL line %d: %s\n", __LINE__, #x);                     \
      np_close(a);                                                             \
      return 1;                                                                \
    }                                                                          \
  } while (0)
static unsigned sent, last;
static bool capture(void *ref, uint16_t frame) {
  sent++;
  last = frame;
  return true;
}
static void key(np_app *a, int k) {
  np_key(a, k, true);
  sim_advance(a->sim, 1000);
  np_key(a, k, false);
  sim_advance(a->sim, 5000);
}
int main(int argc, char **argv) {
  if (argc != 3)
    return 2;
  np_app *a = np_open(argv[1]);
  CHECK(a);
  CHECK(np_module_load(a, argv[2]));
  sim_advance(a->sim, 100000);
  key(a, 8);
  key(a, '2');
  key(a, 13);
  key(a, '3');
  key(a, '+');
  sim_advance(a->sim, 50000);
  bool five = false;
  for (int i = 0; i < 12; i++)
    five |= (a->display[i] & 0x3fff) == 0x88d;
  CHECK(five);
  nut_reg_t *n = get_chip_data(a->sim->first_chip);
  chip_t *chip = n->grapenuts_chip;
  CHECK(chip);
  sim_stop(a->sim);
  np_hpil_write(a->sim, chip, 0, 1);
  np_hpil_write(a->sim, chip, 1, 1);
  CHECK(n->ext_flag[EF_HPIL_ORAV]);
  np_hpil_write(a->sim, chip, 2, 0x55);
  CHECK(np_hpil_read(a->sim, chip, 2) == 0x55);
  CHECK(!n->ext_flag[EF_HPIL_FRAV]);
  np_hpil_transport(chip, capture, NULL);
  np_hpil_write(a->sim, chip, 0, 0x40);
  np_hpil_write(a->sim, chip, 1, 0xc1);
  np_hpil_write(a->sim, chip, 2, 0x23);
  CHECK(last == 0x623);
  CHECK(!n->ext_flag[EF_HPIL_ORAV]);
  np_hpil_receive(a->sim, chip, 0x623);
  CHECK(n->ext_flag[EF_HPIL_ORAV]);
  np_hpil_receive(a->sim, chip, 0x490);
  CHECK(last == 0x500);
  np_hpil_receive(a->sim, chip, 0x500);
  CHECK(n->ext_flag[EF_HPIL_IFCR]);
  CHECK(np_hpil_read(a->sim, chip, 2) == 0x90);
  n->c[0] = 5;
  n->c[1] = 10;
  n->op_fcn[0x3c0](a->sim, 0x3c0);
  CHECK(np_hpil_read(a->sim, chip, 7) == 0xa5);
  n->selpf = 7;
  n->selpf_fcn[7](a->sim, 0x03a);
  CHECK(n->c[0] == 5 && n->c[1] == 10);
  np_hpil_write(a->sim, chip, 3, 0x40);
  n->awake = false;
  n->display_enable = true;
  np_hpil_receive(a->sim, chip, 0x723);
  CHECK(n->awake);
  CHECK(sent >= 2);
  n->awake=false; n->display_enable=true;
  np_hpil_auto_idy(chip,false);
  unsigned previous=sent;
  for(unsigned i=0;i<200;i++)sim_single_cycle(a->sim);
  CHECK(sent==previous);
  np_hpil_auto_idy(chip,true);
  for(unsigned i=0;i<200;i++)sim_single_cycle(a->sim);
  CHECK(sent>previous&&last==0x6c0);
  np_hpil_auto_idy(chip,false);
  np_hpil_transport(chip, NULL, NULL);
  CHECK(np_state_save(a, "hpil-test.nst"));
  np_close(a);
  a = np_open(argv[1]);
  CHECK(a);
  CHECK(np_state_restore(a, "hpil-test.nst"));
  n = get_chip_data(a->sim->first_chip);
  CHECK(n->grapenuts_chip);
  CHECK(!np_hpil_auto_idy_enabled(n->grapenuts_chip));
  CHECK(np_hpil_read(a->sim, n->grapenuts_chip, 7) == 0xa5);
  CHECK(n->selpf == 7);
  remove("hpil-test.nst");
  np_close(a);
  return 0;
}
