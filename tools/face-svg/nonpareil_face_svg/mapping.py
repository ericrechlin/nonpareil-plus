# SPDX-License-Identifier: GPL-2.0-or-later
"""One `.face` statement <-> one SVG element.

Export writes the SVG-native attributes (what an editor shows and edits) and,
in `data-np`, the statement exactly as written. Import trusts `data-np` only
while the native attributes still agree with it (the cache is valid); once an
element was edited, its native attributes win and the statement is rebuilt.
"""
import re
import xml.etree.ElementTree as ET

from .facefile import FaceError, colour_parts, fmt, unquote

NS = 'http://www.w3.org/2000/svg'
CAP = 0.729           # TeX Gyre Heros cap height, em
WEIGHTS = {'regular': '400', 'book': '450', 'medium': '500', 'bold': '700'}
CLAUSES = ('radius', 'fill', 'gradient', 'stroke', 'uniform', 'texture')
# Statements that draw nothing but whose place among the others matters.
MARKS = ('compact', 'compact-group', 'compact-hide', 'compact-move', 'compact-collapse',
         'stretch-anchor', 'stretch-controls', 'matrix', 'sign', 'printhead', 'hole')


class Raw(list):
    """A statement's tokens with the line as it was written."""

    def __init__(self, tok, raw):
        super().__init__(tok)
        self.raw = raw


def comment_escape(line):
    """An XML comment may not hold '--'."""
    return line.replace('\\', '\\\\').replace('-', '\\-')


def comment_unescape(text):
    return re.sub(r'\\(.)', r'\1', text)


def bounds(body):
    """A canvas for a fragment: the largest coordinates its statements name."""
    w = h = 1.0
    for s in body:
        if isinstance(s, str):
            continue
        t = s.tok
        if s.kind in ('rect', 'ellipse', 'key'):
            at = 2 if s.kind == 'key' else 1
            w, h = max(w, float(t[at]) + float(t[at + 2])), max(h, float(t[at + 1]) + float(t[at + 3]))
        elif s.kind == 'line':
            w, h = max(w, float(t[1]), float(t[3])), max(h, float(t[2]), float(t[4]))
        elif s.kind == 'text':
            w, h = max(w, float(t[1])), max(h, float(t[2]))
        elif s.kind in ('path', 'path+'):
            start = next((i for i, v in enumerate(t) if v in ('M', 'L', 'Q', 'C')), len(t))
            numbers = [v for v in t[start:] if v not in ('M', 'L', 'Q', 'C')]
            w = max([w] + [float(v) for v in numbers[0::2]])
            h = max([h] + [float(v) for v in numbers[1::2]])
    return num(w + 1), num(h + 1)


def colour_names(body):
    """The palette names a fragment's statements use."""
    names = []
    for s in body:
        if isinstance(s, str):
            continue
        t = s.tok
        found = []
        if s.kind == 'path':
            found = [t[1]]
        elif s.kind == 'text':
            found = [t[4]]
        elif s.kind == 'line':
            found = [t[6]]
        elif s.kind in ('rect', 'ellipse'):
            for i, v in enumerate(t):
                if v == 'fill':
                    found.append(t[i + 1])
                elif v == 'gradient':
                    found += t[i + 1:i + 3]
                elif v == 'stroke':
                    found.append(t[i + 1])
        names += [n for n in found if not n.startswith('#') and n not in names]
    return names


def q(tag):
    return '{%s}%s' % (NS, tag)


def num(v):
    return fmt(float(v))


class Ctx:
    """What both directions share: the colour table, the fonts, switch defaults."""

    def __init__(self, colors=None, fonts=None, cap=CAP, switches=None):
        self.colors = dict(colors or {})            # name -> '#rrggbb[aa]'
        self.named = self.colors                    # import: those defined before the element being read
        self.fonts = dict(fonts or {})              # weight -> file
        self.cap = cap
        self.switches = dict(switches or {})        # N -> (positions, default)
        self.gradients = {}                         # import: id -> linearGradient element
        self.keys = {}                              # export: svg id -> code (import: from the metadata)
        self.display_fg = None                      # metadata fallbacks for editors that drop data- attributes
        self.digits_count = None
        self._key_ids = set()

    def unique(self, base):
        ident, k = base, 1
        while ident in self._key_ids:
            k += 1
            ident = '%s-%d' % (base, k)
        self._key_ids.add(ident)
        return ident

    def hex(self, name):
        if name.startswith('#'):
            colour_parts(name)
            return name.lower()
        if name not in self.colors:
            raise FaceError('unknown colour ' + name)
        return self.colors[name].lower()

    def name(self, hexval):
        """An SVG colour as a face writes it: the first name with that value
        defined before this place, else the colour itself (the loader takes both, and
        its palette has room for 128 names only)."""
        hexval = hexval.lower()
        for n, h in self.named.items():
            if h.lower() == hexval:
                return n
        return hexval

    def family(self, weight):
        return 'np-' + (weight if weight in self.fonts else 'regular')


