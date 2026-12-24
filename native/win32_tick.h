/* SPDX-License-Identifier: GPL-2.0-or-later */
#ifndef NP_WIN32_TICK_H
#define NP_WIN32_TICK_H
#include <stdint.h>
/* Seconds forwarded by one Win32 WM_TIMER dispatch. GetTickCount64 is the
 * baseline: the full delta since the previous dispatch is passed to np_tick,
 * so time between dispatches (window minimized, a modal loop, timer
 * coalescing) reaches the Time module through np_tick's constant-time
 * catch-up. A clock value behind the baseline forwards nothing. Pause stops
 * the simulator, so np_tick ignores the deltas delivered while paused. */
static inline double np_win32_timer_seconds(uint64_t now, uint64_t last) {
  return (now >= last ? now - last : 0) / 1000.0;
}
#endif
