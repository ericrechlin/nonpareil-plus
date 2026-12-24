#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-2.0-or-later
"""The Program Library: HP's application books, as Teenix's transcriptions
checked against them (pacs/programs-teenix), packaged for the program loader.

A shipped book is one whose listings are verified and whose published
examples pass (pacs/programs-teenix/README.md); HELD lists any that are not.

    program_library.py stage DEST      write DEST/library.xml and the listings
    program_library.py stage-archive DEST  stage source listings for a memory audit
    program_library.py check           print the manifest's books and programs

The runtime tree (beside the calculators, like the card libraries in cards/):

    programs/library.xml               the manifest (native/program_library.h)
    programs/<book>/[<model>/]<listing>.txt

prepare_models.py stages it and records an inventory (every file's SHA-256)
in models.json as "program_library"; the Windows, Web and Android packagers
call validate() and refuse a missing or stale library."""
import hashlib
import re
import sys
import tarfile
import tempfile
import xml.etree.ElementTree as ET
from pathlib import Path

ROOT = Path(__file__).resolve().parents[1]
SOURCE = ROOT / 'pacs/programs-teenix'
CANONICAL = ROOT / 'pacs/program-listings.tar.gz'
CREDIT = 'HP program; transcribed by Teenix'

# Shipped books: title, HP part number and edition as printed. The
# 19C/29C Applications Book prints no 00029-9xxxx number, only its literature
# number on the back cover; its part number is not guessed.
BOOKS = {
    'hp25-applications': ('HP-25 Applications Programs', '00025-90011',
                          'Rev. E, 7/76 (Teenix transcribed Rev. C, 8/75)'),
    'hp19c29c-applications': ('HP-19C/HP-29C Applications Book', '5955-2111 (literature number on the back cover)',
                              '© 1977'),
    'hp19c29c-civil': ('HP-19C/HP-29C Solutions: Civil Engineering', '00029-90012', '© 1977'),
    'hp19c29c-electrical': ('HP-19C/HP-29C Solutions: Electrical Engineering', '00029-90008', '© 1977'),
    'hp19c29c-finance': ('HP-19C/HP-29C Solutions: Finance', '00029-90007', '© 1977'),
    'hp19c29c-games': ('HP-19C/HP-29C Solutions: Games', '00029-90010', '© 1977'),
    'hp19c29c-math': ('HP-19C/HP-29C Solutions: Mathematics', '00029-90005', '© 1977'),
    'hp19c29c-mechanical': ('HP-19C/HP-29C Solutions: Mechanical Engineering', '00029-90013', '© 1977'),
    'hp19c29c-navigation': ('HP-19C/HP-29C Solutions: Navigation', '00029-90011', '© 1977'),
    'hp19c29c-statistics': ('HP-19C/HP-29C Solutions: Statistics', '00029-90006', '© 1977'),
    'hp19c29c-student-engineering': ('HP-19C/HP-29C Solutions: Student Engineering', '00029-90014', '© 1977'),
    'hp33e-applications': ('HP-33E Applications', '00033-90024',
                           'February 1978; 04 and 05 as revised in 00033-90067 (May 1979)'),
    'hp33e-mathematics': ('HP-33E Mathematics Applications', '00033-90030', 'February 1978'),
    'hp33e-statistics': ('HP-33E Statistics Applications', '00033-90031', 'February 1978'),
    'hp33e-student-engineering': ('HP-33E Student Engineering Applications', '00033-90032', 'April 1978'),
    'hp33e-surveying': ('HP-33E Surveying Applications', '00033-90033', 'March 1978'),
    'hp34c-mathematics': ('HP-34C Mathematics Applications', '00034-90032', 'Rev. C, June 1981'),
    'hp34c-statistics': ('HP-34C Statistics Applications', '00034-90033', 'Rev. D, March 1982'),
    'hp34c-surveying': ('HP-34C Surveying Applications', '00034-90034', 'August 1979'),
    'hp38e-lending': ('HP-37E & HP-38E/38C Lending, Savings and Leasing Applications', '00038-90025',
                      'Rev. D, September 1979'),
    'hp38e-marketing': ('HP-37E & HP-38E/38C Marketing and Forecasting Applications', '00038-90049', 'May 1979'),
    'hp38e-personal-finance': ('HP-38E/38C Personal Finance Applications', '00038-90052', 'Rev. B, January 1982'),
    'hp38e-real-estate': ('HP-37E & HP-38E/38C Real Estate and Real Estate II Applications', '00038-90024; 00038-90051',
                          'Rev. C, September 1979 (programs 11-14); Real Estate II Rev. B, June 1981 (21-22)'),
}
# Community software from the HP Calculator Archive: each book is
# one hpcalc.org item, its listings and example scripts in pacs/programs-hpcalc
# (README.md there: provenance, how each listing was obtained and verified).
# book: (title, item and file, version/date, credit, source URL)
HPCALC = ROOT / 'pacs/programs-hpcalc'
HPCALC_BOOKS = {
    'hp12c-black-scholes': ('HP 12c Black-Scholes', 'hpcalc.org item 9734 (blackscholes12c.zip)',
                            'Peter Carr, Journal of Financial Education, Fall 1988; archive file 2025-09-01',
                            'Peter Carr; packaged by Tony Hutchins', 'https://www.hpcalc.org/details/9734'),
    'hp15c-finance': ('HP 15c CE Finance Pac', 'hpcalc.org item 9733 (finance15c.zip)', '2024-10-12',
                      'author not named', 'https://www.hpcalc.org/details/9733'),
    'hp15c-aviation': ('HP 15c CE Aviation Pac', 'update of hpcalc.org item 9732, supplied by the author',
                       '2026-12-13', 'Geoff Quickfall', 'https://www.hpcalc.org/details/9732'),
    'hp15c-stopwatch': ('HP 15c Stopwatch and Countdown Timer', 'hpcalc.org item 9697 (stopwatch15c.zip)',
                        '1.0, 2025-07-26', 'Pepin Torres', 'https://www.hpcalc.org/details/9697'),
    'hp15c-dsp-windows': ('HP 15c Windowing Function Figures of Merit', 'hpcalc.org item 9698 (dsp_windows.zip)',
                          '1.0, 2025-07-26', 'Pepin Torres', 'https://www.hpcalc.org/details/9698'),
    'hp15c-audio-eq': ('HP 15c CE Audio EQ Cookbook', 'hpcalc.org item 9649 (hp15c-engineering-basics-audio.zip)',
                       '1.0.2, 2024-12-15', 'Pepin Torres', 'https://www.hpcalc.org/details/9649'),
    'hp15c-partial-fractions': ('HP 15c CE Partial Fraction Expansion',
                                'hpcalc.org item 9657 (hp15c-engineering-basics-partfrac.zip)', '1.0, 2024-10-28',
                                "Pepin Torres (after Wayne Scott's PF)", 'https://www.hpcalc.org/details/9657'),
}
# Held: none. Partial Fractions ships on the Max firmware with 19 DIM (i)
# (the Q2, 0.16; pacs/programs-hpcalc/README.md).
HPCALC_HELD = set()

