# SPDX-License-Identifier: GPL-2.0-or-later
"""The format's stretch rules (nonpareil-native native/face.c np_face_resolve
and the item mapping that follows it), applied to a `.face` text: the result is
a face of the target size, in target pixels, with nothing left to stretch.
Exported as SVG it is a preview of what a window of that shape shows.

What is ported: boxes (key, display, paper, paper button, switch box, area and labels; each edge
rounds), shapes, lines, paths and text with and without `uniform`, the digit
block (uniform cells, centred), segments (scaled with the cell) and the
annunciators (their grow rule), `stretch-anchor` groups and the point anchors of
paths and lines. The preview shows the whole face: `compact` statements are not
applied. The renderer's two-pass switch repainting is not a layout rule and is
not involved.
"""
import copy
import math

from .facefile import HEADER, FaceError, Stmt, dump, fmt, parse


def lround(v):
    return int(math.floor(v + 0.5)) if v >= 0 else -int(math.floor(-v + 0.5))


class Xf:
    def __init__(self, w0, h0, amin, amax, W, H):
        self.sx, self.sy = W / w0, H / h0
        if self.sx / self.sy > amax:
            self.sx = self.sy * amax
        elif self.sx / self.sy < amin:
            self.sy = self.sx / amin
        self.s = min(self.sx, self.sy)
        self.ox = (W - w0 * self.sx) / 2
        self.oy = (H - h0 * self.sy) / 2

    def X(self, x):
        return self.ox + x * self.sx

    def Y(self, y):
        return self.oy + y * self.sy

    def box(self, x, y, w, h):
        x0, y0 = lround(self.X(x)), lround(self.Y(y))
        x1, y1 = lround(self.X(x + w)), lround(self.Y(y + h))
        return x0, y0, x1 - x0, y1 - y0


def f(v):
    return float(v)


CLAUSES = ('radius', 'fill', 'gradient', 'stroke', 'uniform', 'texture')


def split_opts(tok, i):
    """Option dict from tok[i:] (radius, fill, gradient, stroke, uniform, texture)."""
    o = {}
    while i < len(tok):
        k = tok[i]
        if k in ('radius', 'fill'):
            o[k] = [tok[i + 1]]; i += 2
        elif k in ('gradient', 'stroke', 'uniform'):
            o[k] = [tok[i + 1], tok[i + 2]]; i += 3
            if k == 'gradient' and tok[i:i + 1] in (['horizontal'], ['vertical']):
                o[k].append(tok[i]); i += 1
        elif k == 'texture':
            j = i + 1
            while j < len(tok) and tok[j] not in CLAUSES:
                j += 1
            o[k] = tok[i + 1:j]; i = j
        else:
            raise FaceError('unknown option ' + k)
    return o


def anchored(t, anchor):
    """The transform of a `stretch-anchor` group: the anchor moves with the
    case and everything about it scales by the smaller factor."""
    u = copy.copy(t)
    u.ox, u.oy = t.X(anchor[0]) - anchor[0] * t.s, t.Y(anchor[1]) - anchor[1] * t.s
    u.sx = u.sy = t.s
    return u


def point_delta(t, x, y, ax, ay):
    """How far, in target pixels, a point anchored to (AX, AY) moves from its
    per-axis place; '-' leaves that axis alone."""
    return (0 if ax == '-' else (f(ax) - x) * (t.sx - t.s),
            0 if ay == '-' else (f(ay) - y) * (t.sy - t.s))


