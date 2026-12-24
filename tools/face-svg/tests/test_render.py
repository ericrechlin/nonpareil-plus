# SPDX-License-Identifier: GPL-2.0-or-later
"""The SVG against the app's own renderer, and the stretch preview against the
renderer at stretched sizes. Needs NP_FACE_TEST (np-face-test of a built
nonpareil-native), Playwright with Chromium, and the prepared calculators
(build/runtime/faceplates) of the nonpareil-native checkout NONPAREIL_REPO."""
import glob
import os
import re
import sys
import tempfile
import unittest
from pathlib import Path

HERE = Path(__file__).resolve().parent
sys.path.insert(0, str(HERE.parent))

REPO = Path(os.environ.get('NONPAREIL_REPO', Path(__file__).resolve().parents[3]))
FACE_TEST = os.environ.get('NP_FACE_TEST')
CORPUS = sorted(glob.glob(str(REPO / 'pacs/adaptive/faces/**/*.face'), recursive=True))
# A spread: Voyager both orientations, a Classic, a Spice, a Topcat, the 97, an HP-41, a Woodstock landscape.
SAMPLE = os.environ.get('RENDER_SAMPLE', '15c,15c-portrait,35,25c-landscape,31e,97,41cx,10c,45-landscape,34c-landscape').split(',')
MEAN_MAX, OVER_MAX = 3.0, 0.005         # per-channel mean difference, fraction of 8 x 8 blocks over 40


def ready():
    try:
        import numpy, PIL, playwright  # noqa: F401
    except ImportError:
        return False
    return bool(FACE_TEST and CORPUS and (REPO / 'build/runtime/faceplates').is_dir())


@unittest.skipUnless(ready(), 'set NP_FACE_TEST, NONPAREIL_REPO; needs numpy, Pillow, Playwright')
class Render(unittest.TestCase):
    @classmethod
    def setUpClass(cls):
        from nonpareil_face_svg.compare import SvgRenderer
        cls.svg = SvgRenderer().__enter__()

    @classmethod
    def tearDownClass(cls):
        cls.svg.__exit__(None, None, None)

    def faces(self):
        for f in CORPUS:
            name = Path(f).stem
            if name in SAMPLE:
                yield name, f

    def check(self, name, f, W, H):
        from nonpareil_face_svg.compare import difference, native_frame
        from nonpareil_face_svg.convert import export_face
        from nonpareil_face_svg.stretch import stretch_face
        model = re.sub(r'-(landscape|portrait)$', '', name)
        text = Path(f).read_text(encoding='utf-8')
        stretched, t = stretch_face(text, W, H)
        svg, _ = export_face(stretched)
        prepared = REPO / 'build/runtime/faceplates' / (model + '-adaptive')
        native, _, _ = native_frame(text, prepared, model, FACE_TEST, W, H, fonts_from=Path(f).parent)
        with tempfile.TemporaryDirectory() as d:
            for font in Path(f).parent.glob('*.ttf'):
                (Path(d) / font.name).write_bytes(font.read_bytes())
            (Path(d) / 'x.svg').write_text(svg, encoding='utf-8')
            frame = self.svg.frame(Path(d) / 'x.svg', W, H)
        glass = re.search(r'^display (\d+) (\d+) (\d+) (\d+)', stretched, re.M)
        skip = [tuple(int(v) for v in glass.groups())] if glass else []
        # the annunciators: the SVG always shows their labels, the renderer only the lit ones
        skip += [tuple(int(v) for v in m.groups()) for m in re.finditer(
            r'^annunciator \d+ (-?\d+) (-?\d+) (\d+) (\d+)', stretched, re.M)]
        mean, over = difference(native, frame, W, H, skip)
        print('  %-16s %4dx%-4d mean %.2f over40 %.4f' % (name, W, H, mean, over))
        self.assertLess(mean, MEAN_MAX, (name, W, H))
        self.assertLess(over, OVER_MAX, (name, W, H))

    def test_design_size(self):
        for name, f in self.faces():
            w, h = re.search(r'^size (\d+) (\d+)', Path(f).read_text(encoding='utf-8'), re.M).groups()
            with self.subTest(face=name):
                self.check(name, f, int(w), int(h))

    def test_stretched(self):
        for name, f in self.faces():
            w, h = (int(v) for v in re.search(r'^size (\d+) (\d+)', Path(f).read_text(encoding='utf-8'), re.M).groups())
            for W, H in ((round(w * 1.25), h), (w, round(h * 1.25)), (round(w * 0.6), round(h * 0.6))):
                with self.subTest(face=name, size='%dx%d' % (W, H)):
                    self.check(name, f, W, H)


if __name__ == '__main__':
    unittest.main()
