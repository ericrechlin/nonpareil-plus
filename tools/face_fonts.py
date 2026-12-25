#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-2.0-or-later
"""The text fonts of every face: TeX Gyre Heros.

Key text is "more Helvetica-like", from TeX Gyre Heros. The
sources are TeX Gyre Heros 2.004 Regular and Bold from CTAN
(third_party/tex-gyre-heros, checked against its SHA256SUMS). Symbols stay
Eric Rechlin's keycap glyphs (tools/keycap_glyphs.py).

Heros is a CFF font; the faces' subsets are TrueType (glyf), so the keycap
symbols can be added as quadratic outlines and every frontend's stb_truetype
reads one kind of font. truetype() converts the cubic outlines to quadratics
(fontTools cu2qu, at most 1 unit of 1000 off) and adds the five characters the
faces print that Heros lacks:

  U+02E3 ˣ, U+02B8 ʸ, U+207B ⁻   Heros's own x, y and minus sign at 0.56,
                                  their tops at 0.867 of the cap height (the
                                  proportions of DejaVu's modifier letters)
  U+21E7 ⇧, U+21C4 ⇄              DejaVu Sans Condensed (same weight), scaled
                                  from its cap height to Heros's
  U+2009 thin space               no ink, half a space wide (the HP-55's
                                  "CL .R", 0.16)

tools/subset_face_fonts.py subsets that font for a face and renames it
"Nonpareil Heros": the GUST Font License asks (without requiring it) that a
modified font and its files be renamed.
"""
import hashlib
import io
from pathlib import Path
import re

ROOT = Path(__file__).resolve().parents[1]
HEROS = ROOT / 'third_party/tex-gyre-heros'
SOURCES = {False: 'texgyreheros-regular.otf', True: 'texgyreheros-bold.otf'}
def _dejavu_path(name):
    """Linux package path the hashes were taken from, then other host font folders."""
    candidates = [
        Path('/usr/share/fonts/truetype/dejavu') / name,
        Path('/usr/share/fonts/TTF') / name,
        Path('/opt/homebrew/share/fonts') / name,
        Path('/usr/local/share/fonts') / name,
        Path('/Library/Fonts') / name,
        Path.home() / 'Library/Fonts' / name,
    ]
    for path in candidates:
        if path.is_file():
            return str(path)
    return str(candidates[0])


DEJAVU = {False: (_dejavu_path('DejaVuSansCondensed.ttf'),
                  '8b4d7f13947aa922594024f078cc9e89e8aa1ae6172150cbfe83f234be4f8985'),
          True: (_dejavu_path('DejaVuSansCondensed-Bold.ttf'),
                 '8d9984f4eaae48bb3677966491b55538738283c1de177d60df1681a1b7844ffc')}
FAMILY = 'Nonpareil Heros'
SUPERSCRIPTS = {0x02E3: 'x', 0x02B8: 'y', 0x207B: '−'}
SUPER_SCALE, SUPER_TOP = 0.56, 0.867
FROM_DEJAVU = (0x21E7, 0x21C4, 0x25B8)   # ⇧ ⇄ and the HP-01's small triangle ▸
THIN_SPACE = 0x2009
# The Voyager emblem's model number is set in a wide, extended face (HP's
# press photographs): the digits, C and E of Heros at
# 1.45 times their width, at private-use code points (the E added for the
# 31E, 32E, 33E, 37E and 38E; the V and X for the 41CV and 41CX).
EXTENDED = 1.45
WIDE = {c: chr(0xE130 + i) for i, c in enumerate('0123456789CEVX')}
# The HP-41CV and 41CX brand strip (HP 41CV.jpg, HP 41CX.jpg)
# is set in bold capitals much wider still: measured ink widths 2.5 (L) to 3.5
# (H) times Heros Bold's at the same capital height. Its letters and digits
# are Heros Bold at BRAND_EXTENDED times their width, at private-use code
# points after WIDE's.
BRAND_EXTENDED = 3.0
BRAND_WIDE = {c: chr(0xE140 + i) for i, c in enumerate('HEWLTPACKRDVX14')}
# HP-21 memory operators: × and ÷ with the same ink height as +.
# Their horizontal metrics and glyph centres stay those of the source.
MEMORY_OPERATORS = {'×': '\uE150', '÷': '\uE151'}
MEMORY_OPERATOR_NAMES = str.maketrans({glyph: name for name, glyph in MEMORY_OPERATORS.items()})
# Arithmetic signs beside capitals or digits in an overlay legend (12×, HMS+, Σ−, PG-):
# Heros's +, −, × and ÷ (and a hyphen standing for minus) raised so their middle is the
# capitals' middle. Heros centers them on the lowercase letters. Width and size stay the source's.
CENTERED_OPERATORS = {'×': '\uE152', '÷': '\uE153', '+': '\uE154', '−': '\uE155', '-': '\uE156'}
ADDED = (tuple(SUPERSCRIPTS) + FROM_DEJAVU + tuple(ord(c) for c in WIDE.values()) +
         tuple(ord(c) for c in BRAND_WIDE.values()) + tuple(ord(c) for c in MEMORY_OPERATORS.values()) +
         tuple(ord(c) for c in CENTERED_OPERATORS.values()))


