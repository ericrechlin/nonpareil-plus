# Statistics Pac I — verified Teenix corpus

All 21 programs and all 46 exact archive sides have selected published-example execution coverage on both models. No catalog or frozen-release changes.

Exact decoded archive words are retained. Model-specific official edition identity is not established; running these sources on both HP-67 and HP-97 does not establish official pack equivalence.

The independent oracles are the published examples in `../manuals-hp67-97/67-stat.pdf`. Selected checks cover factorial 5!, 27P5, 73C4; both chi-square examples; both t examples including negative x; both F upper-tail examples; and the 15-pair Spearman example including mistaken-pair removal, correlation and z. Factorials above 69 and printer output are not covered. Manual display mode is used (initialization leaves flag 0 clear).

Each program is tested by loading exact source cards into fresh HP-67 and HP-97 simulations. For 18 programs, independently, the HP-97 ROM SST listing is entered using calculator keys, run against the same published results, written by the ROM to cards, and reloaded on both models. This is execution evidence, not proof from codec roundtrip. Source tests separately pin bytes and reject wrong second sides and confirm header-directed reversed-order loading against the numerical scenario.

Labels reflect the manual A–E controls; print-mode labels describe functionality, not verified printer coverage. Archive Python helpers were not executed.

Expanded coverage: program03 ungrouped data, erroneous-point removal, mean and all three moments, skewness and kurtosis (grouped data not yet covered); program06 all four school groups and published ANOVA table; program16 both unequal and equal expected-frequency examples, including erroneous-pair removal.

Further coverage: program01 all published ungrouped-example outputs and pair removal (grouped data not covered); program17 both two-row examples including correction and the three-row example with correct input data.

Additional coverage: program04 all four published random sequences and uniform summary outputs (PDF28 normal fourth value visually confirmed81.23; OCR51.23 was wrong); program05 sample count/mean/SD only, no histogram-list or printer claim; program15 paired and independent two-means examples; program21 both infinite and finite customer examples. All selected numerical scenarios pass on both models and ROM stamping/reload. No program bytes were modified to obtain these results.

Final coverage adds two-way ANOVA row/column sums and F ratios; all published covariance outputs through its three-side workflow; both normal-distribution examples through four sides; regression coefficients, R squared (nine places), prediction and sums; four-side polynomial approximation coefficients and evaluation; control-chart extrema, means, ranges and limits; all eight finite-lot OC points and the first four infinite-lot points (last tiny probability not asserted).

Programs08/09/14 have complete source-card workflows on both models but **no stamping claim**: they replace program cards while preserving data. The other18 programs have ROM key-entry/write/reload checks. No byte equivalence or official HP67/HP97 edition equivalence is inferred from numerical execution. Printed output and exhaustive input coverage remain unverified.

Card filenames separate the pac prefix and program number with a hyphen. The manifest keeps the original IDs for saved selections.
