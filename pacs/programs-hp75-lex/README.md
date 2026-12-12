# HP-75 LEX files

HP's LEX files for the HP-75 as Program Library books. Each `.75` file is the
HP-75 file itself: its 18-byte header (location, length, type, date, name), then
its bytes, as the HP-75 holds it in memory. The Program Library loads one with
Load Program, the HP-75's own `COPY` from a drive put on the loop for the load.

| File | Book | Type, length, date | SHA-256 |
|---|---|---|---|
| HPILCMDS.75 | I/O Utilities (manual 00075-90122, media 00075-13013) | LEX, 1252 bytes, 08/08/86 14:22 | bc512906d22690421e89c1c627e204e31122baa391d75baa898fa4fc9b8fbb75 |
| MCOPY.75 | Mass Media Duplication/Privacy (manual 00075-90158, media 00075-13015) | LEX, 1197 bytes, 01/26/83 15:55 | dfc3c21506c5478f9f1fdcc826f7a8b1d5ebc088e951ff21ff499ace175d447c |
| INSTALL.75 | Mass Media Duplication/Privacy | LEX, 306 bytes, 01/26/83 14:06 | dddce9fd8e850b4b33aab5dffb6a8f2f390d9768f9cbb0c97bd2be6131da300f |

## Source

The HPCC library's two disc copies, `hpcc1.lif` and `hpcc2.lif`, in
`hp75_hpcc.zip` (163,951 bytes, SHA-256
2410c24222d8dc25f50496480223afc45351d65903773b59f5dfd857b679ddce) from J-F Garnier's Emu75 page, https://www.jeffcalc.hp41.eu/emu75/.
Each file is taken from `hpcc2.lif`, its LIF directory entry's length and date
checked against the file's own header. MCOPY and INSTALL are on both discs, the
same bytes apart from the header's first two bytes (the address the file had in
the HP-75 that saved it). HPILCMDS is on `hpcc2.lif` only.

The manuals: I/O Utilities, https://literature.hpcalc.org/items/1081; Mass Media
Duplication/Privacy, https://literature.hpcalc.org/items/1082. The I/O Utilities
book's LEX file is on its magnetic card under any name; HPILCMDS is the name it
circulates under.

Credit: Hewlett-Packard (the files), the HPCC library (the disc copies), and
J-F Garnier's Emu75 page. No terms are stated for these files.
