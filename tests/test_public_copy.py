#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-2.0-or-later
"""Keep internal tracking references out of shipped copy and user documentation."""
import re
import tokenize
from pathlib import Path

ROOT = Path(__file__).resolve().parents[1]
REFERENCE = re.compile(
    r"\b(?:issues?|items?)[\s-]+(?:#\s*)?\d+[a-z]?\b|/issues/\d+\b"
    r"|(?<![\w/#&])#\d{2,}\b"
    r"|\bEric(?: Rechlin)?['’]s\s+(?:requests?|feedback|issues?|reviews?)\b"
    r"|\bworker\s+(?:branch|commit|acceptance|output)\b"
    r"|\bnonpareil[-]native\b|\bprivate\s+Nonpareil\s+repository\b",
    re.IGNORECASE,
)
# Notes that every package carries under LICENSES/ (tools/release_notices.py) must not
# use the development's own labels either.
SHIPPED_NOTES = (
    'FACEPLATE-PACS.md', 'ncd/*/README.md', 'third_party/back-labels/README.md',
    'pacs/card-art/README.md', 'pacs/programs-*/README.md',
    'android/app/src/main/res/drawable/ic_more_vert.xml',
)
TRACKING = re.compile(r"\bpm\s+\d+\b|\bthe reviewer\b|\b0\.\d+ [TQ]\d+\b|\bthe Q\d+\b", re.IGNORECASE)
SOURCE_TOKEN = re.compile(
    r'/\*[\s\S]*?\*/|//[^\n]*'
    r'|"(?:\\.|[^"\\\n])*"|\'(?:\\.|[^\'\\\n])*\'|`(?:\\.|[^`\\])*`'
)
COMMENT = re.compile(r'<!--[\s\S]*?-->')
SOURCES = {
    'android/app/src/main': {'.java', '.xml', '.txt', '.html'},
    'native': {'.c', '.h', '.rc'},
    'pacs': {'.md', '.xml', '.json', '.cards'},
    'nui': {'.kml', '.in', '.face', '.nov', '.svg', '.md', '.txt'},
    'src': {'.c', '.h', '.y'},
    'web': {'.html', '.js', '.css'},
}


def files():
    yield from ROOT.glob('README*')
    yield ROOT / 'CREDITS'
    yield from (ROOT / 'doc/native').glob('*.md')
    yield from (ROOT / 'doc/package').rglob('*.md')
    for directory in ('ncd', 'roms'):
        yield from (ROOT / directory).rglob('README*')
    yield from ROOT.glob('tools/release-*/RELEASE_NOTES*.md')
    yield ROOT / 'third_party/hpprinter/README.md'
    # Notes that every package carries under LICENSES/ (tools/release_notices.py).
    yield ROOT / 'FACEPLATE-PACS.md'
    yield ROOT / 'FACE-SYNC.md'
    yield from (ROOT / 'third_party/emu71plus-lif').glob('*.*')
    yield ROOT / 'third_party/back-labels/README.md'
    yield ROOT / 'pacs/card-art/README.md'
    yield from (ROOT / 'pacs').glob('programs-*/README.md')
    yield ROOT / 'roms/MODULES-provenance.md'   # shipped as modules/MODULES-provenance.md
    yield ROOT / 'tools/package_web.py'
    for directory, suffixes in SOURCES.items():
        yield from (
            path for path in (ROOT / directory).rglob('*')
            if path.suffix in suffixes and path.is_file()
            and not (directory == 'android/app/src/main' and
                     path.relative_to(ROOT / directory).parts[:2] in {
                         ('assets', 'calculators'), ('assets', 'cards'), ('assets', 'programs')
                     })
        )


def visible_text(path, source):
    suffix = path.suffix
    if suffix == '.py':
        with tokenize.open(path) as stream:
            for token in tokenize.generate_tokens(stream.readline):
                if token.type == tokenize.STRING:
                    for offset, line in enumerate(token.string.splitlines()):
                        yield token.start[0] + offset, line
    elif suffix in {'.c', '.h', '.java', '.js', '.css', '.rc', '.y'} and 'third_party' not in path.parts:
        for match in SOURCE_TOKEN.finditer(source):
            if match[0][0] in "\"'`":
                yield source.count('\n', 0, match.start()) + 1, match[0][1:-1]
    else:
        source = COMMENT.sub(lambda match: '\n' * match[0].count('\n'), source)
        for number, line in enumerate(source.splitlines(), 1):
            if suffix in {'.kml', '.in', '.face', '.nov', '.tmpl', '.cards'}:
                if line.lstrip().startswith(('#', ';')):
                    continue
                if suffix != '.cards':
                    line = ' '.join(token[1:-1] for token in re.findall(r'"[^"]*"', line))
            elif suffix == '.xml' and 'res' in path.parts:
                # Android color resources contain RGB/ARGB literals, including all-numeric ones.
                line = re.sub(r'(<color\s+name="[^"]+">)#[a-fA-F0-9]{6,8}(</color>)', r'\1\2', line)
            elif suffix == '.svg':
                # Read displayed text and accessible names, excluding path data and colors.
                labels = re.findall(r'(?:aria-label|title)="([^"]*)"', line)
                line = ' '.join([re.sub(r'<[^>]+>', '', line), *labels])
            yield number, line


def main():
    errors = []
    if re.search('nonpareil[-]native', Path(__file__).read_text(encoding='utf-8')):
        errors.append('this check writes the name out itself')
    for path in sorted(set(files())):
        if not path.is_file():
            continue
        source = path.read_text(encoding='utf-8', errors='replace')
        shipped = any(path.relative_to(ROOT).match(pattern) for pattern in SHIPPED_NOTES)
        for number, value in visible_text(path, source):
            # Numeric model URL fragments in the bookmark documentation are public IDs.
            if path.name == 'README-web.md':
                value = re.sub(r'`#(?:01|19c|41cx)`', '', value)
            if path.relative_to(ROOT).as_posix() == 'pacs/cards-hp67-97-navigation/NAV11.notes.md':
                # This checksummed transcription cites numbered entries in the HP manual.
                value = re.sub(r'\((?:TOC item 7|item [89])\)', '', value)
            if path.suffix == '.md' and path.relative_to(ROOT).parts[0] == 'pacs':
                # Program documentation uses #nn for two-digit calculator keycodes.
                value = re.sub(r'`[^\x60]*(?:\b[fFgG]|RCL|STO) #-?\d{2}\b[^\x60]*`', '', value)
                value = re.sub(r'`(?:#\d{2} ?)+`|(?<=\bf )#\d{2}\b', '', value)
            # CSS colors, generated overlay color directives, and calculator key/opcode syntax.
            value = re.sub(r'`#[0-9a-fA-F]{6}`', '', value)
            if (path.name == 'overlay_builtin.c' and value.startswith('color ') or
                path.name == 'hp41_card.c' and value.startswith('keys: ') or
                path.name == 'dis_nut.c' and value == '#080' or
                path.name == 'app.js' and value == '#000' or
                path.name == 'win32_theme.h' and value == '#32770'):  # Win32 dialog class
                continue
            if REFERENCE.search(value) or shipped and TRACKING.search(value):
                errors.append(f'{path.relative_to(ROOT)}:{number}: {value.strip()}')
    if errors:
        raise SystemExit('\n'.join(errors))


if __name__ == '__main__':
    main()