# HP-67/HP-97 Users' Library Solutions books: pacs/programs-ul-6797
# (README.md there: conventions; each book's README: provenance and status),
# transcribed from the literature.hpcalc.org scans. Each program ships twice, as
# printed (67 or 97 key codes) and as the generated twin for the other model.
# book: (title, part number, date as printed, note shown with the book or '')
UL6797 = ROOT / 'pacs/programs-ul-6797'
UL6797_CREDIT = "HP Users' Library program (contributor named on its form); transcribed for Nonpareil"
TAX_NOTE = 'The tax law is that of {year} and long obsolete; the book is kept as part of the Users\' Library.'
UL6797_BOOKS = {
    'teststat': ("HP-67/HP-97 Users' Library Solutions: Test Statistics", '00097-90183', 'Revision B, 12-77', ''),
    'calendars': ("HP-67/HP-97 Users' Library Solutions: Calendars", '00097-90199', 'undated', ''),
    'photo': ("HP-67/HP-97 Users' Library Solutions: Photo Dark Room", '00097-90197', 'Revision C, 3-79', ''),
    'aero': ("HP-67/HP-97 Users' Library Solutions: Aeronautical Engineering", '00097-90211', 'Revision B, 1-78', ''),
    'beams': ("HP-67/HP-97 Users' Library Solutions: Beams and Columns", '00097-90202', 'Revision B, 11-77', ''),
    'aircraft': ("HP-67/HP-97 Users' Library Solutions: Aircraft Operation", '00097-90176', 'undated', ''),
    'highmath': ("HP-67/HP-97 Users' Library Solutions: High-Level Math", '00097-90186', 'Rev. D, 5-78', ''),
    'avigation': ("HP-67/HP-97 Users' Library Solutions: Avigation", '00097-90177', 'undated', ''),
    'anesthesia': ("HP-67/HP-97 Users' Library Solutions: Anesthesia", '00097-90194', 'undated', ''),
    'antennas': ("HP-67/HP-97 Users' Library Solutions: Antennas", '00097-90196', 'Revision D, 4-79', ''),
    'games2': ("HP-67/HP-97 Users' Library Solutions: Games of Chance", '00097-90213', 'Revision C, 1-78', ''),
    'biology': ("HP-67/HP-97 Users' Library Solutions: Biology", '00097-90215', 'Revision B, 3-78', ''),
    'cardiac': ("HP-67/HP-97 Users' Library Solutions: Cardiac", '00097-90193', 'undated', ''),
    'cogo': ("HP-67/HP-97 Users' Library Solutions: COGO-Surveying", '00097-90195', 'Revision C, 7-78', ''),
    'astrology': ("HP-67/HP-97 Users' Library Solutions: Astrology", '00097-90189', 'Revision B, 1-78', ''),
    'chemistry': ("HP-67/HP-97 Users' Library Solutions: Chemistry", '00097-90181', 'undated', ''),
    'butterworth': ("HP-67/HP-97 Users' Library Solutions: Butterworth and Chebyshev Filters", '00097-90178', 'Revision C, 3-79', ''),
    'control': ("HP-67/HP-97 Users' Library Solutions: Control Systems", '00097-90201', 'Revision B, 11-77', ''),
    'energy': ("HP-67/HP-97 Users' Library Solutions: Energy Conservation", '00097-90204', 'undated', ''),
    'earth': ("HP-67/HP-97 Users' Library Solutions: Earth Sciences", '00097-90192', 'Revision B, 2-78', ''),
    'eelab': ("HP-67/HP-97 Users' Library Solutions: EE (Lab)", '00097-90200', 'undated', ''),
    'forestry': ("HP-67/HP-97 Users' Library Solutions: Forestry", '00097-90209', 'Revision B, 3-78', ''),
    'homeconstruct': ("HP-67/HP-97 Users' Library Solutions: Home Construction Estimating", '00097-90208', 'undated', ''),
    'geometry': ("HP-67/HP-97 Users' Library Solutions: Geometry", '00097-90182', 'undated', ''),
    'marketing': ("HP-67/HP-97 Users' Library Solutions: Marketing/Sales", '00097-90207', 'Revision C, 6-78', ''),
    'industrial': ("HP-67/HP-97 Users' Library Solutions: Industrial Engineering", '00097-90210', 'Revision D, 11-78', ''),
    'games': ("HP-67/HP-97 Users' Library Solutions: Games", '00097-90188', 'undated', ''),
    'medical': ("HP-67/HP-97 Users' Library Solutions: Medical Practitioner", '00097-90180', 'Revision C, 4-79', ''),
    'homemanage': ("HP-67/HP-97 Users' Library Solutions: Home Management", '00097-90206', 'undated', ''),
    'optics': ("HP-67/HP-97 Users' Library Solutions: Optics", '00097-90191', 'undated', ''),
    'pulmonary': ("HP-67/HP-97 Users' Library Solutions: Pulmonary", '00097-90212', 'Revision B, 3-78', ''),
    'realestate': ("HP-67/HP-97 Users' Library Solutions: Real Estate Investment", '00097-90187', 'Rev. E, 5-78', ''),
    'physics': ("HP-67/HP-97 Users' Library Solutions: Physics", '00097-90190', 'undated', ''),
    'options': ("HP-67/HP-97 Users' Library Solutions: Options/Technical Stock Analysis", '00097-90184', 'Revision B, 11-77', ''),
    'pmbonds': ("HP-67/HP-97 Users' Library Solutions: Portfolio Management/Bonds and Notes", '00097-90185', 'undated', ''),
    'reliability': ("HP-67/HP-97 Users' Library Solutions: Reliability/QA", '00097-90205', 'Revision C, 10-78', ''),
    'smallbusiness': ("HP-67/HP-97 Users' Library Solutions: Small Business", '00097-90214', 'undated', ''),
    'space': ("HP-67/HP-97 Users' Library Solutions: Space Science", '00097-90203', 'Revision C, 12-78', ''),
    'thermal': ("HP-67/HP-97 Users' Library Solutions: Thermal and Transport Sciences", '00097-90198', 'Revision B, 1-78', ''),
    'taxes': ("HP-67/HP-97 Users' Library Solutions: Taxes", '00097-90179', 'Revision C, 2-78', TAX_NOTE.format(year='1977')),
    'taxes1978': ("HP-67/HP-97 Users' Library Solutions: 1978 Taxes", '00097-90179', 'undated', TAX_NOTE.format(year='1977 and 1978')),
    'taxes1979': ("HP-67/HP-97 Users' Library Solutions: 1979 Taxes", '00097-90179', 'Rev. F, 1-80', TAX_NOTE.format(year='1979')),
}
# Shipped as printed although a published example gives another result; the listing's "# Note:"
# line tells the user, the book README has the evidence.
UL6797_DIFFERS = {
    # After CLX (012), *LBL1 (013) re-enables stack lift on the ROM (HP's dumped
    # microcode; *LBLA CLX *LBL1 2 RTN leaves 0 in Y, without the label 5), so the
    # book's answers for months after February are not reproduced: likely a bug
    # inherited from the HP-65 program (calendars/README.md).
    ('calendars', '05'),
}

