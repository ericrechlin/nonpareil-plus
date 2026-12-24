#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-2.0-or-later
"""The shipped overlays: the library index nui/overlays/overlays.xml matches the .nov files
(tools/overlay_library.py), the overlays that a tool writes are its output, and the keyboard fonts
carry every glyph a legend uses. Run from ctest as overlay-sources."""
import json
import re
import subprocess
import sys
from pathlib import Path

ROOT = Path(__file__).resolve().parents[1]
PYTHON = sys.executable
# The generators read the traced photographs with numpy and the keyboard fonts with fontTools. They run
# isolated (-I) where this interpreter has them there; an interpreter that has them in the user's
# site-packages (pip --user), which -I leaves out, runs them with -E -P instead: the same isolation from
# PYTHON* variables and from the script's own directory, with the user site. With neither, the checks
# that need no package still run and the test is skipped (SKIP_RETURN_CODE 77 in CMakeLists.txt),
# naming what is missing.
NEEDS = ('numpy', 'fontTools')


def python_flags():
    for flags in (['-I'], ['-E', '-P']):
        if not subprocess.run([PYTHON, *flags, '-c', 'import ' + ', '.join(NEEDS)], capture_output=True).returncode:
            return flags
    return None


FLAGS = python_flags()
MISSING = [] if FLAGS else [m for m in NEEDS
                            if subprocess.run([PYTHON, '-c', f'import {m}'], capture_output=True).returncode]


def run(*args, needs_packages=True):
    if needs_packages and not FLAGS:
        print(f'not run: {" ".join(map(str, args))}')
        return
    r = subprocess.run([PYTHON, *(FLAGS or ['-I']), *map(str, args)], cwd=ROOT, capture_output=True, text=True)
    if r.returncode:
        sys.exit(f'FAIL {" ".join(map(str, args))}:\n{r.stdout}{r.stderr}')
    print(r.stdout.strip())


# The rows of hp41.org's module list and their overlay column.
LIST = [line.split('\t') for line in (ROOT / 'roms/41-modules/hp41org-modules.tsv').read_text().splitlines()
        if line and not line.startswith('#')]
MARKED = {c[0]: c[LIST[0].index('overlay')] for c in LIST[1:]}   # X, or X2, X3: how many overlays it has
# What overlay attribution must not name: Eric Rechlin, or his archive of overlay images. Every
# overlay file, the HP-41's and the Voyagers' (their sources are tools/make_voyager_overlays.py, checked below).
NOT_CREDIT = re.compile(r'\bEric\b|Rechlin|41overlays|zip_sha256')
# The one exception, his own choice for one overlay: the Laitram XQ2 is drawn
# from his 600 dpi scan, and may say so in these words, and only so.
ART_CREDIT = {'nui/overlays/41/3rd-party/laitram-xq2.nov': "Eric Rechlin's 600 dpi scan of the overlay"}
for path in (sorted((ROOT / 'nui/overlays').rglob('*.nov')) +
             sorted((ROOT / 'tools/overlay_sources_hp75').rglob('*.json'))):
    allowed = ART_CREDIT.get(path.relative_to(ROOT).as_posix())
    for n, line in enumerate(path.read_text().splitlines(), 1):
        assert not NOT_CREDIT.search(line.replace(allowed, '') if allowed else line), \
            f'{path.relative_to(ROOT)}:{n}: {line[:120]}'

run(ROOT / 'tools/make_voyager_overlays.py', '--check')
run(ROOT / 'tools/make_laitram_overlay.py', '--check')
run(ROOT / 'tools/make_hp75_overlays.py', '--check')
# The HP-75 cards' lettering is set in the keyboard font, not traced: the VisiCalc name with its registered
# trademark sign, and the Diagnostic ROM's name in its upper-right corner.
visicalc = (ROOT / 'nui/overlays/75/visicalc.nov').read_text(encoding='utf-8')
assert re.search(r'(?m)^text \d+ \S+ \S+ \S+ plain left medium( xscale \S+)? "VisiCalc"$', visicalc), 'VisiCalc wordmark'
assert not re.search(r'(?m)^path', visicalc), 'VisiCalc has no traced path'
assert re.search(r'(?m)^text \d+ \S+ \S+ \d\d(\.\d+)? plain center medium "\u00ae"$', visicalc), 'small raised registered sign'
diagnostic = (ROOT / 'nui/overlays/75/diagnostic.nov').read_text(encoding='utf-8')
assert re.search(r'(?m)^text \d+ 1 \S+ \S+ primary right bold "Diagnostic ROM"$', diagnostic), 'Diagnostic ROM name'
run(ROOT / 'tools/overlay_library.py', 'index', '--check', needs_packages=False)

