# Published HP-41 module application examples

Recorded 2026-11-13 against production base `25a9add834b60d4371ef644765dfdfc712110fa2`.
These are new application executions on the assembled 41C, 41CV and 41CX ROMs,
not the existing 276 module-loading checks or 466 RAW classifications. They add
bounded evidence toward V41 conformance beyond the 0.11 preview; they do not
close general module or peripheral compatibility.

## Primary references and executable assertions

Page numbers below are the printed pages. PDFs are external inputs, not bundled.

| Fixture | Published source | Execution and independent oracle |
| --- | --- | --- |
| Advantage B, banked | HP, [HP-41 Advantage Pac](https://literature.hpcalc.org/community/hp41-pac-advantage-en.pdf), July 1985, p131 | Worked Boolean example: FA407 hex = 1025031 decimal; rotate right 6 gives **469778064**; add binary 100100 (=36) gives **469778100**; AND 25 gives **16**. Test enters `FA407` through HEXIN and `100100` through BININ, using the published ENTER and + termination keys. HEXIN must yield X=`01025031000006`. X RAM words are `04697780640008`, `04697781000008`, `01600000000001`. OCTVIEW preserves X and must display exactly `        20 O` (eight leading spaces). |
| HEPAX D, QROM program | VM Electronics, [HEPAX Owner's Manual Vol.1](https://literature.hpcalc.org/community/hepax-om-vol1-en-remake.pdf), February 1988, remake revision1.3 May2017, pp23–24 and61 | The published `LBL "TST"; "PRG IN HEPAX"; AVIEW` program is transported as RAW with END. Execute HSAVEP, CLP TST, assert no main-memory programs remain, clear ALPHA, XEQ TST. Expected ALPHA RAM: address5=`4e204845504158`, address6=`00005052472049`, addresses7/8=0, spelling **PRG IN HEPAX**. The decoded display must also equal `PRG IN HEPAX`. Repeat after XML snapshot restore into a new calculator, still with no main-memory program. The OFF/ON initialization after MEMORY LOST is expressly required by p61. |
| Time C / built-in CX Time | HP, [82182A Time Module Owner's Manual](https://literature.hpcalc.org/community/hp82182a-om-en.pdf), revisionD September1982, pp24–25 | MDY; 5.211927 ENTER 10.041958 DDAYS → **11459** (`01145900000004`). 7.311981 DOW → **5**, Friday (`05000000000000`). Checks read calculator X RAM, independently of the display decoder; DOW must additionally display `FRI` followed by nine spaces. |
| Stopwatch continuation | Same Time manual, pp36–37 (function contracts, **not a copied worked numerical example**) | STOPSW; 1.234567 SETSW; RCLSW → **1h23m45.67s**, X=`01234567000000`. RUNSW, actual OFF key, assert CPU asleep. Save/restore into a separate calculator; assert identical stopwatch B and sub-tick phase. Advance each by 67000 normal scheduler cycles: B must increase by **1000 centiseconds**. Wake, STOPSW, RCLSW; both calculator X values must agree. No timer register is written by the fixture. |

All functions are invoked through the ordinary HP-41 keyboard and actual ROM.
The RAW fixture supplies program input only: neither a RAW roundtrip nor the
emulator's display decoder supplies the expected answer. The normal simulator
scheduler delivers timer cycles; tests do not inject timer events directly.

Instruction observation confirms Advantage execution in bank2/page9 (2917
instructions per model). HEPAX execution visits banks2/3/4 at page5 on C/CV and
page6 on CX (7528/3650/168 instructions). Banks here are numbered1–4, pages are hex.
TST is an **interpreted user program**, not Nut machine code: after clearing
ALPHA, its invocation makes 72 CXISA reads from writable program memory, and
78 after restore, on each model. Counts include FAT/name lookup as well as
program bytes. The assertions require QROM reads plus the exact ALPHA result
and absence of a main-memory copy; they do not mislabel those reads as direct
CPU instruction fetches. These checks exercise standard HEPAX's file system;
they do not test every QROM device, Advanced HEPAX, or its entire instruction set.

## Expanded published sequence

The subsequent HEPAX Vol.1 pp24–25 example replaces TST with its edited version:
`LBL "TST"; "PRG IN HEPAX"; AVIEW; PSE; "EDITED PRG"; AVIEW; BEEP; END`.
RAW transports this source rather than driving the program editor; editor/COPY
editing behavior and audible BEEP are not asserted. HSAVEP must replace the
existing TST file; after CLP removes the main-memory program, XEQ TST must return
`EDITED PRG  ` with ALPHA RAM5=`54454420505247`, RAM6=`00000000454449`.
The manual's PRIVATE then COPY sequence must report `PRIVATE     ` without
creating a main-memory program. The private TST still executes and returns
`EDITED PRG  `. HPURFL then removes it: after clearing ALPHA, XEQ TST must report
`NONEXISTENT `. These are ROM/application outcomes, not synthetic page writes.

`/tmp/np-v41-examples-expanded/results.json` and
`/tmp/np-v41-examples-expanded-asan/results.json` record the expanded nine-case
matrix and three missing-module controls, all meeting their expected outcomes.
The latter uses the same ASan/LSan/UBSan settings below with no diagnostics.
The new sequence reaches HEPAX bank4; the original TST-only checkpoint did not.
Earlier artifact directories retain their original narrower coverage and counts.

## Reproduce

Build `np-v41-examples-test`, `uasm`, and `build_ncd`. Prepare actual models with
`tools/prepare_models.py --models 41c 41cv 41cx --tools build/native --output build/all-calculators`.
Then run (substitute an externally obtained V41 R9O MOD directory):

```sh
python3 tools/test_v41_examples.py \
  --binary build/native/np-v41-examples-test \
  --models build/all-calculators \
  --modules /path/to/V41R9/MOD \
  --output /tmp/v41-published-new-run
```

The output directory must be new. Each case has its own working directory;
module originals are read only. Missing files or changed module hashes fail,
rather than silently skipping. Nine positive cases are three fixture groups
on three models; stopwatch is part of each Time case. Three independent
41CV negative controls omit the requested module and must fail the intended
numeric/ALPHA assertion, not merely return an arbitrary error. The JSON report
records commands, exit status, logs, binary hash, KML/NCD hashes and module
hashes. No ROM or application code is patched by this harness.

Validation artifacts from this checkout:

- `/tmp/np-v41-examples-final/results.json`: 9/9 positive cases; 3/3 missing-module controls failed the intended assertion (exit1).
- `/tmp/np-v41-examples-asan/results.json`: the same 9 positive cases and 3 intended negative failures pass under ASan/LSan/UBSan, with no sanitizer diagnostics. Built with `-fsanitize=address,undefined -fno-omit-frame-pointer -fno-pie` and linked with `-no-pie`; run with `ASAN_OPTIONS=detect_leaks=1:halt_on_error=1 UBSAN_OPTIONS=halt_on_error=1`.
- Build/source preparation: `/tmp/np-v41-examples-build.log`, `/tmp/np-v41-examples-asan-build.log`.

The stopwatch OFF-state B values are 504207→505207 centiseconds on C/CV and
504208→505208 on CX. Time spent entering functions also advances the timer;
only the explicit 67000-cycle OFF interval is asserted as ten simulated seconds.
This does **not** establish host wall-clock accuracy or elapsed-time catch-up
while the emulator process itself is suspended/closed.

## Subsequent live reference comparison

The coordinated live V41 comparison uses the same
published inputs and independent RAM/text oracles with actual V41 R9O. Its
record distinguishes shipped C/CV OS revisions from the native ROMs and keeps
running-timer/process-suspend, alarms and 41Z acceptance separate. The earlier
native-only artifact directories above retain their original scope.

## Reference limits and open work

V41 R9O source archive SHA256:
`36cf4d72a7a45102497528c70e1191b1423d571945839cff5e8abd840abb8f2a`.
Source reviewed under `V41/HP41Timer.cpp`: InitTimer installs a 10ms callback;
IncAllTimers increments enabled Clock B; status bit7 controls B; ResetTimer
sets Clock A to host time. Its comment explicitly says accuracy corrections
are not implemented. `HP41Kernel.cpp` documents HEPAX relocation and WPTOG.
These are source comparisons, **not live V41 execution**. No Windows instance
or shared service was used. A matched V41 run of these exact application inputs,
wall-clock alarms, timer-alarm continuation, accuracy-factor edge cases, and
process suspend/resume remain separate acceptance gaps.

The original run exposed HP-41 alphabetic decoding failures (`???`, and O
appearing as0). Decoder dependency `eee1cf358ccad3d814ad41622375038f4ad721ad`
(cherry-picked locally as `3fb46a85ec9a249738a8f135c3134a8db966dfb3`) corrects
those mappings. Actual module text assertions now accompany the RAM oracles.
This is a text-decoder change only, with no timing or LCD behavior change.

Decoder checkpoint evidence:

- `/tmp/np-v41-examples-text/results.json`: all9 actual-model cases and all3 missing-module controls pass their gates.
- `/tmp/np-v41-examples-text-asan/results.json`: same matrix under ASan/LSan/UBSan with leak detection enabled; no sanitizer diagnostics.
- `/tmp/np-v41-text-old-decoder/results.json`: the new tests linked against the preserved pre-fix ASan core each fail the intended text assertion on41CV. Numeric/ALPHA checks preceding each text assertion pass. Failures are `???` versus `FRI`, `20 0` versus `20 O`, and `??? ?? ?????` versus `PRG IN HEPAX`. No source file was reverted for this control.

The primary Time example expects Friday, not Saturday. These text checks do
not establish every glyph's mapping or complete frontend accessibility.

**41Z now has bounded native application evidence**, separately recorded in
41Z applications and limits. The published reciprocal,
LastZ and multiply example passes exact X/Y assertions on C/CV/CX after explicit
`-HP 41Z` buffer recovery, including snapshot continuation. The cold/no-power-cycle fixture
still fails; a real OFF/ON investigation passes on CX and
identifies a released-key latch failure on C/CV. Boot stray reads remain undiagnosed. Exact cubic residuals, the
manual/binary revision mismatch and missing live reference are retained explicitly.
This does not establish full 41Z compatibility or generalize Advantage results.

**MLDL2000 and CLONIX remain unsupported hardware configurations.**
`src/mod1_file.h` names hardware tags9 and10, but `src/proc.c`'s native module
loader whitelist excludes both. Having names in MOD metadata, writable QROM,
or an MLDL write opcode is not implementation of either device's hardware.
No hardware or application conformance is claimed. W&W RAMBOX is different:
its implemented support and earlier actual V41 roundtrips are documented in
[rambox.md](rambox.md), and are not newly counted by this fixture suite.

## Input identities

| Input | SHA256 |
| --- | --- |
| ADVANTAGE.MOD | `c494564ab816fdaeefab3adb3b1fa74f2253b678f9e8272589163e7afe0e0763` |
| HEPAX.MOD | `1d176ee9ba67bab301e06069838d8698241ec1327f92aee9272b0e4b4904cb8b` |
| TIME.MOD (C/CV; CX uses built-in ROM) | `fb05def52a3e042a74d786ab2f3ed4c1edbaa343b7329108853e25ae92a545df` |
| Advantage manual PDF | `f0c7a630e413c0f79c5ad815719a3a49223437d53c5255815551a2b1fee741e5` |
| HEPAX Vol.1 remake PDF | `641cc8a4fb4fb0f26be19541712e29d2df0b1d61828dbe881b3196b29cea626c` |
| Time manual PDF | `db58afc3b43b1cdeb9ee1c6f0929c090d4d8eb8b52e02595b8695b79e86d7ea2` |
| V41 HP41Timer.cpp | `b97534e78936808fbe7a0dfc051f5399885ca313aa9b2f45504a69d835a0846c` |
| V41 HP41Kernel.cpp | `40fc1a36972be281f4c43a32240c847ca40ab5ed0b41458b4ab06eccaab28590` |
| Prepared 41C NCD | `7d9aa03aebdb1b26a00069217918c7ab1da9022b0be25557295f9849530a5a27` |
| Prepared 41CV NCD | `fdd2eb72a37962c3753861c38b70cfdcb45b396446291231558c60ba69b5508b` |
| Prepared 41CX NCD | `d1c8ebc99b270fd66b2d8bb383352461f41a2fae0ffd764dccfab387f8de616f` |