def stretch_face(text, W, H):
    items = parse(text)
    stmts = [i for i in items if not isinstance(i, str)]
    head = {}
    for s in stmts:
        if s.kind == 'size':
            head['size'] = (f(s.tok[1]), f(s.tok[2]))
        elif s.kind == 'aspect':
            head['aspect'] = (0.0, float('inf')) if s.tok[1] == 'free' else (f(s.tok[1]), f(s.tok[2]))
        elif s.kind == 'background':
            head['background'] = s.tok[1]
        elif s.kind == 'digits':
            head['digits'] = [f(v) for v in s.tok[1:6]]
        elif s.kind == 'display':
            head['display'] = [f(v) for v in s.tok[1:5]]
    if 'size' not in head:
        raise FaceError('no size statement')
    w0, h0 = head['size']
    amin, amax = head.get('aspect', (1.0, 1.0))
    t = Xf(w0, h0, amin, amax, W, H)
    stretched = abs(t.sx - t.sy) > 1e-9
    out = []
    path_uni = None
    # --- the glass and the digit block
    dx, dy, dw, dh = t.box(*head['display']) if 'display' in head else (0, 0, 0, 0)
    block = None
    if 'digits' in head:
        n, gx0, gy0, cw0, ch0 = head['digits']
        cw, ch = math.floor(cw0 * t.s + 1e-9), math.floor(ch0 * t.s + 1e-9)
        if cw < 2 or ch < 2:
            raise FaceError('the digit cells are under 2 px at %dx%d' % (W, H))
        cx, cy = t.X(gx0 + n * cw0 / 2), t.Y(gy0 + ch0 / 2)
        gx, gy = lround(cx - n * cw / 2.0), lround(cy - ch / 2.0)
        gx, gy = max(gx, dx), max(gy, dy)
        block = (int(n), gx, gy, cw, ch, cw0, ch0, gx0, gy0)
    anns = [s for s in stmts if s.kind == 'annunciator']
    ann_out = annunciators(anns, t, (dx, dy, dw, dh), block) if anns else {}
    group = None                    # the current `stretch-anchor`
    controls = False                # `stretch-controls`: boxes follow it too
    owners = {}                     # ('key', code) or ('switch', n) -> its group
    path_t = t
    for it in items:
        if isinstance(it, str):
            out.append(it)
            continue
        s = it
        k, tok = s.kind, list(s.tok)
        here = anchored(t, group) if group and stretched else t
        box_t = here if controls else t
        if k == 'size':
            tok = ['size', fmt(W), fmt(H)]
        elif k == 'aspect' and tok[1] != 'free':
            tok = ['aspect', fmt(amin), fmt(amax)]
        elif k == 'overlay-scale':
            # the renderer scales an overlay by the layout's uniform scale (face.c, L->overlay_scale)
            tok = ['overlay-scale', fmt(f(tok[1]) * t.s)]
        elif k == 'stretch-anchor':
            group = None if tok[1] == 'none' else (f(tok[1]), f(tok[2]))
        elif k == 'stretch-controls':
            controls = True
        elif k in ('rect', 'ellipse', 'line', 'text', 'when', 'path'):
            item_t, pre = here, []
            if k == 'when':
                key = tok[1] == 'key'
                pre, tok = (tok[:4], tok[4:]) if key else (tok[:3], tok[3:])
                owner = owners.get(('key', pre[2]) if key else ('switch', pre[1]))
                if owner and stretched:
                    item_t = anchored(t, owner)
                k = tok[0]
            if k == 'path':
                i = 2
                texture, path_uni, path_t = [], None, item_t
                if tok[i] == 'texture':
                    j = i + 1
                    while tok[j] not in ('uniform', 'anchor', 'M'):
                        j += 1
                    texture, i = tok[i:j], j
                if tok[i] == 'uniform':
                    path_uni = (f(tok[i + 1]), f(tok[i + 2])); i += 3
                tok = pre + ['path', tok[1]] + texture + path_line(tok[i:], item_t, path_uni)
            else:
                tok = pre + shape(k, tok, item_t)
        elif k == 'path+':
            tok = ['path+'] + path_line(tok[1:], path_t, path_uni)
        elif k == 'key':
            if controls and group:
                owners['key', tok[1]] = group
            extra = []
            if tok[6:7] == ['cover']:
                x, y, w, h = (f(v) for v in tok[7:11])
                extra = ['cover', *[fmt(v) for v in (box_t.X(x), box_t.Y(y), w * box_t.sx, h * box_t.sy)]]
                if tok[11:12] == ['travel']:
                    extra += ['travel', *[fmt(f(v) * box_t.s) for v in tok[12:]]]
            box = box_t.box(*(f(v) for v in tok[2:6]))
            tok = tok[:2] + [str(v) for v in box] + extra
        elif k == 'display':
            magnify = [str(lround(t.Y(f(y)))) for y in tok[7:9]]
            magnify.extend(str(lround(t.X(f(x)))) for x in tok[9:11])
            tok = ['display', str(dx), str(dy), str(dw), str(dh), *tok[5:7], *magnify]
        elif k == 'paper':
            tok = ['paper'] + [str(v) for v in t.box(*(f(v) for v in tok[1:5]))] + tok[5:]
        elif k == 'paperbutton' and tok[1] != 'key':
            tok = ['paperbutton'] + [str(v) for v in t.box(*(f(v) for v in tok[1:5]))]
        elif k == 'digits':
            tok = ['digits', str(block[0]), str(block[1]), str(block[2]), str(block[3]), str(block[4])]
        elif k in ('segment', 'hole') and block:
            n, gx, gy, cw, ch, cw0, ch0, _, _ = block
            pts = [f(v) for v in tok[2:]]
            tok = [k, tok[1]] + [fmt(v * (cw / cw0 if i % 2 == 0 else ch / ch0)) for i, v in enumerate(pts)]
        elif k == 'annunciator':
            tok = ann_out[tok[1]]
        elif k == 'switchlabel':
            tok = tok[:3] + [str(v) for v in box_t.box(*(f(v) for v in tok[3:7]))]
        elif k == 'switch':
            if controls and group:
                owners['switch', tok[1]] = group
            b = box_t.box(*(f(v) for v in tok[2:6]))
            a = box_t.box(*(f(v) for v in tok[9:13])) if len(tok) > 8 else None
            tok = ['switch', tok[1]] + [str(v) for v in b] + tok[6:8] + (['area'] + [str(v) for v in a] if a else [])
        out.append(Stmt(tok))
    return dump(out), t


