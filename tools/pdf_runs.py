#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-2.0-or-later
"""The legends of a vector overlay PDF (the two 3rd Party PDFs are drawings with live text).

    python3 tools/pdf_runs.py FILE.pdf [SCALE]   # runs of one ink, one line, one direction: text and box in pixels

Uses pdfminer to read every character with its fill colour and direction, groups characters into runs
(same colour and direction, one line, no gap), and prints each run's text with its box in pixels at
SCALE pixels per point (default 4: pdftoppm -r 288), y down. The text is exact, not read from a picture.
"""
import sys

from pdfminer.high_level import extract_pages
from pdfminer.layout import LAParams, LTChar, LTFigure, LTPage


def chars(layout):
    for item in layout:
        if isinstance(item, LTChar):
            yield item
        elif hasattr(item, '__iter__'):
            yield from chars(item)


def runs(path, scale=4.0):
    page = next(extract_pages(path, laparams=LAParams(char_margin=0.1, line_overlap=0.2)))
    height = page.height
    out = []
    cs = []
    for c in chars(page):
        if not c.get_text().strip():
            continue
        a, b = c.matrix[0], c.matrix[1]
        direction = 0 if abs(a) > abs(b) else (90 if b > 0 else -90)
        colour = tuple(round(v, 2) for v in (c.graphicstate.ncolor if isinstance(c.graphicstate.ncolor, (tuple, list)) else (c.graphicstate.ncolor,)))
        cs.append((direction, colour, c))
    cs.sort(key=lambda t: (t[0], round(t[2].y0 / 3), t[2].x0) if t[0] == 0 else (t[0], round(t[2].x0 / 3), t[2].y0))
    cur = None
    for direction, colour, c in cs:
        along = (c.x0, c.x1) if direction == 0 else (c.y0, c.y1)
        across = c.y0 if direction == 0 else c.x0
        if cur and cur['dir'] == direction and cur['colour'] == colour and abs(cur['across'] - across) < 1.5 \
                and along[0] - cur['end'] < 2.5 and along[0] - cur['end'] > -1.0:
            cur['text'] += (' ' if along[0] - cur['end'] > 1.2 else '') + c.get_text()
            cur['end'] = along[1]
            cur['box'] = [min(cur['box'][0], c.x0), min(cur['box'][1], c.y0), max(cur['box'][2], c.x1), max(cur['box'][3], c.y1)]
        else:
            cur = dict(dir=direction, colour=colour, text=c.get_text(), end=along[1], across=across,
                       box=[c.x0, c.y0, c.x1, c.y1])
            out.append(cur)
    result = []
    for r in out:
        x0, y0, x1, y1 = r['box']
        text = r['text'][::-1] if r['dir'] == -90 else r['text']
        text = text.replace('\uf09f', '\u2191').replace('\uf092', '\u2192')    # the Symbol font's arrows
        result.append(dict(text=text, dir=r['dir'], colour=r['colour'],
                           box=[round(x0 * scale), round((height - y1) * scale), round(x1 * scale), round((height - y0) * scale)]))
    return result, round(page.width * scale), round(height * scale)


if __name__ == '__main__':
    rs, w, h = runs(sys.argv[1], float(sys.argv[2]) if len(sys.argv) > 2 else 4.0)
    print(w, h, len(rs))
    for r in sorted(rs, key=lambda r: (round(r['box'][1] / 20), r['box'][0])):
        print(r['dir'], r['colour'], r['box'], repr(r['text']))
