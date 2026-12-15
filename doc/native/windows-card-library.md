# Windows application-pac library

On HP-65, HP-67 and HP-97, choose **Tools → Application Pac Library**.
The window discovers the manifests under `cards/` beside the executable. The HP-65 Standard Pac contains 20 sides in `cards-hp65-standard`. Electrical Engineering Pac 1 has 41 sides in `cards-hp65-ee1`, including the manual-corrected alternative. The default list shows cards compatible with the current calculator. **All models** shows the other collections.

Card Library is a read-only browser of the cards folder. Pac, card, title and
compatible calculator are separate columns; use the list's scrollbar or keyboard
navigation for large catalogs. The selected card is shown below the list as its
drawing (`<card>.vector`), or as its title and A–E labels in text when **Card
pictures** is off or it has no drawing; a click on it switches between the two,
as on the faceplate. **Load card**, at the lower right beside the card's
provenance, uses the production reader API. A paused calculator is temporarily
advanced for the card transaction and returns to pause. Failure can leave
calculator state changed; the window reports this explicitly. Labels are edited
on the loaded card with **Tools → Label Card...**.

## Windows acceptance

Stage the executable, prepared `65/` calculator and packaged `cards/` tree
beside `tools/test_windows_card_library.ps1`, then run that script with
Windows PowerShell. It owns and closes only its process and restores the
HP-65 scale preference. It adds a synthetic 120-entry folder to `cards/` before
starting, then checks that every HP-65 side plus those 120 are listed, that the
removed controls are absent, real STD08A loading while paused, its published
212°F → 373.15 K example using actual rendered key hitboxes, and last-row
selection. Synthetic entries are UI coverage, not additional executable pacs.
The separate shared `np-card-library-test` also loads the real sides on Windows
through absolute backslash paths.

`tools/test_windows_business_cards.ps1` additionally expects prepared `67/`
and `97/` skins and the Business collection in the same staging directory.
It derives expected counts and the final entry's identity/labels from the
staged manifests, checks compatible filtering and the complete combined
catalog, then explicitly selects BD19A for paused loading and its published
1920.00 break-even example through each calculator's Windows input/render
path. Program execution uses Maximum speed between UI actions.

The integrated Windows build was verified with all 88 catalog sides visible,
39 compatible Business sides, and final entry BD22A reachable. Both HP-67
and HP-97 produced 1920.00; HP-65 produced STD08A's 373.15 K. The combined
run also passed pending-edit and export-protection checks, with unchanged
card-file SHA-256 hashes. This Windows acceptance proves catalog access and
those numerical examples, not Windows execution of all 22 Business programs.
See [card-pacs.md](card-pacs.md) for the separate program validation scope.

`tools/test_windows_card_safety.ps1` adds a folder with an unreadable manifest,
checks that the status line names it while the other collections load, that
the library has no label boxes, Add library, Export manifest or Card pictures
checkbox. The drawing/text switch, All models and a change of model leave every
file in `cards/` unchanged (SHA-256).

Discovery scans the immediate child directories of `cards/` beside the
executable for `manifest.xml`, once per run: a folder added there appears at
the next start. The bundled collections, which the package's `models.json`
lists under `card_pacs`, are admitted first, then the others in
case-insensitive name order, up to 128 collections and 8,192 cards. A folder
over either limit, or whose manifest can't be read, is left out and named in
the status line; the rest still load. A folder without a manifest is not a
collection. Libraries already open are skipped as duplicates. Discovery uses one
directory pass and bounded candidate storage, without opening calculator state
or pausing execution.

`tests/win32_card_discovery.c` exercises the production header on Windows with
one collection directory more than the limit, created in reverse, an
unreadable and a missing manifest, the 128-collection limit with a bundled collection admitted first,
deterministic ordering, existing duplicates, and a missing root. It creates only temporary metadata fixtures and no GUI or registry state;
it does not claim execution of the fixture cards.
