/* SPDX-License-Identifier: GPL-2.0-or-later */
#ifndef NP_ATOMIC_FILE_H
#define NP_ATOMIC_FILE_H
#include <stdbool.h>
#include <stdio.h>

typedef struct {
  FILE *stream;
  int fd;
  char temporary[4096];
  bool write_error;
} atomic_file;
bool np_atomic_begin(atomic_file *file, const char *path);
bool np_atomic_finish(atomic_file *file, const char *path, bool ok);
#endif
