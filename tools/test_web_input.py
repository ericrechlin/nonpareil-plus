# SPDX-License-Identifier: GPL-2.0-or-later
"""Actual Chromium input ownership, HP-01 watch and finite alarm checks.
Run after preparing browser assets: python3 tools/test_web_input.py --url URL
Requires Playwright; uses a separate browser context, no mocks or OCR.
"""
import argparse
import re
from pathlib import Path
from playwright.sync_api import sync_playwright
import test_web as suite
import sys
sys.path.insert(0, str(__import__("pathlib").Path(__file__).resolve().parent))
import web_ui  # noqa: E402,F401  (opens the dialog or panel that holds a control)


def run(page, base):
    suite.install_helpers(page)
    def native(name):
        return page.evaluate('(name)=>window.__np.M()["_npw_"+name]()', name)
    def counts():
        return native('input_owners'), native('physical_keys')
    def press(key):
        page.keyboard.down(key); page.wait_for_timeout(100)
        page.keyboard.up(key); page.wait_for_timeout(200)
    def check(name, yes, detail=''):
        suite.check(name, yes, detail)
    suite.open_model(page, '41cv')
    suite.wake_model(page, base, '41cv', 'backspace')
    page.select_option('#zoom', '1')
    page.evaluate('document.activeElement.blur()')
    for reverse in (True, False):
        press('Backspace'); press('Backspace'); press('0')
        page.keyboard.down('2'); page.wait_for_timeout(150)
        page.keyboard.down('3'); page.wait_for_timeout(150)
        page.keyboard.up('4')  # unrelated release must not clear either owner
        page.keyboard.down('2')  # browser marks physical repeat
        # The press of the 3 ended the 2: one key is down, whichever goes up first.
        check('rollover-overlap-owners-' + str(reverse), counts() == (1, 1), str(counts()))
        page.keyboard.up('3' if reverse else '2'); page.wait_for_timeout(350)
        check('rollover-overlap-release-' + str(reverse), counts() == ((0, 0) if reverse else (1, 1)), str(counts()))
        page.keyboard.up('2' if reverse else '3'); page.wait_for_timeout(350)
        check('rollover-overlap-end-' + str(reverse), counts() == (0, 0), str(counts()))
        press('Enter')
        ok, display = suite.display_settled(page, r'^\s*23\.0+')
        check('rollover-reverse' if reverse else 'rollover-forward', ok, display)
    press('2'); press('+')
    ok, display = suite.display_settled(page, r'^\s*25\.0+')
    check('rollover-arithmetic-25', ok, display)

    page.evaluate("""() => {
      window.toolbarOwners=[];
      window.addEventListener('keydown', e => {
        if(e.target.closest && e.target.closest('button'))
          window.toolbarOwners.push(window.__np.M()._npw_input_owners());
      });
    }""")
    page.locator('#pause').focus(); page.keyboard.press('Enter')
    check('toolbar-enter-activates-pause', native('running') == 0)
    page.keyboard.press('Enter')
    check('toolbar-enter-activates-resume', native('running') == 1)
    page.locator('#theme').focus(); page.keyboard.press('Space')
    check('toolbar-space-activates-theme', page.locator('#theme').get_attribute('title') == 'Theme: Light')
    owners = page.evaluate('window.toolbarOwners')
    check('toolbar-keys-no-calculator-input', owners == [0,0,0], str(owners))
    page.evaluate('document.activeElement.blur()')
    native('stop')
    before = page.evaluate("window.__np.text('debug')")
    pc = re.search(r'pc\[0\] = (\w+)', before).group(1)
    cdp = page.context.new_cdp_session(page)
    def keypad(down):
        cdp.send('Input.dispatchKeyEvent', {'type': 'keyDown' if down else 'keyUp',
                 'key': '2', 'code': 'Numpad2', 'windowsVirtualKeyCode': 98,
                 'nativeVirtualKeyCode': 98, 'isKeypad': True, 'location': 3})
    page.keyboard.down('2'); keypad(True)
    check('rollover-alias-shared-key', counts() == (2, 1), str(counts()))
    page.keyboard.up('2')
    check('rollover-alias-release-one', counts() == (1, 1), str(counts()))
    keypad(False)
    check('rollover-alias-release-last', counts() == (0, 0), str(counts()))
    now = page.evaluate("window.__np.text('debug')")
    check('rollover-paused-no-cycles', re.search(r'pc\[0\] = (\w+)', now).group(1) == pc)

    box = page.locator('#face').bounding_box()
    dimensions = page.locator('#face').evaluate('(c)=>[c.width,c.height]')
    def touch(identifier, key):
        x, y = suite.button_center(base, '41cv', key, page)
        return {'id': identifier, 'x': box['x'] + x * box['width']/dimensions[0],
                'y': box['y'] + y * box['height']/dimensions[1]}
    two, three = touch(42, 73), touch(87, 74)
    def touches(kind, points):
        cdp.send('Input.dispatchTouchEvent', {'type': kind, 'touchPoints': points})
        if kind == 'touchStart':   # the calculator reads a new press on its next step; stay inside the 500 ms long press
            page.wait_for_timeout(100)
    touches('touchStart', [two]); touches('touchStart', [two, three])
    check('rollover-two-real-touches', counts() == (1, 1), str(counts()))
    touches('touchEnd', [three])
    check('rollover-touch-release-one', counts() == (0, 0), str(counts()))
    touches('touchCancel', [])
    touches('touchStart', [two])
    check('rollover-touch-again', counts() == (1, 1), str(counts()))
    touches('touchCancel', [])
    check('rollover-touch-cancel', counts() == (0, 0), str(counts()))
    touches('touchStart', [two]); page.keyboard.down('2')
    check('rollover-mixed-shared-key', counts() == (2, 1), str(counts()))
    page.keyboard.up('2')
    check('rollover-mixed-keyboard-release', counts() == (1, 1), str(counts()))
    touches('touchEnd', [])
    page.keyboard.down('4')
    cdp.send('Emulation.setFocusEmulationEnabled', {'enabled': False})
    other = page.context.new_page(); other.bring_to_front(); page.wait_for_timeout(200)
    check('rollover-real-focus-loss', counts() == (0, 0), str(counts()))
    other.close(); page.bring_to_front(); page.keyboard.up('4'); native('start')
    cdp.send('Emulation.setFocusEmulationEnabled', {'enabled': True})
    # ON with another key is the HP-41's own chord: both are down, once 0.15 s tell it from quick typing.
    on = touch(43, 1)
    touches('touchStart', [on]); touches('touchStart', [on, three]); page.wait_for_timeout(250)
    check('chord-on-and-a-key', counts() == (2, 2), str(counts()))
    touches('touchCancel', []); page.wait_for_timeout(100)
    check('chord-ends', counts() == (0, 0), str(counts()))
    suite.open_model(page, '15c'); suite.wake_model(page, base, '15c', 'voyager')
    page.evaluate('document.activeElement.blur()')
    for key in ('2', 'Enter', '3', '+'): press(key)
    ok, display = suite.display_settled(page, r'5\.0000')
    check('rollover-voyager-unchanged', ok, display)

    suite.open_model(page, '01'); page.wait_for_timeout(1200)
    page.evaluate('document.activeElement.blur()')
    for key in ('c', '7', '*', '6', '='): press(key)
    ok, display = suite.display_settled(page, r'42\.?\s*$')
    check('hp01-real-keyboard-multiply', ok, display)
    def register(name):
        text = page.evaluate("window.__np.text('debug')")
        return int(re.search(re.escape(name) + r'\[0\] = (\w+)', text).group(1), 16)
    press('t'); old_clock = register('cl'); page.wait_for_timeout(1200)
    check('hp01-live-watch-clock', register('cl') != old_clock)
    # Owner's Guide relative alarm: T + : : 3 delta A (three seconds).
    for key in ('t', '+', ';', ';', '3', '^', 'a'): press(key)
    check('hp01-relative-alarm-armed', register('alarm_active') == 1)
    events = native('audio_events'); beeps = register('beep_count')
    page.evaluate('setAudio(false)')    # the page's own output would take the samples
    page.wait_for_timeout(4000)
    check('hp01-alarm-delivered', register('beep_count') == beeps + 1 and
          native('audio_events') > events and register('alarm_active') == 0)
    rendered = page.evaluate('''() => {
      const M=window.__np.M(), p=M._malloc(72000*2);
      M._npw_audio_mute(0); M._npw_audio_render(p,72000,24000);
      const first=new Int16Array(M.HEAPU8.buffer,p,72000);
      const nonzero=first.reduce((n,x)=>n+(x!==0),0);
      M._npw_audio_render(p,72000,24000);
      const tail=new Int16Array(M.HEAPU8.buffer,p,72000).some(x=>x!==0);
      M._free(p); return {nonzero,tail};
    }''')
    check('hp01-finite-alarm-audio', rendered['nonzero'] == 60000 and not rendered['tail'], str(rendered))
    page.locator('#face').screenshot(path='/tmp/np-web-hp01.png')


def main():
    parser=argparse.ArgumentParser();parser.add_argument('--url',default='http://127.0.0.1:8765');args=parser.parse_args()
    with sync_playwright() as p:
        executable=sorted((Path.home()/'.cache/ms-playwright').glob('chromium-*/chrome-linux*/chrome'))[-1]
        browser=p.chromium.launch(executable_path=str(executable))
        context=browser.new_context(viewport={'width':1400,'height':1300});page=context.new_page()
        errors=[];page.on('pageerror',lambda e:errors.append(str(e)))
        page.goto(args.url);page.wait_for_function('window.nonpareilTest&&window.nonpareilTest.currentModel',timeout=90000)
        run(page,args.url)
        suite.check('input-no-browser-errors',not errors,str(errors));browser.close()
    print(f'{len(suite.PASSES)} passed, {len(suite.FAILURES)} failed')
    for failure in suite.FAILURES: print('FAILED',failure)
    raise SystemExit(bool(suite.FAILURES))

if __name__=='__main__':main()
