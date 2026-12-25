/* SPDX-License-Identifier: GPL-2.0-or-later */
#ifndef NP_BROWSER_PASTE_H
#define NP_BROWSER_PASTE_H

#include "win32_paste.h"

/* Browser paste supplies a number or HP-75C line within one page event.
 * Use the same validated input and ROM pacing as Windows and Android.
 * Advance the calculator within this event so a subsequent pagehide can
 * snapshot the completed entry even when no animation frame intervenes. */
static inline const char *np_browser_paste(np_app *a, const char *text) {
  static char error[192];
  np_win_paste paste = {0};
  if (!np_wp_begin(&paste, a, text, 0, 0, error, sizeof error))
    return error;
  if (paste.plan.alpha || paste.plan.values != 1)
    return "Paste one number while the calculator is in numeric mode.";

  unsigned deadline = 2000 + 200 * (unsigned)paste.plan.count;
  if (deadline < 6000) deadline = 6000;
  if (a->speed_ratio > 0 && a->speed_ratio < 1) deadline = (unsigned)(deadline / a->speed_ratio);
  for (unsigned ms = 0; ms < deadline; ms += 20) {
    int result = np_wp_tick(&paste, a, 0, ms);
    if (result == NP_WP_COMPLETE) return "";
    if (result == NP_WP_CANCELLED) {
      snprintf(error, sizeof error, "%s", paste.reason);
      return error;
    }
    np_tick(a, 0.02);
  }
  np_wp_cancel(&paste, a, NULL);
  return "The calculator did not finish pasting. Check what was entered before trying again.";
}

/* What Ctrl+C puts on the clipboard, as on Windows (win32_ctrl_copy.h): the display
 * as a value, or its text when it holds none; "" for a blank display. */
static inline const char *np_browser_copy(np_app *a) {
  static char value[NP_VALUE_CAPACITY];
  if (!a) return "";
  if (np_display_value(a, value, sizeof value) != NP_VALUE_ERROR) return value;
  const char *text = np_display_text(a);
  return text && text[strspn(text, " ")] ? text : "";
}
#endif
