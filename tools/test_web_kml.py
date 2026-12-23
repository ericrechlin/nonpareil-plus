# SPDX-License-Identifier: GPL-2.0-or-later
"""Real browser skin staging: the adaptive skin fetches its KML, faces and fonts,
no image and no stock folder.
Usage: python3 tools/test_web_kml.py --url http://127.0.0.1:8765
"""
import argparse,re
from pathlib import Path
from urllib.parse import unquote,urlparse
from playwright.sync_api import sync_playwright
import test_web as suite
import sys
sys.path.insert(0, str(__import__("pathlib").Path(__file__).resolve().parent))
import web_ui  # noqa: E402,F401  (opens the dialog or panel that holds a control)


def run(page,base):
    # The package ships adaptive skins only: their KML names faces and
    # fonts, not images. A loaded bitmap skin takes its own path (test_web_load_skin.py).
    requested=[]
    page.on('request',lambda r:requested.append(unquote(urlparse(r.url).path)))
    suite.install_helpers(page)
    suite.open_model(page,'55')
    suite.check('kml-adaptive-faces-staged',
                any(p.endswith('/55-adaptive/55.face') for p in requested) and
                any(p.endswith('/55-adaptive/55-landscape.face') for p in requested),str(requested[-12:]))
    suite.check('kml-no-image-requested',not any(p.endswith('.png') and '/faceplates/55' in p for p in requested),str(requested))
    suite.check('kml-no-stock-folder-requested',not any('/faceplates/55/' in p for p in requested),str(requested))
    page.evaluate('document.activeElement.blur()')
    for key in ('2','Enter','3','+'):
        page.keyboard.press(key);page.wait_for_timeout(150)
    ok,display=suite.display_settled(page,r'5\.0+')
    suite.check('kml-real-core-arithmetic',ok,display)


def main():
    parser=argparse.ArgumentParser();parser.add_argument('--url',default='http://127.0.0.1:8765');args=parser.parse_args()
    with sync_playwright() as p:
        exe=sorted((Path.home()/'.cache/ms-playwright').glob('chromium-*/chrome-linux*/chrome'))[-1]
        browser=p.chromium.launch(executable_path=str(exe));page=browser.new_page();errors=[]
        page.on('pageerror',lambda e:errors.append(str(e)))
        page.goto(args.url);page.wait_for_function('window.nonpareilTest&&window.nonpareilTest.currentModel',timeout=90000)
        run(page,args.url)
        suite.check('kml-no-page-errors',not errors,str(errors));browser.close()
    print(f'{len(suite.PASSES)} passed, {len(suite.FAILURES)} failed')
    for failure in suite.FAILURES:print('FAILED',failure)
    raise SystemExit(bool(suite.FAILURES))

if __name__=='__main__':main()
