#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-2.0-or-later
"""Face design rules on fonts, glyphs and the HP-01 display
(doc/native/face-design-rules.md, "Rules with NO TEST" #4, #5, #19).

    test_face_rules_fonts.py heros | keycap-symbols | hp01-display | hp01-jost

Each check measures the committed face fonts or face files against the
independent sources (the font files in third_party/, the own words in the
rules), not against a generator's output, so a regenerated face that breaks a
rule fails. Each also plants violations in memory and must catch every one
(printed as "mutation ... caught"); a mutation that slips through fails it.

heros (#4, 11/15 #3, plain key text in TeX Gyre Heros):
  every glyph of every face font (nui/**/NonpareilHeros*.ttf) that is text is
  TeX Gyre Heros's own outline (third_party/tex-gyre-heros, checked by
  SHA-256), within 12 units of 1000: Regular in the regular font, Bold in the
  bold one, Regular grown by the medium strength (face_fonts.embolden, a pure
  geometric transform) in the medium one, and by the book strength in the book one.
  Heros's extended emblem and brand
  capitals, its superscripts, and the three arrows taken from DejaVu are
  checked against their sources transformed as tools/face_fonts.py documents.
  Any other glyph must be one of the keycap symbols (tools/keycap_glyphs.py's
  code points), checked by the next rule.
  Mutations: a Heros letter replaced by DejaVu's; an unknown code point added.

keycap-symbols (#5, 0.15 #3 and #2: the symbols, never plain characters):
  no key legend of any adaptive face (pacs/adaptive/faces/**/*.face; text on, above
  or below a key, not a brand, logo, badge or switch label) holds a plain
  character that tools/keycap_glyphs.py draws from the keycap fonts: the
  exchange ≷, Σ, the slash, the arrows → ↑ ↓ ←, the variables x and y, ≤, √,
  ∫, a lone < or > (the 16C's STO and RCL) or a lone I. Comparison signs
  (x<0, x>y) and the HP-01's ⇄ are not keycap symbols and stay text.
  Mutations: every keycap symbol on every adaptive face, one at a time, put
  back as its plain character.

hp01-jost (2026-12-08: the HP-01's a shift legend is a single-story a, from Jost):
  pacs/adaptive/NonpareilJost-01.ttf equals tools/subset_jost.py's build
  from third_party/jost (checked by SHA-256) byte for byte; it maps H, space
  and a only; its a is Jost's single-story a.alt at the recorded weight
  (within 3 units of 1000: the instance's fractional points rounded, sampled
  every 4 units), not Jost's two-story a (135 units off) or Heros's a; it keeps
  Jost's copyright and OFL records. Every Adaptive HP-01 face names it as
  its regular font and sets in it the a shift legend and nothing else (the
  OFL font stays a separate file, used for the one legend).
  Mutations: Jost's two-story a in the subset; Heros's a in it; a face with
  the a set in the medium Heros font; a face with another legend set in Jost.

hp01-display (#19, 0.12 #18 and 0.14 #9: a legible, smooth HP-01 display):
  measured on pacs/adaptive/faces/01-adaptive/01.face's segment polygons, filled even-odd as
  native/face_raster.c fills them, at 16 samples per design pixel: the point
  is one round dot and the colon two (each within 1.15 of its equal-area
  radius at its farthest and 0.90 at its nearest: the face's hexagons measure
  1.09 / 0.92, a square 1.24 / 0.85-0.88), as large as a bar is thick, the
  colon's dots apart;
  the seven bars are slanted, tapered (no rectangles), each one piece, and
  apart from each other.
  Mutations: a square point; the colon as one blob; square colon dots; a
  rectangular bar; a bar grown into its neighbours.
"""
import hashlib
import re
import sys
from pathlib import Path

import numpy as np

ROOT = Path(__file__).resolve().parents[1]
sys.path.insert(0, str(ROOT / 'tools'))
try:
    from fontTools.ttLib import TTFont
    from fontTools.pens.recordingPen import DecomposingRecordingPen
    from fontTools.pens.transformPen import TransformPen
    from fontTools.pens.ttGlyphPen import TTGlyphPen
    from fontTools.pens.cu2quPen import Cu2QuPen
    import face_fonts
    import keycap_glyphs
except Exception as e:  # fontTools missing
    print('SKIP:', e)
    sys.exit(77)

failures = []


# Every face font: the Default faces' (their sources and their own art) and the stock faces' own.
FONTS = sorted(path for folder in ('nui', 'pacs/adaptive') for path in ROOT.glob(f'{folder}/**/NonpareilHeros*.ttf')
               if not path.is_symlink())
# Every face template of the Default faces.
TEMPLATES = sorted(ROOT.glob('pacs/adaptive/faces/**/*.face'))


def fail(msg):
    failures.append(msg)


# ---- outlines ------------------------------------------------------------------

