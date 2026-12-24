# Nut dialect source audit — 2026-11-13

Scope: disassembler core, tests and documentation; frontend source inspected
read-only. All three requested dialects remain independently selectable:
HP factory/VASM, Jacobs/De Arras, and ZENCODE/ZENROM. Nonpareil is an extra.
This is a partial source-compliance audit, not certification of every opcode.

## Sources and authority

| Source | Use and limits |
| --- | --- |
| [HP VASM ROM ASSEMBLY REV. 6/81A, GFF remake](https://literature.hpcalc.org/community/hp41-vasm-gff-remake.pdf) | Reproduction of the HP listing; CN0B p.2 lines 72–98 and p.7 line 364 provide opcode/name pairs. It is a remake, not an independently authenticated original scan. Its octal word column is distinct from the octal address column. |
| [Ken Emery, HP-41 MCODE for Beginners (1985), appendix F](https://literature.hpcalc.org/community/hp41-mcode-beginners.pdf) | Contemporary published comparison of HP, Jacobs/De Arras and ZENROM, printed pp.174–188. Jacobs fixtures use pp.187–188 (PDF pp.199–200). This is a contemporary reference, not a document authored by Jacobs/De Arras themselves. |
| [Zengrange ZENROM manual](https://literature.hpcalc.org/community/zenrom.pdf) | Primary ZENCODE source: p.75 identifies the MCED vocabulary; class 0 byte table pp.84–85 maps hex words; appendix E pp.145–146 names instructions; p.91 works NCGO 0952 into words 149/026. |
| [V41 release 9O](https://hp.giesselink.com/v41.htm), `HP41Trace.cpp` | Implementation provenance for the existing tables, not independent proof of official HP VASM spelling. V41 extensions must not be conflated with the contemporary sources. |

PDF SHA-256 values, in the order above (first three sources):

```text
2e3d1cc947c558568020bb1c86e352fb246207ec2b20e7a5e1d8a0c991ec7d7b
2d204c69ab0a8ed7e9eaeb004b5f692a4d72d7c9d06634adbc8b0dbc2376d28f
febdf43070d3c84e500055f6c8c3692e35f81273aeabd1d50080c9dd7a1276e2
```

V41 `HP41Trace.cpp` SHA-256:
`b7e1ca89329613c0e81f956ec889afffd27965a260d8dabbdd951f92be14e2d4`.
PDF text extraction assisted inspection; fixtures assert actual decoder output,
instruction lengths, and the worked branch destination. Rendered VASM p.2 and
ZENROM p.146 were also inspected. OCR or a codec roundtrip is not the test oracle.

## Findings and fixes

- HP status operations incorrectly copied V41's `ST=0 n`, `ST=1 n`, `ST=1? n`.
  Official VASM fixtures require `S7=0`, `S11=1`, `?S6=1`, etc. The HP dialect now
  uses those forms; the other three dialects retain their own vocabulary.
- `030` incorrectly showed `ROMBLK` on Voyagers in all historical dialects,
  despite documentation claiming a fallback. It now shows `disp blink` on
  Voyagers for every dialect. On HP-41 it shows `ROMBLK` (`romblk` in Nonpareil),
  the optional HEPAX extension interpretation. This does not assert that a
  HEPAX module is installed or that a bare HP-41 implements that instruction.
  Model distinction follows `voyager_lcd.c`'s opcode installation and
  `proc_nut.c`'s documented Voyager/HEPAX overlap, not a fabricated HP name.
- Shared selector descriptions explicitly name HP factory/VASM and
  ZENCODE/ZENROM. Enum indices and parser names are unchanged.
- CTest now registers all ten HP-41/Voyager variants when their assets exist.

`tests/reference/nut_dialects.h` contains **34 separate source fixtures**:
10 VASM, 9 Jacobs/De Arras and 15 ZENCODE. These are separate from the existing
V41-derived `nut_cases`. Whitespace within printed instruction names is
normalized (`PUSH ADR` → `PUSHADR`, `S7= 0` → `S7=0`); operand number bases
remain dialect-specific. Branch labels use the test's `L` placeholder, with
`0952` independently asserted as the ZENROM worked-example destination.

## Executed acceptance evidence

Build: GCC native core, `-fsanitize=address,undefined -g`,
`ASAN_OPTIONS=detect_leaks=0`, `UBSAN_OPTIONS=halt_on_error=1`.
Models: **41c, 41cv, 41cx, 10c, 11c, 12c, 15c, 15c-192, 16c,
16c-extended**. Fresh model packages were assembled in this checkout.

1. Baseline existing suite: 954,518 checks, zero failures. This establishes
   baseline behavior only; it did not catch the source-compliance errors.
2. New fixtures against the old core on 16C: exit 1, nine failures. Five
   independent VASM rows failed; three historical `030` results were wrong;
   one updated legacy expectation also failed.
3. Fixed core: `ctest --test-dir build/audit -R '^mnemonics-' --output-on-failure`
   passed **10/10**.
4. Combined final run: **956,368 checks, zero failures**; each model executes
   all 34 source fixtures (340 fixture/model cases), four `030` dialect cases,
   and four shared-debugger-report dialect cases, as well as existing suites. No ASan/UBSan error; repeated model opens
   emit existing `interval_init()` warnings.

Reproduce with CMake target `np-mnemonics-test`, preparing the models with
`tools/prepare_models.py --tools build/audit --output build/all-calculators
--models 41c 41cv 41cx 10c 11c 12c 15c 15c-192 16c 16c-extended` after building
`build_ncd` and `uasm`. Run the CMake configure step again after preparing assets
so conditional CTest entries are registered. No device, GUI or emulator run was
performed for this audit.

## Frontend wiring audit (source inspection, not live GUI acceptance)

| Frontend | Verified path | Remaining live-test gap |
| --- | --- | --- |
| Win32 | `rebuild_dialect_menu` enumerates count/descriptions/support; IDs `DIALECT_BASE+d` call `np_dialect_set`, refresh checks and `debug_refresh`; report uses `np_debug_disassembly`. | Existing Windows test sends all four menu IDs but only checks the `=>` marker. It does not assert distinct historical output. |
| Android | `dialectNames`/`dialectSupported` JNI expose all four entries; spinner position maps to `setDialect`, which sets the same enum; `refreshDebugger` calls JNI disassembly and the shared report. Unsupported choices are rejected, and model changes fall back to a usable choice. | No live spinner selection/output test run here. Existing native suites are not proof that the spinner event ran. |
| Web | `fillDialects` populates all four enum values with descriptions/support; change calls exported `npw_dialect_set` and refreshes; `npw_disassembly` calls the shared report. | Existing browser test enumerates four values and directly switches only HP via WASM, bypassing the select event. It does not test Jacobs/ZENCODE selection in the DOM. |

The new native test verifies the common report returns `clr abc`, `CLRABC`,
`A=B=C=0`, `ABC=0` for the four selected dialects on every Nut model. This closes
an output-path test gap but is deliberately not recorded as GUI acceptance.
Win32/web may retain an unsupported active enum after switching to a non-Nut
model (the core falls back); this is outside the HP-41/Voyager support matrix.

## Explicit limits and unresolved coverage

- All three requested selections work on HP-41 and Voyager models for the
  shared Nut instruction set. Neither the count of selectable dialects nor a
  nonempty 1024-opcode sweep proves complete historical vocabulary coverage.
- Jacobs/De Arras peripheral vocabulary is partial: ordinary `PRPHSLCT`,
  `SELPF`, and external-flag forms come from published/V41 tables. The
  source fixtures authenticate `PRPHSLCT`; they do not authenticate every
  peripheral opcode. The ZENROM manual itself notes the older Jacobs set's
  peripheral limitations (p.76).
- ZENCODE includes dedicated external-flag and peripheral names. New fixtures
  cover `PERTCT B`, `PERSLCT`, `?EDAV`, `?FRNS`, `?ALM`; they do not establish
  complete HP-IL/printer/card-reader/timer instruction coverage.
- Instructions *after* SELPF remain Nonpareil `pfchnr`, `pfchr`, `c=pfnr`,
  `c=pfr`, `?pfsft` in every dialect. Full historical peripheral decoding
  would require retaining peripheral identity and independently validating
  each device's protocol. No historical names were invented for this gap.
- Voyager `2b0`/`3fc` still use `clr regs`/`disp compensation` in historical
  modes. ZENROM appendix E p.146 actually lists `CLRREGS` and `DISCMP`, so the
  previous blanket claim that no ZENCODE vocabulary exists was too strong.
  The inspected byte table leaves the corresponding slots blank; exact opcode
  assignment and applicability were not independently authenticated here.
- Bank-enable/HEPAX names and HP-41 three-word pseudo-instruction aliases are
  V41-derived extensions, not certified HP factory VASM names. Reserved
  encodings, full arithmetic field spelling/spacing, and every extension
  remain outside the 34 source fixtures. The existing V41-derived tests remain
  useful regression checks but are not reclassified as primary-source tests.
- The requested standards are supported as selectable dialects; **complete
  source-authenticated coverage, especially peripheral extensions and live
  three-platform selector acceptance, remains open**. This audit must not be
  used to mark those broader requirements fully accepted.
