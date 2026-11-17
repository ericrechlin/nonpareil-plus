# Avigation (HP-67/97 Users' Library Solutions)

- Manual: `pacs/manuals-ul-6797/hp6797-ul-avigation.pdf`, 66 PDF pages,
  SHA-256 `0631d7fcb426e66cefcca8f8b2ae0e92785353244d1b9505a854c2783b2ad1bf`.
- Title as printed (cover): "HEWLETT-PACKARD / HP-67/HP-97 / Users' Library Solutions /
  Avigation" (back cover: "AVIGATION").
- Back cover: "Reorder No. 00097-14002 Printed in U.S.A. 00097-90177". No date or
  revision is printed on the cover or the back cover.
- Book page N is PDF page N + 4. Table of contents on PDF page 4.

Every listing is a transcription of the printed form, read from the scan. All
twelve listings are HP-97 printer tapes on forms headed "97 Program Listing I"
(11 continues on "97 Program Listing II"), so the KEY ENTRY column is the
printer's own mnemonic.

| NN | Title | Book pages (PDF) | Steps | Model | Verification |
|----|-------|------------------|-------|-------|--------------|
| 01 | Great Circle Plotting | 1-4 (5-8) | 53 | 97 | sample problem, page 2 |
| 02 | Rhumb Line Navigation | 5-9 (9-13) | 87 | 97 | sample problem (two legs), page 7 |
| 03 | Great Circle Navigation | 10-13 (14-17) | 77 | 97 | sample problem, page 11 |
| 04 | Position Given Heading, Speed, and Time | 14-17 (18-21) | 77 | 97 | sample problem, page 15 |
| 05 | Line of Sight Distance | 18-22 (22-26) | 68 | 97 | sample problem, page 20 |
| 06 | Position and/or Navigation by Two VOR's | 23-28 (27-32) | 95 | 97 | sample problems 1-2, pages 25-26 |
| 07 | Position by One VOR | 29-33 (33-37) | 80 | 97 | sample problem, page 31 |
| 08 | DME Speed Correction | 34-37 (38-41) | 39 | 97 | sample problem, page 35 |
| 09 | Average Wind Vector | 38-41 (42-45) | 56 | 97 | sample problem, page 39 |
| 10 | Course Correction | 42-47 (46-51) | 83 | 97 | sample problem, page 45 |
| 11 | Time of Sunrise and/or Sunset | 48-53 (52-57) | 116 | 97 | sample problems (sunrise, Dec 25 and Jun 25), page 50 |
| 12 | Azimuth of Sunrise and Sunset | 54-57 (58-61) | 75 | 97 | sample problem (sunset azimuth), page 55 |

Files named with "-" for the title's "/" (`06 Position and-or Navigation by Two
VOR's`, `11 Time of Sunrise and-or Sunset`). Titles are the Program Description
forms' (the table of contents writes 11 as "Time of Sunrise and Sunset").

## Notes

- Display formats. 06 and 08 set DSP 0 in f a, so the book's 26, 289, 23, 174
  and 179 are checked as `26.` etc. Each script comments its reformatting.
- 06 step 068: the tape reads "ST+8" with key code "35-55 06" (checked at 300
  dpi). A printer tape prints both from one program byte, so they cannot both
  be right; ST+8 (35 -55 08) is kept: R7 and R8 hold the two components of the
  flight vector (STO7/STO8 at 057/059, ST+7 at 066, RCL8/RCL7 at 069/070), and
  the book's answers (289, 23) come out with it.
- 10: the SET STATUS n is a handwritten stroke over the ENG line, read as 2.
- 11: the book's example checks sunrise only (E); sunset (f E, label c and
  b) is not exercised by an example.
- 12: step 075 is an R/S after the final RTN, as printed (never reached).
- 05, 09, 10: the scripts also check the display after f A (initialize) that
  the User Instructions give (1.00, 0.00, 0.00).

## Label cards

`labels.cards` holds the card drawn on each program's User Instructions page (PDF pages 7, 12, 16, 20, 25, 31, 36, 40, 44, 50, 55, 60; tools/ul_cards.py, pacs/programs-ul-6797/README.md "The label card"). 12 programs.

Cells marked LOOK in `labels.cards` (small, retouched or ambiguous in the drawing):

- 06: HDG_{10} and DIST_{10} are drawn side by side across the fourth column.
