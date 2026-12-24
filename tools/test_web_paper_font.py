#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-2.0-or-later
"""The HP printer font paper style in the browser.

The web build had no HP printer font at all: the paper was always the ROM
dot pattern. The Printer tab carries the "HP printer font (smooth)"
checkbox (remembered), and with it on, both paper surfaces — the embedded
paper on the face and the Printer tab's tape — replace decoded cells with
density-matched HPprinter.ttf and keep ROM dots in undecoded regions.

An earlier change made the font the default on every platform, so the
setting is also checked as a preference: a fresh profile (nothing stored)
starts with the font, both choices are stored and survive a reload, and the
record 0.65 wrote for "font on" ('1') still reads as the font.

The font belongs to those six built-in printers
only, and the 82143A mode is no other printer's. Each model is checked to
offer the row and to hide the mode; the HP-41 with the thermal 82143A module
(run_thermal, after them) is checked, to
 offer the font as an option that is off by
default, to store that choice apart, to draw the font once chosen, and to
offer the 82143A mode.

    python3 tools/test_web_paper_font.py [--model 97,10] [--url http://127.0.0.1:8765] [--output DIR]

Needs build/wasm (cmake --build build/wasm) and build/wasm/calculators
(tools/prepare_models.py --output build/wasm/calculators), or --url for a
served package. Runs Chromium headless through Playwright on each of the six
printing models (HP-97, 19C, 91, 92, 95C and HP-10; web_test_support.Printer
drives each as its own keys print), and compares the paper canvases pixel by
pixel: the setting must change the output, and turning it off must restore it.
"""
import argparse
import base64
import io
import re
import sys
import urllib.request
from pathlib import Path

try:
    from PIL import Image
except ImportError:
    print('SKIP: Pillow is not installed for', sys.executable)
    sys.exit(77)

sys.path.insert(0, str(Path(__file__).resolve().parent))
from web_test_support import Printer, chromium, served, open_model  # noqa: E402

MODELS = ('97', '19c', '91', '92', '95c', '10')
PASSES, FAILURES = [], []


def check(name, ok, detail=''):
    (PASSES if ok else FAILURES).append((name, detail))
    print(('  PASS ' if ok else ' FAIL ') + name + ('' if ok else ': ' + str(detail)), flush=True)


def fetch(url):
    return urllib.request.urlopen(url, timeout=30).read().decode('latin-1')


def parse_face(text):
    """The face's design size, aspect limits, key rects by code and switch
    rects by number."""
    geom = dict(w=916.0, h=810.0, amin=0.45, amax=2.2)
    keys, switches = {}, {}
    for line in text.splitlines():
        t = line.split()
        if not t:
            continue
        if t[0] == 'key':
            keys[int(t[1])] = tuple(map(float, t[2:6]))
        elif t[0] == 'switch':
            switches[int(t[1])] = tuple(map(float, t[2:6]))
        elif t[0] == 'size':
            geom['w'], geom['h'] = float(t[1]), float(t[2])
        elif t[0] == 'aspect' and t[1] == 'free':
            geom['amin'], geom['amax'] = 0.0, float('inf')
        elif t[0] == 'aspect':
            geom['amin'], geom['amax'] = float(t[1]), float(t[2])
    return keys, switches, geom


def canvas_point(box, geom, x, y, w=0.0, h=0.0):
    """The canvas pixel at the centre of design box (x, y, w, h), laid out as
    native/face.c np_face_resolve lays the face out."""
    sx, sy = box['width'] / geom['w'], box['height'] / geom['h']
    if sx / sy > geom['amax']:
        sx = sy * geom['amax']
    elif sx / sy < geom['amin']:
        sy = sx / geom['amin']
    ox, oy = (box['width'] - geom['w'] * sx) / 2, (box['height'] - geom['h'] * sy) / 2
    return box['x'] + ox + (x + w / 2) * sx, box['y'] + oy + (y + h / 2) * sy


def canvas_png(page, element_id):
    data = page.evaluate('id => document.getElementById(id).toDataURL("image/png")', element_id)
    return Image.open(io.BytesIO(base64.b64decode(data.partition(',')[2]))).convert('RGBA')