def wide(text):
    """A model number (15C) in the extended emblem glyphs."""
    return ''.join(WIDE[c] for c in text)


def unwide(text):
    back = {v: k for k, v in WIDE.items()}
    back.update({v: k for k, v in BRAND_WIDE.items()})
    return ''.join(back.get(c, c) for c in text)


def brand_wide(text):
    """Brand lettering (HEWLETT, 41CV) in the BRAND_EXTENDED glyphs; other
    characters (the middle dot) as they are."""
    return ''.join(BRAND_WIDE.get(c, c) for c in text)


# A medium weight (the Voyagers' shift legends, "bolder
# than the blue shift is now but thinner than the orange"). Heros has only
# Regular and Bold, so Medium is Regular emboldened halfway: its stems grow by
# half the difference between Bold's and Regular's (the I: 150 and 93 units),
# as FreeType's synthetic emboldening does, keeping the baseline and cap
# height. With bold symbols, the keycap glyphs (drawn at a regular weight)
# are emboldened by the whole difference in the bold font, to match its
# letters, and by half in the medium one.
def stem(bold):
    """Stem width of the I, in font units."""
    font = truetype(bold)
    x0, _, x1, _ = _bounds(font.getGlyphSet(), font.getBestCmap()[ord('I')])
    return x1 - x0


def strength(weight):
    """Emboldening (font units) of Heros text and of keycap symbols in a
    weight: False regular, True bold, 'medium', 'book'."""
    full = stem(True) - stem(False)
    return {False: (0, 0), True: (0, full), 'medium': (full / 2, full / 2),
            'book': (full / 4, full / 4)}[weight]


FLOAT = 20       # font units: a glyph whose lowest point is higher floats above the baseline


