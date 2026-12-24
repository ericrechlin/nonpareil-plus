#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-2.0-or-later
"""The optional large-screen side pane, on an
installed APK and one emulator window at a time.

Tablet-sized window (at least 600x480 dp, e.g. a Pixel Tablet AVD): the View
menu offers "Side pane"; opened, the calculator stays live beside it (host
keys keep reaching it while the Debugger pane shows the new X, the Registers
pane shows live rows); every tool tab works — Back Label, Debugger,
Registers, Program Library (a long, scrolling pane that drills into a book
and back) and, on the HP-67, the Card Library — a model switch keeps
the pane and adapts its tools, rotation keeps it open, and closing it
restores the handset pager navigation (the baseline).

Smaller window (a phone): "Side pane" is never offered, portrait or
landscape, and the pager navigation works as before.

Runs inside a byte-restore envelope (tools/android_envelope.py). Requires the
APK installed (never installs one) and exclusive use of the serial.
"""
import argparse, io, json, re, shlex, subprocess, tarfile, time, zipfile
from pathlib import Path
import xml.etree.ElementTree as ET
from PIL import Image

p = argparse.ArgumentParser(description=__doc__)
p.add_argument('--serial', required=True)
p.add_argument('--hierarchy-jar', type=Path, required=True)
p.add_argument('--output', type=Path, default=Path('build/android-tablet'))
p.add_argument('--program-memory-only', action='store_true',
               help='run the Programs editor checks on a tablet-sized window')
a = p.parse_args(); a.output.mkdir(parents=True, exist_ok=True)
root = Path(__file__).resolve().parents[1]; pkg = 'org.nonpareil.plus'
adb = ['adb', '-H', '127.0.0.1', '-P', '5037', '-s', a.serial]
exec(compile((root/'tools/android_harness.py').read_text(), 'android_harness', 'exec'), globals())


def window_dp():
    size = shell('wm', 'size'); density = shell('wm', 'density')
    w, h = map(int, re.findall(r'(\d+)x(\d+)', size)[-1])
    d = int(re.findall(r'(\d+)', density)[-1])
    return w/(d/160.0), h/(d/160.0)


def texts():
    global cache
    cache = None
    return [n.get('text', '') for n in nodes() if n.get('text')]


def pane_text():
    return '\n'.join(texts())


def find_tab(label):
    """A pane tab node ("Side pane: Debugger"), scrolling the strip both ways
    to look: the strip scrolls horizontally when the tabs do not all fit."""
    global cache
    for attempt in range(10):
        cache = None
        n = find('Side pane: '+label)
        if n is not None: return n
        h = max(bounds(v)[3] for v in nodes())
        strip = next((s for s in nodes() if s.get('scrollable') == 'true'
                      and bounds(s)[3]-bounds(s)[1] < h*0.12 and bounds(s)[0] > h*0.2), None)
        if strip is not None:
            x, y, r, b = bounds(strip)
            a0, a1 = (.8, .2) if attempt % 2 == 0 else (.2, .8)
            shell('input', 'swipe', int(x+(r-x)*a0), int(y+(b-y)/2), int(x+(r-x)*a1), int(y+(b-y)/2), 400)
            time.sleep(.6); cache = None
        else:
            time.sleep(.4)
    return None


def tab(label):
    """The pane's tab row, tapped."""
    n = find_tab(label)
    assert n is not None, 'Pane tab absent: '+label
    x, y, r, b = bounds(n); tap((x+r)/2, (y+b)/2); return n


def pane_list(retries=14):
    """The pane's ListView (scrollable or not: a list that fits the tall
    pane is not scrollable). Retried: the live Registers list relayouts on
    every 250 ms refresh, and a dump can race it."""
    global cache
    for attempt in range(retries):
        cache = None
        lists = [n for n in nodes() if n.get('class') == 'android.widget.ListView']
        if lists: return lists[0]
        time.sleep(.5)
    raise AssertionError('No list in the pane')


