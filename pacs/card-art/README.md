# Original card art corpus (phase 1: art data only)

Printed card images from the pinned pac manuals, cropped and annotated for every
shipped catalog side whose card image could be found and laid out. Phase 1 is art
data only: no frontend, loader, catalog or card-byte changes, and nothing here is
installed next to the cards. The art is **not visually accepted**; the review
contact sheets are produced by `tools/card_art_corpus.py sheets` (below).

## Contents

- `<collection>/<card file>.art.xml`: the existing `card-art` v1 provenance sidecar
  (pinned manual URL and SHA-256, page, `pdftoppm -scale-to` render scale, crop,
  inversion, BMP and page SHA-256, renderer), plus one corpus attribute,
  `deskew-millidegrees` (see below). The v1 loaders ignore unknown attributes.
- `<collection>/<card file>.art-anchors.xml`: the existing `card-art-anchors` v1
  companion, bound to the exact BMP hash and the current card bytes, carrying the
  printed ID as printed (e.g. `CL1-01A`, `STD 01B`, `MED 1-06A1`).
- `inventory.json`: for every manual, every detected card-shaped image (page,
  scale, crop, deskew, printed ID, OCR'd title, title/ID strip box, use, problems);
  for every shipped side, its status and reason.

Scan bytes stay out of git (the manuals are gitignored). These files are measuring
data only: `tools/card_vector.py` measures the drawn cards against them and
`tools/card_names.py` reads the printed IDs. The apps ship vector card art. The `materialize`, `package` and `sheets` steps, the BMP
packaging and `tools/card_art.py` were retired.

## Status per shipped side (954 sides)

| Status | Sides | Meaning |
|---|---|---|
| `art` | 812 | Sidecars written; 33 of these are cards that print no key labels (title only), annotated all-blank |
| `image-unusable` | 127 | The card image was found, but its layout cannot be expressed in the anchors v1 contract or failed a check; `reason` names it (label spanning keys, label set between keys, overlapping regions, ID not located) |
| `no-image` | 0 | (Was 9: EE 1-07/10/15/33, EE1-18A, Stat 2-12A3, and STD 01B's wrong card. They were located by hand, 2026-11-17; they are `image-unusable` records with `hand_located` images, kept in `hand-located.json`, which `card_art_corpus.py generate` applies, so a regeneration reproduces `inventory.json`; `test_card_art_corpus.py` checks the round trip.) |

| Collection | Manual | Sides | Art | Unusable | No image |
|---|---|---|---|---|---|
| cards-hp65-aviation | 65-aviation | 31 | 30 | 1 | 0 |
| cards-hp65-chemical | 65-chemical | 17 | 16 | 1 | 0 |
| cards-hp65-ee1 | 65-ee1 | 2 | 2 | 0 | 0 |
| cards-hp65-ee1 | 65-ee1 | 10 | 8 | 1 | 1 |
| cards-hp65-ee2 | 65-ee2 | 26 | 25 | 1 | 0 |
| cards-hp65-finance | 65-finance | 5 | 5 | 0 | 0 |
| cards-hp65-ee1 | 65-standard, 65-ee1 | 49 | 42 | 2 | 5 |
| cards-hp65-machine | 65-machinedesign | 37 | 33 | 4 | 0 |
| cards-hp65-math1 | 65-math1 | 40 | 39 | 1 | 0 |
| cards-hp65-math2 | 65-math2 | 40 | 38 | 2 | 0 |
| cards-hp65-medical | 65-medical | 38 | 38 | 0 | 0 |
| cards-hp65-navigation | 65-navigation | 39 | 34 | 5 | 0 |
| cards-hp65-stat1 | 65-stat1 | 40 | 39 | 1 | 0 |
| cards-hp65-stat2 | 65-stat2 | 40 | 36 | 3 | 1 |
| cards-hp65-stress | 65-stress | 39 | 35 | 4 | 0 |
| cards-hp65-surveying | 65-surveying | 34 | 30 | 4 | 0 |
| cards-hp67-97-business | 67-business | 39 | 35 | 4 | 0 |
| cards-hp67-97-clinical | 67-clinical | 33 | 28 | 5 | 0 |
| cards-hp67-97-games | 67-games | 37 | 31 | 6 | 0 |
| cards-hp67-97-math | 67-math | 39 | 29 | 10 | 0 |
| cards-hp67-97-navigation | 67-navigation | 39 | 20 | 19 | 0 |
| cards-hp67-97-standard | 67-standard | 26 | 24 | 0 | 2 |
| cards-hp67-97-surveying | 67-surveying | 42 | 40 | 2 | 0 |
| cards-hp67-standard | 67-standard | 21 | 19 | 0 | 2 |
| cards-hp97-standard | 97-standard | 21 | 19 | 0 | 2 |
| cards-hp67-97-ce1 | 67-civil | 35 | 19 | 16 | 0 |
| cards-hp67-97-ee1 | 67-ee | 37 | 23 | 12 | 2 |
| cards-hp67-97-me1 | 67-me | 50 | 31 | 19 | 0 |
| cards-hp67-97-stat1 | 67-stat | 46 | 42 | 4 | 0 |

HP-67/97 sides 1 and 2 of one physical card share one image; each side file has its
own sidecars (bound to its own card bytes).

## Pipeline (`tools/card_art_corpus.py`)

1. **Detect** every card-shaped image on every page (render at long edge 1400):
   HP-65 manuals draw the card as a black outline (two long edges paired, side
   edges confirmed; the cut corner shortens one edge); HP-67/97 manuals print a
   filled colour card (dark band after closing the bright label text). Aspect
   ranges 5.6-6.3 and 5.8-7.0. Table rows of a similar shape are detected too and
   are discarded later because they carry no printed ID.
2. **Crop**: re-render the page at a scale giving a card about 860 px wide, refine
   the card edges, measure the skew from the card's long edges (bottom edge only
   on HP-67/97, whose top carries the code squares), rotate the page when the skew moves an
   edge by at least one pixel across the card, crop the card box.
   `deskew-millidegrees` records that rotation: the rendered page was rotated by
   that many millidegrees (PIL bicubic, white fill, about the page centre) before
   the crop; 0 means none. HP-65 crops are inverted to white-on-black.
3. **Layout**: glyph components (anything touching the crop edge is outline, page
   or code square) are grouped into words on a line; the printed ID is the tallest wide
   word in the upper right (gold on HP-67/97); title line 1 is left of the ID;
   ink beside the ID is a title continuation only when it is a wide phrase centred
   under line 1, otherwise a label's first line. The logo and side tag (outer 7%
   of the card) are furniture. Five key columns are fitted per manual from the
   real cards (fixed tolerance): every HP-67/97 manual gives A at 0.141-0.145 of the
   card width with pitch 0.171-0.173; HP-65 manuals 0.127-0.154 / 0.167-0.175.
   Label phrases are assigned to the nearest key; gold ink is the shifted row.
   A card is **unusable** when a phrase spans more than one key (wider than 1.15
   pitch), sits more than 0.3 pitch from its key, regions overlap, a region has more
   than four ink lines, the ID cannot be located, or ink below the title of a card
   without labels is unassigned. Regions are the ink union + up to 2 px, anchors the
   ink midpoint, ink boxes one per printed line.