def paint(el, attr, name, ctx):
    h, a = colour_parts(ctx.hex(name))
    el.set(attr, h)
    if a < 1:
        el.set('stop-opacity' if attr == 'stop-color' else attr + '-opacity', '%.4f' % a)


def read_paint(el, attr, ctx):
    v = el.get(attr)
    if v is None or v == 'none':
        return None
    if not re.fullmatch(r'#[0-9a-fA-F]{6}', v):
        raise FaceError('%s="%s": only #rrggbb paints are understood' % (attr, v))
    a = el.get('stop-opacity', el.get('stop-color-opacity')) if attr == 'stop-color' else el.get(attr + '-opacity')
    if a is not None and float(a) < 1:
        v += '%02x' % round(float(a) * 255)
    return ctx.name(v)


# ---- shapes: rect, ellipse (and the when/key-like boxes) ------------------

def shape_options(tok):
    """Options after the geometry: dict with radius, fill, gradient, stroke, uniform."""
    o, i = {}, 0
    while i < len(tok):
        k = tok[i]
        if k == 'radius':
            o['radius'] = tok[i + 1]; i += 2
        elif k == 'fill':
            o['fill'] = tok[i + 1]; i += 2
        elif k == 'gradient':
            o['gradient'] = (tok[i + 1], tok[i + 2]); i += 3
            if i < len(tok) and tok[i] in ('horizontal', 'vertical'):
                o['direction'] = tok[i]; i += 1
        elif k == 'texture':
            j = i + 1
            while j < len(tok) and tok[j] not in CLAUSES:
                j += 1
            o['texture'] = ' '.join(tok[i + 1:j]); i = j
        elif k == 'stroke':
            o['stroke'] = (tok[i + 1], tok[i + 2]); i += 3
        elif k == 'uniform':
            o['uniform'] = (tok[i + 1], tok[i + 2]); i += 3
        else:
            raise FaceError('unknown option ' + k)
    return o


def gradient_id(c1, c2, across=False):
    return ('g-%s-%s%s' % (c1, c2, '-h' if across else '')).replace('#', ':')


def style_shape(el, o, ctx, gradients):
    if 'fill' in o:
        paint(el, 'fill', o['fill'], ctx)
    elif 'gradient' in o:
        across = o.get('direction') == 'horizontal'
        gradients.add((*o['gradient'], across))
        el.set('fill', 'url(#%s)' % gradient_id(*o['gradient'], across))
        if o.get('direction') == 'vertical':
            el.set('data-np-direction', 'vertical')
    else:
        el.set('fill', 'none')
    if 'stroke' in o:
        paint(el, 'stroke', o['stroke'][0], ctx)
        el.set('stroke-width', o['stroke'][1])
    if 'uniform' in o:
        el.set('data-np-uniform', '%s %s' % o['uniform'])
    if 'texture' in o:
        el.set('data-np-texture', o['texture'])


def gradient_colors(fill, ctx):
    ref = re.fullmatch(r'url\(#([^)]+)\)', fill)
    grad = ctx.gradients.get(ref.group(1)) if ref else None
    if grad is None:
        raise FaceError('unknown gradient ' + fill)
    stops = grad.findall(q('stop'))
    if (len(stops) != 2 or stops[0].get('offset') not in ('0', '0%', '0.0')
            or stops[1].get('offset') not in ('1', '100%', '1.0')):
        raise FaceError('gradient %s needs two endpoint stops' % fill)
    names = [read_paint(stop, 'stop-color', ctx) for stop in stops]
    if None in names:
        raise FaceError('missing stop color in gradient ' + fill)
    return names


