# Anchored original-art regions — implementation awaiting visual review

The approved research proposal is implemented
for **two sample annotations only**. No catalog installs, new viewer UI, shared
card-core APIs, shell, browser or Android changes. Historical visual evidence stays
unchanged. This checkpoint has no GUI allocation or new visual acceptance.

The whole-card aspect-fit legend is replaced by an optional composite of original
function regions. Editable text remains the default and the all-or-nothing fallback.
The unchanged original BMP, source page and crop/inversion provenance remain
available for a subsequent facsimile viewer; no viewer is added here. A composite
repositions source regions and must not be called an untouched facsimile.

## Companion contract

A card `CL-01.xml` may have **`CL-01.xml.art-anchors.xml`**, independently versioned
from its existing `.art.xml`. Fixed derived filenames only; no metadata path lookup
or remote fetch. Root `card-art-anchors` requires exactly:

- `version="1"`, `card-file="CL-01.xml"`;
- `image-sha256` matching the exact encoded BMP already verified by the art loader;
- `card-sha256` matching the exact existing card-data bytes (≤1MiB), not a catalog
  name/ID, instruction equivalence or reformatted XML;
- `printed-id`, 1–31 printable ASCII characters, preserving the source's identity.

Each `region` has one `key="A"` through `E` and `row="normal"` or `shifted`.
The normal row must explicitly contain all five keys; if any shifted region is
present, that row must also contain all five. There are at most ten regions,
stricter than the proposal's generic32 limit. Duplicate ownership, multi-key spans,
unknown attributes/elements, namespaces, unsupported versions, incomplete rows,
DTDs and non-whitespace content are rejected. Blank regions use `blank="true"`
and have no crop, anchor or child. There is no implicit default for an unused key.

Nonblank regions require integer `x,y,w,h` source crop coordinates and
`anchor-x2`: twice the optical horizontal anchor in **pixel-edge coordinates**.
For example Clinical shifted C's crop is174,38,52,13 and its anchor-x2 is400.
Anchors must be strictly within their crop; crops must be nonempty, in the
verified BMP and mutually nonoverlapping. Half-pixel anchors use odd integers;
NaN, fractions, signs and oversized integers are unsupported.

Each region contains 1–4 `ink` elements with integer `x,y,w,h` bounding each
constituent source line. These are reviewed source annotations, not runtime OCR
or a guarantee that every small glyph is readable. All ink boxes must be nonempty
and contained in the crop. HP65 D has separate DAY and (0=SUN) ink boxes, within
one function region. Clinical has separate normal/shifted regions on each key.
The loader does not invent labels, infer semantics from ink, or fill blanks.

The original companion/page records provide PDF URL/hash, page number, render scale,
crop/inversion and BMP/page hashes. Operation/key associations are retained in the
research proposal and primary page references: HP65 PDF10–11; Clinical PDF18–20
and the introductory “The Magnetic Card” section. The new companion binds this
annotation to the exact extracted image and card payload. It is not an authenticity
signature or a substitute for primary-source/manual review.

## Optional deskew attribute on `.art.xml`

An `.art.xml` may carry `deskew-millidegrees="N"` (a signed integer). It records that
the rendered source page was rotated by N/1000 degrees (PIL bicubic resampling, white
fill, about the page centre) **before** `crop` was applied; `0` or absence means no
rotation. It is provenance for reproduction only: the v1 native and Python loaders
ignore it, the BMP and its `image-sha256` are unchanged, and there is no contract
version bump. The card-art corpus (`pacs/card-art/`, `tools/card_art_corpus.py`)
writes it on every side and its `materialize` step re-applies it and requires the
recorded page and image hashes. The corpus's title/ID strip box is recorded in
`pacs/card-art/inventory.json` only; the heading stays text.

## Placement and heading

`np_card_art_place` receives already transformed device-pixel label cells and twice
the actual physical key centers. It computes one common16.16 scale constrained by
both sides of every anchor and the shared vertical strip. Region y offsets retain
source-relative row positions. Destination edges round deterministically to nearest
(ties away from zero); each crop's dimensions differ from the common scale by at
most one device pixel. Every destination is rechecked inside its corresponding
cell, with no region overlap. Failure leaves the output layout untouched.

Every constituent ink-line height must remain at least **8 device pixels** before
rounding. This is a conservative rejection guard only. Orange contrast, subscripts,
small symbols and actual glyph readability still require independent visual review.
A geometric admission must never be reported as visual acceptance.

