# HP-65 EE1 numerical verification

**35/35 numbered programs on 40 official sides have selected numerical
verification: 230 exact HP65 ROM display assertions.** This is program coverage,
not exhaustive branches, input domains, or every published example.

The pinned manual is `65-ee1.pdf`, SHA256
`bb156a5cd94def4c29c39898a7ff93b659385821d83724462192951a3f05b6da`.
Printed pages are recorded per scenario; PDF page numbers are printed+2.

## Inventory and preservation

The immutable Greendyk archive supplies 29 sides for 25 programs (01–19,21–26).
They previously had load coverage; new scenarios execute those exact files.
`inventory.json` pins their complete byte hashes, including trailing metadata.
Program 20 Reed Relay has two previously accepted sides and a 14-assertion
scenario in `../cards-hp65-ee1`, reused by the dedicated runner.
Programs 27–35 supply nine newly verified exact Teenix conversions in
`../cards-hp65-ee1`. Together these represent all 40 official sides.

A separately selectable `EE1-18A-corrected` alternative fixes a source defect.
It is one alternative card, not a 36th numbered program. Neither the original
Greendyk entry nor its bytes are renamed, replaced, or edited. The new manifest
contains nine missing sides plus this alternative.

## Source discrepancies and required failures

| Source | Published expectation | Original ROM result | Accepted evidence |
| --- | --- | --- | --- |
| Teenix09A | C2=2.4006e-9 | 0 | Greendyk09A passes both examples |
| Teenix14A2 | C3=2.086e-9 | 5.214e-6 | Greendyk14 pair passes all seven components |
| Teenix16A | low-frequency inch-input L=0.15 | 0.00 | Greendyk16A passes both examples |
| Both archives18A | coil Q=1.08e5 | 1.08e2 | separately identified manual-corrected alternative passes |

The original three Teenix overlaps remain quarantined. Their differing step
positions remain recorded in `../sources/teenix-hp65/overlap.json`. Passing
Greendyk examples does not qualify the differing Teenix streams.

For 18A, printed p128 steps 67–71 are `02,05,83,05,09`, entering 25.59.
The archived steps enter .0256. The new alternative changes exactly these
positions; both original archives remain intact. The original passes the
skin-depth/resistance example; the alternative passes it and the coil-Q
example. The runner requires the original coil-Q numerical failure.

## Manual conflicts and coverage limits

- EE11 p38 says 220μF but gives 2.200000e-6F for the same capacitor. The scenario
  follows the explicit scientific value; the program returns 2.2e-6F.
- EE22 p65 labels frequency MHz; p64's equation requires Hz. The published
  146 MHz case is entered as 146000000 Hz. All expected outputs retain the printed
  values. The conflict is explicit in the scenario and evidence.
- EE15 uses the printed scientific values where rounded prose differs.
- EE03 covers all nine first-example frequencies entered directly, not optional
  iteration or the modified second example. EE04 covers its second ladder
  example, including cancellation of an erroneously entered element.
- EE07 covers T-to-PI across both cards; EE10 covers ideal components and all
  eight linear-sweep points across both cards. Other conversion directions and
  the modified logarithmic sweep are not claimed.
- EE11,29,30,31,24 cover selected first examples. In particular Fourier 31 checks
  all 12 samples and the three significant cosine coefficients, not tiny residual
  terms, the single-coefficient flag, or the sine modification. EE24 exercises
  both cards and all four complex S-to-Y outputs, not reverse conversion.

Display precision is set with actual calculator keys where needed to compare
published rounding. Scientific display strings omit blank separators, e.g.
`1.0805` denotes 1.08×10^5, not decimal 1.0805. No expected value is injected into
calculator memory.

## Reproduction

Build `nonpareil_core` in a native build directory, then run:

```sh
python3 tools/test_hp65_hpp.py
python3 tools/test_hp65_ee1_examples.py build/hp65 /path/to/65.kml --manual /path/to/65-ee1.pdf
```

The dedicated runner checks the pinned PDF if supplied, all 29 legacy hashes,
manifest membership, scenario/card hashes, source instruction equivalence,
exact manual correction, full numbered-program coverage, and four numerical
failure controls. It compiles the existing standalone ROM harness with
`-Wall -Wextra -Werror`, runs 34 new scenarios, and reuses the accepted Reed
Relay scenario. The existing Aviation/Math test runner and payloads are unchanged.
