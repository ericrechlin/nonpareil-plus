/* SPDX-License-Identifier: GPL-2.0-or-later */
#ifndef NP_HP75_LOAD_LIST_H
#define NP_HP75_LOAD_LIST_H

#include "app.h"
#include <stdio.h>
#include <stdint.h>

/* The Load Program checklist on Windows, the web and Android. LIF stores
   dates in BCD, with no month or day for an undated file. */
static inline void np_hp75_load_date(const uint8_t d[6], char *out, size_t size) {
  if (!d[1] && !d[2]) { snprintf(out, size, "%s", ""); return; }
  snprintf(out, size, "%02x/%02x/%02x %02x:%02x", d[1], d[2], d[0], d[3], d[4]);
}

/* A standard large disc has room for 2,000 files. Reserve a complete row
   per entry, including the longest type, byte count, date and both flags. */
static inline size_t np_hp75_load_list_size(const np_hp75_load_set *set) {
  const size_t row = sizeof set->files->name + sizeof set->files->note +
                     sizeof "\tBASIC listing\t4294967295\tMM/DD/YY HH:MM\t1\t1\t\n";
  const size_t header = sizeof set->source + 1;
  return set->count > (SIZE_MAX - header) / row ? 0 : header + set->count * row;
}

/* Web and Android read the source line followed by one tab-separated row
   per file in selection order (name, type, bytes, date, loadable, already
   in memory, note). A leading ! reports an error instead of presenting a
   partial list or a row missing its replacement flag. */
static inline const char *np_hp75_load_list(np_app *a, const np_hp75_load_set *set,
                                            char *out, size_t size) {
  if (!out || !size) return "!Out of memory.";
  int n = snprintf(out, size, "%s\n", set->source);
  if (n < 0 || (size_t)n >= size) return "!Cannot list the files.";
  size_t used = (size_t)n;
  for (size_t i = 0; i < set->count; i++) {
    const np_hp75_load_file *f = &set->files[i];
    char date[24];
    np_hp75_load_date(f->date, date, sizeof date);
    n = snprintf(out + used, size - used, "%s\t%s\t%u\t%s\t%d\t%d\t%s\n", f->name,
                 f->kind ? np_hp75_kind_name(f->kind) : "-", f->kind ? f->bytes : 0, date,
                 f->loadable, f->loadable && np_hp75_has_file(a, f->name), f->note);
    if (n < 0 || (size_t)n >= size - used) return "!Cannot list the files.";
    used += (size_t)n;
  }
  return out;
}
#endif
