# SPDX-License-Identifier: GPL-2.0-or-later
"""face -> svg (+ metadata) and svg (+ metadata) -> face."""
import json
import re
import xml.etree.ElementTree as ET

from . import mapping as M
from .facefile import HEADER, FaceError, Stmt, is_statement, parse, unquote

# Lines that continue the element before them: a header entry never sits among them.
CONTINUATIONS = ('path+', 'hole')

ET.register_namespace('', M.NS)
XML_SPACE = '{http://www.w3.org/XML/1998/namespace}space'


def export_face(text):
    """-> (svg text, metadata dict)"""
    items = parse(text)
    leading, header, body = [], [], []        # header: [after, line]; after counts elements
    seen_statement = False
    n_body = 0
    between = []                              # blank and comment lines not yet placed
    for it in items:
        if isinstance(it, str):
            (between if seen_statement else leading).append(it)
            continue
        seen_statement = True
        if it.kind in HEADER:
            header.extend([n_body, line] for line in between)
            header.append([n_body, it.line()])
        else:
            body.extend(between)
            body.append(it)
            if it.kind not in CONTINUATIONS:
                n_body += 1
        between = []
    body.extend(between)
    colors = {}
    fonts = {}
    size = None
    for _, line in header:
        if not is_statement(line):
            continue
        t = parse(line)[0]
        if t.kind == 'color':
            colors[t.tok[1]] = t.tok[2]
        elif t.kind == 'font':
            fonts[t.tok[1]] = unquote(t.tok[2])
        elif t.kind == 'size':
            size = (t.tok[1], t.tok[2])
    fragment = size is None
    placeholders = {}
    if fragment:
        # A piece of a face (a pac's lettering or case part): its host has the size and palette.
        size = M.bounds(body)
        for name in M.colour_names(body):
            if name not in colors:
                colors[name] = placeholders[name] = '#7f7f%02x' % (len(placeholders) & 255)
    switches = {}
    for b in body:
        if not isinstance(b, str) and b.kind == 'switch':
            switches[b.tok[1]] = (b.tok[6], b.tok[7])
    ctx = M.Ctx(colors, fonts, switches=switches)
    gradients = set()
    els = []
    i = 0
    tag = "none"
    while i < len(body):
        b = body[i]
        if isinstance(b, str):
            els.append(ET.Comment('np-line:' + M.comment_escape(b)))
            i += 1
            continue
        group = [b]
        i += 1
        if b.kind == 'path' or (b.kind == 'when' and b.tok[1] == 'key' and b.tok[4] == 'path'):
            while i < len(body) and not isinstance(body[i], str) and body[i].kind == 'path+':
                group.append(body[i]); i += 1
        if b.kind == 'segment':      # its holes (the HP-19C roundel's counters) belong to its element
            while (i < len(body) and not isinstance(body[i], str) and body[i].kind == 'hole'
                   and body[i].tok[1] == b.tok[1]):
                group.append(body[i]); i += 1
        el = M.to_svg(group, ctx, gradients)
        if b.kind == 'tag':
            tag = b.tok[1]
        elif tag == 'overlay-down':
            # Keep the alternate artwork editable and in the round trip.
            el.set('visibility', 'hidden')
        els.append(el)
    root = ET.Element(M.q('svg'), viewBox='0 0 %s %s' % size, width=size[0], height=size[1])
    root.set('data-np-face', '1')
    defs = ET.SubElement(root, M.q('defs'))
    css = ''.join('@font-face{font-family:np-%s;font-weight:%s;src:url("%s")}' % (w, M.WEIGHTS[w], f)
                  for w, f in fonts.items())   # the weight told, or the browser would embolden the bold file again
    css += '.np-key,.np-box,.np-area{pointer-events:all}'
    st = ET.SubElement(defs, M.q('style'))
    st.text = css
    for c1, c2, across in sorted(gradients):
        g = ET.SubElement(defs, M.q('linearGradient'), id=M.gradient_id(c1, c2, across), x1='0', y1='0',
                          x2='1' if across else '0', y2='0' if across else '1')
        for off, c in (('0', c1), ('1', c2)):
            stop = ET.SubElement(g, M.q('stop'), offset=off)
            M.paint(stop, 'stop-color', c, ctx)
    bg = next((parse(l)[0].tok[1] for _, l in header if is_statement(l) and parse(l)[0].kind == 'background'), None)
    if bg is not None:       # the canvas fill, behind everything (the renderer's `background`)
        r = ET.SubElement(root, M.q('rect'), x='0', y='0', width=size[0], height=size[1])
        r.set('class', 'np-background')
        M.paint(r, 'fill', bg, ctx)
    for e in els:
        root.append(e)
    meta = {'version': 1, 'header': header, 'leading_comments': leading, 'cap_height': M.CAP,
            'keys': ctx.keys, 'switches': {n: list(v) for n, v in switches.items()}}
    if fragment:
        meta['fragment'] = True
        meta['placeholders'] = placeholders
    for b in body:
        if not isinstance(b, str) and b.kind == 'display':
            meta['display_fg'] = b.tok[6]
        if not isinstance(b, str) and b.kind == 'digits':
            meta['digits_count'] = b.tok[1]
    svg = ET.tostring(root, encoding='unicode')
    svg = re.sub(r'>(?=<)', '>\n', svg)
    return '<?xml version="1.0" encoding="UTF-8"?>\n' + svg + '\n', meta


