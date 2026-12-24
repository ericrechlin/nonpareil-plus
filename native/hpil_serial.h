/* SPDX-License-Identifier: GPL-3.0-only */
#ifndef NP_HPIL_SERIAL_H
#define NP_HPIL_SERIAL_H
#include "hpil.h"
typedef struct np_hpil_serial np_hpil_serial;
/* Explicit device only; baud is 115200 or 230400. Returns an asynchronously
 * handshaking link, or NULL for invalid arguments/open/configuration failure.
 * Bindings change only after CON acknowledgement. Poll on simulator owner thread.
 * Close the link before destroying its simulator/chip. */
np_hpil_serial *np_hpil_serial_open(sim_t *sim, chip_t *chip,
                                  const char *device, unsigned baud);
void np_hpil_serial_poll(np_hpil_serial *link);
void np_hpil_serial_close(np_hpil_serial *link);
const char *np_hpil_serial_status(const np_hpil_serial *link);
bool np_hpil_serial_ready(const np_hpil_serial *link);
/* Frames are queued, in flight or passed in the last
   half second. Real devices on the loop then need the calculator at 1x. */
bool np_hpil_serial_active(const np_hpil_serial *link);
#endif
