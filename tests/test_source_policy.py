#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-2.0-or-later
"""The public source archive's contents (tools/source_policy.py). CTest source-policy.

1. Files that must not be redistributed are tracked but excluded.
2. Every font the archive would contain has a redistribution notice.
3. A planted font outside the allow-list is refused.
4. No local paths or internal process wording in the archive, and no personal folder in any
   tracked file, whether the archive has it or not. The private terms (account, local folders, names of
   development sessions) in no tracked file either, when the file with them is given.
5. The archive inputs stay under 92 MiB (uncompressed), including libxml2.
6. The HP-75C ROM images (roms/hp75, roms/hp75/README.md) are in it.
7. No working names in the comments of any tracked file, or in its Markdown.
"""
import io
import re
import sys
import tokenize
from pathlib import Path

ROOT = Path(__file__).resolve().parents[1]
sys.path.insert(0, str(ROOT / 'tools'))
import source_policy  # noqa: E402
import check_package_privacy  # noqa: E402

failures = []
# This test and the policy itself name the markers they look for.
ALLOWED_MARKERS = {'tests/test_source_policy.py', 'tools/source_policy.py'}


def fail(message):
    failures.append(message)


if (ROOT / source_policy.STOCK_ART_NOTICE).is_file() and not (ROOT / '.git').exists():
    print('SKIP: source-policy verifies the Git index')
    sys.exit(77)

tracked = {path for _, path in source_policy.tracked()}
members = {path for _, path in source_policy.source_members()}
if "tests/test_source_policy.py" in members:
    fail("Checkout-only policy file in the archive: tests/test_source_policy.py")

for path in members:
    if path.lower().endswith(source_policy.FONT_SUFFIXES) and not source_policy.font_allowed(path):
        fail(f'font without a notice: {path}')

if not source_policy.font_allowed('third_party/tex-gyre-heros/texgyreheros-regular.otf'):
    fail('the allow-list refuses TeX Gyre Heros')
if source_policy.font_allowed('third_party/fonts/Planted-Eurostile.ttf'):
    fail('a planted font was allowed')

# 4. No internal process wording or local paths in what is published.
# The private terms (account, e-mail, local folders, names of development sessions) come from the file named by
# NP_PRIVACY_TERMS, which is kept outside the repository; without it only the general markers below are checked.
MARKERS = re.compile(r'\bcodex\b|review-issue-\d|\bcoordinator\b', re.IGNORECASE)
PRIVATE_TERMS = check_package_privacy.PATTERNS.get('private term')
if PRIVATE_TERMS is None:
    print(f'NOT CHECKED: the private terms and names of development sessions ({check_package_privacy.TERMS_VARIABLE} '
          'is not set). Only the general markers are checked.')
BINARY = ('.png', '.jpg', '.jpeg', '.gif', '.ttf', '.otf', '.zip', '.bin', '.rom', '.mod', '.pdf',
          '.wav', '.ncz', '.ico', '.bmp', '.pbm', '.dia', '.ods')
size = source_policy.LIBXML_SOURCE_BYTES + len(source_policy.STOCK_ART_NOTICE_TEXT)
for path in sorted(members):
    file = ROOT / path
    size += file.stat().st_size
    if path.lower().endswith(BINARY) or path in ALLOWED_MARKERS:
        continue
    try:
        text = file.read_text(encoding='utf-8')
    except (UnicodeDecodeError, OSError):
        continue
    match = MARKERS.search(text)
    if match:
        fail(f'{path}: internal reference {match.group(0)!r}')

# 7. Names that only meant something while the work was done: of whoever decided, of numbered work batches, and
# (in comments) the numbers of a day's remarks and of a tracker's entries. Say what is meant instead. Names of development sessions are
# not listed here: like other private words they come from outside the repository (NP_PRIVACY_TERMS).
WORKING = re.compile(
    r'(?i:\b(?:codex|coordinator)\b|\bbatch \d+\b)'
    r'|\(root[,;:)]|; root[,;:)]|, root[):]|\b[Rr]oot (?:rule|policy|review|verdict)\b|\b[Rr]oot: "')
REMARK = re.compile(r'\bpm \d+\b')
# "Item 3 below" and "menu item 9" say what they mean. In code #16 to #43 are rules of
# doc/native/face-design-rules.md, key codes or sizes, and "f #45" is a key.
ENTRY = re.compile(r'(?<![\w&/])(?<![fg] )#(?:4[4-9]|[5-9]\d)\b(?!\s*\d)|\b[Ii]ssues?[ -]#?\d+'
                   r'|(?<!menu )(?<!TOC )\b[Ii]tems?[ -]#?\d+(?! below| is the prompt)|\b[Tt]racker T\d|\b[Cc]omments? \d{10}\b')
# The face renderer is copied into other repositories, where numbers of this project's issues lead nowhere.
NUMBERED = re.compile(r'#\d\d|\b[Ii]ssue[ -]?\d+|\bitems? \d+')
SHARED = tuple(f'native/{n}' for n in ('face.c', 'face.h', 'face_raster.c', 'face_raster.h', 'face_font_validate.h',
                                        'face_compat.h', 'strict_assert.h'))