def ink_pixels(image, background=(0xf8, 0xf8, 0xf8)):
    px = image.load()
    return sum(1 for y in range(image.height) for x in range(image.width)
               if abs(px[x, y][0] - background[0]) + abs(px[x, y][1] - background[1]) > 24)


def differ(a, b):
    if a.size != b.size:
        return -1
    pa, pb = a.load(), b.load()
    return sum(1 for y in range(a.height) for x in range(a.width) if pa[x, y] != pb[x, y])


def font_row(page):
    """How the Printer tab's HP printer font row is displayed; 'absent' when
    the page has no such row (an older page)."""
    return page.evaluate("(() => { const e = document.getElementById('paper-font-row');"
                         " return e ? getComputedStyle(e).display : 'absent'; })()")

def printer_mode_row(page):
    """How the Printer tab's 82143A mode row is displayed; 'absent' when the
    page has no such row (an older page)."""
    return page.evaluate("(() => { const e = document.getElementById('printer-mode-row');"
                         " return e ? getComputedStyle(e).display : 'absent'; })()")


def core_function(page, name, *args):
    """An exported core function's result, or 'missing' on a page built
    without it (the checks then fail with that word instead of stopping)."""
    try:
        return page.evaluate('([n, a]) => window.nonpareilTest.module()[n](...a)', [name, list(args)])
    except Exception as error:  # noqa: BLE001  (a JS exception in the page)
        if 'not a function' in str(error):
            return 'missing'
        raise


# The HP-97's keys at their host codes on its adaptive face: 2 ENTER 3 +
# PRINTx (ENTER and + print in its default NORM mode). For the same-model
# reopen check below, which re-opens the calculator itself.
SEQUENCES = {
    '97': dict(keys=[-53, -21, -54, -55, -14]),
}


def fit_tape(page):
    """Size the Printer tab's paper so one dot is a whole number of pixels (two): the page draws
    the tape at device resolution, and a dot that lands between pixels is smoothed, which
    changes how much ink a glyph shows (the font's thin strokes most). Returns the pixels per dot."""
    columns = page.evaluate('window.nonpareilTest.module()._npw_paper_width()')
    page.evaluate("() => { paperHolder.style.flex = 'none'; paperHolder.style.minWidth = '0'; }")
    for width in range(2 * columns, 2 * columns + 40):      # the holder's own width, a scroll bar included
        page.evaluate('width => { paperHolder.style.width = width + "px"; }', width)
        # the page draws in its next frame, which comes late on a busy machine; only one width fits, so none may be passed over
        page.wait_for_function("document.getElementById('paper').width === Math.round(paperHolder.clientWidth * devicePixelRatio)", timeout=10000)
        if page.evaluate("document.getElementById('paper').width") == 2 * columns:
            page.wait_for_timeout(250)      # the page may lay the tape out again
            if page.evaluate("document.getElementById('paper').width") == 2 * columns:
                return 2
    raise AssertionError('no paper size gives two pixels a dot')


def check_nonblank_fallback(page):
    result = page.evaluate('''() => {
      const width = 21, height = 20;
      const backing = document.createElement('canvas');
      backing.width = width;
      backing.height = height;
      const ctx = backing.getContext('2d');
      ctx.fillStyle = '#fff';
      ctx.fillRect(0, 0, width, height);
      ctx.fillStyle = '#000';
      ctx.fillRect(2, 0, 5, 8);  // supported cell: visible ink must be replaced
      ctx.fillRect(10, 2, 4, 5); // unsupported cell: visible ink must survive
      ctx.fillRect(3, 12, 6, 4); // non-text line: visible ink must survive
      const before = ctx.getImageData(0, 0, width, height).data;
      const original = window.paperText;
      try {
        window.paperText = () => ({kind: 1, lines: 2, cells: [[2, 56, 23, 9, 0, 20], null]});
        ctx.drawImage(paperFontLayer(width, height, 1, 1, height, 255), 0, 0);
      } finally {
        window.paperText = original;
      }
      const after = ctx.getImageData(0, 0, width, height).data;
      const diff = (x, y) => before[(y * width + x) * 4] !== after[(y * width + x) * 4];
      let replaced = 0, fallback = 0;
      for (let y = 0; y < height; y++)
        for (let x = 0; x < width; x++) {
          if (!diff(x, y)) continue;
          const offset = (y * width + x) * 4;
          if (x < 7 && y < 10 && after[offset] > before[offset]) replaced++;
          if ((x >= 7 && x < 14 && y < 10) || y >= 10) fallback++;
        }
      return {replaced, fallback};
    }''')
    check('nonblank-fallback-preserved', result['replaced'] > 0 and result['fallback'] == 0, result)


