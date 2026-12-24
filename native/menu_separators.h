/* SPDX-License-Identifier: GPL-2.0-or-later */
#ifndef NP_MENU_SEPARATORS_H
#define NP_MENU_SEPARATORS_H
/* Separator clean-up after capability filtering hides menu items.
   Given each item's kind, mark the separators that must go so that no
   separator is first, last, or directly after another separator.  Pure:
   shared by the Win32 shell and its host test. */
#include <stdbool.h>
#include <stddef.h>
/* Returns the number of items marked for removal.  remove[i] is set for
   every item; non-separators are never removed. */
static inline size_t np_menu_separator_plan(const bool *separator, size_t n,
                                            bool *remove) {
  size_t removed = 0;
  bool content_before = false, pending = false;
  size_t pending_index = 0;
  for (size_t i = 0; i < n; i++) {
    remove[i] = false;
    if (!separator[i]) {
      if (pending) pending = false; /* the separator divides content: keep */
      content_before = true;
      continue;
    }
    if (!content_before || pending) { remove[i] = true; removed++; continue; }
    pending = true; pending_index = i;
  }
  if (pending) { remove[pending_index] = true; removed++; } /* trailing */
  return removed;
}
#endif
