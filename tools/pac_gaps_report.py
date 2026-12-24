#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-2.0-or-later
"""Write doc/native/pac-gaps.md: every application pac that is incomplete or
unverified, and every magnetic card still missing a usable image,
from the repository's own records:

- pacs/cards-*/programs.json (program counts, verified/remaining/excluded),
- pacs/card-art/inventory.json (per shipped side: art, image-unusable, image-supplied, image-located, no-image).

The reasons for each unverified program are summarised from the
collection's verification README and linked. Run after changing either source:

    python3 tools/pac_gaps_report.py          # rewrite the document
    python3 tools/pac_gaps_report.py --check  # CTest pac-gaps-doc: fail if stale
"""
import argparse
import json
import re
import sys
from pathlib import Path

ROOT = Path(__file__).resolve().parents[1]
DOC = ROOT / 'doc/native/pac-gaps.md'
VERIFIED = ('verified-selected-published-examples', 'verified-executable')

# Collections without a programs.json, from their READMEs.
NO_PROGRAMS_JSON = {
    'cards-hp65-ee1': ('HP-65 EE 1 (archived card data)',
                            'All 35 numbered programs on 40 sides plus a corrected program 18', None),
    'cards-hp65-standard': ('HP-65 Standard Pac', 'All 20 archived programs (19 numbered positions in two editions)', None),
    'cards-hp67-standard': ('HP-67 Standard, Rev D manual edition', '14 of 15 (04, 10 and 13 each with one illegible listing cell settled by a published example)', 'settled by the manual\'s formula, not verified: 03'),
    'cards-hp97-standard': ('HP-97 Standard, Rev C manual edition', '14 of 15 (04, 10 and 13 each with one illegible listing cell settled by a published example)', 'settled by the manual\'s formula, not verified: 03'),
}

# Collections that add to a pac covered elsewhere: their own counts would mislead.
COVERAGE_OVERRIDES = {
    'cards-hp67-97-games': '19 of 19: 10 from the archive, 9 from the manual listings',
}

# Programs in the library that are not verified: what does not agree with the book, summarised from the
# verification records, and what would settle it.
GAPS = [
    ('HP-65 Electrical Engineering Pac 2', '05, 10, 15, 20, 25 (22 of 27 verified)',
     '05: example 2 as printed (cards 1, 2, 3) does not give the printed answer, which only the branch without card 2 gives; '
     '10: the RCL 3 correction follows the operands required by the formula, and no published example reaches it; '
     '15: the printed keystrokes need a register set that no step of the manual sets. Storing 1 in R8 before A gives both printed answers; '
     '20: card 2 as printed does not reproduce the printed results. With |Δ|² in X before A every printed value of cards 2 and 3 matches; '
     '25: the listing pattern settles R/S on 25A1 and the T22 formula settles division on 25A2. The reverse direction has no published example',
     'pacs/verification-hp65-ee2/README.md',
     '05: which case example 2 means (its printed 1.64×10⁻³ is exactly what the uniform-current branch gives, without card 2); '
     '15 and 20: an errata sheet from HP'),
    ('HP-65 Machine Design Pac 1', '03, 04 (33 of 35 verified)',
     '03 uses g NOP at step 76, matching the padding. 04 uses the printed g roll down code at step 34. Both rolls give the same solution',
     'pacs/verification-hp65-machine/README.md',
     '—'),
    ('HP-65 Navigation Pac 1', '27 (25 of 27 verified; 04 settled by the manual\'s formula, below)',
     '27 (Star Almanac Cards): the manual prints only a skeleton program and a table of star positions. The card has the skeleton\'s steps and no data; '
     'the user inserts a star\'s four values. Cards 17A1 to 17A8 of the same pac hold HP\'s ready-made data',
     'pacs/verification-hp65-navigation/README.md',
     '—'),
    ('HP-67/97 Standard Pac (archive)', '14 Moon Rocket Lander, 15 Diagnostic (13 of 15 verified)',
     '14 has no game played through against the book; 15: the archive copy lacks two HP-97 manual instructions although its final display matches. '
     'Both programs are also in the HP-67 Rev D and HP-97 Rev C manual-edition collections',
     'pacs/cards-hp67-97-standard/README.md',
     'the original HP-97 Diagnostic card would show whether the archive copy or the manual is the factory program'),
    ("HP-67/97 Users' Library Solutions: Calendars", '05 In What Year Is a Given Date an M-Day (12 of 14 cards run their examples)',
     '05: for months after February the program gives other years than the book, so examples 1, 3 and 5 do not come out; 2 and 4 do. '
     'The listing is exactly as printed. A label between CLX and the next number turns the stack lift back on, which the program does not expect',
     'pacs/programs-ul-6797/calendars/README.md',
     'the same examples on a real HP-67 or HP-97, or a corrected listing'),
]


