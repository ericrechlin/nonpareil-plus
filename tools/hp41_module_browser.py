#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-2.0-or-later
"""The HP-41 Modules Browser's catalog.

Every module the Modules window bundles (native/hp41_ports.c,
np_standard_modules), with what is known about it:

  - from the module file: the MOD header (title, version, part number,
    copyright), the size, and the functions CATALOG 2 lists, read from each ROM
    page's function table with V41 R9O's character tables (as
    native/module_info.c reads them);
  - from roms/MODULES-provenance.md: the author (the header's, as meant);
  - from roms/41-modules/browser-notes.tsv (curated): a one-line description,
    the manual and the keyboard overlays made for the module;
  - from roms/41-modules/hp41org-modules.tsv, the list of the modules in
    hp41.org's module library (exported from a spreadsheet by --import-xlsx;
    its ROM file column names a bundled module's file), and
    roms/41-modules/hp41org-match.tsv (curated: which row is which bundled
    module when the list names no file, and the literature.hpcalc.org manual of
    a row): the author, date, description, manual and overlay where the bundled
    module gives none, and a row "not available yet" for each module of the
    list Nonpareil+ has no file for. A manual on literature.hpcalc.org is
    preferred; otherwise the list's hp41.org manual link (the module's page in
    the library) is the manual's URL.

The third-party modules came from hp41.org's module library: each one's source
is that library (roms/41-modules/README.md); a module converted from the
library's ROM image (roms/41-modules/rom-conversions.tsv) says so. The modules
converted from systemyde's 41CL ROM images (rom-conversions.tsv's source
column) name that collection as their source. A manual in browser-notes.tsv is
a literature.hpcalc.org item number, or the full URL of a manual elsewhere.

Writes roms/41-modules/browser-catalog.tsv (the catalog to review, one module
per line, each with its source URL and the source of each field) and
native/hp41_module_browser_data.c (the same data for every frontend).

    python3 tools/hp41_module_browser.py           # write both
    python3 tools/hp41_module_browser.py --check   # fail when either is stale
    python3 -I tools/hp41_module_browser.py --import-xlsx 'HP-41 Modules.xlsx'
                                                   # rewrite hp41org-modules.tsv
"""
import argparse
import datetime
import fnmatch
import hashlib
import re
import sys
import zipfile
import xml.etree.ElementTree as ET
from pathlib import Path

ROOT = Path(__file__).resolve().parents[1]
NOTES = ROOT / 'roms/41-modules/browser-notes.tsv'
CATALOG = ROOT / 'roms/41-modules/browser-catalog.tsv'
C_OUT = ROOT / 'native/hp41_module_browser_data.c'
HP41ORG = ROOT / 'roms/41-modules/hp41org-modules.tsv'
HP41ORG_MATCH = ROOT / 'roms/41-modules/hp41org-match.tsv'
HP41ORG_COLUMNS = ('name', 'version', 'part', 'date', 'author', 'transcriber', 'overlay', 'hp41org_manual',
                   'literature_manual', 'rom_file', 'description', 'row')
HP41ORG_URL = 'http://www.hp41.org/LibView.cfm?Command=List&CategoryID=75'
HP41ORG_SOURCE = "hp41.org's module library"
SYSTEMYDE_SOURCE = "systemyde's 41CL ROM images"
SYSTEMYDE_URL = 'https://www.systemyde.com/hp41/files.html'
CONVERSIONS = ROOT / 'roms/41-modules/rom-conversions.tsv'
NOT_AVAILABLE = 'Not available yet: Nonpareil+ has no file for this module.'
NOT_BUNDLED = ROOT / 'roms/41-modules/not-bundled.tsv'


def not_bundled():
    """not-bundled.tsv: the files of the list left out of the bundle on purpose, by casefolded name, with
    the reason (they need hardware Nonpareil+ does not emulate, or repeat a bundled module's ROM). The
    browser does not list them."""
    out = {}
    for r in read_tsv(NOT_BUNDLED, ('file', 'reason')):
        if any((folder / r['file']).is_file() for folder in MODULE_DIRS):
            raise SystemExit(f'{NOT_BUNDLED.name}:{r["line"]}: {r["file"]} is bundled')
        out[r['file'].casefold()] = r['reason']
    return out
MODULE_DIRS = (ROOT / 'roms/41-modules', ROOT / 'ncd/41c')
OVERLAYS = ROOT / 'nui/overlays'

V41_URL = 'https://hp.giesselink.com/V41/V41R9O-Source.zip'
NONPAREIL_URL = 'https://nonpareil.brouhaha.com/'
LITERATURE = 'https://literature.hpcalc.org/items/'

