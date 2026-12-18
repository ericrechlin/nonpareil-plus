# SPDX-License-Identifier: GPL-2.0-or-later
"""Fault-inject unavailable browser preferences, preserving real WASM execution.
Usage: python3 tools/test_web_preferences.py --url http://127.0.0.1:8765
"""
import argparse
from pathlib import Path
from playwright.sync_api import sync_playwright
import test_web as suite
import sys
sys.path.insert(0, str(__import__("pathlib").Path(__file__).resolve().parent))
import web_ui  # noqa: E402,F401  (opens the dialog or panel that holds a control)


def run(browser, base, denied_reads):
    context = browser.new_context()
    context.add_init_script('''(() => {
      window.storageAttempts={reads:0,writes:0};
      const get = Storage.prototype.getItem;
      Storage.prototype.getItem = function(key) {
        window.storageAttempts.reads++;
        if (DENIED) throw new DOMException('storage disabled', 'SecurityError');
        return get.call(this,key);
      };
      Storage.prototype.setItem = function() {
        window.storageAttempts.writes++;
        throw new DOMException('quota exhausted', 'QuotaExceededError');
      };
    })();'''.replace('DENIED', 'true' if denied_reads else 'false'))
    page = context.new_page()
    errors=[];page.on('pageerror',lambda error:errors.append(str(error)))
    page.goto(base)
    page.wait_for_function('window.nonpareilTest&&window.nonpareilTest.currentModel',timeout=90000)
    suite.install_helpers(page)
    prefix='storage-denied' if denied_reads else 'storage-quota'
    def check(name, condition, detail=''):
        suite.check(prefix+'-'+name,condition,detail)
    check('boot',page.evaluate('window.nonpareilTest.currentModel')=='15c')
    suite.wake_model(page,base,'15c','voyager')
    page.evaluate('document.activeElement.blur()')
    for key in ('2','Enter','3','+'):
        page.keyboard.press(key);page.wait_for_timeout(150)
    ok,display=suite.display_settled(page,r'5\.0000')
    check('arithmetic',ok,display)
    variants=page.locator('#skin-select option').evaluate_all('(xs)=>xs.map(x=>x.value).filter(Boolean)')
    assert variants,'15C variant fixture missing'
    page.select_option('#skin-select',variants[0])
    page.wait_for_function('(v)=>window.nonpareilTest.currentSkin===v',arg=variants[0])
    check('skin-retains-state','5.0000' in page.evaluate('window.__np.display()'))
    check('skin-ui-consistent',page.locator('#skin-select').input_value()==variants[0])
    page.select_option('#model-select','12c')
    page.wait_for_function("window.nonpareilTest.currentModel==='12c'")
    check('model-ui-consistent', page.locator('#model-select').input_value() == '12c' and
          '12c' in page.title().lower() and
          page.evaluate('location.hash') == '#12c')
    suite.wake_model(page,base,'12c','voyager')
    page.evaluate('document.activeElement.blur()')
    for key in ('2','Enter','3','+'):
        page.keyboard.press(key);page.wait_for_timeout(150)
    ok,display=suite.display_settled(page,r'5\.00')
    check('new-model-arithmetic',ok,display)
    page.select_option('#model-select','15c')
    page.wait_for_function("window.nonpareilTest.currentModel==='15c'")
    ok,display=suite.display_settled(page,r'5\.0000')
    check('in-session-continuity',ok,display)
    attempts=page.evaluate('window.storageAttempts')
    check('fault-paths-exercised',attempts['reads']>=3 and attempts['writes']>=5,str(attempts))
    check('no-browser-errors',not errors,str(errors))
    context.close()


def main():
    parser=argparse.ArgumentParser();parser.add_argument('--url',default='http://127.0.0.1:8765');args=parser.parse_args()
    with sync_playwright() as playwright:
        executable=sorted((Path.home()/'.cache/ms-playwright').glob('chromium-*/chrome-linux*/chrome'))[-1]
        browser=playwright.chromium.launch(executable_path=str(executable))
        run(browser,args.url,True)
        run(browser,args.url,False)
        browser.close()
    print(f'{len(suite.PASSES)} passed, {len(suite.FAILURES)} failed')
    for failure in suite.FAILURES:print('FAILED',failure)
    raise SystemExit(bool(suite.FAILURES))

if __name__=='__main__':main()
