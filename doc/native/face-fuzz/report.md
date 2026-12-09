# Nonpareil face font validation

Branch `work/font-validation` starts at `794ba779ea8ea3172166a54e0ca9bbd85bd254f9`.

## Root causes and fix

The loader checked a 12-byte minimum, then asked stb for a font offset, initialized the font and looked up the capital H to measure it. Even the first lookup trusted directory offsets and character maps from the file. A mapped glyph ID could exceed the horizontal metrics array. Later text measurements and paints followed unchecked GPOS lookup, coverage, pair-set and class offsets, and decoded outlines using unverified glyph spans, contour counts and point flags. One saved font reached a scanline assertion with coordinates outside its declared glyph box.

The rasterizer now validates each distinct face-owned font before initializing any weight. Subsequent draws reuse those immutable bytes. The raw-font paint, coverage and width APIs validate their caller-supplied buffers on entry. A face load error identifies the weight with an invalid structure.

The validator checks the table directory, including the extent of unknown tables. It checks metrics against glyph counts, verifies the cmap selected by stb, and walks each loca span in glyf. It checks simple glyph flag runs, both coordinate streams and their bounds. It checks composite references, cycles, depth and expanded size. It checks kern subtable extents and the GPOS structures used by the renderer, including extension lookups. The existing CFF path also checks table indexes, dictionaries and CID references. Stb receives the actual CFF table length and bounds charstring execution. The rasterizer retains its scanline arithmetic and assertions.

## Verification

| Check | Result |
| --- | --- |
| Native build | Configured and built the production-linked `np-face-test` from a clean build directory, then reconfigured and rebuilt. Also built it with Clang, AddressSanitizer and UndefinedBehaviorSanitizer. |
| Saved font inputs | Ran the existing `font_fuzz.c` harness against the fixed raw-font APIs with ASan and UBSan, halting on undefined behavior. All 964 files in `artifacts/font`, 23 in `artifacts2/font`, and `work/font-hole-1` completed. These 988 file executions cover the font artifact directories associated with the triage list. |
| Focused regression | `face-font-validation` passed in both builds. It paints a miniature two-glyph font and checks loader errors for six incomplete variants covering the directory, metrics, locations, glyph data, cmap and GPOS. |
| Nonpareil skins | Compared SHA-256 of raw BGRA output from baseline and fixed `np-face-test paint`. All 108 shipped faces matched at design size and at 300 × 188, for 216 matching comparisons. |
| SVG tool fixture | Both builds reported missing fonts for the remaining tracked file, `tools/face-svg/tests/fixtures/mini.face`. With the repository's regular and bold TeX Gyre Heros supplied under the fixture's names, the 200 × 120 buffers matched byte for byte. SHA-256 was `98027fd26da98bb11f40f2f610bf00a14ac032af6d9beeb25c5aaa0c8b6d60ca`. |
| Standalone fonts | Rendered the same 18-pixel string containing Latin letters, digits, Greek sigma and a right arrow with the baseline and fixed raw paint API. All 133 tracked fonts (130 TTF and 3 OTF) and all 140 entries in the audit's real-font collection produced identical 320 × 48 buffers. The collections overlap. |
| Emu28, Emu42 and Emu71 | Built the Emu dialect harness from the audit snapshot and a temporary copy carrying the font changes. All 28 entries in `work/faces-emu.txt` matched at 300 × 188, including the full face paint and per-stage digests. For both binaries the temporary harness zeroed the annunciator destination before painting. The original harness allocated it uninitialized, while the painter composites onto its existing alpha. |

The focused test can be rerun with `ctest --test-dir BUILD -R '^face-font-validation$' --output-on-failure`. The comparison sizes and standalone text above describe the measured rendering coverage.

## Downstream copies

- **Emu28, Emu42 and Emu71.** Copy `native/face_font_validate.h` beside `face/face_raster.c`. Port the validation, checked raw-font opener and face-owned font opener from `native/face_raster.c`, retaining each tree's Saturn changes. Sync `third_party/stb/stb_truetype.h`. Include the new private header in the two file lists in `face/vendor.sh` and update the pinned revision in the vendor record.
- **Face Editor.** Apply the rasterizer changes to both `vendor/np/face_raster.c` and `vendor/emu/face_raster.c`, including the new header beside each. Sync the shared `vendor/third_party/stb/stb_truetype.h`. Keep the editor's outline export on the validating opener for caller-supplied font data. Include the private header when refreshing either vendor copy.
