/* SPDX-License-Identifier: GPL-2.0-or-later */
/* The core library of the Nonpareil-Lite pages, linked whole (CMakeLists.txt): what is tested is
   that this program can be built. */
#include <stdio.h>
#include "back_art.h"
#include "lite_features.h"

/* Every page says here what its engine can run (lite/bridge.c). */
const bool np_lite_hp75 = true, np_lite_watch = true, np_lite_printer = true, np_lite_hp41 = true, np_lite_nut = true;
np_back_art np_lite_back_views[2];   /* lite/back.c */

int main(void) {
  puts("PASS the Nonpareil-Lite core links");
  return 0;
}
