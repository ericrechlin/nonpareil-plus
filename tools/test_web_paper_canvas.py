#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-2.0-or-later
"""The printed paper on the face of the six printing models (HP-97, 19C, 91, 92, 95C, HP-10).

The adaptive faces draw the printed paper in the face itself (the core's frame, which
the page puts on the face canvas as it is), so these checks read the canvas where the paper shows:

- a cleared tape shows no ink; each printed line adds ink and the paper grows one line pitch
  upward from the print mechanism (the first line stands at the bottom of the paper);
- the same printout at another face size has the line pitch of that size (it scales with the face);
- clearing the tape clears the paper;
- pressing the printed paper asks "Tear off the printed paper?": Cancel keeps it, Tear off clears it.

    python3 tools/test_web_paper_canvas.py [--model 97] [--url URL]
"""
import argparse

from web_test_support import Checks, Printer, chromium, new_page, paper_ink, paper_window, served

MODELS = ('97', '19c', '91', '92', '95c', '10')
check = Checks()


def settle(page, base, model, lines=None):
    page.wait_for_timeout(600)
    return paper_ink(page, base, model)


def span(got):
    return got['rows'][-1] - got['rows'][0] + 1 if got['rows'] else 0


def pitch_of(page, base, model, printer):
    """The line pitch in canvas pixels, from one, two and four printed lines."""
    spans = {}
    for n in (1, 2, 4):
        while printer.lines() < n:
            printer.print_line()
        spans[n] = span(settle(page, base, model))
    return spans, (spans[4] - spans[1]) / 3


def run(browser, base, model):
    page = new_page(browser, base)
    errors = []
    page.on('pageerror', lambda e: errors.append(str(e)))
    printer = Printer(page, base, model)
    printer.ready()
    blank = settle(page, base, model)
    check(f'{model}-cleared-tape-shows-no-ink', blank['ink'] == 0, blank['ink'])

    printer.print_line()
    one = settle(page, base, model)
    check(f'{model}-first-line-is-inked', one['ink'] > 0 and 6 <= span(one) <= 14, (one['ink'], span(one)))
    bottom = one['rows'][-1]
    spans, pitch = pitch_of(page, base, model, printer)
    four = settle(page, base, model)
    check(f'{model}-paper-grows-from-the-mechanism', four['rows'][-1] == bottom and span(four) > span(one),
          (bottom, four['rows'][-1], spans))
    check(f'{model}-line-pitch-is-even',
          abs((spans[2] - spans[1]) - pitch) <= 1.5 and pitch >= 8, (spans, pitch))
    ink4 = four['ink']

    # The same printout at another face size: the pitch follows the face.
    width, height = page.evaluate("() => [document.getElementById('face').width, document.getElementById('face').height]")
    page.evaluate('([w, h]) => window.nonpareilTest.setFaceSize(w, h)', [round(width * 1.5), round(height * 1.5)])
    page.wait_for_function("w => document.getElementById('face').width >= w", arg=round(width * 1.5) - 2)
    big = settle(page, base, model)
    bigspan = span(big)
    check(f'{model}-paper-scales-with-the-face', abs(bigspan - span(four) * 1.5) <= 0.1 * span(four) * 1.5 + 2,
          (span(four), bigspan))
    check(f'{model}-ink-scales-with-the-face', 1.6 * ink4 <= big['ink'] <= 3.0 * ink4, (ink4, big['ink']))

    # Tear off: the printed paper is a button.
    x, y, w, h = paper_window(page, base, model)
    row = big['rows'][-1] - 2
    messages = []
    for accept in (False, True):
        box = page.locator('#face').bounding_box()
        cw = page.evaluate("document.getElementById('face').width")
        scale = box['width'] / cw
        page.mouse.click(box['x'] + (x + w / 2) * scale, box['y'] + (y + row) * scale)
        page.wait_for_selector('#confirm-dialog[open]')
        messages.append(page.text_content('#confirm-title'))
        page.click('#confirm-tear' if accept else '#confirm-cancel')
        page.wait_for_timeout(500)
        if accept:
            check(f'{model}-tear-off-clears-the-tape', printer.lines() == 0, printer.lines())
        else:
            check(f'{model}-cancel-keeps-the-tape', printer.lines() == 4, printer.lines())
    check(f'{model}-tear-off-asks', messages == ['Tear off the printed paper?'] * 2, messages)
    after = settle(page, base, model)
    check(f'{model}-torn-paper-shows-no-ink', after['ink'] == 0, after['ink'])
    check(f'{model}-no-page-errors', not errors, errors[:3])
    page.context.close()


if __name__ == '__main__':
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('--model', choices=MODELS)
    parser.add_argument('--url')
    args = parser.parse_args()
    with served(args.url) as base, chromium() as browser:
        for model in ((args.model,) if args.model else MODELS):
            run(browser, base, model)
    raise SystemExit(check.finish())
