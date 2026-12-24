#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-2.0-or-later
"""Teenix transcriptions of HP application books -> program loader listings
(pacs/programs-teenix/README.md).

Teenix (https://www.teenix.org/) publishes each book as a ZIP of .pgf files,
one per program: his emulator's dump of the calculator's program memory. The
programs are Hewlett-Packard's; Teenix transcribed them.

.pgf format (as observed): every byte XOR 0x55 gives text lines: "NeWe",
the byte count that follows, the model ("00025", "00029", ...), then one line
per program-memory register: "002" and 14 nibbles separated by "~", least
significant nibble first. The same envelope as his HP-67 .hpp files
(pacs/sources/teenix/README.md).

For each program this tool
  1. decodes the dump into register values (LAYOUT gives the RAM address of each
     dump register per model, established by keying known listings in and reading
     RAM: tests/pgf_tool.c "ram"),
  2. writes them into a freshly powered calculator and reads the program back
     through the calculator's own program display (np-pgf-tool readback): the
     keycodes are what the firmware shows, not a table of ours,
  3. writes a canonical listing (doc/native/program-loader.md) with the
     archive URL and SHA-256, the member name and SHA-256, and the book as
     source: lines; the mnemonics come from Teenix's text listing where the
     archive has one (informational; the keycodes are authoritative),
  4. checks the listing: keyed in with the program loader (CLEAR PRGM first),
     it must leave program memory exactly equal to the dump (np-pgf-tool
     verify).
Trailing steps that only hold the cleared-memory filler are not listed:
CLEAR PRGM refills them, so program memory is identical either way.

    teenix_books.py convert BOOK --archive ZIP --tools build/native \\
        --calculators build/all-calculators --output pacs/programs-teenix/BOOK
"""
import argparse
import hashlib
import io
import re
import subprocess
import sys
import tempfile
import zipfile
from pathlib import Path

ROOT = Path(__file__).resolve().parents[1]

# model code in the .pgf header -> (KML model id, RAM address of each dump
# register in order, steps to read back, cleared-memory filler as read back or
# None, upto). upto: program memory grows with the program, so the program
# display ends after the last step and fewer steps than `steps` is normal.
LAYOUT = {
    '00025': ('25', list(range(0x09, 0x10)), 49, '13 00', False),
    # 29C and 19C: 14 registers, rows in ascending address order, step 1 in the
    # least significant byte of 0x2d (tests/pgf_tool.c "ram" on known steps).
    '00029': ('29c', list(range(0x20, 0x2e)), 98, '74', False),
    '00019': ('19c', list(range(0x20, 0x2e)), 98, '64', False),
    '00033': ('33e', list(range(0x09, 0x10)), 49, '13 00', False),
    # Teenix's 31 registers are 0x00-0x0e, then 0x10-0x1f: program memory runs
    # 0x1e down to 0x10, then 0x0e down to 0x00 (0x0f, a data register, is not
    # in the dump); 0x1f holds the program extent and settings. (de5dc4b7
    # mapped them to 0x01-0x1f, which lost steps 106-112: corrected.)
    '00034': ('34c', list(range(0x00, 0x0f)) + list(range(0x10, 0x20)), 210, None, True),
    # 0x08: step 1 in the top byte, register allocation in the low digits;
    # steps 2-99 from 0x1d down to 0x10
    '00038': ('38e', [0x08] + list(range(0x10, 0x1e)), 99, '25 7 00', True),
}

# Registers in a dump that are not entirely program memory: model code ->
# {address: mask of the digits that are program memory}. The key-in check
# compares only those digits there (and every digit of every other dump
# register), so "exact" stays exact for the program. Established with
# tests/pgf_tool.c "ram" and by keying settings in (pacs/programs-teenix/README.md).
PROGRAM_DIGITS = {
    '00034': {
        # Digits 2-0: program extent (bytes used in the lowest program
        # register, and that register's address). Digits 13-3: calculator
        # settings, not program (digit 3 FIX/SCI/ENG, digits 5-4 the number
        # of display digits, digit 13 set by g B); keying a program in never
        # changes them, and Teenix's dumps often hold zeros there.
        0x1f: 0x00000000000fff,
    },
    '00038': {
        # Digits 13-12: program step 1. Digit 2: how many registers are given
        # to program memory (14 minus the count). Keying a listing in
        # allocates what its steps need; a dump can hold a larger allocation
        # whose extra steps are all the cleared-memory filler (GTO 00), which
        # the listing leaves out. Every other digit is compared.
        0x08: 0xfffffffffff0ff,
    },
}

# Models that store programs exactly like a dump's model, so one dump can be
# read back on each of them (the firmware then shows that model's keycodes):
# the 19C is a 29C with a printer, with the same program encoding but its own
# keyboard. model -> cleared-memory filler as read back on that model.
SAME_PROGRAM_MEMORY = {
    '29c': {'29c': '74', '19c': '64'},
    '19c': {'19c': '64'},
}

