# Card presentation contract — November 13, 2026

Scope: Win32 text and optional local artwork, shared geometry/decoder helpers,
HP65 canonical skin, and a reusable manual extraction/local bundle tool. No CPU,
card library manifest/API, Win32 shell, Android or browser frontend changes.

## Geometry and text

`np_cl_paint(dc, client, content)` remains after the calculator bitmap. The
former64px external strip is gone. All rectangles are calculated in the loaded
skin coordinate system, then mapped through `content`, so zoom and letterboxing
use the same transform as the keys. Text is white on black; title and card ID
are at the top, five editable labels immediately above their A–E keys. No extra
A–E letters duplicate the keys. Long text wraps/ellipsizes inside its cell.

| Model | Stock A–E y | Stock band x,y,w,h | Rotated/reflowed band x,y,w,h |
|---|---:|---|---|
|65|185|10,124,300,57|38,162,600,114|
|67|172|10,124,270,44|38,155,540,88|
|97|169|10,132,195,33|38,301,390,66|

Cells use actual key centers and spacing, not fifths of the client window.
The helper requires a horizontal ordered bank with the model’s key-width/pitch
ratio (one-pixel rounding tolerance). Each cell stays centered on its actual
key and is narrowed symmetrically at band edges when necessary. Every returned
label rectangle is fully contained in the band; incompatible custom geometry
is rejected without changing the output structure. The Win32 adapter rejects any
band intersecting another key, a switch, or the display. Unsupported custom
skins keep labels in the library editor with an explicit status message; no
fallback panel covers keys. The C test checks rotated geometry. The geometry is a narrow shared
contract, not a promise that arbitrary third-party skins have a safe card gap.

The HP-65's stock skin is 340x667 (42 px/cm; A–E pitch 54, keys 41 wide); its band is 33,156,270,51 and lies inside the printed card
window. `tools/layouts.py` derives the band with the same formula. The stock
HP-67 face (324x609; pitch 48, keys 33 wide) has band 39,147,240,39. `tools/layouts.py` preserves this region when reflowing. The default legends1/x, sqrt(x), y^x, R-down, x-exchange-y
are verified in the **HP65 Owner's Handbook PDF54, Figure4-2**: it explicitly
states those functions are inserted in program memory at power-on. See the
pinned source/page in `card-presentation-samples/hp65-defaults-source.json`.
This change prints the legends; it changes no ROM behavior. Stock67 defaults
remain in its existing artwork; stock97's blank region remains until a card loads.

## Optional artwork, version1 sidecar

The current source-region companion/renderer contract is documented in
[card-art-anchors.md](card-art-anchors.md). A whole scan without a valid,
card-byte-bound anchor annotation now falls back to the accepted text overlay.
The prior aspect-fit runs remain historical evidence, not alignment acceptance.

For card data `CL-01.xml`, the local artifacts are:

- `CL-01.xml.art.xml`: XML root `card-art`, version1; `card-file` must match the
  exact data basename. Required provenance: source URL, source PDF SHA256,
  rendered-page SHA256, output image SHA256, page number, render scale, crop
  x/y/width/height, inversion flag, and renderer version.
- `CL-01.xml.art.bmp`: derived filename,24-bit uncompressed bottom-up BMP with
  a40-byte DIB header and54-byte pixel offset. Positive dimensions at most
  2048x512, at most1,048,576 decoded pixels/4MiB; encoded input capped4MiB.
- `CL-01.xml.art-page.png`: original rendered page retained for inspection and
  exact crop/inversion reproduction. It is never decoded by the app.

The runtime reads bounded regular files, rejects final-component symlinks and
Windows reparse points, rejects DTDs, matches card identity, verifies the BMP
SHA256, and validates dimensions/encoding/size before allocation. It never
resolves an XML image path or network URL: both filenames derive from the
already resolved card path. Parent library directories remain trusted, as for
existing card data; this is not a filesystem sandbox. The runtime requires
source hash syntax but does not download/reverify the full PDF; the extraction
tool verifies that independently. Peak BMP input plus output is bounded8MiB.

The library checkbox requests annotated source function regions when valid and
large enough; one catalog title/ID heading remains above them. Default is editable text. Applying labels switches to text so stale
printed labels cannot conceal the edit. Bad/missing artwork falls back to text.
Image load failure does not change the calculator or the card-load result.
Card load/editor admission and save/discard/cancel transactions are preserved.
Manifest export stays beside existing data and refuses data/artifact destinations,
including filesystem aliases, using the existing export guard. The artwork
sidecar is deliberately outside the core manifest pending contract review.