def scroll_pane(times=1):
    """Scroll the pane's list when it overflows (the long, reflowing pane).
    The swipe is sent to the list's own rectangle: layouts' scroll() takes
    the first scrollable view, which here is the tab strip, where a short
    swipe reads as a tab click and switches the tool. The live Registers
    list refreshes every 250 ms and can race the dump; then the pane's own
    rectangle below the strip is swiped instead."""
    for _ in range(times):
        n = None
        try: n = pane_list(retries=2)
        except AssertionError: pass
        if n is not None and n.get('scrollable') != 'true': return
        if n is not None:
            x, y, r, b = bounds(n)
            shell('input', 'swipe', (x+r)//2, int(y+(b-y)*.75), (x+r)//2, int(y+(b-y)*.25), 800)
            time.sleep(.4); cache = None
            continue
        tab0 = next((v for v in nodes() if (v.get('content-desc') or '').startswith('Side pane: ')), None)
        assert tab0 is not None, 'No pane to scroll'
        tx, ty, tr, tb = bounds(tab0)
        w = max(bounds(v)[2] for v in nodes()); h = max(bounds(v)[3] for v in nodes())
        x = (tx+w)//2
        shell('input', 'swipe', x, int(tb+(h-tb)*.7), x, int(tb+(h-tb)*.3), 800)
        time.sleep(.4); cache = None


def tap_row(index=0):
    """Row index of the pane's list (0 the first fully visible one). When
    the live pane races the dump and no ListView shows, the pane's own
    rectangle (right of its tab strip, below it) is tapped instead."""
    global cache
    try:
        x, y, r, b = bounds(pane_list(retries=3))
    except AssertionError:
        tab0 = None
        for _ in range(8):
            tab0 = next((v for v in nodes() if (v.get('content-desc') or '').startswith('Side pane: ')), None)
            if tab0 is not None: break
            time.sleep(.5); cache = None
        assert tab0 is not None, 'No pane to tap'
        tx, ty, tr, tb = bounds(tab0)
        w = max(bounds(v)[2] for v in nodes()); h = max(bounds(v)[3] for v in nodes())
        x, r, y, b = tx, w, tb, h
    shell('input', 'tap', (x+r)//2, int(y+(b-y)*(0.12+0.26*index)))
    time.sleep(.7); cache = None


def drill(marker, rows=4):
    """Tap pane rows until marker shows (a pane level opened). A program
    row can open the CLEAR PRGM question instead; cancel it and go on."""
    for row in range(rows):
        tap_row(row)
        for _ in range(8):
            if find(marker) is not None: return True
            if find('Cancel') is not None: click('Cancel'); time.sleep(.4); break
            time.sleep(.5)
    return find(marker) is not None




def pane_beside_calculator(what):
    """The pane is the right part of the window and the calculator the left:
    a tab starts right of the window's middle, and the calculator view (the
    focusable View) ends before it."""
    global cache
    cache = None
    n = next((v for v in nodes() if (v.get('content-desc', '') or '').startswith('Side pane: ')), None)
    assert n is not None, 'No pane tab visible (%s)' % what
    w = max(bounds(v)[2] for v in nodes())
    x = bounds(n)[0]
    calc = next((v for v in nodes() if v.get('class') == 'android.view.View' and v.get('focusable') == 'true'), None)
    assert x > w*0.5, (what, x, w)
    assert calc is None or bounds(calc)[2] <= x+2, (what, bounds(calc), x)
    return x/w


def keys(seq):
    """Host keys for the adaptive faces (no bitmap geometry to tap):
    characters through input text, Enter (13) and Backspace (8) as the
    keyboard's key events — what Calculator.onKeyDown maps to the core.
    The cadence is deliberately slow: under the shared host's load the
    emulator occasionally drops an injection that follows a dump too fast."""
    for key in seq:
        if key == 13: shell('input', 'keyevent', '66')
        elif key == 8: shell('input', 'keyevent', '67')
        else: shell('input', 'text', str(key))
        time.sleep(.45)
    time.sleep(1.0)


def orient(portrait, name):
    """Turn the window the requested way. Unlike layouts' rotate(), the
    rotation value that lands portrait is discovered, not assumed: tablet
    AVD skins can be naturally landscape."""
    global cache
    for value in (0, 1):
        shell('settings', 'put', 'system', 'user_rotation', str(value))
        for _ in range(15):
            time.sleep(.5); cache = None
            w, h = shot(name).size
            if (w > h) != portrait:
                if app_started: wait_ready()
                return
    raise AssertionError('Window would not turn %s' % ('portrait' if portrait else 'landscape'))


def dtab(name):
    """A debugger tab node: by content-desc, or by its label text within the
    pane when the dump omits content-desc attributes (FastDump does that for
    some nodes)."""
    n = find('Debugger tab: '+name)
    if n is not None: return n
    w = max(bounds(v)[2] for v in nodes())
    return next((v for v in nodes() if v.get('text') == name and bounds(v)[0] > w*0.45), None)


def pane_share():
    """The pane's share of the window from a pane tab's left edge; works
    whichever side of the middle the splitter sits on."""
    global cache
    cache = None
    n = next((v for v in nodes() if (v.get('content-desc', '') or '').startswith('Side pane: ')), None)
    assert n is not None, 'No pane tab visible'
    w = max(bounds(v)[2] for v in nodes())
    return 1 - bounds(n)[0]/w


def pane_shows(value):
    """Whether the pane debugger's Registers tab shows that decoded value:
    the editor's rows are separate small dump nodes, unlike the huge raw
    report text node that FastDump truncates."""
    n = dtab('Registers')
    if n is not None:
        x, y, r, b = bounds(n); tap((x+r)/2, (y+b)/2); time.sleep(.6); cache = None
    return re.search(r'[0-9A-F]+\n'+value, pane_text()) is not None


FACE_MODEL=None
def face_keys(seq):
    """Host keys through the face's own key rectangles (Skin geometry):
    touch events on the calculator itself, the input path a user has."""
    s = Skin(FACE_MODEL)
    for k in seq:
        if k == 13: s.press(s.scans[65293])
        elif k == 8: s.press(s.scans[65288])
        else: s.host(str(k))
        time.sleep(.3)


def calc_changes(name, seq):
    """Whether the calculator's own rendering changed across those keys:
    the authoritative liveness signal (the emulator's hierarchy dump is
    unreliable under this host's load, truncating large text nodes).
    Retried; the last attempt taps the face keys themselves, since every
    sequence here is idempotent and a retry is safe."""
    for attempt in range(3):
        before = shot('%s-%d-before' % (name, attempt))
        if attempt == 2 and FACE_MODEL:
            face_keys(seq)
        else:
            keys(seq)
        after = shot('%s-%d-after' % (name, attempt))
        if before.tobytes() != after.tobytes(): return True
    return False


def wait_for(test, seconds=8, why=''):
    global cache
    for _ in range(int(seconds/0.4)):
        cache = None   # each poll takes a fresh dump; a tap may have changed the screen
        if test(): return True
        time.sleep(.4)
    return False

def test_programs_pane():
    global cache
    choose('25c')
    menu('Program memory')
    pane_beside_calculator('Programs pane')
    row = next(n for n in nodes() if (n.get('text') or '').startswith('01  '))
    original = row.get('text')
    x, y, r, b = bounds(row)
    tap((x+r)/2, (y+b)/2)
    cache = None
    editor = next(n for n in nodes() if n.get('class') == 'android.widget.EditText')
    x, y, r, b = bounds(editor)
    tap((x+r)/2, (y+b)/2)
    shell('input', 'keyevent', 'KEYCODE_MOVE_END')
    for _ in editor.get('text', ''):
        shell('input', 'keyevent', 'KEYCODE_DEL')
    code = '8' if re.match(r'01  0?7\s', original) else '7'
    shell('input', 'text', code)
    shell('input', 'keyevent', 'KEYCODE_BACK')
    cache = None
    click('Change')
    draft = re.compile(rf'^01  {code}\s')
    assert wait_for(lambda: any(draft.match(t) for t in texts())), 'Changed row absent'
    orient(False, 'program-draft-landscape')
    orient(True, 'program-draft-portrait')
    assert any(draft.match(t) for t in texts()), 'Rotation discarded the draft'
    tab('Debugger')
    tab('Program memory')
    assert any(draft.match(t) for t in texts()), 'Changing tabs discarded the draft'
    menu('Side pane')
    menu('Program memory')
    assert any(draft.match(t) for t in texts()), 'Rehosting discarded the draft'
    click('Apply')
    click('Reload')
    readback = re.compile(rf'^01  0{code}\s')
    assert wait_for(lambda: any(readback.match(t) for t in texts())), 'Applied program did not read back'
    capture('program-memory-applied')
    click('Close')
    print('PASS Programs: draft survives rotation, tabs and dialog rehosting, then applies and reads back', flush=True)


# The envelope snapshots the app's private files; a first launch creates them.
shell('am', 'start', '-W', '-n', pkg+'/.MainActivity')
for _ in range(240):
    time.sleep(1)
    if 'yes' in shell('run-as', pkg, 'sh', '-c', shlex.quote('test -d shared_prefs && echo yes || true')):
        break
shell('am', 'force-stop', pkg)
harness_open()
try:
    orient(True, 'portrait')
    wide, tall = window_dp()
    shell('am', 'start', '-W', '-n', pkg+'/.MainActivity'); app_started = True; wait_ready()
    if a.program_memory_only:
        assert wide >= 600 and tall >= 480, 'Programs pane checks require a tablet-sized window'
        if pref_value('side-pane') != 'true':
            menu('Side pane')
        test_programs_pane()
    elif not (wide >= 600 and tall >= 480):
        # ---- Phone window: the pane is offered now, off by
        # default; opening it still leaves the calculator live beside it and
        # closing restores the pager navigation.
        FACE_MODEL='41cv'
        choose('41cv'); keys([8, '2', 13, '3', '+'])
        numeric('41cv', 5, 'phone-arithmetic'); leave_inspector()
        for landscape in (False, True):
            orient(landscape, 'phone-' + ('landscape' if landscape else 'portrait'))
            assert 'Side pane' in all_menu(), ('Side pane not offered on a phone window', window_dp())
        assert pref_value('side-pane') in (None, 'false'), pref_value('side-pane')   # off until chosen
        menu('Side pane')
        assert wait_for(lambda: find('Side pane: Back label') is not None), 'Pane did not open on the phone'
        share = pane_beside_calculator('phone pane')
        assert 0.10 < share < 0.80, ('Phone pane share out of bounds', share)
        tab('Debugger')
        assert wait_for(lambda: dtab('Disassembly') is not None), 'Debugger pane missing on the phone'
        assert calc_changes('phone-pane-live', ['6', 13, '1', '+']), \
            'Keys beside the phone pane did not run'
        menu('Side pane')
        assert wait_for(lambda: not any((n.get('content-desc', '') or '').startswith('Side pane: ') for n in nodes())), \
            'Pane did not close on the phone'
        assert pref_value('side-pane') == 'false', pref_value('side-pane')
        menu('Back label'); capture('phone-back')
        assert 'Back label of the HP-41CV' in ''.join(n.get('content-desc', '') for n in nodes()), 'Back page missing'
        menu('Show calculator')
        menu('Show debugger'); text = capture('phone-debugger')
        assert re.search(r'\bX\s+7\.000000000e\+00', text), 'Pager debugger registers missing: '+text[:300]
        n = dtab('Disassembly')
        assert n is not None, 'Pager debugger tabs missing'
        x, y, r, b = bounds(n); tap((x+r)/2, (y+b)/2); time.sleep(.5); cache = None
        text = capture('phone-debugger')
        assert '[Disassembly] from pc' in text, 'Pager debugger disassembly missing: '+text[:300]
        menu('Show calculator')
        assert not any('[Disassembly] from pc' in t for t in texts()), 'Show calculator did not return to the calculator'
        print('PASS phone window: Side pane offered, bounded beside a live calculator, pager navigation unchanged', flush=True)
    else:
        # ---- Tablet window.
        FACE_MODEL='41cv'
        choose('41cv')
        assert 'Side pane' in all_menu(), 'Side pane not offered on a tablet window'
        assert pref_value('side-pane') in (None, 'false'), pref_value('side-pane')   # off until chosen
        keys([8, '2', 13, '3', '+'])
        numeric('41cv', 5, 'tablet-arithmetic'); leave_inspector()

        # Debug menu consolidation and the submenus.
        m = all_menu()
        for gone in ('Registers', 'Disassembly listing', 'RAM and HP-41 stack',
                     'Step multiple instructions', 'Instruction trace'):
            assert gone not in m, ('Duplicate debug entry still in the menu', gone)
        assert 'Show debugger' in m, 'Show debugger missing from Debug'
        # Lock orientation and Keep default proportions are model-dependent
        # (visible only on adaptive faces; the stock-pair 41cv hides both);
        # the rest are always offered.
        for preference in ('Magnify display', 'Full screen', 'Haptic feedback on keys',
                           'Hide overflow menu link', 'Side pane'):
            assert preference in m, ('Preference not under View > Preferences', preference)
        for reset in ('Soft reset...', 'Factory reset...'):
            assert reset in m, ('Reset option not under Edit > Reset', reset)
        menu('Soft reset...')   # the safeguard still asks first
        assert wait_for(lambda: find('Reset calculator?') is not None), 'Soft reset skipped its safeguard'
        click('Cancel')

        # Open the pane: the Back Label is the first tool of the 41cv.
        menu('Side pane')
        assert wait_for(lambda: find('Side pane: Back label') is not None), 'Pane tabs did not appear'
        assert pref_value('side-pane') == 'true', pref_value('side-pane')
        assert any('Back label of the HP-41CV' in n.get('content-desc', '') for n in nodes()), 'Back pane content missing'
        share = pane_beside_calculator('back pane open')
        assert 0.45 < share < 0.75, ('Pane width share off', share)

        # The calculator stays live beside the Debugger pane (the pane
        # debugger's report is its Disassembly tab now).
        tab('Debugger')
        n = None
        for _ in range(40):
            cache = None
            n = dtab('Disassembly')
            if n is not None: break
            time.sleep(.5)
        assert n is not None, 'Debugger tabs missing in the pane: '+pane_text()[:400]
        x, y, r, b = bounds(n); tap((x+r)/2, (y+b)/2); time.sleep(.5); cache = None
        assert wait_for(lambda: '[Disassembly] from pc' in pane_text()), 'Debugger pane report missing'
        capture('tablet-pane-debugger')
        assert calc_changes('tablet-pane-live', ['4', 13, '5', '+']), \
            'Keys pressed beside the pane did not run'

        # The four nested debugger tabs, in the requested order, and the
        # live Registers view (the pretty editor) updating while keys run.
        order = [t for t in ('Registers','Debugging','Disassembly','RAM')
                 if dtab(t) is not None]
        assert order == ['Registers', 'Debugging', 'Disassembly', 'RAM'], ('Debugger tab order', order)
        n = dtab('Registers'); assert n is not None, 'Registers tab missing'
        x, y, r, b = bounds(n); tap((x+r)/2, (y+b)/2); time.sleep(.6); cache = None
        assert any(t.startswith('Registers') for t in texts()), 'Registers tab header missing'
        assert calc_changes('tablet-registers-live', ['7', 13]), \
            'Registers tab did not update while the calculator ran'
        scroll_pane(2)
        capture('tablet-pane-registers')

        # Program Library pane: the long, reflowing list; drill into a book.
        tab('Program library')
        assert find('Show programs for all models') is not None, 'Program library pane list missing'
        scroll_pane(3)
        capture('tablet-pane-programs-scrolled')
        assert drill('‹ All books'), 'Book programs did not open in the pane'
        scroll_pane(2)
        capture('tablet-pane-programs-book')
        click('‹ All books')
        assert find('Show programs for all models') is not None, 'Back to books failed'

        # Rotation keeps the pane open and the calculator live (in place).
        orient(False, 'tablet-pane-landscape')
        assert find_tab('Debugger') is not None, 'Pane tabs lost on rotation'
        pane_beside_calculator('landscape pane')
        assert calc_changes('tablet-landscape-live', ['1', 13, '2', '+']), \
            'Calculator did not stay live in landscape beside the pane'
        orient(True, 'tablet-pane-portrait')
        tab('Debugger')
        n = dtab('Disassembly') or dtab('Registers')
        assert n is not None, 'Debugger tabs lost across rotation'
        x, y, r, b = bounds(n); tap((x+r)/2, (y+b)/2); time.sleep(.5); cache = None
        if dtab('Disassembly') is not None:
            n = dtab('Disassembly'); x, y, r, b = bounds(n); tap((x+r)/2, (y+b)/2); time.sleep(.5); cache = None
        assert calc_changes('tablet-portrait-live', ['1', 13, '2', '+']), \
            'Calculator did not stay live across rotation beside the pane'
        capture('tablet-pane-after-rotation')

        # The draggable splitter: dragging it left widens the pane
        # within bounds and the choice is remembered; the calculator stays
        # live through the drag.
        splitter = find('Side pane splitter'); assert splitter is not None, 'Splitter missing'
        w = max(bounds(v)[2] for v in nodes())
        before = pane_share()
        x, y, r, b = bounds(splitter)
        shell('input', 'swipe', int((x+r)/2), int((y+b)/2), int((x+r)/2-w//5), int((y+b)/2), 500)
        time.sleep(.8); cache = None
        after = pane_share()
        assert after > before + 0.05, ('Drag did not widen the pane', before, after)
        capture('tablet-pane-dragged')
        assert calc_changes('tablet-drag-live', ['9', '-', '4', 13]), \
            'Calculator did not stay live through the splitter drag'
        menu('Side pane'); menu('Side pane')   # close and reopen: the share persists
        assert find('Side pane splitter') is not None, 'Splitter missing after reopen'
        again = pane_share()
        assert abs(again-after) < 0.08, ('Dragged share not remembered', after, again)

        # A model switch keeps the pane and adapts its tools (67: cards).
        choose('67')
        assert find_tab('Card library') is not None, 'Card library tab missing on the 67'
        tab('Card library')
        assert find('Show pacs for all card calculators') is not None, 'Card library pane list missing'
        capture('tablet-pane-cards')
        assert drill('‹ All pacs'), 'Pac card sides did not open in the pane'
        capture('tablet-pane-pac')
        click('‹ All pacs')
        assert find('Show pacs for all card calculators') is not None, 'Back to pacs failed'

        # Back on the 41cv, closing the pane restores the handset pager.
        choose('41cv')
        menu('Side pane')
        assert wait_for(lambda: not any((n.get('content-desc', '') or '').startswith('Side pane: ') for n in nodes())), \
            'Pane still open after View > Side pane'
        assert pref_value('side-pane') == 'false', pref_value('side-pane')
        menu('Back label'); capture('tablet-closed-back')
        assert 'Back label of the HP-41CV' in ''.join(n.get('content-desc', '') for n in nodes()), 'Back page missing after the pane closed'
        menu('Show debugger'); assert wait_for(lambda: '[Disassembly] from pc' in pane_text()), 'Pager debugger missing after the pane closed'
        swipe_page(); swipe_page(False)
        assert not any('[Disassembly] from pc' in t for t in texts()), 'Swipe did not leave the debugger page'
        # Reopening returns to the remembered tool, or the first available
        # one when the calculator changed (the 41cv has no cards).
        menu('Side pane')
        assert wait_for(lambda: find_tab('Back label') is not None), 'Pane did not reopen with an available tool'
        capture('tablet-pane-reopened')
        test_programs_pane()
        print('PASS tablet window: side pane beside a live calculator, tools, model switch, rotation, long pane, close and reopen', flush=True)
    print('ALL ANDROID TABLET CHECKS PASS', flush=True)
except BaseException:
    try: shot('FAILURE')
    except Exception: pass
    raise
finally:
    harness_close()