BOOKS = {
    'hp19c29c-applications': {
        'archive': 'HP19c29cApps.zip',
        'url': 'https://www.teenix.org/HP19c29cApps.zip',
        'sha256': '96e98029fe79cc86026f383726bbc929bcff0cded3d7725024a2855e93494726',
        'book': 'HP-19C/HP-29C Applications Book',
        'manual': 'https://literature.hpcalc.org/community/hp19c29c-apps-en.pdf (SHA-256 884e8e726558a44a3aad95921b2f6287004ea496e3f674942299336f966d62a7)',
        'models': ['29c', '19c'],
    },
    'hp19c29c-civil': {
        'archive': 'HP19c29cCivil.zip',
        'url': 'https://www.teenix.org/HP19c29cCivil.zip',
        'sha256': '76539046ffbb2e1ee023b1648747380dcb9a8147540fa276a65040a45415e7d4',
        'book': 'HP-19C/HP-29C Solutions: Civil Engineering, 00029-90012',
        'manual': 'https://literature.hpcalc.org/community/hp19c29c-sol-civil.pdf (SHA-256 5783940b48f7ab089d0e0074d04d86f68c50c3e2ba105529c4771b83a4dbc3f7)',
        'models': ['29c', '19c'],
    },
    'hp19c29c-electrical': {
        'archive': 'HP19c29cEE.zip',
        'url': 'https://www.teenix.org/HP19c29cEE.zip',
        'sha256': '117b1a686082a68d3183faadcf0159ed52553622f916fc052edb2f78b1cdacd0',
        'book': 'HP-19C/HP-29C Solutions: Electrical Engineering, 00029-90008',
        'manual': 'https://literature.hpcalc.org/community/hp19c29c-sol-electrical.pdf (SHA-256 183e5b6a40873d42309ab5b38e2cdd7aa01af0dd8b7ddda40df8dadf45577632)',
        'models': ['29c', '19c'],
    },
    'hp19c29c-finance': {
        'archive': 'HP19c29cFinance.zip',
        'url': 'https://www.teenix.org/HP19c29cFinance.zip',
        'sha256': '7019d1e8aed36a10602bff745a90214245b3b574c533702223bbb2748665aac9',
        'book': 'HP-19C/HP-29C Solutions: Finance, 00029-90007',
        'manual': 'https://literature.hpcalc.org/community/hp19c29c-sol-finance.pdf (SHA-256 c8febd8a08afc89f3de1e339f23f35d60ab9a87d25e9f591b250645186b19992)',
        'models': ['29c', '19c'],
    },
    'hp19c29c-games': {
        'archive': 'HP19c29cGames.zip',
        'url': 'https://www.teenix.org/HP19c29cGames.zip',
        'sha256': '304126a15597fe0fd818ea7c27d153d5fa6b439adc116537e37466812929fe26',
        'book': 'HP-19C/HP-29C Solutions: Games, 00029-90010',
        'manual': 'https://literature.hpcalc.org/community/hp19c29c-sol-games.pdf (SHA-256 ff30ec9e089c1867994a43b0b4728e6dc0cb64e2871bb4b76dc578d9ed087cce)',
        'models': ['29c', '19c'],
    },
    'hp19c29c-math': {
        'archive': 'HP19c29cMath.zip',
        'url': 'https://www.teenix.org/HP19c29cMath.zip',
        'sha256': '47fcbec3929c608cad885cf8d1291c214e609811533e0832680ec1589f2431f0',
        'book': 'HP-19C/HP-29C Solutions: Mathematics, 00029-90005',
        'manual': 'https://literature.hpcalc.org/community/hp19c29c-sol-math.pdf (SHA-256 3466c1ffbc71edd6cada272cb21df1456167e0e0d055f325f8f86edea4fd0bcf)',
        'models': ['29c', '19c'],
    },
    'hp19c29c-mechanical': {
        'archive': 'HP19c29cCMecEng.zip',
        'url': 'https://www.teenix.org/HP19c29cCMecEng.zip',
        'sha256': '445fd979b429399e13c1194bfd1b2fe161fc9c86b9f752fbb52cce441e1cfade',
        'book': 'HP-19C/HP-29C Solutions: Mechanical Engineering, 00029-90013',
        'manual': 'https://literature.hpcalc.org/community/hp19c29c-sol-mechanical.pdf (SHA-256 cde32c3fc2706a2f1167e5252615c2ddb628f9adc8fa24a05db60f957caafb27)',
        'models': ['29c', '19c'],
    },
    'hp19c29c-navigation': {
        'archive': 'HP19c29cNav.zip',
        'url': 'https://www.teenix.org/HP19c29cNav.zip',
        'sha256': '95c2fb621e726008cf315c1ab43fd342a8dc732ca7dd4112eb3a757546df0520',
        'book': 'HP-19C/HP-29C Solutions: Navigation, 00029-90011',
        'manual': 'https://literature.hpcalc.org/community/hp19c29c-sol-navigation.pdf (SHA-256 4723401152715a051794c9a150b608e191be27b2cf96dca3a398a991bc8ab3ce)',
        'models': ['29c', '19c'],
    },
    'hp19c29c-statistics': {
        'archive': 'HP19c29cStat.zip',
        'url': 'https://www.teenix.org/HP19c29cStat.zip',
        'sha256': 'f17fd0d9bc5d3bf99798c01fee00a7a90593c256694569b5c621e8ad0e21d130',
        'book': 'HP-19C/HP-29C Solutions: Statistics, 00029-90006',
        'manual': 'https://literature.hpcalc.org/community/hp19c29c-sol-stat.pdf (SHA-256 da5aee150a11700415dcf8158a1a5fc1772b2c0c9cb178736278ebc24feac6ec)',
        'models': ['29c', '19c'],
    },
    'hp19c29c-student-engineering': {
        'archive': 'HP19c29cStEng.zip',
        'url': 'https://www.teenix.org/HP19c29cStEng.zip',
        'sha256': '9bdb342d610ca8595bdb2fba42f0c47a01e4fbffac5970f3f7e1ea39efc1ac43',
        'book': 'HP-19C/HP-29C Solutions: Student Engineering, 00029-90014',
        'manual': 'https://literature.hpcalc.org/community/hp19c29c-sol-student.pdf (SHA-256 3bcc99d0135562c82c24fc67f78fa8adb60ae0303477ec7338d10be17fab372e)',
        'models': ['29c', '19c'],
    },
    'hp25-applications': {
        'archive': 'HP25Programs.zip',
        'url': 'https://www.teenix.org/HP25Programs.zip',
        'sha256': '792eba4f89fd54d02d9f3531b503fb483c4701e1742e36ffcfb8c4263ec70dc4',
        'book': 'HP-25 Applications Programs, 00025-90011 (Teenix cites Rev. C, 8/75)',
        'manual': 'https://literature.hpcalc.org/community/hp25-apps-en.pdf (00025-90011 Rev. E 7/76; SHA-256 37d7c16804aab9ebe8068971297f6fc8f3567089dc1595ae32b79a38ed29513c)',
        'model': '25',
    },
    'hp33e-applications': {
        'archive': 'HP33apps.zip',
        'url': 'https://www.teenix.org/HP33apps.zip',
        'sha256': '29f4d38af40e19db77f96b060cdcc98a4cc730711a960fd16fee90ba29847721',
        'book': 'HP-33E Applications, 00033-90024 (February 1978); also printed as HP-33E/33C Applications, 00033-90067 (May 1979)',
        'manual': 'https://literature.hpcalc.org/community/hp33e-apps-en.pdf (SHA-256 aa37e919429249fea1d9ddbe47dcd328a4cd9760c4318eb7895e4fb54d2f94d0); https://literature.hpcalc.org/community/hp33e33c-apps-en.pdf (SHA-256 6d9b5564cdb5394fed8c51ee94f35a46eeed29def7a2d7d5b583bbf3985c3a11)',
    },
    'hp33e-mathematics': {
        'archive': 'HP33math.zip',
        'url': 'https://www.teenix.org/HP33math.zip',
        'sha256': 'fdbc5c7caab6de9fa5fde0bc0554215e8467d77acfb91444563a2bfd74e4bc9a',
        'book': 'HP-33E Mathematics Applications, 00033-90030 (February 1978)',
        'manual': 'https://literature.hpcalc.org/community/hp33e-math-en.pdf (SHA-256 955a9525b763123ca33d87d3a26e79d3b3aa4bfc98ff296c273c5f099e7db3e0)',
    },
    'hp33e-statistics': {
        'archive': 'HP33stat.zip',
        'url': 'https://www.teenix.org/HP33stat.zip',
        'sha256': '31fb452330f700c94bdd2823c4b328f84c20f2489e93b6269495b7186907968d',
        'book': 'HP-33E Statistics Applications, 00033-90031 (February 1978)',
        'manual': 'https://literature.hpcalc.org/community/hp33e-stat-en.pdf (SHA-256 2ff1407d4a7cd22636d9b47d33d189fe04be9abb3709e9969ea2223e438c5ae2)',
    },
    'hp33e-student-engineering': {
        'archive': 'HP33seng.zip',
        'url': 'https://www.teenix.org/HP33seng.zip',
        'sha256': '8843017cf2b62bfc035a9235cc4a5e8a60dd19e5c1f8856bea4518f8031d6ba1',
        'book': 'HP-33E Student Engineering Applications, 00033-90032 (April 1978)',
        'manual': 'https://literature.hpcalc.org/community/hp33e-studenteng-en.pdf (SHA-256 d7493f44a90e2657dade7a86aca54ac417f3b288cbc360f0cca2c6568f3235ca)',
    },
    'hp33e-surveying': {
        'archive': 'HP33surv.zip',
        'url': 'https://www.teenix.org/HP33surv.zip',
        'sha256': '7b948c4ca62073d1d210f6435aadf346c8fa3bec8cbf335f7c2dcab50d2e71b8',
        'book': 'HP-33E Surveying Applications, 00033-90033 (March 1978)',
        'manual': 'https://literature.hpcalc.org/community/hp33e-survey-en.pdf (SHA-256 6137e2e7a479449086b1dfc04fd047ca15285e0b7dedbf97f711a02718765ed5)',
    },
    'hp34c-mathematics': {
        'archive': 'HP34math.zip',
        'url': 'https://www.teenix.org/HP34math.zip',
        'sha256': 'b8fb6434211a6675605168592b5b54a0da931af9309f1d66b89b42367e1c2d48',
        'book': 'HP-34C Mathematics Applications, 00034-90032 Rev. C (June 1981)',
        'manual': 'https://literature.hpcalc.org/community/hp34c-math-en.pdf (SHA-256 ae53dd58f0ddb51f12bc90a6e9a51d6f325471d603d025a88c619b9901dd4854)',
    },
    'hp34c-statistics': {
        'archive': 'HP34stats.zip',
        'url': 'https://www.teenix.org/HP34stats.zip',
        'sha256': 'b328585d0264640186aeca9f68d48d6fe1c93a3d927d8b2bedd24b950ac12cbd',
        'book': 'HP-34C Statistics Applications, 00034-90033 Rev. D (March 1982)',
        'manual': 'https://literature.hpcalc.org/community/hp34c-stat-en.pdf (SHA-256 58d50957485c2bb276963d3176bc5fe043eb77270a0f6926e4848a67da5e4d98)',
    },
    'hp34c-surveying': {
        'archive': 'HP34surv.zip',
        'url': 'https://www.teenix.org/HP34surv.zip',
        'sha256': 'c2fd7413e1b42d03df511b6ad33499abb814b981f598abe47d1d28bb250b26b5',
        'book': 'HP-34C Surveying Applications, 00034-90034 (August 1979)',
        'manual': 'https://literature.hpcalc.org/community/hp34c-survey-en.pdf (SHA-256 1965a2c6a338a05ddccd868e2e93b2ecafbf07fa9d5410e55a11b1f693360687)',
    },
    'hp38e-lending': {
        'archive': 'HP38lend.zip',
        'url': 'https://www.teenix.org/HP38lend.zip',
        'sha256': '4e90b893cba5642f2770d3848d444242ce6fa62d8611a11f7903ae838f78dfdc',
        'book': 'HP-37E & HP-38E/38C Lending, Savings and Leasing Applications, 00038-90025 Rev. D (September 1979)',
        'manual': 'https://literature.hpcalc.org/community/hp37e38e-lending-en.pdf (SHA-256 e8a631a1c848b54e23417fdd70a962055abd197bf35025d36421a084d4545924)',
    },
    'hp38e-marketing': {
        'archive': 'HP38mark.zip',
        'url': 'https://www.teenix.org/HP38mark.zip',
        'sha256': '8d51fe59ae3d6cc48eb4f119fbb274f7edb437f84e46de75a6cf4551be385ba2',
        'book': 'HP-37E & HP-38E/38C Marketing and Forecasting Applications, 00038-90049 (May 1979)',
        'manual': 'https://literature.hpcalc.org/community/hp37e38e38c-marketing-en.pdf (SHA-256 f49804aa9f5c715300c019eaf100193a0281380b0f3e8e84cb4341e41af737c5)',
    },
    'hp38e-personal-finance': {
        'archive': 'HP38pfin.zip',
        'url': 'https://www.teenix.org/HP38pfin.zip',
        'sha256': '2589220e3368ce49e2613893dd91c804e46337a27a71be715428a61e2a425c1d',
        'book': 'HP-38E/38C Personal Finance Applications, 00038-90052 Rev. B (January 1982)',
        'manual': 'https://literature.hpcalc.org/community/hp38e38c-finance-en.pdf (SHA-256 5991d811d6bd34cd6da8c146a50f63b51a21a8d2c611719d83e2c6bb666d934a)',
    },
    'hp38e-real-estate': {
        'archive': 'HP33re12.zip',
        'url': 'https://www.teenix.org/HP33re12.zip',
        'sha256': 'db727e5ce661c990a4b72852d00efe06daa27ed1aa95e18358c171043db32660',
        'book': 'HP-37E & HP-38E/38C Real Estate Applications, 00038-90024 Rev. C (September 1979), programs 11-14, and Real Estate II Applications, 00038-90051 Rev. B (June 1981), programs 21-22; Teenix names the archive HP33re12 but its dumps are HP-38E program memory',
        'manual': 'https://literature.hpcalc.org/community/hp37e38e-realestate-en.pdf (SHA-256 626453102aadc3b08442a9966b518b9bd084f8bdf6e72cb42bfa485dfaed1f0e); https://literature.hpcalc.org/community/hp37e38e-realestate2-en.pdf (SHA-256 ba501757ab2028adefb7bb3a7ea0b2d909759204145933a048aa118bf5e0b7ff)',
    },
}


