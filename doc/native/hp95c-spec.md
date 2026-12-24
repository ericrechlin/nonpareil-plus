# HP-95C (reconstructed): behaviour specification

Nonpareil's HP-95C is a **reconstruction**. HP's ROM was never dumped, so this ROM was
written for Nonpareil from HP's published documentation, reusing the HP-97's math routines. It is not
HP's ROM.

This file is the contract the reconstructed ROM is written and tested against. Every behaviour cites
the page it comes from. Every point the books leave open is a numbered **decision (Dn)**: the choice
made, why, and what would change it. **Any decision may be overruled**; the ROM and the tests follow
this file.

## Sources

| Document | URL | SHA-256 |
| --- | --- | --- |
| HP-95C Owner's Handbook and Programming Guide, 00095-90001, Jan 1977, 232 pp ("OH") | https://literature.hpcalc.org/community/hp95c-ohpg-en.pdf | `fa2379990c6df63a00ee3e6f4e0f9214ebc7e954572c787efdfe638003ca409d` |
| HP-95C Applications, 00095-90003, 1977, 164 pp ("Apps") | https://literature.hpcalc.org/community/hp95c-apps-en.pdf | `0af18ff0f8a514932609506809aa10529b33d579faef71c4a774aa3babad553f` |

Citations are "OH PDF n / p. m" (PDF page / printed page). Both are hpcalc.org colour scans read
from the page images; their OCR is not relied on for listings, keycodes or numbers. For the HP-97
comparison, the HP-97 Owner's Handbook and the reconstructed HP-97 ROM (`ncd/67-97/`) were used.

**How decisions are made**, in order of authority:
1. what the books state or show in a worked example;
2. what the Applications book's programs need to give their printed results;
3. what the HP-97 code we reuse already does;
4. the simplest rule consistent with the above.

## 1. The machine

- The HP-97's desktop body with **no card reader**. Same 10+2-digit red LED display, the same
  thermal printer with a **MAN / TRACE / NORM** switch, a **PRGM / RUN** switch, an ON switch, a
  paper-advance button, and a **7-key buffer** (OH PDF 8–10 / p. 4–8).
- **Continuous Memory** keeps all programs, the 16 numbered registers and I, the trig mode and the
  display format and digit count. The stack is cleared and the program pointer goes to A-000 at
  every power-on (OH PDF 203 / p. 199).
- A power interrupt to memory shows **SEE 1**, clears everything, and comes back in DEG, FIX 2, at
  A-000 (OH PDF 211 / p. 207).

## 2. Keyboard and keycodes

Keycodes are row/column, counted top-down and left-to-right **across the whole keyboard**. Every
key counts as one, and arithmetic keys have no minus sign. Digits use single-digit codes. User keys
A–D appear in keycodes as letters, f is 61 and g is 62 (OH PDF 113 / p. 109).

| Row | Key (code): primary / gold f (61) / blue g (62) |
| --- | --- |
| 1 | x⇄y (11) / PRINT STACK / CLEAR STACK · R↓ (12) / PRINT REG / CLEAR REG · R↑ (13) / PRINT Σ / CLEAR Σ · PRINT x (14) / SPACE |
| 2 | ENTER↑ (21) / FIX n / DEG · CHS (22) / SCI n / RAD · EEX (23) / ENG n / GRD · ÷ (24) / H→H.MS |
| 3 | A B C D (31–34, shown as A b C d) / PRINT A–D / CLEAR A–D · STO (35) / STO i · 7 / SIN / SIN⁻¹ · 8 / COS / COS⁻¹ · 9 / TAN / TAN⁻¹ · × (39) / H.MS→H |
| 4 | √x (41) / x=y / x=0 · x² (42) / x≠y / x≠0 · yˣ (43) / x≤y / x<0 · 1/x (44) / x>y / x>0 · RCL (45) / RCL i · 4 / LN / eˣ · 5 / LOG / 10ˣ · 6 / →R / →P · − (49) / H.MS− |
| 5 | % (51) / %Σ / Δ% · I (52) / ISZ / DSZ · GSB (53) / RTN · SST (54) / BST · CLx (55) / DELETE · 1 / INT / FRAC · 2 / ABS / N! · 3 / x̄ / s · + (59, tall, rows 5–6) / H.MS+ |
| 6 | f (61) · g (62) · GTO (63) / LBL n / JUMP X n · R/S (64) / PAUSE · 0 / LAST X / π · . (66) / L.R. / ŷ · Σ+ (67) / Σ− |

**D1 (keycodes the books never print).** Composite codes follow the handbook's pattern:

| Function | Code |
| --- | --- |
| STO .n | `35 66 n` |
| RCL .n | `45 66 n` |
| STO ÷ n | `35 24 n` |
| Σ+ | `67` |
| Σ− | `61 67` |
| L.R. | `61 66` |
| ŷ | `62 66` |
| RCL Σ+ | `45 67` |
| RCL I | `45 52` |

The I key alone records `52`. These come from the key positions in the OH figure (PDF 10 / p. 8)
and its stated rule (PDF 113 / p. 109).

**D2 (letters in keycodes).** A and C display uppercase, b and d lowercase, as the OH displays show.
Program markers display as `A-000  lbl A` (OH PDF 111 / p. 107).

## 3. Functions

The HP-95C's operations are those of Appendix C (OH PDF 213–216 / p. 209–212). Its function index
(PDF 217–232) is the checklist the ROM is tested against. Relative to the HP-97:

- **Unchanged from the 97** (the 97's routines are reused):
  - arithmetic, yˣ, √x, x², 1/x, π, N!, ABS, INT, FRAC, %, Δ%;
  - LN, eˣ, LOG, 10ˣ;
  - trig and inverse trig in DEG/RAD/GRD, →R, →P, →H.MS, →H, H.MS+;
  - the eight conditional tests, R/S, RTN, PAUSE, PRINT x, SPACE;
  - stack operations.
- **New on the 95C:**
  - L.R. (intercept in X, slope in Y; OH PDF 100–101 / p. 96–97);
  - ŷ (ŷ = A + B·x; PDF 102 / p. 98);
  - %Σ (100·x / Σx; PDF 94 / p. 90);
  - H.MS− (y − x in H.MS; PDF 82 / p. 78);
  - CLEAR STACK; CLEAR Σ (R.0–R.5 only; PDF 69 / p. 65);
  - PRINT Σ; JUMP; GTO A–D; user keys as subroutine calls;
  - PRINT and CLEAR per program;
  - FIX n / SCI n / ENG n as one step.
- **Absent on the 95C:**
  - flags (SF, CF, F?), RND, D→R and R→D, x⇄I, P⇄S and the secondary registers;
  - registers A–E, DSP and DSP i, GTO i and GSB i, ISZ (i) and DSZ (i);
  - labels A–E and a–e, step addressing (GTO .nnn), CL PRGM, PRINT PRGM;
  - all card functions (OH PDF 8–11).
- **Stack lift** (Appendix C):
  - ENTER↑, CLx, Σ+ and Σ− disable lift;
  - every test, branch, label, print, display-format, mode and clear function is neutral;
  - everything else enables it.

## 4. Registers

- R0–R9, R.0–R.5 and I: 17 registers.
- Σ+ accumulates into R.0 = n, R.1 = Σx, R.2 = Σx², R.3 = Σy, R.4 = Σy², R.5 = Σxy. These are
  ordinary registers. (Physically R.k is 0x33 + k: n = 0x33, Σx = 0x34, Σx² = 0x35, Σy = 0x36, Σy² = 0x37,
  Σxy = 0x38; the 97 kept n at 0x39, which is program C's length now; D33, D41.) After Σ+, X = n with no lift, and Y is unchanged (OH PDF 92 / p. 88).
- STO i and RCL i address ABS(INT(I)): 0–9 are R0–R9, 10–15 are R.0–R.5, anything else is
  **SEE 7** (OH PDF 183 / p. 179).
- Storage arithmetic works on R0–R9 only (OH PDF 69 / p. 65).
- **Overflow** in storage arithmetic or Σ±:
  - the operation **is performed**, the register is set to 9.999999999 E99, and SEE 6 is shown
    (OH PDF 70–71 / p. 66–67; the same for Σ+ and Σ−, PDF 92 / p. 88: the six sums are stored saturated, X is n, SEE 6
    is shown; done in phase 5: `L6765` and `see6b`, and the end of `op_sigma_plus`). The 97 instead refuses (SEE 5).
  - Overflow of X shows all 9s with no error (PDF 46 / p. 42).
- CLEAR REG clears R0–R9 and R.0–R.5, and leaves the stack and I (OH PDF 68 / p. 64).
- **D3 (underflow).** A result too small to represent is 0, with no error, as in the 97's math
  package, which is reused.

## 5. Program memory and execution

**Stated in the handbook:**
- 200 steps for instructions, shared by four programs A, b, C, d.
  - Each program follows its marker (A-000 … d-000). Markers take no space and cannot be deleted
    (OH PDF 112 / p. 108).
  - Steps are numbered within their program.
  - Each instruction takes one step, however many keys it needs.
- **Memory full:** keying a further instruction gives **SEE 2** and loses nothing (OH PDF 137 /
  p. 133).
- **Insert and delete:**
  - A new step is inserted after the displayed step (PDF 136 / p. 132).
  - DELETE removes the current step and shows the step before it; deleting at A-001 shows
    `A-000  lbl A` (PDF 138–140 / p. 134–136).
  - BST at step 000 stays at 000 (PDF 137 / p. 133).
- **CLEAR A–D** (PRGM mode only) clears one program and sets the pointer to its marker; the display
  blinks zeros during a long clear (PDF 113–114 / p. 109–110). In RUN it only cancels the g
  (PDF 129 / p. 125).
- **Labels** 0–9 are local to each program and may repeat.
  - GTO n and GSB n search downward from the current step, wrap to the top of the same program,
    and never leave it. A missing label gives **SEE 4** (OH PDF 145–147 / p. 141–143).
- **GTO A–D:**
  - in a program, goes to that program's top and keeps running;
  - from the RUN keyboard, positions the pointer without running (PDF 148 / p. 144, PDF 130 /
    p. 126).
- **JUMP X n:**
  - branches to the first LBL n in program X and does not push a return (OH PDF 191–194 /
    p. 187–190);
  - JUMP to the current program records GTO n (PDF 192 / p. 188);
  - a pending return survives a JUMP: the example on PDF 196 / p. 192 returns to the original
    caller.
- **A user key (A–D) as an instruction** calls that program as a subroutine from its top, and
  returns after its RTN or end. Keying GSB B records the same instruction (PDF 195–196 / p. 191–192).
- **Three pending returns;** a fourth gives **SEE 3** (PDF 175 / p. 171). The limit is shared by
  calls into other programs (PDF 196 / p. 192).
- **Keyboard starts:**
  - A–D starts that program; GSB n from the keyboard runs label n as a subroutine.
  - Both forget pending returns; R/S keeps them (PDF 175–176 / p. 171–172).
- **The end of a program acts like a RTN** (OH PDF 170 / p. 166).

**Decisions:**

- **D4 (label search start).** GTO n and GSB n search from the step *after* the current one, through
  the program's last step, then from its step 001 back to the current step. JUMP X n searches X
  from X-001. Complex Operations and Annuities repeat labels and need this ordering (Apps).
- **D5 (keyboard GSB n and GTO n).** They resolve in the program that holds the pointer, the one the
  display shows in PRGM mode (OH PDF 175 / p. 171: "searches the current program").
- **D6 (pointer after a halt).** The book is not consistent, so each case follows its own evidence:
  - A RTN with no pending return halts and leaves the pointer on the **next** step, so R/S resumes
    there. Chi-Square, Paired t, Two Means and Sideshots need this; their worked examples stop at
    a RTN and continue with R/S (Apps).
  - If that RTN is the last step of its program, the pointer goes to the program's step 000. This
    is the OH's quadratic example: "returns to the top of A and halts" (PDF 171 / p. 167).
  - Running off the end without a RTN leaves the pointer on the last step (OH PDF 116 / p. 112,
    PDF 134 / p. 130).
  - After PRINT A–D the pointer returns to 000 (PDF 134 / p. 130).
  - Phase 5 checks all four against the books' examples.
  - Phase 3 implements the first three as stated, with the 97's pointer, which is the step R/S runs
    next.
  - **R/S after running off the end (an owner's HP-95C).** With A = `1`, `+`, RUN, `GTO A`, `5`, `R/S`
    shows 6.00 and a second R/S shows 7.00: the program runs again from the top, so `1 +` runs on 6.
    This is the same rule as SST's (D7): execution goes on with the next step after the one the
    calculator is set at, and after the last step that is the marker. Held, R/S shows the step it
    starts with, A-001. The reconstruction first ran the last step again (6.00). It now recognizes the
    case as D7 does (the PC on the last step, which the fetch checkpoint shows ran last) and goes on
    from step 000 to step 001, as R/S from step 000 does. Not changed: an R/S step or a RTN halts with
    the pointer on the next step (on step 000 after a final RTN), and R/S goes on from there; GTO A or
    a step chosen in PRGM other than the last runs from that step. A step chosen in PRGM that is the
    last step and was the last to run also goes on from the top; no owner result covers that case,
    which needs the program to have run to its end before.
- **D7 (SST past the last step).** SST at a program's last step moves to that program's step 000
  (PRGM and RUN). The books only state the BST case; this keeps the pointer inside the program, as
  the label search does.
  - **Phase 5 refinement (OH PDF 133-134 / p. 129-130).** Single-stepping the Pythagorean program in RUN with SST, "the HP-95C is set at the final
    step, step A-005" after the last instruction is executed: the pointer stays on the last step, as when a running program ends (D6), where the ROM
    wrapped it to step 000. Fixed in `pg_run` (it now also acts for SST).
  - **A further SST (an owner's HP-95C).** In an empty A holding only x², RUN, `GTO A`, `2` and repeated SST show 4.00, 4.00, 16.00, 16.00,
    256.00, 256.00: after the last step SST moves to step 000, runs nothing, and the next SST runs step 001. The book's rule says the same:
    SST "begins program execution with the instruction in the next step of program memory from wherever the calculator is set" (OH PDF 133 /
    p. 129), and after the last step the calculator "is set at the final step" (PDF 134 / p. 130). Held, SST shows that next step:
    `A-001 42`, then the marker `A-000 1b1 A`, and so on. The reconstruction keeps its pointer as the next step to execute, so it
    recognizes the case when the PC is the program's last step and the fetch checkpoint (0x0a, D9) holds that PC, i.e. the last step ran
    last, whether by SST or by running off the end. SST then moves to step 000 and goes on as BST does in RUN (shown while held, X on
    release). The PRGM display then shows the marker. `pa_w` (95c.asm, bank 1 block @12), from `pg_at0`. R/S at the same point goes on
    from the top (D6), also confirmed on the owner's calculator.
- **D8 (a user-key step calling its own program).** A bare A step inside program A calls A from its
  top as a subroutine (so it counts a return level). No book example does this.
- **D9 (stopping).** Any key stops a running program, but not inside a digit-entry sequence: the
  number is completed and the next step executed first (OH PDF 165 / p. 161).
  - A key pressed during a PAUSE ends the pause, and the program stops after the PAUSE: the key
    is not used, X is kept, and R/S resumes with the next step. This is what a key does between
    steps. The interrupt key is discarded even when the next operation ends the program.
    PRGM shows the last executed instruction. Returning to RUN and pressing R/S continues with
    its successor. The reconstruction keeps the two positions (including return stack and
    partition descriptor) in separate RAM words while the user inspects the stop.
  - The 97 instead lets digits be keyed in during a pause. The 95C handbook only says a key stops
    the program (OH PDF 164 / p. 160), so the 95C does not.
- **D10 (display while running).** Blank while a program runs, as on the 97 (not stated in the OH).
  A label search from the keyboard is blank as well.
- **D25 (JUMP to a missing label).** SEE 4, with X the current program and the pointer at X-000,
  where the search began. Not stated in the books.

**Implementation (phase 3).** Program memory keeps the 97's layout and code (D23). The programs
follow one another, so a program's step 000 is the PC of the step before its first.
- Registers the 95C does not otherwise use:
  - 0x31, 0x32, 0x39 and 0x3c hold the lengths of A, b, C and d (BCD); 0x33-0x38 are R.0-R.5 (D33).
  - 0x3a holds the current program, the PC of its step 000 and the PC of its last step. These are
    recomputed whenever the program or a length before it changes.
  - 0x30 and 0x3b are scratch; 0x3b C[9] is the SEE number.
- The 97's PC register holds the PC and three returns. A pending return also keeps its program:
  4 × the program is added to the return's register digit.
- incpc keeps the PC within the program, so SST, the end of a program and the label search share
  one rule.
- The label search moves the PC one step at a time. That takes about 125 instructions per step,
  so a missing label in 200 steps takes about 7.6 s at the model's 3,300 instructions a second.
  Phase 4 replaces it with a register-at-a-time scan (D24, D40: 18,657 instructions for
  a missing label in 200 steps became 2,623).

## 6. Display

- FIX n, SCI n and ENG n (n = 0–9) set the display and print format, and are kept by Continuous
  Memory (OH PDF 37–45 / p. 33–41).
- FIX switches to SCI 9 for numbers too large (≥ 10¹⁰) or too small to show, and reverts on new
  entry or CLx. ENG never switches (PDF 43–44 / p. 39–40).
- **D11 (the small-number switch and exponent layout).** Exactly as the HP-97's number-output
  routine, which is reused unchanged (`ncd/67-97/6797.asm` number output). The Applications book's
  displays (`1.308000000-03` in FIX 2, `3.710731485 15`, ENG `-211.8 -06`) are its checks.
- **Errors** show `SEE n`:

  | Code | Cause |
  | --- | --- |
  | SEE 1 | power interrupt |
  | SEE 2 | memory full |
  | SEE 3 | fourth return level |
  | SEE 4 | missing label or marker |
  | SEE 5 | improper math (the list on OH PDF 211 / p. 207) |
  | SEE 6 | storage overflow |
  | SEE 7 | (i) out of range |

  On seven segments S and 5 are the same glyph, so the display text reads `5EE n`.
  Any key clears the error and is not executed. The paper-advance button clears it and advances
  the paper. PRGM clears it. X is shown again. A running program stops **at** the failing step
  (OH PDF 46–47 / p. 42–43, PDF 166 / p. 162).
- **D12 (a key that means nothing after a prefix).** The prefix is cancelled and the key is not
  used, for example FIX followed by a non-digit, STO followed by f, or g followed by a key with no
  g function. This is the same rule as an error-clearing key, and the conservative choice, since
  no keystroke has a hidden effect. Not stated in the books.

## 7. Printer

**Modes:**
- **MAN** prints only the PRINT functions and paper advance.
- **NORM** prints the keyboard history: numbers with the function that ended them, and function
  symbols.
- **TRACE** adds every result marked `***`, prints each executed step (`A-001 X²`), and verifies
  keyed steps in PRGM mode (OH PDF 26–27 / p. 22–23, PDF 123–125 / p. 119–121, PDF 141 / p. 137).

**Formats** (OH PDF 42–49, 68, 93–94, 110, 125):
- Numbers are right-justified.
- A keyed number prints as keyed, in the FIX format when no digits would be lost.
- Positive exponents print with `+`.
- **PRINT STACK** prints `PR S`, then `T Z Y X`.
- **PRINT REG** prints `PR R`, then R0–R9 and R.0–R.5, each as value, `←` and name. I is not
  printed.
- **PRINT Σ** prints `PR Σ`, then N, ΣX, ΣX², ΣY, ΣY², ΣXY.
- **A program listing** is `A-000 LBLA`, then `A-nnn` and the step's symbol, with no keycodes and
  an uppercase letter. It starts at the current step if that program is current, otherwise at 000.
- Errors print right-justified as `SEE5`.

**Decisions:**
- **D13 (NORM while running and in PRGM).** NORM prints nothing for steps executed by a running
  program (only their PRINT functions), and nothing while keying in PRGM mode; only TRACE verifies
  (implied by OH PDF 123–125 / p. 119–121).
- **D14 (no paper).** Printing does nothing and no error is raised (OH PDF 207 / p. 203: "the paper
  advance pushbutton operates, but the printer does not").
- **D15 (the `←` glyph and the character set).** The 95C's printer characters are drawn from the
  handbook's printed tapes. `←` uses the HP-97 printer's arrow glyph if the tapes match it, otherwise
  a new glyph drawn from OH PDF 68.
- **D16 (listing in TRACE and NORM).** The same format as MAN (no keycodes). The OH only shows MAN.

## 8. Continuous Memory and power-on

- **D17 (power-on).**
  - At every power-on: the stack and LAST X are cleared, pending returns are cleared, any error is
    cleared, and the pointer goes to A-000 (OH PDF 203 / p. 199; LAST X and the returns are not
    stated, so they are cleared to match the stack).
  - Memory survives when a signature word written by the ROM is intact; otherwise memory is cleared,
    the calculator comes up in DEG, FIX 2 at A-000, and SEE 1 is shown.
  - In the emulator, RAM survives power-off. SEE 1 therefore shows on a fresh calculator, or after
    Reset in the app, which is honest: the memory really is new.
- **D26 (the signature and the trig mode).**
  - The signature is the unused digits C[12:3] of register 0x31 (A's length), all 9s. A garbled
    or new memory fails the check.
  - The trig mode lives in status bits, which every power-on clears. DEG, RAD and GRD therefore also
    record it in 0x3e C[3] (the 97's flag F0; the 95C has no flags): 0 DEG, 1 RAD, 2 GRD. The
    warm start sets the bits from it again.

The 95C paper button drives PICK's advance input. A tap feeds one blank line, a hold repeats,
and using it at SEE acknowledges the error. Both the button and SPACE terminate digit entry. The reconstructed status display clears its
punctuation before drawing SEE. A long program clear flashes zeros while removing steps.
R/S held in RUN shows the starting instruction. SST over a call executes through its
matching return, including nested calls and implicit returns at program ends (pp. 157–172).
Appendix C's neutral operations preserve the previous stack-lift state.

## 9. Speed

- **D18.** The ROM runs at the Topcat's emulated clock speed, unadjusted. Its PAUSE is about 15%
  shorter than the 97's: the flag-free pause loop (D21) has fewer instructions per pass. The OH
  says only "about one second" (PDF 163 / p. 159). The OH's Manhattan loop
  "will take 4–5 minutes" (PDF 182 / p. 178), about 70–90 ms per step. It is recorded as a
  comparison, not a target.

## 10. The Applications book as tests

- 44 programs, 67 worked examples, 469 expected outputs (202 printed, 267 displayed).
- They become authoritative after an independent second transcription, diffed against the first.
- **D19 (book errata).** Where an example is inconsistent with its own listing or arithmetic, the
  oracle is corrected and the correction cited, not the ROM. Six in the Applications book, none in a
  listing (`pacs/programs-95c/hp95c-applications/README.md`, and a note with each program):
  - Complex Operations, p. 11: "2 A" should be "2 CHS";
  - Normal Distribution, p. 92: "STO 0" should be "STO 1";
  - Hyperbolics, p. 160: ".65 C" should be ".65 CHS";
  - Static Equilibrium, p. 109: displayed `0.06` should be `0.00`;
  - Count-Down Timer, p. 53: B prints 15413.3336, then the display shows 0.0000;
  - Composite Section Properties, p. 114: `f REG` should be `g REG`.

  The OH has three: keycode `29` for `24` at A-018 (p. 168), `b-001 lbl b` for `b-000` (p. 160) and
  `d-001 lbl d` for `d-000` (p. 142).
- **D20 (combined surveying programs).** Field Angle, Bearing and Inverse each need their own
  partition-D stub, and the book gives no combined listing, so they are tested one at a time.

## 10b. Phase 5 summary: the Owner's Handbook examples (for review)

The examples were transcribed from the page images (the independent
second reading was still to come then; the dice program of PDF 173-175 was transcribed
separately). Tests are `tests/hp95c.c` (`hp95c-phase2`, keys and displays, memory dumps) and `tests/hp95c_print.c`
(`hp95c-print`, the paper decoded glyph by glyph).

**Tested**

| OH PDF (p.) | Example | Where |
|---|---|---|
| 46-49 (42-45) | PRINT STACK: the stack 4 3 2 1, after R-down, after x⇄y, after CLEAR STACK | `hp95c-print` |
| 68 (64) | PRINT REG: R0-R9 and R.0-R.5 (distinct values; the arrow glyph; not the OH's own numbers) | `hp95c-print` |
| 68 | CLEAR REG leaves I and the stack | `hp95c-phase2` |
| 94 (90) | PRINT Σ of x 3 5 8, y 5 7 9 | `hp95c-print` |
| 100-102 (96-98) | linear regression, motor fuel demand | `hp95c-phase2` |
| 113-114, 129 | CLEAR A-D in PRGM and RUN | `hp95c-phase2` |
| 125-126 (121-122) | program D keyed at TRACE (verification tape), listed, run = 891.89 | `hp95c-print` |
| 137 (133) | GTO . A, BST at the top, PRINT x inserted, the listing | `hp95c-print` |
| 146-147 (142-143) | the square-root loop in D: listing and the first lines of the run | `hp95c-print` |
| 173-175 (169-171) | the dice program b and its six printed rolls (deterministic) | `hp95c-print` |
| 175 (171) | three pending subroutine returns | `hp95c-phase2` |
| 176 (172) | the print-nnn subroutine listing | `hp95c-print` |
| 183 (179) | STO i / RCL i: I 0-15 and SEE 7 above | `hp95c-phase2` |
| 194-195 (190-191) | miles and km programs: displays 29.45 and 13.53, tapes 1637. / 29.45 / 1181. / 13.53 | `hp95c-phase2`, `hp95c-print` |
| 196 (192) | the key of another program keyed into A shows `A-004   b`; JUMP B 5 and RTN | `hp95c-print`, `hp95c-phase2` |
| 203 (199) | Continuous Memory, power-on | `hp95c-phase2` |
| 70-71 (66-67), 92 (88) | storage overflow: `7.33E52 STO 1`, `1E50 STO x 1` is SEE 6, R1 = 9.999999999E99, X back after the key; Σ+ of 9E99 is SEE 6 too | `hp95c-print` |
| 116-117 (112-113) | the circle program in C: 7.07, 28.27, 63.62; the program stops at its last step (D6: PRGM shows C-005 39) | `hp95c-print` |
| 133-134 (129-130) | SST single-stepping 73 ENTER 99 (keycode shown while held, 9801, 73, 5329, 15130, 123); the pointer stays on A-005; GTO A, PRINT A lists 6 lines and returns to A-000 (D6) | `hp95c-print` |
| 172-173 (168-169) | the quadratic roots program (32 steps, subroutine LBL 8): roots 2, -3 and 0.33, -1 with the tape | `hp95c-print` |
| 211 (207) | SEE 1, 2, 3, 4, 5, 7 shown; errors printed in NORM and TRACE, not in MAN | `hp95c-phase2`, `hp95c-print` |

**In the Program Library.** Every program the handbook prints, as a listing or as keys, is in
`pacs/programs-95c/hp95c-owners-handbook` (24 programs, each with its example as a test).

**Not tested, and why**

- 20 problems of the handbook have a task, a flowchart or answers, but no steps. The README of that folder lists each with its
  page, what the book gives and why it is not a program; the notes in the Program Library give the book's answers. It also lists
  the diagrams, which show single instructions.
- The tape columns are the book's (measured by the second reading, D37); the NORM stack tape of PDF 50 is reproduced.
- The Applications book (section 10) is not covered by this pass (out of scope for T1).

**Second reading** (`oh-recheck.md`): the transcription matched except PDF 211's `L.R. or x-hat` (both rows are ŷ). Handbook misprints
it found, for whoever writes the next test from these pages: PDF 146 `g CLEAR D` shows `d-001 lbl d` (text: d-000); PDF 164 `g CLEAR b` shows `b-001 lbl b`
(b-000); PDF 172 step A-018 (÷) is printed with keycode 29 (÷ is 24); PDF 75 a stray `0` after `+` in the resistors example. (PDF 102's ŷ(2000),
printed 4031.86 where the exact line gives 4031.85, is not a misprint: an owner's calculator shows it, D41.) The tests that were not the book's: `OH 146 run` is computed (no tape in the book); `OH 94` keys the pairs in another order
(same sums); `hp95c.c` `OH 175` is the test's own program. `OH 48` follows the book (x<>y on 4 3 2 1 after four R-downs: T4 Z3 Y1 X2).

## 10a. Step codes

`ncd/95c/95c-steps.tsv` lists every program step: its byte, printed mnemonic, PRGM-mode keycodes,
keys and stack-lift class. It is the source of truth for the ROM's key decoder and keycode display,
and in phase 4 for the printed mnemonics.
- The handbook's 266 recordable steps match Appendix C exactly. A page-by-page check of PDF
  214–216 found no missing step, no extra step, and no mnemonic or stack-lift class that differs.
- Every mnemonic in the Applications book's 3,255 listed steps is in the table.

- **D23 (one byte per step).** A step is one byte, as on the 97, so program memory keeps the 97's
  layout and code: 200 steps in 29 of its registers.
  - The 169 functions the 97 also has keep the 97's byte.
  - The 95C-only steps take the other 87 bytes exactly. To make them fit, JUMP is stored relative
    to its own program ("k programs on", k = 1–3), so 30 codes cover the handbook's 40 JUMPs. A
    JUMP to its own program is recorded as GTO n (OH PDF 192 / p. 188), so it needs no code.
  - Steps never move between programs, so a relative JUMP keeps its target. It is shown and
    printed with the target's letter (`62 63 C5`, `JPC5`).
  - Teenix's notes suggest the real 95C used a ninth bit. The encoding is internal and never
    visible, so this is a reconstruction choice, which may be overruled.
- **D22 (I and RCL I).** RCL I stores the same step as the I key: shown as `52` and printed as `I`.
  The books show only the bare I in listings.

- **D27 (the shared step decoder: design and word count).** One decoder turns a step byte into
  an operand family and operand, and both outputs use it: the PRGM keycode display and the printed
  mnemonic. Estimates (words, ±15%, to be replaced by assembled counts):

  | Part | Words | Notes |
  | --- | ---: | --- |
  | Family and operand split | 120 | The byte runs of D23 (FIX 60-69, JUMP aa-ef, ...), shared by both outputs |
  | Keycode display: key lookup | 120 | Reverse search over the 42 key slots, the table the key decoder already has (no per-byte data) |
  | Keycode display: compose and format | 150 | Prefix keys, operand, JUMP's letter, two-digit keycodes |
  | Step number | 60 | Decimal from the PC; `A-nnn` for the printer, `nnn` on the display |
  | Printed mnemonics | 483 | 106 bases, 271 characters, 62 glyphs (`tools/gen_95c_mnem.py`): one word per character, ROM cannot be read as data |
  | Printer line and converter | 140 | Characters are the printer's own codes (the 97 sends 6-bit codes), so no font table; the 97's converter is 137 words, less if it takes plain codes |
  | **Decoder total** | **~1070** | |
  | CLEAR A-D | 70 | Moves the later programs down |
  | R.0-R.5 | 50 | STO/RCL . n and STO i, RCL i for I 10-15 |
  | PRINT Σ, %Σ, L.R., ŷ, H.MS− | 300 | On the math package |
  | Faster label search | 100 | Word-at-a-time scan |
  | **Everything phase 4 lists** | **~1590** | |

  Available: the 97 engine's 1,024 words (bank 1 @2000-@3777) plus about 127 scattered free
  words, **about 1,150**. The shortfall is therefore **about 440 words** (range 250-650). The
  decoder alone fits, with about 80 words to spare. Splitting the shared math include would free
  almost nothing (0-40 words: it holds the math the 95C uses, and the 95C already calls its three
  program-memory routines). Whether the rest fits is for the bank 2 decision.

- **D29 (the PRGM keycode display, phase 4).** Done, in bank 2 (D28): every one of the 256 steps is
  shown as the handbook does, `A-001   35   0`, `C-012 62 63 d5`, and a marker as `A-000   1b1  A`
  (the 7-segment display's `lbl`). The step number counts from the program's own step 000.
  - **Design.** Not the key-handler search D27 sketched: a table generated from the `display` column
    of `95c-steps.tsv` (`tools/gen_95c_dtab.py`, checked by `rom-95c-dtab-current`). The builder
    (`95c-dsp.asm`, bank 2 block @16) finds the program and its step number, reads the step's byte,
    and jumps through two table stages (high digit, then the byte) to the byte's handler, which
    loads the keycode fields (a run of ten operand bytes shares one handler, a JUMP adds its `k` to
    the program for its letter). Fields right-justified in C[8:0]; the Topcat's A[2] can only show a
    `-`, so none is used. A, b, C, d are character generator codes 10-13 (the 97's `r` and `o` are
    gone: the 95C shows no `Error`).
  - **Size (assembled).** Handlers and tails 747 words, tables 256, first stage 31, builder 169:
    **1,203 words** in bank 2 (D27 estimated about 510 for this part). A search through the key
    handlers, as D27 sketched, would have been about 500, but the table is generated, checkable
    byte by byte, and bank 2 has the room. `tests/hp95c_display.c` shows all 256 bytes in program A
    and the JUMP and letter bytes in b, C and d.
  - **Registers.** The 97 keeps X in B through its display, so the builder returns B as it found it
    (0x30 holds it meanwhile); M1 is the caller's.

- **D30 (CLEAR A-D, phase 4).** Done (`ncd/95c/95c-clr.asm`, bank 2 block @17, 128 words of code,
  entered through bank 1's gate @6030). In PRGM, g CLEAR A, b, C or d deletes that program's steps
  from its last back to its marker, each one the 97's delete (`del`, copied as a leaf because the
  shared include's goes on to the 97's display) plus the length and cache updates `pg_del` does, so
  the programs after it move down and the pointer is its marker, with the returns forgotten (as at
  a GTO from the keyboard). About 0.1 s per step, which the OH allows (the display "blinks zeros
  during a long clear"; here it just waits). An empty program is a no-op that shows the marker. In
  RUN it only cancels the g, as before. Tested in `tests/hp95c.c`.

- **D31 (phase 4 printer side: what is known, before it is built).** Findings from reading the 97's
  print path (`ncd/95c/95c.asm`, page 0 `L1554`, `L1724`-`L1747`, `S1613`, `S1631`-`S1633`, `S1442`)
  and the printer chip (`src/pick.c`):
  - **The chip.** `pick print 0-3` sends the nibbles of C (to the first `f`) as characters `n*16+nibble`
    for n = 0-3; `pick print 6` sends 6-bit groups (a character is `(bits&3)<<4 | bits>>2&15`), the
    first sent being the rightmost on paper, ended by `3f`. The line prints on its own when the chip's
    home timer runs out; between words the ROM waits for `pick print cr?` (`S1442`), before a new
    line for `pick print home?` (`S1613`, `S1633`). A line is left-justified by sending blanks first
    (`S1631`: seven).
  - **The 95C line** (`A-001 X²`, the listing `A-000 LBLA`): seven blanks, a six-character mnemonic
    field (last character first, padded; ended by `3f`) by `print 6`, then by `print 3` the
    blank, the step number's three digits (units first), `-` (`3b`), then the program's letter by
    `print 0` (`0a`-`0d`). The step number is the display builder's (`dsp_main`, D29).
  - **A bank 1 routine cannot call page 0** and come back (the CPU leaves bank 1 below @2000), so the
    waits for the printer are inlined (`pick print cr?` / `home?` loops) in the new code.
  - **Glyphs.** The printer's 64 codes lack `J` (JUMP is `JP`), `↑` `↓` (R↑, R↓, ENTER↑), `π`, `ŷ`
    and `Δ`; its character generator (`ncd/95c/95c.ncd.tmpl`, the `pick` chip) has 35 glyphs
    drawn, so these need new bitmaps (code 22, `?`, is free for `J`), drawn from the handbook's tapes
    (D15). `tools/gen_95c_mnem.py` already splits every printed mnemonic into base and operand.
  - **What is built.** Nothing yet. The plan: a generated byte table of 6-character fields like the
    display's (`tools/gen_95c_dtab.py`, same two-stage dispatch), in the space the 97 mnemonic
    engine frees (bank 1 page 1: its entries are the bank 0 toggles @3764-@3776, whose bank 1 twins
    must stay as stubs), the line builder in bank 1, and the page 0 call sites (`L1554`, `L1724`) and
    `kd_prt` rewired. The 97's own `prt_prgm` loop cannot be used: the 95C's `incpc` wraps within a
    program instead of ending at the end of memory.
  - **R.0-R.5.** The 95C's Σ registers are the 97's S4-S9 (0x34-0x39: `register -> c 9` is n in
    `op_mean`), STO/RCL .n (9a-9e, 7a-7e, fe, ff) need `S6350` (bank 0 page 3) to map the nibble to
    them, and STO i / RCL i need I 10-15 to reach them; bank 0 has 46 free words in three runs (@7000+13, @7025+5,
    @7344+5) and a bank 0 routine cannot use bank 2 without a bank 0 return pad.

- **D32 (the 97 mnemonic engine is out, interim).** Phase 4's engine removal is done ahead of the
  printer step: bank 1 page 1 (@2000-@3777) no longer holds the 97's mnemonic tables and converter.
  **@2000-@3757 are free** (1,008 words, blocks @04-@06 and the start of @07), for the label search,
  the new math ops and the printer. @3760-@3762 are `eng_empty`, the three twins @3765, @3767, @3776
  of bank 0's toggles @3764, @3766, @3775 now return an empty mnemonic (C all f), so until the printer
  step the 97 print code prints **no mnemonic**: TRACE and listing lines carry their numbers only. The
  other twins @3770-@3775 (key decode, WDATA, card) are as before.

- **D40 (the label search, a register at a time; phase 4).** Done (`ncd/95c/95c-search.asm`, bank 1
  @2000-@2234, 157 words; entered from `op_gto`/`op_gsb` and the JUMP path through the bank toggle
  `g_scn` at bank 0 @6030, whose twin is bank 1 @6031). Behaviour is D4, D5, D10 and D25, unchanged:
  GTO n and GSB n look from the step after the current one to the program's last step, then from
  step 001 round to the current step; JUMP X n looks in X from step 001; none found is SEE 4 with
  the pointer where the search began (X-000 for JUMP).
  - **Method.** The program is read a register (seven steps) at a time. The register is loaded once
    and its bytes pass the low end of A two digits at a time; a byte below the label's value costs
    six words executed, and only a byte of that value or more is compared exactly. The first register
    of a phase is entered at the byte after the start (the bytes before it are shifted out); a match
    in the register holding the program's last step counts only at or above that step's byte. The
    scan is two phases (start+1 to the last step; then step 001 to the last step, where only a
    match up to the start can be first). Step 000 of A (PC 0) is taken as register 0x30, the
    word before step 1. Source of the order and ends: the PCs in register 0x3a (D23 implementation
    notes); nothing else of the program memory layout changed.
  - **Speed.** Counted from `lb_s` to the label's `L0063` (or `see4`), by an instruction hook in
    `tests/hp95c.c`: a 200-step program, the label the last step: 18,472 -> 1,729 instructions; the label
    at the middle step: 9,459 -> 1,002; no label: 18,657 -> 2,623. About 0.8 s at the model's 3,300
    instructions a second for the longest search (a missing label), where phase 3 took 5.7 s. (Phase 3's
    note said 7.6 s for 200 steps at about 125 instructions a step; the figures here are measured.)
  - **Space.** Bank 1 @2000-@2234 (157 words) is taken from the math range. Bank 0 gains 26 words:
    the old search was 48 words and the call is 24; `L6030`, the 97's compare dispatch, moved from
    @6030 to follow `L6240` so that @6030 could be the toggle (its twin needs a free bank 1 word at
    @6031, which is under the bank 2 overlay's shadow only while that is on). Bank 0 free: @6237-@6265
    (23 words) and @6031-@6033 (3 words, behind the toggle). Called with `jsb`, the search is a leaf and
    returns through `b_ret`, so it works one level down.
  - **Tests.** `tests/hp95c.c`: a 200-step program with the label last, before the GTO (wrap),
    absent, repeated, and 48 random programs (GTO n, GSB n and JUMP X n across the four programs,
    random lengths, 3% to 50% of the steps labels, other `f` bytes) against a model of D4 and D25, each
    search under 4,500 instructions. The old search passes the results and fails the instruction
    limits.

- **D33 (R.0-R.5, phase 4, partly).** R.k is the register 0x33 + k: R.0 = n (0x33), R.1 = Σx
  (0x34), R.2 = Σx² (0x35), R.3 = Σy (0x36), R.4 = Σy² (0x37), R.5 = Σxy (0x38), which is where the
  97's Σ+ keeps them once n moves (the shared `op_rcl_sigma` fixes Σx at 0x34 and Σy at 0x36, so the
  order is the 97's, with n moved from 0x39 to 0x33). To make room **the length of program C moved
  from 0x33 to 0x39** (the 97's S9, free now).
  - **Done:** STO . n and RCL . n (bytes 9a-9e, 7a-7e through `dot_map` in `S6350`, bank 0 block @14;
    fe and ff through `dff_r5` in block @01, which replaced the 97's dead display digit builder);
    CLEAR REG clears R0-R9 and R.0-R.5 and leaves I (the 97 cleared I and A-E: `clr_reg`, `clr_rd`).
    `tests/hp95c.c`: Σ+ then RCL . 0-5 shows n, Σx, Σx², Σy, Σy², Σxy; STO . n; CLEAR REG.
  - **STO i / RCL i with I 10-15 (done, phase 4).** I 0-9 are R0-R9, 10-15 are R.0-R.5 (0x33-0x38), anything else
    (16 and up, 100 and up) is SEE 7. The 97's indirect code counted I into an address (decimal, carrying into 0x30-0x39
    for I >= 10: the secondary registers, here the programs' lengths and the signature). `s7chk` now lets an exponent of 1
    through (`s7hi`); `L2331` (the 97's second and third counting stages, dropped) starts the second count at 0x34, so a
    carry out of C[0] is I >= 16 (SEE 7) and `c - 1` gives 0x33 + I - 10. `see7` moved to `see7b` (bank 0 @7002). Tested in
    `hp95c-phase2`: STO i / RCL i at I = 10, 11, 12, 15, the R.n cells in memory, SEE 7 at 16, 20, 100.
  - **Found on the way (the second reading's `ŷ`):** with n = 0 but Σx = 5 (STO 5 in R.1), `5 g ŷ` does not return (display
    blank for 12M cycles); with all Σ registers zero it is SEE 5 as tested. Reported, not changed here.

- **D34 (the printer, phase 4: infrastructure so far).** The plan covers
  the chip protocol, glyph codes, line format, table size (~1,100
  words) and order of work. Built: (1) the 95C's `pick` chip draws the glyphs the 97 lacks in codes it does
  not use: 0x16 J (JP), 0x1a π, 0x1b ŷ, 0x1c Δ (`↑` and `↓` are the 97's own 0x2d and 0x2e); (2) bank 2
  has a chip on page 2 (@4000-@5777), reserved for the printer's tables and line builder, empty so far;
  it hides bank 1 page 2 while the overlay is on, so CLEAR A-D (bank 2) now uses copies of the partitions'
  leaf helpers (`ncd/95c/95c-clrlib.asm`, bank 2 block @15 from @6412). Test: the four glyphs are drawn,
  distinct and not blank.

- **D35 (the printer's ROM budget: it does not fit yet).** `tools/gen_95c_ptab.py` (measuring only for
  now) sizes the printed mnemonics as the plan has them: 166 handlers, **1,195 words**, plus the 256-entry
  byte table, the first stage and the line builder (~150): **about 1,630 words**. Free ROM is bank 2 page 2
  (1,024), @6412+ of block @15 after CLEAR's copies (56), block @16 (55) and block @17's tail (143), about
  1,280, and bank 1 page 1 @2000-@3757 (1,008, reachable only with the overlay off). The floor for the
  data alone is about 650 words (271 glyphs at 6 bits, 2 words per mnemonic). Options: a second overlay
  (bank 3: another 3,072 words, one more core opcode pair like D28), or a smaller display table
  (D29's 1,203 words against about 500 for the key-handler search D27 sketched) to make room, or fewer
  printed forms. Decision needed before the printer is built.

- **D36 (a fourth ROM bank: a second overlay).** Bank 3, held to D28's standard. Why: the printer's
  mnemonics need about 1,630 words (D35) and about 1,280 are free in bank 2; bank 3 adds 3,072.
  - **Opcodes.** `00200` *bank 3 on* and `00600` *bank 3 off* (`bank3 on`, `bank3 off` in uasm). Both are
    `bad_op` in the Woodstock decoder (`xx00`, unassigned; every `xx00` except `00000`). Scanned
    again over all 21 Woodstock/Topcat/Spice models the repository builds (10, 19C, 21, 22, 25, 25c, 27, 29C, 31e,
    32e, 33c, 33e, 34c, 37e, 38c, 38e, 67, 91, 92, 95C, 97), by a linear sweep that skips the second word of
    two-word instructions: **executed as an opcode, `00200`: 0, `00600`: 0, `01600`: 0**. (The raw word counts,
    operands and data included, are `00200` 16 words in 9 ROMs, `00600` 8 in 4; the other `xx00` opcodes all occur as
    executed opcodes in the 67 or 97, so they were not candidates; the same scan finds D28's `01510` and `01560`
    executed only in the 95C's own code.) The scan is `tools/scan_woodstock_opcodes.py 0200 0600`.
  - **Gate.** The same `arch_variant="64"` as D28 (`AV_BANK2`): the opcodes exist only there; without it they are the
    illegal opcodes they were (tested: `illegal opcode 0200`), `get_max_rom_bank` is 2, and the NCD rules are
    as before (banks 0 and 1). With it a calcdef may declare `banks` 2 and 3, on page 1 or above, never bank 4.
  - **Interaction.** Only one overlay is on at a time: *bank 2 on* turns bank 3 off, *bank 3 on* turns bank 2 off,
    and *off* turns only its own off. While bank 3 is on, a page that has a bank 3 reads it; any other page (including
    pages that have a bank 2) reads as with the overlays off, by the bank bit. A bank 3 routine can therefore call
    code on a page bank 3 does not cover (the 97's math package, with the bank bit 0, if bank 3 has no page 1 chip)
    and return into bank 3 (tested). The bank bit is never touched; reset clears both.
  - **Simulator.** The `bank3` register (listed for the variant only, after `bank2`; saved and loaded with the
    state), the two opcodes, the disassembler (`bank 3 on`/`off`), the debugger's register and disassembly views and
    breakpoint banks, uasm `.bank 3` and `[3]` object lines, build_ncd, the calcdef checks.
    Tested in `tests/woodstock_bank3.c` on a bare ACT; the 67/97 and every other Woodstock model are unchanged.

- **D37 (printed mnemonics and PRINT A-D; phase 4 step, the printer's first part).** Done: `PRINT A`, `b`, `C`, `d`
  (`f` + the label key) list the program one line per step, `A-000 LBLA`, `A-001 X2`, ... , as the handbook shows
  (OH PDF 137), from the current step if it is the current program, else from its step 000, to its last step; a key
  aborts.
  - **Where.** ROM bank 3 (D36), pages 1 and 3: the generated `ncd/95c/95c-ptab.asm` (`tools/gen_95c_ptab.py`, checked by
    `rom-95c-ptab-current`; the glyphs and the 166 handlers it measured in D35, 1,234 handler words plus the tables) and the
    line builder `95c-prt.asm` / `95c-prt2.asm` (the step number). Bank 1's page 2 (the partitions' helpers) stays
    reachable because bank 3 has no page 2 chip. The generated table is the display table's shape: the byte's high digit
    goes through a first stage (@7000) to the block of its table slice, which jumps to the byte's handler; a run of ten
    bytes (STO 0-9 ...) shares one handler and the operand digit is sent apart.
  - **Gate.** `g_prt` (bank 0 @7350 `bank toggle`, bank 1 @7351 `bank3 on`, bank 3 @7352 `go to prt_main`); the exit is
    `b3_exit` (bank 3 @6034 `bank3 off`) in front of bank 1's `return` at @6035. `prt_list` (bank 0 @1770) is the
    caller's stub; `kd_prt` jumps to it.
  - **The line.** The printer chip (`src/pick.c`) fills a 20-column buffer from the right, the first character sent being
    the rightmost; so the builder sends eight blanks (left-justification), the operand (a digit, or the program's
    letter for the marker), the mnemonic's six columns (`pick print 6`, right-aligned, a preset word the handler
    patches), a blank, the step number (units first), `-`, and the program's letter last. The waits are inline
    (`pick print cr?` before words, `home?` before a line: the first character), because a bank 3 routine that calls
    page 0 would put the bank bit back to 0. A handler marks "an operand follows" in C[13] (0), not in a status bit:
    s5 is the paper-advance flag the hardware drives, and the other status bits are the calculator's state.
  - **Tested.** `hp95c-print` (`tests/hp95c_print.c`) writes all 256 byte values into program A, lists it from step 000
    and decodes the paper glyph by glyph, comparing each line with the step table's print column
    (`ncd/95c/95c-steps.tsv`): 256 of 256, plus the marker. Not yet: TRACE/NORM lines, PRINT STACK / REG / Sigma,
    the keyboard symbols, the other programs' listings (b, C, d).
  - **TRACE and NORM (the same entry, modes by P).** `g_prt` takes P as the mode: 0 the listing, 3 the line of the step
    at the PC, 4 the symbol of the step byte in A[1:0]. TRACE running: the 97's step-execution path
    (`@0352`) prints `A-001 X2` (the listing's own line, one only: C[13] = 1 in the PC register 0x30 ends the loop
    after it), then executes the step, and the 97's TRACE code prints the result (`***`). NORM and TRACE keyboard
    (`L1554`): the symbol only, right-justified in six columns (an operand digit to its right), alone on the line or
    with the number it ends to its left (the 97's code): `1.00  ENT↑`, `2.00     +`, `2.00   R/S`. B (the 97's X) is kept
    in 0x3b and M1 (the step the 97 executes next) is not touched. D13 holds: NORM prints nothing for a running
    program's steps; MAN prints nothing.
  - **Format.** The column layouts of these lines were first the 97's and inferred; they are now the book's (see "Tape columns follow the book" below).
  - **PRGM-mode TRACE verification (OH PDF 125 / p. 121, "Program Load Verification").** The OH says that in PRGM
    mode with the switch at TRACE the printer records the keystrokes as a program is loaded, and shows the tape
    (`D-001 S 1`, `D-002 X⇄Y`, `D-003 ×`, `D-004 LSTX`, `D-005 R 1`, ...). Done: `pg_ins` (bank 1, `pgi_mk` @3000) marks a
    successful insert (0x30 C[13] = 2); the 97 insert ends with `go to L0125`, which in the 95C is a hook
    (`L0125` at @0357; the real code is `L0125r`): TRACE? then `g_prt` with P = 5 (bank 3, `pt_ins`), which clears the
    mark and prints the stored step at the PC as TRACE prints an executed step. NORM and MAN print nothing while
    keying (D13). Test: `hp95c-print` keys 1 ENTER 2 + STO 1 and decodes five lines. The hook is only reached from the
    97 math package's insert and from its DELETE in RUN mode (a stray mark needs an untraced insert, then TRACE, then
    DELETE in RUN: one spurious line).
  - **PRINT STACK, PRINT REG, PRINT SIGMA (OH PDF 46-47 / p. 42-43, PDF 68 / p. 64, PDF 94 / p. 90).** Header line
    (`PR S`, `PR R`, `PR Σ`, right-justified), then one line per register: the number (the 97's number printer), then a
    label field starting two columns after the number: `T Z Y X`; `← 0`..`← 9`, `←.0`..`←.5`; `N`, `ΣX`, `ΣX²`, `ΣY`, `ΣY²`, `ΣXY`. I
    is not printed. The 97's print loops (`prstk`, `prt_reg`) are kept; the 97's mnemonic converter they call per line
    (bank 0 @3775) is now a gate to bank 2, whose new page 2 (`95c-lab.asm`, GENERATED by `tools/gen_95c_lab.py`, checked
    by `rom-95c-lab-current`) waits, prints the header before the first line, and prints the label. PRINT REG's second
    batch is now R.0-R.5 at 0x33-0x38 (`prm_sw`; the 97 loop went on to 0x0a-0x0f). `prt_sig` (0x44) is the same loop
    over 0x33-0x38 with the Σ labels. The `←` is a new printer glyph in code 0x1d (the 97's lowercase `d`, unused here),
    drawn after the OH tape. (The label columns are measured from the book: see "Tape columns follow the book".)
    Tested by `hp95c-print`: all three tapes decoded, registers set to distinct values (R.0-R.5 are where they should be).
  - **Error lines and GTO . (phase 5).** An error is printed in NORM and TRACE (OH PDF 211 / p. 207) as `SEE5` etc., right-justified
    (the 97 printed `ERROR`): `S1266` goes through the dead 97 converter gate `S3764` (bank 1 @3765 `bank2 on`, bank 2 @3766)
    to `lab_er` in `95c-lab.asm`, which reads n from 0x3b. `GTO . A`-`d` (OH PDF 137 / p. 133) positions the pointer
    at the program's top in PRGM mode without storing a step (state 22 of the decoder: `kd_gto15`, bank 1 @6430, clears s11 so
    the step is executed, not inserted; the idle loop shows the step again).
  - **Handbook tapes in `hp95c-print` (phase 5, printer-dependent):** OH PDF 125-126 (load verification at TRACE, listing,
    run 891.89), 137 (PRINT x inserted at the top; listing), 146-147 (the square-root loop: listing and the first lines of
    the run), 176 (the print-nnn listing), 194-195 (miles and km: `1637.  ***`, `29.45  ***`, `1181.  ***`, `13.53  ***`),
    46-49 (PRINT STACK after R-down, x<>y, CLEAR STACK), 94 (PRINT Σ of x 3 5 8, y 5 7 9), 211 (error lines). Not done: the
    game of PDF 175 (its program is not in the transcription).
  - **Tape columns follow the book (second reading, `oh-recheck.md`; phase 5).** The handbook is the spec, so the lines are laid out as the
    tapes measure (e is the number's last cell): a listing or TRACE step line is `A-001 ` then the name from the next column, left-justified
    (`A-000 LBLA`, `A-001 X²`), a one-character name indented two blanks (`A-004   +`); NORM and TRACE keyboard lines are the number, a blank and the symbol
    (`12.00 ENT↑` at e+2, `3.00   +` at e+4, `***` at e+3..e+5); PRINT STACK labels start at e+2, a one-character label in the second of its
    columns (`4.00  T`), PRINT Σ the same (`3.00  N`, `16.00 ΣX`), PRINT REG `0.00 ← 0`. In NORM and TRACE the function symbol of PRINT STACK/REG/Σ is the header
    (`1.00 PR S`, PDF 50), so the label code does not print it again (it reads the print mode switch with a copy of `sw_man`: only MAN prints the header), and no blank line is fed before a header. Mechanism: a handler
    now loads only the groups of its text, left-justified, the operand digit of a run of ten as its rightmost group (`pm_pa` adds 4d to it); the builder
    counts the characters of the word (`sc_len`, a 224-entry table on the position of the highest zero bit) and sends 14 - L blanks before it (6 - L in NORM), so
    lines are left-justified on the paper, as the book's are. Bank 3 has a page 2 chip for this (`95c-prt5.asm`, `95c-psc.asm`, `95c-b3lib.asm`): it hides bank 1's
    page 2, so `pg_cache` and `pc_next` have copies there (`tools/gen_95c_b3lib.py`). The layouts of the NORM line and the label field are no longer inferences:
    they are measured.
  - **Test timing.** A line is printed at 100 cycles a character, so `hp95c-phase2` waits longer after R/S in NORM.

- **D41 (L.R. and y-hat; phase 4).** Done (`ncd/95c/95c-stat.asm`, bank 1 block @05).
  - **Stated in the books** (OH PDF 100-102 / p. 96-98): with at least two points in R.0-R.5, L.R.
    (`f .`) puts the y-intercept A in X and the slope B in Y; T and Z are unchanged and x and y are
    gone (the stack drawing, PDF 101); y-hat (`g .`) puts A + B x in X for the x keyed in. The
    formulas are A = (Σy Σx² − Σx Σxy) / (n Σx² − (Σx)²) and B = (n Σxy − Σx Σy) / (n Σx² −
    (Σx)²). n Σx² − (Σx)² = 0 (so also n = 0) is SEE 5 (PDF 188). The example: nine (y, x) pairs gave A
    = −118290.63, B = 61.16, y-hat 2808.63 (1980) and 4031.86 (2000).
  - **Register order** (D33: R.k = 0x33 + k): n = 0x33, Σx = 0x34, Σx² = 0x35, Σy = 0x36, Σy² = 0x37,
    Σxy = 0x38. The 97's `op_sigma_plus` keeps n at 0x39; it is moved to 0x33 here (program C's
    length is 0x39 now), and the ROM's Σ+ and these operations follow.
  - **The order of operations is the HP-91's** (its ROM, `ncd/91/91.asm` L4246-L4071, traced at its
    multiply, divide and add). Each step rounds to ten digits:
    D′ = Σx·Σx/n − Σx², B′ = Σx·Σy/n − Σxy, N = (Σxy·Σx/Σy − Σx²)·Σy/n (when Σy = 0 the 91 skips the
    division, the subtraction and the multiplication: N = Σxy·Σx/n). L.R. gives B = B′/D′ and A = N/D′;
    ŷ is (N + B′·x)/D′, one division, not A + B·x. Page 98 then prints 4031.86, and FIX 4 shows 4031.8562,
    as an owner's HP-95C does; the exact line gives 4031.8512. That calculator also confirmed the 91's
    FIX 9 digits (ŷ(2000) = 4031.856163, A = −118290.6322, B = 61.16124419) and its Σy = 0 branch
    (3.00 and −2.00 for (1, 1), (2, −1), not SEE 5). No simple order matches those digits
    (B by either textbook form, A by the book's second form, (Σy − BΣx)/n or ȳ − B·x̄, and ŷ as A + B·x or
    ȳ + B(x − x̄), each with rounding to 10-13 digits); the 91's does, and on random data the 95C and the 91's
    ROM agree in every digit of A, B and ŷ. The HP-97 has no L.R. The first version used the book's B and
    A = (Σy − BΣx)/n, which gave 4031.85 (4031.8512).
    (b) LAST x: both y-hat and L.R. save the input x. Appendix C marks L.R. “Yes” under “Saves x
    in LAST X” (OH PDF 214 / p. 210), resolving the earlier inference from the regression chapter.
    Curve Fitting uses L.R. followed by LAST X for inverse estimates (Apps PDF 85 / p. 83,
    C-025–026). With the save, the printed `10000 GSB 4` example gives 8.98
    (Apps PDF 87 / p. 85). (c) Lift: both are class E (`95c-steps.tsv`), as op_done leaves it.
  - **Errors.** SEE 5 with the stack as it was, from the 97's `err0`, when n = 0 (whatever the other sums
    are: D′ divides by n, and the copied divide does not check its divisor) or D′ = 0 (the book's
    n Σx² − (Σx)² = 0). A first
    version tested only D, so n = 0 with Σx ≠ 0 divided by 0 and never returned; tested.

- **D42 (%Σ and H.MS−; phase 4).** Done.
  - **%Σ** (`f %`; OH PDF 94 / p. 90): X := 100 x / Σx (R.1 = 0x34), the rest of the stack unchanged,
    x to LAST x (stated). Σx = 0 is SEE 5 (PDF 188). Example: 5.4 g of 1,044.9 g is 0.52. It is x · 100 then ÷ Σx,
    two operations, so it matches the keys x ENTER 100 × Σx ÷ digit for digit.
  - **H.MS−** (`f −`; PDF 82 / p. 78): Y − X in H.MS, as H.MS+ does Y + X: the 97's own HMS− entry
    (6797math.asm, unused in the 97: the two words after `hms_plus` save LAST x, negate X and go on as
    HMS+), reached from bank 0 `op_hms_minus` @7311 (`delayed rom @06; go to hms_minus`, 2 words: the two dead
    words after `L7310`), with `hms_minus` pinned at @3350. Example: 312.3217 − 142.78 (→ 142.4648) =
    169.4529.

- **D43 (CLEAR Σ; phase 4).** Done. `g CLEAR Σ` (byte 0x5f, the 97's DSZ (i)) zeroes 0x33-0x38 (R.0-R.5:
  n, Σx, Σx², Σy, Σy², Σxy; PDF 69 / p. 65) and nothing else: not the stack, not LAST x (the handbook
  is silent, so this stands), not R0-R9, not program C's length (0x39; tested)
  (class N: lift unchanged, as CLEAR STACK). `g CLEAR REG` is the 97's, not this.
  Open: the books do not say whether CLEAR Σ clears LAST x; this one does not.

- **D44 (the math in bank 1: copies of the shared package's mul, div and add; entry).**
  - **Why.** The new operations need multiply, divide and add. The shared package
    (`ncd/67-97/6797math.asm`) is bank 0 page 1, and bank 1 code cannot call it: the same addresses in
    bank 1 are bank 1's own words, and a bank toggle gate for each call needs bank 0 words at fixed addresses,
    which are scarce. So bank 1 block @05 holds COPIES of `mul`, `div` (S3120/S3122), `add` and the
    normalize they end with (S3035, S3235) as `m_mul`, `m_div`, `m_add_n` and `m_norm`, about 130 words, word for
    word but for the normalize's patch (L4015) being inline and a `nop` kept between that
    patch's arithmetic and its `go to` (the original had its `delayed rom` there).
  - **The shared file stays the source.** It is untouched (the 67/97 are byte-identical). A change
    to the original's arithmetic must be made in the copies too; `tests/hp95c.c` compares them with the
    originals so that they cannot drift: L.R. and y-hat against the keyed-in D, NB, B, A and A + B x
    (same operations, same operand roles), %Σ against x ENTER 100 × Σx ÷, over 24 random operand sets each
    (1-6 digits, either sign, any size), every digit of X and Y equal.
  - **Entry.** The 97's execute table (@7060) goes through `s_math` (bank 0 @7000, 2 words) to the bank toggle
    `g_math` (@1777) whose twin, bank 1 @2000, is a `go to` the dispatcher (95c-stat.asm). CLEAR Σ
    comes from `cl_sig`. A holds the opcode (shifted left one digit) on every path, so the dispatcher
    uses it. The op ends with `go to` into page 0 (`op_done`, `L0076`), which puts the bank bit back. It
    is entered by `go to`, so it has both return levels, which the copies need (two deep).
  - **Space.** Bank 1 @2000-@2777 holds the label search (D40) and this: 410 of its 512 words, 102 free
    (@2270-@2377 and @2742-@2777); bank 0 used @1777, @7000-@7001 and
    @7311-@7312 (@7311-@7312 were dead filler) and `cl_sig`'s two words.
  - **s5.** The ACT sets status bit 5 (it read as set in L.R. when the code used it as a flag), so the flag
    that marks y-hat is s10.

- **D24 (phase sequencing: the PRGM display).** Until phase 4, the PRGM-mode display shows the
  97's keycodes. The reconstructed ROM is nearly full. The 95C keycode display (about 580 words)
  does not fit beside partitions, execution and Continuous Memory while the 97's printer-mnemonic
  engine (bank 1 @2000-@3777, about 1K words) is still there.
  - Phase 4 frees that engine and builds one shared step decoder for the keycode display and the
    95C printer mnemonics.
  - Phase 3 also leaves to phase 4, for the same space:
    - CLEAR A–D. It must take one program's steps out and move the programs after it down
      (about 70 words); until then it cancels in PRGM as in RUN.
    - The 95C program listing for PRINT A–D. Until then it is the 97's listing.
    - R.0–R.5: STO . n and RCL . n still use the 97's A–E. STO i and RCL i accept I 0–9 only;
      I ≥ 10 is SEE 7, so they cannot reach 0x30–0x39. CLEAR Σ is done (D43).
    - PRINT Σ does nothing yet; %Σ, L.R., ŷ and H.MS− are done (D41, D42). Their bytes ran 97 functions, ŷ's being P⇄S,
      which would have overwritten 0x30–0x39 (those bytes no longer run it).
    - The faster label search (done: D40).
  - 2026-11-17. Splitting the shared math include to recover the 97 program-memory routines
    inside it would need a decision first, because the 67/97 must stay byte-identical.

### 10c. The printer against every sample printout of the Owner's Handbook (hp95c-print-s)

The printer was not compared with the blue fields of the OH. Method: all blue fields found by colour on the
232 page images (300 dpi, the PDF with the sha256 above); every tape was read by eye and its columns measured in pixels
(glyph pitch about 22.4 px at 300 dpi). `tests/hp95c_oh.c` + `tests/hp95c_oh_cases.txt` (`hp95c-oh`) key each example on a
fresh calculator and decode the paper glyph by glyph, **comparing the whole row with its leading blanks** (the older
`hp95c-print` trimmed them, which is how the column errors went unseen). Each case names its OH page.

- **D45 (the columns of the tapes).** Every number (or the step `A-001`) ends at one cell, e; a name starts at e+2; `***` at e+3..e+5.
  Measured everywhere in the book, including a TRACE run where `A-001 X²` sits between number lines (PDF 141). The ROM
  had the keyboard symbol lines two cells to the left of its result lines (the "→H line", PDF 81), and left-justified the
  listing and TRACE step lines. Now flush right in the 20 columns: e = cell 14, name field cells 16-19 (`pl_pad6`/`pl_pad14`
  send 4 - L blanks, none for the six-glyph `JP+n/k`). One-glyph names: `+ - × ÷ .` in cell 18, a digit step in cell 19
  (PDF 142: measured), every other one (`π x̄ s ŷ % I A`) in cell 17 (`gen_95c_ptab.py`). Labels of PRINT STACK/REG/Σ
  (`gen_95c_lab.py`, field 5): number ends at e, label at e+2 (one-glyph at e+3). **The absolute column is a choice** (the book's
  crops do not show the paper's edge); the relative layout is the book's. D37's "left-justified" is superseded.
- **D46 (PRINT x).** A keyed PRINT x prints no symbol (`PRTX` is only a program step's mnemonic): in NORM `0.82  ***`
  follows `43.66 TAN` (PDF 80; 134, 140). `pt_norm` leaves s3 = 1 for byte 0x35 and the call site (`L1554`) skips the symbol.
- **D47 (no blank line after PRINT STACK/REG/Σ).** The 97 fed a blank line; the book's tapes have none (PDF 52: `X⇄Y` follows `1.00  X`).
- **FIX takes effect on the paper after "FIX4" is printed** (the PDF 80 example): `21.57 FIX4`, `→HMS`, `21.3412 ***` passes
  (`hp95c-oh`: "OH p76 FIX 4"). It already did; what was wrong was the `PRTX` line and the columns.
- **D48 (no header line from PRINT STACK/REG/Σ itself).** The book's PRINT REG tape of a program run (PDF 186 / p. 182, the I-register
  program ending in `f PRINT REG`, no key symbol before it, so MAN) has no `PR R` line. The header is the key's symbol: printed in NORM
  and TRACE by the keyboard, and as `A-011 PR R` by a TRACE run, never by the function. The ROM printed it in MAN: removed
  (`gen_95c_lab.py`, `HEADER_IN_MAN`). **Not shown by the book:** a keyboard PRINT REG in MAN (same code, so no header).
- **D49 (keyed numbers with an exponent are padded like the others).** `15.6 EEX 12 ENTER` prints `15.60+12`, `1 EEX 6` prints `1.00+06`
  (PDF 45, 46, 71, 77). In the 97's printer (`S1444`, bank 0 @1473) the padding step was skipped when A[1:0] was 0, which only a number
  with an exponent has; it now always applies (`go to L1534`).
- **D50 (JUMP prints the target program's letter).** The printed-symbol table (PDF 214-216) lists `JPA0 ... JPD9` and no relative form.
  The reconstruction records JUMP relative (D23; `JP+k/n`), so the printer decodes the byte (j = 6 (h - a) + (l - a), k = 1 + j div 10,
  n = j mod 10) and prints `JP` + the letter of (listed program + k) mod 4 + n (`pl_jpq`, bank 3 page 2; hooked into the listing/TRACE
  line and the NORM symbol). `95c-steps.tsv` keeps `JP+k/n` (the decoder and display use it); the test converts it for program A.
  Everything else in the table matches `95c-steps.tsv`; the one difference left is D51.
- **D51 (printed GSB A–D mnemonic, open).** Page 192 explicitly says that keying GSB followed by B displays
  the step number and `b`. The reconstruction records the same step for GSB B and B. Both display `b` and
  print `B`. Appendix C, pp. 210–211, lists both letter-key mnemonics and GSBA–GSBD. A listing of two
  physically keyed steps on an original machine would distinguish the paper behavior.
- Compared in the table by eye: ABS, A-D, CHS, CL R/Σ/S/X, COS, COS⁻¹, DEG, ÷, DSZ, EEX, ENG n, ENT↑, eˣ, FRAC, FIX n, GRD, GSB n, GTO n/A-D,
  →HMS, →H, HMS-, HMS+, I, INT, ISZ, LSTX, LBL n, LN, LOG, LR, −, N!, →P, %, Δ%, %Σ, π, +, PSE, PR R/Σ/S, SPC, PRTX, →R, R↓, R↑, RAD,
  R n, R.n, R i, R Σ, R/S, RTN, s, SCI n, Σ+, Σ−, SIN, SIN⁻¹, √X, S÷ − + × n, S n, S.n, S I, S i, TAN, TAN⁻¹, ×, x=0 ≠ < >, x=y ≠ ≤ >,
  x̄, X², 1/X, X⇄Y, ŷ, Yˣ, 10ˣ.

Tested (all `hp95c-oh`, printed pages): 23-30, 38-42, 45-53 (PRINT STACK ...), 55-59, 62-67, 69-73, 75-79, 82-87, 89-92, 94-96, 98-101,
106, 120-122, 126, 130-139 (listings; TRACE run; program runs), 143, 147, 149 (the series for e), 155 (a table of logarithms; the program is mine,
the OH gives only the tape), 166-172 (the quadratic program, its roots, print-nnn), 170 (the dice), 178 (Manhattan), 182 (PRINT REG 0-15 of a
program), 190-191 (miles/km), JUMP (PDF 214). `hp95c-print` still checks the 256 listings with trimmed rows and the other earlier tapes.
Not compared: the flowcharts, and pages whose tape box I could not match to a keystroke sequence in the text (p. 95's first `S` row is the
end of p. 94's tape; I keyed it from the formula).
My misreads corrected against the display columns while testing: `19`/`18` (PDF 70), `80.20`/`60.20` (PDF 60): 8, 9 and 6 are close in that font.

## 11. Hardware

- **D21 (the reconstruction's hardware).** The HP-97's chips, with three differences:
  - **No CRC (card reader) chip**, as the 95C has no card reader. The 97 also used that chip's flags:
    - The PRGM–RUN and MAN–TRACE–NORM switches reach the ACT key scanner, as on the 91 and 92.
      With s0 set, the scanner reads PRGM×4 + mode (MAN 1, TRACE 2, NORM 3), and
      `keys -> rom address` answers each question through its own table
      (`ncd/95c/95c.asm`: `sw_prgm`, `sw_man`, `sw_ntrace`). s0 is also the 97's RAD flag, so
      the reads, and the key-release wait, put it back as they found it.
    - SST is wired to the ACT's KE input as well, so the ROM sees it held. The step shows until
      SST is released (OH PDF 129–130).
    - PAUSE is its own loop, with no flag.
    - The 97's print-suppression flag lives in an unused digit of the status register, the 97's
      F2 (the 95C has no user flags).
  - **One more ROM:** bank 1, @6000–@7777. The Topcat CPU addresses it, but the 97 leaves it empty.
  - **No HP part numbers** on the ROM chips (`ncd/95c/95c.ncd.tmpl`): they are not HP's parts.

  These are reconstruction choices. Nothing in the handbooks shows them, and the user cannot tell
  them apart.

- **D28 (a third ROM bank, for phase 4).** The reconstructed 95C has a bank 2. It is not HP
  hardware, and nothing in the handbooks shows it.
  - **Why.** The Woodstock/Topcat bank is one bit and the address is 12 bits (4 pages of 1K words,
    8192 with two banks). The 95C already maps 7168 of them: bank 0 is full (4096) and bank 1 holds
    @2000-@7777 (3072, of which @6000-@7777 is §11's extra chip). The last 1K, bank 1 @0000-@1777, is
    out of reach: executing below @2000 puts the CPU back in bank 0 (the 97 leaves it empty for that
    reason). Phase 4 needs about 1,590 words and the 97 mnemonic engine's 1,024 plus about 127
    scattered words give 1,150 (D27), so the 95C needs ROM the real mechanism cannot address.
  - **Mechanism.** An *overlay*, not a third step of the bank bit. `bank toggle` is unchanged: it
    still flips banks 0 and 1, so the 97-derived code that toggles and expects to land back in
    bank 0 works as before. Two opcodes that the Woodstock decoder leaves unassigned, and that the 67,
    97 and 95C ROMs do not contain, switch it (`01510` appears as a word in the 19C, 22 and 29C ROMs
    and `01560` in the 34C and 38C; those models do not set the variant, so they still decode them
    as before):
    `01510` *bank 2 on* and `01560` *bank 2 off* (`bank2 on`, `bank2 off` in uasm). The next
    instruction is fetched under the new setting, as after `bank toggle`. While the overlay is on, a
    page that has a bank 2 reads it, whichever bank the bank bit selects; any other page reads as it
    would with the overlay off, so bank 2 code can call the 97's routines on the pages it does not
    cover and returns from them still in bank 2. The bank bit is never touched.
  - **Where.** Bank 2 can cover pages 1 to 3 (@2000-@7777), never page 0 (the calcdef rejects it).
    The 95C uses pages 1 and 3 (a bank 2 page hides the bank 1 code on the same page while the
    overlay is on, so page 2, the partitions and the key decoder, stays visible). The ROM chips
    declare `banks="2"` and the calcdef `arch_variant="64"` (`AV_BANK2`, set in
    `ncd/95c/95c.ncd.tmpl`). Without that attribute the two opcodes are still the illegal opcodes
    they were, a Woodstock calcdef still allows banks 0 and 1 only, and no other model's code,
    registers or state files change.
  - **Use.** A helper in bank 0 or bank 1 enters bank 2 with `bank2 on`, runs the bank 2 code that
    follows it at the next address, and leaves with `bank2 off` and a `return`. It is a trampoline
    at a fixed address, like §11's other gateways. A return stack level held across the
    overlay is fine: `return` does not change either setting.
  - **Simulator.** One register, `bank2` (listed for the variant only; saved in the state file and
    cleared by reset), the two opcodes, the disassembler and the debugger's views, `.bank 2` and
    `[2]` object lines in uasm and build_ncd. Tested in `tests/woodstock_bank2.c` (the bare ACT) and
    `tests/hp95c.c` (the 95C reaches bank 2 code and comes back: `b2_probe`, bank 1 @6030, whose
    body in bank 2 @6031-@6034 leaves C = 9).
  - The user cannot tell it apart: no key, display or printout depends on which bank a routine is in.

## 12. Notes on the HP-97 sources

- **Source against dump.** The 97 assembled from `ncd/67-97` differs from 2005 dump
  `ncd/67-97/97-old.obj` in one word: @1761 is `a - 1 -> a[x]` (001116) in the source and 000116
  in the dump. This is probably a ROM revision. The 95C keeps the source's word, and no action is
  taken (decided 2026-11-16).

## Changes

| Date | Change |
| --- | --- |
| 2026-12-09 | D6: R/S after a program has run off its end runs it again from the top (an owner's HP-95C). D41: the FIX 9 digits and the Σy = 0 branch confirmed on that calculator. |
| 2026-12-09 | D7: a further SST after the last step goes to step 000 and runs nothing (an owner's HP-95C). D41: L.R. and ŷ in the HP-91's order (p. 98: 4031.86, FIX 4 4031.8562, as on an owner's HP-95C). |
| 2026-11-16 | First version from the phase 1 reports. |
| 2026-11-16 | §10a step codes, D22, D23 (one byte per step); D12 covers every prefix (the key decoder). |
| 2026-11-17 | D24: the PRGM keycode display moves to phase 4 (ROM budget). |
| 2026-11-17 | D27: the shared decoder's design and word count (phase 4 shortfall ~440 words). |
| 2026-11-17 | Phase 3: D6 note, D10 search, D25, the implementation notes, `5EE`, D26, D24's phase 4 list. |
| 2026-11-19 | §10c, D45-D50: the printer against every OH sample printout: columns, PRINT x, no blank after PRINT STACK, no header in MAN, exponent padding, JUMP letters. |
| 2026-11-17 | D41-D44: L.R., y-hat, %Σ, H.MS−, CLEAR Σ (bank 1 @2000-@2777, copies of mul/div/add; the register order). |
| 2026-11-17 | D40: the label search a register at a time (bank 1 @2000-@2234; 7-10x faster; behaviour unchanged). |
| 2026-11-17 | D37: printed mnemonics and PRINT A-D (the printer's first part). |
| 2026-11-17 | D36: a fourth ROM bank, a second overlay (bank 3). |
| 2026-11-17 | D35: the printer's ROM budget (about 1,630 words against about 1,280 free in bank 2). |
| 2026-11-17 | D34: printer infrastructure (glyphs J pi yhat Delta, bank 2 page 2 chip, CLEAR's helper copies). |
| 2026-11-17 | D33: R.0-R.5 (STO/RCL . n, CLEAR REG); C's length moves to 0x39. |
| 2026-11-17 | D32: the 97 mnemonic engine removed (bank 1 @2000-@3757 free); mnemonics print as empty until the printer step. |
| 2026-11-17 | D31: the printer side's findings and plan (nothing built yet). |
| 2026-11-17 | D30: CLEAR A-D (phase 4 step 2). |
| 2026-11-17 | D29: the PRGM keycode display, all 256 steps, in bank 2 (phase 4 step 1). |
| 2026-11-17 | D28: a third ROM bank, an overlay switched by two unassigned opcodes. |
| 2026-11-16 | D9 refined (pause key), D18 pause length, D21 hardware, §12 the 97 source and dump. |
