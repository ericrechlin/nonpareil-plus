# Resizable native Windows register window

The register window grows its control pool to fill the available height instead
of stopping at twenty rows. Label, hexadecimal-value and decoded-value columns
share the available width; Apply stays a normal fixed-width native button.
Controls use the Windows message font, and the parent/static/button background
uses the system dialog color (`COLOR_BTNFACE`). System color and theme changes
invalidate the window and its children. There is no framework dependency.

Resizing does not change the first displayed register or rebind an existing edit
control. Shrinking hides surplus rows, retaining their draft text and dirty flags;
expanding reveals the same controls and register identities. Hidden drafts still
block scrolling until applied or discarded. Near the end of the register list,
the scrollbar range preserves the current first row rather than moving the
register under a focused edit. Actual scroll commands retain the existing bounds.
Copy, live refresh, Apply, topology-change handling and Run/Pause semantics remain
unchanged. The pool is allocated lazily, retained until close, and bounded at
4096 controls per column (well beyond an ordinary Windows viewport).

Control identifiers are disjoint ranges: edit 1000+, Apply 10000+, label 20000+.
The toolbar remains Copy 1, Discard 2, Status 3. Automation should prefer labels or
these declared constants over the historical 100+/200+ ranges.

## Focused regression

`tests/win32_register_layout.c` includes the production header. It opens only its
own register window with a fresh 41CV simulation. It checks more than 20 visible
rows, growing column widths, control geometry/fonts, a hidden/revealed draft's
unchanged HWND and register binding, dirty-scroll refusal, end-of-list resize
scroll position, system brush colors and preserved paused/running state. It does
not access the clipboard, save state, or modify user files.

Compile against a matching MinGW core build (replace `BUILD`):

```sh
x86_64-w64-mingw32-gcc -std=c11 -Wall -Wextra -Werror -Wno-unused-function \
  -DNP_NATIVE -DHAS_DEBUGGER -Isrc -Inative -IBUILD \
  tests/win32_register_layout.c BUILD/libnonpareil_core.a \
  BUILD/_deps/libxml2-build/libxml2.a -static -static-libgcc \
  -lwinpthread -lws2_32 -lcomdlg32 -lgdi32 -luser32 -lwinmm -lcomctl32 \
  -ladvapi32 -o np-win32-register-layout.exe
```

Run on the Windows host with an absolute Windows path to a prepared 41CV KML,
after coordinating desktop ownership. MinGW compilation is not a Windows runtime
pass; actual host and visual acceptance must be recorded separately.

## Actual Windows validation, 2026-11-13

The standalone test compiled with the warning flags above and ran on the Windows
host with a fresh simulation and a copied prepared 41CV asset directory. It
finished with exit code 0; the owned process (PID 98420) was confirmed gone.
The 120-second bound was not reached. No clipboard or user state was accessed.
The optional second argument names an evidence directory for `narrow.bmp` and
`wide.bmp`, captured exclusively from this test's client window. Visual review
confirmed expanded fields/rows and matching dialog/button backgrounds.

This exercises the production register header against an existing read-only
native core archive, not a rebuilt full application or every model. Copy's
clipboard behavior was deliberately not exercised. The implementation starts
at source base `ae81440`; archive and test executable SHA-256 hashes are:

| Artifact | SHA-256 |
|---|---|
| `libnonpareil_core.a` | `ed6338b994881abca13eb21285aadb2eb7caae541a285c6143737fd2206c91b6` |
| `libxml2.a` | `8f52798a0d2b14df8fcfd01cacd9a5b0fc1cb35f80eb5f427ec57ae8fb2b2174` |
| Standalone test EXE | `33077075cd90fdec20145a994894d81858e903a1f1c413db9f0c8c58ac34466a` |
| PASS stdout | `de707ead5813cecadf75185785559d95e897f86e495c53c9a9c6014191229b88` |
| Narrow PNG | `b9f21d39d33e851e4871044b2a6338a5dc300954b57aa5fed82e00189e4950ee` |
| Wide PNG | `43444691c1723a318d6e4a166eab9a4cda4d1c7e0a7e7300d4c9b10bd7586d6f` |

The captures taken for this change are not bundled with the application.
