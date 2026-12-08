/* SPDX-License-Identifier: GPL-2.0-or-later */
/* Rules for file names that come from files the user opened (saved states,
   V41 .LOD configurations), which may have been written by someone else.
   Such a name must not make the simulator open a network share (on Windows
   that sends the user's credentials) or reach outside the folders it is
   resolved against. */
#ifndef NP_PATH_TRUST_H
#define NP_PATH_TRUST_H
#include <stdbool.h>
#include <string.h>

static inline bool np_path_sep(char c) { return c == '/' || c == '\\'; }

/* \\host\share, //host/share, \\?\UNC\..., \\.\device. */
static inline bool np_path_remote(const char *p) {
  return p && np_path_sep(p[0]) && np_path_sep(p[1]);
}

/* A relative name that stays below the folder it is resolved against: not
   empty, no leading separator, no drive letter or stream (':'), and no "."
   or ".." component. */
static inline bool np_path_plain_relative(const char *p) {
  if (!p || !*p || np_path_sep(*p) || strchr(p, ':'))
    return false;
  for (const char *c = p; *c;) {
    const char *e = c;
    while (*e && !np_path_sep(*e))
      e++;
    size_t n = (size_t)(e - c);
    if (!n || (n == 1 && c[0] == '.') || (n == 2 && c[0] == '.' && c[1] == '.'))
      return false;
    c = *e ? e + 1 : e;
  }
  return true;
}

/* The last component of p if it can be used as a file name on its own,
   otherwise NULL. */
static inline const char *np_path_leaf(const char *p) {
  if (!p)
    return NULL;
  const char *leaf = p;
  for (const char *c = p; *c; c++)
    if (np_path_sep(*c))
      leaf = c + 1;
  return *leaf && *leaf != '.' && !strchr(leaf, ':') ? leaf : NULL;
}
#endif
