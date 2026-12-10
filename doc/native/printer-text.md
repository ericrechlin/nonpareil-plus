# Printer paper as plain text

Every calculator with a printer (the HP-10, HP-19C, HP-91, HP-92, HP-95C and
HP-97, and the HP-41 with the 82143A thermal printer) can give its printed
paper as plain text:

- **Windows:** right-click the Printer Paper window, or use the Tools menu:
  **Copy Printer Paper as Text** and **Save Printer Paper as Text...**.
- **Web:** **Copy as Text** and **Save as Text...** under the paper.
- **Android:** **Copy as Text** and **Save as Text...** in the printer
  paper's menu.

Copy puts the text on the clipboard; Save writes a UTF-8 text file (no byte
order mark). Lines end in CR LF on Windows and in LF on the web and Android.

The image export (PNG or PBM) is unchanged; it keeps every dot.

## How the dots become text

The printers hand over dot columns, not characters. Each printed line is read
back against the printer's own character generator (the model's ROM tables),
so the text is what the printer printed, not a guess:

- **Positions.** A character takes one 7-column step of the paper (5 dot
  columns and the gaps between characters). The text has one character for
  each step, a space for an empty one, so the columns line up as printed in a
  fixed-width font. Spaces at the end of a line are left out. A paper feed
  with nothing printed is an empty line.
- **Symbols** are written as the Unicode characters they show (tables
  below): `Σ`, `√`, `x̄`, `→`, `≠`, `⇄`, `÷`, `×` and so on. The HP-97's
  superscript minus one (as in `TAN⁻¹`) is two characters, `⁻¹`; when a space
  follows it, that space is dropped so the columns after it stay in place.
- **A glyph the character set does not name** (a code whose meaning is not
  known) is written `�` (U+FFFD).
- **Dots that are no character** (graphics: the HP-41's ACCOL and plotting,
  or anything else outside the character cells) are written `░` (U+2591),
  one for each character step they cover. They are never dropped: a run of
  graphics squeezed between two characters still gets its own `░`, and the
  characters after it move one step to the right.

### The 82143A (HP-41)

The 82143A does not print on a fixed grid. It builds a line from characters
after column skips, right-justifies numbers (PRX, the stack prints), prints
double-wide characters (flag 12) and lowercase (flag 13), and can mix
characters with graphics columns (ACA with ACCOL, then PRBUF). The text
follows the printout:

- A character's position is its starting column divided by 7, rounded, so a
  right-justified number keeps its column.
- A **double-wide** character is twice as wide on paper; its text is the
  character and a space (`W I D E`), which keeps the columns after it.
- Graphics columns between characters become `░`, as above
  (`AB░CD` for "AB", three ACCOL columns, "CD").

The HP-10 prints with the 82143A's character patterns, so its text follows
the same table.

## Character tables

Codes are the printer's character codes. "(unknown)" is a code whose glyph
has no known meaning, written `�`. The HP-97 and HP-19C share one character
set; the HP-95C uses the HP-97's with five glyphs of its own; the HP-91 and
HP-92 each have their own. The HP-97's table is the same as the transcription
of its character generator in
`pacs/manual-transcription/hp97-printer-glyphs.txt`. A test checks these
tables against the program (`paper-export`).

### HP-97 and HP-19C

<!-- printer-text 97 -->

| Code | Text | Code | Text | Code | Text | Code | Text |
|---|---|---|---|---|---|---|---|
| 0 | `N` | 16 | `Y` | 32 | `=` | 48 | `0` |
| 1 | `L` | 17 | `M` | 33 | `≠` | 49 | `1` |
| 2 | `G` | 18 | `⁻¹` | 34 | `>` | 50 | `2` |
| 3 | `O` | 19 | `H` | 35 | `≤` | 51 | `3` |
| 4 | `P` | 20 | `√` | 36 | `X` | 52 | `4` |
| 5 | `R` | 21 | `F` | 37 | `Z` | 53 | `5` |
| 6 | `S` | 22 | `?` | 38 | `x̄` | 54 | `6` |
| 7 | `T` | 23 | `→` | 39 | `⇄` | 55 | `7` |
| 8 | `%` | 24 | `²` | 40 | `Σ` | 56 | `8` |
| 9 | `W` | 25 | `ˣ` | 41 | `<` | 57 | `9` |
| 10 | `A` | 26 | `a` | 42 | `!` | 58 | `.` |
| 11 | `B` | 27 | `b` | 43 | `/` | 59 | `-` |
| 12 | `C` | 28 | `c` | 44 | `÷` | 60 | `+` |
| 13 | `D` | 29 | `d` | 45 | `↑` | 61 | `*` |
| 14 | `E` | 30 | `e` | 46 | `↓` | 62 | (space) |
| 15 | `I` | 31 | `i` | 47 | `×` | 63 | (space) |

