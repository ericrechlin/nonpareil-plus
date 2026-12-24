#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-2.0-or-later
"""The core packages (Windows, web, Android and source) must not carry David Hicks's photographs.

They are released only in the Classic faceplate pac, which is built from the
pinned Nonpareil 0.78 archive (tools/classic_faceplates.py). This fails a package
that holds the Classic pac, one of the archive's photographs as it is, or a
picture that looks like one (re-encoded, resized or cropped to the background the
0.78 layouts show). Only hashes are kept here, no pictures.

    core_photos.py ZIP_OR_APK ...
"""
import hashlib
import io
import re
import sys
import zipfile

from PIL import Image

# SHA-256 of the photographs in Nonpareil 0.78 that its CREDITS names as David Hicks's.
FILES = {
    '30966f11ca4b5a37469a203f93351e9188a6884790a50e4deaa4f8127190bfa7':
        'image/21',
    '6bf8a59900f44ab76ec8012e82baba297248b1b8297a3da84aa99d626d8bae49':
        'image/25',
    'c66915b3890d5b25719d0e538460dafd9941effd2fbc5a962246fd7aea016696':
        'image/32e',
    'cd846142498160766d7f012dd6ef07aaed50e70240e9adbac1f6d39b5463f241':
        'image/33c',
    'e5a9ae20670ccf4cfa9d343f8233bd2bb5c63b728eb1080e9e64537c51cc64e8':
        'image/34c',
    '7d9a9a52b4bdfa43c9814eded4e63faac59353be15a7369ffe3530899a84983f':
        'image/35',
    '88e2aa9bbc0e3c2006e3eb1a32087f4f50a2a6b5e3eef09eb8cfb03aadc42bce':
        'image/37e',
    '3356ed2b923819b67eccae00b614f46cb8ab6052dee76d8d1526d4cfbd15cf05':
        'image/38c',
    'dabf08f883b9258c88a050905cf94d315c613d26ea86090f1a5881230d3ded19':
        'image/45',
    '2372ba4b0d8daef340cb9e98d38260d7d3c30357e753996acfaeef21ba10d4ce':
        'image/55',
    'ecd54a66deeaef8486c2417864613a5cb2c4a65ac14a5b35046be669439a6440':
        'image/80',
}

# 256-bit difference hashes of the same pictures, whole and cropped.
SHAPES = {
    '7e81630978e159655694569456944c9413241327132713271327132753255c99':
        'image/21',
    'd004d708f8f0b962a492a492b4928c92b332b336b336b326b326b326b3269cdc':
        'image/21 cropped',
    '7c816b896ab15865d695d494d494cc9493369326932613261326132753254cd9':
        'image/25',
    'db84c30cd8f0b4e6a492a492b4928c92b332b332b332b332b332b332b332dccc':
        'image/25 cropped',
    'f90021a2c07cc72438cb14b756b756a14cb15b251b671b671b671b27132724db':
        'image/32e',
    '409340fdc334cb0438cb549754b554b54c9513271327132713271327132764d3':
        'image/32e cropped',
    'f580a0d8e418c09cbb42d6b6d6b4d6b4ccb4db249b669b269b269b269326a4da':
        'image/33c',
    'a18aa4d8c40c80b47a635495d6b5d4b5cc9593271327132613261326132724d3':
        'image/33c cropped',
    'f820a0fa8126c394396316b716b516b106b71367136713671367136613662c92':
        'image/34c',
    'a0f920fbc324db943961169716951691069713271327132713671367136760e3':
        'image/34c cropped',
    'fc00ad0aac82b09aa946a946250a294a0cb61666126612661266926692669d9a':
        'image/35',
    'bc02ee09288b329b696749654d2d69691c97163732673667366736673667199b':
        'image/35 cropped',
    'fc00a0fa81f0c71c38632d2b25a325a76c9b13671327136713671367136724db':
        'image/37e',
    'a84a20fbc3788904386369b965a74da74c9913271327132713271327132724db':
        'image/37e cropped',
    'fb129032c070c18438633cb376b116b76c911b2713671367136713671367a49a':
        'image/38c',
    '93130079c124c18438637495569556974c9513271327132713671327336720a7':
        'image/38c cropped',
    'fc10cb0aac82395a32a736a73cb316b316b71267126f12671267126712671d92':
        'image/45',
    'ed12db482c83725b74b754b5549514b5149516a736673667366736673667159b':
        'image/45 cropped',
    'bc026d496229694b56b156b156b156b154b55665526552655265526d52791d96':
        'image/55',
    '6c414c047a05684552d452d4529056984ed252365326536653665364537c1cc3':
        'image/55 cropped',
    'fc04eb42ad0a321a249b34a316b316a314a7166e126e126e166e366e166e9d92':
        'image/80',
    'b402cb497c1b720b6c9954b514b5549514b536a736673667266726672667399b':
        'image/80 cropped',
}

NEAR = 20   # bits of 256; unrelated pictures here differ by more than 30
PICTURES = ('.png', '.jpg', '.jpeg', '.gif', '.bmp', '.webp')
CLASSIC_PAC = re.compile(r'(^|/)faceplate-pacs/classic/|^(assets/)?faceplates/[^/]+-classic/')


def shape(image):
    """The difference hash of a PIL image."""
    small = image.convert('L').resize((17, 16), Image.LANCZOS).tobytes()
    bits = 0
    for y in range(16):
        for x in range(16):
            bits = bits << 1 | (small[y * 17 + x] > small[y * 17 + x + 1])
    return bits


def problem(name, data):
    """Why the member `name` with bytes `data` may not be in a core package, or None."""
    if CLASSIC_PAC.search(name):
        return 'belongs to the Classic faceplate pac'
    original = FILES.get(hashlib.sha256(data).hexdigest())
    if original:
        return f'is David Hicks\'s photograph {original}'
    if not name.lower().endswith(PICTURES):
        return None
    try:
        with Image.open(io.BytesIO(data)) as image:
            if min(image.size) < 100:
                return None
            bits = shape(image)
    except (OSError, ValueError):
        return None
    for known, original in SHAPES.items():
        if bin(bits ^ int(known, 16)).count('1') <= NEAR:
            return f'looks like David Hicks\'s photograph {original}'
    return None


def problems(archive, prefix=''):
    """Every problem in an open ZipFile, the ZIPs inside it included."""
    found = []
    for info in archive.infolist():
        if info.is_dir():
            continue
        data = archive.read(info)
        why = problem(info.filename, data)
        if why:
            found.append(f'{prefix}{info.filename} {why}')
        if info.filename.lower().endswith('.zip') and zipfile.is_zipfile(io.BytesIO(data)):
            with zipfile.ZipFile(io.BytesIO(data)) as inner:
                found += problems(inner, f'{prefix}{info.filename}!')
    return found


def check(path):
    """Raise ValueError if the package at `path` holds any of them."""
    with zipfile.ZipFile(path) as archive:
        found = problems(archive)
    if found:
        more = f' (and {len(found) - 5} more)' if len(found) > 5 else ''
        raise ValueError(f'{getattr(path, "name", path)}: ' + '; '.join(found[:5]) + more)


def main():
    status = 0
    for path in sys.argv[1:]:
        try:
            check(path)
            print(f'PASS {path}')
        except (ValueError, OSError, zipfile.BadZipFile) as error:
            print(f'FAIL {error}')
            status = 1
    return status if sys.argv[1:] else 2


if __name__ == '__main__':
    sys.exit(main())
