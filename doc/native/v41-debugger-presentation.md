# V41 debugger presentation

V41 R9O's debugger text formats are now produced by one shared module,
[`native/v41_format.c`](../../native/v41_format.c), and shown on Win32, Android and
the Web. Rules come from V41 R9O source (`Dialogs.cpp` CMcodeDlg::OnPaint and
CBreakPointsDlg::LoadListBox; `HP41Trace.cpp` trace()/TraceOut()/trace_class1/3).
Oracles are the V41 Help examples (`Help.txt`, SHA-256 `c412963b…09225f7`, sections
"MCode Console" and "BREAKPOINTS").

**Mnemonics** (decided November 13, 2026): lines use the *selected
audited dialect*, which is the official HP/VASM, Jacobs/De Arras or ZENROM
spelling (plus Nonpareil). V41's private mnemonic table is not used; see
[nut-dialect-audit](nut-dialect-audit.md). Only the mnemonic and field tokens
vary by dialect. In the HP (VASM) dialect both Help breakpoint lines are
reproduced byte for byte, because V41 does no carry analysis and neither do
these lines (NCXQ shows as `GSUBNC`, not the carry-known `GOSUB`).

## Formats

| View | Format (V41 rule) | Example |
| --- | --- | --- |
| Bank switcher | `BK: ` + bank 1–4 of pages 0–15, space between pages 7 and 8 | `BK: 11111111 11111111` |
| Flag inputs | `FI: ` + bits 13..0; a set bit shows its number in hex, a clear bit `-` | `FI: DC-----------0` |
| Status | `ST: ` + bits 13..8, space, 7..0 | Help: `ST: --BA-- 7-------` |
| Breakpoint list | `[b#]ADDR: OPCODE [NAME]  MNEMONIC OPERANDS` (tabs as spaces; `b#` only for banks 2–4; `%07o` when octal) | Help: `5100: 2D9168 [DATE]  GSUBNC 5AB6`, `2#5100: 0CA   C=B WPT` |
| Trace line | `ADDR  OPCODE<TAB>[LABEL]<TAB>MNEMONIC<TAB>OPERANDS[<TAB>;QUAD remark]`; without Opcode, V41's TraceOut column rule (drop the label tab when it ends past column 16, or 24 in octal) | `5100  2D9168<TAB>[DATE]<TAB><TAB>GSUBNC<TAB>5AB6` / `5100  [DATE]<TAB>GSUBNC<TAB>5AB6` |
| QUAD remark (R9L) | NCXQ to an NCXQREL/NCGOREL entry (23D2/23DB/23E4/23ED/0FDE, 23D0/23D9/23E2/23EB/0FDA): `;<relative name> <page + quad·400h + third word>`; 0FDE/0FDA use the instruction's own quad | `GSUBNC<TAB>[GOSUB2] 23E4<TAB>;GSB41C 5955` |

Opcode words: two for long jumps, POWOFF (`060`) and LDI (`130`), one otherwise
(as V41). Jump operands are the 4-digit hex target (6-digit octal), preceded by
`[NAME] ` when the target has a mainframe global label. The relative-call
name is the dialect's: HP `GSB41C`/`GOL41C`, Jacobs `?NCXQREL`/`?NCGOREL`,
ZENROM `NCXQREL`/`NCGOREL`, Nonpareil `xgosub`/`xgolong`.

## Where they appear

- **Debugger report** (`np_debug`): HP-41 models gain `BK:`, `FI:` and `ST:` lines.
  This is the Win32 debugger window, the Android debugger page and the Web
  Debugger tab's register report.
- **Breakpoint lists** (`np_breakpoint_format`, used by all three frontends):
  HP-41 entries are V41 lines. Two Nonpareil additions: an all-bank breakpoint
  (V41 has none) is shown with bank 1 and ` (all banks)`, and a disabled one
  keeps ` (disabled)`. Other models keep the previous `addr [name]` form.
