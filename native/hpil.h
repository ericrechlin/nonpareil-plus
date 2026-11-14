/* SPDX-License-Identifier: GPL-2.0-or-later */
#ifndef NP_HPIL_H
#define NP_HPIL_H
#include "core.h"
typedef bool (*np_hpil_send_fn)(void *ref, uint16_t frame);
void np_hpil_transport(chip_t *chip, np_hpil_send_fn send, void *ref);
bool np_hpil_transport_owned(chip_t *chip, np_hpil_send_fn send, void *ref);
void np_hpil_auto_idy(chip_t *chip, bool enabled);
bool np_hpil_auto_idy_enabled(chip_t *chip);
void np_hpil_receive(sim_t *sim, chip_t *chip, uint16_t frame);
void np_hpil_write(sim_t *sim, chip_t *chip, unsigned reg, uint8_t value);
uint8_t np_hpil_read(sim_t *sim, chip_t *chip, unsigned reg);
/* True while a frame sent by the calculator is travelling round an attached
   loop (V41 Hpil::IsFrameInTransfer, controller origin). */
bool np_hpil_in_transfer(chip_t *chip);
#endif
