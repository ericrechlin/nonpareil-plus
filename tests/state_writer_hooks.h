/* SPDX-License-Identifier: GPL-2.0-or-later */
#ifndef NP_STATE_WRITER_HOOKS_H
#define NP_STATE_WRITER_HOOKS_H

#include <stddef.h>

void np_writer_hooks_begin(size_t *live_before);
size_t np_writer_hooks_calls(void);
size_t np_writer_hooks_live(void);
size_t np_writer_hooks_peak(void);
void np_writer_hooks_fail_after(size_t n);

#endif