# V41 R9O MODFile.c's tables, as native/module_info.c has them: the LCD
# character set (MCODE function names) and the HP 82143A set (user-code labels).
LCD = ("@", "A", "B", "C", "D", "E", "F", "G", "H", "I", "J", "K", "L", "M", "N", "O",
       "P", "Q", "R", "S", "T", "U", "V", "W", "X", "Y", "Z", "[", "\\", "]", "↑", "_",
       " ", "!", "\"", "#", "$", "%", "&", "'", "(", ")", "*", "+", "{", "-", "}", "/",
       "0", "1", "2", "3", "4", "5", "6", "7", "8", "9", "~", ";", "<", "=", ">", "?",
       "Ͱ", "a", "b", "c", "d", "e", "¯", "⸆", "~", "~", "~", "~", "µ", "~", "Σ", "∡",
       "~", "~", "~", "~", "~", "~", "¯", "~", "~", "~", "~", "~", "µ", "~", "~", "∡",
       "~", "a", "b", "c", "d", "e", "f", "g", "h", "i", "j", "k", "l", "m", "n", "o",
       "p", "q", "r", "s", "t", "u", "v", "w", "x", "y", "z", "~", "~", "~", "Σ", "Ͱ")
HP82143A = ("◆", "×", "x̄", "←", "α", "β", "Γ", "↓", "Δ", "σ", "◆", "λ", "µ", "∡", "τ", "ɸ",
            "θ", "Ω", "δ", "Å", "å", "Ä", "ä", "Ö", "ö", "Ü", "ü", "Æ", "æ", "≠", "£", "░",
            " ", "!", "\"", "#", "$", "%", "&", "'", "(", ")", "*", "+", ",", "-", ".", "/",
            "0", "1", "2", "3", "4", "5", "6", "7", "8", "9", ":", ";", "<", "=", ">", "?",
            "@", "A", "B", "C", "D", "E", "F", "G", "H", "I", "J", "K", "L", "M", "N", "O",
            "P", "Q", "R", "S", "T", "U", "V", "W", "X", "Y", "Z", "[", "\\", "]", "↑", "_",
            "⸆", "a", "b", "c", "d", "e", "f", "g", "h", "i", "j", "k", "l", "m", "n", "o",
            "p", "q", "r", "s", "t", "u", "v", "w", "x", "y", "z", "π", "|", "→", "Σ", "Ͱ")

COLUMNS = ('file', 'kind', 'available', 'name', 'part', 'title', 'version', 'author', 'date',
           'description', 'size', 'functions', 'overlays', 'manual', 'manual_url', 'source',
           'source_url', 'sha256', 'hp41org_name', 'hp41org_match', 'field_sources')


def standard_modules():
    """np_standard_modules as (part, file, name, title), in the table's order."""
    text = (ROOT / 'native/hp41_ports.c').read_text()
    table = text[text.index('const np_standard_module np_standard_modules[] = {'):]
    table = table[:table.index('\n};')]
    table = re.sub(r'/\*.*?\*/', '', table, flags=re.S)
    rows = re.findall(r'\{"([^"]*)", "([^"]*)", "([^"]*)", "([^"]*)"\}', table)
    if not rows:
        raise SystemExit('np_standard_modules: no rows in native/hp41_ports.c')
    return rows


def module_path(file):
    for folder in MODULE_DIRS:
        if (folder / file).is_file():
            return folder / file
    raise SystemExit(f'{file}: not in {", ".join(str(d) for d in MODULE_DIRS)}')


def header(data):
    def field(at, size):
        return data[at:at + size].split(b'\0')[0].decode('latin-1').strip()
    return {'format': data[:4].decode('latin-1'), 'title': field(5, 50), 'version': field(55, 10),
            'part': field(65, 20), 'author': field(85, 50), 'copyright': field(135, 100),
            'category': data[690], 'hardware': data[691], 'mem': data[692], 'xmem': data[693], 'pages': data[696]}


def pages(data):
    """The page records: metadata and the image as 4096 10-bit words."""
    mod2 = data[:4] == b'MOD2'
    record, image = (8260, 8192) if mod2 else (5188, 5120)
    out = []
    for i in range(data[696]):
        r = data[729 + i * record:729 + (i + 1) * record]
        img = r[36:36 + image]
        if mod2:
            words = [(img[2 * k] << 8) | img[2 * k + 1] for k in range(4096)]
        else:
            words = []
            for k in range(1024):
                p = img[5 * k:5 * k + 5]
                words += [p[0] | (p[1] & 3) << 8, (p[1] >> 2) | (p[2] & 0xF) << 6,
                          (p[2] >> 4) | (p[3] & 0x3F) << 4, (p[3] >> 6) | p[4] << 2]
        out.append({'page': r[29], 'bank': r[31], 'ram': r[33], 'fat': r[35], 'words': words})
    return out


def mcode_name(rom, entry):
    """A FAT name, written backwards before the entry point; bit 7 ends it
    (module_info.c fat_name: at most 11 characters)."""
    name, addr, limit = '', entry, max(entry - 11, 0)
    while limit < addr < 0x1000:
        addr -= 1
        word = rom[addr]
        name += LCD[(word & 0x3f) | (word & 0x40)]
        if word & 0x80:
            break
    return name


