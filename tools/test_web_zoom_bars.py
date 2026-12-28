#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-2.0-or-later
"""At a fixed zoom a scroll bar appears only when the calculator itself is bigger than its area. When only the margin
around it does not fit, the margin gives way, each direction on its own. In a tab and in the On top window, with
visible scroll bars, at 100, 125 and 150% display scaling."""
import math
import sys

from test_web_on_top_panels import back, on_top, tab, visible_bars
from web_test_support import Checks, arguments, firefox, served

STATE = """() => { const pane = document.getElementById('calc-pane'), p = pane.getBoundingClientRect();
  const f = document.getElementById('face-frame').getBoundingClientRect(), style = getComputedStyle(pane);
  const can = v => v === 'auto' || v === 'scroll';
  return {pane: [p.width, p.height], face: [f.width, f.height], bars: [pane.offsetWidth - pane.clientWidth, pane.offsetHeight - pane.clientHeight],
    at: [f.left - p.left, f.top - p.top],
    scrolls: [can(style.overflowX) && pane.scrollWidth > pane.clientWidth, can(style.overflowY) && pane.scrollHeight > pane.clientHeight]}; }"""


def sized(page, room):
    """Give the calculator's area this much more width and height than the calculator has; None: plenty."""
    state = page.evaluate(STATE)
    wanted = [math.ceil(size) + (400 if more is None else more) for size, more in zip(state['face'], room)]
    # The toolbar's height depends on the width: the width first.
    view = page.evaluate('[innerWidth, innerHeight]')
    page.set_viewport_size({'width': wanted[0] + round(view[0] - state['pane'][0]), 'height': 1200})
    page.wait_for_timeout(200)
    height = page.evaluate(STATE)['pane'][1]
    page.set_viewport_size({'width': wanted[0] + round(view[0] - state['pane'][0]),
                            'height': wanted[1] + round(1200 - height)})
    page.wait_for_timeout(300)
    return page.evaluate(STATE)


def bars(check, name, page):
    for room in ((None, None), (12, None), (3, None), (0, None), (None, 12), (None, 3), (None, 0), (3, 3), (0, 0)):
        state = sized(page, room)
        check(f'{name}: it fits with {room} px to spare, no bar', state['scrolls'] == [False, False] and
              max(state['bars']) < 1 and min(state['at']) >= -1, state)
    for room, want in (((-40, None), [True, False]), ((None, -40), [False, True]), ((-40, -40), [True, True])):
        state = sized(page, room)
        check(f'{name}: too big by {room} px, it scrolls that way alone', state['scrolls'] == want, state)
    state = sized(page, (5, -40))
    check(f'{name}: the bar beside it leaves too little width', state['scrolls'] == [state['bars'][0] > 5, True], state)


def main():
    args = arguments(__doc__)
    check = Checks()
    with served(args.url) as base:
        for name, launch in (('chromium', visible_bars), ('firefox', firefox)):
            with launch() as browser:
                for scale in (1, 1.25, 1.5):
                    page = tab(browser, base, '12c', scale)
                    page.select_option('#zoom', '1')
                    bars(check, f'{name} {round(100 * scale)}%', page)
                    page.set_viewport_size({'width': 1500, 'height': 950})
                    small = on_top(page)
                    bars(check, f'{name} {round(100 * scale)}% On top', small)
                    back(page)   # Firefox cannot close both at once
                    page.context.close()
    return check.finish()


if __name__ == '__main__':
    sys.exit(main())
