/* SPDX-License-Identifier: GPL-2.0-or-later */
#ifndef NP_THERMAL_SERIAL_H
#define NP_THERMAL_SERIAL_H
#include "core.h"
typedef struct np_thermal_serial np_thermal_serial;
/* Explicit serial device, raw 8N1 with no flow control. Baud 0 selects 9600;
 * accepted rates are 1200,2400,4800,9600,19200,38400,57600,115200.
 * Only CHIP_HELIOS is accepted, and an existing transport is not replaced.
 * Poll on the simulator owner thread. Close before destroying the chip.
 * This output-only printer protocol requires no device acknowledgement. */
np_thermal_serial *np_thermal_serial_open(chip_t *chip, const char *device,
                                         unsigned baud);
void np_thermal_serial_poll(np_thermal_serial *link);
void np_thermal_serial_close(np_thermal_serial *link);
const char *np_thermal_serial_status(const np_thermal_serial *link);
#endif
