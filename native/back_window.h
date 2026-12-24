/* SPDX-License-Identifier: GPL-2.0-or-later */
#ifndef NP_BACK_WINDOW_H
#define NP_BACK_WINDOW_H
/* Where the Back Label window opens (win32.c).
   Pure geometry, shared by the Win32 shell and its host test, as
   aspect_sizing.h is. Rectangles are window rectangles in screen pixels;
   frame_w and frame_h are what the window's frame takes off its width and
   height (window minus client area). */
#include <math.h>
#include <stdbool.h>
#include <string.h>
typedef struct { long left, top, right, bottom; } np_back_rect;
/* The smallest the window can be made (WM_GETMINMAXINFO). */
enum { NP_BACK_WINDOW_MIN_W = 180, NP_BACK_WINDOW_MIN_H = 120 };

/* The window a back label of design size dw x dh opens with: the first time,
   and whenever nothing usable is remembered. The label shows in the client
   area: a wide label (dw >= dh) is as wide as the emulator window, a tall one
   as tall as it (half the work area in that dimension when the emulator
   window is tiny, minimized), at the label's own proportions. Never more
   than half the work area in either dimension: the dimension that limits
   scales the label down. It opens beside the emulator window where the work
   area has room, to its right first, then to its left, else over it from the
   emulator window's corner; always whole inside the work area. */
static inline bool np_back_window_place(const np_back_rect *emulator, long dw, long dh,
                                         long frame_w, long frame_h,
                                         const np_back_rect *work, np_back_rect *out) {
  if (!emulator || !work || !out || dw <= 0 || dh <= 0 || frame_w < 0 || frame_h < 0 ||
      work->right <= work->left || work->bottom <= work->top)
    return false;
  long half_w = (work->right - work->left) / 2, half_h = (work->bottom - work->top) / 2;
  long emulator_w = emulator->right - emulator->left, emulator_h = emulator->bottom - emulator->top;
  long w, h, cw, ch;   /* window, and the client area the label fills */
  if (dw >= dh) {
    cw = (emulator_w >= 200 ? emulator_w : half_w) - frame_w;
    ch = lround((double)cw * dh / dw);
  } else {
    ch = (emulator_h >= 200 ? emulator_h : half_h) - frame_h;
    cw = lround((double)ch * dw / dh);
  }
  w = cw + frame_w; h = ch + frame_h;
  if (w > half_w || h > half_h) {
    /* The client area the halves leave. The side that limits takes all of its
       room; the other follows at the label's proportions, rounded once from
       the label's own size. (Scaling the side already rounded above, then
       truncating, came out more than a pixel short: a 15C label 692 x 355
       instead of 692 x 356.) */
    long room_w = half_w - frame_w, room_h = half_h - frame_h;
    if (room_w <= 0 || room_h <= 0) return false;
    if ((long long)room_w * dh <= (long long)room_h * dw) { cw = room_w; ch = lround((double)room_w * dh / dw); }
    else { ch = room_h; cw = lround((double)room_h * dw / dh); }
    w = cw + frame_w; h = ch + frame_h;
  }
  const long gap = 12;
  long left;
  if (emulator->right + gap + w <= work->right) left = emulator->right + gap;
  else if (emulator->left - gap - w >= work->left) left = emulator->left - gap - w;
  else left = emulator->left;
  if (left < work->left) left = work->left;
  if (left + w > work->right) left = work->right - w;  /* w is at most half the work area */
  long top = emulator->top;
  if (top < work->top) top = work->top;
  if (top + h > work->bottom) top = work->bottom - h;
  *out = (np_back_rect){left, top, left + w, top + h};
  return true;
}

/* Whether a remembered window counts as it is: no smaller than the window
   can be made, and enough of it on a work area (96 x 32 pixels: its caption
   and a handhold) for the user to find and move it. */
static inline bool np_back_rect_usable(const np_back_rect *window, const np_back_rect *work) {
  if (!window || !work) return false;
  if (window->right - window->left < NP_BACK_WINDOW_MIN_W ||
      window->bottom - window->top < NP_BACK_WINDOW_MIN_H)
    return false;
  long over_w = (window->right < work->right ? window->right : work->right) -
                (window->left > work->left ? window->left : work->left);
  long over_h = (window->bottom < work->bottom ? window->bottom : work->bottom) -
                (window->top > work->top ? window->top : work->top);
  return over_w >= 96 && over_h >= 32;
}
#endif
