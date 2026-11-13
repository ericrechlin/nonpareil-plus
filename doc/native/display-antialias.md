# Segment coverage cache

The existing PNG segment artwork is substantially larger than a displayed
character. Point-sampling a color-coded source throws away thin strokes and
produces uneven diagonals. `segment_coverage.c` instead computes pixel-area
coverage at skin-load time. This changes rendering, not ROM display bits,
character decoding or calculator state. It does not regenerate SVG artwork.

Classification happens **before** filtering: only exact KML named RGB colors
identify segments. Unrecognized colors never become another segment through
interpolation. A source color shared by several segment bits is stored once,
with the bits ORed together. Activating two such aliases cannot darken the same
source area twice. Source alpha contributes proportionally to coverage.

Each destination pixel stores one byte per distinct segment color. Rendering
sums the active planes, clamps the sum and blends the foreground once against
the destination. Zero coverage leaves that destination unchanged. Thus earlier
painted layers are preserved, and turning segments off after the normal
background clear leaves no residue. There are no render-time allocations or
cache mutations, and no blurring of the surrounding faceplate.

## API and lifetime

`np_segment_coverage_create` accepts source ARGB pixels/dimensions, the KML crop,
target digit dimensions and parallel arrays of RGB colors and segment-bit masks.
It validates dimensions/counts, clips source access and computes integer-rational
area weights. An empty palette is a valid empty cache. Invalid inputs or any
allocation failure return NULL, release partial allocations and leave all caller
objects untouched. A caller must check failure before publishing a new skin.

`np_segment_coverage_draw` composites a digit into a caller-owned ARGB frame and
clips against frame edges. It needs no scratch buffer. `mask` is available for
coverage tests and developer visualizations; its output buffer belongs to the
caller. `free` disposes the cache; `bytes` reports its exact allocation size.

The shared production renderer creates the cache after image loading, frees it
on close/failure paths, swaps it alongside the images during skin changes, and
uses `draw` in place of the point-sampled digit loop. Skin preflight includes the
conservative coverage allocation in its existing 64 MiB budget. Legacy point
masks remain available for layout-equivalence tests and the comparison oracle;
they are no longer used for production digit rendering. The cache is not part
of calculator snapshots, and simulator state is unchanged by a skin swap.

## Cost and limits

The cache uses `sizeof(cache) + unique_colors * digit_width * digit_height`
bytes. A conservative portable accounting bound is `128 + 17 * width * height`:
at the supported 512×512 maximum this is 4,456,576 bytes. No temporary full-image
classification allocation is needed. Actual stock samples are much smaller:

| Skin | Cache bytes | Build time | All-segments-on display render |
| --- | ---: | ---: | ---: |
| 15C | 7,629 | 0.27 ms | 51 µs |
| 35 | 3,876 | 0.17 ms | 35 µs |
| 41CV | 7,576 | 0.17 ms | 54 µs |

These are local release-host measurements, not Android or low-power-device
benchmarks. Render measurements include clearing the display and existing
annunciator handling. Construction is once per skin, not once per frame.

Annunciators retain their existing crisp bitmap rendering. Some are extracted
from a colored faceplate rather than a transparent glyph atlas, so applying a
naive luminance alpha would also shade their backgrounds. This change makes no
claim of antialiasing those labels.

Native-size coverage improves the source image before frontend scaling. Scaling
that raster with nearest-neighbor still enlarges its pixels. The prototype also
shows a cache built directly at twice the target size to demonstrate a possible
future scale-aware display overlay; that is a separate frontend integration,
not an implicit promise of resolution-independent rendering.

## Reproducible evidence

`tests/segment_coverage.c` covers named-color identity, duplicate-color aliases,
unknown/off bits, partial alpha, out-of-bounds crops, overlapping active coverage,
clamping and one-pass blending, clipped destination writes and invalid bounds.
On ELF hosts, `-DNP_COVERAGE_ALLOC_FAILURE -Wl,--wrap=calloc` additionally checks
both allocation failure points and rendering with all subsequent allocations
forced to fail. The focused test passed ASAN/UBSAN and as an actual Windows EXE.

`tools/prototype_segment_coverage.c` takes an output directory followed by KML
paths and emits old/new native display crops plus direct-2× coverage previews.
It exercises live firmware displays, all-on, alternating on/off digits,
neighboring individual/combined segments, and all-off frames; all-off output
must match the existing renderer exactly. All 39 stock model selections passed
this prototype check. No production model assets are changed.

`tools/compare_segment_coverage.py DIRECTORY` creates labeled comparison and
native-size PNGs from those PPM files using development-only Pillow. Visual
inspection of the 15C, 35 and 41CV comparisons confirmed readable native glyphs,
clean off backgrounds, retained segment gaps and unchanged annunciators. The
2× previews explicitly distinguish enlarged native rasters from direct-2× caches.

## Production integration validation

The isolated production tree passed 318/318 tests under ASAN, UBSAN and default
leak checking. This includes 78 stock/alternate-skin coverage cases: production
pixel placement, on/off and neighboring active segments, clean-frame caching,
successful skin replacement and failed replacement preserving the live cache
and simulator. A targeted calloc failure rejects cache construction and proves
cleanup/rollback. Skin preflight rejects a large fixture that would fit without
the new coverage planes but exceeds its budget with them.

Actual Windows execution passed all 78 stock/alternate-skin coverage cases and
the coverage/preflight unit tests. The Windows application also builds with the
same shared renderer. Native-size and enlarged 15C/35/41CV visual comparisons
were regenerated from production rendering; the prototype independently
reconstructs the previous point-sampled reference and asserts that the new
compositor agrees with the actual production pixels.

Asset generation required disabling leak detection only for the legacy `uasm`
subprocess: a standalone HP-35 assembly reproduced 75,229 leaked bytes from
assembler symbol/lexer allocations. Runtime tests above did not suppress leak
detection; this is separate from the previously fixed `build_ncd` metadata leak.
