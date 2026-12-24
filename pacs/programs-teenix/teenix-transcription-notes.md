# Teenix transcription notes

Notes for Teenix (https://www.teenix.org/). Each item is a place where a program-memory dump
in one of Teenix's application-book archives differs from HP's printed listing. The dumps were decoded and
read back through the emulated calculator's own program display (`tools/teenix_books.py`); the book pages
were read from the scans at literature.hpcalc.org, and each difference was confirmed on the page image.
The book's code is the right one in every case: the program logic needs it, and the book's published
examples give the printed results only with it.

In this repository the dump-faithful listing is kept (as provenance, and for the CTest that regenerates
every listing from the archive), with a header saying not to load it; the program to load is
`<name>-book.txt`, which restores HP's printed step(s) and carries the book's examples.

| Archive, member | Book, page | Step | HP prints | Teenix's dump | Effect |
| --- | --- | ---: | --- | --- | --- |
| `HP33apps.zip`, `01 Plotting Graphing.pgf` | HP-33E Applications 00033-90024 (Feb 1978), page 8; the same in HP-33E/33C Applications 00033-90067 (May 1979), page 8 | 16 | RCL 4 (`24 4`) | the digit 4 (`4`) | y = 40 - g t²/2 instead of v t sin θ - g t²/2: every y in the example is wrong (book 2.19, 3.78, ...; dump 39.69, 38.78, ...) |
| `HP38mark.zip`, `01 Simple Moving Average 1.pgf` | HP-37E & HP-38E/38C Marketing and Forecasting Applications 00038-90049 (May 1979), pages 6-7 | 36 | ÷ (`71`) | + (`51`) | the sum of the elements is added to, not divided by, m |
| (same) | (same; the note on page 7 sets step 38 to STO m, i.e. STO .2 for 12 elements) | 38 | STO m* (`21 m*`) | STO 0 (`21 0`) | the result is stored over m (R0) |
| `HP38pfin.zip`, `05 Bond Purchased.pgf` | HP-38E/38C Personal Finance Applications 00038-90052 Rev. B (Jan 1982), page 20 | 39 | RCL 0 (`22 0`) | the digit 0 (`0`) | ΔDAYS gets the date 0 instead of the settlement date: the example stops with Error 8 |
| `HP33surv.zip`, `12 Elevations.pgf` | HP-33E Surveying Applications 00033-90033 (Mar 1978), page 51 | 36 | ÷ (`71`) | − (`41`) | the station of minimum elevation is (−G1 − 2)/R3 instead of (−G1 / 2)/R3: Emin and its station are wrong |
| `HP34math.zip`, `01 Linear Equations.pgf` | HP-34C Mathematics Applications 00034-90032 Rev. C (Jun 1981), page 6 | 59 | ÷ (`71`) | + (`51`) | x_i = det(i) + Det instead of det(i) ÷ Det |
| `HP34stats.zip`, `08 t Statistic.pgf` | HP-34C Statistics Applications 00034-90033 Rev. D (Mar 1982), page 46 | 48 | ÷ (`71`) | − (`41`) | the two-sample t statistic ends in Error 0 |
| `HP34surv.zip`, `04 Bearing Distance Intersections.pgf` | HP-34C Surveying Applications 00034-90034 (Aug 1979), page 29 | 51 | ÷ (`71`) | + (`51`) | the law-of-sines distance is wrong: every bearing-bearing result in example 1 |

Not Teenix errors, recorded so they are not reported as such:
- `HP33apps.zip`, `04 Biorythms.pgf` and `05 Moon Landing.pgf` are the programs as revised in the 1979 edition
  (00033-90067, pages 18 and 23); the 1978 edition prints the earlier versions. The listings name the edition.
- The HP-34C dumps are complete: their 31 registers are 0x00-0x0e and 0x10-0x1f. An early register map of
  ours (0x01-0x1f) made them look as if steps 106-112 were missing; that was our error, not Teenix's.
