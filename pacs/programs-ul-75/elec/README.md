# Electronics (HP-75 Users' Library Solutions)

- Scan: https://literature.hpcalc.org/community/hp75-ul-elec-en.pdf
  (item https://literature.hpcalc.org/items/1076), 84 PDF pages, 24,126,414 bytes,
  SHA-256 `591afee884afc1e2d54948cb76def7ca5a32ca7c86f654244f5fe888989fb8f3`.
- Title as printed (cover): "HP-75 Users' Library Solutions / Electronics".
- Back cover: "00075-90066 Printed in U.S.A.", reorder no. 00075-13008; undated. Every
  listing reads "Revision 11/01/82".
- Book page N is PDF page N + 6. Table of contents on PDF page 5.
- Author, as the table of contents prints it: Gene Head (all eleven programs).
- The book never names the HP-75 files; the names below come from a list of the distributed
  disc's files (00075-12017), matched to the programs by content.

The listings are printed by an HP-75 printer, 35 characters a line; each was
read from the scan by eye and its spacing counted cell by cell on the page image.
In the strings, `CHR$(12)` displays as the micro sign and `CHR$(17)` as the ohm sign.

| NN | Title | File | Author | Lines | Listing book pages (PDF) | Example book pages (PDF) | Verification |
|----|-------|------|--------|-------|--------------------------|--------------------------|--------------|
| 01 | Transistor Amp Evaluation | TAMP | Gene Head | 89 | 6-7 (12-13) | 2-3 (8-9) | sample problem: Beta 30, then a new Beta of 300, all seven answers each |
| 02 | Common Components for 555 & 567 IC's | IC | Gene Head | 105 | 14-16 (20-22) | 9-10 (15-16) | sample problems A (567, 1200 Hz) and B (555, 3300 Hz) |
| 03 | Ohms Law with dBm Conversion | OHMS | Gene Head | 126 | 22-24 (28-30) | 18-19 (24-25) | sample problems A (-13.5 dBm to watts) and B (12 V across 220 ohms) |
| 04 | Impedance Conversion | ZCON | Gene Head | 60 | 29-30 (35-36) | 26 (32) | sample problem: 50 ohms at 36.9 degrees on a 50 ohm line |
| 05 | Smith Chart Conversion | SMITH | Gene Head | 61 | 35-36 (41-42) | 32 (38) | sample problem: VSWR 1.6 |
| 06 | Mismatch | MISMATCH | Gene Head | 43 | 41 (47) | 38 (44) | sample problem: VSWRs 2.43 and 4.56 |
| 07 | dB to % to dB Conversion | DB | Gene Head | 60 | 47-48 (53-54) | 43-44 (49-50) | sample problems A (4.8 dB) and B (45%) |
| 08 | Butterworth Filter Design | BWTF | Gene Head | 96 | 53-54 (59-60) | 50 (56) | sample problem: five-element 10 MHz low pass, 50 ohms, all six displays |
| 09 | Active Filter Design | ACT | Gene Head | 88 | 59-60 (65-66) | 56 (62) | sample problem: 1 KHz high pass, 48 dB/octave, C = .001 uF, all four sections |
| 10 | Low Pass Filter Design | LPF | Gene Head | 61 | 64-65 (70-71) | 62 (68) | sample problem: 1 MHz, 50 ohms |
| 11 | Coil Design | COIL | Gene Head | 53 | 70-71 (76-77) | 67 (73) | sample problem: inductance of a .75" x 1.5" coil of 48 turns |

Every example passes on the emulated HP-75: the book's results, displayed as
its tables show them, except where a note below says the table is wrong.

## Not as printed

None.

## Notes on the book

- **Back cover:** it lists ten titles and leaves out dB to % to dB Conversion, which the
  table of contents lists as program 7.
- **Common Components for 555 & 567 IC's:** sample problem A's table prints
  `Frequency is 1.82KHz`. R(A)=180 ohms and C=4.7 uF, the values the table shows, give
  1.182 KHz, and that is what the program displays.
- **Impedance Conversion:** the solution table prints the prompt as `Characteristic
  impedance =`. The listing prompts `Characterastic Impedance = ` (line 330), and that
  spelling is kept.
- **dB to % to dB Conversion:** sample problem B's table prints the power decrease as
  `-2.59dB`. Line 490 rounds it to three places, so the program displays `- 2.596 dB`.
  The voltage line shows `db` for the increase and `dB` for the decrease (line 500 as
  printed), where the table shows `dB` for both.
- **Butterworth Filter Design:** the solution table shows `Low pass filter [RTN] to VIEW`.
  The program displays `[RTN] to view` (line 670).
- **Active Filter Design:** the solution table spells the prompt `Attneuation`. The
  program displays `Attenuation (12, 24, 36, 48)?`.
- **Low Pass Filter Design:** the solution table prints `C=6.73nfd`. 1/(PI*1E6*50) is
  6.37 nF, and the program displays `C= 6.37 nfd`. The table also spells the prompt
  `Impendance in Ohms?`. The program displays `Impedance in Ohms?`.

No disc copy was available to cross-check: the transcription rests on the
scan, the spacing check and the worked examples.
