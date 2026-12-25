# SPDX-License-Identifier: GPL-2.0-or-later
"""For tests that compile a helper against a build's libnonpareil_core.a themselves."""
from pathlib import Path


def core_flags(build):
    """What cc needs to link that library: the sanitizers, when it was built with NP_SANITIZE."""
    cache = Path(build) / 'CMakeCache.txt'
    lines = cache.read_text(encoding='utf-8', errors='replace').splitlines() if cache.is_file() else []
    on = any(line.startswith('NP_SANITIZE:') and line.partition('=')[2].upper() in ('ON', '1', 'TRUE', 'YES') for line in lines)
    return ['-fsanitize=address,undefined'] if on else []