def read_style(el, ctx):
    """-> option tokens for fill/gradient/stroke/uniform from native attributes."""
    out = []
    fill = el.get('fill')
    if fill and fill.startswith('url('):
        out += ['gradient', *gradient_colors(fill, ctx)]
        grad = ctx.gradients[fill[5:-1]]
        if grad.get('x2', '1') != grad.get('x1', '0'):
            out.append('horizontal')
        elif el.get('data-np-direction'):
            out.append(el.get('data-np-direction'))
    else:
        n = read_paint(el, 'fill', ctx)
        if n:
            out += ['fill', n]
    sc = read_paint(el, 'stroke', ctx)
    if sc:
        out += ['stroke', sc, num(el.get('stroke-width', '1'))]
    if el.get('data-np-texture'):
        out += ['texture'] + el.get('data-np-texture').split()
    if el.get('data-np-uniform'):
        out += ['uniform'] + el.get('data-np-uniform').split()
    return out


def box_to_svg(kind, tok, ctx, gradients):
    """rect/ellipse X Y W H options -> element (stroke drawn inside the box, as
    the renderer does, so the SVG stroke is centred on the inset outline)."""
    x, y, w, h = (float(v) for v in tok[1:5])
    o = shape_options(tok[5:])
    sw = float(o['stroke'][1]) if 'stroke' in o else 0.0
    ix, iy, iw, ih = x + sw / 2, y + sw / 2, w - sw, h - sw
    if kind == 'rect':
        el = ET.Element(q('rect'), x=fmt(ix), y=fmt(iy), width=fmt(iw), height=fmt(ih))
        r = float(o.get('radius', 0))
        if r:
            el.set('rx', fmt(max(r - sw / 2, 0)))
        if 'radius' in o:
            el.set('data-np-radius', o['radius'])
    else:
        el = ET.Element(q('ellipse'), cx=fmt(ix + iw / 2), cy=fmt(iy + ih / 2), rx=fmt(iw / 2), ry=fmt(ih / 2))
    style_shape(el, o, ctx, gradients)
    return el


def box_from_svg(el, ctx):
    """-> (kind, geometry tokens, option tokens) from native attributes."""
    style = read_style(el, ctx)
    sw = float(el.get('stroke-width', '1')) if el.get('stroke') not in (None, 'none') else 0.0
    if el.tag == q('rect'):
        x, y, w, h = (float(el.get(a, '0')) for a in ('x', 'y', 'width', 'height'))
        opts = list(style)
        rx = float(el.get('rx', '0'))
        if rx:
            opts = ['radius', fmt(rx + sw / 2)] + opts
        elif el.get('data-np-radius') == '0':
            opts = ['radius', '0'] + opts
        return 'rect', [fmt(x - sw / 2), fmt(y - sw / 2), fmt(w + sw), fmt(h + sw)], opts
    cx, cy, rx, ry = (float(el.get(a)) for a in ('cx', 'cy', 'rx', 'ry'))
    return 'ellipse', [fmt(cx - rx - sw / 2), fmt(cy - ry - sw / 2), fmt(2 * rx + sw), fmt(2 * ry + sw)], list(style)


# ---- statements -> elements ------------------------------------------------

