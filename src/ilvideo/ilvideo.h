/* SPDX-License-Identifier: GPL-2.0-or-later
 * The HP-92198 80-column video interface on HP-IL (ILVideo80): a C version
 * of Emu71+'s ilvideo/Vid80Dev.cpp and the HP-IL device engine it is built
 * on, ILPer's CIldevBase (J-F Garnier and Christoph Giesselink). The screen
 * memory is Emu71+'s (vid80_display.c, terminal.h).
 *
 * Plain data, no pointers: the whole struct is saved with the calculator.
 */
#ifndef NP_ILVIDEO_H
#define NP_ILVIDEO_H
#include <stdbool.h>
#include <stdint.h>
#include "terminal.h"

typedef struct {
  /* CIldevBase */
  uint8_t aid, defaddr;      /* accessory ID; address after AAU */
  uint16_t status;           /* HP-IL status bytes for SST */
  uint8_t addr, addr2nd;     /* primary, secondary address (bit 7: assigned) */
  uint8_t fstate;            /* listener/talker state, as CIldevBase */
  uint8_t ptsdi, ptssi;      /* device ID and status output pointers */
  bool auto_ext_addr;
  uint16_t talker_frame;
  /* the HP-92198 */
  Terminal screen;
  int host_cols, host_rows;  /* the grid the user chose */
} np_ilvideo;

void np_ilvideo_init(np_ilvideo *v, int cols, int rows);
void np_ilvideo_resize(np_ilvideo *v, int cols, int rows);
void np_ilvideo_reset_address(np_ilvideo *v);
/* One frame through the device; returns the frame it passes on. */
uint16_t np_ilvideo_frame(np_ilvideo *v, uint16_t frame);
/* The device and its screen as bytes, the same on every host: at most
   NP_ILVIDEO_STATE_MAX. Save returns the length (0: too small); load is
   true when it took them, and leaves the device as it was if not. */
#define NP_ILVIDEO_STATE_MAX \
  (16 + 17 * 4 + TERMINAL_BUFFER_ROWS * TERMINAL_MAX_COLS + TERMINAL_BUFFER_ROWS)
size_t np_ilvideo_save(const np_ilvideo *v, uint8_t *out, size_t size);
bool np_ilvideo_load(np_ilvideo *v, const uint8_t *in, size_t size);
#endif
