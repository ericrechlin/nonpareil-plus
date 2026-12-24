#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-2.0-or-later
"""Exercise the six printer controls and confirmed roll tear-off in Chromium."""
import argparse
import re

from web_test_support import Printer, chromium, face_text, new_page, paper_ink, press_face_point, served
from test_web_paper_export import trace_tape

MODELS = ('10', '19c', '91', '92', '95c', '97', '41cv')


def confirm_twice(page, click, lines):
    before = lines()
    assert before > 0
    for accept in (False, True):
        click()
        page.locator('#confirm-dialog[open]').wait_for()
        assert page.locator('#confirm-title').inner_text() == 'Tear off the printed paper?'
        page.click('#confirm-tear' if accept else '#confirm-cancel')
        expected = 0 if accept else before
        for _ in range(100):   # the answer reaches the printer with the dialog's close event, after the click returns
            if lines() == expected:
                break
            page.wait_for_timeout(50)
        assert lines() == expected, (accept, before, lines())


def run(browser, base, model):
    page = new_page(browser, base)
    printer = Printer(page, base, model)
    if model == '41cv':
        page.click('#tabs button[data-tab="stack"]')
        page.select_option('#module-select', '82143a.mod')
        page.click('#module-load')
        page.wait_for_function('window.nonpareilTest.module()._npw_has_printer()')
        page.click('#tabs button[data-tab="printer"]')
        page.select_option('#printer-mode', '1')
        printer.host(8)  # acknowledge MEMORY LOST
        assert trace_tape(page, 3) >= 3
        confirm_twice(page, lambda: page.locator('#paper').click(), printer.lines)
    else:
        printer.ready()
        assert printer.print_line() > 0
        if model == '95c':
            printer.run(10)
            printer.label(2, 1)  # RUN after printing program A
        box = page.locator('#face').bounding_box()
        face, width, height = face_text(base, model, box['width'] / box['height'])
        # "paperbutton key N" names the key whose rectangle is the button (the face's "key N x y w h").
        named = re.search(r'^paperbutton key (\d+)', face, re.M)
        button = (named and re.search(rf'^key {named.group(1)} (\d+) (\d+) (\d+) (\d+)', face, re.M)) or \
            re.search(r'^paperbutton (\d+) (\d+) (\d+) (\d+)', face, re.M)
        latch = model in ('10', '19c')
        if latch:
            assert button is None
            # The latch is decorative: it has no face entry, so a press on the paper
            # window's centre must neither print nor show the pointer cursor.
            paper = re.search(r'^paper ([\d.]+) ([\d.]+) ([\d.]+) ([\d.]+)', face, re.M)
            px, py, pw, ph = map(float, paper.groups())
            x, y = px + pw / 2, py + ph / 2
        else:
            x, y, w, h = map(int, button.groups())
            x, y = x + w/2, y + h/2
        before = printer.lines()
        press_face_point(page, x/width, y/height, 0)
        assert page.locator('#face').evaluate('(face) => face.style.cursor') == ('default' if latch else 'pointer')
        printer.run(2)
        if latch:
            assert printer.lines() == before
            if model == '19c':
                printer.key(25)  # g SPC
            printer.key(11 if model == '10' else 65)
            printer.run(2)
        assert printer.lines() >= before + 1, (model, before, printer.lines())

        def click_face_roll():
            # The printed paper is drawn in the face (the core's frame): press where it shows ink.
            ink = paper_ink(page, base, model)
            x, y, w, h = ink['window']
            face = page.locator('#face').bounding_box()
            scale = face['width'] / page.evaluate("document.getElementById('face').width")
            page.mouse.click(face['x'] + (x + w / 2) * scale, face['y'] + (y + ink['rows'][-1] - 2) * scale)

        confirm_twice(page, click_face_roll, printer.lines)
    assert not page.errors, page.errors
    print(f'PASS HP-{model}: printed roll, cancel and tear off', flush=True)
    page.context.close()


if __name__ == '__main__':
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('--model', choices=MODELS)
    parser.add_argument('--url')
    args = parser.parse_args()
    with served(args.url) as base, chromium() as browser:
        for model in ((args.model,) if args.model else MODELS):
            run(browser, base, model)
