# Classic and Woodstock faceplates

Realistic faces for the Classics (HP-35, 35-early, 45, 45-early, 55, 80) and
the Woodstocks (HP-21, 22, 25, 25C, 27, 29C). They follow the HP-10, HP-65 and
HP-67 faces ([faces-0.14](../faces-0.14/README.md)).
The KML keeps the stock scancodes, switch numbering and LED segment chart.

The early-microcode variants and the 25C share their parent's keyboard. They are
in the same directory as the parent and carry their own title. They are drawn
art, not photographs.

| Model | Figure, before (0.15 skin), after (new face; 2 ENTER 3 +) |
|---|---|
| HP-35 | HP-35 |
| HP-45 | HP-45 |
| HP-55 | HP-55 |
| HP-80 | HP-80 |
| HP-21 | HP-21 |
| HP-22 | HP-22 |
| HP-25 (and 25C) | HP-25 |
| HP-27 | HP-27 |
| HP-29C | HP-29C |

## Sources

All of these are HP publications from literature.hpcalc.org/community. The scans
are not bundled.

| What | Source | File (SHA-256) |
|---|---|---|
| HP-35 keyboard, legends, colours | HP-35 Owner's Handbook, colour photograph of the keyboard, PDF page 2 | `hp35-om-en.pdf` (`4e657ce0153744e1bcb5cfb04dc5ddab095322c7e82ed0bdb542472c9d286a94`) |
| HP-45 keyboard, legends | HP-45 Owner's Handbook, Figure 1 "Keyboard Layout", PDF page 12 | `hp45-oh-en.pdf` (`fe785c1865ae49ac14169cf11a5fd565e6e285ae8797055bb6186a9d518b3279`) |
| HP-55 keyboard, legends | HP-55 Owner's Handbook, Figure 1 "Keyboard Layout", PDF page 2 | `hp55-oh-en.pdf` (`9475ee5aa46ef35d6ff93446e8153e038fe18d8317ff71acb4304dab9d83a40d`) |
| HP-80 keyboard, legends | HP-80 Owner's Handbook, Figure 1 "Keyboard Layout", PDF page 13 | `hp80-oh-en.pdf` (`03b42c1fa2d36ccb667647d90ae828772f6f637bde29da91eb6c793084278c8d`) |
| HP-21 keyboard, legends | HP-21 Owner's Handbook, "The HP-21 Scientific Pocket Calculator", PDF page 6 | `hp21-oh-en.pdf` (`6b92c9897bb7970110fb9cf4a9deeeb0f168898d88417314fc91ce01b7cf4507`) |
| HP-22 keyboard, legends | HP-22 Owner's Handbook, "HP-22 Functions and Keyboard Index", PDF page 8 | `hp22-oh-en.pdf` (`2739b693a28ffcf807fba4b8229f65d7e24854ad577a73cfd40660675eac4570`) |
| HP-25/25C keyboard, legends | HP-25 Owner's Handbook, "HP-25 Memory", PDF page 9 | `hp25-oh-en.pdf` (`afa9434c65d685c95fb6b87f0be9b4c759d1e7f3ff13105db10605c31d027de4`) |
| HP-27 keyboard, legends | HP-27 Owner's Handbook, "HP-27 Functions and Keyboard Index", PDF page 8 | `hp27-oh-en.pdf` (`ca7f79331ee1ff5dac1c6415c3dc21ea6c0b12896ff7aff0088aa057fa02fc8d`) |
| HP-29C keyboard, legends | HP-19C/HP-29C Owner's Handbook, PDF page 9 (the left calculator) | `hp19c29c-oh-en.pdf` (`a51a650ddb814d6c9fe1f9c5fb4e13ce8b9f36ed689d4af983f22606c493e0b0`) |
| Classic colours; dimensions 14.7 × 8.1 cm | HP Pocket Calculator Catalog, Spring 1975: HP-55 p. 6, HP-45 p. 8, HP-35 p. 12, HP-80 p. 26 (photographs and "Dimensions") | `hpcatalog-1975spring.pdf` (`7ab503390bf193d398518838dc5c75a670e4a6059b8e77fb3d9c98274dac17d5`) |
| HP-25 and HP-22 colours | HP Pocket Calculator Buyer's Guide, Fall 1975: HP-25 p. 6, HP-22 p. 24 | `hpcatalog-1975fall.pdf` (`ea7f91b5e15a639c1012b38fd4208a388d75ce4efb4766bfc8433d9817614a24`) |
| Woodstock dimensions 130.2 × 68.3 × 30.2 mm; HP-27, 25C photographs | HP Personal Calculator Digest vol. 1: HP-25/25C p. 13, HP-27 p. 15, HP-21 p. 16, HP-22 p. 17 | `hpdigest-vol1.pdf` (`44d9fff1a654e19242e3dcd55ed2d24d24ecdcef8fde216e7d334784867099cd`) |
| HP-29C dimensions 130 × 68 × 30 mm | HP Personal Calculator Digest vol. 3, p. 19 | `hpdigest-vol3.pdf` (`671e194ac892b3c19084a156b68400391afcab160862cb5fbfdca2737d6ab728`) |

