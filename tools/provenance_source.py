# SPDX-License-Identifier: GPL-2.0-or-later
"""The 'source' of a firmware provenance report (ncd/*/*.json) is published:
it names where the input came from, never where a copy of it was kept."""
import re

_PATH = re.compile(r"(?:^|[\s=\"'(])(?:/|~|\.\.?[/\\]|[A-Za-z]:[/\\]|\\)|file:", re.I)


def check_source(source):
    """Return source, or raise ValueError if it holds a filesystem path."""
    if _PATH.search(source):
        raise ValueError("filesystem path in provenance source: " + source)
    return source