def embolden(font, amount, names):
    """Grow the glyphs named by amount units (stems by amount), in place:
    every outline point moves outward by amount/2 along its corner's mitre
    (limited at sharp corners), as FreeType's FT_Outline_EmboldenXY does,
    then the glyph is scaled vertically back to its baseline and height, its
    left side bearing kept and its advance grown by amount.

    A glyph that floats above the baseline (its lowest point more than
    FLOAT units up: − = + × ÷ < > the arrows at mid-height, hyphens, quotes,
    accents, superscripts) is not scaled back: it keeps its centre and grows
    by amount, as a bold font draws it. Scaled back, a lone bar such as the
    − key's would get no thicker at all, and every horizontal stroke of a
    short glyph would gain less than the letters' (face rule 6, 0.16 #5)."""
    import math
    glyf, hmtx = font['glyf'], font['hmtx']
    h = amount / 2
    for name in names:
        g = glyf.glyphs[name] if name in glyf.glyphs else None
        if g is None:
            continue
        g.expand(glyf)
        if g.numberOfContours <= 0:
            continue
        pts = list(g.coordinates)
        y0 = min(y for _, y in pts); y1 = max(y for _, y in pts)
        area = 0
        start = 0
        contours = []
        for end in g.endPtsOfContours:
            c = list(range(start, end + 1))
            contours.append(c)
            area += sum(pts[c[i]][0] * pts[c[(i + 1) % len(c)]][1] - pts[c[(i + 1) % len(c)]][0] * pts[c[i]][1]
                        for i in range(len(c)))
            start = end + 1
        side = 1 if area < 0 else -1     # clockwise (TrueType): outward is the left normal
        out = list(pts)
        for c in contours:
            n = len(c)
            for i in range(n):
                p = pts[c[i]]

                def unit(q, r):
                    dx, dy = r[0] - q[0], r[1] - q[1]
                    d = math.hypot(dx, dy)
                    return (dx / d, dy / d) if d else None
                j = 1
                din = None
                while din is None and j < n:
                    din = unit(pts[c[(i - j) % n]], p); j += 1
                j = 1
                dout = None
                while dout is None and j < n:
                    dout = unit(p, pts[c[(i + j) % n]]); j += 1
                if din is None or dout is None:
                    continue
                nin = (-din[1] * side, din[0] * side)
                nout = (-dout[1] * side, dout[0] * side)
                m = (nin[0] + nout[0], nin[1] + nout[1])
                k = 1 + nin[0] * nout[0] + nin[1] * nout[1]
                if k < 0.25:              # a sharp spike: no longer than 2h out
                    k = 0.25
                out[c[i]] = (p[0] + m[0] * h / k, p[1] + m[1] * h / k)
        if y1 > y0 and y0 <= FLOAT:     # on the baseline: back to its height (a floating glyph grows)
            ys = [y for _, y in out]
            n0, n1 = min(ys), max(ys)
            scale = (y1 - y0) / (n1 - n0)
        else:
            n0, scale = y0, 1
        g.coordinates = type(g.coordinates)([(round(x + h), round(y0 + (y - n0) * scale)) for x, y in out])
        g.recalcBounds(glyf)
        adv, _ = hmtx.metrics[name]
        hmtx.metrics[name] = (round(adv + amount), g.xMin)


# A book weight (the Voyagers' annunciators, "slightly heavier weight (not bold, but
# slightly heavier weight than the standard weight)"): Regular emboldened a quarter of the way to
# Bold, half the medium weight's growth, made as the medium weight is.
def medium():
    """Heros Regular emboldened to the medium weight (a fresh copy)."""
    return emboldened('medium')


def book():
    """Heros Regular emboldened to the book weight (a fresh copy)."""
    return emboldened('book')


def weighted(bold):
    """The converted font of a weight: False regular, True bold, 'medium', 'book'."""
    return emboldened(bold) if bold in ('medium', 'book') else truetype(bold)


def emboldened(weight):
    """Heros Regular emboldened to the medium or book weight (a fresh copy)."""
    import io
    from fontTools.ttLib import TTFont
    if weight not in _FONTS:
        font = truetype(False)
        # The raised superscripts ˣ and ʸ are grown as they are made: on their own baseline.
        # embolden() grows a glyph that floats above the baseline in height as well as in
        # width (it keeps a lone bar's thickness); a superscript is a letter, so it is
        # lowered to the baseline, grown there like the Regular letter it is scaled from
        # (face rule "heros": Regular grown to medium), and raised again.
        glyf, cmap = font['glyf'], font.getBestCmap()
        gs = font.getGlyphSet()
        raise_by = round(_bounds(gs, cmap[ord('H')])[3] * SUPER_TOP - SUPER_SCALE * _bounds(gs, cmap[ord('x')])[3])
        letters = [cmap[cp] for cp, base in SUPERSCRIPTS.items() if base != '\u2212']
        for name in letters:
            g = glyf[name]
            g.expand(glyf)
            g.coordinates = type(g.coordinates)([(x, y - raise_by) for x, y in g.coordinates])
            g.recalcBounds(glyf)
        embolden(font, strength(weight)[0], font.getGlyphOrder())
        for name in letters:
            g = glyf[name]
            g.coordinates = type(g.coordinates)([(x, y + raise_by) for x, y in g.coordinates])
            g.recalcBounds(glyf)
        buf = io.BytesIO()
        font.recalcTimestamp = False
        font.save(buf)
        _FONTS[weight] = buf.getvalue()
    return TTFont(io.BytesIO(_FONTS[weight]))