def user_name(rom, entry):
    """A user-code FAT entry's global label (module_info.c user_entry)."""
    if entry >= 0x1000 - 4:
        return None
    glob, text = rom[entry] & 0xff, rom[entry + 2] & 0xff
    count = text & 0xf
    if not (0xc0 <= glob <= 0xcd and text & 0xf0 == 0xf0 and count > 1):
        return None
    return ''.join(HP82143A[rom[entry + 4 + i] & 0x7f] for i in range(count - 1))


def functions(page_list):
    """[(xrom, [name, ...])] for each ROM page of bank 1 with a function table.
    An entry at 0x1xxx is in the next page of the module, at 0xFxxx in the
    previous one (8K modules; module_info.c reads them the same way)."""
    roms = [p for p in page_list if p['bank'] == 1 and not p['ram']]
    out = []
    for i, p in enumerate(roms):
        rom = p['words']
        count = rom[1] & 0x3ff
        if not p['fat'] or (rom[0] & 0x3ff) > 0x1f or not 1 <= count <= 0x40:
            continue
        names = []
        for e in range(count):
            hi, lo = rom[2 + 2 * e], rom[3 + 2 * e]
            jump = ((hi & 0xff) << 8) | (lo & 0xff)
            delta = jump >> 12
            delta = delta - 16 if delta >= 8 else delta
            if not 0 <= i + delta < len(roms):
                names.append(None)
                continue
            target = roms[i + delta]['words']
            name = user_name(target, jump & 0xfff) if hi & 0x200 else mcode_name(target, jump & 0xfff)
            names.append(' '.join(name.split()) if name else None)
        out.append((rom[0] & 0x3ff, names))
    return out


def size_text(page_list, h):
    roms = [p for p in page_list if not p['ram']]
    if not roms and not page_list:
        # the memory modules: registers, no ROM (MOD header MemModules, XMemModules)
        if h['mem']:
            return f'{64 * h["mem"]} registers of main memory, no ROM'
        if h['xmem']:
            return '238 registers of extended memory, no ROM'
    ram = [p for p in page_list if p['ram']]
    if ram and not roms:
        return f'{4 * len(ram)}K RAM'
    bank1 = sum(1 for p in roms if p['bank'] == 1)
    banks = max((p['bank'] for p in roms), default=1)
    text = f'{4 * bank1}K ROM'
    if banks > 1:
        text += f', {banks} banks'
    if ram:
        text += f', {4 * len(ram)}K RAM'
    return text


def provenance_authors():
    """Third-party authors as roms/MODULES-provenance.md gives them (the names
    as meant where a header's character set is wrong)."""
    authors = {}
    for line in (ROOT / 'roms/MODULES-provenance.md').read_text().splitlines():
        cells = [c.strip() for c in line.strip().strip('|').split('|')]
        if len(cells) == 8 and cells[0].upper().endswith('.MOD'):
            author = cells[5].split(';')[0].strip()
            authors[cells[0]] = '' if author == '(none)' else author
    return authors


def conversions():
    """{bundled file: (the .ROM file(s) it was converted from, the collection: rom-conversions.tsv's
    source column, "hp41.org" or "systemyde 41CL <set>")}."""
    out = {}
    for n, line in enumerate(CONVERSIONS.read_text(encoding='utf-8').splitlines(), 1):
        if line.startswith('#') or line.startswith('file\t') or not line.strip():
            continue
        cells = line.split('\t')
        out[cells[0]] = (cells[1], cells[12])
    return out


def date_of(part, copyright_text):
    """Publish date when the module gives one: the date some authors put in
    the part number field, else the copyright years."""
    m = re.fullmatch(r'(\d{4})\.(\d\d)\.(\d\d)', part)
    if m:
        return '-'.join(m.groups())
    m = re.fullmatch(r'(\d\d)\.(\d\d)\.(\d{4})', part)
    if m:
        return f'{m.group(3)}-{m.group(2)}-{m.group(1)}'
    m = re.search(r'\b(19[789]\d|20[0-4]\d)(?:\s*-\s*(19[789]\d|20[0-4]\d))?\b', copyright_text)
    if m:
        return m.group(0).replace(' ', '').replace('-', '–')
    return ''


def overlay_names():
    index = (OVERLAYS / 'overlays.xml').read_text()
    names = {}
    for file in re.findall(r'<overlay file="([^"]+)"', index):
        m = re.search(r'^name "([^"]*)"', (OVERLAYS / file).read_text(), re.M)
        names[file] = m.group(1) if m else file
    return names


