#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-2.0-or-later
"""HP-67/97 Users' Library Solutions books as Program Library listings.

    ul_6797.py check BOOK [--build BUILD] [--only STEM]
    ul_6797.py page BOOK PAGE [--dpi N]        render one book page to a PNG (for reading)

Layout (pacs/programs-ul-6797/<book>/):
    README.md                    provenance: manual file, SHA-256, part number, pages
    <model>/NN Title.txt         the listing as printed (model 67 or 97: whichever
                                 keyboard its key codes are; the form's "67 Program
                                 Listing" header does not say)
    <model>/NN Title.script      the book's worked example(s), keyed in RUN mode
    <model>/NN Title.formula.py  only where the book has no worked example: prints
                                 the script's "keys: ... => value" lines from the
                                 program's documented formula (formula-settled)
    <other>/NN Title.txt         generated twin for the other model (do not edit)
    <other>/NN Title.script      copied from the printed model's script unless a
                                 hand-written one exists there (keys differ: FIX,
                                 DEG ...)

check, for every listing of BOOK:
  1. every step's key codes are an instruction of its model
     (pacs/manual-transcription/hp67-hp97-keycodes.tsv, derived from the ROMs);
  2. KEY ENTRY against KEY CODE: each step's codes are decoded to the HP-97
     printer mnemonic for the same program byte (hp97-mnemonics.tsv, printed by
     the ROM) and compared with the transcribed KEY ENTRY text, after the
     spelling rules below; a mismatch is listed for a second look at the page
     (a digit misread in one column shows up here);
  3. writes the twin listing for the other model;
  4. the listing and its twin load and verify on the emulated 67 and 97, and
     the example script passes on both (np-program-loader-test);
  5. a formula-settled program's .formula.py output equals its script.
"""
import argparse
import re
import shutil
import subprocess
import sys
import tempfile
from pathlib import Path

ROOT = Path(__file__).resolve().parents[1]
sys.path.insert(0, str(ROOT / 'tools'))
import hp6797_keycodes as kc  # noqa: E402

SOURCE = ROOT / 'pacs/programs-ul-6797'
MANUALS = ROOT / 'pacs/manuals-ul-6797'
MNEMONICS = ROOT / 'pacs/manual-transcription/hp97-mnemonics.tsv'
MODELS = ('67', '97')
STEP = re.compile(r'^(\d{3})\s{2,}(.*?)\s{2,}(-?\d{1,2}(?:\s+-?\d{1,2})*)\s*(?:#.*)?$')


def printer_mnemonics():
    """{normalized 97 codes: printer mnemonic}"""
    out = {}
    for line in MNEMONICS.read_text(encoding='utf-8').splitlines():
        if line and not line.startswith('#'):
            m, codes = line.split('\t')
            out[kc.norm(codes)] = m
    return out