# HP-41 Users' Library books: pacs/programs-ul-41 (README.md there: the
# conventions, how each book is checked; each book's README: provenance), the programs as RAW user
# code the program library imports. book: (title, part number, edition as printed, tax note year)
UL41 = ROOT / 'pacs/programs-ul-41'
UL41_CREDIT = "HP Users' Library program (author named in the book); transcribed for Nonpareil"
UL41_FILES = {}
UL41_PRIVATE = {'appliedstat1'}          # the English scan is not public: no source URL
UL41_BOOKS = {
    'antennas': ('Antennas', '00041-90093', '', ''),
    'appliedstat1': ('Applied Statistics I', '00041-90246', '', ''),
    'appliedstat2': ('Applied Statistics II', '00041-90292', '', ''),
    'business': ('Business Stat/Marketing/Sales', '00041-90094', 'Rev. D 4/81', ''),
    'calendars': ('Calendars', '00041-90145', 'Rev. E 5/83', ''),
    'cardiac': ('Cardiac/Pulmonary', '00041-90097', '', ''),
    'chemical': ('Chemical Engineering', '00041-90100', 'Rev. D 5/83', ''),
    'chemistry': ('Chemistry', '00041-90102', 'Rev C 11/83', ''),
    'civil': ('Civil Engineering', '', '', ''),
    'control': ('Control Systems', '00041-90092', 'Rev. B 10/83', ''),
    'electrical': ('Electrical Engineering', '00041-90088', 'Rev. E 1/84', ''),
    'fluid': ('Fluid Dynamics and Hydraulics', '00041-90139', 'Rev. F 1/84', ''),
    'games': ('Games', '00041-90099', 'Rev. C 9/80', ''),
    'games2': ('Games II', '00041-90443', 'Rev. B 6/83', ''),
    'geometry': ('Geometry', '00041-90084', 'Rev. B 6/83', ''),
    'highlevelmath': ('High-Level Math', '00041-90083', 'Rev. D 11/82', ''),
    'homeconst': ('Home Construction Estimating', '00041-90096', 'Rev. B 11/80', ''),
    'hvac': ('Heating, Ventilating & Air Conditioning', '00041-90140', '', ''),
    'lendlease': ('Lend/Lease/Savings', '00041-90086', 'Rev. C 11/80', ''),
    'mechanical': ('Mechanical Engineering', '00041-90090', '', ''),
    'optometry1': ('Optometry I (General)', '00041-90143', 'Rev. B 11/80', ''),
    'optometry2': ('Optometry II (Contact Lens)', '00041-90144', '', ''),
    'physics': ('Physics', '00041-90142', 'Rev. C 5/83', ''),
    'realestate': ('Real Estate', '00041-90136', '', ''),
    'smallbusiness': ('Small Business', '00041-90137', 'Rev. B 10/80', ''),
    'solar': ('Solar Engineering', '00041-90138', 'Rev. D 1/84', ''),
    'structanalysis': ('Structural Analysis', '00041-90384', '', ''),
    'structdesign': ('Structural Design', '00041-90441', '', ''),
    'surveying': ('Surveying', '00041-90141', 'Rev. C 5/83', ''),
    'taxes1979': ('1979 Taxes', '00041-90222', '', '1979'),
    'taxes1980': ('1980 Taxes', '00041-90338', '', '1980'),
    'taxes1981': ('1981 Taxes', '00041-90403', 'Rev. A', '1981'),
    'taxes1982': ('1982 Taxes', '', '', '1982'),
    'taxes1983': ('1983 Taxes', '00041-90455', '2/84', '1983'),
    'taxes1984': ('1984 Taxes', '00041-90543', 'Printed 1/85', '1984'),
    'teststat': ('Test Statistics', '00041-90082', 'Rev B 7/82', ''),
    'time': ('Time Module Solutions I', '00041-90395', '', ''),
}
UL41_SPECIAL = {          # books with their own full title
    'sc2-civil': ("HP-41 Users' Library Special Collection SC-2: Civil Engineering", '', 'Copyright 1987', ''),
    'sc5-survey': ("HP-41 Users' Library Special Collection SC-5: Surveying", '', 'Copyright 1987', ''),
    'standard': ('HP-41C Standard Applications Handbook', '00041-90018', 'Rev. D 8/80', ''),
}
UL41_MODULES = {'printer': ('82143a.mod', 'the HP 82143A printer'), 'time': ('TIME.MOD', 'the Time module'),
                'extfuns': ('EXT-FUNS.MOD', 'the Extended Functions module'),
                'cardrdr': ('CARD-RDR.MOD', 'the card reader'), 'wand': ('WAND.MOD', 'the bar-code wand')}
