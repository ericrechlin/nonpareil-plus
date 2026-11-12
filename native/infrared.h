/* SPDX-License-Identifier: GPL-2.0-or-later */
#ifndef NP_INFRARED_H
#define NP_INFRARED_H
#include "core.h"
typedef void (*np_infrared_send_fn)(void *ref, uint8_t byte);
void np_infrared_transport(chip_t *chip, np_infrared_send_fn send, void *ref);
#endif