def check_same_model_reopen(page, keys, geom):
    page.click('button[data-tab="printer"]')      # a reload shows Files again; the tape draws only when its tab is on show
    page.wait_for_timeout(300)
    width, height = page.evaluate('[cCall("width"), cCall("height")]')
    box = dict(x=0, y=0, width=width, height=height)
    original = SEQUENCES['97']['keys']
    sequences = [[canvas_point(box, geom, *keys[code]) for code in codes]
                 for codes in (original, [-52, *original[1:]])]
    result = page.evaluate('''({width, height, sequences}) => {
      stopLoop();
      const path = skinDirectory(currentModel, currentSkin) + '/' + currentModel + '.kml';
      function print(points) {
        if (!cStr(path, p => cCall('open', p))) throw new Error('same-model open failed');
        if (!cCall('set_render_size', width, height)) throw new Error('resize failed');
        cCall('tick', 0.2);
        for (const [x, y] of points) {
          cCall('pointer', Math.round(x), Math.round(y), 1);
          cCall('tick', 0.12);
          cCall('pointer', 0, 0, 0);
          cCall('tick', 0.12);
        }
        cCall('tick', 0.4);
        tickFrame(performance.now(), loopToken);
        drawPaper();      // the Printer tab's tape is drawn on its own schedule: now
        return {
          generation: cCall('core_generation'),
          revision: cCall('paper_revision'),
          lines: cCall('paper_lines'),
          embedded: document.getElementById('face').toDataURL(),
          tape: document.getElementById('paper').toDataURL(),
        };
      }
      try {
        const first = print(sequences[0]), second = print(sequences[1]);
        return {
          collision: first.lines > 0 && first.lines === second.lines && first.revision === second.revision,
          freshCore: first.generation !== second.generation,
          embeddedChanged: first.embedded !== second.embedded,
          tapeChanged: first.tape !== second.tape,
          firstLines: first.lines, secondLines: second.lines,
        };
      } finally {
        startLoop();
      }
    }''', dict(width=width, height=height, sequences=sequences))
    check('same-model-revision-collision', all(result[key] for key in
          ('collision', 'freshCore', 'embeddedChanged', 'tapeChanged')), result)