def outline(font, name, step=4.0):
    """A glyph's contours as dense point lists (font units scaled to 1000/em),
    sampled every step units along every segment."""
    gs = font.getGlyphSet()
    pen = DecomposingRecordingPen(gs)
    gs[name].draw(pen)
    k = 1000 / font['head'].unitsPerEm
    contours, pts, cur, start = [], [], None, None

    def seg(f, length):
        n = max(2, int(length / step) + 1)
        return [f(t) for t in np.linspace(0, 1, n)[1:]]
    for op, args in pen.value:
        if op == 'moveTo':
            if pts:
                contours.append(np.array(pts))
            cur = start = np.array(args[0], float) * k
            pts = [cur]
        elif op == 'lineTo':
            p = np.array(args[0], float) * k
            pts += seg(lambda t, a=cur, b=p: a + (b - a) * t, np.hypot(*(p - cur)))
            cur = p
        elif op == 'qCurveTo':
            ps = [np.array(a, float) * k for a in args]
            ctrl, end = ps[:-1], ps[-1]
            for i, c in enumerate(ctrl):
                nxt = end if i == len(ctrl) - 1 else (c + ctrl[i + 1]) / 2
                L = np.hypot(*(c - cur)) + np.hypot(*(nxt - c))
                pts += seg(lambda t, a=cur, c=c, b=nxt: (1 - t) ** 2 * a + 2 * (1 - t) * t * c + t * t * b, L)
                cur = nxt
        elif op == 'curveTo':
            c1, c2, p = [np.array(a, float) * k for a in args]
            L = np.hypot(*(c1 - cur)) + np.hypot(*(c2 - c1)) + np.hypot(*(p - c2))
            pts += seg(lambda t, a=cur, c1=c1, c2=c2, b=p:
                       (1 - t) ** 3 * a + 3 * (1 - t) ** 2 * t * c1 + 3 * (1 - t) * t * t * c2 + t ** 3 * b, L)
            cur = p
        elif op in ('closePath', 'endPath'):
            if start is not None and cur is not None and np.hypot(*(start - cur)) > 0:
                pts += seg(lambda t, a=cur, b=start: a + (b - a) * t, np.hypot(*(start - cur)))
                cur = start
    if pts:
        contours.append(np.array(pts))
    return contours


def points(contours):
    return np.concatenate(contours) if contours else np.zeros((0, 2))


def nearest_distances(p, q):
    dx = p[:, None, 0] - q[None, :, 0]
    dy = p[:, None, 1] - q[None, :, 1]
    return np.sqrt((dx ** 2 + dy ** 2).min(axis=1))


def hausdorff(a, b):
    """Symmetric Hausdorff distance between two point sets (chunked)."""
    if len(a) == 0 or len(b) == 0:
        return 0.0 if len(a) == len(b) else float('inf')
    if np.array_equal(a, b):
        return 0.0

    def one(p, q):
        worst = 0.0
        for i in range(0, len(p), 512):
            d = nearest_distances(p[i:i + 512], q)
            worst = max(worst, float(d.max()))
        return worst
    return max(one(a, b), one(b, a))


def within(a, b, limit):
    """Whether the Hausdorff distance is under limit. A few points of a
    first: the distance from any point of a to b is a lower bound, so most
    far shapes are rejected cheaply."""
    if len(a) == 0 or len(b) == 0:
        return len(a) == len(b)
    if np.array_equal(a, b):
        return 0.0 < limit
    for p, q in ((a, b), (b, a)):
        few = p[np.linspace(0, len(p) - 1, min(32, len(p))).astype(int)]
        if nearest_distances(few, q).max() >= limit:
            return False
    return hausdorff(a, b) < limit


_OUTLINES = {}


def cached_outline(font, name, step):
    """outline(), cached by the glyph's own bytes (fonts share glyphs)."""
    glyf = font['glyf']
    raw = glyf[name].compile(glyf) if glyf[name].numberOfContours else b''
    k = (hashlib.sha1(raw).hexdigest(), font['head'].unitsPerEm, step, glyf[name].numberOfContours < 0)
    if glyf[name].numberOfContours < 0:      # composite: its parts' bytes are elsewhere
        return outline(font, name, step)
    if k not in _OUTLINES:
        _OUTLINES[k] = outline(font, name, step)
    return _OUTLINES[k]


def key(contours):
    return hashlib.sha1(b''.join(c.round(2).tobytes() for c in contours)).hexdigest()


def checked(path, sums):
    """A source font, its SHA-256 as its directory records it."""
    want = {l.split()[1].lstrip('*'): l.split()[0] for l in Path(sums).read_text().splitlines() if l.strip()}
    data = Path(path).read_bytes()
    if hashlib.sha256(data).hexdigest() != want[Path(path).name]:
        raise SystemExit(f'{path}: not the recorded file')
    return TTFont(path)


HEROS = ROOT / 'third_party/tex-gyre-heros'


def weight_of(path):
    name = Path(path).name
    return True if '-Bold-' in name else 'medium' if '-Medium-' in name else 'book' if '-Book-' in name else False


def mutate(font, cp, contours_from, transform=(1, 0, 0, 1, 0, 0)):
    """A copy of font with code point cp drawn as another font's glyph."""
    import copy
    import io
    buf = io.BytesIO()
    font.save(buf)
    out = TTFont(io.BytesIO(buf.getvalue()))
    src_font, src_name = contours_from
    pen = TTGlyphPen(None)
    src_font.getGlyphSet()[src_name].draw(Cu2QuPen(TransformPen(pen, transform), 1.0, reverse_direction=src_font.sfntVersion == 'OTTO'))
    name = out.getBestCmap().get(cp) or f'uni{cp:04X}'
    g = pen.glyph()
    g.recalcBounds(out['glyf'])
    out['glyf'].glyphs[name] = g
    out['hmtx'].metrics[name] = (out['hmtx'].metrics.get(name, (600, 0))[0], g.xMin if g.numberOfContours else 0)
    if name not in out.getGlyphOrder():
        out.setGlyphOrder(out.getGlyphOrder() + [name])
        for t in out['cmap'].tables:
            if t.isUnicode():
                t.cmap[cp] = name
    return out


# ---- #4: plain key text in TeX Gyre Heros -------------------------------------

