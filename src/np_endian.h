// SPDX-License-Identifier: GPL-3.0-only
// Copyright 2022 Eric Smith <spacewar@gmail.com>

#ifndef NP_ENDIAN_H
#define NP_ENDIAN_H

#include <stdbool.h>
#include <stdint.h>

bool host_is_big_endian(void);

uint16_t le_to_h_u16(uint16_t v);
uint32_t le_to_h_u32(uint32_t v);

#endif // NP_ENDIAN_H
