/* SPDX-License-Identifier: GPL-2.0-or-later */
#ifndef NP_FACEPLATE_PATH_H
#define NP_FACEPLATE_PATH_H
#include <stdbool.h>
#include <stdio.h>
#include <string.h>

static inline const char *np_component(const char *path, const char *end) {
  while (end > path && end[-1] != '/' && end[-1] != '\\') --end;
  return end;
}

/* A built-in KML declares its calculator in global/model. Keep the prefix
   verbatim so relative paths, drive letters and both separators work. */
static inline bool np_faceplate_rom(const char *path, const char *model, char *out, size_t size) {
  const char *file = np_component(path, path + strlen(path));
  if (file == path || !model || !*model || strspn(model, "abcdefghijklmnopqrstuvwxyz0123456789-") != strlen(model))
    return false;
  const char *folder = np_component(path, file - 1);
  if (folder == path) return false;
  const char *root = np_component(path, folder - 1);
  if (folder - root != 11 || strncmp(root, "faceplates", 10)) {
    if (root == path) return false;
    const char *packs = np_component(path, root - 1);
    if (root - packs != 15 || strncmp(packs, "faceplate-pacs", 14)) return false;
    root = packs;
  }
  int n = snprintf(out, size, "%.*scalculators/%s/%s.ncd", (int)(root - path), path, model, model);
  return n > 0 && (size_t)n < size;
}
#endif