# Program titles where Teenix's text listing differs from the HP book's heading:
# (book, program file stem) -> (title as printed in the book, where).
TITLE_FIXES = {
    ('hp25-applications', 'HP25-AP15'): ('Periodic Savings: Payment, Future Value, Number of Periods', 'book page 44 (PDF 48) heading'),
    ('hp25-applications', 'HP25-AP16'): ('Discounted Cash Flow: Net Present Value, Internal Rate of Return', 'book page 46 (PDF 50) heading'),
    ('hp25-applications', 'HP25-AP51'): ('Triangle Solutions and Areas: a, A, C', 'book page 149 (PDF 153) heading "TRIANGLE SOLUTION a, A, C"'),
}


# Steps where Teenix's dump differs from HP's printed listing and the printed
# steps give the book's published results (checked on the page images and by
# running the examples). (book, program stem) -> (dump model, edits, note).
# An edit is ('replace', step, codes) or ('insert_after', step, [codes, ...]),
# in the dump model's keycodes, applied to its readback; the corrected listing
# is keyed in, and the resulting program memory is used for every target model.
CORRECTIONS = {
    ('hp19c29c-navigation', '10 Rhumb Line Nav'): ('29c', [('insert_after', 86, ['15 12', '15 13 06'])],
        'HP\'s listing (book page 33, PDF 37) has 87 RTN and 88 *LBL6 after 86 RCL6; Teenix\'s dump lacks both '
        '(its GSB 6 at step 66 had no label), and the printed courses 274.79 and 10.73 need them'),
    ('hp19c29c-statistics', '08 Parabolic Curve Fit'): ('29c', [('replace', 40, '23 41 09')],
        'HP\'s listing (book page 25, PDF 29) has step 40 ST-9 (STO- 9, 23 41 09); Teenix\'s dump has STO 9 (23 09), '
        'and the printed a2, a1, a0 and y(4) need STO- 9'),
    ('hp19c29c-civil', '03 Annular Sections'): ('29c', [('replace', 21, '06')],
        'HP\'s listing (book page 9, PDF 13) has steps 19-23 pi x 6 4 / (pi(do^4-di^4)/64); Teenix\'s dump has 5 at step 21, '
        'and the printed I = 16.15 for do = 4.5, di = 3 needs 6'),
    ('hp19c29c-electrical', '01 Resistive Reactive Circuit'): ('29c', [('replace', 3, '14 63')],
        'HP\'s listing (book page 4, PDF 8) has step 03 sqrt(x) (14 63) for f = 1/(2 pi sqrt(LC)); Teenix\'s dump has x^2 (15 63), '
        'and the printed 125.82+03 needs sqrt(x); the Student Engineering book\'s copy of this program has 14 63'),
    ('hp19c29c-applications', '01 Quadratic Equation'): ('29c', [('replace', 17, '13 00'), ('replace', 30, '15 13 00')],
        'HP\'s listing (book page 7, PDF 9) has 17 GTO0 and 30 *LBL0 (read at 600 dpi); Teenix\'s dump uses label 8 instead. '
        'Label 0 and label 8 are used nowhere else, so this changes no result; the listing follows HP\'s'),
    ('hp19c29c-applications', '10 Queen Board'): ('29c', [('replace', 79, '13 09')],
        'HP\'s listing (book page 53, PDF 55) has step 79 GTO9; Teenix\'s dump has GTO 5, and the program has no label 5. '
        'The step is never reached in play (every board square simulated), so this changes no result; the listing follows HP\'s. '
        'GTO 9 may itself be a misprint (steps 82-83 suggest GTO 6)'),
    ('hp19c29c-applications', '21 Isotope Decay'): ('29c', [('replace', 2, '23 00')],
        'HP\'s listing (book page 95, PDF 97) has 01 *LBL0, 02 STO0, 03 RCLi: R0 is the index register; Teenix\'s dump has STO 8, '
        'and selecting a stored half-life by isotope number then gives an error'),
    ('hp19c29c-applications', '23 Curve Fitting'): ('29c', [('replace', 21, '12 09')],
        'HP\'s listing (book page 104, PDF 106) calls the determinant routine LBL 9 after loading four values at steps 17-21, '
        'as at 23-27 and 34-38; step 21\'s digit is faint on the scan. Teenix\'s dump has GSB 3 (the r^2 routine), with which '
        'all four published curve fits fail; with GSB 9 all 20 published values are reproduced'),
    ('hp19c29c-mechanical', '07 Isentropic Flow'): ('29c', [('replace', 53, '13 00')],
        'HP\'s listing (book page 26, PDF 30) has step 53 GTO0 (the printer\'s slashed zero, read at 600 dpi); Teenix\'s dump has '
        'GTO 8 and the program has no label 8, so example 2 stops with Error where the book prints M = 2.11'),
    ('hp19c29c-finance', '01 Direct Reduction 29C'): ('29c', [('insert_after', n, ['74']) for n in (23, 41, 46, 56, 61, 65, 69, 70, 71)],
        'HP prints only the 19C listing (book page 4, PDF 8), with the footnote "When using the HP-29C R/S must be used in the '
        'place of PRTX and SPC should be deleted"; Teenix\'s 29C dump deletes the nine PRTX steps (book 25, 44, 51, 62, 68, '
        '73, 79, 81, 83) as well, so GSB 0 runs to the end without stopping. R/S is put back in their places'),
    ('hp19c29c-finance', '02 Internal Rate of Return'): ('29c', [('replace', 35, '23 00')],
        'HP\'s listing (book page 7, PDF 11) has step 35 STO0 (the printer\'s slashed zero), resetting the index register; '
        'Teenix\'s dump has STO 8, and the second pass then divides by zero (Error where the book prints 4.23)'),
    ('hp19c29c-finance', '09 Real Estate'): ('29c', [('replace', 48, '23 51 06'), ('delete', 49, None)],
        'HP\'s listing (book page 32, PDF 36) has step 48 ST+6; Teenix\'s dump has RCL 6, + (one step longer), which adds '
        'the inflation term of the book\'s formula (page 30) but not the printed program\'s gross return 26.37 (it gives 58.67). '
        'The listing follows HP\'s printed program'),
    ('hp19c29c-finance', '10 Break Even Analysis'): ('29c', [('insert_after', 47, ['71'])],
        'HP\'s listing (book page 35, PDF 39) is cut off after step 47: its right-hand column holds only the note "*** M". '
        'Steps 44-47 repeat 31-34, which continue with step 35 ÷; Teenix\'s dump stops at 47 as printed. With 48 ÷ the program '
        'gives the book\'s M = 0.75 (without it, 20000000.00)'),
    ('hp19c29c-games', '04 Roulette'): ('29c', [('replace', 54, '51')],
        'HP\'s listing has step 54 + in the random-number routine (RCL7 pi + x^2 FRC); Teenix\'s dump has x, which keeps a '
        'zero seed at zero, so every spin shows 0.00'),
    ('hp19c29c-games', '07 Black Jack'): ('29c', [('replace', 39, '24 06')],
        'HP\'s listing has step 39 RCL6 (the bet); Teenix\'s dump has RCL 5, so the bankroll moves by the player\'s total '
        'instead of the bet (65.00 printed, 68.00 shown)'),
}