def check_without_font_cells(page):
    """paperWithoutFontCells empties the seven
    columns and eight ink rows of every cell the font draws from the dots, one
    pixel per dot, and nothing else: not a cell without a glyph, a space, a
    line that is not text, nor the feed rows above the ink rows or the lead
    line. A tape of two lines, three cells each (one without a glyph)."""
    if not page.evaluate("typeof paperWithoutFontCells === 'function'"):
        check('without-font-cells', False, 'paperWithoutFontCells is missing (an older page)')
        return
    result = page.evaluate('''() => {
      const W = 168, PAPER = 0xfff8f8f8, INK = 0xff202020;
      const decoded = {kind: 1, lines: 2, cells: [[2, 56, 23, 9, 0, 20, 16, 48, 30], null]};
      const tape = () => {
        const dots = new Uint32Array(W * 30).fill(PAPER);
        for (const line of [0, 1]) for (const column of [2, 9, 16])
          for (let x = 0; x < 5; x++) for (let y = 0; y < 8; y++)
            dots[((line + 1) * 10 + 2 + y) * W + column + x] = INK;
        return dots;
      };
      const inkIn = (dots, y0, y1, x0, x1) => {
        let n = 0;
        for (let y = y0; y < y1; y++) for (let x = x0; x < x1; x++) if (dots[y * W + x] === INK) n++;
        return n;
      };
      const whole = tape();
      const emptied = paperWithoutFontCells(whole, W, 30, decoded, PAPER);
      // the last twenty rows of the roll: line 0's slot, then line 1's
      const cut = tape().subarray(10 * W);
      const cutEmptied = paperWithoutFontCells(cut, W, 20, decoded, PAPER);
      // a sheet's tape is white: its cells take the paper it is given
      const sheet = tape();
      for (let i = 0; i < sheet.length; i++) if (sheet[i] === PAPER) sheet[i] = 0xffffffff;
      paperWithoutFontCells(sheet, W, 30, decoded, 0xffffffff);
      return {
        emptied, cutEmptied,
        whole: [inkIn(whole, 12, 20, 0, 7), inkIn(whole, 12, 20, 7, 14), inkIn(whole, 12, 20, 14, 21),
                inkIn(whole, 22, 30, 0, 21)],
        cut: [inkIn(cut, 2, 10, 0, 7), inkIn(cut, 2, 10, 7, 14), inkIn(cut, 2, 10, 14, 21), inkIn(cut, 12, 20, 0, 21)],
        sheetInk: inkIn(sheet, 12, 20, 0, 21),
        sheetPaper: [sheet[12 * W], sheet[13 * W + 3], sheet[15 * W + 16]],
        feedRows: [10, 11, 20, 21].map(y => Array.from(whole.subarray(y * W, (y + 1) * W)).every(p => p === PAPER)),
        lead: Array.from(whole.subarray(0, 2 * W)).every(p => p === PAPER),
      };
    }''')
    check('without-font-cells', result['emptied'] == 2 and result['cutEmptied'] == 2 and
          result['whole'] == [0, 40, 0, 120] and result['cut'] == [0, 40, 0, 120] and
          result['sheetInk'] == 40 and result['sheetPaper'] == [0xffffffff] * 3 and
          all(result['feedRows']) and result['lead'], result)


