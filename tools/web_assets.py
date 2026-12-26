# SPDX-License-Identifier: GPL-2.0-or-later
"""Names in the hosted web archive. KML and the virtual filesystem use the original names."""
import hashlib
from pathlib import PurePosixPath
import re


def named(name, data):
    path = PurePosixPath(name)
    stamp = hashlib.sha256(data).hexdigest()[:16]
    return str(path.with_stem(path.stem + '-' + stamp))


def original(name):
    path = PurePosixPath(name)
    if (path.parent == PurePosixPath('.') or name.startswith(('calculators/', 'faceplates/'))) and \
            re.search(r'-[0-9a-f]{16}$', path.stem):
        return str(path.with_stem(path.stem[:-17]))
    return name