def apply_edits(codes, edits):
    out = list(codes)
    for op, step, value in sorted(edits, key=lambda e: -e[1]):
        if op == 'replace':
            out[step - 1] = value
        elif op == 'delete':
            del out[step - 1]
        elif op == 'insert_after':
            out[step:step] = list(value)
        else:
            raise ValueError(op)
    return out


def corrected_registers(tool, calculators, model, addresses, codes):
    """Key the corrected steps into a cleared calculator and return its program registers."""
    with tempfile.TemporaryDirectory() as tmp:
        listing = Path(tmp) / 'corrected.txt'
        listing.write_text(f'model: {model}\n' + ''.join(f'{i:02d}  -  {c}\n' for i, c in enumerate(codes, 1)))
        ram = run([tool, 'ram', calculators, model, str(listing)])
        if ram.returncode:
            raise SystemExit(f'corrected listing did not load: {ram.stdout} {ram.stderr}')
        values = dict(l.split() for l in ram.stdout.splitlines() if l.strip())
        return [values[f'{a:03x}'] for a in addresses]


# Notes written into a generated listing as comments (book, program file
# stem) -> lines: which edition a program follows, and where Teenix's dump
# differs from HP's printed listing. A listing whose dump differs is kept,
# faithful to the dump, as provenance and for --check; the program to load is
# the hand-made "<stem>-book.txt" typed from HP's page
# (pacs/programs-teenix/teenix-transcription-notes.md).
LISTING_NOTES = {
    ('hp33e-surveying', '12 Elevations'): [
        'NOT the program as HP printed it: step 36 here is - (41, Teenix\'s dump); HP prints ÷ (71),',
        'book page 51. Load "12 Elevations-book.txt" instead.'],
    ('hp34c-mathematics', '01 Linear Equations'): [
        'NOT the program as HP printed it: step 59 here is + (51, Teenix\'s dump); HP prints ÷ (71),',
        'book page 6. Load "01 Linear Equations-book.txt" instead.'],
    ('hp34c-statistics', '08 t Statistic'): [
        'NOT the program as HP printed it: step 48 here is - (41, Teenix\'s dump); HP prints ÷ (71),',
        'book page 46. Load "08 t Statistic-book.txt" instead.'],
    ('hp34c-surveying', '04 Bearing Distance Intersections'): [
        'NOT the program as HP printed it: step 51 here is + (51, Teenix\'s dump); HP prints ÷ (71),',
        'book page 29. Load "04 Bearing Distance Intersections-book.txt" instead.'],
    ('hp33e-applications', '01 Plotting Graphing'): [
        'NOT the program as HP printed it: step 16 here is the digit 4 (Teenix\'s dump); HP prints RCL 4 (24 4),',
        'book page 8 of both editions. Load "01 Plotting Graphing-book.txt" instead.'],
    ('hp33e-applications', '04 Biorythms'): [
        'The program as revised in HP-33E/33C Applications, 00033-90067 (May 1979), page 18: the 1978 edition',
        '(00033-90024) has R/S at step 23 and g RTN at step 48.'],
    ('hp33e-applications', '05 Moon Landing'): [
        'The program as revised in HP-33E/33C Applications, 00033-90067 (May 1979), page 23: the 1978 edition',
        '(00033-90024) has f x<=y, GTO 34, R-down at steps 15-17.'],
    ('hp38e-marketing', '01 Simple Moving Average 1'): [
        'NOT the program as HP printed it: Teenix\'s dump has + (51) at step 36 and STO 0 at step 38; HP prints',
        '÷ (71) and STO m (STO .2 for 12 elements), book pages 6-7. Load "01 Simple Moving Average 1-book.txt" instead.'],
    ('hp38e-personal-finance', '05 Bond Purchased'): [
        'NOT the program as HP printed it: step 39 here is the digit 0 (Teenix\'s dump); HP prints RCL 0 (22 0),',
        'book page 20. Load "05 Bond Purchased-book.txt" instead.'],
}