# HP-11C/12C/15C/16C (Voyager) books from the literature site at hpcalc.org (157): pacs/programs-voyager
# (README.md there: conventions and how each listing is checked). book: (title, HP part number, edition
# as printed, source URL). A book with no listing yet is left out of the library.
VOYAGER = ROOT / 'pacs/programs-voyager'
VOYAGER_CREDIT = "HP program, as printed in the book; transcribed for Nonpareil"
VOYAGER_BOOKS = {
    'hp11c-solutions': ('HP-11C Solutions Handbook', '00011-90009', 'April 1981',
                        'https://literature.hpcalc.org/community/hp11c-sh-en.pdf'),
    'hp12c-solutions': ('HP-12C Solutions Handbook', '00012-90009', 'Rev. F, July 1987',
                        'https://literature.hpcalc.org/community/hp12c-sh-en.pdf'),
    'hp12c-realestate': ('HP-12C Real Estate Applications Handbook', '00012-90015', 'Rev. B, March 1984',
                         'https://literature.hpcalc.org/community/hp12c-realestate-en.pdf'),
    'hp12c-leasing': ('HP-12C Leasing Applications Handbook', '00012-90021', 'December 1982',
                      'https://literature.hpcalc.org/community/hp12c-leasing-en.pdf'),
    'hp15c-applications': ('HP-15C Advanced Functions Handbook: Applications',
                           'no part number printed', 'Edition 3, July 2023',
                           'https://literature.hpcalc.org/official/hp15c-ce-afh-en.pdf'),
    'hp16c-ieee': ("HP-16C Owner's Handbook: IEEE Format Conversion (Appendix D)",
                   'no part number printed', 'Edition 2, November 2025',
                   'https://literature.hpcalc.org/official/hp16c-ce-oh-en.pdf'),
}

# The HP-95C Applications book (225) and the HP-55 Mathematics/Statistics
# books (226) from the literature site at hpcalc.org: pacs/programs-95c and
# pacs/programs-hp55 (each README: conventions and how each listing is checked).
# A book with no listing yet is left out of the library.
NINE5 = ROOT / 'pacs/programs-95c'
HP55 = ROOT / 'pacs/programs-hp55'
BOOKS_95C_55 = {
    'hp95c-applications': ('HP-95C Applications', '00095-90003', '1977', NINE5,
                           'https://literature.hpcalc.org/community/hp95c-apps-en.pdf'),
    'hp95c-owners-handbook': ("HP-95C Owner's Handbook and Programming Guide", '00095-90001', 'January 1977', NINE5,
                              'https://literature.hpcalc.org/community/hp95c-ohpg-en.pdf'),
    'hp55-mathematics': ('HP-55 Mathematics Programs', '00055-90003', 'Rev. C, 5/75', HP55,
                         'https://literature.hpcalc.org/community/hp55-math-en.pdf'),
    'hp55-statistics': ('HP-55 Statistics Programs', '00055-90004', 'Rev. C, 5/75', HP55,
                        'https://literature.hpcalc.org/community/hp55-stat-en.pdf'),
}
BOOKS_95C_55_CREDIT = "HP program, as printed in the book; transcribed for Nonpareil"
# Programs held back: none.
UL41_HELD = set()

