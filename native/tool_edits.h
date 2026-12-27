/* SPDX-License-Identifier: GPL-2.0-or-later */
#ifndef NP_TOOL_EDITS_H
#define NP_TOOL_EDITS_H

#include <stdbool.h>
#include <stdio.h>

/* Both desktop front ends visit every editor before changing the calculator.
   Collect the complete list first. Asking must not change any of the tools. */
typedef enum {
  NP_EDIT_PROGRAM, NP_EDIT_STACK, NP_EDIT_REGISTERS, NP_EDIT_DEBUGGER,
  NP_EDIT_NUT, NP_EDIT_RAM, NP_EDIT_ALPHA, NP_EDIT_FLAG, NP_EDIT_HPIL,
  NP_EDIT_PILBOX, NP_EDIT_INFRARED, NP_EDIT_THERMAL, NP_EDIT_SERIAL, NP_EDIT_COUNT
} np_tool_edit;

static inline bool np_tool_question(char *message, size_t size, void *context,
                                    bool (*pending)(void *, np_tool_edit)) {
  static const char *const names[] = {
    "Program Memory", "Stack and Registers", "Live Registers", "Internal Debugger",
    "Nut RAM Editor", "HP-41 Memory Editor RAM", "HP-41 Memory Editor ALPHA",
    "HP-41 Memory Editor flags", "Virtual HP-IL",
    "PIL-Box Serial Connection", "Infrared Printer UDP", "82143A Printer UDP", "82143A Serial Connection"
  };
  size_t used = 0;
  for (size_t i = 0; i < sizeof names / sizeof names[0]; ++i) {
    if (!pending(context, (np_tool_edit)i)) continue;
    int n = snprintf(message + used, size - used, "%s%s\n",
                     used ? "" : "Discard unapplied edits in these tools?\n\n", names[i]);
    if (n < 0 || (size_t)n >= size - used) return true;
    used += (size_t)n;
  }
  return used != 0;
}
#endif