def read_notes():
    notes = {}
    for n, line in enumerate(NOTES.read_text().splitlines(), 1):
        if not line.strip() or line.startswith('#'):
            continue
        cells = line.split('\t')
        if len(cells) not in (5, 6):
            raise SystemExit(f'{NOTES.name}:{n}: {len(cells)} fields, expected 5 or 6')
        file, description, manual_item, manual_title, overlays = cells[:5]
        if file in notes:
            raise SystemExit(f'{NOTES.name}:{n}: {file} twice')
        notes[file] = {'description': description, 'manual_item': manual_item,
                       'manual_title': manual_title, 'overlays': [o for o in overlays.split(',') if o],
                       'v41_entry': cells[5] if len(cells) == 6 else ''}
    return notes


# ---- hp41.org's module list ----------------------------------------------

def xlsx_rows(path):
    """The first sheet's rows as lists of text, with only the standard library.
    A date cell is written YYYY-MM-DD, YYYY-MM or YYYY as its number format
    shows it (d-mmm-yy, mmm-yy, a bare year); other cells as their text."""
    ns = {'m': 'http://schemas.openxmlformats.org/spreadsheetml/2006/main',
          'r': 'http://schemas.openxmlformats.org/officeDocument/2006/relationships',
          'p': 'http://schemas.openxmlformats.org/package/2006/relationships'}
    with zipfile.ZipFile(path) as z:
        if sum(i.file_size for i in z.infolist()) > 50_000_000:
            raise SystemExit(f'{path}: too large unpacked')
        def xml(name):
            return ET.fromstring(z.read(name))
        book = xml('xl/workbook.xml')
        pr = book.find('m:workbookPr', ns)
        base = datetime.date(1904, 1, 1) if pr is not None and pr.get('date1904') in ('1', 'true') \
            else datetime.date(1899, 12, 30)
        rid = book.find('m:sheets/m:sheet', ns).get(f'{{{ns["r"]}}}id')
        rels = xml('xl/_rels/workbook.xml.rels')
        target = next(r.get('Target') for r in rels.findall('p:Relationship', ns) if r.get('Id') == rid)
        sheet = xml('xl/' + target.lstrip('/').removeprefix('xl/'))
        strings = []
        if 'xl/sharedStrings.xml' in z.namelist():
            strings = [''.join(t.text or '' for t in si.iter(f'{{{ns["m"]}}}t'))
                       for si in xml('xl/sharedStrings.xml').findall('m:si', ns)]
        styles = xml('xl/styles.xml')
        codes = {int(f.get('numFmtId')): f.get('formatCode') for f in styles.findall('m:numFmts/m:numFmt', ns)}
        xfs = [int(x.get('numFmtId', 0)) for x in styles.findall('m:cellXfs/m:xf', ns)]

    def precision(fmt_id):
        code = codes.get(fmt_id)
        if code is None:
            return {14: 'day', 15: 'day', 16: 'day', 17: 'month', 22: 'day'}.get(fmt_id)
        code = re.sub(r'"[^"]*"|\[[^]]*\]|\\.', '', code).lower()
        if 'y' not in code:
            return None
        return 'day' if 'd' in code else 'month' if 'm' in code else 'year'

    rows = []
    for row in sheet.iter(f'{{{ns["m"]}}}row'):
        cells = {}
        for c in row.findall('m:c', ns):
            col = 0
            for ch in re.match(r'[A-Z]+', c.get('r')).group(0):
                col = col * 26 + ord(ch) - 64
            v, t = c.find('m:v', ns), c.get('t')
            if t == 'inlineStr':
                text = ''.join(x.text or '' for x in c.iter(f'{{{ns["m"]}}}t'))
            elif v is None:
                text = ''
            elif t == 's':
                text = strings[int(v.text)]
            elif t in ('str', 'b', 'e'):
                text = v.text or ''
            else:
                number = float(v.text)
                kind = precision(xfs[int(c.get('s', 0))] if xfs else 0)
                if kind and number.is_integer() and 1960 <= number <= 2099:
                    text = str(int(number))     # a year typed into a date cell (Excel shows it as a day of 1905)
                elif kind:
                    d = base + datetime.timedelta(days=int(number))
                    text = d.isoformat() if kind == 'day' else d.isoformat()[:7] if kind == 'month' else str(d.year)
                else:
                    text = str(int(number)) if number.is_integer() else repr(number)
            cells[col] = text
        rows.append((int(row.get('r')), [cells.get(i, '') for i in range(1, max(cells, default=0) + 1)]))
    return rows


# Corrections the list's author confirmed, made while importing when the spreadsheet still has
# the old value: (row name, column): (spreadsheet value, corrected value).
CORRECTIONS = {
    ('PK3E Time', 'ROM file'): ('PK3E_KEYABLE.MOD', 'PK3E_TIME.MOD'),         # the two rows had each other's file
    ('PK3E Time (Keyable)', 'ROM file'): ('PK3E_TIME.MOD', 'PK3E_KEYABLE.MOD'),
    ('Zenrom', 'Overlay'): ('X', 'X2'),                                        # its overlay PDF has two cards
}


