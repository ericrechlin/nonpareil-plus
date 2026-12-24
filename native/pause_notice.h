/* SPDX-License-Identifier: GPL-2.0-or-later
 * Paused notice, shared by every frontend: pressing a
 * calculator key while the emulator is paused tells the user so, without a
 * dialog (a toast on Android, an on-screen banner on Win32 and the web).
 * The key press itself is handled exactly as before.
 */
#ifndef NP_PAUSE_NOTICE_H
#define NP_PAUSE_NOTICE_H
#include <stdbool.h>
#include <stdint.h>
#define NP_PAUSE_NOTICE_MS 2500u
/* The words every platform shows; each adds where its Pause command is. */
#define NP_PAUSE_NOTICE_TEXT "The calculator is paused"
typedef struct { uint64_t until; } np_pause_notice;
/* A calculator key (pointer on a key, or a mapped keyboard key) was pressed.
   Returns true when the notice is (re)shown: only while paused. */
static inline bool np_pause_notice_key(np_pause_notice *n, bool paused, bool calculator_key, uint64_t now_ms) {
  if (!n || !paused || !calculator_key) return false;
  n->until = now_ms + NP_PAUSE_NOTICE_MS;
  return true;
}
static inline bool np_pause_notice_visible(const np_pause_notice *n, bool paused, uint64_t now_ms) {
  return n && paused && now_ms < n->until;
}
/* Resuming hides the notice at once. */
static inline void np_pause_notice_clear(np_pause_notice *n) { if (n) n->until = 0; }
#endif
