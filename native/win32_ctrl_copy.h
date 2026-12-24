/* SPDX-License-Identifier: GPL-2.0-or-later */
#ifndef NP_WIN32_CTRL_COPY_H
#define NP_WIN32_CTRL_COPY_H
/* Win32 copy shortcuts, as a pure function (no Windows API), so host tests
 * replay key sequences without a window or a clipboard.
 *
 * Ctrl alone no longer copies (it was V41's "CTRL copies the
 * LCD"; a bare modifier is not a shortcut). The Edit menu's shortcuts are:
 *  - Ctrl+C        Copy Display as Value (the display text when it holds none);
 *  - Ctrl+Shift+C  Copy Display as Text;
 *  - Ctrl+Alt+C    Copy Display as Image (the left Alt: AltGr arrives as
 *                  Ctrl+right Alt and types characters on many layouts).
 * Each copies once, on C's first key-down; C's auto-repeat does not copy
 * again, and the Windows key or Shift+Alt together cancel it. No calculator
 * key uses Ctrl (doc/native/keyboard-mapping.md). */
#include "app.h"
#include "display_value.h"
#include <stdbool.h>
#include <stddef.h>
#include <string.h>

/* Nonzero (true) when the event copies; the value says what to copy. */
typedef enum {
  NP_CC_NONE = 0,
  NP_CC_COPY_TEXT = 1,   /* Ctrl+Shift+C: Copy Display as Text */
  NP_CC_COPY_VALUE = 2,  /* Ctrl+C: Copy Display as Value */
  NP_CC_COPY_IMAGE = 3   /* Ctrl+Alt+C: Copy Display as Image */
} np_cc_action;

/* Modifiers held when a key goes down (GetKeyState). */
typedef struct {
  bool ctrl, shift, alt_left, alt_right, win;
} np_cc_mods;

/* One key-down. is_c: the C key; repeat: auto-repeat (lParam bit 30). */
static inline np_cc_action np_cc_chord(bool is_c, bool repeat, np_cc_mods m) {
  if (!is_c || repeat || !m.ctrl || m.win || m.alt_right) return NP_CC_NONE;
  if (m.shift && m.alt_left) return NP_CC_NONE;
  return m.shift ? NP_CC_COPY_TEXT : m.alt_left ? NP_CC_COPY_IMAGE : NP_CC_COPY_VALUE;
}

/* Copy Display as Text: the decoded display text, exactly as before, through
   an injected writer (the Win32 clipboard, or a test capture). */
typedef bool (*np_cc_writer)(void *ctx, const char *text, size_t bytes);
static inline bool np_copy_display_text(np_app *app, np_cc_writer write, void *ctx) {
  const char *text = app ? np_display_text(app) : NULL;
  if (!text || !write)
    return false;
  return write(ctx, text, strlen(text) + 1);
}

/* Ctrl+C: the display as a value (UTF-8, as Copy Display as Value), or,
   when the display holds no value (blank, or a model without value
   decoding), its visible text, so the shortcut never shows a dialog.
   Returns what was copied; NP_CC_NONE when nothing could be written. */
static inline np_cc_action np_copy_display_shortcut(np_app *app, np_cc_writer value_writer,
                                                    np_cc_writer text_writer, void *ctx) {
  char value[NP_VALUE_CAPACITY];
  np_value_kind kind = app ? np_display_value(app, value, sizeof value) : NP_VALUE_ERROR;
  if (kind == NP_VALUE_NUMBER || kind == NP_VALUE_TEXT)
    return value_writer && value_writer(ctx, value, strlen(value) + 1) ? NP_CC_COPY_VALUE : NP_CC_NONE;
  return np_copy_display_text(app, text_writer, ctx) ? NP_CC_COPY_TEXT : NP_CC_NONE;
}
#endif
