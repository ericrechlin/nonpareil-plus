# HP-41 Users' Library books

The HP Users' Library Solutions books for the HP-41C/CV/CX as Program
Library books. Source scans: literature.hpcalc.org community scans, pinned in
`tools/fetch_pac_manuals.py` (`--users-library`; `pacs/manuals-ul-41/hp41-ul-<book>-*.pdf`),
used with Eric Rechlin's authorisation. Every listing is a transcription of the printed
82143A tape, read from the scan; nothing is constructed.

## Layout

```
<book>/README.md           the book: manual file and SHA-256, title, part number and date as
                           printed, and one row per program (book pages, steps, SIZE, status)
<book>/NN Title.txt        the listing as printed
<book>/NN Title.script     the book's worked example(s), run on an emulated 41 with the program imported
<book>/NN Title.formula.py only for a program without a worked example (see below)
```

`<book>` is the manual's name: `hp41-ul-business-en.pdf` is `business`. `NN` is the program's
number in the book's contents.

## The listing (`NN Title.txt`)

The UTF-8 header records the model, title and source as semicolon comments. It is followed by one line per printed step, as the tape prints it, with its step number:

```
001 LBL "MULT"
002 FIX 2
...
170 ◆LBL D
179 "Z↑"
190 .END.
```

- Keep the printed spelling: `X<>Y`, `X↑2`, `ENTER↑`, `Σ+`, `X≠Y?`, `R↓`. The compiler accepts the
  glyphs and ASCII spellings (see doc/native/hp41-raw-compile.md). A label marker `◆` may be dropped
  or kept. Text lines are quoted; `⊢` inside the quotes is the append marker; a character that has
  no key, such as one the scan shows as a special glyph, is written `\xHH` with a comment.
- Step numbers run 001, 002 ... with no gaps; the compiler ignores them when every line has the next one.
- Numbers are one line each, as printed (`1.5`, `-3`, `5E-3`). Synthetic lines are written
  `BYTES hh hh ...` from the book's own byte listing.
- `; comment` anywhere: a note, an illegible cell and how it was settled, a printed error.
- A line the scan does not make clear is flagged `; LOOK`, then settled by a second look at the page
  (re-render at higher resolution: `python3 tools/ul_41.py page <book> <pdf page>`) and a comment
  saying why it stands, or by the book's worked example.
- Module functions (PRA, PRX, ALENG, CLK24 ...) compile to `XROM n,m` by name; name the module in
  the script (`module:`).

## The example script (`NN Title.script`)

The program loader's script format (`native/program_loader.h`), as for the HP-41 pacs
(`pacs/pacs-hp41-applications/README.md`): `model: 41cv` (41cx if the book needs it), `module:` lines for any
module the book names (the printer `82143a.mod`, `TIME.MOD`, `EXT-FUNS.MOD`, ...), and
`raw: NN Title.txt` to import the program. Then the book's example, key by key, with `=> text` checks
of the steady display (12 characters; a longer prompt shows as its last 12). Use the SIZE the book
names, keyed first. `xeq: NAME` / `alpha: TEXT` key names (digits in ALPHA names: `keys: XEQ ALPHA
shift 1 ...`). Use the book's own values. If an example does not pass after the listing has been
re-read and is right, it is a KNOWN DIFFERENCE: the check expects what the calculator shows, a comment
gives the book's printed value and the likely cause, and the book README lists it.

## Formula-settled programs

A program whose book gives no worked example is verified against its documented formula instead:
`NN Title.formula.py` computes, independently of the program (from the equations on the Program
Description page), the values for a few chosen inputs and prints the script's `keys: ... => value`
lines; the script holds exactly those lines. The book README marks the program "formula-settled".

## Checking

`python3 tools/ul_41.py check <book>` (after building `build/native-small`): the check assembles temporary RAW files, reads the listings back on the emulated ROM, compares keyed steps and runs the examples. To generate RAW files for use with other HP-41 tools, run `python3 tools/ul_41.py build <book>`.

`RAW-SHA256SUMS` records the 433 original binary hashes. The `hp41-library-text` test assembles each shipped listing with both the Python reference compiler and the native importer, then disassembles and reassembles its bytes. All three results must match the recorded binary.
