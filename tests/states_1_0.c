/* SPDX-License-Identifier: GPL-2.0-or-later */
/* Opens one saved state in a new calculator, prints what the user is told and
   the display, and saves it again (tests/test_states_1_0.py compares both). */
#include "app.h"
#include <stdio.h>
int main(int argc, char **argv) {
  if (argc != 4) return 2;
  np_app *a = np_open(argv[1]);
  if (!a) {
    fprintf(stderr, "cannot open the calculator: %s\n", argv[1]);
    return 1;
  }
  bool ok = np_state_restore(a, argv[2]);
  printf("%s\n%s\n", np_state_notice(), ok ? np_display_text(a) : "");
  ok = ok && np_state_save(a, argv[3]);
  np_close(a);
  return ok ? 0 : 1;
}