def mapped_shape(tok, t, o, x, y, w, h):
    """rect/ellipse/when-shapes geometry after the stretch."""
    if 'uniform' in o:
        ax, ay = f(o['uniform'][0]), f(o['uniform'][1])
        return (t.X(ax) + (x - ax) * t.s, t.Y(ay) + (y - ay) * t.s, w * t.s, h * t.s)
    return (t.X(x), t.Y(y), w * t.sx, h * t.sy)


def shape(k, tok, t):
    """A rect, ellipse, line or text statement at the target size."""
    if k in ('rect', 'ellipse'):
        x, y, w, h = (f(v) for v in tok[1:5])
        o = split_opts(tok, 5)
        nx, ny, nw, nh = mapped_shape(tok, t, o, x, y, w, h)
        out = [k, fmt(nx), fmt(ny), fmt(nw), fmt(nh)]
        if 'radius' in o:
            out += ['radius', fmt(f(o['radius'][0]) * t.s)]
        for key in ('fill', 'gradient', 'texture'):
            if key in o:
                out += [key] + o[key]
        if 'stroke' in o:
            out += ['stroke', o['stroke'][0], fmt(f(o['stroke'][1]) * t.s)]
        return out
    if k == 'line':
        x1, y1, x2, y2, w = (f(v) for v in tok[1:6])
        if tok[7:8] == ['uniform']:
            ax, ay = f(tok[8]), f(tok[9])
            pts = [t.X(ax) + (x1 - ax) * t.s, t.Y(ay) + (y1 - ay) * t.s,
                   t.X(ax) + (x2 - ax) * t.s, t.Y(ay) + (y2 - ay) * t.s]
        else:
            pts = [t.X(x1), t.Y(y1), t.X(x2), t.Y(y2)]
            if tok[7:8] == ['anchors']:
                pts[:2] = [p + d for p, d in zip(pts[:2], point_delta(t, x1, y1, tok[8], tok[9]))]
                pts[2:] = [p + d for p, d in zip(pts[2:], point_delta(t, x2, y2, tok[10], tok[11]))]
        return ['line'] + [fmt(v) for v in pts] + [fmt(w * t.s), tok[6]]
    if k == 'text':
        x, y, size = f(tok[1]), f(tok[2]), f(tok[3])
        rest = tok[4:]
        uni = None
        if 'uniform' in rest[:-1]:
            j = rest.index('uniform')
            uni = (f(rest[j + 1]), f(rest[j + 2]))
            rest = rest[:j] + rest[j + 3:]
        if uni:
            nx, ny = t.X(uni[0]) + (x - uni[0]) * t.s, t.Y(uni[1]) + (y - uni[1]) * t.s
        else:
            nx, ny = t.X(x), t.Y(y)
        return ['text', fmt(nx), fmt(ny), fmt(size * t.s)] + rest
    raise FaceError('cannot stretch ' + k)