def sha(data):
    return hashlib.sha256(data).hexdigest()


def decode_pgf(data):
    """(model code, [register hex values]) from .pgf bytes; ValueError if malformed."""
    text = bytes(b ^ 0x55 for b in data).decode('latin-1')
    lines = text.replace('\r\n', '\n').replace('\r', '\n').split('\n')
    if len(lines) < 4 or lines[0] != 'NeWe':
        raise ValueError('not a NeWe .pgf envelope')
    if int(lines[1]) != len(data) - len(lines[0]) - len(lines[1]) - 2:
        raise ValueError(f'length field {lines[1]} does not match the file')
    model = lines[2]
    regs = []
    for line in lines[3:]:
        if not line:
            continue
        if not line.startswith('002'):
            raise ValueError(f'unexpected register line {line!r}')
        nibbles = [int(t) for t in line[3:].rstrip('~').split('~')]
        if len(nibbles) != 14 or any(not 0 <= n < 16 for n in nibbles):
            raise ValueError(f'register line {line!r} is not 14 nibbles')
        regs.append(''.join('%x' % n for n in reversed(nibbles)))
    return model, regs


def teenix_mnemonics(text):
    """{step: mnemonic} from a Teenix text listing ("12. RCL 1")."""
    out = {}
    for line in text.splitlines():
        m = re.match(r'\s*(\d+)\.\s+(.*?)\s*$', line)
        if m:
            out[int(m.group(1))] = m.group(2)
    return out


