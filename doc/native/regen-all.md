# Regenerating the committed generated files: tools/regen_all.py

Some keyboard overlays, the back labels and a few tables are written by scripts and
committed. `tools/regen_all.py` runs all of them, in the order that gives the committed
bytes, so nobody has to remember the order or the flags. The Default faces
(`pacs/adaptive/faces`) and the HP-41 overlays (`nui/overlays/41`, the Laitram XQ2 excepted) are
sources: edit them there.

    python3 tools/regen_all.py --list            the steps, why, and the command
    python3 tools/regen_all.py                   regenerate everything in place
    python3 tools/regen_all.py --check           exit 1 and list the files that would change; the tree is restored
    python3 tools/regen_all.py --only keymap back-art   a few steps, names from --list

All generators run under the selected interpreter. Full regeneration needs Pillow,
NumPy, FontTools and lxml. On the 3.12 build host, `/usr/bin/python3` has these dependencies.
To reproduce the checks with a user-local Python 3.15, set up a virtual environment:

```sh
uv venv --python 3.15 build/regen-python315
uv pip install --python build/regen-python315/bin/python \
  'fonttools==4.46.0' 'numpy==2.5.5' 'Pillow==13.0.0' 'lxml==6.2.1'
build/regen-python315/bin/python tools/regen_all.py --check
```

`--check` runs the icon generator with its own read-only `--check` option.
For the other generators it snapshots `nui/`, `ncd/95c/`,
`native/back_labels/` and three generated C files, then restores their original bytes.
It reports any uncommitted edits to those files that differ from the generator output.

## Application icon

Run `python3 tools/app_icons.py` to rebuild the Windows, Linux, web and Android
icons, or add `--check` to compare their bytes. This is also the
`app-icons` step of `regen_all.py`. The large master is the transparent
cutout of Warren Young's design in `tools/artwork/equals-key.png`.
The 16, 24 and 32 pixel drawings beside it put the slash in front of the
equals sign. The generator draws the 22 and 36 pixel versions on their
own pixel grids. The launcher uses a 64 dp foreground on a 108 dp layer,
with a separate monochrome drawing for themed icons. The committed files
were generated with Pillow 12.1.1 and NumPy 2.3.5 on Python 3.12.

The installed web app uses the 192 and 512 pixel Linux drawings. The maskable
icon and the iPhone icon have a solid background and room around the design.
The web favicon in `native/nonpareil.ico` is the HP-35 and stays separate.

## Order, and why

1. `make_voyager_overlays.py`: the HP-15C keyboard overlays (`nui/overlays/voyager`), in the
   colors and legend sizes of the 15C face. `make_laitram_overlay.py`: the Laitram XQ2, a board of
   its own. `make_hp75_overlays.py`: the HP-75 overlays from `tools/overlay_sources_hp75`. Then
   `overlay_library.py index`, which lists the overlays of every family in
   `nui/overlays/overlays.xml`.
2. `embed_hp41_keyboard_fonts.py`: `native/hp41_keyboard_fonts.c`, from the HP-41CX face's fonts.
3. Generated tables that tests read and that need no tool: `keymap.py --write`
   (`native/keymap_table.h`) and `gen_95c_tables/dtab/ptab/lab/b3lib.py` (`ncd/95c/*.asm`).
4. `make_{12c,19c,35,45,55,65,67,70,80}_back.py` (`native/back_labels/*.svg`), then
   `back_art.py emit` (`native/back_art.c`, from those SVGs).

## After changing a face

- **A new character.** A face prints only characters its fonts have. Run
  `tools/subset_face_fonts.py` with all faces in the model's folder that name the same fonts, and
  with the overlays (`.nov`) that go on them. For the HP-41CX, run `embed_hp41_keyboard_fonts.py` after it.
- **Compact view.** `python3 tools/face_compact.py FILE.face` prints the rectangle that follows from the
  drawing. The face's `compact` line holds the one in use.
- **Pixels.** `tests/face-*-pixels.txt` and `tests/face-*-render.txt` are hashes of the painted
  faces. Changing one is a deliberate act: rewrite them with
  `np-face-test hashes FACE tests/face-MODEL-pixels.txt --write` and review the diff.

## What else writes committed files, and why it is not here

- `subset_back_fonts.py`, `subset_card_fonts.py`, `add_paper_trays.py`, `make_hp01_skin.py`,
  `import_*.py`, `hp41_opcode_table.py` and `hp41_xrom_names.py` (these two run the emulator) are
  one-off or take inputs from outside the repository. They would fail or differ on a clean checkout,
  so they are not here; run them by hand as their docstrings say.
- `gen_95c_mnem.py` only verifies (`--check`) and writes nothing.