def manifest_pac_name(d):
    m = d / 'manifest.xml'
    if not m.is_file():
        return None
    found = re.search(r'<pac\b[^>]*\bname="([^"]+)"', m.read_text())
    return found.group(1) if found else None


def collections():
    rows = []
    for d in sorted((ROOT / 'pacs').glob('cards-*')):
        f = d / 'programs.json'
        if not f.is_file():
            if d.name in NO_PROGRAMS_JSON:
                name, coverage, gap = NO_PROGRAMS_JSON[d.name]
                rows.append((d.name, name, coverage, gap or '—'))
            continue
        j = json.loads(f.read_text())
        progs = [p for p in j.get('programs', []) if isinstance(p, dict)]
        total = j.get('program_count') or j.get('total_programs')
        numbers = {p.get('number') or p.get('program') or p.get('id') for p in progs if p.get('status') in VERIFIED}
        verified = j.get('verified_program_count') or len(numbers)
        name = j.get('pac') or j.get('pac_name') or manifest_pac_name(d) or d.name
        remaining = j.get('remaining_programs') if isinstance(j.get('remaining_programs'), list) else []
        excluded = j.get('excluded_programs') if isinstance(j.get('excluded_programs'), list) else []
        excluded += [p.get('number') for p in progs if p.get('status', '').startswith('excluded')]
        coverage = COVERAGE_OVERRIDES.get(d.name) or (f'{verified} of {total}' if total else f'{verified}')
        unverified = j.get('unverified_programs', [])
        gap = []
        if d.name in COVERAGE_OVERRIDES:
            excluded, remaining = [], []
        if d.name == 'cards-hp65-machine':
            gap.append('03 corrects the trailing NOP code, and 04 keeps the printed roll code')
        elif excluded or unverified:
            gap.append('in the library, not verified: ' + ', '.join(f'{n:02d}' for n in sorted(set(excluded) | set(unverified))))
        if remaining:
            gap.append('not loaded ' + ', '.join(f'{n:02d}' if isinstance(n, int) else str(n) for n in remaining))
        if j.get('formula_settled_programs'):
            gap.append('settled by the manual\'s formula, not verified: ' + ', '.join(f'{n:02d}' for n in j['formula_settled_programs']))
        rows.append((d.name, name, coverage, '; '.join(gap) or '—'))
    return rows


def sides():
    inv = json.loads((ROOT / 'pacs/card-art/inventory.json').read_text())['sides']
    layout = re.compile(r'spans more than one key|overlap|pitch off its key|between keys')
    none = [s for s in inv if s['status'] == 'no-image']
    scan = [s for s in inv if s['status'] == 'image-unusable' and not layout.search(s['reason'])]
    shape = [s for s in inv if s['status'] == 'image-unusable' and layout.search(s['reason'])]
    supplied = [s for s in inv if s['status'] == 'image-supplied']
    located = [s for s in inv if s['status'] == 'image-located']
    return inv, none, scan, shape, supplied, located


