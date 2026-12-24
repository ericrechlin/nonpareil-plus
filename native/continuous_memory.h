/* SPDX-License-Identifier: GPL-2.0-or-later
 * First switch-on of a Continuous Memory model. The HP-19C and HP-29C show
 * "Error", the HP-33C, 34C and 38C "Pr Error", when they are first switched
 * on with an empty Continuous Memory; any key clears the message and is not
 * executed (HP-19C/HP-29C Owner's Handbook pp. 18, 24, 45). That is the
 * calculator's own behaviour and is kept; every frontend explains it with
 * this note (keyboard help; Win32 also shows it while the message is up after
 * a fresh start). A resumed calculator restores its memory and never shows it.
 */
#ifndef NP_CONTINUOUS_MEMORY_H
#define NP_CONTINUOUS_MEMORY_H
#include <stddef.h>
#include <string.h>
/* The note for a KML model id, or NULL when the model shows no such message. */
static inline const char *np_continuous_memory_note(const char *model) {
  static const struct { const char *model, *note; } notes[] = {
    {"19c", "Error at first switch-on is the real Continuous Memory message: press any key to clear it."},
    {"29c", "Error at first switch-on is the real Continuous Memory message: press any key to clear it."},
    {"33c", "Pr Error at first switch-on is the real Continuous Memory message: press any key to clear it."},
    {"34c", "Pr Error at first switch-on is the real Continuous Memory message: press any key to clear it."},
    {"38c", "Pr Error at first switch-on is the real Continuous Memory message: press any key to clear it."},
  };
  for (size_t i = 0; model && i < sizeof notes / sizeof notes[0]; i++)
    if (!strcmp(model, notes[i].model)) return notes[i].note;
  return NULL;
}
/* True when display (np_display_text) shows that message. */
static inline int np_continuous_memory_message(const char *display) {
  return display && strstr(display, "Error") != NULL;
}
#endif
