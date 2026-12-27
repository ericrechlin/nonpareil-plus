# Runtime card-pack packaging

Preparation and release packages use a manifest-driven allowlist, not a
recursive copy of the source `pacs/` tree. The inventory follows the source collection manifests:
all declared executable sides are packaged, including additional card sides
referenced by newer Business Decisions entries. Collection names and provenance
are preserved verbatim; packaging does not add or remove a `partial` label.
Counts describe available card data, not execution coverage or completeness of
every historical application pac; see [card-library validation](card-pacs.md).

## Stable paths

| Artifact | Manifest location |
| --- | --- |
| Windows ZIP, relative to `nonpareil.exe` | `cards/<collection>/manifest.xml` |
| Android APK assets | `assets/cards/<collection>/manifest.xml` |
| Browser ZIP, relative to `index.html` | `cards/<collection>/manifest.xml` |

Canonical collection names use the form `cards-<platform>-<subject>`.
Every host opens cards by these names only.

The Android app copies `assets/cards/` into its private `pacs` folder, which also
holds the user's own library (`user-created`).

Each manifest's card filename resolves inside that same collection directory.
The runtime includes normalized HP-65 `.prog` files, HP-67/97 card XML,
manifests with card provenance, collection READMEs and applicable license
files. JSON metadata and validation evidence stay in the source tree alongside
archived listings, manual scans, source ZIPs and program-stamping examples.

`tools/prepare_models.py --output build/all-calculators --tools build/native-small`
now also prepares **`build/cards`**, beside the calculator directory. It writes a
`card_pacs` inventory into `models.json`, including actual card identities and
SHA-256 hashes of every runtime file. It does not regenerate the archived card
data or invent cards from manual titles. Card preparation validates all sources
before replacing the generated runtime tree; the source `pacs` directory cannot
be its destination.

For Android, copy both generated trees:

- `build/all-calculators` → `android/app/src/main/assets/calculators`
- `build/cards` → `android/app/src/main/assets/cards`

Alternatively prepare directly with `--output android/app/src/main/assets/calculators`;
the sibling `cards` directory is then staged automatically. Do not put the card
libraries under `calculators/cards`. The existing build-time verifier checks the matching source
inventory, staged file bytes and unexpected files, so omitted or stale card
assets cannot pass solely because every calculator model is present.

## Release checks

The native packager checks the actual APK for every required `assets/cards/`
entry and exact bytes, rejects misplaced/extra card assets, and only then writes
the Windows archive. The browser packager applies the same inventory check and
includes card files in its complete archive checksum manifest. Both packages
retain collection provenance and their existing top-level license materials.

After validation, Windows and Linux packages keep only the ordered collection
IDs in `models.json` under `card_pacs.collections`. The desktop card library
uses those IDs to admit bundled collections first when space is limited.
Development builds, Android and the web keep the full inventory.

The packagers and the APK build's Gradle `preBuild` check
(`tools/verify_android_assets.py`) need nothing built beforehand: the drawn cards
ship as `<card file>.vector` (the side's transcribed block of `pacs/card-vector`),
staged and checked with the rest of the runtime card files. The scanned card art
and its `NP_CARD_ART` package were retired; `pacs/card-art`
keeps only the measuring data `tools/card_vector.py` reads.

Use `tools/package_native.py --output-dir /temporary/release-check ...` to test
packaging without overwriting an existing distribution. The optional `--apk`
argument selects the APK being checked. The default remains `dist` for normal
release use. Browser packaging already takes an explicit `--output` path.

`tests/test_card_pac_packaging.py` builds temporary ZIPs and an **asset-only APK
fixture**, checks all three runtime roots, extracts manifests and resolves every
real card file, compares card identities, counts, collection names, provenance and exact file bytes
against the source manifests (including the BD19A regression case), and
rejects missing, stale or misplaced files. It also checks that no card folder
ships a JSON file and that manifests and READMEs name none. The APK fixture
covers the asset layout. Firmware execution has its own tests.
`tests/test_android_assets.py` also covers a complete 39-model catalog together
with the real card inventory.
`tests/test_package_skins.py` (CTest `package-skins`) checks that every skin
`models.json` offers, including the adaptive Voyager faces, ships in the Web ZIP
and the Windows payload; `tools/check_package_skins.py --zip ZIP` checks a
finished release ZIP the same way.

The original packaging validation identified a legacy `uasm` lexer/symbol leak;
that assembler cleanup is tracked separately from card packaging. Packaging
checks neither disable runtime leak detection nor establish emulator behavior.
