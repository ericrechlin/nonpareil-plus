# SPDX-License-Identifier: GPL-2.0-or-later
"""Reading and printing the `.face` text format (version 1; nonpareil-native
doc/native/adaptive-skins-poc.md). A statement keeps its tokens exactly as
written, so printing what was read gives the same bytes."""
import re

# Statements of the whole face, with no drawing: kept in the metadata, not the SVG.
# overlay-scale: .nov design pixels to face units (the HP-41 keyboard overlays).
HEADER = ('face', 'size', 'aspect', 'font', 'color', 'background', 'overlay-scale', 'stretch-rounding')


class FaceError(Exception):
    pass


def tokens(line):
    """Split a line into tokens: runs of non-blanks, or a double-quoted string
    (quotes kept, no escapes). A token that is just '#' starts a comment."""
    out, i, n = [], 0, len(line)
    while i < n:
        if line[i] in ' \t':
            i += 1
        elif line[i] == '"':
            j = line.find('"', i + 1)
            if j < 0:
                raise FaceError('unterminated string: ' + line)
            out.append(line[i:j + 1])
            i = j + 1
        else:
            j = i
            while j < n and line[j] not in ' \t':
                j += 1
            out.append(line[i:j])
            i = j
    return out


class Stmt:
    """One statement: kind (first token), tokens, and the line as written."""
    __slots__ = ('kind', 'tok', 'raw')

    def __init__(self, tok, raw=None):
        self.tok = tok
        self.kind = tok[0]
        self.raw = ' '.join(tok) if raw is None else raw

    def line(self):
        return self.raw


def is_statement(line):
    """False for a blank line or a comment line."""
    s = line.strip()
    return bool(s) and not (s.startswith('#') and (len(s) == 1 or s[1] in ' \t'))


def parse(text):
    """-> list of Stmt and str. A str is a blank or comment line, as written."""
    items = []
    lines = text.split('\n')
    if lines and not lines[-1]:
        lines.pop()
    for raw in lines:
        if not is_statement(raw):
            items.append(raw)
            continue
        tok = tokens(raw)
        for k, t in enumerate(tok):
            if t == '#' and k:
                tok = tok[:k]       # a trailing comment: kept in the line as written
                break
        items.append(Stmt(tok, raw))
    return items


def dump(items):
    return ''.join((i if isinstance(i, str) else i.line()) + '\n' for i in items)


def fmt(v):
    """The generators' number form: two decimals, no trailing zeros."""
    s = ('%.2f' % v).rstrip('0').rstrip('.')
    return '0' if s in ('', '-0') else s


def unquote(t):
    return t[1:-1]


def colour_parts(h):
    """'#RRGGBB[AA]' -> ('#rrggbb', alpha 0..1)."""
    h = h.lower()
    if not re.fullmatch(r'#[0-9a-f]{6}([0-9a-f]{2})?', h):
        raise FaceError('bad colour ' + h)
    return h[:7], (int(h[7:9], 16) / 255 if len(h) == 9 else 1.0)
