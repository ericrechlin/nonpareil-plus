/* SPDX-License-Identifier: GPL-2.0-or-later */
/* LD_PRELOAD shim: append the path of every file a process and its children open to the file named by
   NP_OPEN_LOG (tools/release_stamp.py compiles and uses it; strace is not on every machine). */
#define _GNU_SOURCE
#include <dlfcn.h>
#include <fcntl.h>
#include <limits.h>
#include <stdarg.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>

static void note(int dirfd, const char *path) {
  static int log = -2;
  if (log == -2) {
    const char *name = getenv("NP_OPEN_LOG");
    int (*real_open)(const char *, int, ...) = dlsym(RTLD_NEXT, "open");
    log = name && real_open ? real_open(name, O_WRONLY | O_APPEND | O_CREAT | O_CLOEXEC, 0644) : -1;
  }
  if (log < 0 || !path)
    return;
  char full[PATH_MAX + 2], real[PATH_MAX];
  if (path[0] == '/') {
    snprintf(full, sizeof full, "%s", path);
  } else if (dirfd == AT_FDCWD) {
    if (!getcwd(real, sizeof real))
      return;
    snprintf(full, sizeof full, "%s/%s", real, path);
  } else {
    char link[64];
    snprintf(link, sizeof link, "/proc/self/fd/%d", dirfd);
    ssize_t n = readlink(link, real, sizeof real - 1);
    if (n <= 0)
      return;
    real[n] = 0;
    snprintf(full, sizeof full, "%s/%s", real, path);
  }
  size_t length = strlen(full);
  full[length] = '\n';
  if (write(log, full, length + 1) < 0)
    return;
}

#define WRAP_OPEN(NAME) \
  int NAME(const char *path, int flags, ...) { \
    static int (*real)(const char *, int, ...); \
    if (!real) real = dlsym(RTLD_NEXT, #NAME); \
    mode_t mode = 0; \
    if (flags & (O_CREAT | O_TMPFILE)) { va_list ap; va_start(ap, flags); mode = va_arg(ap, mode_t); va_end(ap); } \
    if (!(flags & (O_WRONLY | O_CREAT))) note(AT_FDCWD, path); \
    return real(path, flags, mode); \
  }
#define WRAP_OPENAT(NAME) \
  int NAME(int dirfd, const char *path, int flags, ...) { \
    static int (*real)(int, const char *, int, ...); \
    if (!real) real = dlsym(RTLD_NEXT, #NAME); \
    mode_t mode = 0; \
    if (flags & (O_CREAT | O_TMPFILE)) { va_list ap; va_start(ap, flags); mode = va_arg(ap, mode_t); va_end(ap); } \
    if (!(flags & (O_WRONLY | O_CREAT))) note(dirfd, path); \
    return real(dirfd, path, flags, mode); \
  }
WRAP_OPEN(open)
WRAP_OPEN(open64)
WRAP_OPENAT(openat)
WRAP_OPENAT(openat64)

FILE *fopen(const char *path, const char *mode) {
  static FILE *(*real)(const char *, const char *);
  if (!real) real = dlsym(RTLD_NEXT, "fopen");
  if (mode && mode[0] == 'r') note(AT_FDCWD, path);
  return real(path, mode);
}
FILE *fopen64(const char *path, const char *mode) {
  static FILE *(*real)(const char *, const char *);
  if (!real) real = dlsym(RTLD_NEXT, "fopen64");
  if (mode && mode[0] == 'r') note(AT_FDCWD, path);
  return real(path, mode);
}
