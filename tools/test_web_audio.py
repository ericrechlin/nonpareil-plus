#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-2.0-or-later
"""Sound comes from an AudioWorklet, from a ScriptProcessorNode where the page
has none, and start-up prints no timer warning.

--lite DIR checks the Lite page in DIR too."""
import pathlib
import sys

from web_test_support import Checks, arguments, chromium, open_model, served

NO_WORKLET = "Object.defineProperty(BaseAudioContext.prototype, 'audioWorklet', {get: () => undefined});"
# the loudest sample heard at `source` while the BEEP plays
LISTEN = """(context, source) => {
  const analyser = context.createAnalyser(), samples = new Float32Array(analyser.fftSize);
  source.connect(analyser);
  window.loudest = 0;
  setInterval(() => { analyser.getFloatTimeDomainData(samples);
    for (const v of samples) window.loudest = Math.max(window.loudest, Math.abs(v)); }, 10);
}"""


def beep(page):
    for key in ['Backspace', 'k', 'F5', 'b', 'e', 'e', 'p', 'F5']:    # XEQ "BEEP"
        page.keyboard.press(key, delay=120)
        page.wait_for_timeout(200)
    page.wait_for_timeout(1500)
    return page.evaluate('window.loudest')


def listen(page, node, context, source):
    page.wait_for_function(f'{node} !== null && {node} !== undefined')
    kind = page.evaluate(f'{node}.constructor.name')
    page.evaluate(f'({LISTEN})({context}, {source})')
    return kind


def main():
    lite = None
    if '--lite' in sys.argv:
        at = sys.argv.index('--lite')
        lite = pathlib.Path(sys.argv[at + 1]).resolve()
        del sys.argv[at:at + 2]
    args = arguments(__doc__)
    check, errors, messages = Checks(), [], []
    with served(args.url) as base, chromium() as browser:
        for name, setup, expected in (('worklet', '', 'AudioWorkletNode'),
                                      ('fallback', NO_WORKLET, 'ScriptProcessorNode')):
            sites = [('web', base + '/index.html')]
            if lite:
                sites.append(('lite', (lite / '41cx.html').as_uri()))
            for site, url in sites:
                page = browser.new_context(viewport={'width': 1400, 'height': 1100}).new_page()
                page.add_init_script(setup)
                page.on('pageerror', lambda error: errors.append(str(error)))
                page.on('console', lambda message: messages.append(message.text))
                page.goto(url)
                if site == 'web':
                    page.wait_for_function('window.nonpareilTest && window.nonpareilTest.currentModel',
                                           timeout=90000)
                    open_model(page, '41cx')
                    canvas = page.locator('#face')
                else:
                    page.wait_for_selector('body[data-ready="true"]', state='attached')
                    canvas = page.locator('canvas').first
                page.wait_for_timeout(1500)     # a calculator still starting can miss a key
                canvas.focus()
                page.keyboard.press('Backspace', delay=120)    # the first key starts the sound
                if site == 'web':
                    kind = listen(page, 'audio.node', 'audio.ctx', 'audio.gain')
                else:
                    kind = listen(page, 'audioNode', 'audio', 'audioNode')
                loudest = beep(page)
                check(f'{site}-{name}-node', kind == expected, kind)
                check(f'{site}-{name}-sounds', loudest > .01, loudest)
                page.context.close()
    check('no-timer-warning', not any('interval_init' in text for text in messages),
          [text for text in messages if 'interval_init' in text][:3])
    check('no-page-errors', not errors, errors)
    return check.finish()


if __name__ == '__main__':
    raise SystemExit(main())
