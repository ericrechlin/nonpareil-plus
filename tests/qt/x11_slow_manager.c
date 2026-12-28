/* SPDX-License-Identifier: GPL-2.0-or-later */
/* Preloaded into Openbox by x11_resize_test.py: holds it up once, as a busy machine can. The file slow-move in its home folder stops
   it after it has sized a window and before it moves the frame, slow-up before it handles the release of a mouse button. */
#define _GNU_SOURCE
#include <dlfcn.h>
#include <stdio.h>
#include <stdlib.h>
#include <unistd.h>

enum { BUTTON_RELEASE = 5 };   /* X.h; the headers of Xlib need not be installed */

static int asked(const char *name) {
  char path[4096];
  const char *home = getenv("HOME");
  if (!home) return 0;
  snprintf(path, sizeof path, "%s/%s", home, name);
  return !unlink(path);
}

int XMoveResizeWindow(void *display, unsigned long window, int x, int y, unsigned width, unsigned height) {
  int (*real)(void *, unsigned long, int, int, unsigned, unsigned);
  int (*flush)(void *);
  *(void **)&real = dlsym(RTLD_NEXT, "XMoveResizeWindow");
  *(void **)&flush = dlsym(RTLD_NEXT, "XFlush");
  const int result = real(display, window, x, y, width, height);
  if (asked("slow-move")) {
    flush(display);
    usleep(80000);
  }
  return result;
}

int XNextEvent(void *display, int *event) {
  int (*real)(void *, int *);
  *(void **)&real = dlsym(RTLD_NEXT, "XNextEvent");
  const int result = real(display, event);
  if (*event == BUTTON_RELEASE && asked("slow-up")) usleep(500000);
  return result;
}