def run(cmd):
    return subprocess.run(cmd, capture_output=True, text=True)


def convert(book, archive, tools, calculators, output):
    spec = BOOKS[book]
    data = Path(archive).read_bytes()
    digest = sha(data)
    if spec['sha256'] != digest:
        raise SystemExit(f'{archive}: SHA-256 {digest} is not the pinned {spec["sha256"]}')
    zf = zipfile.ZipFile(io.BytesIO(data))
    members = sorted(n for n in zf.namelist() if n.lower().endswith('.pgf'))
    output = Path(output)
    output.mkdir(parents=True, exist_ok=True)
    tool = str(Path(tools) / 'np-pgf-tool')
    results = []
    for member in members:
        raw = zf.read(member)
        model_code, regs = decode_pgf(raw)
        dump_model, addresses, steps, dump_filler, upto = LAYOUT[model_code]
        if len(regs) != len(addresses):
            raise SystemExit(f'{member}: {len(regs)} registers, expected {len(addresses)}')
        stem = Path(member).stem
        correction = CORRECTIONS.get((book, stem))
        note = None
        if correction:
            fix_model, edits, why = correction
            if fix_model != dump_model:
                raise SystemExit(f'{member}: correction is for {fix_model}, dump is {dump_model}')
            with tempfile.TemporaryDirectory() as tmp:
                regfile = Path(tmp) / 'regs'
                regfile.write_text(''.join(f'{a:03x} {v}\n' for a, v in zip(addresses, regs)))
                rb = run([tool, 'readback', calculators, dump_model, str(regfile), str(steps)] + (['upto'] if upto else []))
            codes = [l.split(None, 1)[1].strip() for l in rb.stdout.splitlines() if l.strip()]
            while dump_filler and codes and codes[-1] == dump_filler:
                codes.pop()
            fixed = apply_edits(codes, edits)
            regs = corrected_registers(tool, calculators, dump_model, addresses, fixed)
            note = [f'# Corrected from HP\'s printed listing: {why}.',
                    f'# Edits to Teenix\'s dump ({dump_model} keycodes): ' + '; '.join(
                        (f'{op} {step}' if v is None else f'{op} {step}: {v if isinstance(v, str) else " / ".join(v)}')
                        for op, step, v in edits) + '.',
                    '# Verified below against the corrected program memory, not the original dump.']
        # A book with 'models' is read back on each of them (subfolder per model).
        targets = [(dump_model, dump_filler, output)]
        if spec.get('models'):
            fillers = SAME_PROGRAM_MEMORY.get(dump_model, {dump_model: dump_filler})
            targets = [(m, fillers[m], output / m) for m in spec['models'] if m in fillers]
        for model, filler, out_dir in targets:
            out_dir.mkdir(parents=True, exist_ok=True)
            results.append(convert_one(spec, book, digest, zf, member, raw, stem, regs, addresses, steps,
                                       model, filler, upto, tool, calculators, out_dir,
                                       program_digits=PROGRAM_DIGITS.get(model_code, {}), note=note))
    bad = [r for r in results if not r[2]]
    fixed = sum(1 for (b, _stem) in CORRECTIONS if b == book)
    print(f'{book}: {len(results)} listings, {len(results) - len(bad)} keyed in to the exact dump'
          f'{f" ({fixed} program(s) as corrected from the printed listing)" if fixed else ""}, {len(bad)} failed')
    return 1 if bad else 0


