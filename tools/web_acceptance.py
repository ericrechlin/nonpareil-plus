# SPDX-License-Identifier: GPL-2.0-or-later
"""The small acceptance driver test_web_paused_restore.py uses: a fresh page per model, keys
through the DOM, the display, pause and the canvas. (It was the Acceptance class of the 0.13
presentation test, which was retired in the 0.19 consolidation.)"""
import base64
import io
import json
import re

from PIL import Image

import test_web as shared


class Acceptance:
    def __init__(self, browser, args):
        self.browser, self.args = browser, args
        self.rows = []

    def check(self, name, condition, **evidence):
        row = dict(name=name, passed=bool(condition), **evidence)
        self.rows.append(row)
        print(('PASS ' if condition else 'FAIL ') + name + ' ' + json.dumps(evidence), flush=True)
        return bool(condition)
    def page(self, model):
        context = self.browser.new_context(viewport={'width': 1500, 'height': 1200}, accept_downloads=True)
        page = context.new_page()
        page.set_default_timeout(15000)
        errors = []
        page.on('pageerror', lambda error: errors.append(str(error)))
        page.goto(self.args.url)
        page.wait_for_function('window.nonpareilTest && window.nonpareilTest.currentModel', timeout=90000)
        shared.install_helpers(page)
        page.select_option('#zoom', '1')
        self.select(page, model)
        return context, page, errors
    def select(self, page, model):
        page.select_option('#model-select', model)
        page.wait_for_function('(m)=>window.nonpareilTest.currentModel===m', arg=model, timeout=90000)
        page.wait_for_timeout(350)
    def click_at(self, page, x, y):
        page.locator('#face').scroll_into_view_if_needed()
        box = page.locator('#face').bounding_box()
        w, h = page.locator('#face').evaluate('(c)=>[c.width,c.height]')
        page.mouse.move(box['x']+x*box['width']/w, box['y']+y*box['height']/h)
        page.mouse.down()
        page.wait_for_timeout(90)
        page.mouse.up()
        page.wait_for_timeout(220)
    def keys(self, page, keys, delay=220):
        page.evaluate('document.activeElement.blur()')  # remove focus from selects/inputs
        for key in keys:
            page.keyboard.down(key)
            page.wait_for_timeout(90)
            page.keyboard.up(key)
            page.wait_for_timeout(delay)
    def wake(self, page, model):
        page.wait_for_timeout(900)
        if model in {'10c', '11c', '12c', '15c', '16c'}:
            if not page.evaluate('window.__np.display()').strip():
                self.button(page, model, 41)
            self.keys(page, ['Backspace'])
        else:
            for _ in range(4):
                if re.match(r'^\s*-?[\d.]+', page.evaluate('window.__np.display()')):
                    break
                self.keys(page, ['0'])
    def arithmetic(self, page, model):
        keys = ['2','+','3','='] if model == '01' else ['2','+','3','+'] if model == '10' else ['2','Enter','3','+']
        self.keys(page, keys)
        ok, value = shared.display_settled(page, shared.arithmetic_recipe(model)[2])
        assert self.check(model+'-DOM-arithmetic', ok, display=value), value
    def pause(self, page, paused=True):
        running = page.evaluate('!!window.__np.M()._npw_running()')
        if running == paused:
            page.click('#pause')
        page.wait_for_timeout(100)
        assert page.evaluate('!!window.__np.M()._npw_running()') != paused
    def canvas(self, page, rect=None):
        data = page.locator('#face').evaluate('''(c,r)=>{
          if(!r)return c.toDataURL();
          const out=document.createElement('canvas');out.width=r[2];out.height=r[3];
          out.getContext('2d').putImageData(c.getContext('2d').getImageData(...r),0,0);
          return out.toDataURL();
        }''', rect)
        return Image.open(io.BytesIO(base64.b64decode(data.split(',')[1]))).convert('RGB')

    def button(self, page, model, number):
        point = shared.button_center(self.args.url, model, number, page)   # the key's place in the face, in canvas pixels
        assert point, (model, number)
        self.click_at(page, *point)