def import_xlsx(path):
    """hp41org-modules.tsv from the spreadsheet listing hp41.org's library: every row, cells trimmed."""
    rows = xlsx_rows(path)
    head = [c.strip() for c in rows[0][1]]
    want = ['Name', 'Version', 'Part Number', 'Publish Date', 'Author', 'Transcriber', 'Overlay', 'hp41.org manual',
            'literature.hpcalc.org manual', 'ROM file', 'Description']
    if head[:len(want)] != want:
        raise SystemExit(f'{path}: columns {head}, expected {want}')
    digest = hashlib.sha256(Path(path).read_bytes()).hexdigest()
    lines = ["# The HP-41 modules of hp41.org's module library, one row each, as",
             '# tools/hp41_module_browser.py --import-xlsx writes it from a spreadsheet listing',
             f'# the library, sha256 {digest},',
             '# with the corrections listed in CORRECTIONS there: do not edit. Cells are trimmed;',
             '# a date cell is YYYY-MM-DD, YYYY-MM or YYYY as the cell shows it; row is the',
             '# spreadsheet row.',
             '\t'.join(HP41ORG_COLUMNS)]
    corrected = set()
    for number, cells in rows[1:]:
        cells = [' '.join(c.split()) for c in cells[:len(want)]] + [''] * (len(want) - len(cells))
        for (name, column), (was, now) in CORRECTIONS.items():
            if cells[0] == name and cells[want.index(column)] == was:
                cells[want.index(column)] = now
                corrected.add((name, column))
        if any(cells):
            lines.append('\t'.join(cells + [str(number)]))
    for name, column in sorted(set(CORRECTIONS) - corrected):
        print(f'{path}: {name!r} {column}: no longer needs its correction')
    HP41ORG.write_text('\n'.join(lines) + '\n')
    print(f'{len(lines) - 7} rows ({len(corrected)} corrected): wrote {HP41ORG.relative_to(ROOT)}')


def read_tsv(path, columns):
    out = []
    for n, line in enumerate(path.read_text(encoding='utf-8').splitlines(), 1):
        if not line.strip() or line.startswith('#'):
            continue
        cells = line.split('\t')
        if len(cells) != len(columns):
            raise SystemExit(f'{path.name}:{n}: {len(cells)} fields, expected {len(columns)}')
        if cells == list(columns):
            continue
        out.append(dict(zip(columns, cells), line=n))
    return out


MONTHS = {m: i for i, m in enumerate(('jan', 'feb', 'mar', 'apr', 'may', 'jun', 'jul', 'aug', 'sep',
                                      'oct', 'nov', 'dec'), 1)}


def list_date(text):
    """A date of the list as the catalog writes them ("Nov 22. 2010" is
    2010-11-22, "1982-1983" 1982–1983)."""
    if re.fullmatch(r'\d{4}(-\d\d(-\d\d)?)?', text) or not text:
        return text
    m = re.fullmatch(r'([A-Za-z]{3})[a-z]* (\d{1,2})\. (\d{4})', text)
    if m and m.group(1).lower() in MONTHS:
        return f'{m.group(3)}-{MONTHS[m.group(1).lower()]:02}-{int(m.group(2)):02}'
    m = re.fullmatch(r'(\d{4})-(\d{4})', text)
    if m:
        return f'{m.group(1)}–{m.group(2)}'
    raise SystemExit(f'{HP41ORG.name}: date {text!r} is not one the catalog can write')


# One spelling per person, whichever source names them (module headers,
# MODULES-provenance.md and the hp41.org list spell some names differently).
PEOPLE = (
    (r'\bAngel Martin\b', 'Ángel Martin'),
    (r'\bJM Baillard\b', 'Jean-Marc Baillard'),
    (r'\bHakan Thörgren\b', 'Håkan Thörngren'),
    (r'\bGreg McClure\b', 'Gregory J. McClure'),
    (r'\bG\. McClure\b', 'Gregory J. McClure'),
    (r'(?<![\w.])[AÁ]\. Martin\b', 'Ángel Martin'),
    (r'\bJ-M Baillard\b', 'Jean-Marc Baillard'),
    (r'\bWilliam D\. Wilder\b', 'William Doug Wilder'),
)


def person_names(text):
    """An author text with each person's one spelling, and "and" between
    names ("Angel Martin & JM Baillard" is "Ángel Martin and Jean-Marc
    Baillard"; "W&W" stays)."""
    for pattern, name in PEOPLE:
        text = re.sub(pattern, name, text)
    return re.sub(r'\s+&\s+', ' and ', text)


def list_author(text):
    return '' if text in ('Unknown',) else text


def same_name(a, b):
    return ' '.join(a.casefold().split()) == ' '.join(b.casefold().split())


def item_url(cell):
    """The list's hp41.org manual cell when it is the address of the module's page in the library
    (it is "X" for some), else ''."""
    return cell if re.fullmatch(r'https?://www\.hp41\.org/LibView\.cfm\?Command=View&ItemID=\d+', cell) else ''


