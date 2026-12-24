/* SPDX-License-Identifier: GPL-2.0-or-later */
/* Where the Back Label window opens (native/back_window.h,
   pure geometry). A wide label is as wide as the emulator window and a tall
   one as tall, at the label's proportions in the client area; never more than
   half the work area in either dimension; beside the emulator window where
   there is room, and always whole on the work area. A remembered window
   counts while enough of it is on a work area. */
#include "back_window.h"
#include <assert.h>
#include <stdio.h>
#include <stdlib.h>
int main(void) {
  const np_back_rect work = {0, 0, 1920, 1040};    /* a 1920x1080 monitor above its 40 px taskbar */
  const np_back_rect wide = {100, 100, 916, 700};  /* the emulator window, 816 x 600 */
  np_back_rect out, same;
  /* A wide label (the 15C's, 2400 x 1500): as wide as the emulator window, at
     its own proportions, to the emulator window's right where the work area
     has room. */
  assert(np_back_window_place(&wide, 2400, 1500, 0, 0, &work, &out));
  assert(out.right - out.left == 816 && out.bottom - out.top == 510);
  assert(out.left == 928 && out.top == 100);
  /* A tall label (the HP-41's, 1200 x 2200): as tall as the emulator window. */
  const np_back_rect squat = {100, 100, 916, 580};  /* the emulator window, 816 x 480 */
  assert(np_back_window_place(&squat, 1200, 2200, 0, 0, &work, &out));
  assert(out.bottom - out.top == 480 && out.right - out.left == 262);
  assert(out.left == 928 && out.top == 100);
  /* Taller than half the work area would be: cut back to that, in proportion. */
  assert(np_back_window_place(&wide, 1200, 2200, 0, 0, &work, &out));
  assert(out.bottom - out.top == 520 && out.right - out.left == 284);
  /* An emulator window with no room to its right: the label opens to its left. */
  const np_back_rect right = {1000, 100, 1816, 700};
  assert(np_back_window_place(&right, 2400, 1500, 0, 0, &work, &out));
  assert(out.right - out.left == 816 && out.left == 172 && out.top == 100);
  /* None on either side: over the emulator window, from its corner. */
  const np_back_rect across = {0, 100, 1920, 700};
  assert(np_back_window_place(&across, 2400, 1500, 0, 0, &work, &out));
  assert(out.left == 0 && out.top == 100);
  /* Low on the screen: raised to stay whole on the work area. */
  const np_back_rect low = {100, 960, 916, 1036};
  assert(np_back_window_place(&low, 2400, 1500, 0, 0, &work, &out));
  assert(out.left == 928 && out.top == 530);
  /* Never more than half the work area in either dimension: a large emulator
     window scales the label down, keeping its proportions. */
  const np_back_rect big = {0, 0, 1700, 1000};
  assert(np_back_window_place(&big, 2400, 1500, 0, 0, &work, &out));
  long w = out.right - out.left, h = out.bottom - out.top;
  assert(w <= 960 && h <= 520 && w == 832 && h == 520);
  assert(labs(w * 1500 - h * 2400) <= 2400 && out.left == 0 && out.top == 0);
  assert(np_back_window_place(&big, 1200, 2200, 0, 0, &work, &out));
  w = out.right - out.left; h = out.bottom - out.top;
  assert(w == 284 && h == 520 && labs(w * 2200 - h * 1200) <= 2200);
  /* A tiny emulator window (minimized) gives a label as wide as half the
     work area, within both halves, on the work area. */
  const np_back_rect iconic = {-32000, -32000, -31840, -31972};
  assert(np_back_window_place(&iconic, 2400, 1500, 0, 0, &work, &out));
  assert(out.left == 0 && out.top == 0 && out.right == 832 && out.bottom == 520);
  /* The window's frame is allowed for: the window is as wide as the emulator
     window, and the client area inside it has the label's proportions. */
  const np_back_rect tallwork = {0, 0, 1920, 1200};   /* half of it leaves the framed window room */
  assert(np_back_window_place(&wide, 2400, 1500, 8, 40, &tallwork, &out));
  assert(out.left == 928 && out.top == 100 && out.right - out.left == 816 && out.bottom - out.top == 545);
  assert((out.right - out.left - 8) * 1500 == (out.bottom - out.top - 40) * 2400);
  assert(np_back_window_place(&squat, 1200, 2200, 8, 40, &tallwork, &out));
  assert(out.left == 928 && out.top == 100 && out.right - out.left == 248 && out.bottom - out.top == 480);
  assert((out.right - out.left - 8) * 2200 == (out.bottom - out.top - 40) * 1200);
  assert(np_back_window_place(&big, 2400, 1500, 8, 40, &tallwork, &out));
  w = out.right - out.left; h = out.bottom - out.top;
  assert(w == 904 && h == 600 && labs((w - 8) * 1500 - (h - 40) * 2400) <= 2400 && out.left == 0 && out.top == 0);
  /* The 15C's label (2400 x 1235) beside a calculator window wider than half
     the work area (817 of 1400), through an 8 x 26 frame: the client area is
     692 wide and 356 high (692 x 1235 / 2400 = 356.1), within half a pixel of
     the label's proportions. Rounding twice gave 355, over a pixel short. */
  const np_back_rect small_work = {0, 0, 1400, 1000}, calc15c = {0, 0, 817, 553};
  assert(np_back_window_place(&calc15c, 2400, 1235, 8, 26, &small_work, &out));
  assert(out.right - out.left == 700 && out.bottom - out.top == 356 + 26);
  /* Whichever side limits, the other is within half a pixel of the label's
     proportions, for any calculator window, label shape and frame. */
  for (long ew = 150; ew <= 2000; ew += 37)
    for (long lh = 300; lh <= 3000; lh += 211) {
      const np_back_rect calc = {0, 0, ew, ew * 2 / 3};
      if (!np_back_window_place(&calc, 2400, lh, 8, 26, &small_work, &out)) continue;
      long cw = out.right - out.left - 8, ch = out.bottom - out.top - 26;
      assert(out.right - out.left <= 700 && out.bottom - out.top <= 500);
      assert(2 * labs(cw * lh - ch * 2400) <= (lh > 2400 ? lh : 2400));
    }
  /* Nothing to place from is refused, leaving the caller's rectangle alone. */
  same = out;
  const np_back_rect empty = {0, 0, 0, 0};
  assert(!np_back_window_place(&wide, 0, 1500, 0, 0, &work, &out) && !memcmp(&same, &out, sizeof out));
  assert(!np_back_window_place(&wide, 2400, 1500, 0, 0, &empty, &out) && !memcmp(&same, &out, sizeof out));
  assert(!np_back_window_place(&wide, 2400, 1500, 0, 0, NULL, &out) && !memcmp(&same, &out, sizeof out));
  assert(!np_back_window_place(NULL, 2400, 1500, 0, 0, &work, &out) && !memcmp(&same, &out, sizeof out));
  /* A remembered window is used where it is while enough of it is on a work area. */
  const np_back_rect on = {300, 200, 820, 760}, off = {3000, 200, 3520, 760}, edge = {-400, 200, 118, 760};
  const np_back_rect sliver = {10, 200, 90, 760}, tiny = {0, 0, 100, 50}, taskbar = {0, 1030, 400, 1070};
  assert(np_back_rect_usable(&on, &work) && !np_back_rect_usable(&off, &work));
  assert(np_back_rect_usable(&edge, &work) && !np_back_rect_usable(&sliver, &work));
  assert(!np_back_rect_usable(&tiny, &work) && !np_back_rect_usable(&taskbar, &work));
  assert(!np_back_rect_usable(NULL, &work) && !np_back_rect_usable(&on, NULL));
  puts("PASS Back Label window default size (the emulator window's width or height, the label's proportions, at most half the work area), placement (beside, else over; whole on the work area), and when a remembered window counts");
  return 0;
}