def _parse_svg(text):
    parser = ET.XMLParser(target=ET.TreeBuilder(insert_comments=True))
    root = ET.fromstring(text.encode('utf-8') if isinstance(text, str) else text, parser)
    # Editors commonly leave the old presentation attributes beside an inline
    # style. Read the effective paint before checking any cached face statement.
    paint = {'fill', 'fill-opacity', 'stroke', 'stroke-opacity', 'stroke-width',
             'stop-color', 'stop-opacity'}
    for el in root.iter():
        important = set()
        for declaration in el.get('style', '').split(';'):
            prop, _, value = declaration.partition(':')
            prop = prop.strip().lower()
            if prop in paint:
                value, priority = re.subn(r'\s*!\s*important\s*$', '', value, flags=re.I)
                if priority or prop not in important:
                    el.set(prop, value.strip())
                if priority:
                    important.add(prop)
    return root


SKIP = {'defs', 'style', 'metadata', 'title', 'desc', 'namedview'}


def context(root, meta):
    """What importing needs from the metadata and the SVG's definitions."""
    colors, fonts = dict(meta.get('placeholders', {})), {}
    for _, line in meta.get('header', []):
        if not is_statement(line):
            continue
        t = parse(line)[0].tok
        if t[0] == 'color':
            colors[t[1]] = t[2]
        elif t[0] == 'font':
            fonts[t[1]] = unquote(t[2])
    ctx = M.Ctx(colors, fonts, cap=meta.get('cap_height', M.CAP),
                switches={k: tuple(v) for k, v in meta.get('switches', {}).items()})
    ctx.gradients = {g.get('id'): g for g in root.iter(M.q('linearGradient')) if g.get('id')}
    ctx.keys = dict(meta.get('keys', {}))
    ctx.display_fg = meta.get('display_fg')
    ctx.digits_count = meta.get('digits_count')
    return ctx


def import_svg(svg_text, meta):
    """-> face text."""
    root = _parse_svg(svg_text)
    if root.tag != M.q('svg'):
        raise FaceError('not an SVG document')
    header = [(a, line) for a, line in meta.get('header', [])]
    ctx = context(root, meta)
    # the canvas: the viewBox, checked against the metadata's size statement
    vb = root.get('viewBox', '').split()
    if len(vb) != 4 or vb[0] != '0' or vb[1] != '0':
        raise FaceError('viewBox must be "0 0 W H" (the design canvas)')
    for _, line in header:
        t = parse(line)[0].tok if is_statement(line) else ['']
        if t[0] == 'size' and (M.num(t[1]), M.num(t[2])) != (M.num(vb[2]), M.num(vb[3])):
            raise FaceError('the viewBox (%s x %s) and the metadata size (%s x %s) disagree' % (vb[2], vb[3], t[1], t[2]))
    body = []                      # lists of token lists / comment strings
    placed = [(a, parse(line)[0].tok) for a, line in header if is_statement(line)]
    placed = [(a, t[1]) for a, t in placed if t[0] == 'color']      # (statements before it, name)
    late = {name for a, name in placed if a}
    ctx.named = {n: h for n, h in ctx.colors.items() if n not in late}
    count = 0                      # statements read so far

    def walk(parent):
        nonlocal count
        for el in parent:
            if not isinstance(el.tag, str):                      # a comment
                if (el.text or '').startswith('np-line:'):
                    body.append(M.comment_unescape(el.text[8:]))
                continue
            tag = el.tag.split('}')[-1]
            if tag in SKIP or 'np-background' in (el.get('class') or ''):
                continue
            if el.get('transform'):
                raise FaceError('element %r has a transform; flatten transforms in the editor first '
                                '(Inkscape: Preferences > Behavior > Transforms > Store: optimized)' % (el.get('id') or tag))
            if tag == 'g' and not (set((el.get('class') or '').split()) & {'np-seg', 'np-ann', 'np-switch', 'np-tag', 'np-mark'}) \
                    and el.get('data-np') is None:
                walk(el)
                continue
            if (el.get('display') == 'none' and not el.get('data-np-when') and not el.get('data-np-when-key')
                    and 'np-seg' not in (el.get('class') or '')):
                continue
            for name in [name for a, name in placed if a and a <= count]:
                ctx.named[name] = ctx.colors[name]
            stmts = M.from_svg(el, ctx)
            if stmts is None:
                raise FaceError('unsupported element <%s>%s' % (tag, ' id=' + el.get('id') if el.get('id') else ''))
            body.extend(stmts)
            count += sum(not isinstance(s, str) and s[0] not in CONTINUATIONS for s in stmts)
    walk(root)
    out = list(meta.get('leading_comments', []))
    pending = sorted(header, key=lambda e: e[0])
    # statements: header entries land after `after` body elements (a statement and its
    # continuations: an SVG editor may split a path into other lines).
    count = 0
    h = 0
    first_run_end = max([i + 1 for i, (a, _) in enumerate(pending) if a == 0] or [0])
    while h < first_run_end:
        out.append(pending[h][1]); h += 1
    for b in body:
        while (h < len(pending) and pending[h][0] <= count
               and (isinstance(b, str) or b[0] not in CONTINUATIONS)):
            out.append(pending[h][1]); h += 1
        if isinstance(b, str):
            out.append(b)
        else:
            out.append(getattr(b, 'raw', None) or ' '.join(b))
            if b[0] not in CONTINUATIONS:
                count += 1
    while h < len(pending):
        out.append(pending[h][1]); h += 1
    return '\n'.join(out) + '\n'


def write_meta(meta):
    return json.dumps(meta, indent=1, ensure_ascii=False) + '\n'
