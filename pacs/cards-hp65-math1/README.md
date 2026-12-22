# HP-65 Math Pac 1

This new collection contains **40/40 verified programs on 40 sides**, with
selected published examples.
All 40 numbered programs are represented; this does not establish exhaustive
branch or domain coverage.

Only these accepted cards appear in the manifest. Original HPP bytes and the
independently qualified decoder mapping are in ../sources/teenix-hp65.
Run `python3 tools/test_hp65_pac_examples.py build/hp65 /path/to/65.kml`
from the repository after building nonpareil_core. No shared catalog or release
packaging changes are included.

Math08 and Math09 exercise chained quartic/cubic/quadratic card workflows;
Math08 covers both published examples, Math09 the first quintic example.
Math16, Math17, Math23 and Math27 currently cover degree-mode examples only.
Math35 covers its first two examples and Math37 its first example. Other
untested modes and examples remain coverage gaps.

Four accepted cards explicitly correct archived instruction defects against
printed manual listings. Original HPP bytes remain unchanged:

- Math08, p95: step50 is `31` (f square root), not `32` (inverse/square).
  The original produces 10.81 where the quartic example requires -1.00.
- Math13, p100: restore `RCL 4` at step31 and the third `R/S` plus following
  roll-down at steps36–37; shift later instructions three positions and discard
  three trailing NOPs. The original first displays 53.13 instead of 7.07.
- Math14, p101: step35 is addition (`61`), not division (`81`). The original
  rotation leaves 2.00 instead of -10.61 as its second coordinate.

The runner checks each precise correction and requires all four originals to
fail their published numerical scenarios. Math03's alternate archive remains
excluded as previously documented. These are selected numerical checks, not
exhaustive domain or branch coverage.

Math33, p120: the archive omits two digit `2` instructions. Restore them at
steps30 and56, shift later instructions, and discard two trailing NOPs. The
original produces -46.34 where the first interpolation example requires -0.08;
all three printed results pass after correction. This original is also a
required numerical negative control.

Math35–37 require user-defined functions. Their scenarios enter the printed
functions using actual ROM keys in program mode, save to a temporary card,
then load that card in a fresh calculator before checking the published
results. Those customized cards are transient test artifacts, not extra
official sides. Math40 checks the determinant with Math38 before loading the
inverse program and checking all nine inverse entries.

Math20 reproduces the manual's documented principal angle 59.01 degrees;
the manual identifies the secondary triangle angle as 120.99 degrees. The
scenario checks the stated calculator output. Degree-minute inputs in
Math20–22 are entered as decimal degrees.