def formula_settled():
    """Every program loaded under status settled-manual-formula: a printed step that no published
    example runs, settled by the manual's formula or note on a constructed case (Nov 15 2026)."""
    rows = []
    for folder in sorted((ROOT / 'pacs').glob('verification-hp65-*')):
        ev = folder / 'evidence.json'
        if not ev.is_file():
            continue
        name = json.loads((folder / 'inventory.json').read_text()).get('pac_name', folder.name)
        for prog in json.loads(ev.read_text())['programs']:
            for f in prog.get('formula_settlement', []):
                chosen = f['printed_code'] if f['use'] == 'code' else f['printed_keys_code']
                rows.append((f"{name} {prog['number']:02d}", f"card {f['side']}, step {f['step']}: code {chosen} "
                             f"({f['use'].upper()} column)", f['formula'],
                             f"`{(folder / f['constructed_scenario']).relative_to(ROOT)}`", f['rejected'],
                             str((folder / 'README.md').relative_to(ROOT))))
    cells = json.loads((ROOT / 'pacs/standard-identities/normalized/resolved-cells.json').read_text())['cells']
    for c in cells:
        if c.get('status') == 'settled-manual-formula':
            rows.append((f"HP-67 and HP-97 Standard manual editions {c['program']:02d}",
                         f"step {c['slot']}: {c['resolved']} (printed illegibly)", c['formula'], c['constructed_case'],
                         c['rejected'], 'doc/native/standard-pac-identities.md'))
    return rows