class HerosReference:
    """Heros's outlines for every text code point a face font may hold, built
    here from the source files: Regular, Bold, and Regular grown to medium and to book;
    with the derived glyphs tools/face_fonts.py documents (WIDE, BRAND_WIDE:
    x-stretched; SUPERSCRIPTS: scaled; FROM_DEJAVU: DejaVu at Heros's cap
    height with the HP-10 hollow arrow widened; MEMORY_OPERATORS: the
    HP-21's operators matched to + ink height; CENTERED_OPERATORS: +, −, ×, ÷
    and the hyphen raised to the middle of the capitals; THIN_SPACE: no ink)."""

    def __init__(self):
        self.fonts = {}
        for bold in (False, True):
            f = checked(HEROS / face_fonts.SOURCES[bold], HEROS / 'SHA256SUMS')
            face_fonts._convert(f)            # CFF -> glyf, a converter only
            self._derive(f, bold)
            self.fonts[bold] = f
        import io
        buf = io.BytesIO()
        self.fonts[False].save(buf)
        for weight in ('medium', 'book'):
            grown = TTFont(io.BytesIO(buf.getvalue()))
            face_fonts.embolden(grown, face_fonts.strength(weight)[0], grown.getGlyphOrder())
            self.fonts[weight] = grown
        self.cache = {}

    def _add(self, font, cp, draw):
        name = f'ref{cp:04X}'
        pen = TTGlyphPen(None)
        draw(pen)
        g = pen.glyph()
        g.recalcBounds(font['glyf'])
        font['glyf'].glyphs[name] = g
        # the glyph's own left bearing: a glyph set draws a glyf glyph moved to
        # its hmtx bearing
        font['hmtx'].metrics[name] = (600, g.xMin if g.numberOfContours else 0)
        font.setGlyphOrder(font.getGlyphOrder() + [name])
        self.derived = getattr(self, 'derived', {})
        self.derived.setdefault(id(font), {})[cp] = name

    def _derive(self, font, bold):
        gs, cmap = font.getGlyphSet(), font.getBestCmap()
        for table, k in ((face_fonts.WIDE, face_fonts.EXTENDED), (face_fonts.BRAND_WIDE, face_fonts.BRAND_EXTENDED)):
            for c, w in table.items():
                self._add(font, ord(w), lambda pen, g=cmap[ord(c)], k=k: gs[g].draw(TransformPen(pen, (k, 0, 0, 1, 0, 0))))
        for cp, base in face_fonts.SUPERSCRIPTS.items():
            s = face_fonts.SUPER_SCALE
            self._add(font, cp, lambda pen, g=cmap[ord(base)], s=s: gs[g].draw(TransformPen(pen, (s, 0, 0, s, 0, 0))))
        path, digest = face_fonts.DEJAVU[bold]
        if hashlib.sha256(Path(path).read_bytes()).hexdigest() != digest:
            raise SystemExit(f'{path}: not the recorded DejaVu')
        dj = TTFont(path)
        dgs, dcm = dj.getGlyphSet(), dj.getBestCmap()
        from fontTools.pens.boundsPen import BoundsPen
        cap = self._height(gs, cmap[ord('H')])
        s = cap / self._height(dgs, dcm[ord('H')])
        for cp in face_fonts.FROM_DEJAVU:
            rec = DecomposingRecordingPen(dgs)
            dgs[dcm[cp]].draw(rec)
            # The HP-10's hollow shift arrow is widened by 50%.
            scale_x = s * 1.5 if cp == 0x21E7 else s
            self._add(font, cp, lambda pen, rec=rec, scale_x=scale_x, s=s:
                      rec.replay(TransformPen(pen, (scale_x, 0, 0, s, 0, 0))))
        plus = BoundsPen(gs)
        gs[cmap[ord('+')]].draw(plus)
        for operator, codepoint in face_fonts.MEMORY_OPERATORS.items():
            glyph = gs[cmap[ord(operator)]]
            box = BoundsPen(gs)
            glyph.draw(box)
            _, low, _, high = box.bounds
            scale = (plus.bounds[3] - plus.bounds[1]) / (high - low)
            centre = (high + low) / 2
            self._add(font, ord(codepoint), lambda pen, g=glyph, k=scale, cy=centre:
                      g.draw(TransformPen(pen, (1, 0, 0, k, 0, cy - k * cy))))
        for operator, codepoint in face_fonts.CENTERED_OPERATORS.items():
            glyph = gs[cmap[ord(operator)]]
            box = BoundsPen(gs)
            glyph.draw(box)
            _, low, _, high = box.bounds
            self._add(font, ord(codepoint), lambda pen, g=glyph, dy=cap / 2 - (high + low) / 2:
                      g.draw(TransformPen(pen, (1, 0, 0, 1, 0, dy))))
        self._add(font, face_fonts.THIN_SPACE, lambda pen: None)      # no ink (the HP-55's "CL .R")

    @staticmethod
    def _height(gs, name):
        from fontTools.pens.boundsPen import BoundsPen
        b = BoundsPen(gs)
        gs[name].draw(b)
        return b.bounds[3]

    def name(self, weight, cp):
        f = self.fonts[weight]
        base = self.fonts[False if weight in ('medium', 'book') else weight]
        d = self.derived.get(id(base), {})
        if cp in d:
            if weight in ('medium', 'book'):   # saved and reloaded: the same glyph index, maybe another name
                return f.getGlyphOrder()[base.getGlyphOrder().index(d[cp])]
            return d[cp]
        return f.getBestCmap().get(cp)

    def contours(self, weight, cp):
        k = (weight, cp)
        if k not in self.cache:
            n = self.name(weight, cp)
            self.cache[k] = None if n is None else outline(self.fonts[weight], n)
        return self.cache[k]


ALIGNED = set(face_fonts.SUPERSCRIPTS)   # placed by the generator: compare their shapes
OTHER_SOURCES = set(keycap_glyphs.KEYCAP) | set(keycap_glyphs.COMPOSED) | set(keycap_glyphs.DRAWN)
TOL = 12.0


