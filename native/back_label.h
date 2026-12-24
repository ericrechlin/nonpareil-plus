/* SPDX-License-Identifier: GPL-2.0-or-later
 * Back faceplate photographs. There are none
 * now: every back label is now drawn by the core (back_diagram.h), the 12C
 * and 15C included, so no model has a photo. The frontends keep their photo
 * path (Win32 back-labels/ beside nonpareil.exe, the web's back-labels/,
 * Android's assets) for a label that only exists as a photograph.
 */
#ifndef NP_BACK_LABEL_H
#define NP_BACK_LABEL_H
#include <stddef.h>
/* The back photo for a KML model id, or NULL (now always NULL). */
static inline const char *np_back_photo(const char *model) {
  (void)model;
  return NULL;
}
/* A line shown under the photo. */
static inline const char *np_back_caption(const char *model) {
  (void)model;
  return "";
}
#endif
