# Windows runtime harnesses

Release gates run these on an actual Windows host through the approved
local-copy route:
- copy to a fresh folder under `%TEMP%`;
- run with `powershell.exe -NoProfile -NonInteractive -File` (no policy change);
- touch only the harness's own processes and windows;
- redirect the child's APPDATA/LOCALAPPDATA;
- snapshot the whole `HKCU\Software\NonpareilPlus` key before the run and
  restore it exactly afterwards, with [`registry_guard.ps1`](registry_guard.ps1)
  (below);
- never touch the clipboard.

Each writes `result.json` (`status` PASS/FAIL) and screenshots to `-Output`.

## Registry guard

nonpareil.exe keeps settings under `HKCU\Software\NonpareilPlus`, for
example `ModelZoom` and `LastState`. Redirecting APPDATA/LOCALAPPDATA does not
cover that key. Backing up only the values a harness expects to change once
left `LastState` entries behind: the 0.15 evidence scripts `cm-first-start` and
`hp41-module-memory` save and restore states, which records them there. Those
entries later made Known Calculators ask to resume.

`registry_guard.ps1` exports the whole key before a run and restores it
exactly afterwards:
- values and subkeys the run created are deleted;
- changed values get their old data back;
- a key that did not exist is removed again.

A fresh export is then compared byte for byte with the first one, and a
difference fails the harness. Every harness in this folder that launches
nonpareil.exe dot-sources it beside itself, so stage it with them:

```powershell
. (Join-Path $PSScriptRoot 'registry_guard.ps1')
$npGuard = Enter-NpRegistryGuard -Directory $Output   # first, before anything changes the key
try { ... } finally {
  # close or stop the harness's own nonpareil.exe processes, then:
  Exit-NpRegistryGuard $npGuard -Wait $process        # waits for them to exit; throws if not exact
}
```

The older harnesses elsewhere in the repository also wrap their whole body in
the guard:
- `tools/test_windows*.ps1` and `tools/test_win_rollover.ps1`;
- `tools/run_card_visual.ps1` and `tests/run_win32_settings.ps1`, whose test
  executables are built from `win32.c`.

They find `registry_guard.ps1` beside themselves or in `tools/windows-runtime/`.
They keep the snapshot in a temporary folder, which is removed when the restore
is exact. They wait for their own `nonpareil.exe`/`np-*.exe` children
(`-WaitChildren`), print `registry: … restored exactly`, and exit 3 if the
restore was not exact.

Each harness records the outcome as `registry` in its result (`hkcu-restored` in
`test_windows_menus_and_names.ps1`). The snapshot `hkcu-guard.reg` (or
`hkcu-guard.absent`) stays in `-Output`.

The guard holds the machine-wide mutex `Global\NonpareilRegistryGuard` from
Enter to Exit, waiting up to 30 minutes for it. Harnesses from different
sessions therefore never interleave their snapshots and restores.

A driver can also guard a whole run across processes, without the lock:
`registry_guard.ps1 -GuardSave DIR` before the run and `-GuardRestore DIR` after
it. `-GuardRestore` exits 1 unless the restore is exact.

`test_registry_guard_offline.ps1 -Output DIR` tests the guard on a scratch key
of its own (`HKCU\Software\NonpareilRegistryGuardTest-<guid>`, always deleted).
It never touches the real key. It checks:
- changed, deleted and added values and subkeys, in every value type;
- a key that did not exist before the run;
- driver mode;
- the lock.
The 0.15 gate drivers that call them (`gate015.ps1`, plus `gate015-rerun.ps1` for the four harnesses updated in that gate) are not in this repository.

## In this folder

These three were first written for one gate and committed only as evidence.
The copies here were updated for the intended 0.15 changes and passed in the
0.15 gate. The evidence originals stay unchanged.

| Script | Checks | Fixtures needed next to the script |
| --- | --- | --- |
| `test_windows_menus_paper.ps1 -Root DIR -Old OLDDIR -Output DIR` | The first runtime checks (menus, icons, fonts, paper export, Step One Instruction, Paste Stack label). `-Old` is the previous release's extracted ZIP | `settings-scaling-0/1/2.bin` (here) |
| `test_windows_known_resume.ps1 -Root DIR -Output DIR` | Choosing a calculator (Known Calculators resume: ask/always/never, recovery autosave) and UTF-8 Module Information | `settings-ask*.bin`, `settings-fresh-exitsave.bin`, `settings-resume-exitsave.bin` (here); `module-utf8.mod` (see below) |
| `test_windows_v41_modules.ps1 -Root DIR -Output DIR` | V41: two modules in ports 1 and 2 of the HP-41 Modules window, File → New HP-41 Session Cancel/No/Yes | `settings-ask.bin` (here); `ALPHA.MOD`, `STRESS.MOD` (see below) |

`settings-*.bin` are precomputed `np_window_settings` records, copied from the
0.12 evidence.

The other inputs are not committed:
- `ALPHA.MOD` (SHA-256 `45d12de0…e024b1`) and `STRESS.MOD` (`3f6e34bf…343549`) come
  unchanged from V41 R9O's `V41R9/MOD` (the `NP_V41_MODULES` directory; archive
  `V41R9O-Source.zip`, SHA-256 `36cf4d72…8abb8f2a`).
- `module-utf8.mod` is the synthetic module that `np-module-utf8-test` (CTest
  `module-info-utf8`, `tests/module_utf8.c`) writes into its working directory.

The harnesses added since then:

| Script | Checks |
| --- | --- |
| `test_windows_keep_proportions.ps1 -Root DIR -Output DIR` | Ctrl-drag and View → Keep Proportions on an adaptive face; the bitmap skin always keeps its aspect (needs `calculators\15c-adaptive`, `calculators\15c`) |

## Elsewhere in the repository

| Script | Checks |
| --- | --- |
| [`tools/test_windows_presentation.ps1`](../test_windows_presentation.ps1) | capability menus (the 41's is HP-41 Modules since 0.14), paused resize, scale persistence, dialog font; 15C, 41CV, 97, 65 |
| [`tools/test_windows_adaptive.ps1`](../test_windows_adaptive.ps1) `-Model M` | adaptive Voyager skins opened from File → Known Calculators, free resizing, clicks at stretched keys |
| [`tests/run_win32_settings.ps1`](../../tests/run_win32_settings.ps1) | Settings dialog; drives `np-win32-settings-test.exe` (CMake target on Win32 builds) |