def heros_check(fonts, ref, quiet=False):
    """(label, TTFont) pairs -> problems."""
    problems, seen, checked_n = [], {}, 0
    for label, font, weight in fonts:
        cmap = font.getBestCmap()
        for cp, name in sorted(cmap.items()):
            if cp in OTHER_SOURCES:
                continue
            want = ref.contours(weight, cp)
            if want is None:
                problems.append(f'{label} U+{cp:04X}: not in TeX Gyre Heros and not a keycap symbol')
                continue
            got = cached_outline(font, name, 4.0)
            k = (weight, cp, key(got))
            if k not in seen:
                a, b = points(got), points(want)
                if cp in ALIGNED and len(a) and len(b):
                    a, b = a - a.min(0), b - b.min(0)
                seen[k] = hausdorff(a, b)
            checked_n += 1
            if seen[k] > TOL:
                problems.append(f'{label} U+{cp:04X} {chr(cp)!r}: {seen[k]:.1f} units from Heros '
                                f'{ {False: "Regular", True: "Bold", "medium": "Regular grown to medium", "book": "Regular grown to book"}[weight] }')
    if not quiet:
        worst = max(seen.values()) if seen else 0
        print(f'  {checked_n} text glyphs in {len(fonts)} fonts ({len(seen)} distinct) are Heros within {TOL:g} units '
              f'(the farthest {worst:.1f})')
    return problems


def run_heros():
    ref = HerosReference()
    fonts = [(str(p.relative_to(ROOT)), TTFont(p), weight_of(p)) for p in FONTS]
    probs = heros_check(fonts, ref)
    for p in probs:
        fail(p)
    if not probs:
        print(f'PASS heros: every text glyph of the {len(fonts)} face fonts is TeX Gyre Heros')
    path, _ = face_fonts.DEJAVU[False]
    dj = TTFont(path)
    base = ROOT / 'pacs/adaptive/faces/15c-adaptive/NonpareilHeros-15c.ttf'
    f = TTFont(base)
    ds = HerosReference._height(f.getGlyphSet(), f.getBestCmap()[ord('H')]) / \
        HerosReference._height(dj.getGlyphSet(), dj.getBestCmap()[ord('H')])
    mutations = [
        ("DejaVu's R as the 15C's R", mutate(f, ord('R'), (dj, dj.getBestCmap()[ord('R')]), (ds, 0, 0, ds, 0, 0))),
        ('a glyph at an unknown code point (U+2603)', mutate(f, 0x2603, (dj, dj.getBestCmap()[ord('R')]), (ds, 0, 0, ds, 0, 0))),
    ]
    for what, m in mutations:
        caught = heros_check([(f'mutated {base.name}', m, False)], ref, quiet=True)
        if caught:
            print(f'  mutation "{what}": caught ({caught[0]})')
        else:
            fail(f'mutation "{what}" not caught')


# ---- #5: the keycap symbols, never plain characters ------------------------------

PLAIN_ANYWHERE = set('≷Σ/→↑↓←xy≤≥√∫')
NOT_LEGEND = {'brand', 'badge', 'strip', 'label'}


def legends(lines):
    """(index, text) of the face's key legends: text on, above or below a key
    (not brand, logo, badge or switch-label text)."""
    keys = [tuple(map(float, l.split()[2:6])) for l in lines if l.startswith('key ')]
    out = []
    for i, l in enumerate(lines):
        if not l.startswith('text '):
            continue
        t = l.split()
        if t[4] in NOT_LEGEND or t[4].startswith('logo'):
            continue
        x, y = float(t[1]), float(t[2])
        if any(kx - 0.3 * kw <= x <= kx + 1.3 * kw and ky - 1.1 * kh <= y <= ky + 1.7 * kh for kx, ky, kw, kh in keys):
            out.append((i, re.findall(r'"([^"]*)"', l)[-1]))
    return out


def plain_symbols(text):
    """Why a legend text breaks the rule, or None."""
    bad = sorted({c for c in text if c in PLAIN_ANYWHERE})
    if bad:
        return 'plain ' + ' '.join(bad)
    if text.strip() in ('<', '>'):
        return f'a plain {text.strip()} where the tailless keycap arrow belongs'
    if re.search(r'(^|[ ≷])I( |$)', text):
        return 'a plain I where the serifed variable belongs'
    return None


def comparison_operator(lines, i):
    """Recognize < and > between the two runs of a blue x-to-zero legend."""
    if not 0 < i < len(lines) - 1:
        return False
    x, operator, zero = (line.split() for line in lines[i - 1:i + 2])
    if not all(len(run) >= 10 and run[0] == 'text' for run in (x, operator, zero)):
        return False
    return (x[-1] == f'"{keycap_glyphs.GLYPH["x"]}"' and zero[-1] == '"0"'
            and operator[4].split('__')[0] == 'blue' and operator[5] == 'left'
            and operator[-4] == 'uniform' and x[4:-1] == operator[4:-1] == zero[4:-1])


def symbols_check(faces, adopt_e=()):
    problems, n = [], 0
    for label, lines in faces:
        # A family that has adopted the e of eˣ (U+E117 is in its
        # face fonts) must not print the e of eˣ as a plain letter any more.
        # Only the e of an eˣ (the next legend its superscript x): the lowercase
        # label keys a-e of the 67 and 97 print a plain e on purpose.
        has_e = label in adopt_e
        found = legends(lines)
        for k, (i, text) in enumerate(found):
            n += 1
            why = plain_symbols(text)
            if text in ('<', '>') and comparison_operator(lines, i):
                why = None
            after = found[k + 1][1] if k + 1 < len(found) else ''
            if not why and has_e and text == 'e' and after in ('x', 'ˣ', keycap_glyphs.encode('x')):
                why = "a plain e where the e of eˣ belongs"
            if why:
                problems.append(f'{label} line {i + 1} "{text}": {why}')
    return problems, n


# Keycap code points whose plain character the rule forbids (operators and the
# early HP-35's ⇄ are not among the required symbols).
REQUIRED = {chr(cp) for cp, m in keycap_glyphs.MEANING.items()
            if cp not in keycap_glyphs.LOGOS and chr(cp) not in keycap_glyphs.OPERATOR.values() and plain_symbols(m)}


