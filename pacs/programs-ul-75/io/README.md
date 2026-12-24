# HP-75 I/O Utilities: sample programs

- Scan: https://literature.hpcalc.org/community/hp75-ul-io-en.pdf (item
  https://literature.hpcalc.org/items/1081), 60 PDF pages, SHA-256
  `38a0deda15e164ed2fc371373e4d51a0f90741e55cbf1789ebb22d453a354872`.
- "I/O Utilities", manual 00075-90122, media 00075-13013, undated; no author named.
- Book page N is PDF page N + 6. The programs are section VI, "Sample Programs"
  (book pages 21-37). The book calls them demonstrations that will probably have to
  be changed for one's own system.

| NN | Title | File | Lines | Instructions, book page (PDF) | Listing, book page (PDF) |
|----|-------|------|-------|-------------------------------|--------------------------|
| 01 | HP-75 and HP-85 Interface | TALK | 13 | 23 (29) | 25 (31) |
| 02 | Load HP-75 Data to HP-85 Tape | LOAD | 10 | 27 (33) | 29 (35) |
| 03 | HP-75 and Modem Interface | MODEM | 9 | 31 (37) | 33 (39) |
| 04 | Obtain Readings From Multimeter | VMETER | 18 | 35 (41) | 37 (43) |

## What was checked, and what was not

The book has no worked example with results, and there was no HP-85, modem or
HP 3468A to try the programs with. Checked is, on the emulated HP-75 with HPILCMDS
loaded: every line is accepted and listed back as it stands here, and with DOSLINK on
the loop under the device's name each program sends what its lines say (`*.sent`).
Not checked is anything the device would answer: the ENTIO$ half of TALK, MODEM and
VMETER, and the HP-85's side.

## Not as printed

- **MODEM, line 30**: the printed line ends after `'D;`, at the edge of the printer's
  paper, without its closing quote. The quote is ours.
- **VMETER, line 30**: printed `INPUT 'RANGE CODE: ',R$`, with a comma. The HP-75
  refuses it ("; expected"); it is a semicolon here, as in the other INPUT lines.
- **LOAD, line 90**: the character before `8X` is printed unclearly and may be a
  semicolon. It is a colon here: the instructions (page 27) name the device ":8X".
- **VMETER, line 90**: printed `to` in small letters; the HP-75 lists it as `TO`.
- The lines are spaced as the HP-75 lists them (`# 1`, ` ; `), and the comments the
  book prints beside the listings are left out; they are not part of the programs.

TALK's instructions (page 23) say a message that begins with "/" stops the programs.
Both listings test for "\". The listings are kept.

## The HP-85's programs

TALK and LOAD have a partner that runs on an HP-85 at the same time. As printed
(pages 25 and 29):

```
10 DIM A$[256]                        10 DIM A$[512]
20 ENTER 9;A$                         20 CREATE "FILE",2
30 DISP USING 130 ;A$                 30 ASSIGN #1 TO "FILE"
40 IF A$[1,1]="*" THEN 70             40 ENTER 9;A$
50 IF A$[1,1]="\" THEN END           50 PRINT #1;A$
60 GOTO 20                            60 ASSIGN #1 TO *
70 DISP "Message : ";                 70 END
80 INPUT A$
90 OUTPUT 9;A$
100 IF A$[1,1]="*" THEN 20
110 IF A$[1,1]="\" THEN END
120 GOTO 70
130 IMAGE "HP-75-->HP-85 :",K
140 END
```
