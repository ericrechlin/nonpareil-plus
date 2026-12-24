#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-2.0-or-later
"""Build a manual-derived HP-67/97 card collection from checked transcriptions.

Each program directory entry is described in `<pac>/programs.json` (written by
hand from the manual: card ID, title, labels, pages). This tool only
automates the mechanical steps:

  stamp <pacdir> <ID>   compile <ID>.transcription to <ID>.listing (ROM-printed
                        mnemonic table), run np-stamp-card to key it into the
                        stock HP-97 ROM, execute <ID>.examples, write the card
                        through the ROM and rerun on fresh HP-97/HP-67 reloads.
                        Sides are published as <ID>.xml and <ID>-2.xml.
  manifest <pacdir>     regenerate manifest.xml and provenance.json hashes from
                        programs.json and the files on disk.

Existing card files are never replaced; delete them deliberately first.
"""
import hashlib
import json
import subprocess
import sys
import xml.etree.ElementTree as ET
from pathlib import Path

ROOT = Path(__file__).resolve().parents[1]
sys.path.insert(0, str(ROOT / 'tools'))
import pac_transcription  # noqa: E402

BUILD = ROOT / 'build/card-pacs-check'
KML = {m: ROOT / f'build/stamp-calculators/{m}/{m}.kml' for m in ('67', '97')}


def sha(path):
    return hashlib.sha256(Path(path).read_bytes()).hexdigest()


def card_status(path):
    """Decode the status the ROM records in a program card's first word.

    Established by writing probe cards through the stock ROM with single
    changes (flags 0-3, display digits, FIX/SCI/ENG, DEG/RAD/GRAD; see
    pacs/manual-transcription/README.md): hex digit 0 side (3/4), 1 single-sided,
    2 flags F0=8 F1=4 F2=2 F3=1, 3 angle (0 DEG, 1 RAD, 2 GRAD), 4 display
    digits, 5-6 format (22 FIX, 00 SCI, 40 ENG).
    """
    word = ET.parse(path).getroot().findtext('word').strip()
    flags = int(word[2], 16)
    return {'side': int(word[0]) - 2,
            'angle': {'0': 'DEG', '1': 'RAD', '2': 'GRAD'}.get(word[3], '?' + word[3]),
            'digits': int(word[4], 16),
            'format': {'22': 'FIX', '00': 'SCI', '40': 'ENG'}.get(word[5:7], '?' + word[5:7]),
            'flags_on': [f for f, bit in ((0, 8), (1, 4), (2, 2), (3, 1)) if flags & bit]}


def status_trailer(status):
    """Scenario lines restoring the manual SET STATUS before the ROM writes the card."""
    assert status['format'] == 'FIX' and status['angle'] in ('DEG', 'RAD'), status
    lines = ['# Restore the manual SET STATUS before the ROM records it on the card.',
             f"fix {status['digits']}", f"key {status['angle']}"]
    for f in range(4):
        lines.append(('setflag' if f in status['flags_on'] else 'clearflag') + f' {f}')
    return '\n'.join(lines) + '\n'


def program_meta(pacdir, ident):
    meta = json.loads((Path(pacdir) / 'programs.json').read_text())
    return next(p for p in meta['programs'] if p['id'] == ident)


def stamp(pacdir, ident):
    pacdir = Path(pacdir)
    listing = pacdir / f'{ident}.listing'
    status = program_meta(pacdir, ident)['status_at_load']
    scenario = pacdir / f'{ident}.stamp.examples'
    scenario.write_text((pacdir / f'{ident}.examples').read_text() + status_trailer(status))
    steps, text = pac_transcription.compile_listing(pacdir / f'{ident}.transcription')
    listing.write_text(text)
    files = program_meta(pacdir, ident)['card_files']
    out = pacdir / files[0]
    side2 = pacdir / (files[1] if len(files) > 1 else out.stem + '-2.xml')
    for p in (out, side2, Path(str(out) + '.side2.xml')):
        if p.exists():
            raise SystemExit(f'refusing to replace existing {p}')
    result = subprocess.run([str(BUILD / 'np-stamp-card'), str(KML['97']), str(listing),
                             str(scenario), str(out), str(KML['67'])],
                            capture_output=True, text=True, timeout=600)
    sys.stderr.write(result.stderr)
    if result.returncode:
        raise SystemExit(f'{ident}: np-stamp-card failed')
    second = Path(str(out) + '.side2.xml')
    if second.exists():
        second.rename(side2)
    recorded = card_status(out)
    expected = {k: status[k] for k in ('angle', 'digits', 'format', 'flags_on')}
    got = {k: recorded[k] for k in expected}
    if got != expected:
        raise SystemExit(f'{ident}: card records {got}, manual SET STATUS {expected}')
    print(f'{ident}: {len(steps)} steps, sides: {out.name}' + (f', {side2.name}' if side2.exists() else ''))