def font_files(model):
    """The regular and bold subset file names of a face."""
    return f'NonpareilHeros-{model}.ttf', f'NonpareilHeros-Bold-{model}.ttf'


def font_lines(model, medium=False, book=False):
    """The face's font statements; with medium, also the medium weight
    (native/face.c: "font medium"); with book, the book weight."""
    regular, bold = font_files(model)
    lines = [f'font regular "{regular}"', f'font bold "{bold}"']
    if medium:
        lines.append(f'font medium "{medium_file(model)}"')
    if book:
        lines.append(f'font book "{book_file(model)}"')
    return lines


def medium_file(model):
    return f'NonpareilHeros-Medium-{model}.ttf'


def book_file(model):
    return f'NonpareilHeros-Book-{model}.ttf'


def _digests():
    out = {}
    for line in (HEROS / 'SHA256SUMS').read_text().splitlines():
        if line.strip():
            digest, name = line.split()
            out[name.lstrip('*')] = digest
    return out


def _checked(path, digest):
    data = Path(path).read_bytes()
    if hashlib.sha256(data).hexdigest() != digest:
        raise SystemExit(f'{path}: not the file recorded (SHA-256 {digest})')
    return path


def _bounds(gs, name):
    from fontTools.pens.boundsPen import BoundsPen
    b = BoundsPen(gs)
    gs[name].draw(b)
    return b.bounds


def _convert(font):
    """CFF outlines to TrueType glyf, in place."""
    from fontTools.pens.cu2quPen import Cu2QuPen
    from fontTools.pens.ttGlyphPen import TTGlyphPen
    from fontTools.ttLib import newTable
    gs = font.getGlyphSet()
    glyphs = {}
    for name in font.getGlyphOrder():
        pen = TTGlyphPen(gs)
        gs[name].draw(Cu2QuPen(pen, 1.0, reverse_direction=True))
        glyphs[name] = pen.glyph()
    font['loca'] = newTable('loca')
    glyf = font['glyf'] = newTable('glyf')
    glyf.glyphOrder = font.getGlyphOrder()
    glyf.glyphs = glyphs
    del font['CFF ']
    if 'VORG' in font:
        del font['VORG']
    font['head'].glyphDataFormat = 0
    maxp = font['maxp']
    maxp.tableVersion = 0x00010000
    for field in ('maxZones', 'maxTwilightPoints', 'maxStorage', 'maxFunctionDefs',
                  'maxInstructionDefs', 'maxStackElements', 'maxSizeOfInstructions'):
        setattr(maxp, field, 0)
    maxp.maxZones = 1
    maxp.maxComponentElements = max((len(g.components) for g in glyphs.values()
                                     if hasattr(g, 'components')), default=0)
    maxp.maxComponentDepth = 1 if maxp.maxComponentElements else 0
    font['post'].formatType = 3.0
    font.sfntVersion = '\0\1\0\0'


def _add(font, cp, draw, width):
    """Add a glyph drawn by draw(pen) at cp."""
    from fontTools.pens.ttGlyphPen import TTGlyphPen
    name = 'uni%04X' % cp
    pen = TTGlyphPen(None)
    draw(pen)
    glyf = font['glyf']
    glyf.glyphs[name] = pen.glyph()
    glyf.glyphs[name].recalcBounds(glyf)
    font['hmtx'].metrics[name] = (round(width), getattr(glyf.glyphs[name], 'xMin', 0))   # (none: a space)
    order = font.getGlyphOrder()
    order.append(name)
    font.setGlyphOrder(order)
    glyf.glyphOrder = order
    for table in font['cmap'].tables:
        if table.isUnicode():
            table.cmap[cp] = name


_FONTS = {}


