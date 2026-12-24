#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-2.0-or-later
"""Paused HP-97: invalid custom-setter batches must preserve all serialized state."""
import argparse
from pathlib import Path
from playwright.sync_api import sync_playwright
from test_web import JS_HELPERS
import sys
sys.path.insert(0, str(__import__("pathlib").Path(__file__).resolve().parent))
import web_ui  # noqa: E402,F401  (opens the dialog or panel that holds a control)
p=argparse.ArgumentParser();p.add_argument('--url',default='http://127.0.0.1:8771');a=p.parse_args()
with sync_playwright() as pw:
    exe=sorted((Path.home()/'.cache/ms-playwright').glob('chromium-*/chrome-linux*/chrome'))[-1]
    browser=pw.chromium.launch(executable_path=str(exe));page=browser.new_page(viewport={'width':1600,'height':1100})
    page.goto(a.url);page.wait_for_function('window.nonpareilTest&&window.nonpareilTest.currentModel',timeout=60000);page.evaluate(JS_HELPERS)
    page.locator('[data-tab="debugger"]').click()  # the tool panel starts collapsed
    page.locator('#model-select').select_option('97');page.wait_for_function('window.nonpareilTest.currentModel==="97"');page.wait_for_timeout(800);page.locator('#pause').click()
    page.get_by_role("button",name="Full register editor").click()
    def snapshot():return page.evaluate('JSON.parse(window.__np.text("register_snapshot"))')
    def state():
        assert page.evaluate('window.__np.withPath("/stage/batch-state.nst",p=>window.__np.M()._npw_state_save(p))')==1
        return page.evaluate('window.__np.M().FS.readFile("/stage/batch-state.nst",{encoding:"utf8"})')
    for name,invalid in [('key_head','7'),('key_tail','7'),('print_left','15'),('cr_timer','41b'),('home_timer','835')]:
        before=snapshot();saved=state();row=next(r for r in before['rows'] if r['label']==f'PICK: {name}[0]')
        page.locator('#register-filter').fill('T')
        page.locator('#register-rows tr[data-row="0"] input').fill('123')
        page.locator('#register-filter').fill('PICK: '+name)
        page.locator(f'#register-rows tr[data-row="{row["id"]}"] input').fill(invalid)
        page.locator('#model-select').select_option('35');page.locator('#register-draft-apply').click()
        assert page.locator('#register-draft-dialog').is_visible()
        assert page.evaluate('window.nonpareilTest.currentModel')=='97'
        assert page.evaluate('window.__np.M()._npw_running()')==0
        after=snapshot()
        assert before==after,(name,'register mutation',before['rows'][0],after['rows'][0])
        assert saved==state(),(name,'serialized state changed')
        assert page.locator('#register-rows tr[data-row="0"] input').input_value()=='123'
        assert page.locator(f'#register-rows tr[data-row="{row["id"]}"] input').input_value()==invalid
        page.locator('#register-draft-cancel').click();page.locator('#register-discard').click()
        print('PASS paused97 invalid',name,'batch preserves complete serialized state, all rows, pause and drafts',flush=True)
    # Explicit synthetic MOD1 fixture, used only to exercise HEPAX movement.
    # No fixture ROM code is entered/executed as a calculator program.
    header=bytearray(729);header[:5]=b'MOD1\0';header[5:5+13]=b'HEPAX fixture';header[691]=7;header[696]=4
    module=header
    for bank in range(4):
        data=bytearray(5188);data[29:33]=bytes([0x4f,1,bank+1,1]);data[36]=bank+1;module+=data
    page.locator('#model-select').select_option('41cv');page.wait_for_function('window.nonpareilTest.currentModel==="41cv"');page.wait_for_timeout(600)
    page.locator('#pause').click();page.locator('[data-tab="stack"]').click()
    with page.expect_file_chooser() as chooser:page.locator('#module-upload').click()
    chooser.value.set_files({'name':'hepax-fixture.mod','mimeType':'application/octet-stream','buffer':bytes(module)})
    page.wait_for_function('JSON.parse(window.__np.text("register_snapshot")).rows.some(r=>r.label==="HEPAX: rom_page[0]")')
    page.locator('[data-tab="debugger"]').click();page.locator('#register-filter').fill('')
    page.wait_for_timeout(600);before=snapshot();saved=state()
    h=next(r for r in before['rows'] if r['label']=='HEPAX: rom_page[0]');assert h['separateApply']
    page.locator('#register-rows tr[data-row="0"] input').fill('123')
    page.locator(f'#register-rows tr[data-row="{h["id"]}"] input').fill('7')
    page.locator('#model-select').select_option('35');page.locator('#register-draft-apply').click()
    assert page.locator('#register-draft-dialog').is_visible()
    assert 'separately' in page.locator('#register-status').inner_text()
    assert snapshot()==before and state()==saved
    page.locator('#register-draft-cancel').click()
    page.locator(f'#register-rows tr[data-row="{h["id"]}"] button').click()
    assert snapshot()==before and state()==saved
    print('PASS HEPAX mixed pending batch and individual relocation with other drafts rejected without state mutation',flush=True)
    page.locator('#register-discard').click()
    page.locator(f'#register-rows tr[data-row="{h["id"]}"] input').fill('7')
    page.locator(f'#register-rows tr[data-row="{h["id"]}"] button').click()
    after=snapshot();assert after['generation']!=before['generation']
    assert after['rows'][h['id']]['value']=='7'
    assert page.evaluate('window.__np.M()._npw_running()')==0
    assert page.evaluate('([token,id])=>window.__np.withPath(token,t=>window.__np.withPath("8",v=>window.__np.M()._npw_register_write(t,id,v)))',[before['generation'],h['id']])==0
    print('PASS standalone HEPAX relocation succeeds, stays paused and invalidates earlier register tokens',flush=True)
    browser.close()
