#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-2.0-or-later
"""Rebuild Photo offline from the pinned originals and check every output asset.

The build runs from the files its source ZIP ships, so a file left out of that that it needs
fails here too, as does a layout or Default face file shipped there that it never reads."""
import json
import os
from pathlib import Path
import subprocess
import sys
import tempfile

from faceplate_sources import source_files
from photo_faceplates import BLOBS, STORED, verify_photo_assets


def main():
    originals = Path(os.environ.get('NP_PHOTO_ORIGINALS') or STORED)
    missing = [name for name in json.loads(BLOBS.read_text()) if not (originals / name).is_file()]
    if missing:
        print(f'{originals} has no {missing[0]}: the pictures are in Git and the Photo source archive.')
        return 77
    with tempfile.TemporaryDirectory() as work:
        source = Path(work) / 'source'
        pictures, shipped = [], []
        for _, name, contents in source_files('photo'):
            if name.startswith('nui/') and name.endswith('.png'):
                pictures.append(name)
            if name.startswith(('nui/', 'pacs/adaptive/')):
                shipped.append(name)
            target = source / name
            target.parent.mkdir(parents=True, exist_ok=True)
            target.write_bytes(contents if isinstance(contents, bytes) else contents.read_bytes())
        if pictures:
            print(f'The Photo source has Classic faceplate pictures: {pictures[0]}')
            return 1
        folder = Path(work) / 'photo'
        subprocess.run([sys.executable, '-B', '-c',
                        'import os, sys; sys.path.insert(0, "tools")\n'
                        'from pathlib import Path\n'
                        'log = os.open(Path(sys.argv[2]) / "opened", os.O_WRONLY | os.O_CREAT)\n'
                        'sys.addaudithook(lambda event, args: event == "open" and isinstance(args[0], str)'
                        ' and os.write(log, (os.path.abspath(args[0]) + "\\n").encode()))\n'
                        # Pillow opens a font file itself, out of the hook's sight.
                        'from PIL import ImageFont\n'
                        'truetype = ImageFont.truetype\n'
                        'def noted(font, *args, **kwargs):\n'
                        '    if isinstance(font, (str, os.PathLike)):\n'
                        '        os.write(log, (os.path.abspath(font) + "\\n").encode())\n'
                        '    return truetype(font, *args, **kwargs)\n'
                        'ImageFont.truetype = noted\n'
                        'from photo_faceplates import DEFAULT_FACES, convert\n'
                        'work = Path(sys.argv[2])\n'
                        'convert(Path(sys.argv[1]), work / "photo", DEFAULT_FACES)',
                        originals.resolve(), work], cwd=source, check=True)
        verify_photo_assets(folder)
        opened = set((Path(work) / 'opened').read_text().splitlines())
        root = source.resolve()
        # The notice goes into the pac, which this conversion alone does not package.
        unread = [name for name in shipped if str(root / name) not in opened
                  and name != 'pacs/adaptive/README.md']
        if unread:
            print(f'The Photo source has {len(unread)} files the build never reads: {unread[:5]}')
            return 1
    print('Photo 0.8 layouts and images match the verified photo build.')
    return 0


if __name__ == '__main__':
    raise SystemExit(main())
