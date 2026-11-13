> Historical research checkpoint cf90ee2. Superseded by the Math library's
> README and `../sources/teenix/math-ma02-oracle/`:10 programs/20 sides now
> verified, and MA02 prefix acceptance is supported by an independent manual
> oracle. The following notes preserve the earlier investigation state.

# Math I candidate research — not a library

No Math library sides are included or counted yet. Exact source hashes are in
`source-audit.json`, matching the incoming archive inventory. Original archive:
`/tmp/np-pac-incoming/HP-67 Math Pac I.zip`. Temporary candidate converter script:
`/tmp/np_prepare_math.py`; candidate manifest/XML files: `/tmp/np-math-candidates`.
They use the existing converter and skip the rejected L02b member. No archive
helper code was executed. Nothing has been copied into a Math card library.

The supplied source has39 sides for19 programs. Program07 has four sides:
4x4 Matrix Setup and4x4 Matrix Solutions are separate two-side programs; do not
load all four as one program. Program09 has one side and needs a user function.

Manual: `../manuals-hp67-97/67-math.pdf`, already pinned by the fetch tool.
MA01's scenario follows PDF9–10; MA03 follows PDF20 example1. Preserved logs
show published numeric outputs on fresh HP-67 and HP-97 instances using exact
source words. These candidates have not yet had independent ROM-stamp/reload
checks or full scenario coverage and are not integrated. MA02's scenario was
prepared from PDF15–16 but has not executed because its second side is rejected.

MA01 retains AUTO in source status. Its initial factorization attempt displayed
0.00 rather than expected2.00 on both models. Explicitly pressing E to select
manual mode (per manual instruction) resolves this; both factorization examples
then pass. AUTO prime-search final0.00 is checked, but transient prime displays
are not asserted. The scenario currently ends in manual mode; a later stamp
check must account explicitly for initial mode rather than alter source headers.

Math L02b violates the accepted envelope's zero-prefix constraint: its first
three words are0000000,7050ab5,7050ab5, while the card checksum and duplicate
checksum both equal7050ab5. The remaining38 members have zero prefixes. This is
an observed format variant, not yet accepted or repaired. Establish a primary
listing/card oracle and published execution before broadening the decoder;
never drop or normalize unknown words just to make import succeed.

Next: finish Math02 format/oracle investigation, then all remaining programs;
add only verified cards with provenance and labels. Standard14 gameplay,
Standard15 diagnostic discrepancy, and HP-65 Reed Relay also remain outstanding.