<!-- end printer-text 97 -->

### HP-95C

<!-- printer-text 95c -->

| Code | Text | Code | Text | Code | Text | Code | Text |
|---|---|---|---|---|---|---|---|
| 0 | `N` | 16 | `Y` | 32 | `=` | 48 | `0` |
| 1 | `L` | 17 | `M` | 33 | `≠` | 49 | `1` |
| 2 | `G` | 18 | `⁻¹` | 34 | `>` | 50 | `2` |
| 3 | `O` | 19 | `H` | 35 | `≤` | 51 | `3` |
| 4 | `P` | 20 | `√` | 36 | `X` | 52 | `4` |
| 5 | `R` | 21 | `F` | 37 | `Z` | 53 | `5` |
| 6 | `S` | 22 | `J` | 38 | `x̄` | 54 | `6` |
| 7 | `T` | 23 | `→` | 39 | `⇄` | 55 | `7` |
| 8 | `%` | 24 | `²` | 40 | `Σ` | 56 | `8` |
| 9 | `W` | 25 | `ˣ` | 41 | `<` | 57 | `9` |
| 10 | `A` | 26 | `π` | 42 | `!` | 58 | `.` |
| 11 | `B` | 27 | `ŷ` | 43 | `/` | 59 | `-` |
| 12 | `C` | 28 | `Δ` | 44 | `÷` | 60 | `+` |
| 13 | `D` | 29 | `←` | 45 | `↑` | 61 | `*` |
| 14 | `E` | 30 | `e` | 46 | `↓` | 62 | (space) |
| 15 | `I` | 31 | `i` | 47 | `×` | 63 | (space) |

<!-- end printer-text 95c -->

### HP-91

<!-- printer-text 91 -->

| Code | Text | Code | Text | Code | Text | Code | Text |
|---|---|---|---|---|---|---|---|
| 0 | (space) | 16 | `ŷ` | 32 | (space) | 48 | `0` |
| 1 | `x̄` | 17 | `⁻¹` | 33 | `*` | 49 | `1` |
| 2 | `E` | 18 | `π` | 34 | `T` | 50 | `2` |
| 3 | `C` | 19 | `%` | 35 | `Z` | 51 | `3` |
| 4 | `R` | 20 | `⇄` | 36 | `Y` | 52 | `4` |
| 5 | `G` | 21 | `Δ` | 37 | `X` | 53 | `5` |
| 6 | `Σ` | 22 | `M` | 38 | `θ` | 54 | `6` |
| 7 | `!` | 23 | `H` | 39 | `R` | 55 | `7` |
| 8 | `-` | 24 | `P` | 40 | (unknown) | 56 | `8` |
| 9 | `÷` | 25 | `e` | 41 | `A` | 57 | `9` |
| 10 | `×` | 26 | `I` | 42 | (unknown) | 58 | `.` |
| 11 | `+` | 27 | (space) | 43 | `→` | 59 | `-` |
| 12 | `S` | 28 | `↑` | 44 | `ˣ` | 60 | `+` |
| 13 | `N` | 29 | `↓` | 45 | `²` | 61 | `←` |
| 14 | `L` | 30 | `/` | 46 | `√` | 62 | (space) |
| 15 | (space) | 31 | (space) | 47 | (space) | 63 | (unknown) |

<!-- end printer-text 91 -->

### HP-92

<!-- printer-text 92 -->

| Code | Text | Code | Text | Code | Text | Code | Text |
|---|---|---|---|---|---|---|---|
| 0 | (space) | 16 | `Δ` | 32 | (unknown) | 48 | `0` |
| 1 | `Σ` | 17 | `↓` | 33 | `O` | 49 | `1` |
| 2 | `%` | 18 | `↑` | 34 | `K` | 50 | `2` |
| 3 | `N` | 19 | `A` | 35 | `L` | 51 | `3` |
| 4 | `*` | 20 | `ŷ` | 36 | `ˣ` | 52 | `4` |
| 5 | `T` | 21 | `/` | 37 | `M` | 53 | `5` |
| 6 | `Z` | 22 | `⇄` | 38 | `P` | 54 | `6` |
| 7 | `Y` | 23 | `→` | 39 | (unknown) | 55 | `7` |
| 8 | `X` | 24 | `x̄` | 40 | `√` | 56 | `8` |
| 9 | `C` | 25 | `B` | 41 | `R` | 57 | `9` |
| 10 | `E` | 26 | `D` | 42 | `U` | 58 | `.` |
| 11 | `S` | 27 | `F` | 43 | `V` | 59 | `+` |
| 12 | (unknown) | 28 | (unknown) | 44 | (unknown) | 60 | `-` |
| 13 | `n` | 29 | `G` | 45 | `W` | 61 | `←` |
| 14 | `i` | 30 | `H` | 46 | `÷` | 62 | (space) |
| 15 | `e` | 31 | `I` | 47 | `×` | 63 | (unknown) |

