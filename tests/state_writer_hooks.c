/* SPDX-License-Identifier: GPL-2.0-or-later */
/* Darwin malloc hooks for np-state-writer-test. Apple's libxml2 uses the
 * system allocator, so the test tracks process malloc/calloc/realloc/free
 * through dyld interposition in this library. */
#include "state_writer_hooks.h"
#include <errno.h>
#include <malloc/malloc.h>
#include <stdint.h>
#include <stdlib.h>

static size_t live, peak, calls;
static size_t fail_after = SIZE_MAX;

static int refuse(void) { return calls >= fail_after; }

static void note(size_t n) {
  live += n;
  if (live > peak)
    peak = live;
  calls++;
}

static void *hook_malloc(size_t n) {
  void *p;
  if (refuse())
    return NULL;
  p = malloc(n);
  if (p)
    note(malloc_size(p));
  return p;
}

static void *hook_calloc(size_t count, size_t n) {
  void *p;
  if (refuse())
    return NULL;
  p = calloc(count, n);
  if (p)
    note(malloc_size(p));
  return p;
}

static void hook_free(void *p) {
  size_t n;
  if (!p)
    return;
  n = malloc_size(p);
  live = live > n ? live - n : 0;
  free(p);
}

static void *hook_realloc(void *p, size_t n) {
  size_t old;
  void *q;
  if (!p)
    return hook_malloc(n);
  if (!n) {
    hook_free(p);
    return NULL;
  }
  if (refuse())
    return NULL;
  old = malloc_size(p);
  q = realloc(p, n);
  if (!q)
    return NULL;
  live = live > old ? live - old : 0;
  note(malloc_size(q));
  return q;
}

static void *hook_reallocf(void *p, size_t n) {
  void *q = hook_realloc(p, n);
  if (!q && p && n)
    hook_free(p);
  return q;
}

static int hook_posix_memalign(void **out, size_t align, size_t n) {
  void *p;
  if (refuse())
    return ENOMEM;
  if (posix_memalign(&p, align, n))
    return ENOMEM;
  note(malloc_size(p));
  *out = p;
  return 0;
}

#define INTERPOSE(replacement, replacee) \
  __attribute__((used)) static const struct { const void *replacement; const void *replacee; } \
  interpose_##replacee __attribute__((section("__DATA,__interpose"))) = { \
    (const void *)(unsigned long)&replacement, (const void *)(unsigned long)&replacee }

INTERPOSE(hook_malloc, malloc);
INTERPOSE(hook_calloc, calloc);
INTERPOSE(hook_free, free);
INTERPOSE(hook_realloc, realloc);
INTERPOSE(hook_reallocf, reallocf);
INTERPOSE(hook_posix_memalign, posix_memalign);

void np_writer_hooks_begin(size_t *live_before) {
  *live_before = live;
  peak = live;
  calls = 0;
}

size_t np_writer_hooks_calls(void) { return calls; }
size_t np_writer_hooks_live(void) { return live; }
size_t np_writer_hooks_peak(void) { return peak; }
void np_writer_hooks_fail_after(size_t n) { fail_after = n; }
