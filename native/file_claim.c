/* SPDX-License-Identifier: GPL-2.0-or-later */
#include "file_claim.h"
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>
#ifdef _WIN32
#define WIN32_LEAN_AND_MEAN
#include <windows.h>
#elif !defined(__EMSCRIPTEN__)
#include <fcntl.h>
#include <limits.h>
#include <sys/file.h>
#include <unistd.h>
#endif

struct np_claim {
  uint64_t key;
  unsigned count;
#ifdef _WIN32
  HANDLE mutex;
#else
  int fd;
#endif
  np_claim *next;
};
static np_claim *held; /* this process's claims (UI thread only) */

static uint64_t fnv1a(const char *text) {
  uint64_t h = 0xcbf29ce484222325u;
  for (const unsigned char *p = (const unsigned char *)text; *p; p++)
    h = (h ^ *p) * 0x100000001b3u;
  return h;
}

/* Take the system-wide lock for key: false when another process has it. */
static bool take(np_claim *c) {
#ifdef _WIN32
  char name[96];
  snprintf(name, sizeof name, "Local\\NonpareilNative.Claim.%016llx.v1", (unsigned long long)c->key);
  c->mutex = CreateMutexA(NULL, FALSE, name);
  if (!c->mutex)
    return true; /* cannot be enforced */
  if (GetLastError() == ERROR_ALREADY_EXISTS) {
    CloseHandle(c->mutex);
    c->mutex = NULL;
    return false;
  }
  return true;
#elif defined(__EMSCRIPTEN__)
  (void)c;
  return true;
#else
  c->fd = -1;
  const char *dir = getenv("XDG_RUNTIME_DIR");
  if (!dir || !*dir) dir = getenv("TMPDIR");
  if (!dir || !*dir) dir = "/tmp";
  char path[PATH_MAX];
  int n = snprintf(path, sizeof path, "%s/nonpareil-claim-%016llx.lock", dir, (unsigned long long)c->key);
  if (n < 0 || (size_t)n >= sizeof path)
    return true;
  c->fd = open(path, O_RDWR | O_CREAT | O_CLOEXEC, 0600);
  if (c->fd < 0)
    return true; /* cannot be enforced */
  if (flock(c->fd, LOCK_EX | LOCK_NB) == 0)
    return true;
  close(c->fd);
  c->fd = -1;
  return false;
#endif
}

static np_claim *claim_key(const char *key) {
  uint64_t k = fnv1a(key);
  for (np_claim *c = held; c; c = c->next)
    if (c->key == k) {
      c->count++;
      return c;
    }
  np_claim *c = calloc(1, sizeof *c);
  if (!c)
    return NULL;
  c->key = k;
  c->count = 1;
  if (!take(c)) {
    free(c);
    return NULL;
  }
  c->next = held;
  held = c;
  return c;
}

np_claim *np_claim_name(const char *name) {
  if (!name || !*name)
    return NULL;
  char key[1200];
  snprintf(key, sizeof key, "name:%s", name);
  return claim_key(key);
}

static bool file_key(const char *path, char *key, size_t size) {
  if (!path || !*path)
    return false;
  char dir[4096];
  const char *slash = strrchr(path, '/');
#ifdef _WIN32
  const char *back = strrchr(path, '\\');
  if (!slash || (back && back > slash)) slash = back;
#endif
  const char *name = slash ? slash + 1 : path;
  size_t dir_length = slash ? (size_t)(slash - path) : 0;
  if (dir_length >= sizeof dir)
    return false;
  memcpy(dir, path, dir_length);
  dir[dir_length] = 0;
  if (!dir_length && slash) strcpy(dir, "/");
  if (!slash) strcpy(dir, ".");
  char resolved[4096] = "";
#ifdef _WIN32
  HANDLE h = CreateFileA(dir, 0, FILE_SHARE_READ | FILE_SHARE_WRITE | FILE_SHARE_DELETE, NULL,
                         OPEN_EXISTING, FILE_FLAG_BACKUP_SEMANTICS, NULL);
  if (h != INVALID_HANDLE_VALUE) {
    DWORD n = GetFinalPathNameByHandleA(h, resolved, sizeof resolved, 0);
    if (!n || n >= sizeof resolved) resolved[0] = 0;
    CloseHandle(h);
  }
  if (!resolved[0]) {
    DWORD n = GetFullPathNameA(dir, sizeof resolved, resolved, NULL);
    if (!n || n >= sizeof resolved) snprintf(resolved, sizeof resolved, "%s", dir);
  }
  snprintf(key, size, "file:%s\\%s", resolved, name);
  CharLowerA(key);
#else
  if (!realpath(dir, resolved))
    snprintf(resolved, sizeof resolved, "%s", dir);
  snprintf(key, size, "file:%s/%s", resolved, name);
#endif
  return true;
}

np_claim *np_claim_file(const char *path) {
  char key[4200];
  return file_key(path, key, sizeof key) ? claim_key(key) : NULL;
}

#ifdef _WIN32
static bool file_id(const char *path, BY_HANDLE_FILE_INFORMATION *id) {
  HANDLE h = CreateFileA(path, 0, FILE_SHARE_READ | FILE_SHARE_WRITE | FILE_SHARE_DELETE,
                         NULL, OPEN_EXISTING, 0, NULL);
  if (h == INVALID_HANDLE_VALUE) return false;
  bool ok = GetFileInformationByHandle(h, id);
  CloseHandle(h);
  return ok;
}
#endif

bool np_same_file(const char *a, const char *b) {
  char left[4200], right[4200];
  if (!file_key(a, left, sizeof left) || !file_key(b, right, sizeof right)) return false;
  if (!strcmp(left, right)) return true;
#ifdef _WIN32
  BY_HANDLE_FILE_INFORMATION x, y;
  return file_id(a, &x) && file_id(b, &y) && x.dwVolumeSerialNumber == y.dwVolumeSerialNumber &&
         x.nFileIndexHigh == y.nFileIndexHigh && x.nFileIndexLow == y.nFileIndexLow;
#else
  struct stat x, y;
  return !stat(a, &x) && !stat(b, &y) && x.st_dev == y.st_dev && x.st_ino == y.st_ino;
#endif
}

void np_claim_release(np_claim *claim) {
  if (!claim || --claim->count)
    return;
  for (np_claim **p = &held; *p; p = &(*p)->next)
    if (*p == claim) {
      *p = claim->next;
      break;
    }
#ifdef _WIN32
  if (claim->mutex) CloseHandle(claim->mutex);
#elif !defined(__EMSCRIPTEN__)
  if (claim->fd >= 0) close(claim->fd); /* the lock file stays for the next claim; it holds nothing */
#endif
  free(claim);
}
