#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-2.0-or-later
"""The printer tape opens with one whole blank line.

An earlier change made the paper feed before each line prints, but only moved the two
feed dot rows above the eight ink rows of every line, so the roll began with
two dot rows of paper above the first printed line. The roll is now rendered
with one blank line above line 0: the visible paper is the last rows of
(blank line, line 0's slot, line 1's slot, ...), so after the first line the
paper on the face is a blank line above that line, as the screenshot; the
lines keep their pitch (a slot is ten dot rows: two blank feed rows, eight
ink rows); the stored tape bytes are the ROM columns they always were; and
the roll scrolls as before, the blank line leaving the top with the oldest
lines once the paper window is full.

Checked on all six printing models (HP-97, 19C, 91, 92, 95C and HP-10) in
both paper styles, from the core's own dot image and the Printer tab's tape
canvas, at a cleared tape, the first line, four lines and a full window:

- the Printer tab's tape canvas is the whole roll at device resolution (one
  roll row is width/168 pixels): sampled at the dots' centres it is the dot
  matrix dot for dot; with the HP printer font the text lies in the ink rows
  and the blank line and every feed row stay blank, there and in the font's own layer;
- lines start ten dot rows apart on the tape;
- the paper style changes no tape byte and no line count.

(The paper on the face is the core's own frame; tools/test_web_paper_canvas.py
reads it on the face canvas.)

    python3 tools/test_web_paper_leading_line.py [--models 97,19c,91,92,95c,10] [--url URL] [--output DIR]
"""
import argparse
import base64
import sys
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parent))
from web_test_support import Printer, chromium, served  # noqa: E402

MODELS = ('97', '19c', '91', '92', '95c', '10')
WIDTH, SLOT, FEED, PAPER = 168, 10, 2, 0xf8   # NP_PAPER_WIDTH; the slot, its feed rows; the paper colour
PASSES, FAILURES = [], []


def check(name, ok, detail=''):
    (PASSES if ok else FAILURES).append((name, detail))
    print(('  PASS ' if ok else ' FAIL ') + name + ('' if ok else ': ' + str(detail)), flush=True)
    return bool(ok)


TAPE = """() => { const M = window.nonpareilTest.module(), lines = M._npw_paper_lines();
  return [lines, Array.from(new Uint8Array(M.HEAPU8.buffer, M._npw_paper_data(), lines * M._npw_paper_width()))]; }"""

# The Printer tab's tape canvas: a byte to eight dots (a set bit is a dark
# pixel), and how many pixels are neither white nor dark: none for the dot
# matrix, the antialiasing of the font's glyphs.
PACKED = """() => { const c = document.getElementById('paper'), {width, height} = c, d = c.getContext('2d').getImageData(0, 0, width, height).data;
  const k = width / 168, n = Math.round(height / k), rows = [];
  for (let y = 0; y < n; y++) { const row = [];
    for (let x = 0; x < 168; x++) row.push(d[(Math.min(height - 1, Math.floor((y + 0.5) * k)) * width + Math.floor((x + 0.5) * k)) * 4] < 128 ? 1 : 0);
    rows.push(row); }
  return [width, height, rows, k]; }"""

# The HP printer font's own layer at one pixel per dot over the roll's rows
# (as drawEmbeddedPaper composites it): per row [ink pixels, opaque pixels].
FONT_LAYER = """() => { const rows = (window.nonpareilTest.module()._npw_paper_lines() + 1) * 10, layer = paperFontLayer(168, rows, 1, 1, rows, 0xf8);
  if (!layer) return null;
  const d = layer.getContext('2d').getImageData(0, 0, 168, rows).data, out = [];
  for (let y = 0; y < rows; y++) { let ink = 0, opaque = 0; for (let x = 0; x < 168; x++) { const i = (y * 168 + x) * 4; if (d[i + 3] > 0) { opaque++; if (d[i] < 240) ink++; } } out.push([ink, opaque]); }
  return out; }"""

PNG = "() => document.getElementById('paper').toDataURL('image/png').split(',')[1]"


def roll_rows(tape, lines):
    """The roll as every surface shows it: one blank line, then each printed
    line's slot of two blank feed rows over its eight stored dot rows."""
    blank = [0] * WIDTH
    rows = [list(blank) for _ in range(SLOT)]
    for line in range(lines):
        for y in range(SLOT):
            rows.append(list(blank) if y < FEED else
                        [(tape[line * WIDTH + x] >> (y - FEED)) & 1 for x in range(WIDTH)])
    return rows


def packed(rows):
    return [[int(''.join(map(str, row[x:x + 8])), 2) for x in range(0, WIDTH, 8)] for row in rows]


def onsets(rows, first_roll_row):
    """{line: roll row of the first ink in its slot} for the slots shown
    whole; `rows` start at roll row first_roll_row. A slot cut by the top of
    the view has no first ink row to compare."""
    found = {}
    for y, row in enumerate(rows):
        r = first_roll_row + y
        line = (r - SLOT) // SLOT
        if r < SLOT or line * SLOT + SLOT < first_roll_row or not any(row):
            continue
        found.setdefault(line, r)
    return found


