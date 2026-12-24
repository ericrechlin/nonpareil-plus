# Windows Registers and file-dialog completion

Actual Windows acceptance passes on the **unchanged** `16811a46ac143cdec093ca455b14a443e4a8e432` executable, SHA256 `748ecc9acd0bbea41b6e1a79c7547831578103da293816f29bf258caa9a79886`. No production message-routing change was needed.

The earlier Registers-open restore failure was a harness synchronization error. Its file-dialog helper waited for the dialog to become invisible, then issued synchronous `SendMessage` readback requests. The hidden dialog could still exist while `GetOpenFileName` unwound. Those requests reentered the application before its outer Restore handler applied the saved state.

Temporary diagnostic instrumentation established this exact ordering:

1. Main-window Restore command 102 was **not** consumed by `IsDialogMessage` (`handled=0`).
2. Synchronous Copy Display read the old zero.
3. `GetOpenFileName` returned success with the correct saved-state filename and owner.
4. `np_state_restore` returned success with display 5.
5. The Registers refresh completed with display still 5.

The diagnostic trace, initial failing readback, and temporary instrumentation diff preserve that distinction. The instrumentation was removed before acceptance; its fixed diagnostic pathname is only historical evidence, not shipped code.

## Corrected synchronization

The helpers now wait, with a five-second bound, for destruction of the original common-dialog HWND. They then **post** a main-window Copy Display command and wait for its clipboard-sequence acknowledgment. This queued-command completion marker avoids the earlier synchronous reentry. Only afterward do the tests independently compare state, text, pixels and pause. They do not poll for the desired restored register value or treat elapsed sleep as success.

On the original executable, HP-35, HP-25, HP-31E and HP-10 each pass fresh, repeated and stale-display restoration with Registers continuously open: **12 cases**, exact LCD crop PNG bytes, copied display, complete copied register report and pause unchanged. Saving occurs with Registers open too. Additional checks pass for Tab traversal to the associated Apply button, Enter applying the focused register without resuming, opening a different calculator, and loading a real HEPAX module with refreshed register metadata.

- Machine-readable results
- Twelve restore cases
- Navigation and file dialogs
- Evidence checksums

## Reproduction

Use a disposable extracted Windows package containing `nonpareil.exe` and the prepared `calculators/` tree. The tests create their own APPDATA directory, preserve the clipboard and close only their processes. They write screenshots and state evidence into the staging directory. Run the scripts from this repository:

```powershell
powershell -NoProfile -ExecutionPolicy Bypass -File tools/test_windows_paused_restore.ps1 -Stage C:\Temp\np-review
powershell -NoProfile -ExecutionPolicy Bypass -File tools/test_windows_register_dialogs.ps1 -Stage C:\Temp\np-review -HepaxModule C:\Fixtures\HEPAX.MOD
```

The module fixture is supplied separately; no ROM or executable is included in this evidence. Tests require HP-35/25/31E/10 for restoration and HP-35/15C/41CV for navigation/file-dialog coverage. The existing shared paused-display fix and its independent core tests remain unchanged.