def manifest(pacdir):
    pacdir = Path(pacdir)
    meta = json.loads((pacdir / 'programs.json').read_text())
    lib = ET.Element('library', version='1')
    ET.SubElement(lib, 'pac', id=meta['pac_id'], name=meta['pac_name'])
    old = {}
    if (pacdir / 'manifest.xml').exists():
        old = {c.findtext('file'): c for c in ET.parse(pacdir / 'manifest.xml').getroot().findall('card')}
    for p in meta['programs']:
        if p['status'] != 'verified-selected-published-examples' or p.get('verification_manifest'):
            continue
        if p.get('legacy'):
            # Earlier checkpoint entries keep their reviewed manifest metadata verbatim.
            for f in p['card_files']:
                lib.append(old[f])
            continue
        files = p['card_files']
        for n, f in enumerate(files, 1):
            card = ET.SubElement(lib, 'card', kind='hp67-xml')
            ET.SubElement(card, 'pac').text = meta['pac_id']
            ET.SubElement(card, 'id').text = old[f].findtext('id') if f in old else Path(f).stem
            ET.SubElement(card, 'file').text = f
            title = p['title'] + (f' (side {n}/{len(files)})' if len(files) > 1 else '')
            ET.SubElement(card, 'title').text = f"{p['card_id']} {title}"
            ET.SubElement(card, 'steps').text = str(min(112, p['instruction_count'] - 112 * (n - 1)))
            ET.SubElement(card, 'provenance').text = (
                f"Transcribed {p['instruction_count']} instructions from the HP-97 listing in the "
                f"{meta['manual_short']} (PDF pages {', '.join(map(str, p['listing_pdf_pages']))}). "
                "Keyed, printed back and written to a card using the HP-97 ROM.")
            for key in 'ABCDE':
                upper, lower = p['labels'].get(key, ''), p['labels'].get(key.lower(), '')
                text = upper + (f'; f: {lower}' if lower else '')
                if text:
                    # native/card_library.c limits each label to under 40 bytes.
                    if len(text.encode()) >= 40:
                        raise SystemExit(f"{p['id']} label {key} is {len(text.encode())} bytes: {text}")
                    ET.SubElement(card, 'label', key=key).text = text
    other = meta.get('other_cards')
    if other:
        lib.extend(c for name, c in old.items() if name.startswith(other))
    ET.indent(lib)
    (pacdir / 'manifest.xml').write_text("<?xml version='1.0' encoding='utf-8'?>\n" +
                                         ET.tostring(lib, encoding='unicode') + '\n')
    # Hash only files that belong to listed programs (verified or excluded) plus
    # the collection metadata; in-progress files in the directory are ignored.
    ids = [p['id'] for p in meta['programs']]
    media = {f for program in meta['programs'] for f in program.get('card_files', [])}
    metadata = {'manifest.xml', 'programs.json'}
    metadata.update(p['verification_manifest'] for p in meta['programs'] if p.get('verification_manifest'))
    names = sorted(f.name for f in pacdir.iterdir()
                   if f.is_file() and (f.name in media or f.name in metadata or
                                       any(f.name.startswith(i + '.') or f.name.startswith(i + '-')
                                           for i in ids)))
    prov = {
        'manual_url': meta['manual_url'],
        'manual_sha256': sha(ROOT / meta['manual']),
        'mnemonic_table_sha256': sha(ROOT / 'pacs/manual-transcription/hp97-mnemonics.tsv'),
        'method': ('Printed HP-97 listings transcribed visually from the primary scan; compiled through '
                   'the ROM-printed mnemonic table; stock HP-97 ROM key entry, PRINT: PRGM print-back '
                   'equal to the transcription, published-example execution, ROM magnetic write and '
                   'fresh HP-97/HP-67 reload. No constructed card or program words.'),
        'source_hashes': {n: sha(pacdir / n) for n in names},
    }
    if (pacdir / 'provenance.json').exists():
        # Keep collection-specific keys (e.g. an earlier checkpoint's method).
        for k, v in json.loads((pacdir / 'provenance.json').read_text()).items():
            prov.setdefault(k, v)
    (pacdir / 'provenance.json').write_text(json.dumps(prov, indent=2, ensure_ascii=False) + '\n')
    print(f'manifest: {len(lib.findall("card"))} sides; {len(names)} hashed files')


def main():
    if len(sys.argv) == 3 and sys.argv[1] == 'status':
        print(card_status(sys.argv[2]))
    elif len(sys.argv) == 4 and sys.argv[1] == 'stamp':
        stamp(sys.argv[2], sys.argv[3])
    elif len(sys.argv) == 3 and sys.argv[1] == 'manifest':
        manifest(sys.argv[2])
    else:
        raise SystemExit(__doc__)


if __name__ == '__main__':
    main()