def heros_truetype(bold):
    """The checked Heros source with its outlines converted to TrueType."""
    from fontTools.ttLib import TTFont
    name = SOURCES[bold]
    font = TTFont(_checked(HEROS / name, _digests()[name]))
    _convert(font)
    return font


def truetype(bold):
    """TeX Gyre Heros as TrueType with the added characters; a fresh copy
    for each call (callers subset it)."""
    import io
    from fontTools.ttLib import TTFont
    if bold not in _FONTS:
        from fontTools.pens.transformPen import TransformPen
        font = heros_truetype(bold)
        gs, cmap, hmtx = font.getGlyphSet(), font.getBestCmap(), font['hmtx']
        cap = _bounds(gs, cmap[ord('H')])[3]
        for cp, base in SUPERSCRIPTS.items():
            g = cmap[ord(base)]
            x0, y0, x1, y1 = _bounds(gs, g)
            # Scaled about the glyph's own box: left side bearing kept in
            # proportion, top at SUPER_TOP of the cap height; for the minus,
            # its centre where a superscript x's centre is.
            s = SUPER_SCALE
            if base == '−':
                xb = _bounds(gs, cmap[ord('x')])
                dy = cap * SUPER_TOP - s * xb[3] / 2 - s * (y0 + y1) / 2
            else:
                xh = _bounds(gs, cmap[ord('x')])[3]
                dy = cap * SUPER_TOP - s * xh
            adv = hmtx[g][0]
            dx = (adv * 0.75 - adv * s) / 2      # DejaVu's ˣ is 0.75 of x wide
            _add(font, cp, lambda pen, g=g, dx=dx, dy=dy, s=s: gs[g].draw(TransformPen(pen, (s, 0, 0, s, dx, dy))),
                 adv * 0.75)
        for table, factor in ((WIDE, EXTENDED), (BRAND_WIDE, BRAND_EXTENDED)):
            for c, w in table.items():
                g = cmap[ord(c)]
                _add(font, ord(w), lambda pen, g=g, k=factor: gs[g].draw(TransformPen(pen, (k, 0, 0, 1, 0, 0))),
                     hmtx[g][0] * factor)
        for cp in FROM_DEJAVU:
            path, digest = DEJAVU[bold]
            src = TTFont(_checked(path, digest))
            sgs, scmap = src.getGlyphSet(), src.getBestCmap()
            s = cap / _bounds(sgs, scmap[ord('H')])[3]
            # The HP-10's hollow up-arrow ("too
            # skinny. It should be fatter/wider to better match the glyph on
            # the press photo"): the ⇧ alone drawn 1.5 x as wide.
            k = (1.5, 1.0) if cp == 0x21E7 else (1.0, 1.0)
            from fontTools.pens.recordingPen import DecomposingRecordingPen
            rec = DecomposingRecordingPen(sgs)      # DejaVu's arrows are composites
            sgs[scmap[cp]].draw(rec)
            _add(font, cp, lambda pen, rec=rec, s=s, k=k: rec.replay(TransformPen(pen, (s * k[0], 0, 0, s, 0, 0))),
                 src['hmtx'][scmap[cp]][0] * s * k[0])
        # A thin space, half a space wide (the HP-55's "CL .R").
        _add(font, THIN_SPACE, lambda pen: None, hmtx[cmap[0x20]][0] / 2)
        _, plus_bottom, _, plus_top = _bounds(gs, cmap[ord('+')])
        for operator, glyph in MEMORY_OPERATORS.items():
            g = cmap[ord(operator)]
            _, bottom, _, top = _bounds(gs, g)
            scale = (plus_top - plus_bottom) / (top - bottom)
            dy = (bottom + top) * (1 - scale) / 2
            _add(font, ord(glyph), lambda pen, g=g, scale=scale, dy=dy:
                 gs[g].draw(TransformPen(pen, (1, 0, 0, scale, 0, dy))), hmtx[g][0])
        for operator, glyph in CENTERED_OPERATORS.items():
            g = cmap[ord(operator)]
            _, bottom, _, top = _bounds(gs, g)
            dy = cap / 2 - (bottom + top) / 2
            _add(font, ord(glyph), lambda pen, g=g, dy=dy: gs[g].draw(TransformPen(pen, (1, 0, 0, 1, 0, dy))),
                 hmtx[g][0])
        buf = io.BytesIO()
        font.recalcTimestamp = False      # keep Heros's date: reproducible subsets
        font.save(buf)
        _FONTS[bold] = buf.getvalue()
    return TTFont(io.BytesIO(_FONTS[bold]))


