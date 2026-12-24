/* SPDX-License-Identifier: GPL-2.0-or-later */
#ifndef NP_TEST_FIRMWARE_OPEN_H
#define NP_TEST_FIRMWARE_OPEN_H
/* Open a calculator and, when NP_TEST_FIRMWARE names one, cold-start that firmware
   of the model (the 15C Max and 16C Extended are firmware choices of the 15C and
   16C, not models of their own: native/firmware.h). Returns NULL when the model or
   the firmware does not open. */
#include "app.h"
#include "firmware.h"
#include <stdlib.h>
static inline np_app *np_test_open(const char *kml) {
  np_app *a = np_open(kml);
  const char *fw = getenv("NP_TEST_FIRMWARE");
  if (a && fw && *fw && !np_firmware_select(a, fw)) return NULL;
  return a;
}
#endif