def path_line(tokens, t, uni):
    """The commands of one `path` or `path+` line, with the line's point anchor."""
    anchor = None
    if tokens[:1] == ['anchor']:
        anchor, tokens = tokens[1:3], tokens[3:]
    out, j = [], 0
    while j < len(tokens):
        c = tokens[j]
        n = {'M': 2, 'L': 2, 'Q': 4, 'C': 6}[c]
        vals = [f(v) for v in tokens[j + 1:j + 1 + n]]
        mapped = []
        for x, y in zip(vals[0::2], vals[1::2]):
            if uni:
                mapped += [t.X(uni[0]) + (x - uni[0]) * t.s, t.Y(uni[1]) + (y - uni[1]) * t.s]
            else:
                ex, ey = point_delta(t, x, y, *anchor) if anchor else (0, 0)
                mapped += [t.X(x) + ex, t.Y(y) + ey]
        out += [c] + [fmt(v) for v in mapped]
        j += 1 + n
    return out


def annunciators(anns, t, display, block):
    """The grow rule of np_face_resolve; -> {N: statement tokens} in absolute
    target pixels."""
    if not block:                   # a dot matrix: each box stretches with the face
        return {s.tok[1]: ['annunciator', s.tok[1], *[str(v) for v in t.box(*(f(v) for v in s.tok[2:6]))],
                           fmt(f(s.tok[6]) * t.s), *s.tok[7:]] for s in anns}
    n, gx, gy, cw, ch, cw0, ch0, gx0, gy0 = block
    A = []
    for s in anns:
        i, x, y, w, h, size = s.tok[1], *(f(v) for v in s.tok[2:7])
        A.append(dict(n=i, x=x, y=y, w=w, h=h, size=size, rest=s.tok[7:]))
    same = lambda a, b: b['y'] < a['y'] + a['h'] and a['y'] < b['y'] + b['h']
    centre = []
    for a in A:
        lo, hi = a['x'], a['x'] + a['w']
        more = True
        while more:
            more = False
            for b in A:
                if b is not a and same(a, b) and (
                        (abs(b['x'] + b['w'] - lo) < 1 and b['x'] < lo) or
                        (abs(b['x'] - hi) < 1 and b['x'] + b['w'] > hi)):
                    lo, hi = min(lo, b['x']), max(hi, b['x'] + b['w'])
                    more = True
        centre.append((lo + hi) / 2)
    smallest = min(a['size'] for a in A)
    grow = 1e9
    for i, a in enumerate(A):
        for j, b in enumerate(A):
            if j != i and same(a, b) and b['x'] >= a['x'] + a['w'] + 1:
                k = (a['x'] + a['w'] - centre[i]) - (b['x'] - centre[j])
                keep = min(2, b['x'] - a['x'] - a['w'])
                if k > 0 and (centre[j] - centre[i] - keep) / k < grow:
                    grow = (centre[j] - centre[i] - keep) / k
    ANN_MIN_PX = 7.0                    # NP_FACE_ANN_MIN_PX in native/face.h; checked against the source on use
    want = ANN_MIN_PX / (smallest * t.s) if smallest * t.s < ANN_MIN_PX else 1
    grow = max(1, min(grow, want))
    dx, dy, dw, dh = display
    out = {}
    for i, a in enumerate(A):
        size = a['size'] * t.s
        w, h = a['w'] * t.s * grow, a['h'] * t.s * grow
        ax = gx + (centre[i] - gx0 + (a['x'] - centre[i]) * grow) * t.s
        ay = gy + (a['y'] + a['h'] / 2 - gy0) * t.s - h / 2
        if ay + h > dy + dh:
            ay = dy + dh - h
        if ax < dx:
            ax = dx
        if ax + w > dx + dw:
            ax = dx + dw - w
        x0, y0, x1, y1 = lround(ax), lround(ay), lround(ax + w), lround(ay + h)
        out[a['n']] = ['annunciator', a['n'], str(x0), str(y0), str(x1 - x0), str(y1 - y0), fmt(size * grow), *a['rest']]
    return out