def run(browser, base, model, output):
    folder = f'{base}/faceplates/{model}-adaptive'
    kml = fetch(f'{folder}/{model}.kml')
    names = re.findall(r'face\s+"([^"]+)"', kml)
    geom = parse_face(fetch(f'{folder}/{names[0]}'))[2]
    context = browser.new_context(viewport={'width': 2600, 'height': 1700}, device_scale_factor=1)
    page = context.new_page()
    errors = []
    page.on('pageerror', lambda e: errors.append(str(e)))
    page.goto(base + '/index.html')
    page.wait_for_function('window.nonpareilTest && window.nonpareilTest.currentModel', timeout=90000)
    printer = Printer(page, base, model)
    printer.ready()
    page.click('button[data-tab="printer"]')      # the setting lives in the Printer tab
    fit_tape(page)
    # The HP printer font is offered for this model:
    # its built-in printer decodes to text, so the Printer tab carries the row.
    row = font_row(page)
    check('font-row-shown', row not in ('none', 'absent') and core_function(page, '_npw_has_paper_text') == 1,
          {'row': row, 'has_paper_text': core_function(page, '_npw_has_paper_text')})
    # The 82143A mode is the HP-41's 82143A printer's own
    # switch; this printer's tab leaves it out (it used to be shown disabled).
    mode_row = printer_mode_row(page)
    check('printer-mode-row-hidden', mode_row == 'none',
          {'row': mode_row, 'printer_mode': core_function(page, '_npw_printer_mode', -1)})
    page.wait_for_timeout(300)
    printer.print_line()
    lines = printer.lines()
    check('printed-onto-paper', lines > 0, f'lines={lines}')
    if lines <= 0:
        context.close()
        return

    def embedded():
        """The paper drawn on the face: the face-paper canvas over a paper
        rectangle, or on a Default face, whose printhead moves
        over the paper, the face canvas's printed paper, which the core draws."""
        if page.evaluate("getComputedStyle(document.getElementById('face-paper')).display") != 'none':
            return canvas_png(page, 'face-paper')
        box = page.evaluate("""() => {
            const M = window.nonpareilTest.module(), c = document.getElementById('face');
            let x0 = c.width, y0 = c.height, x1 = -1, y1 = -1;
            for (let y = 0; y < c.height; y += 2)
                for (let x = 0; x < c.width; x += 2)
                    if (M._npw_printed_paper_at(x, y)) {
                        x0 = Math.min(x0, x); y0 = Math.min(y0, y); x1 = Math.max(x1, x); y1 = Math.max(y1, y);
                    }
            return x1 < 0 ? null : [x0, y0, x1 + 2, y1 + 2];
        }""")
        face = canvas_png(page, 'face')
        return face.crop(tuple(box)) if box else face.crop((0, 0, 1, 1))

    def tape():
        return canvas_png(page, 'paper')

    def stored():
        return page.evaluate("localStorage.getItem('paper-font')")

    def save(image, name):
        if output:
            image.save(output / f'{model}-{name}.png')

    # A fresh profile - nothing stored - starts with the
    # font, on every platform, and nothing is stored until the box is used.
    check('fresh-profile-is-the-font', page.is_checked('#paper-font') and stored() is None,
          {'checked': page.is_checked('#paper-font'), 'stored': stored()})
    page.wait_for_function('paperFontFace')      # the default loads the font at startup
    page.wait_for_timeout(300)
    default_embedded, default_tape = embedded(), tape()
    check('default-draws-the-paper', ink_pixels(default_embedded) > 0,
          'the embedded paper shows no ink with the default setting')
    # The explicit choice: the dot matrix, stored as '0'.
    page.uncheck('#paper-font')
    page.wait_for_timeout(600)
    check('dots-choice-is-stored', stored() == '0', stored())
    dots_embedded, dots_tape = embedded(), tape()
    check('font-off-is-dots', ink_pixels(dots_embedded) > 0,
          'the embedded paper shows no ink with the font off')
    area = dots_embedded.width * dots_embedded.height
    check('default-is-the-font-not-dots',
          differ(dots_embedded, default_embedded) > area * 0.005 and differ(dots_tape, default_tape) > 0,
          {'embedded_pixels_differing': differ(dots_embedded, default_embedded), 'area': area,
           'tape_pixels_differing': differ(dots_tape, default_tape)})
    # The setting: on, the paper is redrawn in the HP printer font.
    page.check('#paper-font')
    page.wait_for_function('paperFontFace')      # the font loads, then a redraw
    page.wait_for_timeout(300)
    check('font-choice-is-stored', stored() == '1', stored())
    check_nonblank_fallback(page)
    font_embedded, font_tape = embedded(), tape()
    check('on-again-is-the-default-rendering',
          differ(font_embedded, default_embedded) == 0 and differ(font_tape, default_tape) == 0,
          {'embedded': differ(font_embedded, default_embedded), 'tape': differ(font_tape, default_tape)})
    save(default_embedded, 'font-embedded')
    save(dots_embedded, 'dots-embedded')
    save(font_tape, 'font-tape')
    save(dots_tape, 'dots-tape')
    changed = differ(dots_embedded, font_embedded)
    check('setting-changes-embedded-paper', changed > area * 0.005,
          f'{changed} of {area} pixels differ (dots vs font)')
    check('setting-changes-tape', differ(dots_tape, font_tape) > 0,
          'the Printer tab tape did not change')
    # The density match is exact on the tape, where one dot is one pixel:
    # every decoded cell then carries its ROM ink count, and the fallback
    # cells are unchanged, so the tape's ink changes only by the smoothing
    # the glyphs' own edges introduce.
    def dark(image):
        px = image.load()
        return sum(1 for y in range(image.height) for x in range(image.width) if px[x, y][0] < 128)
    check('font-keeps-ink-density', abs(dark(font_tape) - dark(dots_tape)) <
          0.12 * dark(dots_tape),
          f"tape ink {dark(dots_tape)} (dots) vs {dark(font_tape)} (font)")
    # Per-cell compositing (as native paper_text_layer): a decoded cell's
    # dots are REPLACED by the font, so some ink that was dark with the dots
    # becomes paper between the glyph's strokes; an overlay would only ever
    # add ink. And what the decoder does not cover must survive untouched:
    # the roll's blank lead line and the feed rows (2 of
    # every line's 10 rows) carry no decoded text, so they are identical in
    # both styles.
    da, fa = dots_tape.load(), font_tape.load()
    # any pixel that got distinctly lighter: an overlay render can only
    # darken, so this is the per-cell replacement's signature
    lighter = sum(1 for y in range(dots_tape.height) for x in range(dots_tape.width)
                  if da[x, y][0] < 120 and fa[x, y][0] > da[x, y][0] + 40)
    check('decoded-cells-replace-dots', lighter > 20,
          f'{lighter} ink pixels got lighter (replaced by the font)')
    pixels_a_dot = dots_tape.width // 168
    blank_rows = [y for y in range(dots_tape.height) if (y // pixels_a_dot) % 10 < 2]
    blank = all(da[x, y] == fa[x, y] == (255, 255, 255, 255)
                for y in blank_rows for x in range(dots_tape.width))
    check('blank-line-and-feed-rows-blank', blank, 'the tape has ink on the blank line or a feed row')
    # Unchanged frames skip the work: a key press redraws the face (the
    # display changes) but the paper's revision and geometry did not, so
    # drawEmbeddedPaper must return early — no new canvases allocated.
    page.evaluate('''(() => {
      const orig = window.document.createElement.bind(window.document);
      window.__createdCanvases = 0;
      window.document.createElement = (tag, ...rest) => {
        if (String(tag).toLowerCase() === 'canvas') window.__createdCanvases++;
        return orig(tag, ...rest);
      };
      const draw = window.drawEmbeddedPaper;
      window.__embeddedDraws = 0;
      window.drawEmbeddedPaper = (...args) => { window.__embeddedDraws++; return draw(...args); };
    })()''')
    if model == '10':
        printer.key(52)                          # a digit: display changes, paper does not
    else:
        printer.host(ord('2'))
    page.wait_for_timeout(900)
    draws = page.evaluate('window.__embeddedDraws')
    created = page.evaluate('window.__createdCanvases')
    check('unchanged-frame-skips-work', draws > 0 and created == 0,
          f'drawEmbeddedPaper ran {draws} times, {created} canvases created')
    # Off again restores the dot rendering exactly.
    page.uncheck('#paper-font')
    page.wait_for_timeout(600)
    off = differ(dots_embedded, embedded())
    check('off-again-restores-dots', off < area * 0.0005, f'{off} of {area} pixels differ')
    # What a reload brings back is what was stored: the dot matrix chosen
    # above, the '1' 0.65 wrote for the font - and, with nothing stored,
    # the font.
    for value in ('0', '1', None):
        page.evaluate("""v => { if (v === null) localStorage.removeItem('paper-font');
                                 else localStorage.setItem('paper-font', v); }""", value)
        page.reload()
        page.wait_for_function('window.nonpareilTest && window.nonpareilTest.currentModel', timeout=90000)
        page.wait_for_timeout(800)
        wanted = value != '0'
        check(f'stored-{value if value is not None else "nothing"}-gives-{"font" if wanted else "dots"}-after-reload',
              page.is_checked('#paper-font') is wanted and stored() == value,
              {'checked': page.is_checked('#paper-font'), 'stored': stored()})
    if model == '97':
        page.wait_for_function('paperFontFace')
        keys = parse_face(fetch(f'{folder}/{names[0]}'))[0]
        check_same_model_reopen(page, keys, geom)
        check_without_font_cells(page)
    check('no-page-errors', not errors, errors[:3])
    context.close()


def run_thermal(browser, base, output):
    """The HP-41's thermal 82143A. The HP printer font
    is an option, off by
    default. With the built-in printers' preference stored as on (the '1' 0.65
    wrote for it) and nothing stored for the HP-41, the Printer tab offers the
    row unchecked and its tape is the ROM dots, pixel for pixel what the dot
    matrix draws. Checking the box stores the HP-41's own preference
    ('paper-font-41'; the built-in one is untouched) and draws the tape in the
    font; unchecking it stores '0' and brings the dots back exactly; a reload
    brings back what was stored. The 82143A mode, that printer's physical
    switch, is offered here (run_thermal follows the six built-in models)."""
    context = browser.new_context(viewport={'width': 1400, 'height': 1000}, device_scale_factor=1)
    page = context.new_page()
    errors = []
    page.on('pageerror', lambda e: errors.append(str(e)))
    page.add_init_script("try { localStorage.setItem('paper-font', '1'); } catch (e) {}")
    page.goto(base + '/index.html')
    page.wait_for_function('window.nonpareilTest && window.nonpareilTest.currentModel', timeout=90000)
    open_model(page, '41cv')
    core = lambda name, *args: core_function(page, name, *args)
    check('thermal-without-module-has-no-paper',
          core('_npw_has_printer') == 0 and core('_npw_has_paper_text') == 0 and core('_npw_paper_font_optional') == 0)
    page.click('#tabs button[data-tab="stack"]')
    page.select_option('#module-select', '82143a.mod')
    page.click('#module-load')
    page.wait_for_function('window.nonpareilTest.module()._npw_has_printer() === 1', timeout=30000)
    page.wait_for_timeout(300)
    check('thermal-printer-takes-the-font-as-an-option',
          core('_npw_has_paper_text') == 1 and core('_npw_paper_font_optional') == 1 and core('_npw_paper_text') != 0,
          {'has_paper_text': core('_npw_has_paper_text'), 'optional': core('_npw_paper_font_optional'),
           'paper_text': core('_npw_paper_text')})
    page.click('#tabs button[data-tab="printer"]')
    page.wait_for_timeout(300)
    pixels_a_dot = fit_tape(page)
    shown = font_row(page)
    tab = page.evaluate("getComputedStyle(document.querySelector('#tabs [data-tab=printer]')).display")
    mode_row = printer_mode_row(page)
    check('thermal-offers-the-font-row', shown not in ('none', 'absent') and tab != 'none', {'row': shown, 'tab': tab})
    check('thermal-offers-the-82143a-mode', mode_row not in ('none', 'absent'), {'row': mode_row})

    def stored41():
        return page.evaluate("localStorage.getItem('paper-font-41')")

    page.wait_for_function('paperFontFace')      # the built-in style being on loads the font at startup
    check('thermal-font-off-by-default',
          page.is_checked('#paper-font') is False and stored41() is None and page.evaluate('paperFontOn()') is False,
          {'checked': page.is_checked('#paper-font'), 'stored41': stored41()})
    check('thermal-built-in-preference-kept', page.evaluate("localStorage.getItem('paper-font')") == '1'
          and page.evaluate('paperFontEnabled()'))
    # TRACE prints every key; a few lines are enough.
    page.select_option('#printer-mode', '1')
    lines = page.evaluate("""async () => {
      const M = window.nonpareilTest.module();
      const press = (code) => new Promise(r => { M._npw_key(code, 1);
        setTimeout(() => { M._npw_release(); setTimeout(r, 150); }, 80); });
      await press(8);  /* clear MEMORY LOST */
      M._npw_paper_clear();
      for (let i = 0; i < 120 && M._npw_paper_lines() < 3; i++) await press(13);
      return M._npw_paper_lines();
    }""")
    page.wait_for_timeout(600)
    check('thermal-printed', lines >= 3, lines)
    if lines < 3:
        context.close()
        return
    columns = bytes(page.evaluate("""() => { const M = window.nonpareilTest.module();
      return Array.from(new Uint8Array(M.HEAPU8.buffer, M._npw_paper_data(), M._npw_paper_lines() * 168)); }"""))
    dots = sum(bin(b).count('1') for b in columns)      # one pixel per dot on the tape

    def tape_pixels(image):
        """(pure black, pure white, any other) pixels of the tape canvas: the
        dot matrix paints one pixel per ROM dot and nothing else; the font's
        glyph edges are grey."""
        px = image.load()
        counts = [0, 0, 0]
        for y in range(image.height):
            for x in range(image.width):
                rgb = px[x, y][:3]
                counts[0 if rgb[0] < 128 and rgb[2] > rgb[0] else 1 if rgb == (255, 255, 255) else 2] += 1
        return tuple(counts)

    dots_image = canvas_png(page, 'paper')                # the default: the ROM dots
    black, white, other = tape_pixels(dots_image)
    check('thermal-default-is-the-rom-dots', black == dots * pixels_a_dot ** 2 > 0 and other == 0 and black + white == dots_image.width * dots_image.height,
          {'tape_black_pixels': black, 'rom_ink_dots': dots, 'other_pixels': other, 'canvas': [dots_image.width, dots_image.height]})
    if output:
        dots_image.save(output / '41cv-82143a-default-tape.png')
    # The option, chosen: stored as the HP-41's own preference.
    page.check('#paper-font')
    page.wait_for_function('paperFontFace')
    page.wait_for_timeout(600)
    check('thermal-font-choice-is-stored', stored41() == '1' and page.evaluate('paperFontOn()') is True
          and page.is_checked('#paper-font'))
    check('thermal-built-in-preference-untouched', page.evaluate("localStorage.getItem('paper-font')") == '1'
          and page.evaluate('paperFontEnabled()'))
    font = canvas_png(page, 'paper')
    fblack, fwhite, grey = tape_pixels(font)
    changed = differ(font, dots_image)
    check('thermal-font-draws-the-font', grey > 0 and changed > 0,
          {'grey_pixels': grey, 'pixels_differing_from_dots': changed, 'area': font.width * font.height})
    if output:
        font.save(output / '41cv-82143a-font-tape.png')
    # The dot matrix, chosen: stored too, and the dots come back exactly.
    page.uncheck('#paper-font')
    page.wait_for_timeout(600)
    check('thermal-dots-choice-is-stored', stored41() == '0' and page.evaluate('paperFontOn()') is False
          and page.is_checked('#paper-font') is False)
    matrix = canvas_png(page, 'paper')
    check('thermal-dots-again-is-the-rom-dots', differ(matrix, dots_image) == 0,
          f'{differ(matrix, dots_image)} pixels of the tape differ from the default dots')
    # What a reload brings back is what was stored for the HP-41. The page
    # reopens the calculator without its module (a session is kept only when
    # saved), so the 82143A is plugged in again first.
    for value in ('1', '0', None):
        page.evaluate("""v => { if (v === null) localStorage.removeItem('paper-font-41');
                                 else localStorage.setItem('paper-font-41', v); }""", value)
        page.reload()
        page.wait_for_function('window.nonpareilTest && window.nonpareilTest.currentModel', timeout=90000)
        page.wait_for_timeout(1500)
        page.click('#tabs button[data-tab="stack"]')
        page.select_option('#module-select', '82143a.mod')
        page.click('#module-load')
        page.wait_for_function('window.nonpareilTest.module()._npw_has_printer() === 1', timeout=30000)
        page.wait_for_timeout(300)
        wanted = value == '1'
        check(f'thermal-stored-{value if value is not None else "nothing"}-gives-{"font" if wanted else "dots"}-after-reload',
              page.evaluate('paperFontOptional') is True and page.is_checked('#paper-font') is wanted
              and page.evaluate('paperFontOn()') is wanted and stored41() == value,
              {'checked': page.is_checked('#paper-font'), 'stored41': stored41()})
    check('thermal-no-page-errors', not errors, errors[:3])
    context.close()


def main():
    ap = argparse.ArgumentParser()
    ap.add_argument('--model', default=','.join(MODELS),
                    help='comma-separated models (default: the six printing models)')
    ap.add_argument('--url', default='')
    ap.add_argument('--output', type=Path, help='directory for the paper canvases as PNG')
    args = ap.parse_args()
    if args.output:
        args.output.mkdir(parents=True, exist_ok=True)
    with served(args.url or None) as base, chromium() as browser:
        for model in filter(None, args.model.split(',')):
            run(browser, base, model, args.output)
            print(f'{model}: {len(PASSES)} passed, {len(FAILURES)} failed', flush=True)
        run_thermal(browser, base, args.output)      # The HP-41's thermal 82143A
        print(f'41cv + 82143A: {len(PASSES)} passed, {len(FAILURES)} failed', flush=True)
    return 1 if FAILURES else 0


if __name__ == '__main__':
    sys.exit(main())