4. **Identity**: the printed ID is read by tesseract (a second reader only) four
   ways and accepted by strict majority, with positional O/0, I/1, 4/A, 8/B
   correction; a trailing '4' is dropped only when the ink shows no glyph after
   the letter. Where the pac's full side list is known, an ID outside it is
   treated as unread. An unread image is joined by page order between identified
   neighbours (or, when the manual prints programs out of order, by a unique
   title), only when its OCR'd title agrees with the catalog title; such sides
   carry a note (`printed ID by sequence`/`by title`). Catalog-to-printed mapping:
   the printed ID in the catalog title when present, else the catalog ID; HP-67/97
   `-2` is side 2 of the same card; a few documented overrides
   (`PRINTED_OVERRIDES`). 22 sides note that the printed card letter differs from
   the catalog ID letter (e.g. catalog `BD01A`, printed `BD1-01B`).
5. **Generate**: re-render each page (its hash must equal the extraction's),
   write the sidecars (the staged card + art under `build/card-art/stage/` were
   once admitted by `tools/card_art.py`, retired with the scanned art).

## Reproduce and check

```sh
python3 tools/fetch_pac_manuals.py                  # pinned manuals (gitignored)
python3 tools/card_art_corpus.py extract            # build/card-art/work
python3 tools/card_art_corpus.py generate           # pacs/card-art + build/card-art/stage
python3 tools/test_card_art_corpus.py
```

(The review sheets, `sheets` through `np-card-art-sheet`, went with the scanned art; the geometry tool that remains is `np-card-geometry`, used by `check_card_window.py`.)