def convert_one(spec, book, digest, zf, member, raw, stem, regs, addresses, steps, model, filler, upto,
                tool, calculators, output, program_digits={}, note=None):
    if True:
        with tempfile.TemporaryDirectory() as tmp:
            regfile = Path(tmp) / 'regs'
            regfile.write_text(''.join(f'{a:03x} {v}\n' for a, v in zip(addresses, regs)))
            rb = run([tool, 'readback', calculators, model, str(regfile), str(steps)] + (['upto'] if upto else []))
            if rb.returncode:
                raise SystemExit(f'{member}: readback failed: {rb.stderr.strip()}')
            shown = [l.split(None, 1) for l in rb.stdout.splitlines() if l.strip()]
            codes = [c[1].strip() if len(c) > 1 else '' for c in shown]
            while filler and codes and codes[-1] == filler:
                codes.pop()
            txt_name = member[:-4] + '.txt'
            mnem = teenix_mnemonics(zf.read(txt_name).decode('latin-1')) if txt_name in zf.namelist() else {}
            title = ''
            if txt_name in zf.namelist():
                heads = [l[2:].strip() for l in zf.read(txt_name).decode('latin-1').splitlines() if l.startswith('//')]
                title = heads[0] if heads else ''
            fix = TITLE_FIXES.get((book, stem))
            title_note = []
            if fix:
                title_note = [f'# title from the HP book ({fix[1]}); Teenix\'s listing says "{title}"']
                title = fix[0]
            if not title:
                # No text listing: the member name, without its program number.
                title = re.sub(r'^\d+\s+', '', stem)
            listing = [f'model: {model}',
                       f'title: {title}',
                       f'source: {spec["book"]}; the program is Hewlett-Packard\'s, transcribed by Teenix',
                       f'source: {spec["url"]} (SHA-256 {digest})',
                       f'source: member {member} (SHA-256 {sha(raw)}), decoded by tools/teenix_books.py and read back through the {model} program display',
                       *title_note,
                       *(note or []),
                       *[f'# {n}' for n in LISTING_NOTES.get((book, stem), [])],
                       '']
            for i, c in enumerate(codes, 1):
                listing.append(f'{i:02d}  {mnem.get(i, ""):<14}  {c}')
            out = output / f'{stem}.txt'
            out.write_text('\n'.join(listing) + '\n')
            # The key-in check compares program digits only (PROGRAM_DIGITS).
            maskfile = Path(tmp) / 'program-regs'
            maskfile.write_text(''.join(f'{a:03x} {v}' + (f' {program_digits[a]:014x}' if a in program_digits else '') + '\n'
                                        for a, v in zip(addresses, regs)))
            check = run([tool, 'verify', calculators, model, str(out), str(maskfile)])
            result = (f'{model}/{stem}' if spec.get('models') else stem, len(codes), check.returncode == 0,
                      check.stdout.strip() or check.stderr.strip())
            print(f'{result[0]}: {len(codes)} steps; {result[3]}', flush=True)
            return result