## Extraction, local export and import

`tools/card_art.py crop PDF NEW_DIRECTORY --sha256 HASH --url URL --page N
--scale 1400 --crop X Y W H --card-file FILE [--invert]` verifies and pins source
bytes before `pdftoppm`, then uses a deterministic pixel crop and optional RGB
inversion. No image generation, lettering reconstruction or color invention.
Pillow and Poppler are build-time extraction dependencies only.

`attach SIDECAR EXISTING_LIBRARY_DIRECTORY` adds an artwork set for an existing
card, using exclusive creates and publishing metadata last. Existing files are
never overwritten. On failure, partial newly created artifacts may remain; no
multi-file atomicity or rollback guarantee is claimed. No card data is edited.

`export LIBRARY_DIRECTORY NEW_DIRECTORY` and `import BUNDLE NEW_DIRECTORY`
stage the actual manifest, referenced card files, validated artwork/source
pages and optional anchor annotations, then revalidate before no-replace
new-directory publication. Portable filenames exclude separators, drive/ADS syntax, device names
and traversal. Destination must be new. Export/import needs only Python's
standard library and validates copied artwork before reporting success. It is
not an overwrite/merge operation and does not modify an already open library.
Open the resulting manifest through the ordinary native library path.

Two review samples are included, not installed into the catalog: HP65 STD01B
inverted to white-on-black, and HP67/97 Clinical01 retaining original orange
printing. Crop coordinates deliberately select the function span; full source
pages remain alongside for review. Source PDFs are retained locally as
`source.pdf` by the tool (ignored to avoid duplicate26/48MiB repository copies),
and are reproducible from pinned URL/SHA. Artwork coverage is **two samples**,
not all cards. Text presentation applies to every loaded compatible entry.
Browser ZIP discovery and Android export do not yet carry these sidecars; no
cross-frontend artwork-support or Windows GUI acceptance is claimed.

## Evidence

Focused CTest: geometry, existing library unit transactions, and actual local
library export/import/art negatives all pass. The roundtrip uses existing
Clinical01 card bytes, asserts unchanged hashes, reopens the exported/imported
manifest through `np_card_library_open`, and decodes the associated artwork.
Negative controls cover changed image hash, oversized dimensions, truncation,
compression, symlink, wrong identity, DTD, path traversal and existing output.
MinGW cross-build passes for the Windows app, existing discovery test, and new
presentation test. This is compile/headless evidence, not Windows GUI evidence.

## Review follow-up to pinned d65d64e

The follow-up rejects the reported narrow-key HP65 custom layout (x100..500,
pitch100,width20,y200) and tests containment/key-center alignment across all
accepted widths at pitches8..199 for all three models, plus stock and exact
rotated geometry.

Bundle admission now reads `native/card_catalog_limits.h`: at most512 card
entries,1024 total files (including manifest and artwork artifacts),1MiB per
card data file or manifest, and16MiB total manifest plus card data. Artwork has
an additional64MiB aggregate budget including **all original rendered source
pages**, with16KiB sidecar XML,4MiB BMP, and16MiB page caps. Thus the total bundle
is at most80MiB; full PDFs are extraction sources, never bundle members.
A512-card bundle fits, but artwork consumes additional file and byte budget;
there is no claim that all512 entries can carry the maximum-sized artwork.

Count, typed file sizes and aggregate admission finish before destination
mkdir or artwork hash/decode work. After admission, copying retains each type’s
cap and requires the exact admitted size, so source growth cannot expand the
budget. The original b41cd4c implementation could leave an incomplete output
directory on copy failure. The subsequent anchor companion implementation stages
and revalidates before new-directory publication; failed staging is removed without
touching an existing destination. Existing-library attach remains non-atomic, with
inactive partial payloads preserved on failure. Source page, image and annotation
card bindings are rechecked in the copied bundle before publication. Metadata and
attach reads also keep their typed caps instead of using the128MiB source-PDF
limit. Existing directories and files are never overwritten.

Boundary tests cover exact/one-over512 cards,1024 files,16MiB base bytes and
64MiB artwork bytes, per-file card/page excess, and post-admission growth both
beyond a type cap and within a type cap but beyond admitted aggregate size.
They use temporary admission fixtures, not fabricated executable programs.