def to_svg(stmts, ctx, gradients):
    """stmts: [Stmt] forming one element (a `path` with its `path+` lines, else one).
    -> Element."""
    first = stmts[0]
    k, tok = first.kind, first.tok
    when = when_key = None
    if k == 'when' and tok[1] == 'key':
        when_key = (tok[2], tok[3])
        k, tok = tok[4], tok[4:]
    elif k == 'when':
        when = (tok[1], tok[2])
        k, tok = tok[3], tok[3:]
    if k in MARKS:
        el = ET.Element(q('g'))
        el.set('class', 'np-mark')
        el.set('data-np-mark', ' '.join(tok))
    elif k == 'paperbutton' and tok[1] == 'key':
        el = ET.Element(q('g'))
        el.set('class', 'np-mark')
        el.set('data-np-mark', ' '.join(tok))
    elif k in ('rect', 'ellipse'):
        el = box_to_svg(k, tok, ctx, gradients)
    elif k == 'line':
        x1, y1, x2, y2, w, c = tok[1:7]
        el = ET.Element(q('line'), x1=x1, y1=y1, x2=x2, y2=y2)
        el.set('stroke-width', w)
        el.set('stroke-linecap', 'round')
        paint(el, 'stroke', c, ctx)
        if len(tok) > 7 and tok[7] == 'uniform':
            el.set('data-np-uniform', '%s %s' % (tok[8], tok[9]))
        elif len(tok) > 7:
            el.set('data-np-anchors', ' '.join(tok[8:12]))
    elif k == 'path':
        c = tok[1]
        i = 2
        texture = uni = None
        if tok[i] == 'texture':
            j = i + 1
            while tok[j] not in ('uniform', 'anchor', 'M'):
                j += 1
            texture, i = ' '.join(tok[i + 1:j]), j
        if tok[i] == 'uniform':
            uni = (tok[i + 1], tok[i + 2]); i += 3
        d, spans = [], []
        for line in [tok[i:]] + [s.tok[1:] for s in stmts[1:]]:
            anchor = None
            if line and line[0] == 'anchor':      # the line's own commands move with this point
                anchor, line = line[1:3], line[3:]
            start, j = len(d), 0
            while j < len(line):
                cmd = line[j]
                n = {'M': 2, 'L': 2, 'Q': 4, 'C': 6}[cmd]
                d.append(cmd + ' ' + ' '.join(line[j + 1:j + 1 + n]))
                j += 1 + n
            if anchor:
                spans.append('%d %d %s %s' % (start, len(d) - start, *anchor))
        el = ET.Element(q('path'), d=' '.join(d))
        paint(el, 'fill', c, ctx)
        if texture:
            el.set('data-np-texture', texture)
        if uni:
            el.set('data-np-uniform', '%s %s' % uni)
        if spans:
            el.set('data-np-path-anchors', ','.join(spans))
    elif k == 'text':
        x, y, size, c, align = tok[1:6]
        i = 6
        weight = 'regular'
        if i < len(tok) - 1 and tok[i] in WEIGHTS:
            weight = tok[i]; i += 1
        yscale = None
        if tok[i] == 'yscale':
            yscale = tok[i + 1]; i += 2
        uni = None
        if tok[i] == 'uniform':
            uni = (tok[i + 1], tok[i + 2]); i += 3
        text = unquote(tok[i])
        el = ET.Element(q('text'), x=x, y=fmt(float(y) + ctx.cap * float(size) / 2))
        el.set('font-size', size)
        el.set('text-anchor', {'left': 'start', 'center': 'middle', 'right': 'end'}[align])
        el.set('font-family', ctx.family(weight))
        el.set('font-weight', WEIGHTS[weight])
        if yscale:
            el.set('data-np-yscale', yscale)
        el.set('{http://www.w3.org/XML/1998/namespace}space', 'preserve')
        paint(el, 'fill', c, ctx)
        if uni:
            el.set('data-np-uniform', '%s %s' % uni)
        el.text = text
    elif k == 'tag':
        # A marker for the items that follow (HP-41 keyboard overlays): no drawing.
        el = ET.Element(q('g'))
        el.set('class', 'np-tag')
        el.set('data-np-tag', tok[1])
    elif k == 'key':
        code, x, y, w, h = tok[1:6]
        ident = ctx.unique('key-' + code.replace('-', 'm'))
        ctx.keys[ident] = int(code)
        el = ET.Element(q('rect'), id=ident, x=x, y=y, width=w, height=h)
        el.set('class', 'np-key')
        if len(tok) > 6:
            el.set('data-np-key-cover', ' '.join(tok[7:11]))
        if len(tok) > 11:
            el.set('data-np-key-travel', ' '.join(tok[12:]))
        el.set('fill', '#ff00ff'); el.set('fill-opacity', '0')
    elif k == 'display':
        x, y, w, h, bg, fg = tok[1:7]
        el = ET.Element(q('rect'), x=x, y=y, width=w, height=h)
        el.set('class', 'np-display')
        paint(el, 'fill', bg, ctx)
        el.set('data-np-fg', fg)
        if len(tok) >= 9:
            el.set('data-np-magnify-y', ' '.join(tok[7:9]))
        if len(tok) == 11:
            el.set('data-np-magnify-x', ' '.join(tok[9:11]))
    elif k == 'digits':
        count, x, y, w, h = tok[1:6]
        el = ET.Element(q('rect'), x=x, y=y, width=w, height=h)
        el.set('class', 'np-digits')
        el.set('data-np-count', count)
        el.set('fill', 'none'); el.set('stroke', '#808080'); el.set('stroke-width', '0.3')
    elif k == 'segment':
        letter, pts = tok[1], tok[2:]
        el = ET.Element(q('g'), id=ctx.unique('seg-' + letter))
        el.set('class', 'np-seg')
        el.set('data-np-letter', letter)
        el.set('display', 'none')
        rings = [pts] + [h.tok[2:] for h in stmts[1:] if h.kind == 'hole']
        if len(rings) == 1:
            pairs = ' '.join('%s,%s' % (pts[i], pts[i + 1]) for i in range(0, len(pts), 2))
            ET.SubElement(el, q('polygon'), points=pairs)
        else:   # an outline with holes: one path, the rings filled even-odd (the face's rule)
            d = ' '.join('M %s,%s %s Z' % (r[0], r[1], ' '.join('L %s,%s' % (r[i], r[i + 1])
                                                                 for i in range(2, len(r), 2)))
                         for r in rings)
            ET.SubElement(el, q('path'), d=d, **{'fill-rule': 'evenodd'})
    elif k == 'annunciator':
        n, x, y, w, h, size = tok[1:7]
        text, i, weight, yscale = tok[-1], 7, None, None
        if i < len(tok) - 1 and tok[i] in WEIGHTS:
            weight = tok[i]; i += 1
        if i < len(tok) - 1 and tok[i] == 'yscale':
            yscale = tok[i + 1]
        el = ET.Element(q('g'), id=ctx.unique('ann-' + n))
        el.set('class', 'np-ann')
        el.set('data-np-n', n)
        r = ET.SubElement(el, q('rect'), x=x, y=y, width=w, height=h)
        r.set('fill', 'none')
        t = ET.SubElement(el, q('text'), x=fmt(float(x) + float(w) / 2), y=fmt(float(y) + float(h) / 2))
        t.set('font-size', size)
        t.set('text-anchor', 'middle')
        t.set('font-family', ctx.family(weight or 'regular'))
        if weight:
            el.set('data-np-weight', weight)
        if yscale:
            el.set('data-np-yscale', yscale)
        t.text = unquote(text)
    elif k == 'paper':
        x, y, w, h = tok[1:5]
        el = ET.Element(q('rect'), x=x, y=y, width=w, height=h)
        el.set('class', 'np-paper')
        el.set('fill', '#ffffff'); el.set('fill-opacity', '0.35')
        if len(tok) > 5:
            el.set('data-np-after-print', tok[5])
    elif k == 'paperbutton':
        # The printer's own button: hit-tested, drawn as an outline only.
        x, y, w, h = tok[1:5]
        el = ET.Element(q('rect'), x=x, y=y, width=w, height=h)
        el.set('class', 'np-paperbutton')
        el.set('fill', 'none'); el.set('stroke', '#00a0ff'); el.set('stroke-width', '0.3')
    elif k == 'switchlabel':
        n, pos, x, y, w, h = tok[1:7]
        el = ET.Element(q('rect'), id='switchlabel-%s-%s' % (n, pos), x=x, y=y, width=w, height=h)
        el.set('class', 'np-switchlabel')
        el.set('fill', 'none')
        el.set('stroke', 'none')
    elif k == 'switch':
        n, x, y, w, h, positions, default = tok[1:8]
        el = ET.Element(q('g'), id='switch-' + n)
        el.set('class', 'np-switch')
        el.set('data-np-positions', positions)
        el.set('data-np-default', default)
        b = ET.SubElement(el, q('rect'), x=x, y=y, width=w, height=h)
        b.set('class', 'np-box'); b.set('fill', 'none'); b.set('stroke', '#00a0ff'); b.set('stroke-width', '0.3')
        if len(tok) > 8:
            if tok[8] != 'area':
                raise FaceError('switch: unknown option ' + tok[8])
            a = ET.SubElement(el, q('rect'), x=tok[9], y=tok[10], width=tok[11], height=tok[12])
            a.set('class', 'np-area'); a.set('fill', 'none'); a.set('stroke', '#00a0ff')
            a.set('stroke-width', '0.3'); a.set('stroke-dasharray', '2 2')
    else:
        raise FaceError('no SVG form for statement ' + k)
    if when_key:
        el.set('data-np-when-key', '%s %s' % when_key)
        if when_key[1] == '1':
            el.set('display', 'none')
    if when:
        n, p = when
        el.set('data-np-when', '%s %s' % when)
        default = ctx.switches.get(n, (None, None))[1]
        if default is not None and p != default:
            el.set('display', 'none')
    el.set('data-np', '\n'.join(s.line() for s in stmts))
    return el