# HP-75 Users' Library Solutions books: pacs/programs-ul-75 (README.md there: conventions; each
# book's README: provenance), BASIC programs transcribed from the literature.hpcalc.org scans,
# typed into the HP-75 as files (format "hp75"). book: (title, part number, edition, credit)
UL75 = ROOT / 'pacs/programs-ul-75'
UL75_BOOKS = {
    'elec': ("HP-75 Users' Library Solutions: Electronics", '00075-90066', 'undated; programs Revision 11/01/82',
             "HP Users' Library programs by Gene Head; transcribed for Nonpareil"),
    'finance': ("HP-75 Users' Library Solutions: Finance", '00075-90071', 'undated; programs Revision 11/01/82',
                "HP Users' Library programs by Tom Brundage and Bill Olsen (Real Estate Microcomputing Systems, Inc.); transcribed for Nonpareil"),
    'games1': ("HP-75 Users' Library Solutions: Games I", '00075-90065', 'undated; programs Revision 11/01/82',
               "HP Users' Library programs by Dennis Corliss; transcribed for Nonpareil"),
    'games2': ("HP-75 Users' Library Solutions: Games II", '00075-90133', 'undated; programs Revision 11/01/82',
               "HP Users' Library programs by Dennis Corliss and Ed Groth; transcribed for Nonpareil"),
    'graphics': ("HP-75 Users' Library Solutions: Graphics", '00075-90221', 'undated; programs February-May 1983',
                 "HP Users' Library programs based on original code by Tom Menshik; transcribed for Nonpareil"),
    'io': ('HP-75 I/O Utilities: sample programs', '00075-90122', 'undated',
           "HP's sample programs; transcribed for Nonpareil"),
    'math1': ("HP-75 Users' Library Solutions: Math I", '00075-90061', 'undated; programs Revision 11/01/82',
              "HP Users' Library programs by Dennis Corliss (1-8) and Robert Heckendorn (9); "
              "transcribed for Nonpareil"),
    'math2': ("HP-75 Users' Library Solutions: Math II", '00075-90062', 'undated; programs Revision 11/01/82',
              "HP Users' Library programs by Frank Flaherty; transcribed for Nonpareil"),
    'math3': ("HP-75 Users' Library Solutions: Math III", '00075-90063', 'undated; programs Revision 11/01/1982',
              "HP Users' Library programs by Frank Flaherty; transcribed for Nonpareil"),
    'realestate': ("HP-75 Users' Library Solutions: Real Estate", '00075-90070', 'undated; programs Revision 11/01/82',
                   "HP Users' Library programs by Tom Brundage and Bill Olsen (Real Estate Microcomputing Systems, Inc.); transcribed for Nonpareil"),
    'stat': ("HP-75 Users' Library Solutions: Statistics", '00075-90067', 'undated; programs Rev 11/01/82',
             "HP Users' Library programs by George and Richard Rankin; transcribed for Nonpareil"),
    'teststat': ("HP-75 Users' Library Solutions: Test Statistics", '00075-90076', 'undated; programs Rev 11/01/82',
                 "HP Users' Library programs by George and Richard Rankin; transcribed for Nonpareil"),
    'owner': ("HP-75 Owner's Manual: the Owner's Pac programs", '00075-90001 Rev. B', 'November 1982',
              "HP programs from the Owner's Pac, as the manual's Appendix F prints them; transcribed for Nonpareil"),
}
# A book that is not a Users' Library Solutions scan: its source is the manual's own scan.
UL75_SOURCE = {'owner': 'https://literature.hpcalc.org/community/hp75-om-en.pdf'}
HP75_LINE = re.compile(r'^\d{1,4} ')

# HP-75 LEX files: pacs/programs-hp75-lex (README.md there: provenance), HP's files as
# the HPCC library's discs hold them, each the HP-75 file itself (its 18-byte header,
# then its bytes), loaded with Load Program (format "hp75raw"). book: (title, part
# number, edition, manual, [(file, title, note)])
LEX75 = ROOT / 'pacs/programs-hp75-lex'
LEX75_CREDIT = ("HP's LEX file, as the HPCC library's disc copies hold it, from J-F Garnier's Emu75 "
                "page (jeffcalc.hp41.eu/emu75)")
LEX75_BOOKS = {
    'io': ('HP-75 I/O Utilities', '00075-90122; media 00075-13013', 'undated', 'https://literature.hpcalc.org/items/1081',
           [('HPILCMDS', 'I/O Utilities (SENDIO, ENTIO$)',
             'Adds SENDIO and ENTIO$, which send HP-IL messages and read a device\'s answer; '
             'the book describes them.')]),
    'massmedia': ('HP-75 Mass Media Duplication/Privacy', '00075-90158; media 00075-13015', '2/83',
                  'https://literature.hpcalc.org/items/1082',
                  [('MCOPY', 'Media duplication (MCOPY)',
                    'Adds MCOPY, which copies a cassette or disc to others, optionally as private files.'),
                   ('INSTALL', 'Private files (INSTALL)', 'Adds INSTALL, which loads the private files MCOPY makes.')]),
}


# Books not shipped yet (none: the HP-38E books ship since the 38E's
# bank-select fix made all their published examples pass).
HELD = set()

EXAMPLE = re.compile(r'[ -]example( \d+)?$')
STEP = re.compile(r'^(?:[A-Da-d]-)?\d{2,3}[\s.]')


def listing_header(path):
    """(title, model, comment lines, source lines) of a listing."""
    title = model = None
    comments, sources = [], []
    for line in path.read_text(encoding='utf-8').splitlines():
        if STEP.match(line):
            break
        if line.startswith('title:'):
            title = line[6:].strip()
        elif line.startswith('model:'):
            model = line[6:].strip().lower()
        elif line.startswith('source:'):
            sources.append(line[7:].strip())
        elif line.startswith('#'):
            comments.append(line[1:].strip())
    return title, model, comments, sources

def step_count(path):
    """The listing's stored step count: after the model/title/source headers,
    every non-blank line that is not a comment is one step, exactly as
    native/program_loader.c parses it (np_program.count; every listing's
    rows are numbered "NN " steps, and the core test re-counts each one)."""
    n = 0
    for line in path.read_text(encoding='utf-8').splitlines():
        line = line.split('#', 1)[0].strip()
        if line and not line.startswith(('model:', 'title:', 'source:')):
            n += 1
    return n


def correction_note(path, comments):
    """The note a user sees for a listing that is not Teenix's dump as is:
    HP's printed listing where the dump differs (the "-book"
    listings), a dump corrected from HP's printed listing, or a revised
    edition's program. Other comments (title sources, test notes) are not notes."""
    if not comments:
        return ''
    notes = [c[5:].strip() for c in comments if c.startswith('Note:')]
    if notes:                       # community listings (pacs/programs-hpcalc)
        i = comments.index(next(c for c in comments if c.startswith('Note:')))
        run = [comments[i][5:].strip()] + [c for c in comments[i + 1:] if not c.startswith(('Needs', 'The ', 'Corrected'))]
        return ' '.join(run)
    if path.stem.endswith('-book'):
        return ' '.join(comments)
    if comments[0].startswith("Corrected from HP's printed listing"):
        return ' '.join(c for c in comments if not c.startswith(('Edits to', 'Verified')))
    if comments[0].startswith('The program as revised'):
        return ' '.join(comments)
    return ''


