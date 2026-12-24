/* SPDX-License-Identifier: GPL-2.0-or-later */
#ifndef NP_HYSTER_H
#define NP_HYSTER_H

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

struct sim_t;

/* Native Nut card reader. A track is copied at insertion and belongs to the
   device until it passes the head or the motor stops. */
bool hyster_insert(struct sim_t *sim, const uint32_t *words, size_t count);
bool hyster_insert_blank(struct sim_t *sim);
bool hyster_written_track(struct sim_t *sim, uint32_t *words, size_t count);
bool hyster_inserted(struct sim_t *sim);
unsigned hyster_words_read(struct sim_t *sim);

#endif
