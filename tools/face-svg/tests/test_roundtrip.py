# SPDX-License-Identifier: GPL-2.0-or-later
"""Round-trip tests. The corpus is every face of nonpareil-native (set
NONPAREIL_REPO, default: this repository) and of the trees named in
FACE_SVG_EXTRA (other emulators that use this renderer, separated by ':');
without them only the fixtures run."""
import glob
import os
import re
import subprocess
import sys
import unittest
from pathlib import Path

HERE = Path(__file__).resolve().parent
sys.path.insert(0, str(HERE.parent))
sys.path.insert(0, str(HERE))

import semantic  # noqa: E402
from nonpareil_face_svg import convert, mapping  # noqa: E402
from nonpareil_face_svg.convert import export_face, import_svg  # noqa: E402
from nonpareil_face_svg.facefile import FaceError, dump, parse  # noqa: E402

REPO = Path(os.environ.get('NONPAREIL_REPO', Path(__file__).resolve().parents[3]))
# FACE_SVG_SAMPLE=35,25-old,... (face names) narrows the corpus; CTest's default run sets it,
# the release run and a run by hand take every face.
SAMPLE = set(filter(None, os.environ.get('FACE_SVG_SAMPLE', '').split(',')))
CORPUS = [f for f in sorted(glob.glob(str(REPO / 'pacs/adaptive/faces/**/*.face'), recursive=True))
          if not SAMPLE or Path(f).stem in SAMPLE]


def faces_under(root):
    """Every face of a tree, build outputs aside."""
    for folder, names, files in os.walk(root):
        names[:] = sorted(n for n in names if not n.startswith(('build', '.')))
        for name in sorted(files):
            if name.endswith('.face'):
                yield os.path.join(folder, name)


EVERY = CORPUS if SAMPLE else sorted(
    set(faces_under(REPO / 'nui')) | set(faces_under(REPO / 'pacs')))
EVERY += [f for root in filter(None, os.environ.get('FACE_SVG_EXTRA', '').split(os.pathsep))
          for f in faces_under(root)]
FIXTURES = sorted(glob.glob(str(HERE / 'fixtures/*.face')))
FACE_TEST = os.environ.get('NP_FACE_TEST')            # np-face-test, to validate with the app's own loader
ALL = FIXTURES + EVERY


def read(path):
    return Path(path).read_text(encoding='utf-8')


def palette(face):
    return [line for line in face.splitlines() if line.startswith('color ')]


def cache_stripped(svg):
    """What an editor that rewrites the file would drop: the statement cache only."""
    return re.sub(r' data-np="[^"]*"', '', svg)


class Corpus(unittest.TestCase):
    def test_corpus_is_present_or_fixture_runs(self):
        self.assertTrue(FIXTURES)

    def test_0_an_untouched_export_keeps_every_cached_statement(self):
        """Each element's own attributes agree with the statement it caches."""
        for f in FIXTURES:
            svg, meta = export_face(read(f))
            root = convert._parse_svg(svg)
            ctx = convert.context(root, meta)
            for el in root.iter():
                cache = mapping.cached(el)
                if cache is not None:
                    with self.subTest(statement=cache[0].line()):
                        self.assertTrue(mapping._cache_valid(el, cache, ctx))

    def test_every_clause_survives_without_the_cache(self):
        svg, meta = export_face(read(HERE / 'fixtures/grammar.face'))
        back = import_svg(cache_stripped(svg), meta)
        for words in ('texture brushed 30 6 1 4202 phase item', 'horizontal', 'vertical', 'yscale 1.25',
                      'book', 'anchor 170 -', 'anchor - 60', 'anchors 10 - 10 -', 'travel 3 1', 'travel -4',
                      'after-print', 'paperbutton key 4101', 'when key 101 1 text', 'light-grid 2 2 708888a0'):
            with self.subTest(words=words):
                self.assertIn(words, back)

    def test_1_canonical_form(self):
        for f in ALL:
            with self.subTest(f=Path(f).name):
                self.assertEqual(dump(parse(read(f))), read(f))

    def test_2_face_svg_face_is_byte_identical(self):
        for f in ALL:
            with self.subTest(f=Path(f).name):
                svg, meta = export_face(read(f))
                self.assertEqual(import_svg(svg, meta), read(f))

    def test_3_native_attributes_alone_rebuild_the_same_face(self):
        """The statement cache removed: the SVG's own attributes (and the
        data-np-* design notes Inkscape keeps) give a face of the same meaning."""
        for f in ALL:
            with self.subTest(f=Path(f).name):
                svg, meta = export_face(read(f))
                back = import_svg(cache_stripped(svg), meta)
                self.assertEqual(semantic.compare(read(f), back), [])

    def test_3a_that_comparison_finds_one_wrong_position_and_one_wrong_colour(self):
        face = read(HERE / 'fixtures/grammar.face')
        svg, meta = export_face(face)
        lines = import_svg(cache_stripped(svg), meta).splitlines()
        k, tok = next((k, line.split()) for k, line in enumerate(lines) if line.startswith('text '))
        moved = lines[:k] + [' '.join([tok[0], '%g' % (float(tok[1]) + 0.1)] + tok[2:])] + lines[k + 1:]
        self.assertEqual(len(semantic.compare(face, '\n'.join(moved) + '\n')), 1)
        k = next(k for k, line in enumerate(lines) if line.startswith('background '))
        painted = lines[:k] + ['background #123456'] + lines[k + 1:]
        self.assertEqual(len(semantic.compare(face, '\n'.join(painted) + '\n')), 1)

    def test_4_svg_face_svg_is_stable(self):
        for f in ALL:
            with self.subTest(f=Path(f).name):
                svg, meta = export_face(read(f))
                again, meta2 = export_face(import_svg(cache_stripped(svg), meta))
                self.assertEqual(import_svg(again, meta2), import_svg(cache_stripped(svg), meta))

    def test_4a_a_name_is_used_only_after_its_definition(self):
        for f in ALL:
            with self.subTest(f=Path(f).name):
                svg, meta = export_face(read(f))
                known, back = set(), import_svg(cache_stripped(svg), meta)
                names = {line.split()[1] for line in palette(back)}
                for line in back.splitlines():
                    words = re.sub(r'"[^"]*"', '', line).split()
                    if words[:1] == ['color']:
                        known.add(words[1])
                    elif words and not words[0].startswith('#'):
                        self.assertLessEqual(names.intersection(words[1:]), known, line)

    def test_4b_the_palette_stays_as_it_was(self):
        """The loader's palette holds 128 names; a drawn face can use more colours than that."""
        for f in ALL:
            with self.subTest(f=Path(f).name):
                svg, meta = export_face(read(f))
                self.assertEqual(palette(import_svg(cache_stripped(svg), meta)), palette(read(f)))

    @unittest.skipUnless(FACE_TEST and CORPUS, 'set NP_FACE_TEST to np-face-test to run the app loader')
    def test_5_the_app_loader_accepts_the_round_tripped_faces(self):
        import tempfile
        for f in CORPUS:
            with self.subTest(f=Path(f).name):
                svg, meta = export_face(read(f))
                back = import_svg(cache_stripped(svg), meta)
                with tempfile.TemporaryDirectory() as d:
                    # the fonts beside it, as the loader wants
                    for font in Path(f).parent.glob('*.ttf'):
                        (Path(d) / font.name).write_bytes(font.read_bytes())
                    out = Path(d) / Path(f).name
                    out.write_text(back, encoding='utf-8')
                    ref = Path(d) / 'ref'
                    ref.mkdir()
                    for font in Path(f).parent.glob('*.ttf'):
                        (ref / font.name).write_bytes(font.read_bytes())
                    (ref / Path(f).name).write_text(read(f), encoding='utf-8')
                    ref = ref / Path(f).name
                    # the same verdict, check by check, also where a finished face breaks a rule itself
                    a, b = ((r.returncode, re.findall(r'^FAIL [^:]*: [^:]*', r.stderr, re.M)) for r in
                            (subprocess.run([FACE_TEST, 'resolve', str(x)], capture_output=True, text=True) for x in (out, ref)))
                    self.assertEqual(a, b)