## Measurements

The keyboard pages were rendered at 400 dpi (`pdftoppm -r 400`) and measured in
those pixels. Keys were found by connected regions: solid for dark keys, the
outline interior for light keys. The case, display, switches and brand strip
were read on gridded crops. Each face takes HP's published width at 40 px/cm.
Its length follows the figure's proportions, as the HP-65 does.

| Model | Case in the figure (px) | Figure width/length | Published | Face |
|---|---|---|---|---|
| HP-35 (photo) | x 115–1327, y 115–2318 | 0.550 | 8.1 × 14.7 cm (0.551) | 324 × 589 |
| HP-45 | x 422–1228, y 418–1885 | 0.549 | 8.1 × 14.7 (0.551) | 324 × 590 |
| HP-55 | x 328–1302, y 287–2040 | 0.556 | 8.1 × 14.7 (0.551) | 324 × 583 |
| HP-80 | x 381–1191, y 453–1928 | 0.549 | 8.1 × 14.7 (0.551) | 324 × 590 |
| HP-21 | x 388–1234, y 906–2410 | 0.562 | 6.83 × 13.02 (0.525) | 273 × 486 |
| HP-22 | x 250–1259, y 483–2423 | 0.520 | 6.83 × 13.02 (0.525) | 273 × 525 |
| HP-25/25C | x 376–1119, y 890–2248 | 0.547 | 6.83 × 13.02 (0.525) | 273 × 499 |
| HP-27 | x 341–1259, y 624–2323 | 0.540 | 6.83 × 13.02 (0.525) | 273 × 506 |
| HP-29C | x 196–981, y 1716–3149 | 0.548 | 6.8 × 13.0 (0.523) | 272 × 497 |

The Classic figures agree with HP's dimensions within 1 %. Most Woodstock
figures are 3–7 % shorter, relative to their width, than the published 13.02 cm.
The faces keep each figure's layout.

## Legends: an independent check

Two readers transcribed the keyboards, one for the Classics and one for the
Woodstocks. They worked from the handbook scans alone, with the 400 dpi crops and
their own 600 dpi renders. Neither saw the faces, the skins or the repository.
Their files are in [`tests/faces/`](../../../../tests/faces/), unedited apart
from a provenance line. They give each key's cap, cap ink, the legends above it
and on its front (colour and text in reading order), the switches, the
brackets, and anything else printed on the face.

Every text on a face belongs to:
- a key's cap, front or above zone;
- a switch label;
- a bracket heading;
- or the brand line.

Each key's legends must then equal the transcription string for string, colours
included. A legend the face draws that belongs nowhere is a failure. My own
readings of the scans gave the faces. Where they differed from the
transcription, I settled the difference on the scan:
- the HP-55's g key is black-on-blue, not white;
- "H.MS ±" is one gold text with the blue bar under its +;
- the CLEAR heading had to be counted before the key legends.

Deviations, each listed in the spec:
- **HP-55 RAD and GRD** are gold, as in the Spring 1975 photograph. The figure
  prints them grey. This is the only place the transcription is overridden.
- **Legibility (4.5:1):**
  - the HP-35's plate is darkened in the same hue under its white legends;
  - the HP-55's blue legends and blue g key are a little lighter;
  - the Woodstock blue front legends are a darker blue on light keys
    (`blue__light`, read as the same blue);
  - the HP-27 olive is a touch darker.
- **The Woodstock f key's legend is white on gold**, as in the HP-25, 27 and
  29C figures. That pair is below 4.5:1, as on the calculator.