# ---- elements -> statements ------------------------------------------------

def cached(el):
    """The statements in data-np, or None."""
    v = el.get('data-np')
    if v is None:
        return None
    from .facefile import Stmt, tokens
    out = []
    for part in re.split(r'\n| \| (?=path\+ |hole )', v):      # ' | ': files an older version wrote
        tok = tokens(part)
        if '#' in tok[1:]:
            tok = tok[:tok.index('#', 1)]
        out.append(Stmt(tok, part))
    return out


def _ended(spans, index):
    """Whether an anchored run ends just before command `index`."""
    return any(start + count == index for start, (count, _) in spans.items())


def spans_anchor(spans, index):
    """The anchor of the run command `index` is in."""
    return next(anchor for start, (count, anchor) in spans.items() if start <= index < start + count)


def path_from_svg(el, ctx):
    d = re.findall(r'[MLQCHVZmlqchvzSsTtAa]|-?\d*\.?\d+(?:e-?\d+)?', el.get('d', ''))
    out, i, cx, cy, sx, sy = [], 0, 0.0, 0.0, 0.0, 0.0
    cmd = None
    while i < len(d):
        if re.fullmatch(r'[A-Za-z]', d[i]):
            cmd = d[i]; i += 1
            if cmd in 'Zz':
                cx, cy = sx, sy
                continue
        if cmd in 'AaSsTt':
            raise FaceError('path command %s is not supported (use M L Q C, H, V, Z)' % cmd)
        rel = cmd.islower()
        c = cmd.upper()
        n = {'M': 2, 'L': 2, 'Q': 4, 'C': 6, 'H': 1, 'V': 1}[c]
        a = [float(v) for v in d[i:i + n]]
        i += n
        if rel:
            for k in range(len(a)):
                a[k] += (cx, cy)[(k % 2) if c not in 'HV' else (0 if c == 'H' else 1)]
        if c == 'H':
            c, a = 'L', [a[0], cy]
        elif c == 'V':
            c, a = 'L', [cx, a[0]]
        out.append([c] + a)
        cx, cy = a[-2], a[-1]
        if c == 'M':
            sx, sy = cx, cy
            cmd = 'l' if rel else 'L'
    return out


