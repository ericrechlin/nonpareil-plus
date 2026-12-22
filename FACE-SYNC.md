# Synchronizing the .face engine

Nonpareil owns the parser and layout in `native/face.{c,h}`, the rasterizer
in `native/face_raster.{c,h}`, the private `face_font_validate.h` and
`strict_assert.h`, and the stb header in `third_party/stb/`. Emu28, Emu42,
Emu48+, Emu71 and Face Editor vendor these files unchanged, so they all draw a
face the same way. `face_compat.h` goes with them. The emulators, which
have a `FACE.C` of their own, receive the two sources as `np_face.c` and
`np_face_raster.c`: Visual C++ 6 names an object after its source. Change the code here, never in a consumer: anything a
calculator or an editor needs is a normal feature of this renderer, and
anything that differs between calculators is written in the face file.

A 32-bit Windows emulator also takes the two files in `tools/face-sync-win32/`.
Compiled with `-msse2 -mfpmath=sse`, they give it the resolver and painter of
every other build; its ordinary objects, compiled with
`-DNP_FACE_WIN32_DISPATCH`, use them on CPUs with SSE2.

A consumer builds the two sources with `NP_FACE_EMBED`. It may
also define `FACE_EDITOR_TRACE` (with `trace.inc` and `svg_glyph.inc`, for SVG
export) and `NP_FACE_PLATFORM_HEADER` (a header declaring `face_fopen`).

## Checking a consumer

From Emu28, Emu42, Emu48+, Emu71 or Face Editor, run

```sh
face/vendor.sh --check
```

The wrapper reads the full commit from `face/nonpareil-revision` and runs
that commit's `tools/face-sync`. It uses the adjacent `../nonpareil-native`
checkout if present. To use another local checkout or bare repository, set
`NONPAREIL_DIR=/path/to/nonpareil-native`. Its Git object database must
contain the pin. Working-tree edits in Nonpareil do not enter the export.

Without a local checkout the wrapper fetches the pin into a temporary
repository from GitHub. CI can supply a Nonpareil checkout via
`NONPAREIL_DIR` or provide Git credentials with read access to the private
Nonpareil repository. The commands require a POSIX shell, Git, Python 3.9+
and unified `diff`. Building the applications uses the committed exports.

## Updating

```sh
export NONPAREIL_DIR=/path/to/nonpareil-native
face/vendor.sh --update REV
face/vendor.sh --check
git diff
```

Use a commit, tag or branch that includes the exporter. The wrapper resolves
it to a full commit ID, copies the files and writes the pin. Commit the pin and
the copied files together. Compare rendered pixels before accepting a change.

`--check` compares every vendored file with the pinned commit byte for byte,
prints a unified diff for a missing or changed file, identifies unexpected
engine sources, and exits nonzero on a difference or an unreadable input.