def example_page(script):
    """The book page of the program's worked example, from its script."""
    if not script.is_file():
        return ''
    for line in script.read_text(encoding='utf-8').splitlines():
        if line.startswith('source:'):
            text = re.sub(r'\(PDF pages? [^)]*\)', '', line)
            m = re.search(r'\bpages? (\d+(?:\s*-\s*\d+)?)', text)
            if m:
                return re.sub(r'\s', '', m.group(1))
    return ''


def shipped_listings(book, root=SOURCE):
    """The listings a user loads from a book folder: Teenix's dumps, or HP's
    printed listing ("-book") where the dump differs; never test variants."""
    folder = root / book
    for directory in sorted({p.parent for p in folder.rglob('*.txt')}):
        if 'verification' in directory.relative_to(folder).parts:
            continue
        stems = {p.stem for p in directory.glob('*.txt')}
        for stem in sorted(stems):
            if EXAMPLE.search(stem) or (stem.endswith('-book') is False and stem + '-book' in stems):
                continue
            yield directory / (stem + '.txt')


def archive_url(sources):
    for s in sources:
        m = re.search(r'https://www\.teenix\.org/\S+?\.zip', s)
        if m:
            return m.group(0)
    return ''


def apply_canonical(root, files):
    """Use the audited text for the same catalog paths and source bytes."""
    entries = {entry.get('file'): entry for entry in root.findall('./book/program')}
    with tarfile.open(CANONICAL, 'r:gz') as archive:
        members = archive.getmembers()
        names = {member.name for member in members}
        if len(names) != len(members) or any(not member.isfile() for member in members) or 'sources.tsv' not in names:
            raise ValueError('Invalid canonical program listings archive')
        used = {'sources.tsv'}
        for line in archive.extractfile('sources.tsv').read().decode('utf-8').splitlines():
            original, converted, name = line.split('\t')
            entry = entries.get(name)
            if (name in used or name not in names or entry is None or entry.get('format') == 'hp75raw' or
                    entry.get('sha256') != original):
                raise ValueError(f'{name}: canonical listing needs verification against its current source')
            data = archive.extractfile(name).read()
            if (not data.isascii() or not data.startswith(f"# model: {entry.get('model')}\n".encode("ascii")) or
                    hashlib.sha256(data).hexdigest() != converted):
                raise ValueError(f'{name}: canonical listing differs from the approved conversion')
            used.add(name)
            files[name] = data
            entry.set('sha256', converted)
        if used != names:
            raise ValueError('Canonical listing paths must match sources.tsv')


def build(*, archive=False):
    """{relative path: bytes} of the runtime tree, library.xml included."""
    files = {}
    root = ET.Element('program-library', version='1')
    books = [(book, title, part, edition, CREDIT, None, SOURCE, '') for book, (title, part, edition) in BOOKS.items()]
    books += [(book, *entry, HPCALC, '') for book, entry in HPCALC_BOOKS.items()]
    books += [(book, title, part, edition, VOYAGER_CREDIT, source, VOYAGER, '')
              for book, (title, part, edition, source) in VOYAGER_BOOKS.items()
              if any((VOYAGER / book).glob('*.txt'))]
    books += [(book, title, part, edition, BOOKS_95C_55_CREDIT, source, base, '')
              for book, (title, part, edition, base, source) in BOOKS_95C_55.items()
              if any((base / book).glob('*.txt'))]
    books += [(book, title, part, edition + (f' ({note})' if note else ''), UL6797_CREDIT,
               f'https://literature.hpcalc.org/community/hp6797-ul-{book}.pdf', UL6797, 'ul6797/')
              for book, (title, part, edition, note) in UL6797_BOOKS.items()]
    for book, title, part, edition, credit, source, base, prefix in books:
        listings = list(shipped_listings(book, base))
        if not listings:
            raise ValueError(f'{book}: no listings')
        first = listing_header(listings[0])
        node = ET.SubElement(root, 'book', id=prefix + book, title=title, part=part, edition=edition,
                             credit=credit, source=source or archive_url(first[3]))
        for path in listings:
            ptitle, model, comments, _ = listing_header(path)
            if not ptitle or not model:
                raise ValueError(f'{path}: listing without title or model')
            relative = prefix + path.relative_to(base).as_posix()
            data = path.read_bytes()
            files[relative] = data
            entry = ET.SubElement(node, 'program', model=model, title=ptitle, file=relative,
                                  sha256=hashlib.sha256(data).hexdigest(), steps=str(step_count(path)))
            page = example_page(path.with_suffix('.script')) or next(
                (example_page(s) for s in sorted(path.parent.glob(path.stem + '*example*.script')) if example_page(s)), '')
            if page:
                entry.set('page', page)
            note = correction_note(path, comments)
            if prefix == 'ul6797/':
                # The form's SET STATUS, which the user sets before running.
                status = next((c.split(':', 1)[1].strip() for c in comments
                               if re.match(r'SET STATUS[^:]*:', c)), '')
                note = f'Before running, set: {status}' if status else ''
                # A data card the program reads its constants from: the user stores
                # the book's values first ("Data card ...: R0 ..., R1 ...", its
                # continuation lines starting with a register name).
                for i, c in enumerate(comments):
                    if c.startswith('Data card') and ':' in c:
                        data = [c.split(':', 1)[1].strip()]
                        for more in comments[i + 1:]:
                            if not re.match(r'[RS]\d', more):
                                break
                            data.append(more)
                        note = ' '.join(x for x in (note, 'Then store the book\'s data card values: ' + ' '.join(data)) if x)
                # "# Note: ..." lines: what a user must know (a printed error kept as
                # printed, a program on two cards ...).
                extra = ' '.join(c[5:].strip() for c in comments if c.startswith('Note:'))
                note = ' '.join(x for x in (note, extra) if x)
            if note:
                ET.SubElement(entry, 'note').text = note
    build_ul41(root, files)
    build_ul75(root, files)
    build_lex75(root, files)
    if not archive:
        apply_canonical(root, files)
    ET.indent(root)
    files['library.xml'] = (b'<?xml version="1.0" encoding="UTF-8"?>\n'
                            b'<!-- Generated by tools/program_library.py from pacs/programs-teenix, pacs/programs-hpcalc and pacs/programs-ul-6797, pacs/programs-ul-41, pacs/programs-ul-75 and pacs/programs-hp75-lex; do not edit. -->\n'
                            + ET.tostring(root, encoding='utf-8') + b'\n')
    return files


