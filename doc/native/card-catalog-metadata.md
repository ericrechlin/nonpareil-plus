# Native runtime manifest admission

The capacity browser gate found two catalog libraries that packaging accepted
but the native parser rejected: HP-65 EE1 Remaining and Math2. The corrected
EE18 provenance was 307 UTF-8 bytes; 16 Math2 fields were 262–293 bytes. The
native `np_card_entry.provenance[256]` permits 255 bytes plus its terminator.
Rejecting either field rejects the whole library, not only that card.

The runtime manifests now use concise primary-source/evidence references.
[The complete previous text and replacements](card-provenance-metadata.json)
are retained, and per-program source evidence is unchanged. No program bytes,
parser limits or numerical oracles were changed. Historical manifest hashes
refer to their original checkpoints. This fixes native manifest admission; it
does not fix the separate Windows collection cap or web aggregate-card cap.

`card-catalog-native` opens every runtime manifest through the actual
`np_card_library_open`, compares its count with independently parsed XML, and
checks every referenced card path. Its temporary fixtures retain real program
bytes and require acceptance at 255 provenance bytes and rejection at 256,
both for ASCII and multibyte UTF-8. Checks remain enabled in Release builds.

Before the metadata change, the new test rejected exactly those two libraries.
Afterward it passed all 17 collections and 488 cards. Packaging's existing eight
tests also passed. These are metadata/file-admission checks, not new execution
coverage for all 488 cards. The capacity check adds early packaging validation.

Reproduce from a host native build:

```sh
cmake --build build/native-small --target np-card-catalog-test
ctest --test-dir build/native-small -R '^card-catalog-native$' --output-on-failure
python3 tools/test_card_catalog.py build/native-small/np-card-catalog-test
python3 tests/test_card_pac_packaging.py
```
