# SPDX-License-Identifier: GPL-2.0-or-later
"""The HP-25C power switch, slid OFF and ON through the real
pointer path of the web frontend, keeps Continuous Memory - a stored
register and a keyed-in program survive the power cycle.

Run against a served build/wasm: python3 tools/test_web_25c_power.py --url URL
"""
import argparse
import re
from pathlib import Path
from playwright.sync_api import sync_playwright
import test_web as suite
from test_web_switch_labels import canvas_point, fetch, parse_face
import sys
sys.path.insert(0, str(__import__("pathlib").Path(__file__).resolve().parent))
import web_ui  # noqa: E402,F401  (opens the dialog or panel that holds a control)


def key(page, ch, ms=350):
    page.evaluate("c => window.__np.key(c, 150)", ch)
    page.wait_for_timeout(ms)


def display(page):
    return page.evaluate("() => window.__np.display()")


def slide(page, box, geom, knob, to_right):
    """Slide through the page's pointer listeners, including capture and mapping."""
    x, y, width, height = knob[:4]
    left = canvas_point(box, geom, x + width / 4, y, h=height)
    right = canvas_point(box, geom, x + width * 3 / 4, y, h=height)
    start, end = (left, right) if to_right else (right, left)
    page.mouse.move(*start)
    page.mouse.down()
    page.mouse.move(*end, steps=8)
    page.mouse.up()
    page.wait_for_timeout(500)


def run(page, base, shots):
    suite.install_helpers(page)
    check = suite.check
    if not check('open-25c', suite.open_model(page, '25c')):
        return
    if page.evaluate('window.nonpareilTest.currentSkin') != 'adaptive':
        page.select_option('#skin-select', 'adaptive')
        page.wait_for_function('window.nonpareilTest.currentSkin === "adaptive"')
    suite.wake_model(page, base, '25c', None)

    folder = f'{base}/faceplates/25c-adaptive'
    kml = fetch(f'{folder}/25c.kml')
    face = re.search(r'face\s+"([^"]+)"', kml)
    if not check('adaptive-face-found', face is not None):
        return
    geom, switches, _, _ = parse_face(fetch(f'{folder}/{face[1]}'))
    if not check('switches-found', 0 in switches and 1 in switches, switches):
        return
    box = page.locator('#face').bounding_box()
    prgm_knob = canvas_point(box, geom, *switches[1][:4])

    # A stored value: 7 STO 1 (the 25C's host keys: 7, m = STO, 1).
    key(page, ord('7'))
    key(page, ord('m'))
    key(page, ord('1'))
    ok, d = suite.display_settled(page, r'7\.00')
    check('sto-7-in-r1', ok, d)

    # A short program: click the PRGM/RUN knob (a plain switch steps its
    # positions on a click; the 25C opens on RUN), key 8 STO 3, click back.
    page.mouse.click(*prgm_knob)
    page.wait_for_timeout(400)
    check('prgm-mode-steps', re.match(r'^\s*00\s*$', display(page)) is not None,
          repr(display(page)))
    key(page, ord('8'))
    key(page, ord('m'))
    key(page, ord('3'))
    check('prgm-recorded', re.match(r'^\s*0[23]\s', display(page)) is not None,
          repr(display(page)))
    page.mouse.click(*prgm_knob)
    page.wait_for_timeout(400)
    check('run-mode-left', not re.match(r'^\s*0\d\s', display(page)), repr(display(page)))

    # Power off: the display must go dark.
    slide(page, box, geom, switches[0], False)
    check('off-dark', not display(page).strip(), repr(display(page)))
    page.wait_for_timeout(600)

    # Power on again: Continuous Memory must keep R1 and the program.
    slide(page, box, geom, switches[0], True)
    page.wait_for_timeout(1800)
    check('on-numeric-run-mode', re.match(r'^\s*-?\d+\.\d+', display(page)) is not None,
          repr(display(page)))

    key(page, ord('l'))            # RCL 1
    key(page, ord('1'))
    ok, d = suite.display_settled(page, r'7\.00')
    check('r1-survives-power', ok, d)

    key(page, ord('r'))            # R/S runs the program: 8 STO 3
    page.wait_for_timeout(1000)
    key(page, ord('l'))
    key(page, ord('3'))
    ok, d = suite.display_settled(page, r'8\.00')
    check('program-survives-power', ok, d)

    if shots:
        Path(shots).mkdir(parents=True, exist_ok=True)
        page.screenshot(path=str(Path(shots) / '25c-after-power-cycle.png'))


def main():
    parser = argparse.ArgumentParser()
    parser.add_argument('--url', default='http://127.0.0.1:8765')
    parser.add_argument('--screenshots')
    args = parser.parse_args()
    base = args.url.rstrip('/')
    with sync_playwright() as p:
        executable = sorted((Path.home() / '.cache/ms-playwright').glob(
            'chromium-*/chrome-linux*/chrome'))[-1]
        browser = p.chromium.launch(executable_path=str(executable))
        page = browser.new_context(viewport={'width': 1000, 'height': 1200}).new_page()
        errors = []
        page.on('pageerror', lambda e: errors.append(str(e)))
        page.goto(base)
        page.wait_for_function('window.nonpareilTest&&window.nonpareilTest.currentModel',
                               timeout=90000)
        run(page, base, args.screenshots)
        suite.check('no-browser-errors', not errors, str(errors))
        browser.close()
    print(f'{len(suite.PASSES)} passed, {len(suite.FAILURES)} failed')
    for failure in suite.FAILURES:
        print('FAILED', failure)
    raise SystemExit(bool(suite.FAILURES))


if __name__ == '__main__':
    main()