def ul41_xrom_names():
    """Map function names to the plug-in module sets from the ROM-derived table."""
    names = {}
    for line in (ROOT / 'tools/hp41_xrom_names.tsv').read_text().splitlines():
        if line.startswith('#') or not line.strip():
            continue
        st, _n, _f, shown = line.split('\t')
        if st != 'cx':
            names.setdefault(shown, set()).add(st)
    return names


def ul41_xrom_sets(source, names):
    sets = set()
    for line in source.splitlines():
        line = re.sub(r';.*$', '', line).strip()
        m = re.match(r'^\d+\s+(.*)$', line)
        word = (m.group(1) if m else line).strip().upper()
        word = re.sub(r'^(XROM|[A-Z]+)\s.*$', r'\1', word) if not word.startswith('"') else ''
        if word in names and not word.startswith('XROM'):
            sets |= names[word]
    return sets


def ul41_script_facts(listing, scripts):
    """(model, SIZE, module files, example page) from the scripts that import this program."""
    model, size, modules, page = '', '', set(), ''
    for script, text in scripts:
        if not re.search(r'^raw:\s*(?:\./)?' + re.escape(listing.name) + r'\s*$', text, re.M):
            continue
        m = re.search(r'^model:\s*(\S+)', text, re.M)
        model = model or (m.group(1) if m else '')
        sz = re.search(r'^xeq:\s*SIZE\s*\n\s*keys:\s*(\d+)', text, re.M)
        if sz and not size:
            size = sz.group(1)
        modules |= set(re.findall(r'^module:\s*(\S+)', text, re.M))
        page = page or example_page(script)
    return model, size, modules, page


