/* SPDX-License-Identifier: GPL-2.0-or-later */
/* What a program asks of the file system, counted for the window's thread and for all others:
   kernelbase's own imports from ntdll are led through here, so it does not matter which library
   function was called. A gate can hold the other threads at their next file, as a slow disk does. */
#ifndef NP_WIN32_FILE_READS_H
#define NP_WIN32_FILE_READS_H
#include <windows.h>
#include <winternl.h>
#include <stdio.h>
#include <string.h>
typedef struct { volatile LONG opened, asked, listed, reads, bytes; } file_reads;   /* asked: attributes; listed: directory reads */
static file_reads reads_window, reads_others;
static DWORD reads_window_thread;
static HANDLE reads_gate;          /* not signaled: the other threads wait at each file */
static volatile LONG reads_held, reads_gate_late;   /* late: nobody opened the gate for 20 s, so it opened itself */
static LONG reads_hold_from;       /* only once the others have opened this many files */
static file_reads *reads_now(void) {
  if (GetCurrentThreadId() == reads_window_thread) return &reads_window;
  if (reads_gate && reads_others.opened >= reads_hold_from && WaitForSingleObject(reads_gate, 0) != WAIT_OBJECT_0) {
    InterlockedIncrement(&reads_held);
    if (WaitForSingleObject(reads_gate, 20000) != WAIT_OBJECT_0) { InterlockedIncrement(&reads_gate_late); SetEvent(reads_gate); }
  }
  return &reads_others;
}
typedef NTSTATUS (NTAPI *reads_create_t)(HANDLE *, ACCESS_MASK, OBJECT_ATTRIBUTES *, IO_STATUS_BLOCK *, LARGE_INTEGER *, ULONG, ULONG, ULONG, ULONG, void *, ULONG);
typedef NTSTATUS (NTAPI *reads_open_t)(HANDLE *, ACCESS_MASK, OBJECT_ATTRIBUTES *, IO_STATUS_BLOCK *, ULONG, ULONG);
typedef NTSTATUS (NTAPI *reads_ask_t)(const OBJECT_ATTRIBUTES *, void *);
typedef NTSTATUS (NTAPI *reads_read_t)(HANDLE, HANDLE, void *, void *, IO_STATUS_BLOCK *, void *, ULONG, LARGE_INTEGER *, ULONG *);
typedef NTSTATUS (NTAPI *reads_list_t)(HANDLE, HANDLE, void *, void *, IO_STATUS_BLOCK *, void *, ULONG, int, BOOLEAN, UNICODE_STRING *, BOOLEAN);
static reads_create_t reads_create; static reads_open_t reads_open; static reads_ask_t reads_ask, reads_ask_full;
static reads_read_t reads_read; static reads_list_t reads_list;
static NTSTATUS NTAPI reads_create_(HANDLE *h, ACCESS_MASK a, OBJECT_ATTRIBUTES *o, IO_STATUS_BLOCK *io, LARGE_INTEGER *size, ULONG at, ULONG share, ULONG how, ULONG options, void *ea, ULONG n) {
  InterlockedIncrement(&reads_now()->opened);
  return reads_create(h, a, o, io, size, at, share, how, options, ea, n);
}
static NTSTATUS NTAPI reads_open_(HANDLE *h, ACCESS_MASK a, OBJECT_ATTRIBUTES *o, IO_STATUS_BLOCK *io, ULONG share, ULONG options) {
  InterlockedIncrement(&reads_now()->opened);
  return reads_open(h, a, o, io, share, options);
}
static NTSTATUS NTAPI reads_ask_(const OBJECT_ATTRIBUTES *o, void *out) { InterlockedIncrement(&reads_now()->asked); return reads_ask(o, out); }
static NTSTATUS NTAPI reads_ask_full_(const OBJECT_ATTRIBUTES *o, void *out) { InterlockedIncrement(&reads_now()->asked); return reads_ask_full(o, out); }
static NTSTATUS NTAPI reads_read_(HANDLE h, HANDLE e, void *apc, void *user, IO_STATUS_BLOCK *io, void *out, ULONG n, LARGE_INTEGER *at, ULONG *key) {
  file_reads *r = reads_now();
  NTSTATUS s = reads_read(h, e, apc, user, io, out, n, at, key);
  InterlockedIncrement(&r->reads);
  if (s == 0) InterlockedExchangeAdd(&r->bytes, (LONG)io->Information);
  return s;
}
static NTSTATUS NTAPI reads_list_(HANDLE h, HANDLE e, void *apc, void *user, IO_STATUS_BLOCK *io, void *out, ULONG n, int kind, BOOLEAN one, UNICODE_STRING *mask, BOOLEAN again) {
  InterlockedIncrement(&reads_now()->listed);
  return reads_list(h, e, apc, user, io, out, n, kind, one, mask, again);
}
/* The number of functions found and replaced (6 of them). */
static int file_reads_begin(void) {
  struct { const char *name; void *mine; void *real; } f[] = {
    {"NtCreateFile", (void *)reads_create_, &reads_create}, {"NtOpenFile", (void *)reads_open_, &reads_open},
    {"NtQueryAttributesFile", (void *)reads_ask_, &reads_ask}, {"NtQueryFullAttributesFile", (void *)reads_ask_full_, &reads_ask_full},
    {"NtReadFile", (void *)reads_read_, &reads_read}, {"NtQueryDirectoryFile", (void *)reads_list_, &reads_list}};
  HMODULE ntdll = GetModuleHandleA("ntdll.dll"), base = GetModuleHandleA("kernelbase.dll");
  int found = 0;
  reads_window_thread = GetCurrentThreadId();
  if (!ntdll || !base) return 0;
  char *image = (char *)base;
  IMAGE_NT_HEADERS *nt = (IMAGE_NT_HEADERS *)(image + ((IMAGE_DOS_HEADER *)image)->e_lfanew);
  IMAGE_DATA_DIRECTORY *d = &nt->OptionalHeader.DataDirectory[IMAGE_DIRECTORY_ENTRY_IMPORT];
  for (unsigned i = 0; i < sizeof f / sizeof *f; i++) {
    FARPROC real = GetProcAddress(ntdll, f[i].name);
    memcpy(f[i].real, &real, sizeof real);
    for (IMAGE_IMPORT_DESCRIPTOR *m = d->Size ? (IMAGE_IMPORT_DESCRIPTOR *)(image + d->VirtualAddress) : NULL; real && m && m->Name; m++)
      for (IMAGE_THUNK_DATA *t = (IMAGE_THUNK_DATA *)(image + m->FirstThunk); t->u1.Function; t++)
        if (t->u1.Function == (ULONG_PTR)real) {
          DWORD old;
          if (!VirtualProtect(&t->u1.Function, sizeof t->u1.Function, PAGE_READWRITE, &old)) continue;
          t->u1.Function = (ULONG_PTR)f[i].mine;
          VirtualProtect(&t->u1.Function, sizeof t->u1.Function, old, &old);
          found++;
        }
  }
  return found;
}
static file_reads reads_since(const file_reads *now, const file_reads *before) {
  return (file_reads){now->opened - before->opened, now->asked - before->asked, now->listed - before->listed,
                      now->reads - before->reads, now->bytes - before->bytes};
}
static LONG reads_total(const file_reads *r) { return r->opened + r->asked + r->listed + r->reads; }
static void reads_print(const char *what, const char *who, const file_reads *r) {
  printf("%-34s %-7s %5ld opened %5ld asked %5ld listings %6ld reads %9ld bytes\n", what, who, r->opened, r->asked, r->listed, r->reads, r->bytes);
}
#endif