def read_hp41org():
    """The list's rows, and hp41org-match.tsv by row name."""
    rows = read_tsv(HP41ORG, HP41ORG_COLUMNS)
    names, twice = {}, set()
    for r in rows:              # a name the list gives two rows (each names its own file) is matched by file only
        if r['name'] in names:
            twice.add(r['name'])
        names.setdefault(r['name'], r)
    match = {}
    for m in read_tsv(HP41ORG_MATCH, ('name', 'file', 'literature_item', 'manual_title', 'note')):
        if m['name'] not in names:
            raise SystemExit(f'{HP41ORG_MATCH.name}:{m["line"]}: no row {m["name"]!r} in {HP41ORG.name}')
        if m['name'] in twice:
            raise SystemExit(f'{HP41ORG_MATCH.name}:{m["line"]}: {m["name"]!r} names two rows of {HP41ORG.name}')
        if m['name'] in match:
            raise SystemExit(f'{HP41ORG_MATCH.name}:{m["line"]}: {m["name"]} twice')
        if (m['literature_item'] == '') != (m['manual_title'] == ''):
            raise SystemExit(f'{HP41ORG_MATCH.name}:{m["line"]}: a manual needs its item and its title')
        match[m['name']] = m
    return rows, match


def build():
    notes, authors, converted, ovl = read_notes(), provenance_authors(), conversions(), overlay_names()
    hp41org, match = read_hp41org()
    rows_by_name = {r['name']: r for r in hp41org}
    table = standard_modules()
    by_file, how = {}, {}
    # the list's ROM file column names the file ("OSX_BS4X*.MOD": every file it matches)
    for r in hp41org:
        if not r['rom_file']:
            continue
        # a file converted from the library's .ROM is listed by that name; one from systemyde's images by its own
        listed = lambda f: converted[f][0] if f in converted and converted[f][1] == 'hp41.org' else f
        files = [f for _, f, _, _ in table if fnmatch.fnmatch(listed(f).casefold(), r['rom_file'].casefold())]
        for f in files:
            if f in by_file:
                raise SystemExit(f'{HP41ORG.name}: {f} is the ROM file of {by_file[f]["name"]!r} and {r["name"]!r}')
            by_file[f], how[f] = r, 'file'
    for m in match.values():
        if m['file']:
            if m['file'] in by_file:
                raise SystemExit(f'{HP41ORG_MATCH.name}: {m["file"]} is matched to {by_file[m["file"]]["name"]!r} already')
            if rows_by_name[m['name']]['rom_file']:
                raise SystemExit(f'{HP41ORG_MATCH.name}: {m["name"]!r} names its ROM file in the list')
            by_file[m['file']], how[m['file']] = rows_by_name[m['name']], 'match'
    matched = {id(r) for r in by_file.values()}
    entries = []
    for part, file, name, _title in table:
        data = module_path(file).read_bytes()
        h = header(data)
        plist = pages(data)
        hp = name.startswith('HP ')
        note = notes.pop(file, None)
        if note is None:
            raise SystemExit(f'{file}: no line in {NOTES.name}')
        row = by_file.pop(file, None)
        description = note['description'] or (row['description'] if row else '')
        if not description:
            raise SystemExit(f'{file}: no description in {NOTES.name} or the hp41.org list')
        if (note['manual_item'] == '') != (note['manual_title'] == ''):
            raise SystemExit(f'{file}: a manual needs both its item number and its title')
        fn = functions(plist)
        flat = [x for _, names in fn for x in names if x]
        for o in note['overlays']:
            if o not in ovl:
                raise SystemExit(f'{file}: overlay {o} is not in nui/overlays/overlays.xml')
            # "Games Pac - CRAPS": the program must be one of the module's functions
            prog = ovl[o].rsplit(' - ', 1)[1] if ' - ' in ovl[o] and o.startswith('41/application-pacs/') else None
            if prog and not any(p in flat for p in prog.split()):
                raise SystemExit(f'{file}: overlay "{ovl[o]}" names no function of the module')
        sources = {'name': 'np_standard_modules',
                   'description': 'browser-notes.tsv' if note['description'] else 'hp41.org list'}
        if hp:
            author, sources['author'] = 'Hewlett-Packard', 'HP part number'
        elif authors.get(file):
            author, sources['author'] = authors[file], 'MODULES-provenance.md'
        else:
            author = h['author']
            if author:
                sources['author'] = 'MOD header'
        date = '' if hp else date_of(h['part'], h['copyright'])
        if date:
            sources['date'] = 'MOD header part number' if re.match(r'\d', h['part']) and '.' in h['part'] \
                else 'MOD header copyright'
        manual = note['manual_title']
        item = note['manual_item']
        manual_url = item if item.startswith('http') else LITERATURE + item if item else ''
        if manual:
            sources['manual'] = 'browser-notes.tsv' + ('' if item.startswith('http') else ' (literature.hpcalc.org index)')
        overlays = '; '.join(ovl[o] for o in note['overlays'])
        if overlays:
            sources['overlays'] = 'browser-notes.tsv (nui/overlays)'
        if row is not None:
            if hp:
                raise SystemExit(f'{HP41ORG_MATCH.name}: {file} is an HP module')
            if not author and list_author(row['author']):
                author, sources['author'] = list_author(row['author']), 'hp41.org list'
            if not date and row['date']:
                date, sources['date'] = list_date(row['date']), 'hp41.org list'
            m = match.get(row['name'], {'literature_item': ''})
            if not manual and m['literature_item']:
                manual, manual_url = m['manual_title'], LITERATURE + m['literature_item']
                sources['manual'] = 'hp41org-match.tsv (literature.hpcalc.org index)'
            elif not manual and row['hp41org_manual']:
                manual, sources['manual'] = 'on hp41.org', 'hp41.org list'
                manual_url = item_url(row['hp41org_manual'])    # the module's page in the library, where its manual is
            if not overlays and row['overlay']:
                overlays, sources['overlays'] = 'on hp41.org', 'hp41.org list'
            exact = how[file] == 'file' or any(same_name(row['name'], x) for x in (name, h['title'])) or \
                (row['part'] and same_name(row['part'], h['part']))
        if file == '82143a.mod':
            source, source_url = "Eric Smith's Nonpareil", NONPAREIL_URL
        elif file in converted and converted[file][1].startswith('systemyde'):
            images = ', '.join(re.sub(r'@(\d)$', r' (bank \1)', f) for f in converted[file][0].split())
            source = f'{SYSTEMYDE_SOURCE}, set {converted[file][1].split()[-1]} ({images}, converted to MOD by tools/hp41_rom2mod.py)'
            source_url = SYSTEMYDE_URL
        elif note['v41_entry']:
            source, source_url = f"V41 R9O (V41R9O-Source.zip, {note['v41_entry']})", V41_URL
            sources['source'] = 'browser-notes.tsv'
        elif hp:
            source, source_url = 'V41 R9O (V41R9O-Source.zip, MOD folder)', V41_URL
        elif file in converted:
            source = f'{HP41ORG_SOURCE} ({converted[file][0]}, converted to MOD by tools/hp41_rom2mod.py)'
            source_url = HP41ORG_URL
        else:
            source, source_url = HP41ORG_SOURCE, HP41ORG_URL
        if not hp and row is not None and item_url(row['hp41org_manual']) and source_url == HP41ORG_URL:
            source_url = item_url(row['hp41org_manual'])     # the module's own page, where the list gives it
        if h['part']:
            sources['part'] = 'MOD header'
        entries.append({
            'file': file, 'kind': 'HP' if hp else 'Third party', 'available': 'yes', 'name': name,
            'part': h['part'], 'title': h['title'], 'version': h['version'],
            'author': person_names(author), 'date': date,
            'description': description, 'size': size_text(plist, h),
            'functions': '; '.join(f'XROM {x}: ' + ', '.join(n for n in names if n) for x, names in fn),
            'overlays': overlays, 'overlay_files': ','.join(note['overlays']),
            'manual': manual, 'manual_url': manual_url,
            'source': source, 'source_url': source_url,
            'sha256': hashlib.sha256(data).hexdigest(),
            'hp41org_name': row['name'] if row else '',
            'hp41org_match': '' if row is None else 'exact' if exact else 'close',
            'field_sources': field_sources(sources),
        })
    if notes:
        raise SystemExit(f'{NOTES.name}: no bundled module {", ".join(sorted(notes))}')
    if by_file:
        raise SystemExit(f'{HP41ORG_MATCH.name}: no bundled module {", ".join(sorted(by_file))}')
    # the list's other modules are not available yet, except those left out on purpose (not-bundled.tsv),
    # which are not listed
    rest = [r for r in hp41org if id(r) not in matched]
    excluded = not_bundled()
    for f in excluded:
        if not any(r['rom_file'].casefold() == f.casefold() for r in rest):
            raise SystemExit(f'{NOT_BUNDLED.name}: {f} is not the ROM file of a row left out of the bundle')
    rest = [r for r in rest if r['rom_file'].casefold() not in excluded]
    for r in sorted(rest, key=lambda r: (re.sub(r'^\W+', '', r['name']).casefold(), r['name'])):
        m = match.get(r['name'])
        sources = {'name': 'hp41.org list'}
        author = list_author(r['author'])
        for field, value in (('author', author), ('date', r['date']), ('part', r['part'])):
            if value:
                sources[field] = 'hp41.org list'
        manual = manual_url = overlays = ''
        if m and m['literature_item']:
            manual, manual_url = m['manual_title'], LITERATURE + m['literature_item']
            sources['manual'] = 'hp41org-match.tsv (literature.hpcalc.org index)'
        elif r['hp41org_manual']:
            manual, sources['manual'] = 'on hp41.org', 'hp41.org list'
            manual_url = item_url(r['hp41org_manual'])
        if r['overlay']:
            overlays, sources['overlays'] = 'on hp41.org', 'hp41.org list'
        entries.append({
            'file': '', 'kind': 'Third party', 'available': 'no', 'name': r['name'], 'part': r['part'],
            'title': '', 'version': r['version'], 'author': person_names(author), 'date': list_date(r['date']),
            'description': NOT_AVAILABLE, 'size': '', 'functions': '', 'overlays': overlays,
            'overlay_files': '', 'manual': manual, 'manual_url': manual_url,
            'source': HP41ORG_SOURCE, 'source_url': item_url(r['hp41org_manual']) or HP41ORG_URL, 'sha256': '',
            'hp41org_name': r['name'], 'hp41org_match': '', 'field_sources': field_sources(sources),
        })
    return entries