def build_ul41(root, files):
    from hp41_raw_compile import compile_listing, load_table, load_xrom
    opcode_table = load_table(ROOT / 'tools/hp41_opcodes.tsv')
    xrom_table = load_xrom(ROOT / 'tools/hp41_xrom_names.tsv')
    xrom_names = ul41_xrom_names()
    books = [(b, ("HP-41 Users' Library Solutions: " + t, part, ed, tax)) for b, (t, part, ed, tax) in UL41_BOOKS.items()]
    books += list(UL41_SPECIAL.items())
    for book, (title, part, edition, tax) in sorted(books):
        folder = UL41 / book
        listings = sorted(folder.glob('*.txt'))
        if not listings:
            raise ValueError(f'{book}: no program listings')
        if tax:
            edition = (edition + '; ' if edition else '') + TAX_NOTE.format(year=tax)
        file_name = UL41_FILES.get(book, f'hp41-ul-{book}-en.pdf' if book != 'sc2-civil' and book != 'sc5-survey'
                                   else f'hp41-ul-{book}.pdf')
        if book == 'standard':
            file_name = 'hp41-standard-en.pdf'
        source = '' if book in UL41_PRIVATE else 'https://literature.hpcalc.org/community/' + file_name
        # The scan's provenance stays in pacs/programs-ul-41/
        # appliedstat1/README.md and tools/fetch_pac_manuals.py; the book's
        # user-facing edition line says only what the book is.
        node = ET.SubElement(root, 'book', id='ul41/' + book, title=title, part=part, edition=edition,
                             credit=UL41_CREDIT, source=source)
        scripts = [(path, path.read_text(encoding='utf-8')) for path in sorted(folder.glob('*.script'))]
        for listing in listings:
            content = listing.read_bytes()
            text = content.decode("utf-8")
            data = compile_listing(text, opcode_table, xrom_table)
            relative = f'ul41/{book}/{listing.name}'
            files[relative] = content
            model, size, modules, page = ul41_script_facts(listing, scripts)
            sets = ul41_xrom_sets(text, xrom_names)
            module_files = sorted({UL41_MODULES[st][0] for st in sets} | modules)
            if model.endswith('cx'):           # the 41CX has the Time and Extended Functions modules built in
                module_files = [m for m in module_files if m not in ('TIME.MOD', 'EXT-FUNS.MOD')]
            if not model:
                model = 'cx' if len(data) > 300 else 'cv'
            model = '41' + model.removeprefix('41')
            if model not in ('41cv', '41cx'):
                raise ValueError(f'{listing}: model {model}')
            title_p = re.sub(r'^\d+[a-z]?\s+', '', listing.stem)
            entry = ET.SubElement(node, 'program', model=model, title=title_p, file=relative,
                                  sha256=hashlib.sha256(files[relative]).hexdigest(), format='hp41')
            entry.set('bytes', str(len(data)))
            if size:
                entry.set('size', size)
            if module_files:
                entry.set('modules', ','.join(module_files))
            if page:
                entry.set('page', page)
            notes = []
            # What the program needs of the 41's memory (the Program Library lists it where it fits the
            # configured registers: a 41C is 64, plus 64 per HP 82106A; a 41CV or 41CX is 320).
            need = -(-len(data) // 7) + int(size or 0) + 1
            notes.append(f'Needs {need} registers ({len(data)} bytes of program'
                         + (f' and SIZE {size}' if size else '') + ').')
            if size:
                notes.append(f"The book's example sets SIZE {size} first.")
            if module_files:
                names = ', '.join(dict((f, n) for _s, (f, n) in UL41_MODULES.items())[f] for f in module_files)
                notes.append(f'Uses {names}: plug it in from the Modules window.')
            if notes:
                ET.SubElement(entry, 'note').text = ' '.join(notes)


def hp75_listing(path):
    """(title, file name, program lines, notes) of an HP-75 listing: headers, then
    the program's lines as the HP-75 lists them."""
    title = name = None
    notes, lines = [], []
    for line in path.read_text(encoding='utf-8').splitlines():
        if lines or HP75_LINE.match(line):
            if not HP75_LINE.match(line):
                raise ValueError(f'{path}: not a program line: {line!r}')
            lines.append(line)
        elif line.startswith('title:'):
            title = line[6:].strip()
        elif line.startswith('name:'):
            name = line[5:].strip()
        elif line.startswith('# Note:'):
            notes.append(line[7:].strip())
        elif line.startswith('model:') and line[6:].strip() != '75c':
            raise ValueError(f'{path}: an HP-75 listing is model 75c')
    if not title or not re.fullmatch(r'[A-Za-z][A-Za-z0-9]{0,7}', name or '') or not lines:
        raise ValueError(f'{path}: an HP-75 listing needs title, name and lines')
    return title, name, lines, ' '.join(notes)


def build_ul75(root, files):
    for book, (title, part, edition, credit) in UL75_BOOKS.items():
        listings = sorted((UL75 / book).glob('*.txt'))
        if not listings:
            raise ValueError(f'{book}: no listings')
        node = ET.SubElement(root, 'book', id='ul75/' + book, title=title, part=part, edition=edition,
                             credit=credit,
                             source=UL75_SOURCE.get(book, f'https://literature.hpcalc.org/community/hp75-ul-{book}-en.pdf'))
        for path in listings:
            ptitle, name, lines, note = hp75_listing(path)
            relative = f'ul75/{book}/{path.name}'
            files[relative] = path.read_bytes()
            entry = ET.SubElement(node, 'program', model='75c', title=ptitle, file=relative,
                                  sha256=hashlib.sha256(files[relative]).hexdigest(), format='hp75',
                                  steps=str(len(lines)), name=name)
            page = example_page(path.with_suffix('.script'))
            if page:
                entry.set('page', page)
            if note:
                ET.SubElement(entry, 'note').text = note


def build_lex75(root, files):
    for book, (title, part, edition, manual, entries) in LEX75_BOOKS.items():
        node = ET.SubElement(root, 'book', id='lex75/' + book, title=title, part=part, edition=edition,
                             credit=LEX75_CREDIT, source=manual)
        for name, ptitle, note in entries:
            data = (LEX75 / f'{name}.75').read_bytes()
            size = data[2] | data[3] << 8
            if len(data) != 18 + size or data[5:6] != b'L' or data[10:18].decode('ascii').rstrip() != name:
                raise ValueError(f'{name}.75: not the HP-75 LEX file {name}')
            relative = f'lex75/{name}.75'
            files[relative] = data
            entry = ET.SubElement(node, 'program', model='75c', title=ptitle, file=relative,
                                  sha256=hashlib.sha256(data).hexdigest(), format='hp75raw',
                                  bytes=str(size), name=name)
            ET.SubElement(entry, 'note').text = note


def inventory(files):
    return {'version': 1, 'files': {name: hashlib.sha256(data).hexdigest() for name, data in sorted(files.items())}}


def stage(destination, *, archive=False):
    """Atomically replace DEST with the runtime tree; return its inventory."""
    destination = Path(destination)
    files = build(archive=True) if archive else build()
    destination.parent.mkdir(parents=True, exist_ok=True)
    with tempfile.TemporaryDirectory(prefix='.programs-', dir=destination.parent) as temporary:
        fresh, backup = Path(temporary) / 'new', Path(temporary) / 'old'
        for name, data in files.items():
            path = fresh / name
            path.parent.mkdir(parents=True, exist_ok=True)
            path.write_bytes(data)
        if destination.exists():
            destination.rename(backup)
        try:
            fresh.rename(destination)
        except OSError:
            if backup.exists():
                backup.rename(destination)
            raise
    return inventory(files)


def validate(destination, recorded):
    """The runtime files of a staged library, as relative paths, after
    checking that models.json's inventory matches the current source and the
    staged files match it. Raises ValueError otherwise (a release must ship
    the books, and current ones)."""
    destination = Path(destination)
    files = build()
    if recorded != inventory(files):
        raise ValueError('Program library inventory is missing or stale; regenerate prepared assets '
                         '(prepare_models.py stages programs/ beside the calculators).')
    for name, data in files.items():
        path = destination / name
        if path.is_symlink() or not path.is_file() or path.read_bytes() != data:
            raise ValueError(f'Missing or stale program library file: programs/{name}')
    extra = {p.relative_to(destination).as_posix() for p in destination.rglob('*') if p.is_file()} - set(files)
    if extra:
        raise ValueError(f'Unexpected program library files: {sorted(extra)[:3]}')
    return [Path(name) for name in sorted(files)]


def main(argv):
    if len(argv) == 3 and argv[1] in ('stage', 'stage-archive'):
        inv = stage(argv[2], archive=argv[1] == 'stage-archive')
        print(f'{argv[2]}: {len(inv["files"])} files')
        return 0
    if len(argv) == 2 and argv[1] == 'check':
        root = ET.fromstring(build()['library.xml'])
        for book in root:
            programs = book.findall('program')
            models = sorted({p.get('model') for p in programs})
            notes = sum(1 for p in programs if p.find('note') is not None)
            print(f"{book.get('id')}: {len(programs)} listings for {', '.join(models)}; {notes} with notes")
        return 0
    print(__doc__, file=sys.stderr)
    return 2


if __name__ == '__main__':
    sys.exit(main(sys.argv))
