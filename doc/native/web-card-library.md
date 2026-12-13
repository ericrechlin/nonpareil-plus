# Browser card library

The browser uses `native/web.c` checked library handles over the shared
`np_card_library` API. This work requires shared authoring commit `e3c68d8`
(cherry-picked into the frontend branch as `e936112`). It does not change
shared-core, Android, Win32, packaging or released 0.10 artifacts.

## User workflow

On HP-65/67/97, open Cards and **Add bundled pacs**. The frontend discovers
collections from `calculators/models.json` → `card_pacs` version 1, then reads
`cards/<collection id>/manifest.xml` and its actual referenced flat data files.
There is no collection-name list in the frontend. Packaging integration is
tracked separately at `7d4e544` and its integrated equivalents. Missing program
bytes are never fabricated or represented as executable cards. A missing
inventory gives an actionable regenerate-assets/import-ZIP message without
preventing calculator use.

The scrollable list supports multiple pacs, search and pac filtering, up to
512 cards across 32 isolated libraries per browser session. Imported libraries
remain separate even when card identifiers overlap. **Load selected card**
uses the protected, model-checked native ROM card path. A–E labels remain
visible above the calculator while its loaded card is active, including when
another library entry is selected for editing. Model changes and raw card
insertion clear the active labels. Loading while paused temporarily runs the
synchronous card transport and restores the paused state; a breakpoint stop
on an originally running calculator is retained.

**Show selected card** puts the selected card above A–E without reading it
(memory is unchanged). It stays there while the cards loaded are from its pac;
a card from another pac, a card file, a blank card or Eject card replaces it.
The shown card is saved in state files, and Label Card… letters it.

The Card Library doesn't edit labels: **Label Card…** labels the card in the
calculator (each label less than 40 UTF-8 bytes), as on Windows. **Export my
library ZIP** includes the manifest with its labels and the unchanged recorded
program files; it is for your own libraries (imported, or added from a card
snapshot), and is disabled while a bundled card is selected. Import checks flat filenames,
duplicates, bounds, manifest validity and referenced file availability before
publishing a library. Exports use a fresh staging path; the native manifest
writer uses exclusive creation so it cannot overwrite a card data path.

To author a card, use the calculator's W/PRGM switch and **Insert blank card**
to record its current program, label it with **Label Card…**, return to RUN,
enter a title, and choose **Add card snapshot to library**: the snapshot takes
the card's A–E labels. HP-67/97 recording must finish
before capture. Capture uses `np_card_save`, `np_card_library_create` and
`np_card_library_add`, with `user-created` provenance. Every capture creates
a new isolated directory. Failed publication removes only its own reserved
new card file, never a pre-existing file or manifest. This is recorded-card
capture, not a generic program editor.

Libraries and edited labels are saved in a separate IndexedDB database,
`nonpareil-card-libraries`; calculator state/preferences remain independent.
Storage denial leaves the session usable and asks the user to export a ZIP.
A library import or bundled fetch that completes after a model-generation
change is rejected. No async import can apply a card to another calculator.

## Reproduction and evidence

Build the normal WASM target using `~/opt/np-emsdk/upstream/emscripten`, stage
prepared calculators and the two pac collections in the build webroot, and
serve it on port 8771.

```
python3 tools/test_web_cards.py --url http://127.0.0.1:8771
python3 tools/test_web_input.py --url http://127.0.0.1:8771
python3 tools/test_web_preferences.py --url http://127.0.0.1:8771
```

The card suite uses trusted Playwright pointer/keyboard events and stock
WASM ROMs for model selection, physical calculator keys/switches, card
loading, recording, edits, downloads and file chooser uploads. Read-only
bridge diagnostics check pause and transport completion. A deliberate call
to the manifest writer with an existing card-data destination checks the
native overwrite defense.