def field_sources(sources):
    order = ('name', 'author', 'date', 'part', 'description', 'manual', 'overlays')
    return '; '.join(f'{k}: {sources[k]}' for k in order if k in sources)


def tsv(entries):
    lines = ['# Generated by tools/hp41_module_browser.py from the module files, browser-notes.tsv, '
             'hp41org-modules.tsv and hp41org-match.tsv: do not edit.', '\t'.join(COLUMNS)]
    for e in entries:
        for c in COLUMNS:
            if '\t' in e[c] or '\n' in e[c]:
                raise SystemExit(f'{e["file"] or e["name"]}: tab or newline in {c}')
        lines.append('\t'.join(e[c] for c in COLUMNS))
    return '\n'.join(lines) + '\n'


def c_string(s):
    out = '"'
    for ch in s.encode('utf-8'):
        if ch in (0x22, 0x5c):
            out += '\\' + chr(ch)
        elif 0x20 <= ch < 0x7f:
            out += chr(ch)
        else:
            out += f'\\{ch:03o}'
    return out + '"'


C_FIELDS = ('file', 'name', 'part', 'title', 'version', 'author', 'date', 'description', 'size',
            'functions', 'overlays', 'overlay_files', 'manual', 'manual_url', 'source', 'source_url')


def c_source(entries):
    out = ['/* SPDX-License-Identifier: GPL-2.0-or-later',
           ' * Generated by tools/hp41_module_browser.py from the bundled module files,',
           ' * roms/41-modules/browser-notes.tsv and the hp41.org list: do not edit. The',
           ' * HP-41 Modules Browser catalog (hp41_module_browser.h): the bundled modules',
           ' * in np_standard_modules order, then those not available yet. */',
           '#include "hp41_module_browser.h"', '',
           'const np_module_info np_module_infos[] = {']
    for e in entries:
        out.append('  {' + ('true' if e['kind'] == 'HP' else 'false') + ', ' +
                   ('true' if e['available'] == 'yes' else 'false') + ',')
        for f in C_FIELDS:
            out.append(f'   {c_string(e[f])},')
        out[-1] = out[-1][:-1] + '},'
    out.append('};')
    out.append('const unsigned np_module_info_count = sizeof np_module_infos / sizeof np_module_infos[0];')
    return '\n'.join(out) + '\n'


