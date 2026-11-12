/* SPDX-License-Identifier: GPL-3.0-only */
#ifndef NP_INFRARED_UDP_H
#define NP_INFRARED_UDP_H
#include "infrared.h"
typedef struct np_infrared_udp np_infrared_udp;
np_infrared_udp *np_infrared_udp_open(chip_t *chip, const char *peer,
                                      unsigned port);
/* Same datagram protocol and close/status functions, with raw 82143A
 * Helios bytes instead of infrared output. Only CHIP_HELIOS is accepted.
 * Callers close a link before destroying its chip or opening a replacement. */
np_infrared_udp *np_thermal_udp_open(chip_t *chip, const char *peer,
                                    unsigned port);
void np_infrared_udp_close(np_infrared_udp *link);
const char *np_infrared_udp_status(np_infrared_udp *link);
#endif
