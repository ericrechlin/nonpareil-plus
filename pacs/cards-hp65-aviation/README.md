# HP-65 Aviation Pac 1

This new collection contains **29/29 verified programs on 31 sides**, with
selected published examples.
All 29 numbered programs are represented; selected numerical examples do not
establish exhaustive branch coverage.

Only these accepted cards appear in the manifest. Original HPP bytes and the
independently qualified decoder mapping are in ../sources/teenix-hp65.
Run `python3 tools/test_hp65_pac_examples.py build/hp65 /path/to/65.kml`
from the repository after building nonpareil_core. No shared catalog or release
packaging changes are included.

Two manual discrepancies affect the published examples. AV1-07
summary values differ from its keystroke table; AV1-11 summary omits the
negative temperature sign. Tests follow the published keystroke tables.

AV1-25 Course Correction is a **manual-corrected conversion**, not an exact
archive conversion: step 57 is 32 (inverse prefix), step 94 is 34 06 (recall
distance). Both follow the printed p.113 CODE column; the printed KEYS column
is inconsistent at those rows. Original archive returns 85.50 instead of
96.93 and is retained as a numerical negative control. All other bundled
Aviation cards are exact source conversions.

AV1-26 covers both cards: the printed sunrise examples and independent
calculations of the printed sunset equations for the same dates. Sunset
results are 00:51 and 03:30 GMT the next day. The manual gives no numerical
sunset example. Both custom-card programs AV1-05 and AV1-29 now pass their published
examples after ROM-keyed programming, W/PRGM blank-card capture/save, and
fresh-calculator reload. The generated sample constants/customized cards are
transient test artifacts, not extra official sides.
