# HP-65 label search: subroutine calls search from the top of memory

**Change.** The HP-65 program-memory controller command 0x100 ("mark and
search", issued when a label key A–E executes *inside* a program as a
subroutine call) now searches for the label from the top of program memory.
Command 0x280 ("search for label", used for keyboard A–E and for GTO) still
searches forward from the current pointer and wraps. Before this change both
commands searched forward from the pointer. One line in
`src/proc_classic_hp65.inc` (`hp65_label(c, 1)` in case 0x100).

## Evidence

The decision was made before any code changed, on three sources besides the
two failing pac programs.

1. **HP-65 Owner's Handbook, rev. 7/74** (primary). On printed p. 76 (PDF p. 80),
   for a subroutine call, the main pointer marks its place and "a secondary
   pointer is activated, and it searches for LBL B, starting at the top of
   memory." Under "Direct Branching" (GTO, printed p. 71), the pointer
   "searches downward in memory for the label from the [current position,] not
   from the top of memory" (the bracketed words are garbled in the scan's text
   layer). Keyboard GTO "searches through memory from its current position"
   (p. 65), and a keyboard A press "searched through program memory from its
   current position" (p. 62). The January 1974 edition does not state
   a start point. Printed page = PDF page − 4 in this scan.
   Source: https://literature.hpcalc.org/community/hp65-oh-en-rev774.pdf,
   34,757,940 bytes, SHA256
   `67d94db38f52257fffd327e3e9484d3cc415edff6502e8e2c89e38da7dec3b17`
   (not redistributed here).
2. **Firmware (`hp65.lst` in <https://archived.hpcalc.org/laporte/hp65.zip>).** The user-function
   path issues the two controller commands from separate branches:
   `ufcn1`/`ufcn4` test status bits s8 and s9 and reach either
   "mark and search" (L04104, L04374) for a call made while running, or
   "search for label" (L04302 `ufcn5`, L04257 `ufcn3`) for a keyboard key.
   The controller therefore receives distinguishable commands, so the rule
   belongs in the program-memory chip model, not in ROM handling.
3. **Laporte `sim65.jar` (2010-02-18).** Its `search_label` and `mark_search`
   both call `label_pos(pointerpos(), buffer)` (forward from the pointer).
   The native port was differential-traced against this jar, so it reproduces
   the same rule. The jar is the port's reference, not independent hardware
   evidence; it does not contradict the handbook, it simply never
   distinguished the two commands' start points.

Two HP pac programs whose printed answers were computed on real calculators
need exactly this rule. Stat Pac 2 program 01: D calls E at step 48, intending
LBL E at step 2, not the second LBL E at 52. EE Pac 2 program 22: A calls C and
B at steps 54 and 57, intending the arithmetic subroutines at 15 and 2, not the
user keys at 62 and 76. Under the old rule both programs gave wrong answers in
exactly the routines that make such calls.

## Tests

`tests/hp65.c` keys a program with duplicate labels and checks every path on
the ROM:

- an in-program call from A reaches the *first* LBL B (top of memory);
- a keyboard B reaches the next LBL B forward;
- a keyboard B after the last definition wraps to the first;
- GTO 1 goes forward to the next LBL 1, not the one at the top;
- GTO 2 wraps to the top;
- an in-program call made from below every definition also reaches the first.

Negative control: with the old line restored, the test fails at the first
in-program call check.

## Regression across every HP-65 collection in main

Every HP-65 suite ran against the unfixed core (`*.base.log`) and the fixed
core (`*.fix.log`) in `hp65-label-search/`. Every pass/fail line and every
expected/ROM display line is identical: Standard (147 assertions), EE1 (230),
Aviation + Math1 + EE1 additions (70 programs), Math2 (286), Stat1 (404),
Stat2 (602), EE2 (156), the EE2-18A step trace, the HPP decoder and the native
catalog.

`tools/hp65_label_search_scan.py` covers programs without published-example
scenarios, including all 49 archived Standard/EE1 sides. The two rules can give
different results only where a program calls a label letter that is defined
more than once, *and* a forward search from the call site reaches a definition
other than the first. Of the 393 programs on main (`scan-main.txt`), only
Stat2-01 changes. EE2-16A and Stat2-26A call duplicated labels from after the
last definition, so both rules reach the same target. In the newer EE2
transcriptions (`scan-ee2-continued.txt`), only EE2-22 changes. No previously
passing program changes.

## Retries on the fixed core (`retry-fixed-core.log`)

- **Stat2-01**: all six printed values (−0.96, 0.05, 0.09, 0.96, 0.96, 0.13).
- **EE2-22**: all six printed outputs (−8.37, 122.40, −9.27, 1.18, 29.88, 0.19).
  The parenthetical card-1 intermediate prints "(65.4)". The ROM shows −65.04,
  which matches independent complex arithmetic for ∠Δ, so that intermediate is
  not used as an oracle.
- **EE2-20**: unchanged. Its defect is a stack drop on card 2 and does not
  involve label search, so it stays excluded.