def run_keycap_symbols():
    faces = [(str(p.relative_to(ROOT)), p.read_text(encoding='utf-8').splitlines())
             for p in TEMPLATES if p.parent.name != '75c-adaptive']   # its < and > are typed characters
    # Faces whose fonts carry U+E117: their family's generator has
    # adopted the e of eˣ.
    adopt_e = {str(p.relative_to(ROOT)) for p in TEMPLATES
               if any(0xE117 in TTFont(str(f)).getBestCmap() for f in p.parent.glob('NonpareilHeros*.ttf'))}
    probs, n = symbols_check(faces, adopt_e)
    for p in probs:
        fail(p)
    if not probs:
        print(f'PASS keycap-symbols: {n} legends on {len(faces)} adaptive faces hold no plain symbol '
              f'where the keycap glyph belongs')
    comparison = [
        'key 1 0 0 24 24',
        f'text 3 26 8 blue left uniform 10 26 "{keycap_glyphs.GLYPH["x"]}"',
        'text 9 26 6 blue left uniform 10 26 "<"',
        'text 13 26 6 blue left uniform 10 26 "0"',
    ]
    if symbols_check([('joined comparison', comparison)])[0]:
        fail('a comparison operator with its two operand runs was rejected')
    comparison[2] = comparison[2].replace('uniform 10', 'uniform 11')
    if not symbols_check([('detached operator', comparison)])[0]:
        fail('a detached < was accepted as part of a comparison')
    meaning = keycap_glyphs.MEANING
    planted = caught = 0
    examples = []
    for label, lines in faces:
        for i, text in legends(lines):
            for j, c in enumerate(text):
                if c not in REQUIRED:
                    continue
                plain = meaning[ord(c)]
                mutated = list(lines)
                new = text[:j] + plain + text[j + 1:]
                mutated[i] = lines[i].replace(f'"{text}"', f'"{new}"')
                planted += 1
                got, _ = symbols_check([(label, mutated)])
                if got:
                    caught += 1
                    if len(examples) < 4 and plain not in [e[1] for e in examples]:
                        examples.append((label, plain, got[0]))
                else:
                    fail(f'mutation {label} line {i + 1}: U+{ord(c):04X} as plain {plain!r} not caught')
    e_planted = e_caught = 0
    for label, lines in faces:
        for i, text in legends(lines):
            if '\uE117' not in text:
                continue
            mutated = list(lines)
            mutated[i] = lines[i].replace('"\uE117"', '"e"')
            e_planted += 1
            got, _ = symbols_check([(label, mutated)], adopt_e)
            if got:
                e_caught += 1
            else:
                fail(f'mutation {label} line {i + 1}: U+E117 as plain e not caught')
    print(f"  {e_caught}/{e_planted} mutations caught: the e of eˣ put back as a plain e, one at a time")
    for label, plain, why in examples:
        print(f'  mutation (e.g.) {plain!r}: caught ({why})')
    print(f'  {caught}/{planted} mutations caught: every keycap symbol on every adaptive face put back as its '
          f'plain character, one at a time')
    if planted < 50:
        fail(f'only {planted} keycap symbols to mutate')


# ---- #19: the HP-01's display ----------------------------------------------------

SS = 16                 # samples per design pixel


def raster(poly, w, h):
    """Even-odd fill of a polygon (design px) on a grid SS times finer."""
    xs = (np.arange(int(w * SS)) + 0.5) / SS
    ys = (np.arange(int(h * SS)) + 0.5) / SS
    X, Y = np.meshgrid(xs, ys)
    inside = np.zeros(X.shape, bool)
    px, py = poly[:, 0], poly[:, 1]
    for i in range(len(poly)):
        j = i - 1
        cond = (py[i] > Y) != (py[j] > Y)
        with np.errstate(divide='ignore', invalid='ignore'):
            xc = (px[j] - px[i]) * (Y - py[i]) / (py[j] - py[i]) + px[i]
        inside ^= cond & (X < xc)
    return inside


def components(mask, diagonal=False):
    """Return the 4- or 8-connected ink pixels of each piece in row order."""
    width = mask.shape[1]
    pixels = np.flatnonzero(mask).tolist()
    remaining = set(pixels)
    offsets = [(0, -1), (0, 1), (-1, 0), (1, 0)]
    if diagonal:
        offsets += [(-1, -1), (-1, 1), (1, -1), (1, 1)]
    pieces = []
    for start in pixels:
        if start not in remaining:
            continue
        remaining.remove(start)
        piece = [start]
        # Each newly reached pixel is appended to the same queue exactly once.
        for index in piece:
            column = index % width
            for dy, dx in offsets:
                neighbor = index + dy * width + dx
                if 0 <= column + dx < width and neighbor in remaining:
                    remaining.remove(neighbor)
                    piece.append(neighbor)
        pieces.append(np.column_stack(np.divmod(sorted(piece), width)))
    return pieces


def edge(mask):
    """The mask's pixels with an outside 4-neighbour."""
    inner = mask.copy()
    inner[1:, :] &= mask[:-1, :]
    inner[:-1, :] &= mask[1:, :]
    inner[:, 1:] &= mask[:, :-1]
    inner[:, :-1] &= mask[:, 1:]
    inner[0, :] = inner[-1, :] = inner[:, 0] = inner[:, -1] = False
    return mask & ~inner


def roundness(piece, shape):
    """Farthest and nearest edge pixel from the centroid, over the equal-area
    radius; and the diameter (design px)."""
    m = np.zeros(shape, bool)
    m[piece[:, 0], piece[:, 1]] = True
    e = np.argwhere(edge(m))
    c = piece.mean(0)
    r = np.sqrt(len(piece) / np.pi)
    d = np.sqrt(((e - c) ** 2).sum(1))
    return d.max() / r, d.min() / r, 2 * r / SS


def nearest(a, b):
    """Nearest approach (design px) of two masks, from their edges."""
    ea, eb = np.argwhere(edge(a)), np.argwhere(edge(b))
    best = np.inf
    for i in range(0, len(ea), 1024):
        best = min(best, float(np.sqrt(((ea[i:i + 1024, None, :] - eb[None, :, :]) ** 2).sum(2)).min()))
    return best / SS