<!-- end printer-text 92 -->

### 82143A (HP-41) and HP-10

<!-- printer-text 82143a -->

| Code | Text | Code | Text | Code | Text | Code | Text |
|---|---|---|---|---|---|---|---|
| 0x00 | `◆` | 0x20 | (space) | 0x40 | `@` | 0x60 | `ᵀ` |
| 0x01 | `×` | 0x21 | `!` | 0x41 | `A` | 0x61 | `a` |
| 0x02 | `x̄` | 0x22 | `"` | 0x42 | `B` | 0x62 | `b` |
| 0x03 | `←` | 0x23 | `#` | 0x43 | `C` | 0x63 | `c` |
| 0x04 | `α` | 0x24 | `$` | 0x44 | `D` | 0x64 | `d` |
| 0x05 | `β` | 0x25 | `%` | 0x45 | `E` | 0x65 | `e` |
| 0x06 | `Γ` | 0x26 | `&` | 0x46 | `F` | 0x66 | `f` |
| 0x07 | `↓` | 0x27 | `'` | 0x47 | `G` | 0x67 | `g` |
| 0x08 | `Δ` | 0x28 | `(` | 0x48 | `H` | 0x68 | `h` |
| 0x09 | `σ` | 0x29 | `)` | 0x49 | `I` | 0x69 | `i` |
| 0x0A | `◆` | 0x2A | `*` | 0x4A | `J` | 0x6A | `j` |
| 0x0B | `λ` | 0x2B | `+` | 0x4B | `K` | 0x6B | `k` |
| 0x0C | `μ` | 0x2C | `,` | 0x4C | `L` | 0x6C | `l` |
| 0x0D | `∡` | 0x2D | `-` | 0x4D | `M` | 0x6D | `m` |
| 0x0E | `τ` | 0x2E | `.` | 0x4E | `N` | 0x6E | `n` |
| 0x0F | `Φ` | 0x2F | `/` | 0x4F | `O` | 0x6F | `o` |
| 0x10 | `Θ` | 0x30 | `0` | 0x50 | `P` | 0x70 | `p` |
| 0x11 | `Ω` | 0x31 | `1` | 0x51 | `Q` | 0x71 | `q` |
| 0x12 | `δ` | 0x32 | `2` | 0x52 | `R` | 0x72 | `r` |
| 0x13 | `Å` | 0x33 | `3` | 0x53 | `S` | 0x73 | `s` |
| 0x14 | `å` | 0x34 | `4` | 0x54 | `T` | 0x74 | `t` |
| 0x15 | `Ä` | 0x35 | `5` | 0x55 | `U` | 0x75 | `u` |
| 0x16 | `ä` | 0x36 | `6` | 0x56 | `V` | 0x76 | `v` |
| 0x17 | `Ö` | 0x37 | `7` | 0x57 | `W` | 0x77 | `w` |
| 0x18 | `ö` | 0x38 | `8` | 0x58 | `X` | 0x78 | `x` |
| 0x19 | `Ü` | 0x39 | `9` | 0x59 | `Y` | 0x79 | `y` |
| 0x1A | `ü` | 0x3A | `:` | 0x5A | `Z` | 0x7A | `z` |
| 0x1B | `Æ` | 0x3B | `;` | 0x5B | `[` | 0x7B | `π` |
| 0x1C | `æ` | 0x3C | `<` | 0x5C | `\` | 0x7C | `\|` |
| 0x1D | `≠` | 0x3D | `=` | 0x5D | `]` | 0x7D | `→` |
| 0x1E | `£` | 0x3E | `>` | 0x5E | `↑` | 0x7E | `Σ` |
| 0x1F | `▒` | 0x3F | `?` | 0x5F | `_` | 0x7F | `├` |

<!-- end printer-text 82143a -->