def main():
    ap = argparse.ArgumentParser(description=__doc__.splitlines()[0])
    ap.add_argument('--check', action='store_true', help='fail when an output is not current')
    ap.add_argument('--import-xlsx', metavar='XLSX', help="rewrite hp41org-modules.tsv from a spreadsheet of hp41.org's library")
    args = ap.parse_args()
    if args.import_xlsx:
        import_xlsx(args.import_xlsx)
        return
    entries = build()
    outputs = {CATALOG: tsv(entries), C_OUT: c_source(entries)}
    stale = [p for p, text in outputs.items() if not p.exists() or p.read_text() != text]
    if args.check:
        if stale:
            sys.exit('stale: ' + ', '.join(str(p.relative_to(ROOT)) for p in stale) +
                     ' (run tools/hp41_module_browser.py)')
        print(f'{summary(entries)}, current')
        return
    for p, text in outputs.items():
        p.write_text(text)
    print(f'{summary(entries)}: wrote {CATALOG.relative_to(ROOT)}, {C_OUT.relative_to(ROOT)}')


def summary(entries):
    bundled = sum(e['available'] == 'yes' for e in entries)
    close = [e['file'] + ' = ' + e['hp41org_name'] for e in entries if e['hp41org_match'] == 'close']
    return (f'{len(entries)} modules ({bundled} bundled, {len(entries) - bundled} not available yet, '
            f'{len(not_bundled())} left out; '
            f'{sum(bool(e["hp41org_match"]) for e in entries)} bundled matched to the hp41.org list, '
            f'{len(close)} not exactly)')


if __name__ == '__main__':
    main()
