# Android card library

The Android frontend discovers each packaged `cards/<collection>/manifest.xml`
and presents a scrollable library dialog. Entries show pac, card identifier,
title and compatible models. HP-65 cards select HP-65; HP-67/97 cards offer
both compatible models. Opening another model follows the existing transactional
state-save/model-selection path.

The library uses the shared `card_library` API through JNI. Loading temporarily
starts a stopped simulator, completes the bounded card transaction, and restores
its stopped state. A breakpoint stop during an originally running transaction
is retained. Failed loads explicitly warn that calculator state may have changed
and clear the potentially stale active-card labels.

A separate five-column A–E strip reserves space above the calculator; the
calculator shrinks to fit the remaining space. It never overlays keys. Its
labels are also available to accessibility services. Labels and the active-card
identity survive rotation/restart. Successful explicit state restoration clears
active-card labels; failed restoration preserves them. Reset and raw card insertion clear
potentially stale library labels.

The library is a read-only browser, as on Windows. It opens on the running
calculator's pacs (or every card calculator's, with **Show pacs for all card
calculators**); a pac lists its card sides. A side opens the card itself at its
real proportions, with its drawing shown when available. A tap switches
between the drawing and its title and A–E labels. Below it are the card's provenance and
**Load card** (with an HP-41 card reader, the reader's preview and **Read card**).
**Label card…** in the Cards menu labels the card in the calculator. Labels saved
in a collection's `labels.xml` by earlier versions are still read and shown.
**Save returned card** saves the card in the calculator to a file.

**Capture returned card**, beside Close in the pac list and under the side pane's list, captures the existing `np_card_save` snapshot. To record
a newly entered program, first write it to a blank card using the calculator's
W/PRGM mode. Capturing can also save a returned imported card, so provenance
uses the neutral wording “Captured calculator card snapshot; original authorship
not asserted.” A private user-created collection owns these snapshots. The
adapter uses `np_card_library_create`/`add`, reserves a unique program filename,
writes the snapshot, writes a new temporary manifest, then atomically publishes
the manifest. Failure removes only files created by that attempt; existing
programs, manifests and occupied temporary paths remain intact.

## Validation

`tests/android/CardLibraryJniTest.java` exercises the shipped JNI and real HP-65
ROM in an isolated Android process: stopped/running success/failure, 40-byte
Unicode rejection, supplementary Unicode/XML roundtrip, exclusive export,
W/PRGM recording, capture collision/publication failure cleanup, and fresh
simulator reload of the captured STD08A program (212°F → 373.15 K).

`tests/android/test_card_library.py` drives the actual UI on an explicitly
selected emulator. It finds each card through its pac, as a user does. It backs up and restores the installed APK, saved states,
preferences, pac tree and rotation settings, and verifies restored bytes.
The script accepts `--apk`, `--serial`, `--hierarchy-jar`, optional `--jni-jar`,
and `--output`. Build the hierarchy helper with `tools/build_android_hierarchy.py`.
Build the JNI helper with `tests/android/build_card_library_jni.py --sdk <sdk>
--output <jar>` after assembling the app. The helper runs the installed APK
library directly, with a read-only test dex. `--phase display`, `labels`, or
`jni` or `reset` selects a focused rerun; the default runs the full suite.

The 120-entry scrolling fixture is explicitly synthetic and removed afterward.
It is **not** evidence of additional application-pac completion. This branch's
packaged baseline contains 49 HP-65 sides and BD19A for HP-67/97 (50 sides).