def face_masks(lines):
    """The face's segment masks (SS samples per design px) and polygons."""
    digits = [l.split() for l in lines if l.startswith('digits ')]
    if len(digits) != 1:
        return None, None, 'no digits line'
    cw, ch = float(digits[0][4]), float(digits[0][5])
    segs = {l.split()[1]: np.array(list(map(float, l.split()[2:]))).reshape(-1, 2)
            for l in lines if l.startswith('segment ')}
    if set(segs) != set('abcdefgoq'):
        return None, None, f'segments {sorted(segs)}, not a-g, o and q'
    return {k: raster(p, cw, ch) for k, p in segs.items()}, segs, None


def chart_masks(png):
    """The stock skin's segment masks from its colour chart (8 samples per
    cell px; tools/make_hp01_skin.py SEG_COLORS give each segment's colour)."""
    from PIL import Image
    import make_hp01_skin
    a = np.asarray(Image.open(png).convert('RGB')).astype(int)
    return {k: (np.abs(a - np.array(c)).sum(2) < 30) for k, c in make_hp01_skin.SEG_COLORS.items()}


# The photograph of a lit HP-01 (0.16; tools/hp01_led.py), in digit
# heights, and how far a skin may be from it.
PHOTO = {'width': (0.61, 0.04), 'slant': (0.15, 0.03), 'stroke': (0.075, 0.02), 'bar': (0.08, 0.02)}


