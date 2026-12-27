#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-2.0-or-later
"""Check the application drawings, the ICO directory and the adaptive launcher layers."""
import json
from pathlib import Path
import shutil
import subprocess
import sys
import tempfile
from xml.etree import ElementTree

ROOT = Path(__file__).resolve().parents[1]
sys.path.insert(0, str(ROOT / 'tools'))
try:
    from PIL import Image
    import app_icons
except ImportError as exc:
    print('SKIP app-icons needs Pillow and NumPy:', exc)
    sys.exit(77)

for name, data in app_icons.assets():
    assert (ROOT / name).read_bytes() == data, f'run tools/app_icons.py to update {name}'

# A concurrent edit in res/ must survive even when other generators need a snapshot.
with tempfile.TemporaryDirectory() as tmp:
    tools = Path(tmp) / 'tools'
    tools.mkdir()
    shutil.copyfile(ROOT / 'tools/regen_all.py', tools / 'regen_all.py')
    added = Path(tmp) / app_icons.RES / 'values/other.xml'
    added.parent.mkdir(parents=True)
    (tools / 'app_icons.py').write_text(
        'from pathlib import Path\nimport sys\n'
        f'Path("{app_icons.RES}/values/other.xml").write_text("<resources/>")\n'
        'assert sys.argv[1:] == ["--check"]\n')
    (tools / 'keymap.py').write_text('')
    subprocess.run([sys.executable, tools / 'regen_all.py', '--check', '--only', 'app-icons', 'keymap'],
                   cwd=tmp, check=True)
    assert added.read_text() == '<resources/>'

web = ROOT / 'web'
manifest = json.loads((web / 'app.webmanifest').read_bytes())
assert {(i['sizes'], i.get('purpose', 'any')) for i in manifest['icons']} == {
    ('192x192', 'any'), ('512x512', 'any'), ('512x512', 'maskable')}
for name, size in [('apple-touch-icon.png', 180), ('icon-maskable.png', 512)]:
    with Image.open(web / name) as icon:
        assert icon.size == (size, size) and icon.mode == 'RGB'
        if size == 512:
            for y in range(size):
                for x in range(size):
                    if (x + .5 - 256)**2 + (y + .5 - 256)**2 > (size * .4)**2:
                        assert icon.getpixel((x, y)) == icon.getpixel((0, 0))

windows = Image.open(ROOT / 'native/app.ico')
sizes = (16, 24, 32, 48, 64, 256)
assert windows.ico.sizes() == {(s, s) for s in sizes}
for s in sizes:
    frame = windows.ico.getimage((s, s)).convert('RGBA')
    with Image.open(ROOT / f'native/icons/{s}.png') as png:
        assert frame.size == png.size == (s, s) and frame.tobytes() == png.tobytes(), s
    assert frame.getpixel((0, 0))[3] == 0 and frame.getpixel((s//2, s//2))[3] == 255, s
    if s in (16, 24, 32):
        with Image.open(ROOT / f'tools/artwork/equals-key-{s}.png') as drawing:
            assert frame.tobytes() == drawing.convert('RGBA').tobytes(), s
        # The dark slash crosses in front of the white bars, even at 16 pixels.
        y = {16: 5, 24: 9, 32: 12}[s]
        red = frame.getpixel((s-1-y, y))[0]
        assert red < 120 and frame.getpixel((s//3, y))[0] > 230, (s, red)

res = ROOT / app_icons.RES
drawable = '{http://schemas.android.com/apk/res/android}drawable'
app = ElementTree.parse(res.parent / 'AndroidManifest.xml').getroot().find('application')
assert app.get('{http://schemas.android.com/apk/res/android}icon') == '@mipmap/ic_launcher'
assert app.get('{http://schemas.android.com/apk/res/android}roundIcon') == '@mipmap/ic_launcher_round'
for api in (26, 33):
    layers = {'background': '@color/ic_launcher_background', 'foreground': '@mipmap/ic_launcher_foreground'}
    if api >= 33:
        layers['monochrome'] = '@mipmap/ic_launcher_monochrome'
    for suffix in ('', '_round'):
        icon = ElementTree.parse(res / f'mipmap-anydpi-v{api}/ic_launcher{suffix}.xml').getroot()
        assert icon.tag == 'adaptive-icon' and {e.tag: e.get(drawable) for e in icon} == layers

for density, s in app_icons.DENSITIES.items():
    for part in ('foreground', 'monochrome'):
        with Image.open(res / f'mipmap-{density}/ic_launcher_{part}.png') as image:
            assert image.size == (s, s)
            alpha = image.getchannel('A')
            assert alpha.getpixel((s//2, s//2)) == 255
            if part == 'monochrome':
                assert alpha.getpixel((s//2-9*s//108, s//2)) == 0, density
            for y in range(s):
                for x in range(s):
                    if alpha.getpixel((x, y)):
                        assert (x+.5-s/2)**2 + (y+.5-s/2)**2 <= (33*s/108)**2, (density, part, x, y)
print('PASS application icon bytes, six Windows sizes and five adaptive icon densities')