Win32 draws only admitted regions with HALFTONE and the approved brush origin.
The single catalog title/ID heading remains; when IDs differ, the reserved right
field is `[catalog-ID; scan printed-ID]`, e.g. `[CL01; scan CL1-01A]`.
Only the title may ellipsize. If this compound field cannot fit with a measured
GDI line height of at least8px, the entire card falls back to ordinary text and
the unchanged catalog-ID heading. Layout tests do not predict GDI heading admission.
Missing, malformed, mismatched, unsupported or too-small annotations use text for
**every key**. A failed GDI region operation clears all function cells and draws
text. Applying editable labels still switches to text using the existing workflow.
No key position, band, default legend or card-load/editor transaction is changed.

## Samples and current nonvisual results

The companion files are beside the existing review artwork in
`card-presentation-samples/hp65-day-of-week/` and `hp67-clinical/`.
They bind respectively to `pacs/cards-hp65-standard/STD-01B.prog` and
`pacs/cards-hp67-97-clinical/CL-01.xml`. No sample card bytes or original pixels
were changed. Source printed IDs remain `STD 01B` and `CL1-01A`.
The source ink boxes and anchors come from the retained research worksheet;
crops expand those boxes by two pixels. HP65 E and Clinical shifted B are blank.
No cross-key span occurs in either source.

| Geometry | 100% geometric result | 75% geometric result |
|---|---|---|
|Stock65|Admit regions|Text fallback|
|Rotated65|Admit regions|Admit regions|
|Stock67|Text fallback|Text fallback|
|Rotated67|Admit regions|Admit regions|
|Stock97|Text fallback|Text fallback|
|Rotated97|Admit regions|Text fallback|

The12 cases use the frozen final-run canvas/key geometry. Another6,618 layouts
cover device-size fractions499 through1601 per1000 across all six model/layout
combinations. Admitted layouts check ≤1px anchor error, ≤1px dimension-rounding
error, containment, no overlaps, blanks and every ink-line guard. Rejected layouts
leave output untouched. Explicit boundary tests admit exactly8px and reject a
second constituent line at7px or scaling below8px. This is not a GDI run.

## Tool validation, publication and failure handling

`tools/card_art.py attach` validates image/provenance plus the optional companion
against the destination library's referenced card bytes before publication. It
rechecks a private staged copy and the destination card before each exclusive
link, publishing the activation `.art.xml` last. Existing files are not replaced.
If a later link fails, private staging is removed, but already-published inactive
payloads are deliberately retained: unlink-based rollback could delete another
writer's replacement. The regression injects a failure after the first link and
replaces that file concurrently; the replacement survives and the activation
sidecar is absent. This is **not atomic multi-file attach**. A partial/orphan
artwork set blocks further bundle/attach admission until explicitly resolved.
No automatic cleanup of preexisting library payloads is attempted.

`export` and `import` use the same bounded plan. All files, including the optional
companion, are copied into a private sibling staging directory; the complete staged
manifest, image/page hashes and card/image annotation bindings are revalidated
before no-replace directory publication. Linux uses renameat2(RENAME_NOREPLACE);
Windows uses its non-replacing rename. Other platforms fail closed until an
appropriate no-replace primitive is provided. Failed copying, validation or a
competing output directory removes only private staging and leaves the requested
output absent or the competitor untouched. No existing library is merged/overwritten.
This new-directory publication does not imply an atomic attach transaction.

Unchanged limits:512 cards,1024 total referenced files,1MiB per card/manifest,
16MiB base bytes,64MiB aggregate artwork including pages and annotations;
16KiB for each companion,4MiB BMP,16MiB page. Admission precedes staging mkdir;
typed file caps and exact admitted sizes remain in force during copying. Optional
companions count as one additional file and against the same artwork byte budget.
An annotation without its art sidecar, or any other orphan art payload for a
referenced card, fails bundle admission. Test boundaries include exact and one-over
annotation cap, companion-inclusive aggregate/file limits, same-size card changes
after admission and no-replace output races. Browser/Android transport remains
unsupported; only this local bundle importer/exporter carries the companion.

## Verification and next gate

Focused CTest covers presentation geometry, annotation/native-tool validation,
publication failures, existing admission limits and real local card/art roundtrip.
C/Python rejection controls assert the intended text-fallback/validation result,
not arbitrary nonzero exit. Native helper/test compile cleanly under
`-Wall -Wextra -Werror`. Windows application cross-build passes without running it.
No calculator program execution claim follows from these tests.

User-facing acceptance needs a review of the implementation and
another isolated own-HWND run against the current combined shell. Inspect both
Clinical rows,65 D's multiline group, correct physical key association, IDs,
orange contrast and every fallback at100%/75%. All geometrically admitted cases
still need independent visual acceptance. No allocation or GUI run was used here.
