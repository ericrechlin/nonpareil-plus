# Windows command-line startup

```text
nonpareil.exe [calculator | calculator.kml | configuration.lod] [/console]
nonpareil.exe /model calculator [/console]
```

**Choosing the calculator.** `calculator` is a model or
folder under `calculators` beside the executable, such as `15c`, `41cx`,
`35-v1` or `15c-adaptive`. Names are case-insensitive. File > Choose Calculator
shows each calculator’s descriptive name and family. `/model 15c`,
`/model:15c` and `--model=15c` select the calculator explicitly, and so does
a bare `15c`. Choosing a calculator
by name follows Settings > General > Choose Calculator, Recent Calculators (ask,
resume the latest saved state, or start fresh). A Windows shortcut target such as
`"C:\Nonpareil\nonpareil.exe" /model 41cx` opens the 41CX directly.

**Calculator folders.** Every model opens on its adaptive
face by default, the same face File > Choose Calculator opens. A model name
such as `15c` or `41cx` opens that default face. A folder name that is not a
model id keeps its exact meaning: `15c-adaptive` and `35-v1` open those
folders. A stock bitmap skin is opened by its `.kml` path. An unknown name
is reported with this usage.

**Single Instance per Calculator.** With this setting, launching a calculator
that another Nonpareil window already shows brings that window to the front
instead of opening a second one; another calculator opens its own window. Single
Instance, when also set, takes precedence and sends every launch to the one
window. Launches that name no calculator, or a V41 `.lod` (whose model is only
known after import), always open normally. The rules are in
`native/win32_cli.h` (host test `win32-ux-policy`).

Quote paths containing spaces. Options and extensions are case-insensitive
(`/CoNsOlE`, `/Model 15c`, `x.KML`, `x.Lod`), as in earlier versions. A 0.14
regression accepted only a few spellings and was fixed in 0.16 (host test
`win32-ux-policy`). `/console` can precede or follow the document. It pauses
the calculator after successful loading and opens the Registers window
(Tools > Registers). Used alone, it opens the prepared HP-41CV.
Without arguments the calculator-selection window opens as before.

A KML argument retains the existing prepared-calculator launch behavior. A LOD
argument selects HP-41C, CV or CX by validating the document's `NUT-C`, `NUT-CV`
or `NUT-CX` system module using the existing bounded LOD importer. All document
contents and referenced sidecars must pass import before the candidate becomes
the active calculator. Unknown flags, extra documents, unsupported extensions,
missing assets and invalid LOD contents produce an error without installing a
partially loaded calculator.

An extensionless name is a calculator name; a V41 configuration needs its `.lod` extension. Relative paths resolve from the
working directory; a bare filename missing there is also looked up beside the
executable. Prepared HP-41 assets are searched in `calculators` and
`all-calculators` beside the executable, then in those directories and
`build/all-calculators` / `build/calculators` under the working directory. These
are fixed asset roots, not a recursive filesystem search. Keep the original KML,
NCD, images and module files together. The ANSI file APIs currently require paths
representable in the Windows system code page; conversion failures are reported.

The same validated model selection is used by Open, Import V41 LOD and
File > Recent Calculators. Successful LOD imports and exports enter the recent
list. A calculator shows there by its full name (HP-15C Programmable Scientific
Calculator), with its face's name when it isn't the Default one; any other file
shows its file name. A calculator opened from this list follows the same setting
as Choose Calculator: ask, resume the latest saved state, or start fresh.
A failed open preserves the active calculator.

## Reference and tests

V41 R9O `Help/Help.txt`, COMMAND LINE (lines 175–178), documents an optional
`.LOD` extension and `/console` Mcode startup. `V41.cpp` implements flag parsing
and session filename handling; `MainWindow.cpp` enters the console at startup.
This port keeps normal working-directory resolution before its executable-directory
fallback. It does not implement V41 single-instance forwarding or `/console`
process-console allocation: the native debugger is the equivalent UI.

Run `powershell.exe -NoProfile -ExecutionPolicy Bypass -File
tools/test_windows_cli.ps1` from a Windows checkout or through its WSL UNC path.
The script uses a unique temporary directory, checks C/CV/CX selection, quoted
paths, extensionless names, KML launch, both flag positions, console-only startup,
and invalid documents/arguments. It closes only processes it launched. The test
uses minimal valid LOD configurations; full snapshot/sidecar round trips remain
covered by the LOD suite.