class Edits(unittest.TestCase):
    def setUp(self):
        self.svg, self.meta = export_face(read(HERE / 'fixtures/mini.face'))

    def test_an_edited_element_follows_the_edit(self):
        edited = self.svg.replace('<line x1="10" y1="100" x2="60" y2="100"', '<line x1="10" y1="100" x2="75" y2="100"')
        self.assertNotEqual(edited, self.svg)
        back = import_svg(edited, self.meta)
        self.assertIn('line 10 100 75 100 2 gold', back)

    def test_a_moved_text_keeps_its_cap_height_centre(self):
        edited = re.sub(r'<text x="100" y="[\d.]+"', '<text x="100" y="50"', self.svg)
        back = import_svg(edited, self.meta)
        self.assertRegex(back, r'text 100 4[5-6]\.?\d* 12 ink center "ENTER"')

    def test_a_new_colour_is_written_directly(self):
        edited = self.svg.replace('<line x1="10" y1="100" x2="60" y2="100" stroke-width="2" stroke-linecap="round" stroke="#d4a017"',
                                  '<line x1="10" y1="100" x2="60" y2="100" stroke-width="2" stroke-linecap="round" stroke="#123456"')
        self.assertNotEqual(edited, self.svg)
        back = import_svg(edited, self.meta)
        self.assertIn('line 10 100 60 100 2 #123456', back)
        self.assertEqual(palette(back), palette(read(HERE / 'fixtures/mini.face')))

    def test_hand_drawn_path_with_cubics_and_relative_moves(self):
        extra = ('<path d="M 10 10 h 20 v 10 c 5 5 10 5 15 0 z" fill="#f0f0f0"/>')
        edited = self.svg.replace('</svg>', extra + '\n</svg>')
        back = import_svg(edited, self.meta)
        self.assertIn('path ink M 10 10 L 30 10 L 30 20 C 35 25 40 25 45 20', back)


class Rejects(unittest.TestCase):
    def setUp(self):
        self.svg, self.meta = export_face(read(HERE / 'fixtures/mini.face'))

    def bad(self, extra, text):
        edited = self.svg.replace('</svg>', extra + '\n</svg>')
        with self.assertRaises(FaceError) as c:
            import_svg(edited, self.meta)
        self.assertIn(text, str(c.exception))

    def test_transform(self):
        self.bad('<rect x="1" y="1" width="5" height="5" fill="#f0f0f0" transform="rotate(10)"/>', 'transform')

    def test_arc(self):
        self.bad('<path d="M 1 1 A 5 5 0 0 1 9 9" fill="#f0f0f0"/>', 'not supported')

    def test_image(self):
        self.bad('<image href="x.png" x="0" y="0" width="5" height="5"/>', 'unsupported element')

    def test_filter_paint(self):
        self.bad('<rect x="1" y="1" width="5" height="5" fill="url(#nonesuch)"/>', 'gradient')

    def test_keybox_without_code(self):
        self.bad('<rect class="np-key" id="mine" x="1" y="1" width="5" height="5"/>', 'no code')

    def test_size_mismatch(self):
        with self.assertRaises(FaceError):
            import_svg(self.svg.replace('viewBox="0 0 200 120"', 'viewBox="0 0 300 120"'), self.meta)


if __name__ == '__main__':
    unittest.main()
