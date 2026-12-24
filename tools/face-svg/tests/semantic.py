# SPDX-License-Identifier: GPL-2.0-or-later
"""Compare two faces by meaning: colour names resolve to their values, numbers
match to 0.011, a path's continuation lines join."""
import re
from nonpareil_face_svg.facefile import Stmt, parse

OPTS = {'radius', 'fill', 'gradient', 'stroke', 'uniform', 'texture'}


def normal(text):
    colors, out = {}, []
    items = [i for i in parse(text) if not isinstance(i, str)]
    for s in items:
        if s.kind == 'color':
            colors[s.tok[1]] = s.tok[2].lower()
    i = 0
    while i < len(items):
        s = items[i]
        tok = list(s.tok)
        i += 1
        if s.kind == 'path' or (s.kind == 'when' and tok[1] == 'key' and tok[4] == 'path'):
            while i < len(items) and items[i].kind == 'path+':
                tok += items[i].tok[1:]; i += 1
        if s.kind == 'color':
            continue
        out.append(by_clause([colors.get(t, t) if t in colors else t for t in tok]))
    return out


def by_clause(tok):
    """A shape's clauses may come in any order: compare them sorted."""
    at = 4 if tok[:2] == ['when', 'key'] else 3 if tok[0] == 'when' else 0
    if tok[at] not in ('rect', 'ellipse'):
        return tok
    head, clauses = tok[:at + 5], []
    for t in tok[at + 5:]:
        if t in OPTS or not clauses:
            clauses.append([t])
        else:
            clauses[-1].append(t)
    return head + [t for clause in sorted(clauses) for t in clause]


def same_token(a, b):
    try:
        return abs(float(a) - float(b)) <= 0.011
    except ValueError:
        return a == b


def compare(a, b):
    """-> list of differences (empty when the faces mean the same)."""
    na, nb = normal(a), normal(b)
    diffs = []
    if len(na) != len(nb):
        diffs.append('statement count %d vs %d' % (len(na), len(nb)))
    for k, (x, y) in enumerate(zip(na, nb)):
        if len(x) != len(y) or not all(same_token(p, q) for p, q in zip(x, y)):
            diffs.append('%d: %s != %s' % (k, ' '.join(x)[:90], ' '.join(y)[:90]))
            if len(diffs) > 5:
                break
    return diffs
