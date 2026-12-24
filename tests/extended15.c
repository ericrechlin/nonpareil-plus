/* SPDX-License-Identifier: GPL-2.0-or-later */
#include "app.h"
#include "firmware_open.h"
#include "state_io.h"
#include <string.h>
#define CHECK(x)                                                               \
  do {                                                                         \
    if (!(x)) {                                                                \
      fprintf(stderr, "15C extended: line %d: %s\n", __LINE__, #x);            \
      np_close(a);                                                             \
      return 1;                                                                \
    }                                                                          \
  } while (0)
static void press(np_app *a, int k) {
  sim_key(a->sim, k, true);
  sim_advance(a->sim, 5000);
  sim_key(a->sim, k, false);
  sim_advance(a->sim, 10000);
}
static void clear(np_app *a) {
  press(a, 43);
  press(a, 35);
}
static void high_index(np_app *a) {
  clear(a);
  press(a, 19);
  press(a, 19);
}
int main(int argc, char **argv) {
  if (argc != 2)
    return 2;
  np_app *a = np_test_open(argv[1]);
  CHECK(a);
  sim_advance(a->sim, 20000);
  press(a, 41);
  press(a, 35);
  /* DIM (i) allocates through R99, beyond stock HP-15C's R65 limit. */
  high_index(a);
  press(a, 42);
  press(a, 23);
  press(a, 24);
  CHECK((a->display[1] & 127) == 0x6f);
  CHECK((a->display[2] & 127) == 0x6f);
  high_index(a);
  press(a, 44);
  press(a, 25); /* STO I */
  press(a, 28);
  press(a, 44);
  press(a, 24); /* 5 STO (i) */
  clear(a);
  press(a, 45);
  press(a, 24);
  CHECK((a->display[1] & 127) == 0x6d);
  CHECK(np_state_save(a, "extended15-test.nst"));
  press(a, 19);
  press(a, 44);
  press(a, 24);
  CHECK(np_state_restore(a, "extended15-test.nst"));
  sim_advance(a->sim, 20000);
  clear(a);
  press(a, 45);
  press(a, 24);
  CHECK((a->display[1] & 127) == 0x6d);
  remove("extended15-test.nst");
  np_close(a);
  return 0;
}