# A board's source (tools/make_laitram_overlay.py) names the image its art is drawn from (art, by SHA-256) and the
# hp41.org module item, a row of hp41org-modules.tsv marking an overlay; no key is under two buttons.
for path in sorted((ROOT / 'tools/overlay_boards').glob('*.json')):
    src = json.loads(path.read_text())
    for field in ('image', 'sha256', 'art', 'name', 'origin', 'board', 'pad', 'panels'):
        assert src.get(field), f'{path.name}: no {field}'
    assert len(src['sha256']) == 64, f'{path.name}: sha256'
    for item in re.findall(r'"([^"]+)"', src['origin']):
        assert MARKED.get(item, '').startswith('X'), f'{path.name}: {item!r} is not a row of hp41org-modules.tsv marking an overlay'
    codes = [b['code'] for row in src['pad'] for b in row]
    assert len(codes) == len(set(codes)), f'{path.name}: a key under two buttons'
if not FLAGS:
    print(f'SKIP overlay sources: {", ".join(MISSING) or " and ".join(NEEDS)} missing for {PYTHON}, so '
          'make_voyager_overlays.py and make_laitram_overlay.py were not checked (the other checks passed)')
    sys.exit(77)

# Those letters are for the overlays only: where there are none (Lite), the keyboard font is cut to the face's
# own text, which includes the key legends on its "when" lines.
sys.path.insert(0, str(ROOT / 'tools'))
from fontTools.ttLib import TTFont
from face_fonts import face_text_font

face = 'text 1 2 3 "DEG"\nwhen key 112 0 text 1 2 3 "ATTN"\nwhen key 112 1 text 1 2 3 "7"\nannunciator 1 2 "US"\n'
cut = TTFont(face_text_font(ROOT / 'pacs/adaptive/faces/75c-adaptive/NonpareilHeros-75c.ttf', face)).getBestCmap()
assert set(map(ord, 'DEGATNUS7')) <= set(cut), 'the face keeps its own characters'
assert not set(map(ord, 'is\u00ae')) & set(cut), 'and none of the overlays only'

# Measure the edited key-relative labels in the Default portrait's geometry.
face = (ROOT / 'pacs/adaptive/faces/41cx-adaptive/41cx.face').read_text(encoding='utf-8')
keys = {int(code): tuple(map(float, box)) for line in face.splitlines()
        if line.startswith('key ') for _, code, *box in [line.split()[:6]]}


def legends(overlay):
    path = ROOT / 'nui/overlays/41/3rd-party' / f'{overlay}.nov'
    text = path.read_text()
    positions = {}
    for code, dx, dy, label in re.findall(r'^text (\d+) (\S+) (\S+) [^"\n]+"([^"\n]*)"', text, re.M):
        x, y, w, h = keys[int(code)]
        positions[label] = (x + float(dx)*w, y + float(dy)*h)
    return text, positions


zenrom, z = legends('zenrom-user-alpha-keyboard')
assert re.search(r'^ring .*"ZENROM USER ALPHA KEYBOARDS"$', zenrom, re.M)
assert abs(z['p'][0] - z['d'][0]) < 4
assert abs(z['8'][0] - (keys[53][0] + keys[53][2]/2)) < 1
_, h = legends('hydracomp')
assert abs(h['P\ue108R'][1] - h['R\ue108P'][1]) < 1
_, l = legends('landnav')
assert all(abs(l[legend][1] - l['UPDT'][1]) < 2 for legend in ('CHG', 'FB'))
assert all(abs(l[legend][1] - l['UPDT'][1] - (keys[21][1] - keys[11][1])) < 2
           for legend in ('M\ue108G', 'G\ue108M', 'SLOPE', 'ETA'))
print(f'PASS overlay sources (generators run with {" ".join(FLAGS)})')