def proportions(masks, scale):
    """A skin's digit, measured on its bar masks: its height (px), and its
    width, slant, vertical stroke and bar thickness in digit heights."""
    u = np.zeros_like(masks['a'])
    for k in 'abcdefg':
        u |= masks[k]
    rows = np.nonzero(u.any(1))[0]
    top, H = rows.min(), rows.max() - rows.min() + 1

    def span(m, y):
        xs = np.nonzero(m[int(y)])[0]
        return (xs.min(), xs.max() + 1) if len(xs) else (np.nan, np.nan)
    y1 = top + 0.30 * H
    lo, hi = span(u, y1)
    fa, fb = span(masks['f'], top + 0.15 * H)[0], span(masks['f'], top + 0.40 * H)[0]
    b0, b1 = span(masks['b'], y1)
    cols = np.nonzero(masks['a'].any(0))[0]
    a_col = masks['a'][:, (cols.min() + cols.max()) // 2]
    return H / scale, {'width': (hi - lo) / H, 'slant': (fa - fb) / (0.25 * H), 'stroke': (b1 - b0) / H,
                       'bar': a_col.sum() / H}


def proportions_check(masks, scale, label, quiet=False):
    H, got = proportions(masks, scale)
    probs = [f'{label}: digit {k} {v:.3f} of its height, the photograph\'s {PHOTO[k][0]} (within {PHOTO[k][1]})'
             for k, v in got.items() if not abs(v - PHOTO[k][0]) <= PHOTO[k][1]]
    if not quiet and not probs:
        print(f'  {label}: digit {H:.1f} px high, ' + ', '.join(f'{k} {v:.3f}' for k, v in got.items()) +
              ' (the photograph: ' + ', '.join(f'{k} {v[0]}' for k, v in PHOTO.items()) + ')')
    return probs


def dots_check(masks, scale, quiet=False):
    """The colon's two dots (0.16): the point (o) and the colon's
    upper dot (q) one round dot each; a colon (o and q) two dots, a point (o)
    one, never three; the point is the colon's lower dot, within the digits'
    height (not a separate low point); dots at least as large as a bar is
    thick, and clear of every bar."""
    probs = []
    rows = lambda m: np.nonzero(m.any(1))[0]
    t = len(rows(masks['a'])) / scale
    info = {}
    for k, name in (('o', 'point (the colon\'s lower dot)'), ('q', 'colon\'s upper dot')):
        pieces = components(masks[k])
        if len(pieces) != 1:
            probs.append(f'{name}: {len(pieces)} pieces, not one dot')
            continue
        far, nearr, dia = roundness(pieces[0], masks[k].shape)
        dia = dia * SS / scale
        info[k] = (pieces[0][:, 0].mean() / scale, dia, far, nearr)
        if far > 1.15 or nearr < 0.90:
            probs.append(f'{name} not round: farthest {far:.2f}, nearest {nearr:.2f} of its radius')
        if dia < 0.9 * t:
            probs.append(f'{name} {dia:.2f} px across, under a bar\'s {t:.2f}')
        for b in 'abcdefg':
            if (masks[k] & masks[b]).any():
                probs.append(f'{name} overlaps bar {b}')
    colon = components(masks['o'] | masks['q'])
    if len(colon) != 2:
        probs.append(f'a colon lights {len(colon)} dots, not two')
    if 'o' in info and 'q' in info:
        oy, od = info['o'][:2]
        qy = info['q'][0]
        g = rows(masks['g']).mean() / scale
        if not (oy > g > qy and oy - qy > 0.8 * od):
            probs.append(f'the point is not the colon\'s lower dot (point at {oy:.2f}, upper dot {qy:.2f}, '
                         f'middle bar {g:.2f})')
        if rows(masks['o']).max() > rows(masks['d']).max() + 0.5 * scale:
            probs.append('the point hangs below the digits (a separate low point)')
    if not quiet and not probs:
        print(f'  point = the colon\'s lower dot ({info["o"][1]:.2f} px across, farthest {info["o"][2]:.2f} / '
              f'nearest {info["o"][3]:.2f} of its radius, within the digits); colon = it and the upper dot; '
              f'never three dots')
    return probs


def display_check(lines, quiet=False):
    masks, segs, err = face_masks(lines)
    if err:
        return [err]
    probs = []
    # Bars: thickness, slant, taper, one piece each, apart.
    thick = []
    for k in 'abcdefg':
        p = segs[k]
        pieces = components(masks[k], diagonal=True)    # a mitred tip may touch only at a corner
        if len(pieces) != 1:
            probs.append(f'bar {k} is {len(pieces)} pieces')
        lo, hi = p.min(0), p.max(0)
        corners_on_box = sum(1 for x, y in p if (abs(x - lo[0]) < 1e-6 or abs(x - hi[0]) < 1e-6) and
                             (abs(y - lo[1]) < 1e-6 or abs(y - hi[1]) < 1e-6))
        if len(p) < 4 or corners_on_box >= 4:
            probs.append(f'bar {k} is an upright rectangle, not a slanted LED stroke')
        if k in 'bcef':
            # a vertical bar leans: its upper half's centre is right of its lower half's
            yx = np.argwhere(masks[k])
            if len(yx):
                mid_y = np.median(yx[:, 0])
                up, low = yx[yx[:, 0] < mid_y], yx[yx[:, 0] >= mid_y]
                lean = (up[:, 1].mean() - low[:, 1].mean()) / max(low[:, 0].mean() - up[:, 0].mean(), 1e-9)
                if not lean > 0.05:
                    probs.append(f'bar {k} does not lean ({lean:.3f})')
    t = 0.0
    gaps = []
    for a in 'abcdefg':
        for b in 'abcdefg':
            if a < b:
                if (masks[a] & masks[b]).any():
                    probs.append(f'bars {a} and {b} overlap')
                    continue
                gaps.append((nearest(masks[a], masks[b]), a, b))
    near = min(gaps) if gaps else (0, '?', '?')
    if gaps and near[0] < 0.1:
        probs.append(f'bars {near[1]} and {near[2]} touch ({near[0]:.2f} px apart)')
    if not quiet and not probs:
        print(f'  face bars leaning, mitred, {near[0]:.2f} px apart at the closest ({near[1]}-{near[2]})')
    return probs + proportions_check(masks, SS, 'face', quiet) + dots_check(masks, SS, quiet)


def run_hp01_display():
    face = ROOT / 'pacs/adaptive/faces/01-adaptive/01.face'
    lines = face.read_text(encoding='utf-8').splitlines()
    probs = display_check(lines)
    chart = ROOT / 'nui/01/hp01-segments.png'
    cm = chart_masks(chart)
    probs += [f'stock skin {chart.name}: {p}' for p in proportions_check(cm, 8, 'stock skin') + dots_check(cm, 8)]
    for p in probs:
        fail(p)
    if not probs:
        print('PASS hp01-display: in the adaptive face and the stock skin a point is the colon\'s lower dot and a '
              'colon two round dots; the face\'s bars smooth and apart')
    seg = {l.split()[1]: i for i, l in enumerate(lines) if l.startswith('segment ')}

    def poly(k):
        return np.array(list(map(float, lines[seg[k]].split()[2:]))).reshape(-1, 2)

    def with_seg(k, p):
        m = list(lines)
        m[seg[k]] = f'segment {k} ' + ' '.join(f'{x:.3f} {y:.3f}' for x, y in p)
        return m

    def square_like(p):
        c = p.mean(0)
        r = np.sqrt(abs(np.sum(p[:, 0] * np.roll(p[:, 1], -1) - np.roll(p[:, 0], -1) * p[:, 1])) / 2)
        h = r * np.sqrt(np.pi) / 2
        return np.array([[c[0] - h, c[1] - h], [c[0] + h, c[1] - h], [c[0] + h, c[1] + h], [c[0] - h, c[1] + h]])
    o, q, d = poly('o'), poly('q'), poly('d')
    r = (q[:, 1].max() - q[:, 1].min()) / 2
    low = o + np.array([0, d[:, 1].max() + r + 0.5 - o[:, 1].mean()])        # the old point below the digits
    three = np.vstack([q, q[:1], low, low[:1]])                                # the colon's q as two dots
    blob = np.array([[min(o[:, 0].min(), q[:, 0].min()), q[:, 1].min()], [max(o[:, 0].max(), q[:, 0].max()), q[:, 1].min()],
                     [max(o[:, 0].max(), q[:, 0].max()), o[:, 1].max()], [min(o[:, 0].min(), q[:, 0].min()), o[:, 1].max()]])
    b = poly('b')
    rect_b = np.array([[b[:, 0].min(), b[:, 1].min()], [b[:, 0].max(), b[:, 1].min()],
                       [b[:, 0].max(), b[:, 1].max()], [b[:, 0].min(), b[:, 1].max()]])
    g = poly('g')
    fat_g = g.mean(0) + (g - g.mean(0)) * np.array([1.0, 3.0])
    mutations = [
        ('a three-dot colon (the upper-dot segment drawn as two dots)', with_seg('q', three)),
        ('the point below the digits', with_seg('o', low)),
        ('the point at the upper dot', with_seg('o', q.copy())),
        ('the colon as one blob', with_seg('q', blob)),
        ('a square point', with_seg('o', square_like(o))),
        ('the upper dot on bar a', with_seg('q', q - np.array([0, r * 1.2]))),
        ('bar b as a rectangle', with_seg('b', rect_b)),
        ('bar g grown into its neighbours', with_seg('g', fat_g)),
    ]
    for what, m in mutations:
        got = display_check(m, quiet=True)
        if got:
            print(f'  mutation (face) "{what}": caught ({got[0]})')
        else:
            fail(f'mutation (face) "{what}" not caught')
    # The stock chart, as the bug drew it: the colon colour painted twice,
    # and the point below the digits.
    rows_d = np.nonzero(cm['d'].any(1))[0].max()
    oy = np.nonzero(cm['o'].any(1))[0]
    shift = rows_d + 4 - oy.min()
    low_o = np.zeros_like(cm['o'])
    low_o[oy.min() + shift:oy.max() + 1 + shift] = cm['o'][oy.min():oy.max() + 1]
    stock = [
        ('a three-dot colon', dict(cm, q=cm['q'] | low_o)),
        ('the point below the digits', dict(cm, o=low_o)),
    ]
    for what, m in stock:
        got = dots_check(m, 8, quiet=True)
        if got:
            print(f'  mutation (stock skin) "{what}": caught ({got[0]})')
        else:
            fail(f'mutation (stock skin) "{what}" not caught')


# ---- hp01-jost -------------------------------------------------------------------

def jost_font_check(data, quiet=False):
    """Problems with the HP-01's single-story a subset (its bytes)."""
    import io
    import subset_jost
    probs = []
    font = TTFont(io.BytesIO(data))
    cmap = font.getBestCmap()
    if set(cmap) != set(map(ord, subset_jost.CHARACTERS)):
        probs.append(f'maps {sorted(map(chr, cmap))}, not {sorted(subset_jost.CHARACTERS)}')
        return probs
    ref = subset_jost.instance()            # the SHA-checked source at the recorded weight
    rcmap = ref.getBestCmap()               # U+0061: a.alt, the single-story a
    for c in 'Ha':
        got = points(outline(font, cmap[ord(c)]))
        if not within(got, points(outline(ref, rcmap[ord(c)])), 3.0):
            probs.append(f'{c} is not Jost\'s {rcmap[ord(c)]} at weight {subset_jost.WEIGHT}')
    a = points(outline(font, cmap[ord('a')]))
    if within(a, points(outline(ref, 'a')), 20.0):
        probs.append("a is Jost's two-story a")
    heros = face_fonts.truetype(False)
    if within(a, points(outline(heros, heros.getBestCmap()[ord('a')])), 20.0):
        probs.append("a is Heros's a")
    for nid in (0, 13, 14):
        if font['name'].getDebugName(nid) != ref['name'].getDebugName(nid):
            probs.append(f'name record {nid} is not Jost\'s')
    if not quiet:
        for p in probs:
            print('  font:', p)
    return probs


def jost_face_check(lines):
    """Problems with an Adaptive HP-01 face's use of the Jost subset (its lines)."""
    import subset_jost
    probs = []
    if f'font regular "{subset_jost.OUT.name}"' not in lines:
        probs.append(f'the regular font is not {subset_jost.OUT.name}')
    regular, a_legends = [], 0
    for line in lines:
        words = line.split('"')[0].split()
        if 'text' not in words:
            continue
        text = line.split('"')[-2]
        weight = 'bold' if 'bold' in words else 'medium' if 'medium' in words else 'regular'
        if weight == 'regular':
            regular.append(text)
        if 'gold' in words and text == 'a':
            a_legends += 1
            if weight != 'regular':
                probs.append(f'the a shift legend is set {weight}, not in Jost')
    if [t for t in regular if t != 'a']:
        probs.append(f'Jost sets {sorted(set(t for t in regular if t != "a"))} as well as the a')
    if a_legends != 1:
        probs.append(f'{a_legends} a shift legends')
    return probs


def run_hp01_jost():
    import io
    import subset_jost
    data = subset_jost.OUT.read_bytes()
    probs = [] if data == subset_jost.build() else [f'{subset_jost.OUT.name} differs from a fresh build']
    probs += jost_font_check(data)
    faces = {path.stem: path.read_text(encoding='utf-8').splitlines()
             for path in sorted(ROOT.glob('pacs/adaptive/faces/01-adaptive/*.face'))}
    if len(faces) != 4:
        probs.append(f'{len(faces)} HP-01 faces, not 4')
    for name, lines in faces.items():
        probs += [f'{name}: {p}' for p in jost_face_check(lines)]
    for p in probs:
        fail(p)
    if not probs:
        print(f'PASS hp01-jost: {subset_jost.OUT.name} is Jost\'s single-story a, rebuilt byte for byte, and '
              f'sets the a shift legend alone in all {len(faces)} HP-01 faces')
    # Planted: the two-story a and Heros's a in the subset; the a in Heros; another legend in Jost.
    ref = subset_jost.instance()
    heros = face_fonts.truetype(False)
    mutations = []
    for what, donor, glyph in (("Jost's two-story a", ref, 'a'), ("Heros's a", heros, heros.getBestCmap()[ord('a')])):
        font = TTFont(io.BytesIO(data))
        name = font.getBestCmap()[ord('a')]
        pen = TTGlyphPen(None)
        donor.getGlyphSet()[glyph].draw(Cu2QuPen(pen, 1.0) if 'CFF ' in donor else pen)
        font['glyf'][name] = pen.glyph()
        buf = io.BytesIO()
        font.save(buf)
        mutations.append((what, buf.getvalue()))
    for what, m in mutations:
        got = jost_font_check(m, quiet=True)
        if got:
            print(f'  mutation (font) "{what}": caught ({got[0]})')
        else:
            fail(f'mutation (font) "{what}" not caught')
    lines = faces['01']
    medium = [l.replace(' center ', ' center medium ', 1) if ' gold center ' in l and l.endswith(' "a"') else l for l in lines]
    other = [l.replace(' center medium ', ' center ', 1) if l.endswith(' "DW"') else l for l in lines]
    for what, m in (('the a set in the medium Heros font', medium), ('DW set in Jost', other)):
        if m == lines:
            fail(f'mutation (face) "{what}" changed nothing')
            continue
        got = jost_face_check(m)
        if got:
            print(f'  mutation (face) "{what}": caught ({got[0]})')
        else:
            fail(f'mutation (face) "{what}" not caught')


RULES = {'heros': run_heros, 'keycap-symbols': run_keycap_symbols,
         'hp01-display': run_hp01_display, 'hp01-jost': run_hp01_jost}

if __name__ == '__main__':
    if len(sys.argv) != 2 or sys.argv[1] not in RULES:
        sys.exit(f'usage: {sys.argv[0]} {"|".join(RULES)}')
    RULES[sys.argv[1]]()
    for f in failures:
        print('FAIL', f)
    sys.exit(1 if failures else 0)
