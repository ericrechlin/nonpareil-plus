#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-2.0-or-later
"""Real browser paused snapshot restores: exact serialized state and visible canvas."""
import argparse
import hashlib
import json
from pathlib import Path
from playwright.sync_api import sync_playwright
from web_acceptance import Acceptance
import sys
sys.path.insert(0, str(__import__("pathlib").Path(__file__).resolve().parent))
import web_ui  # noqa: E402,F401  (opens the dialog or panel that holds a control)

parser=argparse.ArgumentParser()
parser.add_argument('--url',default='http://127.0.0.1:8773')
parser.add_argument('--output',type=Path,required=True)
a=parser.parse_args();a.output.mkdir(parents=True,exist_ok=True)
sha=lambda b:hashlib.sha256(b).hexdigest()

def save(page):
    page.locator('[data-tab="stack"]').click()
    with page.expect_download() as download:page.locator('#state-save').click()
    return download.value.path().read_bytes()

def restore(page,data):
    page.locator('[data-tab="stack"]').click()
    generation=page.evaluate('JSON.parse(window.__np.text("register_snapshot")).generation')
    with page.expect_file_chooser() as picker:
        page.locator('#state-restore').click()
        if page.locator('#open-state-file').is_visible():page.locator('#open-state-file').click()
    picker.value.set_files({'name':'paused.nst','mimeType':'application/xml','buffer':data})
    page.wait_for_function('(g)=>JSON.parse(window.__np.text("register_snapshot")).generation!==g',arg=generation)
    page.wait_for_timeout(250)

def running(page):return page.evaluate('window.__np.M()._npw_running()')
def rows(page):return page.evaluate('JSON.parse(window.__np.text("register_snapshot")).rows')
def frame(test,page):return test.canvas(page).tobytes()

with sync_playwright() as pw:
    exe=sorted((Path.home()/'.cache/ms-playwright').glob('chromium-*/chrome-linux*/chrome'))[-1]
    browser=pw.chromium.launch(executable_path=str(exe))
    test=Acceptance(browser,a)
    for model in ('35','25','31e','10'):
        source_context,source,source_errors=test.page(model)
        test.wake(source,model);test.arithmetic(source,model);test.pause(source)
        source.wait_for_timeout(250)
        state=save(source);text=source.locator('#display-text').inner_text()
        expected_rows=rows(source);expected_pixels=frame(test,source)
        assert '5' in text and running(source)==0
        source.locator('#face').screenshot(path=str(a.output/(model+'-before.png')))
        assert save(source)==state
        # New browser context: its own fresh simulator, first paused on a
        # different visible value, then restored through the file chooser.
        target_context,target,target_errors=test.page(model)
        test.wake(target,model);test.pause(target);target.wait_for_timeout(250)
        assert target.locator('#display-text').inner_text()!=text
        for iteration in range(3):
            restore(target,state)
            actual_pixels=frame(test,target)
            assert running(target)==0
            assert target.locator('#display-text').inner_text()==text
            assert actual_pixels==expected_pixels, (model,'visible canvas mismatch',iteration)
            assert rows(target)==expected_rows, (model,'register word/metadata mismatch',iteration)
            actual_state=save(target)
            assert actual_state==state, (model,'serialized state changed',iteration)
            target.wait_for_timeout(500)
            assert running(target)==0 and save(target)==state
            test.check(model+'-paused-restore-'+str(iteration),True,display=text,
                       raw_state_sha256=sha(actual_state),canvas_rgb_sha256=sha(actual_pixels),
                       register_rows=len(expected_rows),fresh_context=iteration==0)
        # Real key input creates a stale, lit framebuffer; pause before
        # restoring so execution cannot repair the frame after loading.
        test.pause(target,False);test.keys(target,['7']);test.pause(target)
        target.wait_for_timeout(250)
        stale_text=target.locator('#display-text').inner_text()
        assert stale_text!=text and frame(test,target)!=expected_pixels
        restore(target,state)
        assert running(target)==0 and save(target)==state and rows(target)==expected_rows
        assert target.locator('#display-text').inner_text()==text
        assert frame(test,target)==expected_pixels
        target.locator('#face').screenshot(path=str(a.output/(model+'-restored.png')))
        assert not source_errors and not target_errors,(source_errors,target_errors)
        test.check(model+'-stale-frame-replaced',True,stale_display=stale_text,restored_display=text,
                   raw_state_sha256=sha(state),canvas_rgb_sha256=sha(expected_pixels),paused=True)
        source_context.close();target_context.close()
    result=dict(passed=True,browser=browser.version,models=['35','25','31e','10'],
                checks=test.rows,script_sha256=sha(Path(__file__).read_bytes()),
                limitation='No browser cycle-count API asserted; exact serialized bytes and register rows remain unchanged while paused.')
    (a.output/'results.json').write_text(json.dumps(result,indent=2)+'\n')
    browser.close()
