# Win32 Lanczos scaling

The renderer uses a separable Lanczos-3 filter for fractional scaling. Settings → Style
has **Smooth scaling: Lanczos / Halftone / Nearest neighbor**. Lanczos is the default,
including migration of valid legacy five-word settings. All other saved flags
and the disassembler selection survive migration. Settings still publish through
the existing atomic file writer; malformed legacy and invalid selections fail
without changing the previous record. The path remains `settings-v1.bin`, with
an internally versioned v2 record; older builds will reject this newer record.

The resampler precomputes normalized per-axis weights, uses pixel-center mapping
and clamps samples at image edges. Downsampling widens the kernel to reduce
aliasing. Straight ARGB input is filtered in premultiplied channel space; optional
RGB color keys become transparent before filtering. Negative ringing is clamped
to valid alpha/premultiplied channel bounds. Win32 composites the filtered result
onto the window background for BI_RGB. Filtering uses stored RGB values (not a
linear-light color conversion). Lanczos retains bounded ringing by design.

The cache keys source pointer and rendered-frame revision, source/destination
sizes, and transparency/background options. Unchanged paints only submit the
cached bitmap with SetDIBitsToDevice. It retains the previous source pixels and
horizontal floating-point intermediate. A revision change compares source rows,
finds the changed bounding rectangle, and recomputes only changed source rows
and output columns whose taps reach the changed columns. The vertical pass
updates only the affected output rows/columns. A new revision with unchanged pixels
requires no filtering beyond the row comparison. No content-update allocation occurs.
A dirty rectangle above 50% of the source uses the full filter instead.

SSE2 channel arithmetic and six-tap unrolling accelerate ordinary enlargement
on Win64 without external libraries. Other platforms retain the scalar C path.
Opaque images skip unnecessary alpha compositing. A transition between entirely
opaque and partially transparent input forces a full filter to preserve exact
parity. Full and incremental filtering share operation order and are tested for
byte-identical output, including alpha/color keys and edges.

A resize or option change allocates a replacement cache atomically. Model
replacement and shutdown free it. Failed allocation or dimensions above 16384
return NULL without discarding the old cache; the Win32 caller takes its existing
HALFTONE fallback. Both excessive width and height are explicitly tested. Each
allocation is capped at 256 MiB. Callers own source storage and advance the
revision after changes; this also covers rendering done outside WM_PAINT.

Integer enlargement uses exact nearest replication. HALFTONE and Nearest remain
selectable. The content rectangle, display renderer, segment coverage, pointer
mapping, button/switch hit-testing and simulator are unchanged. Card overlay
painting remains after the calculator bitmap and is not filtered again by this
cache. This is not a change to other frontend renderers.

## Verification

Four host CTests pass: `resample-quality`, `resample-incremental`,
`resample-performance` and `win32-scaling-settings`. Quality covers normalized
axes, exact ARGB identity (including hidden RGB), ringing, alpha/key edges and
cache failures. Incremental coverage compares 2000 complete output bitmaps
against fresh full rebuilds: random rectangles, corners, down/up/identity/1-pixel
scales, >50% fallback, opaque/transparent transitions, keys and flattening.
ASan+UBSan and the explicitly compiled scalar path pass quality and parity.
Settings coverage retains all three choices, migration and corruption controls.

The performance fixture is a deterministic patterned 1078×564 image, at
2156×1128 (2x) and 1477×773 (rounded 1.37x). Both opaque and transparent-edge
fixtures change every pixel in a 500×100 display region for 64 revisions.
The required CPU-time assertions are median <4 ms and maximum <15 ms; min,
median, p95 and max are printed. Final medians are 1.952/2.419 ms at 2x and
0.738/0.988 ms at 1.37x (opaque/transparent). Worst observed update is 4.493 ms.
Full rebuilds retain a 2-second sanity budget; 10000 unchanged calls assert zero
rebuilds. The CTest outer timeout is 20 seconds. These are shared-host filter
measurements, not Windows frame-rate or interactive latency acceptance.

The original renderer rebuilt the full frame in 46–90 ms. The current
renderer updates only the changed areas of the frame.

MinGW Release app and existing presentation harness cross-compile successfully.
App SHA256: `24ac3c2b188a13c64b3db06785a5ba87da9606ace04e7db145d363a2cbaeb95e`.
Existing libxml2 nullable-format/deprecation warnings remain in the build log.
No Windows executable was run for
this scope; fractional visual quality, Settings interaction and pointer behavior
still need actual Windows acceptance. No release or upstream push was performed.

Reproduction:

```
cmake -S . -B build/host -DCMAKE_BUILD_TYPE=Release
cmake --build build/host --target np-resample-test np-win32-scaling-settings-test -j4
ctest --test-dir build/host -R '^(resample-|win32-scaling-settings)' --output-on-failure
cc -O1 -g -fsanitize=address,undefined -fno-omit-frame-pointer -I native \
  tests/resample.c native/resample.c -lm -o /tmp/np-lanczos-asan
/tmp/np-lanczos-asan quality
/tmp/np-lanczos-asan incremental
cmake -S . -B build/win64 -DCMAKE_TOOLCHAIN_FILE=cmake/mingw64.cmake \
  -DCMAKE_BUILD_TYPE=Release -DNP_FETCH_XML=ON
cmake --build build/win64 --target nonpareil np-win32-presentation-test -j4
```