Evidence is written under `/tmp/np-web-cards-evidence/`; build/test logs are
`/tmp/np-web-cards-{build,test,input,preferences}.log`. The 120-entry scroll
fixture contains metadata references to unchanged archived STD08A bytes;
it is explicitly test data, not 120 claimed distinct programs or pacs.

Verified results:

- HP-65 STD08A: trusted R/S, 212, C, A produces **373.15 K**.
- HP-67 and HP-97 BD19A: published inputs produce **1920.00** on each.
- Five edited labels, including XML punctuation, Unicode and a newline,
  survive export/reimport. A 42-byte Unicode label is rejected. Exported
  archived card bytes match the original exactly.
- HP-65 blank-card recording followed by public-API capture, ZIP export,
  reimport and reload reproduces **373.15 K**.
- HP-97 ROM-completed blank-card recording followed by capture, ZIP export,
  reimport and reload reproduces **1920.00**.
- An export directed to an existing program file returns failure and leaves
  its bytes unchanged. Wrong-model loads, malformed ZIPs, missing referenced
  program files and delayed imports across a model switch are rejected.
- Paused library loads remain paused on HP-67 and HP-97. The native adapter
  must temporarily start ROM transport because `sim_advance` respects pause.
- 120 metadata fixtures across two pacs are reachable by scrolling/End;
  the selected last card remains correctly identified. Libraries survive
  a browser reload through IndexedDB.
- Raw-card uploads now marshal the staged path as a C string; successful
  raw insertion clears obsolete library labels.
- Existing browser input suite: **26 passed, 0 failed**. Existing denied/
  quota-limited preference suite: **18 passed, 0 failed**. No page errors.

The label strip is outside the bitmap skin, above the calculator, with
explicit A–E headings. This keeps labels readable across stock skins without
altering shared rendering or key hit-testing. Library storage is browser-local;
portable ZIP export remains available if storage is unavailable or cleared.
This acceptance does not claim complete application-pac inventory or execution
coverage for every archived card.

## Review follow-up: pending edits and card identity

The library's own label editor, and its Apply / Discard / Cancel prompt for
pending edits, were later removed: Label Card… labels the card. Successful state restore and Reset invalidate the active label strip;
failed state restore preserves it.

Capture copies a retained card snapshot, which may have come from an imported
read-only card. Its provenance now states **Captured card snapshot; original
source not recorded**, rather than claiming user authorship or a new recording.
The `user-created` pac identifies the destination collection, not provenance.
Ordinary raw-card export remains unchanged.



## Inventory discovery and Standard Pac

Bundled inventory validation checks version, collection count/IDs/duplicates,
card count, kinds, referenced filenames and inventory file membership before
publishing a collection. Each parsed native manifest must match its inventory's
ordered card identities, pacs, kinds and data filenames. Size/session limits,
model-generation guards, selected draft ownership and collection deduplication
remain in place. Missing/mismatched files reject the affected collection.
The frontend consumes the packaging contract; it does not change packaging or
source pac files and does not fetch manuals or unreferenced metadata as cards.

`tools/test_web_card_discovery.py` uses exact source fixtures pinned to
`cea831e`: 49 HP-65 sides, 39 Business Decisions sides and 26 Standard sides
(13 programs), **114 actual sides across three collections**. It loads Standard
SD12A-2 through the native library on both HP-67 and HP-97 and verifies the
published **212°F → 100.00°C** result with trusted keyboard/pointer input.
It checks repeated-add deduplication, the selection across a genuinely new
collection's list rebuild, delayed fetch/model-change rejection, missing/
unsupported/unsafe/duplicate/over-limit inventory, missing program bytes,
manifest/inventory disagreement, and an arbitrary future collection name
served with unchanged pinned Standard bytes. Stage these fixtures in the build directory.

Discovery evidence: `/tmp/np-web-card-discovery-tests.log` and
`/tmp/np-web-card-discovery-evidence/`. Original numerical/recording and draft
regressions are rerun against the three-collection inventory in
`/tmp/np-web-card-discovery-{original,drafts}.log`.