def from_svg(el, ctx):
    """Statements for one element (a list of token lists), or None to skip."""
    cls = (el.get('class') or '').split()
    tag = el.tag.split('}')[-1]
    cache = cached(el)
    if cache is not None and _cache_valid(el, cache, ctx):
        return [Raw(s.tok, s.raw) for s in cache]
    when = []
    if el.get('data-np-when'):
        n, p = el.get('data-np-when').split()
        when = ['when', n, p]
    if el.get('data-np-when-key'):
        code, state = el.get('data-np-when-key').split()
        when = ['when', 'key', code, state]
    if 'np-mark' in cls:
        from .facefile import tokens
        return [tokens(el.get('data-np-mark'))]
    if 'np-tag' in cls:
        return [['tag', el.get('data-np-tag') or 'none']]
    if 'np-key' in cls:
        ident = el.get('id', '')
        code = ctx.keys.get(ident)
        m = re.fullmatch(r'key-(m?\d+)(-\d+)?', ident)
        if code is None and m:
            code = int(m.group(1).replace('m', '-'))
        if code is None:
            raise FaceError('key box %r has no code (metadata "keys" or an id like key-35)' % ident)
        cover = el.get('data-np-key-cover', '').split()
        if cover and len(cover) != 4:
            raise FaceError('key cover needs four coordinates')
        travel = el.get('data-np-key-travel', '').split()
        box = [num(el.get(a)) for a in ('x', 'y', 'width', 'height')]
        return [['key', str(code), *box, *(['cover', *map(num, cover)] if cover else []),
                 *(['travel', *travel] if travel else [])]]
    if 'np-display' in cls:
        fg = el.get('data-np-fg') or ctx.display_fg
        box = [num(el.get(a)) for a in ('x', 'y', 'width', 'height')]
        magnify = (el.get('data-np-magnify-y') or '').split()
        magnify_x = (el.get('data-np-magnify-x') or '').split()
        if magnify_x and not magnify:
            raise FaceError('horizontal display magnification bounds require vertical bounds')
        return [['display', *box, read_paint(el, 'fill', ctx), fg, *magnify, *magnify_x]]
    if 'np-digits' in cls:
        count = el.get('data-np-count') or ctx.digits_count
        return [['digits', count] + [num(el.get(a)) for a in ('x', 'y', 'width', 'height')]]
    if 'np-paperbutton' in cls:
        return [['paperbutton'] + [num(el.get(a)) for a in ('x', 'y', 'width', 'height')]]
    if 'np-paper' in cls:
        after = el.get('data-np-after-print')
        return [['paper'] + [num(el.get(a)) for a in ('x', 'y', 'width', 'height')] + ([after] if after else [])]
    if 'np-seg' in cls:
        letter = el.get('data-np-letter') or re.fullmatch(r'seg-(\w+?)(-\d+)?', el.get('id', '')).group(1)
        p = el.find(q('path'))
        if p is None:
            pts = el.find(q('polygon')).get('points').replace(',', ' ').split()
            return [['segment', letter] + [num(v) for v in pts]]
        rings = [r.split() for r in re.split(r'\bM\b', p.get('d', '')) if r.strip()]
        out = []
        for n, r in enumerate(rings):
            coords = [v for tok in r if tok not in ('L', 'Z') for v in tok.replace(',', ' ').split()]
            out.append(['segment' if n == 0 else 'hole', letter] + [num(v) for v in coords])
        return out
    if 'np-ann' in cls:
        r, t = el.find(q('rect')), el.find(q('text'))
        ann = el.get('data-np-n') or re.fullmatch(r'ann-(\d+)(-\d+)?', el.get('id', '')).group(1)
        weight, yscale = el.get('data-np-weight'), el.get('data-np-yscale')
        return [['annunciator', ann] + [num(r.get(a)) for a in ('x', 'y', 'width', 'height')]
                + [num(t.get('font-size'))] + ([weight] if weight else [])
                + (['yscale', yscale] if yscale else []) + ['"%s"' % (t.text or '')]]
    if 'np-switchlabel' in cls:
        match = re.fullmatch(r'switchlabel-(\d+)-(\d+)', el.get('id', ''))
        if not match:
            raise FaceError('switch label needs an id like switchlabel-0-1')
        return [['switchlabel', *match.groups(),
                 *[num(el.get(a)) for a in ('x', 'y', 'width', 'height')]]]
    if 'np-switch' in cls:
        n = el.get('id', '').replace('switch-', '')
        b = el.find(q('rect') + "[@class='np-box']")
        positions = el.get('data-np-positions') or ctx.switches[n][0]
        default = el.get('data-np-default') or ctx.switches[n][1]
        tok = ['switch', n] + [num(b.get(a)) for a in ('x', 'y', 'width', 'height')] + [positions, default]
        a = el.find(q('rect') + "[@class='np-area']")
        if a is not None:
            tok += ['area'] + [num(a.get(k)) for k in ('x', 'y', 'width', 'height')]
        return [tok]
    if tag in ('rect', 'ellipse', 'circle'):
        if tag == 'circle':
            r = float(el.get('r'))
            el.tag = q('ellipse'); el.set('rx', fmt(r)); el.set('ry', fmt(r))
        kind, geom, opts = box_from_svg(el, ctx)
        return [when + [kind] + geom + opts]
    if tag == 'line':
        w = num(el.get('stroke-width', '1'))
        c = read_paint(el, 'stroke', ctx)
        tok = ['line'] + [num(el.get(a)) for a in ('x1', 'y1', 'x2', 'y2')] + [w, c]
        if el.get('data-np-uniform'):
            tok += ['uniform'] + el.get('data-np-uniform').split()
        if el.get('data-np-anchors'):
            tok += ['anchors'] + el.get('data-np-anchors').split()
        return [when + tok]
    if tag == 'path':
        c = read_paint(el, 'fill', ctx)
        cmds = []
        for seg in path_from_svg(el, ctx):
            cmds.append([seg[0]] + [fmt(v) for v in seg[1:]])
        head = ['path', c]
        if el.get('data-np-texture'):
            head += ['texture'] + el.get('data-np-texture').split()
        if el.get('data-np-uniform'):
            head += ['uniform'] + el.get('data-np-uniform').split()
        spans = {}
        for item in filter(None, el.get('data-np-path-anchors', '').split(',')):
            start, count, ax, ay = item.split()
            if int(start) + int(count) > len(cmds):
                raise FaceError('the path anchors no longer match the path: edit data-np-path-anchors')
            spans[int(start)] = (int(count), ['anchor', ax, ay])
        out, cur, left = [], when + head, 0
        for index, cm in enumerate(cmds):
            anchor = spans.get(index)
            # An anchored run has lines of its own, and so does what follows it.
            split = anchor is not None or (left == 0 and index - 1 >= 0 and spans and _ended(spans, index))
            if split and index:
                out.append(cur)
                cur = ['path+']
            if anchor:
                left = anchor[0]
                cur = cur + anchor[1]
            if len(cur) + len(cm) > 62:        # the format's 64 tokens a line
                out.append(cur)
                cur = ['path+'] + (spans_anchor(spans, index) if left else [])
            cur = cur + cm
            left = max(0, left - 1)
        out.append(cur)
        return out
    if tag == 'text':
        size = num(el.get('font-size'))
        fam = el.get('font-family', 'np-regular').replace('np-', '')
        weight = fam if fam in ('book', 'bold', 'medium') else 'regular'
        if weight == 'regular' and el.get('font-weight') in ('700', 'bold'):
            weight = 'bold'
        if weight == 'regular' and el.get('font-weight') == '500':
            weight = 'medium'
        anchor = {'start': 'left', 'middle': 'center', 'end': 'right'}[el.get('text-anchor', 'start')]
        tok = ['text', num(el.get('x')), fmt(float(el.get('y')) - ctx.cap * float(size) / 2), size,
               read_paint(el, 'fill', ctx), anchor]
        if weight != 'regular':
            tok.append(weight)
        if el.get('data-np-yscale'):
            tok += ['yscale', el.get('data-np-yscale')]
        if el.get('data-np-uniform'):
            tok += ['uniform'] + el.get('data-np-uniform').split()
        tok.append('"%s"' % (el.text or ''))
        if when and when[1] != 'key':
            raise FaceError('text cannot take a switch "when"')
        return [when + tok]
    return None


