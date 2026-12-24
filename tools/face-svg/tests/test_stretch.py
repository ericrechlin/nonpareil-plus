# SPDX-License-Identifier: GPL-2.0-or-later
import glob
import os
import sys
import unittest
from pathlib import Path

HERE = Path(__file__).resolve().parent
sys.path.insert(0, str(HERE.parent))
sys.path.insert(0, str(HERE))

import semantic  # noqa: E402
from nonpareil_face_svg.stretch import stretch_face  # noqa: E402
from test_roundtrip import ALL  # noqa: E402

def _num(v):
    try:
        float(v)
        return True
    except ValueError:
        return False


def strip(text):
    """Without uniform clauses (the stretched face has nothing left to keep uniform) and
    without annunciators, digits and segments (small annunciators grow, and the cells round down, even at design size)."""
    import re
    text = re.sub(r' uniform [-\d.]+ [-\d.]+', '', text)
    text = re.sub(r' anchors \S+ \S+ \S+ \S+| anchor \S+ \S+', '', text)
    return '\n'.join(l for l in text.split('\n') if not l.startswith(('annunciator', 'digits', 'segment')))


class Stretch(unittest.TestCase):
    def diff(self, a, b):
        old = semantic.same_token
        semantic.same_token = lambda x, y: (abs(float(x) - float(y)) <= 1.01) if _num(x) and _num(y) else x == y
        try:
            return semantic.compare(strip(a), strip(b))
        finally:
            semantic.same_token = old

    def test_design_size_changes_nothing(self):
        for f in ALL:
            text = Path(f).read_text(encoding='utf-8')
            import re
            size = re.search(r'^size (\d+) (\d+)', text, re.M)
            if not size:          # a pac's fragment has no window of its own
                continue
            w, h = size.groups()
            with self.subTest(face=Path(f).name):
                out, t = stretch_face(text, int(w), int(h))
                self.assertEqual(self.diff(text, out), [])

    def test_every_face_stretches_wide_and_tall(self):
        for f in ALL:
            text = Path(f).read_text(encoding='utf-8')
            import re
            size = re.search(r'^size (\d+) (\d+)', text, re.M)
            if not size:
                continue
            w, h = (int(v) for v in size.groups())
            for W, H in ((2 * w, h), (w, 2 * h)):
                with self.subTest(face=Path(f).name, size=(W, H)):
                    stretch_face(text, W, H)

    def test_anchored_points_and_groups_follow_their_anchor(self):
        text = (HERE / 'fixtures/grammar.face').read_text(encoding='utf-8')     # size 400 300
        out, t = stretch_face(text, 800, 300)             # sx = 2, s = 1
        self.assertIn('line 20 60 110 60 2 ink', out)     # both ends follow x = 10: the line keeps its length
        self.assertIn('M 340 30 L 360 30 L 360 50', out)  # the path follows x = 170: 20 wide, not 40

    def test_uniform_items_keep_their_shape(self):
        text = (HERE / 'fixtures/mini.face').read_text(encoding='utf-8')
        out, t = stretch_face(text, 400, 120)          # twice as wide, same height: sx = 2, s = 1
        self.assertIn('rect 0 0 400 120 radius 8 fill bg', out)           # a plain rect stretches per axis
        self.assertIn('text 40 40 8 gold left bold "f"', out)            # the uniform text: anchor maps, size by s
        self.assertIn('line 150 100 170 110 1.5 ink', out)               # uniform line: about its anchor, by s

    def test_overlay_scale_follows_the_uniform_scale(self):
        text = (HERE / 'fixtures/mini.face').read_text(encoding='utf-8')     # overlay-scale 1.5
        out, t = stretch_face(text, 400, 240)          # twice the design size: s = 2
        self.assertIn('overlay-scale 3\n', out)        # as the app's layout scales it (face.c)
        out, t = stretch_face(text, 400, 120)          # twice as wide only: s = 1
        self.assertIn('overlay-scale 1.5\n', out)

    def test_letterbox_beyond_the_aspect_limits(self):
        text = (HERE / 'fixtures/mini.face').read_text(encoding='utf-8')      # aspect 0.5 2
        out, t = stretch_face(text, 1000, 120)         # asked for 8.3:1, limited to 2: pillarboxed
        self.assertAlmostEqual(t.sx / t.sy, 2.0)
        self.assertGreater(t.ox, 0)


if __name__ == '__main__':
    unittest.main()