# Spelling rules for comparing a book's KEY ENTRY with the ROM's printer
# mnemonic: both are reduced to the same letters. Books write the keys pressed
# ("f STF 2", "LBL A", "f X=Y", "h RTN"); the printer writes "SF2", "*LBLA", "X=Y?".
SYNONYMS = [
    (r'−', '-'),                                            # a Unicode minus first (STO − 4)
    # keystroke spellings where the shift key matters (before it is dropped): the 67's
    # g-shifted trig keys are the inverses, f GTO is GSB, g RAD is D→R
    (r'^G\s+(SIN|COS|TAN)$', r'\1⁻¹'), (r'^F\s+GTO\s*', 'GSB'), (r'^G\s+RAD$', 'D→R'),
    (r'^(?:[FGH]\s+)?→H$', 'HMS→'), (r'^(?:[FGH]\s+)?→?H\.MS$', '→HMS'), (r'^(?:[FGH]\s+)?Y\^X$', 'Yˣ'),
    (r'^\*$', '×'), (r'^\*', ''), (r'^[FGH]\s+', ''), (r'^[FGH](?=-X-)', ''),   # the shift key the book writes
    # HP-67 form spellings: ↑ is ENTER, -x- is the 67's PRINTx (a pause), f DSZ /
    # f ISZ are DSZ I / ISZ I, h ST I / h RC I store and recall I, (i) is i, R← is
    # →R and H← is HMS→ (the 67's key legends).
    (r'^↑$', 'ENT'), (r'^-\s*X\s*-$', 'PRTX'), (r'-X-', 'PRTX'), (r'^(DSZ|ISZ)$', r'\1I'), (r'^ST\s*I$', 'STOI'), (r'^RC\s*I$', 'RCLI'),
    (r'\(I\)', 'I'), (r'^R←$', '→R'), (r'^H←$', 'HMS→'),
    # more HP-67 keyboard legends: x:y and x:I exchange, E↑ is ENTER, PAUSE,
    # MERGE, R→P is →P and R←P is →R.
    (r':', '<>'), (r'^E↑$', 'ENT'), (r'^PAUSE$', 'PSE'), (r'^MERGE$', 'MRG'),
    (r'^R→P$', '→P'), (r'^R←P$', '→R'), (r'^↓$', 'R↓'),
    # LASTX, CL REG, (STI)/(RCI); a bare A-E or a-e on an HP-67 form is the key
    # that records GSB to it.
    (r'^W/DATA$', 'WDTA'), (r'^STK$', 'PRST'), (r'^(RCL\s*)?E\+$', r'\1Σ+'), (r'^DIVIDE$', '÷'),
    (r'^P\s*EX\s*S$', 'P⇄S'),
    # lower-case x for ×, x<->y, P→S / P←S for P⇄S, atan / asin, ↑ for R↑ (on a
    # form whose key codes are R↑'s)
    (r'^X$', '×'), (r'^X<->Y$', 'X<>Y'), (r'^P(→|←)S$', 'P⇄S'), (r'^ATAN$', 'TAN⁻¹'), (r'^ASIN$', 'SIN⁻¹'), (r'^ACOS$', 'COS⁻¹'), (r'^LAST\s*X$', 'LSTX'), (r'^LN\s*X$', 'LN'), (r'^RS$', 'R/S'), (r'^RCL\s*Σ\+$', 'RCLΣ'), (r'^CL\s*REG$', 'CLRG'), (r'^\(?ST\s*I\)?$', 'STOI'), (r'^\(?RC\s*I\)?$', 'RCLI'),
    (r'^([A-E])$', r'GSB\1'),
    (r'(?<=\D)0(?=\d$)', ''),                               # STO × 01 -> STO×1
    (r'\b(LBL|GTO|GSB)\s*F\s*(?=[A-E]$)', r'\1'),          # LBL f a, GSBfe -> LBLa, GSBe
    (r'\s+', ''), (r'[≷⇄⇆↔]', '<>'), (r'^XY$|^X<>Y$|^XEXY$', 'X<>Y'),
    (r'^STO(?=[-+×÷X*/])', 'ST'), (r'^RCL(?=[-+×÷X*/])', 'RC'),
    (r'STF', 'SF'), (r'CLF', 'CF'), (r'FRAC', 'FRC'), (r'PRINTX|PRTX|PRINT:X', 'PRTX'), (r'SPACE', 'SPC'),
    (r'ENTER↑?|ENT↑?', 'ENT'), (r'SQRT', '√X'), (r'Π', 'PI'),
    (r'÷', '/'), (r'×', '*'), (r'−', '-'), (r'\?', ''),
]


def reduce(text):
    t = text.upper()
    for a, b in SYNONYMS:
        t = re.sub(a, b, t)
    return t