- **Trace files** (`np_trace_start`): HP-41 instruction lines are V41 TraceOut
  lines. The numeric opcode appears only with the new `NP_TRACE_OPCODE` (32)
  option, offered as an "Opcode" checkbox (default on) in the Win32 Trace window,
  the Android trace dialog and the Web trace options. Lines for banks 2–4 end in
  `;bank N`. The earlier per-line cycle count and bank prefix are no longer
  written for HP-41. Register and HP-IL lines are unchanged, and other
  architectures keep the old line format.

## Behaviour changes (for release notes)

- HP-41 trace files: instruction lines are now V41 TraceOut lines and **no
  longer start with the per-instruction cycle count and `bank#ADDR` prefix**
  (`<cycle> <b>#<ADDR> <word> <disassembly>`). Banks 2–4 are noted as a
  trailing `;bank N` remark. Other architectures keep the old format.
- HP-41 trace files show the numeric opcode only with the new "Opcode" option
  (`NP_TRACE_OPCODE`). The option is on by default in all three frontends'
  trace settings, but direct API callers that omit the flag get no opcode column.
- HP-41 breakpoint lists use V41 lines (`5100: 2D9168 [DATE]  GSUBNC 5AB6`),
  where before they read `5100 [DATE]`. An all-bank breakpoint adds ` (all banks)`.
- The HP-41 debugger report gains `BK:`, `FI:` and `ST:` lines.

## Tests and results

| Test | Result |
| --- | --- |
| `v41-debugger-presentation` (`tests/v41_format.c`, real 41CX ROM) | **316 checks pass**: the Help ST string; FI/BK; both Help breakpoint lines exact in the HP dialect, plus octal (`0050400: … GSUBNC 055266`); the substitution in ZENROM (`NCXQ`), Jacobs (`?NCXQ`, `C=B R<`) and Nonpareil (`?nc gosub`); parser inputs `DATE`/`2#50400o`; short-jump line; trace lines with and without opcode, octal and both column-rule branches; QUAD remarks for quad 2 and same-quad (written into a throwaway 41CX page image); 2 × 40 traced ROM instructions, each line equal to the formatter's line for its address (log) |
| `breakpoint` (updated) | V41 line shape for wildcard/banked entries |
| Full host ctest | 488/488 |
| Web, headless Chromium (`tools/test_web_v41_debugger.py`, real WASM 41CX) | **9/9**: report BK/FI/ST, the Help breakpoint lines via the UI in the HP dialect, Opcode checkbox default on, downloaded traces with and without the opcode column (log) |
| Android, emulator-5580 (`tests/android/test_v41_debugger.py`) | **PASS**: breakpoint list lines exact (HP dialect), BK/FI/ST in the native report and on the visible debugger page, trace with and without opcode (30 V41 lines each), trace dialog Opcode checkbox present and checked. APK SHA-256 `f0588c46…1750aa8f8`; APK/data/rotation restored and byte-verified (evidence) |
| Win32 | MinGW `nonpareil.exe` builds. The views use the same shared functions, and the Trace window gains the Opcode checkbox. **No Windows runtime run**: acceptance pending, as for other Win32 UI changes |

Failed runs kept in failed/:
- Web run 1 (7/9): the test regex ended in `\b`, which cannot match after a trailing `-`; the lines were correct.
- Android run 1: the test chose the dialect by a `startsWith("hp")` match, which also matches "HP-41 MCODE (Jacobs…)", so the lines came out correct but in Jacobs spelling.

Also recorded during development: my first hand-written trace and QUAD
expectations omitted V41's empty label column, which is one tab, and the target
label `[GOSUB2]`. They were re-derived from the V41 rules, not from our output.

## Reproduce

```sh
ctest --test-dir build/native -R 'v41-debugger-presentation|debugger-checks'
python3 tools/test_web_v41_debugger.py --url http://127.0.0.1:<own port>
python3 tests/android/build_v41_debugger_test.py --sdk <sdk> --output /tmp/v41-debug-tests.apk
python3 tests/android/test_v41_debugger.py --serial <exclusive emulator> --apk <app apk> \
  --test-apk /tmp/v41-debug-tests.apk --output <new dir>
```