def render():
    rows = collections()
    inv, none, scan, shape, supplied, located = sides()
    art = sum(1 for s in inv if s['status'] in ('art', 'image-supplied', 'image-located'))
    out = ['# Application pacs: what is not verified',
           '',
           'This lists every application pac that is not complete',
           'or not fully verified, and every magnetic card that still has no usable picture',
           'of the printed card, so that you can supply what is missing. It is generated',
           'from the repository\'s own records by `tools/pac_gaps_report.py`; CTest',
           '`pac-gaps-doc` fails when those records change and this page is not updated.',
           '',
           '"Verified" means: the program was keyed from the HP manual\'s listing (or taken',
           'from an exact archive copy) and the manual\'s published examples run with the',
           'printed results on a fresh calculator. It does not mean every path of every',
           'program was exercised. "Settled by the manual\'s formula" is a separate, weaker',
           'status, listed in its own section below.',
           '',
           'The programs are Hewlett-Packard\'s. Teenix and Greendyk transcribed many of them.',
           '',
           '## Programs in the library that do not agree with their book, or could not be checked',
           '',
           'Every program of the 25 requested pacs (15 HP-65, 10 HP-67/97) is in the card library.',
           'These are not verified, and each card\'s description says why; every other program of',
           'those pacs is verified. They are included so that others can correct them. The last line is',
           'a program of a Users\' Library Solutions book, which is not one of the 25 pacs.',
           '',
           '| Pac | Programs | What does not agree | What would help | Record |',
           '| --- | --- | --- | --- | --- |']
    for pac, progs, why, record, helps in GAPS:
        out.append(f'| {pac} | {progs} | {why} | {helps} | [{Path(record).name}](../../{record}) |')
    settled = formula_settled()
    out += ['',
            '## Loaded but settled by the manual\'s formula, not verified',
            '',
            'Each of these programs has one printed step that no published example runs and',
            'that the listing prints ambiguously. The manual\'s own formula or note decides it,',
            'checked on a case worked out independently and run on the calculator ROM, where',
            'every other reading fails. They are loaded under this separate status, never',
            'counted as verified: please overrule any of them.',
            '',
            '| Program | Step and reading | Formula or note | Constructed case | Rejected readings | Record |',
            '| --- | --- | --- | --- | --- | --- |']
    for prog, step, formula, case, rejected, record in settled:
        out.append(f'| {prog} | {step} | {formula} | {case} | {rejected} | [{Path(record).name}](../../{record}) |')
    out += ['',
            '## Every card collection',
            '',
            '| Collection | Pac | Programs verified | Gaps |',
            '| --- | --- | --- | --- |']
    for name, pac, coverage, gap in rows:
        out.append(f'| `{name}` | {pac} | {coverage} | {gap} |')
    out += ['',
            '## Cards without a usable picture',
            '',
            f'Of {len(inv)} card sides in the library, {art} show the printed card on the card',
            f'band. The other {len(none) + len(scan) + len(shape)} fall back to typeset text:',
            '',
            f'- **{len(none)} have no picture in any manual we have.** A scan or photo of the',
            '  physical card would let them show the printed card.',
            f'- **{len(scan)} have a picture we could not read** (printed ID not found, or labels',
            '  not where expected). A clearer scan may help.',
            f'- **{len(shape)} have a good picture whose label layout the card band cannot',
            '  express yet** (a label spanning two keys, or overlapping label rows). That is',
            '  a limit of our card band, not of the scan; nothing is needed from you.',
            '',
            '### No picture in any manual',
            '',
            '| Collection | Card | Title | Manual |',
            '| --- | --- | --- | --- |']
    for s in none:
        out.append(f"| `{s['collection']}` | {s['id']} | {s['title']} | {s['manual']} |")
    out += ['',
            '### Picture found but not readable',
            '',
            '| Collection | Card | Printed ID | Manual, page | Problem |',
            '| --- | --- | --- | --- | --- |']
    for s in scan:
        out.append(f"| `{s['collection']}` | {s['id']} | {s.get('printed_id') or '—'} | {s['manual']} p.{s.get('page')} | {s['reason']} |")
    if not scan:
        out.append('| — | — | — | — | none: see the supplied images below |')
    out += ['',
            '### Closed: readable scans and photographs supplied',
            '',
            f'{len(supplied)} sides have drawings based on supplied images of the physical cards.',
            '600 dpi scans of 18 of those sides were made on',
            '2026-11-17. Drawings for 13 HP-65 Electrical Engineering Pac 2 sides follow the photograph',
            'of the original cards.',
            '',
            '| Collection | Card | Printed ID |',
            '| --- | --- | --- |']
    for s in supplied:
        out.append(f"| `{s['collection']}` | {s['id']} | {s.get('printed_id') or '—'} |")
    out += ['',
            '### Closed: picture located by hand in a pinned manual',
            '',
            "The HP-67 Standard Pac's English-SI Conversions card SD-12B (one card, two independent programs; its",
            'second side is read with the card turned upside down) is pictured on page 12-01 (PDF 82) of',
            'hp67-pac-standard-en.pdf, which no detection found; the second side is drawn as the same card turned',
            '180 degrees.',
            '',
            '| Collection | Card | Printed ID |',
            '| --- | --- | --- |']
    for s in located:
        out.append(f"| `{s['collection']}` | {s['id']} | {s.get('printed_id') or '—'} |")
    out += ['',
            '### Good picture, layout not supported yet',
            '',
            '| Collection | Cards |',
            '| --- | --- |']
    by = {}
    for s in shape:
        by.setdefault(s['collection'], []).append(s['id'])
    for c, ids in sorted(by.items()):
        out.append(f"| `{c}` | {', '.join(ids)} |")
    out += ['',
            'Per-side details (page, crop, the exact reason) are in',
            '[pacs/card-art/inventory.json](../../pacs/card-art/inventory.json).',
            '']
    return '\n'.join(out)


def main():
    ap = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    ap.add_argument('--check', action='store_true')
    a = ap.parse_args()
    text = render()
    if a.check:
        if not DOC.is_file() or DOC.read_text() != text:
            print(f'FAIL {DOC.relative_to(ROOT)} is stale; run tools/pac_gaps_report.py')
            return 1
        print(f'PASS {DOC.relative_to(ROOT)} matches the pac and card-art records')
        return 0
    DOC.write_text(text)
    print(f'wrote {DOC.relative_to(ROOT)}')
    return 0


if __name__ == '__main__':
    sys.exit(main())
