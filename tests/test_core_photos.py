#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-2.0-or-later
"""tools/core_photos.py fails a core package that holds David Hicks's photographs.

The photographs are not in the repository, so a made-up picture is entered in
their place; the archive names and the hashing are the real ones.
"""
import hashlib
import io
import random
import sys
import tempfile
import unittest
import zipfile
from pathlib import Path
from unittest.mock import patch

from PIL import Image

sys.path.insert(0, str(Path(__file__).resolve().parents[1] / 'tools'))
import core_photos  # noqa: E402


def picture(seed, size=(300, 560)):
    rng = random.Random(seed)
    small = Image.new('L', (20, 30))
    small.putdata([rng.randrange(256) for _ in range(600)])
    return small.resize(size, Image.BICUBIC).convert('RGB')


def encoded(image, kind='PNG'):
    out = io.BytesIO()
    image.save(out, kind)
    return out.getvalue()


def zipped(members):
    out = io.BytesIO()
    with zipfile.ZipFile(out, 'w') as archive:
        for name, data in members.items():
            archive.writestr(name, data)
    return out.getvalue()


class CorePhotoTest(unittest.TestCase):
    def setUp(self):
        self.photo = picture(1)
        self.data = encoded(self.photo)
        for name, value in (('FILES', {hashlib.sha256(self.data).hexdigest(): 'image/test'}),
                            ('SHAPES', {f'{core_photos.shape(self.photo):064x}': 'image/test'})):
            patcher = patch.object(core_photos, name, value)
            patcher.start()
            self.addCleanup(patcher.stop)

    def check(self, members):
        with tempfile.TemporaryDirectory() as folder:
            path = Path(folder) / 'package.zip'
            path.write_bytes(zipped(members))
            core_photos.check(path)

    def refused(self, members, why):
        with self.assertRaisesRegex(ValueError, why):
            self.check(members)

    def test_other_pictures_pass(self):
        self.check({'faceplates/35-adaptive/x.png': encoded(picture(2)),
                    'faceplate-pacs/photo/35-photo/face.png': encoded(picture(3)),
                    'doc/classic/notes.txt': b'x'})

    def test_the_file_itself(self):
        self.refused({'a/b.dat': self.data}, "David Hicks's photograph image/test")

    def test_reencoded_and_resized(self):
        self.refused({'assets/face.jpg': encoded(self.photo.resize((150, 280)), 'JPEG')}, 'looks like')

    def test_inside_a_nested_zip(self):
        self.refused({'extra.zip': zipped({'face.png': self.data})}, 'extra.zip!face.png')

    def test_classic_pac_folders(self):
        for name in ('faceplate-pacs/classic/manifest.xml', 'assets/faceplate-pacs/classic/x',
                     'faceplates/45-classic/45.kml', 'assets/faceplates/45-classic/45.kml'):
            self.refused({name: b'x'}, 'Classic faceplate pac')

    def test_the_known_hashes(self):
        patch.stopall()
        self.assertEqual(len(core_photos.FILES), 11)
        self.assertGreaterEqual(len(core_photos.SHAPES), 22)


class CreditsFollowTheArt(unittest.TestCase):
    """The Credits shipped with Nonpareil+ no longer thank the artists of the
    Classic faceplates, which it does not ship; the Classic pac's note does."""
    ROOT = Path(__file__).resolve().parents[1]
    PARAGRAPHS = ('Images of the HP-21, HP-22', 'by David Hicks of the Museum of HP Calculators',
                  'The 11C, 12C, 15C, 16C, and 41C images are provided by Maciej Bartosiak',
                  'The 67 image is provided by Xavier Th', 'Thomas Olesen improved the 41CV KML file')

    def test_credits_without_the_classic_art(self):
        credits = (self.ROOT / 'CREDITS').read_text(encoding='utf-8')
        for text in self.PARAGRAPHS:
            self.assertNotIn(text, credits)
        self.assertIn('Peter Monta', credits)  # the rest is as it was
        self.assertIn('Allen Kossow', credits)

    def test_the_classic_pac_note_has_them(self):
        source = (self.ROOT / 'tools/classic_faceplates.py').read_text(encoding='utf-8')
        for text in self.PARAGRAPHS:
            self.assertIn(text, source)


if __name__ == '__main__':
    unittest.main()