_METRICS = {}
_INK = {}


def face_text_font(path, face_text):
    """The font of a face cut down to the characters of the face's own text (the HP-75 keyboard overlays'
    letters are left out), as a file-like object. For what has no overlays: the Photo faces and Lite."""
    from fontTools import subset
    from fontTools.ttLib import TTFont
    chars = {'H', ' ', '>', '<'}
    for line in face_text.splitlines():
        # "when" lines carry the legends of the keys, shown up or pressed.
        if re.match(r'(?:when key \d+ \d+ )?(?:text|annunciator) ', line):
            chars |= set(re.findall(r'"([^"]*)"', line)[-1])
    font = TTFont(str(path), recalcTimestamp=False)      # the same bytes from every build
    cmap = font.getBestCmap()
    options = subset.Options()
    options.layout_features = []
    options.hinting = False
    options.name_IDs = ['*']
    options.notdef_outline = True
    options.glyph_names = False
    subsetter = subset.Subsetter(options)
    subsetter.populate(unicodes=sorted(ord(c) for c in chars if ord(c) in cmap))
    subsetter.subset(font)
    data = io.BytesIO()
    font.save(data)
    data.seek(0)
    return data


def ink(c, bold, bold_symbols=False):
    """Ink box (x0, y0, x1, y1) of one character in em, y up from the
    baseline, as the face's font of that weight draws it (keycap glyphs
    added and emboldened as tools/subset_face_fonts.py does)."""
    key = (c, bold, bold_symbols or bold in ('medium', 'book'))
    if key not in _INK:
        import keycap_glyphs
        font = weighted(bold)
        cp = ord(c)
        if 0xE000 <= cp <= 0xF8FF and cp not in ADDED:
            keycap_glyphs.add_glyphs(font, [cp], cap_units(bold))
            extra = strength(bold)[1] if key[2] else 0
            if extra and cp not in keycap_glyphs.LOGOS:
                embolden(font, extra, ['uni%04X' % cp])
        em = font['head'].unitsPerEm
        x0, y0, x1, y1 = _bounds(font.getGlyphSet(), font.getBestCmap()[cp])
        _INK[key] = (x0 / em, y0 / em, x1 / em, y1 / em)
    return _INK[key]


def cap_units(bold=False):
    """Cap height (H) of the converted font, in its units."""
    return metrics(bold)[2]


def metrics(bold):
    if bold not in _METRICS:
        font = weighted(bold)
        cmap, hmtx = font.getBestCmap(), font['hmtx']
        cap = _bounds(font.getGlyphSet(), cmap[ord('H')])[3]
        _METRICS[bold] = ({cp: hmtx[g][0] for cp, g in cmap.items()}, font['head'].unitsPerEm, cap)
    return _METRICS[bold]


def advance(text, size, bold, bold_symbols=False):
    """Width in design pixels of face text at size (em) in a weight (False
    regular, True bold, 'medium', 'book'), keycap glyphs (private use) as
    tools/keycap_glyphs.py adds them, emboldened with bold_symbols (always
    in medium and book) as tools/subset_face_fonts.py does."""
    import keycap_glyphs
    widths, em, cap = metrics(bold)
    extra = strength(bold)[1] if bold_symbols or bold in ('medium', 'book') else 0
    units = 0
    for c in text:
        cp = ord(c)
        own = cp in widths and (not 0xE000 <= cp <= 0xF8FF or cp in ADDED)
        if own:
            units += widths[cp]
        else:
            units += keycap_glyphs.advance_units(cp, cap) + (extra if cp not in keycap_glyphs.LOGOS else 0)
    return units * size / em