def run(browser, base, model, output):
    context = browser.new_context(viewport={'width': 2600, 'height': 1700}, device_scale_factor=1)
    page = context.new_page()
    errors = []
    page.on('pageerror', lambda e: errors.append(str(e)))
    page.goto(base + '/index.html')
    page.wait_for_function('window.nonpareilTest && window.nonpareilTest.currentModel', timeout=90000)
    printer = Printer(page, base, model)
    printer.ready()
    page.click('button[data-tab="printer"]')      # the setting lives in the Printer tab
    page.wait_for_timeout(300)
    window = printer.value('_npw_paper_dot_rows')
    print(f'== {model}: paper window {window} dot rows', flush=True)

    def style(font):
        page.evaluate("font => { localStorage.setItem('paper-font', font ? '1' : '0'); setPaperFont(font, false); }", font)
        page.wait_for_timeout(300)

    def stage(tag, font, wanted):
        """Print up to `wanted` lines and check the roll on every surface."""
        lines = printer.lines()
        while lines < wanted:
            printed = printer.print_line()
            assert printed > lines, f'{model}: printer stopped at {lines} lines'
            lines = printed
        lines, tape = page.evaluate(TAPE)
        roll = roll_rows(tape, lines)
        name = f'{model}-{tag}-{"font" if font else "dots"}'
        # The page repaints the tape canvas on its next frame; on a loaded machine that can take a moment.
        for _ in range(40):
            w, h, canvas, k = page.evaluate(PACKED)
            if abs(h - len(roll) * k) <= 1.5 and len(canvas) == len(roll):
                break
            page.wait_for_timeout(100)
        check(name + '-tape-canvas-is-the-roll-size', w >= WIDTH and abs(h - len(roll) * k) <= 1.5 and len(canvas) == len(roll),
              [w, h, len(roll), k])
        h = len(canvas)
        blank = [y for y in range(h) if y % SLOT < FEED]
        check(name + '-tape-canvas-blank-rows-blank', all(not any(canvas[y]) for y in blank),
              'ink on the blank line or a feed row of the tape canvas')
        if not font:
            check(name + '-tape-is-the-roll', canvas == roll, 'the tape canvas differs from the roll')
        else:
            layer = page.evaluate(FONT_LAYER)
            check(name + '-font-layer-blank-rows-have-no-ink',
                  layer is not None and all(layer[y][0] == 0 for y in range(len(roll)) if y % SLOT < FEED),
                  None if layer is None else 'ink on a blank row of the font layer')
            check(name + '-font-layer-has-ink', layer is not None and sum(ink for ink, _ in layer) > 0, layer)
        # The tape canvas is the whole roll; the face's dot image, its end.
        found = onsets(canvas, 0)
        check(name + '-has-ink', bool(found), found)
        if len(found) >= 2:
            line0, row0 = min(found.items())
            check(name + '-line-pitch', all(r - row0 == (line - line0) * SLOT for line, r in found.items()),
                  {line: r - row0 for line, r in found.items()})
        if output:
            page.locator('#face').screenshot(path=str(output / f'{name}.png'))
            (output / f'{name}-tape.png').write_bytes(base64.b64decode(page.evaluate(PNG)))
        return lines, tape

    style(False)
    lines, tape = page.evaluate(TAPE)
    check(f'{model}-cleared-tape-is-empty', lines == 0 and not any(tape), {'lines': lines})
    full = window // SLOT + 2                       # lines enough for the blank line to have left the top
    stage('first-line', False, 1)
    # Subsequent lines keep their pitch; the full window scrolls as before.
    stage('four-lines', False, 4)
    lines_full, tape_full = stage('full-window', False, full)
    check(f'{model}-earlier-lines-unchanged', tape_full[:len(tape)] == tape, 'printing more lines changed an earlier line')
    # The HP printer font: the same rows, drawn as text.
    style(True)
    page.wait_for_function('paperFontFace')
    page.wait_for_timeout(300)
    lines_font, tape_font = page.evaluate(TAPE)
    check(f'{model}-font-changes-no-tape-byte', lines_font == lines_full and tape_font == tape_full,
          {'lines': [lines_full, lines_font], 'bytes differing': sum(a != b for a, b in zip(tape_full, tape_font))})
    stage('full-window', True, full)
    printer.clear()
    stage('first-line', True, 1)
    stage('four-lines', True, 4)
    check(f'{model}-no-page-errors', not errors, errors[:3])
    context.close()


def main():
    ap = argparse.ArgumentParser()
    ap.add_argument('--models', default=','.join(MODELS))
    ap.add_argument('--url')
    ap.add_argument('--output', type=Path, help='directory for the face and tape PNGs')
    args = ap.parse_args()
    if args.output:
        args.output.mkdir(parents=True, exist_ok=True)
    with served(args.url) as base, chromium() as browser:
        for model in filter(None, args.models.split(',')):
            run(browser, base, model, args.output)
    print(f'{len(PASSES)} passed, {len(FAILURES)} failed')
    return 1 if FAILURES else 0


if __name__ == '__main__':
    sys.exit(main())
