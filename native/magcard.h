/* SPDX-License-Identifier: GPL-2.0-or-later */
#ifndef NP_MAGCARD_H
#define NP_MAGCARD_H

#include "app.h"
#include "crc.h"

/* Nonpareil XML representation of one 28-bit magnetic card side. */
bool np_magcard_read(const char *path, bool protect, crc_card_side_t *side);
bool np_magcard_write(const char *path, const crc_card_side_t *side);

#endif