def check(book, archive, tools, calculators, committed):
    with tempfile.TemporaryDirectory() as tmp:
        status = convert(book, archive, tools, calculators, tmp)
        new = {str(p.relative_to(tmp)): p.read_text() for p in Path(tmp).rglob('*.txt')}
        # "-example" / " example" listings are hand-made variants with a book's example
        # function keyed in, and "-book" listings restore HP's printed steps where
        # Teenix's dump differs (pacs/programs-teenix/README.md): not conversions.
        old = {str(p.relative_to(committed)): p.read_text() for p in Path(committed).rglob('*.txt')
               if not re.search(r'[ -]example( \d+)?$', p.stem) and not p.stem.endswith('-book')
               and 'verification' not in p.parts}
        differ = sorted(n for n in set(new) | set(old) if new.get(n) != old.get(n))
        for n in differ:
            print(f'FAIL {n}: the committed listing differs from the one regenerated from the archive')
        print(f'{book}: {len(old)} committed listings, {len(differ)} differ from the archive')
        return 1 if status or differ else 0


def main():
    ap = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    sub = ap.add_subparsers(dest='cmd', required=True)
    c = sub.add_parser('convert')
    c.add_argument('book', choices=sorted(BOOKS))
    c.add_argument('--archive', help='default: pacs/sources/teenix-books/<archive>')
    c.add_argument('--tools', required=True)
    c.add_argument('--calculators', required=True)
    c.add_argument('--output', required=True)
    c.add_argument('--check', action='store_true', help='regenerate into a temporary directory and compare with --output')
    a = ap.parse_args()
    archive = a.archive or str(ROOT / 'pacs/sources/teenix-books' / BOOKS[a.book]['archive'])
    if a.check:
        return check(a.book, archive, a.tools, a.calculators, a.output)
    return convert(a.book, archive, a.tools, a.calculators, a.output)


if __name__ == '__main__':
    sys.exit(main())
