/* SPDX-License-Identifier: GPL-2.0-or-later */
#ifndef NP_HP41_DUMP_H
#define NP_HP41_DUMP_H
#include "app.h"
/* Number of complete, consecutive X-memory ranges, including base X-functions
 * RAM. -1 means unsupported model or a partial/nonconsecutive configuration. */
int np_hp41_xmem_count(sim_t *sim);
/* Adds missing standard ranges without touching existing values. Rejects a
 * partial/nonconsecutive layout, unsupported model or count > 3. */
bool np_hp41_ensure_xmem(sim_t *sim, unsigned count);
/* During native restore, installed modules may temporarily leave a gap. */
bool np_hp41_restore_xmem(sim_t *sim, unsigned count);
#endif
