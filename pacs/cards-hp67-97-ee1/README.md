# EE Pac I — executable corpus with explicit source identity

All **18 programs, 37 library sides** now have selected published numerical
checks on fresh HP-67 and HP-97 simulations. Of these, **35 sides preserve the
Teenix archive exactly**; the two Network Transfer Functions Output sides are
ROM-written from an independently transcribed primary-manual listing. The
original archive Output pair fails the published example and is excluded.
This completes EE program coverage, not all examples/branches or the original
25-pac request. The development library and frozen release remain separate.

## Sources and identity

`../sources/teenix/ee.zip` is the unchanged archive from
https://www.teenix.org/HP-67%20EE%20Pac%20I.zip, SHA256
`c28845575ac1e33f6b53dc5da0f2c7d4fa7b0cb1d842affe4790bc28766cc21f`.
Its 37 HPP members use the model-67 NeWe envelope. Each included archive side
preserves all 34 words, including status and checksum. The collection also
includes two sides transcribed from the manual. Two archive members were
excluded. Original bytes are never patched to make an example pass.

The external numerical oracle is Hewlett-Packard's EE Pac I manual:
https://literature.hpcalc.org/community/hp6797-pac-eleceng-en.pdf, SHA256
`3e79cf55901f5ebb8542445410e085285f829c478a469b680d10236e61d7a5e6`.
Archive names, envelope model identifiers, successful execution and official
edition identity are distinct evidence. This corpus does not establish that
these bytes are the separately released official HP-67 and HP-97 editions.

Except the manual Output listing, `.listing` files are HP-97 ROM SST display
dumps, including padding; they are not independent manual transcriptions.
The stamp harness keys them, runs independent published examples, writes through
the ROM, and repeats those examples after fresh card loads on both models.
Roundtrips support the harness; the numerical oracle is the primary manual.

## Published execution coverage

| Program | Checks and limits |
| --- | --- |
|01 Network Transfer Functions|Four-side resistor-network example: transfer-admittance angle/magnitude, load current, input-impedance angle/magnitude. Exact archive Input cards plus manual-derived Output cards; other network example pending|
|02 Reactive L-Network Impedance Matching|All eight reactances across four alternatives|
|03 Class A Transistor Amplifier Bias Optimization|Complete example inputs through final power gain22.9; intermediate printed temperatures/currents and resistor stack not asserted|
|04 Transistor Amplifier Performance|All five angle/magnitude pairs|
|05 Transistor Configuration Conversion|All eight common-collector to common-base outputs|
|06 Parameter Conversion|All four h-parameter angle/magnitude pairs from the S-matrix|
|07 Fourier Series|All twelve sample entries and seven harmonic index/coefficient triples, including printed small residuals|
|08 Active Filter Design|All five high-pass components; low-pass and band-pass branches pending|
|09 Butterworth or Chebyshev Filter Design|Four-side Butterworth example: order6 and all18 component index/value outputs; Chebyshev branch pending|
|10 Bode Plot|Four published example2 group delays at50,50.5,51,57.5Hz; single-frequency sweep segments and physical RCL3, not graphical/complete-sweep coverage|
|11 Resistive Attenuator Design|Both examples: minimum loss, desired loss and final R3 for T/Pi networks; R1/R2 stack values not asserted|
|12 Smith Chart Conversions|All four examples, including both reflection/impedance pairs|
|13 Transmission Line Impedance|All three examples|
|14 Microstrip Calculations|Both examples: final impedance and unloaded Q; preceding printed velocity/loss/resistance excluded|
|15 Transmission Line Calculations|Example1 exact lossy-line angle/impedance; combined Microstrip example2 pending|
|16 Unilateral Design|All seven gain/merit values and six gain-circle center/radius pairs; no graphical assertion|
|17 Bilateral Design|Stability, maximum gain and both optimum reflection pairs|
|18 Bilateral Gain and Stability Circles|Examples1–2: gain-circle center/radius and mapped source reflection, using the separately loaded EE17 source; unstable-device example3 pending|

Physical CF0 selects manual output where supported, per manual PDF8. Some
programs print unconditionally or use flags for other purposes; those have
narrower checks above. FIX/ENG keys select the manual's precision. The HP-67
harness explicitly presses FIX before DSP precision, rather than assuming DSP
changes the mode. R/S cleanup differs by program: Network Output's CF0 mode
alternates the two outputs indefinitely, while others return after their final
result. No expected value is accepted solely from a roundtrip or visual OCR.

EE03's earlier candidate check incorrectly treated a waiting display as a
printed temperature. The final check follows the complete published input
sequence and asserts the power gain after completion; it makes no claim about
unobserved printer output. EE10's R3 is the group-delay value loaded for output
at primary listing PDF116 step103. The scenario recalls it through the stock
keyboard after each segment completes; it never reads/writes program RAM or
substitutes a calculated expected answer. The four expected delays are printed
in primary manual PDF56–57.

## Network Output: independent manual-derived alternative

The archived Output pair returns34.00000 where primary PDF13 specifies transfer
admittance−29.41e−3. This failure is reproduced on both models. Its edition or
cause remains unresolved; it is not called a ROM bug. Exact rejected XML and
its ROM display dump remain under `manual-output-source/`, and the original
HPP bytes remain in the pinned archive.

`EE1-01-output-manual.listing` was independently transcribed from PDF96–97,
160 instructions. `manual-output-source/manual-mnemonics.txt` preserves that
transcription. The two included Output cards were written by the HP-97 ROM,
then numerically checked after fresh HP-97 and HP-67 reloads. Their status
reflects the validated scenario, rather than claiming an original archived
status/header. No card or instruction bytes were synthesized.

The standalone stamping scenario enters the resistor network's ABCD matrix
through STO keys. With unit series matrix S=[1,1;0,1] and shunt matrix
P=[1,0;1,1], the primary circuit gives (SP)^3 S=[13,21;8,13]. These are input
coefficients, not program bytes. The full four-side scenario independently
uses the unchanged archive Input program to compute the network, then loads
the manual-derived Output cards and reproduces the same published answers.

## Stamping boundaries and validation

EE01 Output and EE09 filter-order stages have separate stamping checks; their
complete multi-program workflows run directly on both models. No separate
stamping claim is made for EE01 Input, EE09 component generation, or EE18's
dependent workflow. Scenario card swaps are read-only and prohibited in stamping
mode, so tests cannot overwrite the program whose write/reload they claim to
validate. Missing/mixed EE09 second sides and the excluded EE01 archive pair
must fail the independent numerical scenarios on both models.

`card-ee-source` checks exact source/manual hashes and inventory; `card-ee-*`
runs the numerical workflows; `card-stamp-ee-*` covers the stated stamping
scope.

Metadata discrepancies are retained explicitly: EE02's envelope title begins
`Network T`; EE08's BMP repeats Fourier artwork (labels instead come from
primary PDF42–45); EE17's filename says `Unilateral` although primary PDF84
and its artwork say `Bilateral`. Other labels render source artwork in concise
ASCII, including shifted functions. Original copyrights remain unchanged.