def parse(path):
    """(header lines, [(line number, step, key entry, codes)]) of a listing."""
    header, steps = [], []
    for n, line in enumerate(path.read_text(encoding='utf-8').splitlines(), 1):
        if not line.strip():
            continue
        if line.startswith('#'):
            if not steps:
                header.append(line)       # SET STATUS and other notes: kept in the twin
            continue
        if re.match(r'^(model|title|source)\s*:', line):
            header.append(line)
            continue
        # a code written without a space before a negative code ("16-53")
        parts = re.split(r'(\s{2,})', line)
        if len(parts) > 2:
            parts[-1] = re.sub(r'(?<=\d)-(?=\d)', ' -', parts[-1])
            line = ''.join(parts)
        m = STEP.match(line)
        if not m:
            raise ValueError(f'{path.name}:{n}: not "NNN  KEY ENTRY  CODES": {line!r}')
        steps.append((n, int(m.group(1)), m.group(2).strip(), m.group(3)))
    return header, steps


def model_of(header):
    for line in header:
        if line.startswith('model:'):
            return line.split(':', 1)[1].strip()
    return None


def check_listing(path, by_codes, by_byte, printed):
    problems, notes = [], []
    header, steps = parse(path)
    model = model_of(header)
    if model not in MODELS:
        return [f'{path.name}: model must be 67 or 97'], notes
    if not any(h.startswith('title:') for h in header):
        problems.append(f'{path.name}: no title:')
    other = '97' if model == '67' else '67'
    for i, (n, step, entry, codes) in enumerate(steps, 1):
        if step != i:
            problems.append(f'{path.name}:{n}: step {step}, expected {i:03d}')
        byte = by_codes[model].get(kc.norm(codes))
        if byte is None:
            alt = ' (they are HP-%s codes)' % other if kc.norm(codes) in by_codes[other] else ''
            problems.append(f'{path.name}:{n}: step {step:03d} codes {codes} are not an HP-{model} instruction{alt}')
            continue
        name = printed.get(kc.norm(by_byte[byte].get('97', '')), '')
        if name and reduce(entry) != reduce(name):
            notes.append(f'{path.name}:{n}: step {step:03d} KEY ENTRY "{entry}" vs ROM "{name}" for {codes}: look again')
    return problems, notes


def run_loader(build, directory, *, repeat_readback):
    command = [str(build / 'np-program-loader-test'), str(ROOT / 'build/all-calculators'), '--listings']
    if not repeat_readback:
        command.append('--no-repeat-readback')
    out = subprocess.run([*command, str(directory)], capture_output=True, text=True)
    return out.returncode, out.stdout + out.stderr


