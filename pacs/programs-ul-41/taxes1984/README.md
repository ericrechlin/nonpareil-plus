# HP-41 Users' Library Solutions: 1984 Taxes

- Manual: `pacs/manuals-ul-41/hp41-ul-taxes1984-en.pdf`, SHA-256 `abcdc6cc22c51c7bf3e8dd3860f7afcff497dc1330aabeed9c3701c59a297051`
- Title as printed: HP-41 Users' Library Solutions, 1984 Taxes; part number 00041-90543; "Printed in U.S.A. 1/85"; 116 PDF pages (PDF page = book page + 4).
- Every `.txt` is a transcription of the printed 82143A tape; `ul_41.py check taxes1984` reads each back through the emulated ROM (41CX: routine "O" uses GETP),
  compiles it by keying it, and runs the scripts.

| NN | Program | Book pages (PDF) | Listing page | Steps | SIZE | Verified by | Status |
|----|---------|------------------|--------------|-------|------|-------------|--------|
| 01 | FT  Form 1040 | 1-17 (5-21) | 14 (18) | 160 | 029 | sample problem (pp. 4-6) | ok |
| 02 | SA  Schedule A | 18-31 (22-35) | 28 (32) | 120 | 051 | sample problem (pp. 21-22) | ok |
| 03 | SG  Schedule G | 32-45 (36-49) | 42 (46) | 104 | 057 | sample problem (pp. 35-36) | ok, known difference (last four lines) |
| 04 | SW  Schedule W | 46-54 (50-58) | 54 (58) | 57 | 041 | sample problem (pp. 48-49) | ok |
| 05a | T4  1984 tax rate schedules | 56-61 (60-65) | 61 (65) | 133 | 029 | sample problem (p. 58) | ok (368 bytes; the book says 374, see printed error) |
| 05b | T5  1985 tax rate schedules | 56-65 (60-69) | 65 (69) | 142 | 029 | listing readback only | ok; 431 bytes as the book says |
| 06 | SD  Schedule D | 69-83 (73-87) | 82-83 (86-87) | 274 | 048 | sample problem (pp. 72-73) | ok; 651 bytes as the book says |
| 07 | AM  Form 6251 | 89-99 (93-103) | 99 (103) | 181 | 052 | sample problem (pp. 91-92, table ends at LIN4L) | ok; 454 bytes as the book says |
| 08 | O   Common Routines | 104-107 (108-111) | 107 (111) | 121 | (28 data registers) | exercised by every script above | ok; 259 bytes as the book says elsewhere |

T5 has no worked example in the book and the book prints no rate tables, so it has no script; only the ROM readback and the keyed compile check it.

## Printed error

- **T4, steps 103-104** (the filing-status-4 data): the tape prints `.23212` and `12312444`. The description gives 133 steps and 374 bytes, but the printed lines
  compile to 368 bytes. The T5 listing's LBL 04 (steps 108-111) shows the intended form, and with the status-4 numbers as `.23212122` and `1.112312444` the same
  133 steps are 374 bytes, so the tape lost digits on these two lines. The listing is kept as printed; only filing status 4 reads these numbers (the sample uses status 2).

## Known differences (calculator vs book sample)

- **Schedule G sample** (p. 36): the book prints `LIN22= 4016.`, `LIN23= 897.`, `LIN24= 2689.`, `SGTAX= 7601.` (no digit grouping). The calculator shows
  `LIN22= 4,016.`, `LIN23= 896.`, `LIN24= 2,688.`, `SGTAX= 7,600.` (and 7,600. in X). The book's numbers disagree with each other (4,912 - 4016 = 896, and 3 x 897
  is not 2689); every earlier line agrees, and the same tax code gives the Form 1040 sample (TX84T= 8,163. and BLDUE= 184.) and the T4 sample (5,419.) as printed.
  The script expects what the calculator shows.
- **Form 6251 sample** (p. 92): the book prints the last line as `LIN4L: 3,811.`; the program displays `LIN4L= 3,811.` (steps 109-111 call the output routine "X").

## Other differences between the descriptions and the listings

- Schedule W: the description says 60 steps and 161 bytes; the listing is 57 steps and 156 bytes (step numbers are continuous, and the sample problem passes).
- Common Routines: the description says 111 steps and 235 bytes; the listing is 121 steps and 259 bytes, and the program-detail pages of T4, T5 and SD
  all give 259 bytes for it.

## Faint or ambiguous cells (`; LOOK` in the listings)

- SD step 68: `RCL 38` (printed digit faint; the book's register map puts column 9f in register 38 and the sample's LN13F= -8,000. needs it).
- T5 step 31: `.219218333` (the 12th printed column is faint; the program reads three-digit groups).
- AM step 144: `STO 00` (second digit poorly printed; follows 143 `22` as at steps 9, 14, 26).
- O steps 10, 89, 99: `SF 00`, `SF 08`, `CF 08` (faint flag digits; "P" toggles flag 00 as the description says, and flag 08 is tested at step 119).
- O step 16: `"SCHED "` with a trailing space (the tape shows no closing quote; the prompt `SCHED A ?` needs it).
- SA step 65: `43` with a speck under the 3 (agrees with step 74 `RCL 43`); step 114: `STO 18`.
- Numbers of T4/T5 wrapped over two or three printed lines are written joined, as one step.