def _cache_valid(el, cache, ctx):
    """The cached statement still describes the element: rebuild what export
    would have written from it and compare the native attributes."""
    try:
        gradients = set()
        probe = to_svg(cache, _Probe(ctx), gradients)
    except Exception:
        return False
    if not _same(probe, el):
        return False
    for original in gradients:
        actual = gradient_colors(el.get('fill'), ctx)
        grad = ctx.gradients[el.get('fill')[5:-1]]
        if (grad.get('x2', '1') != grad.get('x1', '0')) != original[2]:
            return False
        original = original[:2]
        if any(ctx.hex(name) != ctx.hex(old) for name, old in zip(actual, original)):
            return False
    return True


class _Probe:
    """A throwaway context so validating does not register keys twice."""

    def __init__(self, ctx):
        self.__dict__.update(ctx.__dict__)
        self._key_ids = set()
        self.keys = {}

    hex = Ctx.hex
    name = Ctx.name
    unique = Ctx.unique
    family = Ctx.family


def _same(a, b):
    ignore = {'data-np'}
    aa = {k: v for k, v in a.attrib.items() if k not in ignore}
    bb = {k: v for k, v in b.attrib.items() if k not in ignore}
    if 'id' in aa and 'id' not in bb:
        aa.pop('id')
    if 'id' in bb and 'id' not in aa:
        bb.pop('id')
    aa.pop('id', None); bb.pop('id', None)       # key ids are renamed freely
    aa.pop('display', None); bb.pop('display', None)
    aa.pop('visibility', None); bb.pop('visibility', None)      # an overlay tag hides, not edits
    ca, cb = list(a), list(b)
    # Between a group's children there is only the file's own layout.
    text = (lambda e: (e.text or '').strip()) if ca else (lambda e: e.text or '')
    if aa != bb or text(a) != text(b):
        return False
    return len(ca) == len(cb) and all(_same(x, y) for x, y in zip(ca, cb))
