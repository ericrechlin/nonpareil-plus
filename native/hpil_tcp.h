/* SPDX-License-Identifier: GPL-2.0-or-later */
#ifndef NP_HPIL_TCP_H
#define NP_HPIL_TCP_H
#include "hpil.h"
typedef struct np_hpil_tcp np_hpil_tcp;
np_hpil_tcp *np_hpil_tcp_open(sim_t *sim, chip_t *chip, const char *peer,
                              unsigned outgoing, unsigned incoming);
void np_hpil_tcp_poll(np_hpil_tcp *link);
void np_hpil_tcp_close(np_hpil_tcp *link);
/* True when the link has frames queued to send or a connection pending. */
bool np_hpil_tcp_busy(np_hpil_tcp *link);
/* Waits up to the given time for incoming loop data, then polls. */
void np_hpil_tcp_wait(np_hpil_tcp *link, unsigned microseconds);
const char *np_hpil_tcp_status(np_hpil_tcp *link);
unsigned np_hpil_tcp_port(np_hpil_tcp *link);
#endif
