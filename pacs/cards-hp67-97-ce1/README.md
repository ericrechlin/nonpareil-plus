# Civil Engineering Pac I — published-example execution corpus

All18 programs have selected published-example execution coverage:35 accepted sides, comprising33 exact Teenix archive sides and2 separately identified primary-manual ROM-written replacements. Official model-specific edition identity is not established; execution on67/97 does not establish official pack equivalence. No archive code executed.

Primary manual ../manuals-hp67-97/67-civil.pdf supplies independent published oracles.01 checks vector-sum direction, cross product and projection (not printed sum magnitude);02 checks original Ixy, principal-axis Iy, and centroid Ixy outputs in the full four-side rectangular-section example;05 checks examples1/3 bending moment/stress;06 checks example1 area and deflection;07 checks all four beam outputs at50/90 inches;09 checks all four at24/60 inches;11 checks all four at114 inches;13 checks all four at90 inches. Other printed intermediates, branches and examples are not claimed.

All18 have fresh67/97 payload execution.16 archive programs also have physical HP97 ROM SST-listing key entry/write/reload on both models;17 uses the primary listing for its equivalent seventeenth stamping workflow.02 is a full four-side source workflow only, with no stamp claim.02 explicitly selects FIX2 after the archived Output pair selects FIX3, matching the published display precision. Beam and stress scenarios select ENG3.06 enters2.068e11 via exact2068 times100000000 physical arithmetic and squares0.05 through ENTER/multiply. No source instruction is edited.

Negative controls reject missing/wrong later02 output cards and a wrong beam second side, requiring the intended numerical/load failure, exit1 and no sanitizer diagnostics. No catalog/core/UI/frozen-release edits.

Expanded coverage:03 both rectangle/ellipse examples;04 stress rotation/final rotated shear only;08/10/12/14 all five displayed trapezoidal-load example outputs;15 three-span example using the manual slope-factor summary (preparatory CE09/10 slope calculations not claimed), including the two nontrivial computed internal moments125.5e3 and698.3e3 via physical RCL8/RCL4. Their storage follows the primary listing PDF134–135: moments occupy every fourth register, R0 at the last end. Printed paper output is not verified.16 both steel-column examples;18 torque/shear/inverse-load example.

17 uses a fresh ROM-written pair from all223 instructions in primary PDF138–139 (L17-01/02), with example3 steel area1.935 and flange depth2.014. The unchanged rejected archive pair is retained under manual-concrete-source/, excluded from the library. Its step185 recalls I directly; the primary recalls indirectly through I. This produces1.000 instead of1.935, retained as an intended numerical rejection on both models. The primary replacement matches all other223-listing positions. Source flag0 is normalized and English mode chosen via physical keys. The other concrete examples and code-limit flashing behavior are not claimed.

This is selected published numerical coverage for18/18 programs, not exhaustive branches or official HP67/97 edition equivalence.02 remains a full four-side source workflow only; the other17 have ROM write/reload coverage. The final run covered 54 tests.

Post-review terminology correction: the 11.25 principal-axis result is Iy, not
product inertia. README hashes in historical evidence identify checkpoint wording;
program bytes and numerical assertions are unchanged.
