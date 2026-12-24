# Android CPU and chip register editor

The **Edit CPU and chip registers** menu opens a scrolling, filtered register
editor using the shared `register_rows.h` metadata and state-value validator.
It exposes every CPU/chip register array element, including hardware return
stacks, and the verified logical T/Z/Y/X and separated Last X mappings.
Rounded display X is read-only. HP-01 and HP-10 show their algebraic display
instead of an invented logical RPN stack.

Each row has a hexadecimal input, Apply, and a separate live/decoded value.
The existing Choreographer callback refreshes visible live values every 250 ms.
Focused text and pending drafts survive refresh, filtering and dialog closure.
Copy all reads the complete current snapshot, including filtered and offscreen
rows. Opening, editing, applying, copying and discarding never auto-pause.

Apply edits validates the entire pending batch before any write. The adapter
rejects malformed/overflowing hexadecimal, read-only rows, duplicate underlying
addresses (including logical/raw aliases), stale tokens and chip-specific
invalid values. PICK uses its actual narrower limits. HEPAX writes must be
applied separately; both batch and per-row controls enforce this when other
drafts are pending. Successful relocation invalidates the previous identities.
Unexpected setter failures attempt rollback and explicitly report if some
values may have changed.

Model/state/module/reset and other importing controls guard pending drafts
with Apply / Discard / Cancel. Failed validation keeps the guard open. Successful
state restore, reset, module load/remove and dump/LOD import invalidate native
identities. Failed operations preserve them. Topology is also checked on every
snapshot/write. Model handles own separate sessions; opening a candidate does
not invalidate the current model. Tokens are opaque strings and register words
never pass through a Java numeric type.

Rotation/recreation retains draft text and editor visibility but marks restored
identities stale. Apply remains disabled until Discard. This intentionally avoids
rebinding a draft to a newly opened simulator or reusing process-local tokens
after process death. Existing calculator run/pause restoration remains intact.

## Reproducible checks

Prepare model assets using the normal isolated Android build instructions, then:

```sh
python3 tests/android/test_register_adapter.py \
  --build /tmp/np-android-registers-host \
  --models "$PWD/android/app/src/main/assets/calculators"
(cd android && ANDROID_HOME=~/opt/np-android-sdk \
  /tmp/np-gradle/gradle-8.11.1/bin/gradle --no-daemon :app:assembleDebug)
python3 tests/android/build_register_editor_test.py \
  --sdk ~/opt/np-android-sdk --output /tmp/np-register-editor-tests.apk
# Requires exclusive ownership of the named emulator.
python3 tests/android/test_register_editor.py --serial emulator-5580 \
  --apk android/app/build/outputs/apk/debug/app-debug.apk \
  --test-apk /tmp/np-register-editor-tests.apk \
  --output /tmp/np-register-acceptance
```

The host test uses ASan/UBSan and real 41CV, 15C, 35, 25, 31E, 01 and 10 ROMs;
it also tests 97/19C PICK atomic rejection, HEPAX mixed/separate transactions,
and generation exhaustion. Android instrumentation exercises the real JNI,
editor controls, state save/restore and Activity recreation. Its runner backs up
and restores the installed APK, files (including states/pacs), preferences and
rotation, then byte-compares restored files and APK. It never kills ADB or uses
an unspecified device.

Generated assets and test
artifacts are excluded from commits; no shared-core or release changes are part
of this frontend implementation.

## Device test results, November 13, 2026

The host sanitizer suite and both Android ABI builds passed. The complete
emulator-5580 instrumentation run passed at `/tmp/np-register-acceptance-7.log`:
seven-model live/paused writes, exact state roundtrip, numerical continued
arithmetic, failed/successful state/model/module identity handling, reset,
full Copy, live/draft separation, actual menu guards, HEPAX transactions,
and real orientation recreation. Original APK/data were byte-verified after
restoration and the original rotation was restored.


## Independent integration verification

The host adapter
ASan/UBSan suite ran against the prepared model assets. All seven model
checks, HP-97/19C invalid PICK batches, HEPAX topology/separate relocation and
generation-exhaustion checks passed. Log:
`/tmp/np-root-android-register-review.log`.