def check(book, build, only=None, verify=False):
    folder = SOURCE / book

    def emit(path, text):
        # --verify (CTest): the committed generated file must be what check writes.
        if verify:
            if not path.exists() or path.read_text(encoding='utf-8') != text:
                problems.append(f'{path.relative_to(ROOT)} is not what tools/ul_6797.py generates (run check)')
        else:
            path.write_text(text, encoding='utf-8')
    if not folder.is_dir():
        raise SystemExit(f'no {folder}')
    by_codes, by_byte = kc.load()
    printed = printer_mnemonics()
    problems, notes, listings = [], [], []
    for model in MODELS:
        for path in sorted((folder / model).glob('*.txt')):
            if only and not (path.stem == only or path.stem.startswith(only + ' ') or path.stem.startswith(only)):
                continue
            text = path.read_text(encoding='utf-8')
            if '# generated by tools/ul_6797.py' in text:
                continue
            if re.search(r'[;\\$"#\[\]]', path.name):
                problems.append(f'{path.name}: a file name may not hold ; \\ $ " # [ ] (CMake lists and paths break): use ","')
            p, n = check_listing(path, by_codes, by_byte, printed)
            problems += p
            notes += n
            listings.append((model, path))
    if problems:
        print('\n'.join('FAIL ' + p for p in problems))
        print(f'FAIL: {len(problems)} problem(s) in the transcription; nothing generated')
        return 1
    # Twins, and the scripts beside them.
    for model, path in listings:
        other = '97' if model == '67' else '67'
        twin = folder / other / path.name
        twin.parent.mkdir(exist_ok=True)
        if twin.exists() and '# generated by tools/ul_6797.py' not in twin.read_text(encoding='utf-8'):
            problems.append(f'{twin.relative_to(ROOT)} exists and is not generated: one program, one printed listing')
            continue
        header, steps = parse(path)
        loader_text = '\n'.join(header) + '\n' + '\n'.join(f'{s:03d}  {e}  {c}' for _, s, e, c in steps) + '\n'
        translated = kc.translate(loader_text, other)
        lines = translated.splitlines()
        lines.insert(1, f'# generated by tools/ul_6797.py from ../{model}/{path.name} (the HP-{model} listing as printed); do not edit')
        src = next(i for i, l in enumerate(lines) if l.startswith('source:'))
        lines.insert(src + 1, f'source: HP-{other} key codes for the same program bytes '
                              '(tools/hp6797_keycodes.py; pacs/manual-transcription/hp67-hp97-keycodes.tsv)')
        emit(twin, '\n'.join(lines) + '\n')
        script, twin_script = path.with_suffix('.script'), twin.with_suffix('.script')
        if script.exists() and (not twin_script.exists() or '# copied by tools/ul_6797.py' in twin_script.read_text(encoding='utf-8')):
            body = script.read_text(encoding='utf-8').replace(f'model: {model}', f'model: {other}', 1)
            if other == '67':
                # The 67 has no printer: the 97's print-mode switch (switch 1 on the 97
                # is W/PRGM-RUN on the 67) and its print: checks are left out.
                lines = body.split('\n')
                kept = [l for l in lines if not re.match(r'\s*(switch:\s*1\s|print:)', l)]
                if len(kept) != len(lines):
                    kept.insert(1, '# (the 97 script without its printer switch and print: lines)')
                body = '\n'.join(kept)
            emit(twin_script, f'# copied by tools/ul_6797.py from ../{model}/{script.name}\n' + body)
    # Generated twins and copied scripts whose source is gone (a renamed listing).
    for model in MODELS:
        for f in list((folder / model).glob('*')):
            if f.suffix not in ('.txt', '.script') or not f.is_file():
                continue
            first = f.read_text(encoding='utf-8').splitlines()[:2]
            m = next((re.search(r'(?:generated|copied) by tools/ul_6797.py from \.\./(\d\d)/(.+?\.(?:txt|script))', l) for l in first
                      if 'by tools/ul_6797.py from' in l), None)
            if m and not (folder / m.group(1) / m.group(2)).exists():
                if verify:
                    problems.append(f'{f.relative_to(ROOT)}: its source ../{m.group(1)}/{m.group(2)} is gone (run check)')
                    continue
                f.unlink()
                print(f'removed {f.relative_to(ROOT)}: its source ../{m.group(1)}/{m.group(2)} is gone')
    # Formula-settled scripts.
    for model, path in listings:
        formula = path.with_name(path.stem + '.formula.py')
        if formula.exists():
            want = subprocess.run([sys.executable, str(formula)], capture_output=True, text=True, check=True).stdout
            have = '\n'.join(l for l in path.with_suffix('.script').read_text(encoding='utf-8').splitlines()
                             if l.startswith('keys:')) + '\n'
            if [l.split('=>')[1].strip() for l in want.splitlines() if '=>' in l] != \
               [l.split('=>')[1].strip() for l in have.splitlines() if '=>' in l]:
                problems.append(f'{path.name}: the script\'s values are not what {formula.name} computes')
        elif not path.with_suffix('.script').exists() and not any(
                f'load: {path.name}' in sc.read_text(encoding='utf-8') or f'card: {path.name}' in sc.read_text(encoding='utf-8')
                for sc in path.parent.glob('*.script')):
            # A later card is checked by the script that loads it ("load: NN ... .txt").
            problems.append(f'{path.name}: no example script, no .formula.py, and no script loads it')
    # Load and run everything on both models.
    for model in MODELS:
        with tempfile.TemporaryDirectory(prefix='np-ul-') as tmp:
            wanted = {f.name for f in (folder / model).iterdir()
                      if f.suffix in ('.txt', '.script') and (not only or f.stem.startswith(only))}
            # with --only, also the listings its scripts load: or card:
            for name in list(wanted):
                if name.endswith('.script'):
                    for l in (folder / model / name).read_text(encoding='utf-8').splitlines():
                        m = re.match(r'(?:load|card):\s*(.+?)\s*$', l)
                        if m and (folder / model / m.group(1)).exists():
                            wanted.add(m.group(1))
            for name in wanted:
                shutil.copy(folder / model / name, tmp)
            # The loader already verifies every stored step through the ROM.
            # program-loader independently exercises the standalone readback on both models.
            rc, out = run_loader(build, Path(tmp), repeat_readback=not verify)
            for line in out.splitlines():
                if line.startswith('FAIL') or 'Loaded and verified' in line or 'did not load' in line \
                        or (rc and re.search(r'(?i)error|mismatch|refused|shown', line)):
                    print(f'[{model}] {line}')
            if rc:
                # A failure only in programs known to differ (program_library.UL6797_DIFFERS) is
                # what is recorded for them; anything else fails the book.
                import program_library
                differs = {nn for b, nn in program_library.UL6797_DIFFERS if b == book}
                failing = {m.group(1) for m in re.finditer(r'^FAIL: (\d\d)\S* .*$', out, re.M)}
                fails = [l for l in out.splitlines() if l.startswith('FAIL')]
                summary = [l for l in fails if re.match(r'FAIL: \d\d', l)]
                if failing and failing <= differs and len(summary) == len([l for l in fails if not l.startswith('FAIL line')]):
                    print(f'[{model}] DIFFERS as recorded: {", ".join(sorted(failing))}')
                else:
                    problems.append(f'HP-{model}: the loader or an example failed (see above)')
            else:
                import program_library
                differs = {nn for b, nn in program_library.UL6797_DIFFERS if b == book}
                ran = {f[:2] for f in wanted if f.endswith('.txt')}
                for nn in sorted(differs & ran):
                    problems.append(f'{nn} is listed in program_library.UL6797_DIFFERS but now passes on the HP-{model}: take it off the list')
    for n in notes:
        print('LOOK', n)
    for p in problems:
        print('FAIL', p)
    total = len(listings)
    print(f'{"FAIL" if problems else "PASS"}: {book}: {total} listing(s), {len(notes)} KEY ENTRY note(s)')
    return 1 if problems else 0


def page(book, number, dpi):
    pdf = MANUALS / f'hp6797-ul-{book}.pdf'
    # A fresh name per call: several transcribers render pages at once.
    out = Path(tempfile.mkdtemp(prefix=f'ul-{book}-p{number}-{dpi}dpi-')) / 'page'
    subprocess.run(['pdftoppm', '-r', str(dpi), '-f', str(number), '-l', str(number), '-png', '-singlefile',
                    str(pdf), str(out)], check=True)
    print(f'{out}.png')


def main():
    ap = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    sub = ap.add_subparsers(dest='cmd', required=True)
    c = sub.add_parser('check')
    c.add_argument('book'); c.add_argument('--build', type=Path, default=ROOT / 'build/native-small')
    c.add_argument('--only')
    c.add_argument('--verify', action='store_true', help='write nothing; fail if a generated twin or copied script is stale')
    p = sub.add_parser('page')
    p.add_argument('book'); p.add_argument('page', type=int); p.add_argument('--dpi', type=int, default=150)
    a = ap.parse_args()
    if a.cmd == 'check':
        return check(a.book, a.build, a.only, a.verify)
    page(a.book, a.page, a.dpi)
    return 0


if __name__ == '__main__':
    sys.exit(main())