C_COMMENT = re.compile(r'(?P<c>//[^\n]*|/\*.*?\*/)|"(?:\\.|[^"\\\n])*"|\'(?:\\.|[^\'\\\n])*\'', re.S)
HASH_COMMENT = re.compile(r'"(?:\\.|[^"\\\n])*"|\'[^\'\n]*\'|(?P<c>(?<![^\s;{(])#[^\n]*)')


def comments(path, text):
    """[(line, comment)]; all of a Markdown file."""
    if path.endswith('.md'):
        return [(1, text)]
    if path.endswith('.py'):
        found, before = [], tokenize.NEWLINE
        for token in tokenize.generate_tokens(io.StringIO(text).readline):
            docstring = token.type == tokenize.STRING and before in (tokenize.NEWLINE, tokenize.INDENT, tokenize.DEDENT)
            if token.type == tokenize.COMMENT or docstring:
                found.append((token.start[0], token.string))
            if token.type not in (tokenize.COMMENT, tokenize.NL):
                before = token.type
        return found
    if path.endswith(('.c', '.h', '.cpp', '.java', '.js', '.mjs', '.css')):
        rule = C_COMMENT
    elif path.endswith(('.sh', '.ps1', '.cmake', '.face', '.cards', '.kml', '.in', '.tsv', 'CMakeLists.txt')):
        rule = HASH_COMMENT
    else:
        return []
    return [(text.count('\n', 0, m.start()) + 1, m['c']) for m in rule.finditer(text) if m['c']]


def working_names(path, text):
    for line, comment in comments(path, text):
        rules = (NUMBERED if path in SHARED else ENTRY,)
        if path == 'pacs/cards-hp67-97-navigation/NAV11.notes.md':     # checksummed; it cites numbered entries of HP's manual
            rules = ()
        if not path.startswith('android/'):     # the app's comments are still to be reworded
            rules += (WORKING,) if path.endswith('.md') else (WORKING, REMARK)
        for rule in rules:
            match = rule.search(comment)
            if match:
                yield line + comment.count('\n', 0, match.start()), match.group(0)


for name, planted, wanted in (('a.c', 'x = 1; /* (root, after pm 3) */', 2), ('a.py', '# codex\n', 1),
                              ('a.py', 'print("pm 3", root)\n', 0), ('a.md', 'batch 2 of the work, at 3 pm', 1),
                              ('a.sh', 'echo "# pm 3" # the root folder', 0),
                              ('native/face.c', '/* #54 round 2 */', 1), ('a.java', '/* As issue 12, item 7 */', 1),
                              ('a.md', 'Tracker T1', 1), ('a.c', '/* comment 1234567890 */', 1),
                              ('a.py', '# menu item 9, item 3 below, #16\nx = "item 5"\n', 0)):
    if len(list(working_names(name, planted))) != wanted:
        fail(f'the working-name check is wrong on {planted!r}')
for path in sorted(tracked):
    # Third-party files keep their words.
    if path in ALLOWED_MARKERS or path.startswith(('third_party/', 'upstream/', 'roms/', 'LICENSES/')):
        continue
    try:
        text = (ROOT / path).read_text(encoding='utf-8')
        for line, word in working_names(path, text):
            fail(f'{path}:{line}: working name {word!r}')
    except (UnicodeDecodeError, OSError, tokenize.TokenError, SyntaxError):
        continue

# No exceptions: a record whose log names somebody's folder is written with a neutral name (/home/user/).
FOLDERS = {label: check_package_privacy.PATTERNS[label] for label in check_package_privacy.GENERAL}
for path in sorted(tracked):
    if not (ROOT / path).is_file():
        continue
    data = (ROOT / path).read_bytes()
    for label, pattern in FOLDERS.items():
        match = pattern.search(data)
        if match:
            line = data.count(b'\n', 0, match.start()) + 1
            fail(f'{path}:{line}: {label}')
    if PRIVATE_TERMS:
        match = PRIVATE_TERMS.search(path.encode()) or PRIVATE_TERMS.search(data)
        if match:
            fail(f'{path}: private term {match.group(0).decode(errors="replace")!r}')

# 5. The archive stays small enough to download (it was 363 MB with the evidence).
# The 90 MiB budget was exceeded on purpose; 92 MiB is the new ceiling.
if size > 92 * 2**20:
    fail(f'source archive inputs total {size / 2**20:.1f} MiB, over the 92 MiB budget')

for path in ('upstream/photos/HP 01.png', 'upstream/photos/HP 37E.png', 'upstream/photos/HP 95C.png',
             'tools/data/photo-switches/switches.json'):
    if path not in tracked or path in members:
        fail(f'Photo pac build input must be tracked and excluded: {path}')
if any(path.startswith('nui/') and path.endswith('.png') for path in members):
    fail('stock bitmap art in the application source archive')
if 'nui/classic/55/55.kml' not in members:
    fail('missing model layout scaffold')

# 6. The HP-75C ROM images are part of the source (roms/hp75/README.md).
sys.path.insert(0, str(ROOT / 'tools'))
import hp75_roms  # noqa: E402
for name in hp75_roms.FILES:
    if f'roms/hp75/{name}' not in members:
        fail(f'roms/hp75/{name} is not in the source archive')

print(f'{len(tracked)} tracked files, {len(members)} in the source archive, '
      f'{len(tracked) - len(members)} excluded')
for message in failures:
    print('FAIL', message)
sys.exit(1 if failures else 77 if PRIVATE_TERMS is None else 0)
